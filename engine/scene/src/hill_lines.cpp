#include "ski_scene/hill_lines.hpp"
#include "mesh_builders.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace ski::scene {
namespace {

using detail::V;
using sim::hill::DistanceQueryStatus;
using sim::hill::MeshData;

MeshData stripe(const sim::hill::HillProfile& profile, double x, float thickness,
                V color, bool full_width, float height) {
    MeshData mesh;
    const double lo = std::max(profile.landing().min_x(), x - thickness * .5);
    const double hi = std::min(profile.outrun().max_x(), x + thickness * .5);
    const auto a = detail::ground(profile, lo).sample(lo);
    const auto b = detail::ground(profile, hi).sample(hi);
    for (const int side : {-1, 1}) {
        const double w0 = side * a.width * .5;
        const double w1 = side * b.width * .5;
        const double inner = full_width ? 0. : .73;
        const auto a0 = detail::pt(a, height, w0 * inner);
        const auto a1 = detail::pt(a, height, w0);
        const auto b0 = detail::pt(b, height, w1 * inner);
        const auto b1 = detail::pt(b, height, w1);
        if (side > 0)
            detail::face(mesh, a0, a1, b1, b0, color);
        else
            detail::face(mesh, a1, a0, b0, b1, color);
    }
    return mesh;
}

MeshData twig_line(const sim::hill::HillProfile& profile, double x, V color, float height) {
    MeshData mesh;
    const auto at = detail::ground(profile, x).sample(x);
    const int count = std::max(1, static_cast<int>(std::floor(at.width / .9)));
    const double spacing = at.width / count;
    constexpr float half = .095f;
    for (int i = 0; i < count; ++i) {
        const double z = -at.width * .5 + (i + .5) * spacing;
        const V centre = detail::pt(at, height, z);
        detail::face(mesh, centre + V{-half, 0, 0}, centre + V{0, 0, half},
                     centre + V{half, 0, 0}, centre + V{0, 0, -half}, color);
    }
    return mesh;
}

MeshData out_of_range_marker(const sim::hill::HillProfile& profile, bool after, V color) {
    const double x = after ? profile.outrun().max_x() : profile.landing().min_x();
    const auto at = detail::ground(profile, x).sample(x);
    const V foot = detail::pt(at, 0., at.width * .5 + 1.5);
    MeshData mesh;
    const V steel{.09f, .17f, .22f};
    const V white{.93f, .96f, 1.f};
    detail::box(mesh, foot, {.16f, 1.5f, .16f}, steel);
    detail::box(mesh, foot + V(0, 1.35f, 0), {1.2f, 1.2f, .18f}, color);
    detail::box(mesh, foot + V(0, 1.85f, .11f), {.16f, .45f, .05f}, white);
    detail::box(mesh, foot + V(0, 1.58f, .11f), {.16f, .16f, .05f}, white);
    return mesh;
}

HillLineDescriptor make_line(HillLineOwner owner, HillLineStyle style, std::string label,
                             double distance, float thickness, V color, bool full_width) {
    HillLineDescriptor line;
    line.owner = owner;
    line.style = style;
    line.label = std::move(label);
    line.distance_meters = distance;
    line.thickness = thickness;
    line.color = color;
    line.full_width = full_width;
    return line;
}

} // namespace

std::vector<HillLineRenderItem> HillLineRenderer::render(
    const std::vector<HillLineDescriptor>& descriptors) const {
    return render_impl(descriptors, std::nullopt);
}

HillLineRenderItem HillLineRenderer::render_line(
    const std::vector<HillLineDescriptor>& descriptors, std::size_t index) const {
    if (index >= descriptors.size()) throw std::out_of_range("Hill line index is out of range");
    auto items = render_impl(descriptors, index);
    return std::move(items[index]);
}

std::vector<HillLineRenderItem> HillLineRenderer::render_impl(
    const std::vector<HillLineDescriptor>& descriptors,
    std::optional<std::size_t> only_index) const {
    std::vector<HillLineRenderItem> items(descriptors.size());
    const double start = profile_->landing().min_x();
    const double end = profile_->outrun().max_x();
    for (std::size_t i = 0; i < descriptors.size(); ++i) {
        const auto& line = descriptors[i];
        auto& item = items[i];
        if (line.distance_meters.has_value() == line.x.has_value())
            throw std::invalid_argument("A hill line needs exactly one metric coordinate");
        if (!line.visible) {
            item.placement = HillLinePlacement::Hidden;
            continue;
        }
        if (line.x) {
            if (!std::isfinite(*line.x))
                throw std::invalid_argument("Hill line x coordinate must be finite");
            if (*line.x < start)
                item.placement = HillLinePlacement::BeforeLanding;
            else if (*line.x > end)
                item.placement = HillLinePlacement::AfterOutrun;
            else {
                item.placement = HillLinePlacement::Ok;
                item.resolved_x = *line.x;
            }
        } else {
            const auto target = profile_->cross_section_at_distance(*line.distance_meters);
            switch (target.status) {
            case DistanceQueryStatus::Ok:
                item.placement = HillLinePlacement::Ok;
                item.resolved_x = target.x;
                break;
            case DistanceQueryStatus::Uncalibrated:
                item.placement = HillLinePlacement::Uncalibrated;
                break;
            case DistanceQueryStatus::BeforeLanding:
                item.placement = HillLinePlacement::BeforeLanding;
                break;
            case DistanceQueryStatus::AfterOutrun:
                item.placement = HillLinePlacement::AfterOutrun;
                break;
            }
        }
        if ((!only_index || i == *only_index) && line.out_of_range_marker &&
            (item.placement == HillLinePlacement::BeforeLanding ||
             item.placement == HillLinePlacement::AfterOutrun)) {
            item.mesh = out_of_range_marker(*profile_, item.placement == HillLinePlacement::AfterOutrun,
                                            line.color);
        }
    }

    for (std::size_t i = 0; i < descriptors.size(); ++i) {
        if (only_index && i != *only_index) continue;
        if (items[i].placement != HillLinePlacement::Ok) continue;
        for (std::size_t j = 0; j < descriptors.size(); ++j) {
            if (items[j].placement != HillLinePlacement::Ok ||
                std::abs(*items[i].resolved_x - *items[j].resolved_x) > 1e-6)
                continue;
            ++items[i].overlap_count;
            if (j < i) ++items[i].overlap_index;
        }
        const auto& line = descriptors[i];
        const float height = .065f + .018f * static_cast<float>(items[i].overlap_index);
        items[i].mesh = line.style == HillLineStyle::FallLine
            ? twig_line(*profile_, *items[i].resolved_x, line.color, height)
            : stripe(*profile_, *items[i].resolved_x, line.thickness,
                     line.color, line.full_width, height);
    }
    return items;
}

