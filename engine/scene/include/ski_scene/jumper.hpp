#pragma once
#include "ski_render/scene_data.hpp"
#include "ski_scene/start_seat.hpp"
#include "ski_sim/physics/jump_sim.hpp"
#include <filesystem>

namespace ski::scene {

enum AthleteBone : unsigned { Pelvis, Head, LThigh, LShin, LBoot, LSki, LArm, LForearm,
                               RThigh, RShin, RBoot, RSki, RArm, RForearm, BoneCount };
struct JumperModel {
    std::array<glm::mat4,BoneCount> inverse_bind;
    glm::vec3 seat_top{};
    float gate_x{};
    float seated_hip_height = .10f;
};

JumperModel add_jumper(render::SceneData& scene, const std::filesystem::path& asset,
                       const StartSeat& seat, const sim::physics::JumpSnapshot& gate);
render::AthletePose pose_jumper(const JumperModel& model, const sim::physics::JumpSnapshot& snapshot, bool cue);
} // namespace ski::scene
