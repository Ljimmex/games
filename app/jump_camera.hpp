#pragma once

#include "ski_sim/physics/jump_sim.hpp"

#include <glm/ext/matrix_transform.hpp>
#include <array>
#include <cmath>

namespace ski::app {

enum class JumpCamera { Side, Follow, Gate, TV, Free };
inline constexpr std::array camera_names{"Side", "Follow", "Gate", "TV", "Free"};

inline glm::mat4 jump_view(JumpCamera camera, const sim::physics::JumpSnapshot& pose,
                           glm::vec3 gate, const sim::hill::HillProfile& profile, const glm::mat4& free_view,
                           bool gate_terrace = false) {
    const glm::vec3 target = glm::vec3(pose.position) + glm::vec3(0, .8f, 0);
    glm::vec3 eye{};
    const double x = pose.position.x;
    switch (camera) {
    case JumpCamera::Free:
        return free_view;
    case JumpCamera::Side: {
        const glm::vec3 side{-.6f, 2.f, 8.f};
        // Look along the numbered steps, then return smoothly to the tracking side view.
        const float departure = glm::smoothstep(0.f, 14.f, float(x) - gate.x);
        eye = target + (gate_terrace ? glm::mix(glm::vec3(-1.85f, 1.90f, 6.40f), side, departure) : side);
        break;
    }
    case JumpCamera::Follow: {
        const float angle = static_cast<float>(std::atan2(pose.velocity.y, pose.velocity.x));
        eye = target + glm::vec3(-6.f * std::cos(angle), 2.8f - 6.f * std::sin(angle), 2.f);
        break;
    }
    case JumpCamera::Gate:
        eye = gate + glm::vec3(-3, 3, 3);
        break;
    case JumpCamera::TV: {
        // Three fixed camera stations cover the inrun, landing and outrun.
        const auto& track = x < 0 ? profile.inrun() :
                            x < profile.outrun().min_x() ? profile.landing() : profile.outrun();
        const auto station = track.sample(std::lerp(track.min_x(), track.max_x(), 0.55));
        eye = {station.x, station.y + 10., station.width * .5 + 18.};
        break;
    }
    }
    return glm::lookAtRH(eye, target, glm::vec3(0, 1, 0));
}

} // namespace ski::app
