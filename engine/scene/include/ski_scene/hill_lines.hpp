#pragma once

#include "ski_sim/hill/hill_profile.hpp"
#include "ski_sim/hill/mesh_data.hpp"

#include <glm/vec3.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace ski::scene {

enum class HillLineOwner {
    Measurement,
    Distance,
    ConstructionPoint,
    HillSize,
    FallLine,
    Target,
};

enum class HillLineStyle {
    Measurement,
    FiveMeter,
    ConstructionPoint,
    HillSize,
    FallLine,
    Target,
};

struct HillLineDescriptor {
    HillLineOwner owner = HillLineOwner::Distance;
    HillLineStyle style = HillLineStyle::FiveMeter;
    std::string label;
    std::optional<double> distance_meters;
    std::optional<double> x;
    float thickness = 0.32f;
    glm::vec3 color{1.f};
    bool full_width = false;
    bool visible = true;
    bool out_of_range_marker = false;
};

enum class HillLinePlacement {
    Ok,
    Hidden,
    Uncalibrated,
    BeforeLanding,
    AfterOutrun,
};

struct HillLineRenderItem {
    HillLinePlacement placement = HillLinePlacement::Hidden;
    sim::hill::MeshData mesh;
    std::optional<double> resolved_x;
    std::size_t overlap_index = 0;
    std::size_t overlap_count = 0;
};

class HillLineRenderer {
public:
    explicit HillLineRenderer(const sim::hill::HillProfile& profile) : profile_(&profile) {}

    [[nodiscard]] std::vector<HillLineRenderItem> render(
        const std::vector<HillLineDescriptor>& descriptors) const;
    [[nodiscard]] HillLineRenderItem render_line(
        const std::vector<HillLineDescriptor>& descriptors, std::size_t index) const;

private:
    [[nodiscard]] std::vector<HillLineRenderItem> render_impl(
        const std::vector<HillLineDescriptor>& descriptors,
        std::optional<std::size_t> only_index) const;
    const sim::hill::HillProfile* profile_;
};

class HillLineManager {
public:
    HillLineManager(const sim::hill::HillDefinition& definition,
                    const sim::hill::HillProfile& profile);

    [[nodiscard]] const std::vector<HillLineDescriptor>& descriptors() const noexcept {
        return descriptors_;
    }
    [[nodiscard]] std::size_t target_index() const noexcept { return descriptors_.size() - 1; }
    [[nodiscard]] std::vector<HillLineRenderItem> render_all() const;
    [[nodiscard]] HillLineRenderItem render_line(std::size_t index) const;

    void set_target_distance(double distance_meters);
    void set_target_visible(bool visible) noexcept;
    void clear_target() noexcept { set_target_visible(false); }

private:
    std::vector<HillLineDescriptor> descriptors_;
    HillLineRenderer renderer_;
};

} // namespace ski::scene
