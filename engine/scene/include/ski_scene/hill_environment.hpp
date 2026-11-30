#pragma once

#include "ski_sim/hill/hill_profile.hpp"

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ski::scene {

enum class EnvironmentExclusionKind {
    Course,
    Track,
    Camera,
    Infrastructure,
};

struct EnvironmentExclusion {
    EnvironmentExclusionKind kind = EnvironmentExclusionKind::Course;
    std::vector<glm::dvec2> polygon;
};

struct EnvironmentZone {
    std::string id;
    std::vector<glm::dvec2> polygon;
    std::uint32_t treeCount = 0;
    double minTreeHeight = 3.8;
    double maxTreeHeight = 8.6;
};

struct EnvironmentLayout {
    std::vector<EnvironmentZone> zones;
    std::vector<EnvironmentExclusion> exclusions;
};

enum class EnvironmentPlacementStatus {
    Ok,
    OutsideZone,
    Course,
    Track,
    Camera,
    Infrastructure,
    GroundSlope,
};

struct EnvironmentTree {
    std::string zoneId;
    std::uint32_t index = 0;
    glm::dvec3 base{0.0};
    double height = 1.0;
    std::uint32_t material = 0;
};

[[nodiscard]] EnvironmentLayout make_environment_layout(const sim::hill::HillProfile& profile);
[[nodiscard]] double environment_height(const sim::hill::HillProfile& profile, double x, double z);
[[nodiscard]] EnvironmentPlacementStatus evaluate_environment_candidate(
    const sim::hill::HillProfile& profile, const EnvironmentZone& zone,
    const std::vector<EnvironmentExclusion>& exclusions,
    double x, double z, double radius);
[[nodiscard]] std::vector<EnvironmentTree> scatter_environment_trees(
    const sim::hill::HillProfile& profile, const EnvironmentLayout& layout,
    std::uint32_t seed);
[[nodiscard]] std::uint64_t environment_tree_hash(const std::vector<EnvironmentTree>& trees);

} // namespace ski::scene