HillLineManager::HillLineManager(const sim::hill::HillDefinition& definition,
                                 const sim::hill::HillProfile& profile)
    : renderer_(profile) {
    const V steel{.09f, .17f, .22f};
    const V red{.92f, .045f, .05f};
    const V blue{.018f, .27f, .76f};
    const V yellow{1.f, .78f, .04f};
    for (const auto& marker : definition.measuredMarkers) {
        auto line = make_line(HillLineOwner::Measurement, HillLineStyle::Measurement,
                              "Measured " + std::to_string(static_cast<int>(marker.distanceMeters)) + " m",
                              marker.distanceMeters, .36f, steel, false);
        line.distance_meters.reset();
        line.x = marker.x;
        descriptors_.push_back(std::move(line));
    }
    for (int distance = 5; distance <= definition.hs + 10; distance += 5)
        descriptors_.push_back(make_line(HillLineOwner::Distance, HillLineStyle::FiveMeter,
                                         std::to_string(distance) + " m", distance,
                                         .32f, blue, false));
    descriptors_.push_back(make_line(HillLineOwner::ConstructionPoint, HillLineStyle::ConstructionPoint,
                                     "K", definition.k, .22f, red, true));
    descriptors_.push_back(make_line(HillLineOwner::HillSize, HillLineStyle::HillSize,
                                     "HS", definition.hs, .22f, blue, true));
    if (!profile.has_distance_calibration() && !definition.measuredMarkers.empty()) {
        const auto marker = definition.measuredMarkers.front();
        for (const auto owner : {HillLineOwner::ConstructionPoint, HillLineOwner::HillSize}) {
            const double distance = owner == HillLineOwner::ConstructionPoint ? definition.k : definition.hs;
            if (marker.distanceMeters != distance) continue;
            auto& line = *std::ranges::find_if(descriptors_, [owner](const auto& candidate) {
                return candidate.owner == owner;
            });
            line.distance_meters.reset();
            line.x = marker.x;
        }
    }

    HillLineDescriptor fall;
    // Authored winter venues carry their own fixed distance paint and twigs.
    // Keep descriptor indices stable for competition and target updates.
    if (definition.environment && !definition.environment->winterScene.empty())
        for (auto& line : descriptors_) line.visible = false;
    fall.owner = HillLineOwner::FallLine;
    fall.style = HillLineStyle::FallLine;
    fall.label = "Fall line";
    fall.x = 0.;
    fall.thickness = .6f;
    fall.color = V{.035f, .12f, .07f};
    fall.full_width = true;
    const auto fall_x = definition.reference ? definition.reference->fallLineX
        : std::optional{std::lerp(profile.outrun().min_x(), profile.outrun().max_x(), .65)};
    fall.visible = fall_x.has_value();
    if (fall_x) fall.x = *fall_x;
    descriptors_.push_back(std::move(fall));

    auto target = make_line(HillLineOwner::Target, HillLineStyle::Target,
                            "Target", 0., .48f, yellow, true);
    target.visible = false;
    target.out_of_range_marker = true;
    descriptors_.push_back(std::move(target));
}

std::vector<HillLineRenderItem> HillLineManager::render_all() const {
    return renderer_.render(descriptors_);
}

HillLineRenderItem HillLineManager::render_line(std::size_t index) const {
    return renderer_.render_line(descriptors_, index);
}

void HillLineManager::set_target_distance(double distance_meters) {
    if (!std::isfinite(distance_meters))
        throw std::invalid_argument("Target distance must be finite");
    auto& target = descriptors_[target_index()];
    target.distance_meters = distance_meters;
    target.x.reset();
    target.visible = true;
}

void HillLineManager::set_target_visible(bool visible) noexcept {
    descriptors_[target_index()].visible = visible;
}

} // namespace ski::scene
