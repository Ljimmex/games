#pragma once

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ski::sim::physics {

struct JointSpec {
    double stiffness = 60.0;
    double damping = 14.0;
    double minAngle = -1.0;
    double maxAngle = 1.0;
    double maxAngularVelocity = 4.0;
};

struct JointState {
    double angle = 0.0;
    double angularVelocity = 0.0;
};

inline void update_joint(JointState& state, double target, const JointSpec& spec, double dt) {
    if (!std::isfinite(target) || !std::isfinite(state.angle) || !std::isfinite(state.angularVelocity) ||
        !std::isfinite(spec.stiffness) || !std::isfinite(spec.damping) || spec.stiffness < 0 ||
        spec.damping < 0 || !std::isfinite(spec.minAngle) || !std::isfinite(spec.maxAngle) ||
        spec.minAngle > spec.maxAngle || !std::isfinite(spec.maxAngularVelocity) ||
        spec.maxAngularVelocity <= 0 || !std::isfinite(dt) || dt <= 0)
        throw std::invalid_argument("Invalid joint dynamics state or configuration");
    state.angularVelocity += (spec.stiffness * (target - state.angle) -
                              spec.damping * state.angularVelocity) * dt;
    state.angularVelocity = std::clamp(state.angularVelocity,
                                       -spec.maxAngularVelocity, spec.maxAngularVelocity);
    state.angle = std::clamp(state.angle + state.angularVelocity * dt, spec.minAngle, spec.maxAngle);
    if ((state.angle == spec.minAngle && state.angularVelocity < 0) ||
        (state.angle == spec.maxAngle && state.angularVelocity > 0))
        state.angularVelocity = 0;
}

} // namespace ski::sim::physics
