#include "ski_scene/hill_environment.hpp"
#include "mesh_builders.hpp"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <random>
#include <set>
#include <stdexcept>

namespace ski::scene {
namespace {

using Point = glm::dvec2;

std::vector<Point> rectangle(double x0, double x1, double z0, double z1) {
    return {{x0, z0}, {x1, z0}, {x1, z1}, {x0, z1}};
}

double distance_to_segment(Point point, Point a, Point b) {
    const auto segment = b - a;
    const double length2 = glm::dot(segment, segment);
    if (length2 == 0) return glm::distance(point, a);
    const double t = std::clamp(glm::dot(point - a, segment) / length2, 0., 1.);
    return glm::distance(point, a + t * segment);
}

bool inside_polygon(Point point, const std::vector<Point>& polygon) {
    bool inside = false;
    for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++) {
        const auto a = polygon[j];
        const auto b = polygon[i];
        if (((a.y > point.y) != (b.y > point.y)) &&
            point.x < (b.x - a.x) * (point.y - a.y) / (b.y - a.y) + a.x)
            inside = !inside;
    }
    return inside;
}

double distance_to_edges(Point point, const std::vector<Point>& polygon) {
    double distance = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < polygon.size(); ++i)
        distance = std::min(distance, distance_to_segment(point, polygon[i],
                                                          polygon[(i + 1) % polygon.size()]));
    return distance;
}

bool circle_inside_polygon(Point point, double radius, const std::vector<Point>& polygon) {
    return polygon.size() >= 3 && inside_polygon(point, polygon) &&
           distance_to_edges(point, polygon) >= radius;
}

bool circle_intersects_polygon(Point point, double radius, const std::vector<Point>& polygon) {
    return polygon.size() >= 3 &&
           (inside_polygon(point, polygon) || distance_to_edges(point, polygon) <= radius);
}

std::vector<sim::hill::ProfilePoint> ground_stations(const sim::hill::HillProfile& profile) {
    std::vector<sim::hill::ProfilePoint> stations = profile.landing().knots();
    const auto& outrun = profile.outrun().knots();
    stations.insert(stations.end(), outrun.begin() + 1, outrun.end());
    return stations;
}

std::vector<Point> course_polygon(const std::vector<sim::hill::ProfilePoint>& stations) {
    std::vector<Point> polygon;
    for (const auto& station : stations) polygon.push_back({station.x, station.width * .5 + 2.});
    for (auto it = stations.rbegin(); it != stations.rend(); ++it)
        polygon.push_back({it->x, -it->width * .5 - 2.});
    return polygon;
}

std::vector<Point> camera_polygon(const std::vector<sim::hill::ProfilePoint>& stations) {
    std::vector<Point> polygon;
    for (const auto& station : stations) polygon.push_back({station.x, station.width * .5});
    for (auto it = stations.rbegin(); it != stations.rend(); ++it)
        polygon.push_back({it->x, it->width * .5 + 8.});
    return polygon;
}

std::vector<Point> zone_polygon(const sim::hill::HillProfile& profile, double x0, double x1,
                                int side, double near_margin, double far_margin) {
    const auto a = detail::ground(profile, x0).sample(x0);
    const auto b = detail::ground(profile, x1).sample(x1);
    return {{x0, side * (a.width * .5 + near_margin)},
            {x1, side * (b.width * .5 + near_margin)},
            {x1, side * (b.width * .5 + far_margin)},
            {x0, side * (a.width * .5 + far_margin)}};
}

std::uint64_t fnv1a(std::string_view text) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const unsigned char byte : text) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    }
    return hash;
}

void hash_number(std::uint64_t& hash, std::uint64_t value) {
    for (unsigned shift = 0; shift < 64; shift += 8) {
        hash ^= (value >> shift) & 0xff;
        hash *= 1099511628211ULL;
    }
}

std::uint32_t zone_seed(std::uint32_t seed, const std::string& id) {
    auto value = fnv1a(id) ^ (static_cast<std::uint64_t>(seed) << 32);
    value ^= value >> 30;
    value *= 0xbf58476d1ce4e5b9ULL;
    value ^= value >> 27;
    value *= 0x94d049bb133111ebULL;
    value ^= value >> 31;
    return static_cast<std::uint32_t>(value ^ (value >> 32));
}

} // namespace

EnvironmentLayout make_environment_layout(const sim::hill::HillProfile& profile) {
    EnvironmentLayout layout;
    const auto stations = ground_stations(profile);
    layout.exclusions.push_back({EnvironmentExclusionKind::Course, course_polygon(stations)});
    const auto& inrun = profile.inrun();
    layout.exclusions.push_back({EnvironmentExclusionKind::Track,
        rectangle(inrun.min_x() - 2., 0., -11., 11.)});
    layout.exclusions.push_back({EnvironmentExclusionKind::Camera, camera_polygon(stations)});

    const auto stand = profile.outrun().sample(std::midpoint(profile.outrun().min_x(),
                                                              profile.outrun().max_x()));
    layout.exclusions.push_back({EnvironmentExclusionKind::Infrastructure,
        rectangle(stand.x - 6.5, stand.x + 6.5, -stand.width * .5 - 12., -stand.width * .5 - 1.)});
    const auto tower = profile.landing().sample(std::lerp(profile.landing().min_x(),
                                                           profile.landing().max_x(), .41));
    layout.exclusions.push_back({EnvironmentExclusionKind::Infrastructure,
        rectangle(tower.x - 2.5, tower.x + 2.5, -tower.width * .5 - 7., -tower.width * .5 - 1.)});

    const double landing_start = profile.landing().min_x();
    const double landing_end = profile.landing().max_x();
    const double outrun_end = profile.outrun().max_x();
    layout.zones = {
        {"landing-far", zone_polygon(profile, landing_start, landing_end, -1, 12., 18.), 14, 3.8, 8.6},
        {"outrun-far", zone_polygon(profile, landing_end, outrun_end, -1, 12., 18.), 8, 3.8, 8.6},
        {"landing-near", zone_polygon(profile, landing_start, landing_end, 1, 9., 14.), 10, 3.8, 8.6},
        {"outrun-near", zone_polygon(profile, landing_end, outrun_end, 1, 9., 14.), 6, 3.8, 8.6},
    };
    return layout;
}

