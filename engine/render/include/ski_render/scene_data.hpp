#pragma once

#include "ski_sim/hill/mesh_data.hpp"

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>

#include <cstdint>
#include <map>
#include <stdexcept>
#include <vector>

namespace ski::render {

struct Material {
    glm::vec4 tint{1.f};
    glm::vec4 atlas_rect{0.f, 0.f, 1.f, 1.f};
};

struct Instance {
    glm::mat4 transform{1.f};
    std::uint32_t material = 0;
};

struct InstanceBatch {
    sim::hill::MeshData mesh;
    std::vector<Instance> instances;
};

struct SkinInfluence {
    std::array<std::uint16_t,4> joints{};
    glm::vec4 weights{};
};
struct AthletePose {
    std::array<glm::mat4,14> bones{};
    bool takeoff_cue = false;
};
struct SceneData {
    sim::hill::MeshData athlete;
    std::vector<SkinInfluence> skin;
    AthletePose athlete_pose;
    sim::hill::MeshData terrain;
    std::vector<sim::hill::MeshData> markings;
    std::vector<Material> materials;
    std::vector<InstanceBatch> instance_batches;
};

struct InstanceDraw {
    std::uint32_t batch = 0;
    std::uint32_t material = 0;
    std::uint32_t first_instance = 0;
    std::uint32_t instance_count = 0;
};

inline std::vector<InstanceDraw> plan_instance_draws(const SceneData& scene) {
    std::vector<InstanceDraw> draws;
    std::uint64_t first_instance = 0;
    for (std::size_t batch_index = 0; batch_index < scene.instance_batches.size(); ++batch_index) {
        const auto& batch = scene.instance_batches[batch_index];
        if (batch.instances.empty()) continue;
        if (batch.mesh.indices.empty()) throw std::invalid_argument("Instanced batch has no indices");
        if (batch_index > UINT32_MAX || batch.instances.size() > UINT32_MAX - first_instance)
            throw std::length_error("Instance draw exceeds the 32-bit range");
        std::map<std::uint32_t, std::uint32_t> counts;
        for (const auto& instance : batch.instances) {
            if (instance.material >= scene.materials.size())
                throw std::out_of_range("Instance material index is out of range");
            ++counts[instance.material];
        }
        for (const auto& [material, count] : counts) {
            draws.push_back({static_cast<std::uint32_t>(batch_index), material,
                             static_cast<std::uint32_t>(first_instance), count});
            first_instance += count;
        }
    }
    return draws;
}

inline std::uint32_t scene_draw_call_count(const SceneData& scene) {
    std::uint32_t count = scene.terrain.indices.empty() ? 0u : 1u;
    for (const auto& marking : scene.markings)
        if (!marking.indices.empty()) ++count;
    if (!scene.athlete.indices.empty()) ++count;
    return count + static_cast<std::uint32_t>(plan_instance_draws(scene).size());
}

} // namespace ski::render
