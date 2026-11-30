#pragma once

#include "ski_render/scene_data.hpp"
#include "ski_sim/physics/jump_sim.hpp"

namespace ski::scene {

// One shared cube mesh, instanced for skis, body segments and helmet.
struct JumperModel {
    std::size_t batch;
    std::uint32_t firstMaterial;
};

JumperModel add_jumper(render::SceneData& scene);
std::vector<render::Instance> pose_jumper(const JumperModel& model,
    const sim::physics::JumpSnapshot& snapshot, bool show_cue);

} // namespace ski::scene
