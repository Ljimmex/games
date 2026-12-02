#include "ski_scene/jumper.hpp"
#include "mesh_builders.hpp"

#include <glm/ext/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace ski::scene {

JumperModel add_jumper(render::SceneData& scene) {
    JumperModel model{scene.instance_batches.size(), static_cast<std::uint32_t>(scene.materials.size())};
    for (glm::vec4 color : {glm::vec4{.95, .18, .06, 1}, glm::vec4{.10, .15, .26, 1},
                            glm::vec4{1, .84, .25, 1}, glm::vec4{.15, 1, .25, 1}})
        scene.materials.push_back({color});
    auto& batch = scene.instance_batches.emplace_back();
    detail::box(batch.mesh, {0, -.5, 0}, {1, 1, 1}, {1, 1, 1});
    return model;
}

std::vector<render::Instance> pose_jumper(const JumperModel& model,
        const sim::physics::JumpSnapshot& snapshot, bool show_cue) {
    using V = glm::vec3;
    const auto& pose = snapshot.pose;
    const bool fallen = snapshot.state == sim::physics::JumpState::Fall;
    const bool flying = snapshot.state == sim::physics::JumpState::Takeoff ||
                        snapshot.state == sim::physics::JumpState::Flight;
    const float extension = fallen ? 0.f : static_cast<float>(pose.extension);
    // Angles in the ski frame. Extend from the crouch into a forward lean
    // at the ankles and hips, keeping each limb attached at its joint.
    const float upright = .5f * (1.f + static_cast<float>(snapshot.pitch));
    const float shin_target = flying ? std::lerp(.40f, 1.40f, upright) : 1.40f;
    const float thigh_target = flying ? std::lerp(.35f, 1.89f, upright) : 1.89f;
    const float torso_target = flying ? std::lerp(.08f, 1.20f, upright) : .94f;
    const float torso_angle = fallen ? -.40f : std::lerp(.40f, torso_target, extension);
    auto root = glm::translate(glm::mat4{1}, V(snapshot.position));
    if (flying) {
        const auto& v = snapshot.velocity;
        const float heading = static_cast<float>(std::atan2(-v.z, std::max(1.0, v.x)));
        root = glm::rotate(root, heading, V{0, 1, 0});
    }
    root = glm::rotate(root, static_cast<float>(pose.skiPitch), V{0, 0, 1});
    root = glm::rotate(root, static_cast<float>(pose.bank), V{1, 0, 0});
    std::vector<render::Instance> parts;
    parts.reserve(14);
    const auto box = [&](glm::mat4 frame, V size, unsigned material) {
        parts.push_back({glm::scale(frame, size), model.firstMaterial + material});
    };
    // Place a segment from its proximal joint and return the distal joint.
    const auto limb = [&](V joint, float angle, float length, float thickness, float width, unsigned material) {
        const V axis{std::cos(angle), std::sin(angle), 0};
        auto frame = glm::translate(root, joint + axis * (length * .5f));
        box(glm::rotate(frame, angle, V{0, 0, 1}), {length, thickness, width}, material);
        return joint + axis * length;
    };
    for (float side : {-1.f, 1.f}) {
        const V ankle{side * .5f * static_cast<float>(pose.footStagger), .13, side * .14f};
        auto ski = glm::translate(root, V{ankle.x, .065, ankle.z});
        ski = glm::rotate(ski, -side * static_cast<float>(pose.skiSpread), V{0, 1, 0});
        box(glm::translate(ski, V{.20, 0, 0}), {2.45, .05, .105}, show_cue ? 3 : 2);
        box(glm::translate(root, ankle), {.29, .14, .12}, 1);
        float shin_angle = std::lerp(.72f, shin_target, extension);
        float thigh_angle = std::lerp(2.92f, thigh_target, extension);
        if (ankle.x != 0.f) {
            // Bend each knee to reach the original hip from the staggered boot.
            const float dx = .43f * std::cos(shin_angle) + .45f * std::cos(thigh_angle) - ankle.x;
            const float dy = .43f * std::sin(shin_angle) + .45f * std::sin(thigh_angle);
            const float length = std::hypot(dx, dy);
            const float cosine = (length * length + .43f * .43f - .45f * .45f) / (.86f * length);
            shin_angle = std::atan2(dy, dx) - std::acos(std::clamp(cosine, -1.f, 1.f));
            thigh_angle = std::atan2(dy - .43f * std::sin(shin_angle), dx - .43f * std::cos(shin_angle));
        }
        const V knee = limb(ankle, shin_angle, .43f, .13f, .13f, 1);
        const V hip = limb(knee, thigh_angle, .45f, .16f, .15f, 0);
        const V shoulder = hip + V{std::cos(torso_angle), std::sin(torso_angle), 0} * .54f;
        if (side < 0) {
            V centre = hip;
            centre.z = 0;
            const auto neck = limb(centre, torso_angle, .54f, .24f, .32f, 0);
            box(glm::translate(root, neck + V{.08, .10, 0}), {.24, .24, .23}, 2);
        }
        const V elbow = limb(shoulder, -2.80f + extension * .28f, .29f, .10f, .10f, 0);
        limb(elbow, -2.10f - extension * .55f, .26f, .09f, .09f, 1);
    }
    return parts;
}
} // namespace ski::scene
