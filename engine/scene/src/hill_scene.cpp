#include "ski_scene/hill_scene.hpp"
#include <glm/geometric.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <stdexcept>

namespace ski::scene {
namespace {
using namespace sim::hill;
using V = glm::vec3;
const V snow{0.83, 0.91, 0.98}, ice{0.38, 0.67, 0.8}, steel{0.09, 0.17, 0.22};
const V timber{0.44, 0.23, 0.11}, red{0.92, 0.045, 0.05}, blue{0.018, 0.27, 0.76};
const V pine{0.045, 0.22, 0.16}, rock{0.22, 0.31, 0.34};

void face(MeshData& m, V a, V b, V c, V d, V color) {
    auto cross = glm::cross(b - a, c - a);
    if (glm::dot(cross, cross) == 0)
        return;
    auto n = glm::normalize(cross);
    if (m.vertices.size() > UINT32_MAX - 4 || m.indices.size() > UINT32_MAX - 6)
        throw std::length_error("Hill scenery exceeds mesh limits");
    auto i = static_cast<std::uint32_t>(m.vertices.size());
    for (auto p : {a, b, c, d})
        m.vertices.push_back({p, n, {}, color});
    m.indices.insert(m.indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
}

void box(MeshData& m, V base, V size, V color) {
    V x{size.x, 0, 0}, y{0, size.y, 0}, z{0, 0, size.z};
    V a = base - (x + z) * 0.5f;
    face(m, a + y, a + y + z, a + x + y + z, a + x + y, color);
    face(m, a + z, a + x + z, a + x + y + z, a + y + z, color);
    face(m, a + x, a, a + y, a + x + y, color);
    face(m, a, a + z, a + y + z, a + y, color);
    face(m, a + x + z, a + x, a + x + y, a + x + y + z, color);
    face(m, a, a + x, a + x + z, a + z, color);
}

void tree(MeshData& m, V base, float h) {
    box(m, base, {h * .09f, h * .32f, h * .09f}, timber);
    for (int tier = 0; tier < 3; ++tier) {
        float radius = h * (.28f - .06f * tier);
        V centre = base + V(0, h * (.18f + .22f * tier), 0);
        V top = centre + V(0, h * .4f, 0);
        for (int side = 0; side < 6; ++side) {
            const auto corner = [&](int i) {
                float a = i * 1.04719755f;
                return centre + V(radius * std::cos(a), 0, radius * std::sin(a));
            };
            // Two sloping faces form each tier, capped with a dusting of snow.
            V a = corner(side + 1), b = corner(side);
            V u = glm::mix(a, top, .64f), v = glm::mix(b, top, .64f);
            face(m, a, b, v, u, pine * (.85f + .13f * tier));
            face(m, u, v, top, top, snow);
        }
    }
}

V pt(const ProfilePoint& p, double y, double z) { return {p.x, p.y + y, z}; }

void longitudinal(MeshData& m, const HermiteSpline& spline, bool inrun) {
    auto a = spline.knots().front();
    for (const auto& knot : spline.knots()) {
        const double start = a.x;
        const int count = static_cast<int>(std::ceil(knot.x - start));
        for (int i = 1; i <= count; ++i) {
            const auto b = spline.sample(std::lerp(start, knot.x, double(i) / count));
            for (int side : {-1, 1}) {
                const double za = side * a.width * .5, zb = side * b.width * .5;
                // Vertical fascia and the snow-covered ground outside the course.
                double apron = inrun ? 1.3 : 14.;
                double drop = inrun ? .65 : .3;
                auto innerA = pt(a, -drop, za), outerA = pt(a, -drop, za + side * apron);
                auto innerB = pt(b, -drop, zb), outerB = pt(b, -drop, zb + side * apron);
                if (side > 0)
                    face(m, innerA, outerA, outerB, innerB, snow * .84f);
                else
                    face(m, outerA, innerA, innerB, outerB, snow * .84f);
                face(m, pt(a, -drop, za), pt(b, -drop, zb), pt(b, .18, zb), pt(a, .18, za),
                     inrun ? steel : blue);
                if (!inrun) {
                    face(m, pt(a, -drop, za + side * apron), pt(b, -drop, zb + side * apron),
                         pt(b, -3, zb + side * (apron - 1)), pt(a, -3, za + side * (apron - 1)), rock);
                } else {
                    double centre = side * std::min(.42, a.width * .22);
                    double next = side * std::min(.42, b.width * .22);
                    face(m, pt(a, .035, centre - .1), pt(a, .035, centre + .1), pt(b, .035, next + .1),
                         pt(b, .035, next - .1), steel);
                }
            }
            a = b;
        }
    }
}

const HermiteSpline& ground(const HillProfile& p, double x) {
    return x <= p.landing().max_x() ? p.landing() : p.outrun();
}

MeshData stripe(const HillProfile& p, double x, double thickness, V color, bool full) {
    MeshData mesh;
    double lo = std::max(p.landing().min_x(), x - thickness * .5);
    double hi = std::min(p.outrun().max_x(), x + thickness * .5);
    const auto a = ground(p, lo).sample(lo), b = ground(p, hi).sample(hi);
    for (int side : {-1, 1}) {
        double w0 = side * a.width * .5, w1 = side * b.width * .5;
        double inner = full ? 0. : .73;
        auto a0 = pt(a, .065, w0 * inner), a1 = pt(a, .065, w0);
        auto b0 = pt(b, .065, w1 * inner), b1 = pt(b, .065, w1);
        if (side > 0)
            face(mesh, a0, a1, b1, b0, color);
        else
            face(mesh, a1, a0, b0, b1, color);
    }
    return mesh;
}

// Simple piste signs, readable from the side camera even without a UI overlay.
void sign(MeshData& mesh, const HillProfile& p, double x, bool hs) {
    const auto at = ground(p, x).sample(x);
    const V foot = pt(at, -.3, (hs ? -1 : 1) * (at.width * .5 + 1));
    const V ink = hs ? blue : red;
    const float pixel = .46f;
    const float width = (hs ? 8 : 4) * pixel;
    box(mesh, foot, {.23, 2, .23}, steel);
    box(mesh, foot + V(0, 1.8, 0), {width + .35f, 6 * pixel, .24}, ink);
    const std::array<unsigned, 5> rows =
        hs ? std::array<unsigned, 5>{0x57, 0x54, 0x77, 0x51, 0x57} : std::array<unsigned, 5>{5, 6, 4, 6, 5};
    const int columns = hs ? 7 : 3;
    for (int row = 0; row < 5; ++row)
        for (int col = 0; col < columns; ++col) {
            if (!(rows[row] & (1u << (columns - 1 - col))))
                continue;
            V pos = foot + V((col - (columns - 1) * .5f) * pixel, 1.8f + (4.5f - row) * pixel, .14f);
            box(mesh, pos, {pixel, pixel, .04}, snow);
        }
}

void tower(MeshData& m, V base, float height) {
    for (float x : {-1.4f, 1.4f})
        for (float z : {-1.f, 1.f})
            box(m, base + V(x, 0, z), {.26, height, .26}, steel);
    for (float y = 2; y < height; y += 2.5f)
        box(m, base + V(0, y, 0), {3, .16, 2.2}, timber);
    box(m, base + V(0, height, 0), {4, 2.3, 3}, timber);
    box(m, base + V(0, height + .75, 1.52), {3.5, .95, .08}, ice);
    box(m, base + V(0, height + 2.3, 0), {4.5, .35, 3.5}, snow);
}

void markings(render::SceneData& scene, const HillDefinition& def, const HillProfile& p) {
    for (const auto& marker : def.measuredMarkers)
        scene.markings.push_back(stripe(p, marker.x, .36, steel, false));
    // Invert the same calibrated map used to score contacts (including its end extensions).
    if (def.measuredMarkers.size() >= 2 ||
        (!def.measuredMarkers.empty() && def.measuredMarkers.front().x > 0 &&
         def.measuredMarkers.front().distanceMeters > 0)) {
        double start = p.landing().min_x(), end = p.outrun().max_x();
        double low = p.distance_at_contact(start), high = p.distance_at_contact(end);
        const auto mark = [&](double distance, double width, V color, bool full) {
            if (distance < low || distance > high)
                return;
            double a = start, b = end;
            for (int i = 0; i < 50; ++i) {
                double mid = std::midpoint(a, b);
                if (p.distance_at_contact(mid) < distance)
                    a = mid;
                else
                    b = mid;
            }
            scene.markings.push_back(stripe(p, b, width, color, full));
            if (full)
                sign(scene.terrain, p, b, distance == def.hs);
        };
        for (int i = 1; i <= std::min(high / 5., def.hs / 5. + 2); ++i)
            mark(5. * i, .32, blue, false);
        mark(def.k, .95, red, true);
        mark(def.hs, .95, blue, true);
    } else if (!def.measuredMarkers.empty()) {
        auto marker = def.measuredMarkers.front();
        if (marker.distanceMeters == def.k)
            scene.markings.push_back(stripe(p, marker.x, .95, red, true));
        if (marker.distanceMeters == def.hs)
            scene.markings.push_back(stripe(p, marker.x, .95, blue, true));
    }
    const auto fall_line = def.reference ? def.reference->fallLineX :
        std::optional{std::lerp(p.outrun().min_x(), p.outrun().max_x(), .65)};
    if (fall_line)
        scene.markings.push_back(stripe(p, *fall_line, .6, red, true));
}

} // namespace

render::SceneData build_hill_scene(const sim::hill::HillDefinition& def, const sim::hill::HillProfile& p,
                                   std::uint32_t seed) {
    render::SceneData scene;
    auto& mesh = scene.terrain;
    mesh = tessellate(p);
    for (auto& vertex : mesh.vertices)
        vertex.color = vertex.position.x < 0 ? ice : snow;
    longitudinal(mesh, p.inrun(), true);
    longitudinal(mesh, p.landing(), false);
    longitudinal(mesh, p.outrun(), false);
    markings(scene, def, p);
    for (const auto& gate : def.gates) {
        auto at = p.inrun().sample(p.inrun_x_at_s(gate.sInrunMeters));
        box(mesh, pt(at, .4, 0), {.3, .25, at.width}, timber);
    }
    const auto& in = p.inrun();
    for (double x = in.min_x(); x < in.max_x(); x += 1.25) {
        const auto at = in.sample(x);
        box(mesh, pt(at, -.62, -at.width * .5 - .65), {1.24, .3, 1.2}, timber);
    }
    const double base = p.landing().knots().front().y - 1.;
    // Snow and exposed rock below the elevated inrun carry the steel supports.
    const auto foothill = [&](double x) { return std::lerp(base, in.sample(x).y, .40) - .25; };
    for (double x = in.min_x(); x < in.max_x(); x += 2.) {
        double next = std::min(x + 2., in.max_x());
        const double y = foothill(x), ny = foothill(next);
        face(mesh, {x, y, -11}, {x, y, 11}, {next, ny, 11}, {next, ny, -11}, snow * .84f);
        face(mesh, {x, y, 11}, {x, y - 4, 10}, {next, ny - 4, 10}, {next, ny, 11}, rock);
        face(mesh, {x, y, -11}, {next, ny, -11}, {next, ny - 4, -10}, {x, y - 4, -10}, rock);
        if (x == in.min_x())
            face(mesh, {x, y, -11}, {x, y - 4, -10}, {x, y - 4, 10}, {x, y, 11}, rock);
    }
    for (double x = in.min_x(); x < in.max_x(); x += 5.) {
        const auto at = in.sample(x);
        const double h = at.y - foothill(x);
        if (h > 0)
            for (int side : {-1, 1})
                box(mesh, {x, foothill(x), side * at.width * .42}, {.48, h, .48}, steel);
    }
    const auto& landing = p.landing();
    // Safety net, with upright posts and crossed strands on the far side.
    for (double x = landing.min_x(); x < landing.max_x(); x += 3.) {
        auto a = landing.sample(x), b = landing.sample(std::min(x + 3., landing.max_x()));
        double za = -a.width * .5 - .5, zb = -b.width * .5 - .5;
        box(mesh, pt(a, -.3, za), {.13, 1.9, .13}, steel);
        for (double y : {.2, .65, 1.1}) {
            face(mesh, pt(a, y, za), pt(b, y + .4, zb), pt(b, y + .48, zb), pt(a, y + .08, za), red);
            face(mesh, pt(a, y + .4, za), pt(b, y, zb), pt(b, y + .08, zb), pt(a, y + .48, za), red);
        }
    }
    auto at = landing.sample(std::lerp(landing.min_x(), landing.max_x(), .41));
    tower(mesh, pt(at, -.3, -at.width * .5 - 4), 5);
    const auto stand = p.outrun().sample(std::midpoint(p.outrun().min_x(), p.outrun().max_x()));
    for (int row = 0; row < 6; ++row) {
        V foot = pt(stand, -.6, -stand.width * .5 - 2. - row * 1.3);
        float h = .65f + row * .65f;
        box(mesh, foot, {12, h, 1.35}, steel);
        box(mesh, foot + V(0, h, 0), {12, .22, 1.36}, timber);
    }
    scene.materials = {
        {{1.f, 1.f, 1.f, 1.f}, {0.f, 0.f, .5f, .5f}},
        {{.93f, .98f, 1.f, 1.f}, {.5f, 0.f, .5f, .5f}},
        {{1.f, .97f, .90f, 1.f}, {0.f, .5f, .5f, .5f}},
        {{.90f, 1.f, .93f, 1.f}, {.5f, .5f, .5f, .5f}},
    };
    render::InstanceBatch trees;
    tree(trees.mesh, V(0), 1.f);
    std::mt19937 rng(seed);
    const auto unit = [&]() { return static_cast<double>(rng()) / 4294967296.; };
    for (int i = 0; i < 38; ++i) {
        auto x = std::lerp(landing.min_x(), p.outrun().max_x(), (i + unit()) / 38.);
        auto point = ground(p, x).sample(x);
        double z = point.width * .5 + 8. + unit() * 5.;
        // Leave a clear sightline along the near edge.
        if (i % 5 != 0)
            z = -z;
        if (z < 0 && std::abs(x - stand.x) < 7)
            continue;
        const float height = 3.8f + static_cast<float>(unit()) * 4.8f;
        const auto transform = glm::scale(glm::translate(glm::mat4(1.f), pt(point, -.3, z)),
                                          V(height));
        trees.instances.push_back({transform, static_cast<std::uint32_t>(i % scene.materials.size())});
    }
    scene.instance_batches.push_back(std::move(trees));
    return scene;
}
} // namespace ski::scene
