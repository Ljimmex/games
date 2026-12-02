#include "ski_scene/jumper.hpp"
#include "mesh_builders.hpp"

#include <glm/ext/matrix_transform.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

namespace ski::scene {
namespace {

using V = detail::V;

// Unit capsule along +x: radius .5, shaft from -.5 to +.5, rounded caps, and a
// total length of 2 so instances can be scaled straight to their real size.
void add_capsule(sim::hill::MeshData& mesh, int segments, int cap_rings, int shaft_rings) {
    constexpr float pi = 3.14159265358979f, r = .5f, h = .5f;
    std::vector<std::pair<float, float>> rings;
    rings.reserve(static_cast<std::size_t>(2 * cap_rings + shaft_rings + 2));
    for (int i = 0; i <= cap_rings; ++i) {
        const float a = pi * .5f * static_cast<float>(i) / cap_rings;
        rings.emplace_back(-h - r * std::cos(a), r * std::sin(a));
    }
    for (int i = 1; i <= shaft_rings; ++i)
        rings.emplace_back(-h + 2.f * h * static_cast<float>(i) / shaft_rings, r);
    for (int i = 1; i <= cap_rings; ++i) {
        const float a = pi * .5f * static_cast<float>(i) / cap_rings;
        rings.emplace_back(h + r * std::sin(a), r * std::cos(a));
    }
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    const int columns = segments + 1;
    for (std::size_t i = 0; i < rings.size(); ++i) {
        const auto [x, radius] = rings[i];
        const float v = static_cast<float>(i) / static_cast<float>(rings.size() - 1);
        for (int j = 0; j <= segments; ++j) {
            const float u = static_cast<float>(j) / segments;
            const float theta = 2.f * pi * u;
            const V position{x, radius * std::cos(theta), radius * std::sin(theta)};
            const V normal = glm::normalize(position - V{std::clamp(x, -h, h), 0.f, 0.f});
            mesh.vertices.push_back({position, normal, {u, v}, {1.f, 1.f, 1.f}, 0.f});
        }
    }
    for (std::size_t i = 0; i + 1 < rings.size(); ++i)
        for (int j = 0; j < segments; ++j) {
            const std::uint32_t a = base + static_cast<std::uint32_t>(i) * columns + j;
            const std::uint32_t b = a + columns;
            for (const auto triangle : {std::array<std::uint32_t, 3>{a, b, a + 1},
                                        std::array<std::uint32_t, 3>{a + 1, b, b + 1}}) {
                const auto p = mesh.vertices[triangle[0]].position;
                const auto q = mesh.vertices[triangle[1]].position;
                const auto c = mesh.vertices[triangle[2]].position;
                const auto cross = glm::cross(q - p, c - p);
                if (glm::dot(cross, cross) > 1e-16f)
                    mesh.indices.insert(mesh.indices.end(), triangle.begin(), triangle.end());
            }
        }
}

} // namespace

JumperModel add_jumper(render::SceneData& scene) {
    JumperModel model{scene.instance_batches.size(), static_cast<std::uint32_t>(scene.materials.size())};
    for (glm::vec4 color : {glm::vec4{.95, .18, .06, 1}, glm::vec4{.10, .15, .26, 1},
                            glm::vec4{1, .84, .25, 1}, glm::vec4{.15, 1, .25, 1},
                            glm::vec4{.92, .93, .95, 1}, glm::vec4{.045, .065, .08, 1}})
        scene.materials.push_back({color});
    auto& batch = scene.instance_batches.emplace_back();
    add_capsule(batch.mesh, 20, 10, 4);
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
    parts.reserve(21);
    V ankles[2], wrists[2], neck{};
    // The base mesh is a capsule spanning two units along x, so halve that axis
    // to keep every instance at the size requested here.
    const auto box = [&](glm::mat4 frame, V size, unsigned material) {
        parts.push_back({glm::scale(frame, V{size.x * .5f, size.y, size.z}),
                         model.firstMaterial + material});
    };
    // Place a segment from its proximal joint and return the distal joint. The
    // overlap pushes the rounded caps through the joint so limbs stay solid.
    const auto limb = [&](V joint, float angle, float length, float thickness, float width,
                          unsigned material, float overlap) {
        const V axis{std::cos(angle), std::sin(angle), 0};
        auto frame = glm::translate(root, joint + axis * (length * .5f));
        box(glm::rotate(frame, angle, V{0, 0, 1}), {length + overlap, thickness, width}, material);
        return joint + axis * length;
    };
    for (float side : {-1.f, 1.f}) {
        const int index = side < 0 ? 0 : 1;
        const V ankle{side * .5f * static_cast<float>(pose.footStagger), .13, side * .14f};
        ankles[index] = ankle;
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
        const V knee = limb(ankle, shin_angle, .43f, .13f, .13f, 1, .13f);
        const V hip = limb(knee, thigh_angle, .45f, .16f, .15f, 0, .16f);
        const V shoulder = hip + V{std::cos(torso_angle), std::sin(torso_angle), 0} * .54f;
        if (side < 0) {
            V centre = hip;
            centre.z = 0;
            neck = limb(centre, torso_angle, .54f, .21f, .30f, 0, 0.f);
            box(glm::translate(root, neck + V{.08, .10, 0}), {.24, .24, .23}, 4);
        }
        const V elbow = limb(shoulder, -2.80f + extension * .28f, .29f, .10f, .10f, 0, .10f);
        wrists[index] = limb(elbow, -2.10f - extension * .55f, .26f, .09f, .09f, 1, .09f);
    }
    for (int i = 0; i < 2; ++i) {
        box(glm::translate(root, ankles[i] - V{0, .045f, 0}), {.20, .055, .15}, 5);
        box(glm::translate(root, wrists[i]), {.13, .13, .12}, 5);
    }
    const V torso_axis{std::cos(torso_angle), std::sin(torso_angle), 0};
    const V chest = neck - torso_axis * .16f;
    auto torso_frame = glm::rotate(glm::translate(root, chest), torso_angle, V{0, 0, 1});
    box(torso_frame, {.34, .25, .34}, 0);
    box(glm::translate(root, neck), {.13, .15, .15}, 5);
    auto head_frame = glm::rotate(glm::translate(root, neck), torso_angle, V{0, 0, 1});
    box(glm::translate(head_frame, V{.19, .10, 0}), {.07, .075, .24}, 5);
    return parts;
}
} // namespace ski::scene