double environment_height(const sim::hill::HillProfile& profile, double x, double z) {
    const auto at = detail::ground(profile, x).sample(x);
    const double outward = std::max(0., std::abs(z) - at.width * .5);
    return at.y - .3 + .025 * outward + .12 * std::sin(.17 * x + .31 * z);
}

EnvironmentPlacementStatus evaluate_environment_candidate(
    const sim::hill::HillProfile& profile, const EnvironmentZone& zone,
    const std::vector<EnvironmentExclusion>& exclusions,
    double x, double z, double radius) {
    if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(radius) || radius < 0)
        throw std::invalid_argument("Environment candidate must have finite coordinates and radius");
    if (!circle_inside_polygon({x, z}, radius, zone.polygon))
        return EnvironmentPlacementStatus::OutsideZone;
    for (const auto& exclusion : exclusions) {
        if (!circle_intersects_polygon({x, z}, radius, exclusion.polygon)) continue;
        switch (exclusion.kind) {
        case EnvironmentExclusionKind::Course: return EnvironmentPlacementStatus::Course;
        case EnvironmentExclusionKind::Track: return EnvironmentPlacementStatus::Track;
        case EnvironmentExclusionKind::Camera: return EnvironmentPlacementStatus::Camera;
        case EnvironmentExclusionKind::Infrastructure: return EnvironmentPlacementStatus::Infrastructure;
        }
    }
    if (x < profile.landing().min_x() || x > profile.outrun().max_x())
        return EnvironmentPlacementStatus::OutsideZone;
    const double epsilon = .25;
    const double x0 = std::max(profile.landing().min_x(), x - epsilon);
    const double x1 = std::min(profile.outrun().max_x(), x + epsilon);
    const double dx = (environment_height(profile, x1, z) - environment_height(profile, x0, z)) /
                      (x1 - x0);
    const double dy = (environment_height(profile, x, z + epsilon) -
                       environment_height(profile, x, z - epsilon)) / (2 * epsilon);
    if (std::hypot(dx, dy) > .55) return EnvironmentPlacementStatus::GroundSlope;
    return EnvironmentPlacementStatus::Ok;
}

std::vector<EnvironmentTree> scatter_environment_trees(
    const sim::hill::HillProfile& profile, const EnvironmentLayout& layout,
    std::uint32_t seed) {
    std::vector<EnvironmentTree> trees;
    std::set<std::string> zone_ids;
    for (const auto& zone : layout.zones) {
        if (!zone_ids.insert(zone.id).second)
            throw std::invalid_argument("Environment zone IDs must be unique: " + zone.id);
        if (zone.treeCount == 0) continue;
        if (zone.polygon.size() < 3 || !(zone.minTreeHeight > 0) ||
            zone.maxTreeHeight < zone.minTreeHeight)
            throw std::invalid_argument("Invalid environment zone: " + zone.id);
        Point low{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
        Point high{-std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
        for (const auto point : zone.polygon) {
            low = glm::min(low, point);
            high = glm::max(high, point);
        }
        std::mt19937 rng(zone_seed(seed, zone.id));
        const auto unit = [&rng]() { return static_cast<double>(rng()) / 4294967296.; };
        std::uint32_t accepted = 0;
        const std::uint64_t max_attempts = static_cast<std::uint64_t>(zone.treeCount) * 128;
        for (std::uint64_t attempt = 0; accepted < zone.treeCount && attempt < max_attempts; ++attempt) {
            const double x = std::lerp(low.x, high.x, unit());
            const double z = std::lerp(low.y, high.y, unit());
            const double height = std::lerp(zone.minTreeHeight, zone.maxTreeHeight, unit());
            if (evaluate_environment_candidate(profile, zone, layout.exclusions,
                                               x, z, height * .30) != EnvironmentPlacementStatus::Ok)
                continue;
            const auto material = static_cast<std::uint32_t>(
                fnv1a(zone.id + "#" + std::to_string(accepted)) % 4);
            trees.push_back({zone.id, accepted, {x, environment_height(profile, x, z), z},
                             height, material});
            ++accepted;
        }
        if (accepted != zone.treeCount)
            throw std::runtime_error("Cannot place every tree in environment zone: " + zone.id);
    }
    return trees;
}

std::uint64_t environment_tree_hash(const std::vector<EnvironmentTree>& trees) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const auto& tree : trees) {
        hash ^= fnv1a(tree.zoneId);
        hash *= 1099511628211ULL;
        hash_number(hash, tree.index);
        hash_number(hash, static_cast<std::uint64_t>(std::llround(tree.base.x * 1e6)));
        hash_number(hash, static_cast<std::uint64_t>(std::llround(tree.base.y * 1e6)));
        hash_number(hash, static_cast<std::uint64_t>(std::llround(tree.base.z * 1e6)));
        hash_number(hash, static_cast<std::uint64_t>(std::llround(tree.height * 1e6)));
        hash_number(hash, tree.material);
    }
    return hash;
}

} // namespace ski::scene
