#pragma once

#include "ski_sim/hill/hill_profile.hpp"
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <array>
#include <cstdint>

namespace ski::sim::hill {
struct MeshVertex {
    glm::vec3 position, normal;
    glm::vec2 uv; // across the full width [0,1], then longitudinal x in metres
    glm::vec3 color{1.f};
    float packed_snow = 0.f; // Grooming detail in the render material.
};

enum class Surface { Inrun, Takeoff, Landing, Outrun };
struct IndexRange { std::uint32_t first{}, count{}; };
struct MeshData {
    std::vector<MeshVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::array<IndexRange, 4> surfaces{};
};

MeshData tessellate(const HillProfile& profile, double step = 0.5);
} // namespace ski::sim::hill
