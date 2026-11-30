#pragma once

#include "ski_sim/hill/mesh_data.hpp"

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>

#include <cstdint>
#include <map>
#include <stdexcept>
#include <vector>

namespace ski::render {

struct SceneData {
    sim::hill::MeshData terrain;
    std::vector<sim::hill::MeshData> markings;
};

inline std::uint32_t scene_draw_call_count(const SceneData& scene) {
    std::uint32_t count = scene.terrain.indices.empty() ? 0u : 1u;
    for (const auto& marking : scene.markings)
        if (!marking.indices.empty()) ++count;
    return count;
}

} // namespace ski::render
