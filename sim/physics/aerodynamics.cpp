#include "ski_sim/physics/aerodynamics.hpp"

#include "ski_sim/physics/ski_rig.hpp"

#include <glm/geometric.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace ski::sim::physics {
namespace {
constexpr double radians = std::numbers::pi / 180.0;
struct PolarPoint { double degrees, cl, cd; };
// Gameplay polar for parallel skis. Piecewise linear, including separated flow.
constexpr std::array polar{
    PolarPoint{0, 0, .13}, PolarPoint{10, .45, .16}, PolarPoint{20, .84, .25},
    PolarPoint{30, 1.00, .40}, PolarPoint{45, .83, .67}, PolarPoint{60, .57, .96},
    PolarPoint{90, 0, 1.22}, PolarPoint{135, .45, .72}, PolarPoint{180, 0, .18}
};

glm::dvec3 safe_direction(glm::dvec3 vector) {
    const double length = glm::length(vector); // caller supplies a bounded vector
    return length > 1e-9 ? vector / length : glm::dvec3(0);
}
} // namespace

glm::dvec3 limit_flight_speed(glm::dvec3 velocity) {
    if (!std::isfinite(velocity.x) || !std::isfinite(velocity.y) || !std::isfinite(velocity.z))
        throw std::invalid_argument("Flight velocity must be finite");
    const double largest = std::max({std::abs(velocity.x), std::abs(velocity.y), std::abs(velocity.z)});
    if (largest > max_flight_speed)
        return safe_direction(velocity / largest) * max_flight_speed;
    const double speed = glm::length(velocity);
    return speed > max_flight_speed ? velocity * (max_flight_speed / speed) : velocity;
}

namespace {
// Uncalibrated prototype area fractions.
constexpr double body_share = .30;
constexpr double ski_share = (1. - body_share) / 2.;

SurfaceLoads surface_loads(glm::dvec3 velocity, glm::dvec3 chord, glm::dvec3 normal,
                           AeroSettings aero, double share, double opening = 0.) {
    const auto flow = limit_flight_speed(velocity);
    SurfaceLoads loads;
    loads.flow = flow;
    loads.airspeed = glm::length(flow);
    if (loads.airspeed <= 1e-9) return loads;

    const auto direction = flow / loads.airspeed;
    const double normal_flow = glm::dot(direction, normal);
    const double forward_flow = glm::dot(direction, chord);
    const double section_speed = std::hypot(normal_flow, forward_flow);
    if (section_speed > 1e-9)
        loads.angleOfAttack = std::atan2(-normal_flow, forward_flow);
    const double degrees = std::min(180., std::abs(loads.angleOfAttack) / radians);
    const auto hi = std::lower_bound(polar.begin() + 1, polar.end(), degrees,
        [](const PolarPoint& row, double value) { return row.degrees < value; });
    const auto& lo = *(hi - 1);
    const double fraction = (degrees - lo.degrees) / (hi->degrees - lo.degrees);
    // Flow along the span contributes to drag but cannot generate section lift.
    loads.cl = std::copysign(std::lerp(lo.cl, hi->cl, fraction) * (1. + .22 * opening),
                             loads.angleOfAttack) * section_speed * section_speed;
    loads.cd = std::lerp(lo.cd, hi->cd, fraction) * (1. + .10 * opening);
    const double pressure_area = .5 * aero.density * loads.airspeed * loads.airspeed * aero.area * share;
    loads.drag = -direction * (pressure_area * loads.cd);
    loads.lift = safe_direction(normal * forward_flow - chord * normal_flow) * (pressure_area * loads.cl);
    return loads;
}

FlightLoads evaluate(glm::dvec3 velocity, const JumperPose& pose, double torso, glm::dvec3 frameOmega, AeroSettings aero) {
    if (!std::isfinite(torso) || !std::isfinite(pose.skiYaw) || !std::isfinite(pose.skiPitch) ||
        !std::isfinite(pose.bank) || !std::isfinite(pose.footStagger))
        throw std::invalid_argument("Flight attitude must be finite");
    for (const auto& ski : pose.skis) {
        for (const auto& joint : {ski.pitch, ski.yaw, ski.roll}) {
            if (!std::isfinite(joint.angle) || !std::isfinite(joint.angularVelocity))
                throw std::invalid_argument("Ski angle and rate must be finite");
        }
    }
    const SkiRig rig(pose);
    const auto body_chord = rig.axes * glm::dvec3(std::cos(torso), std::sin(torso), 0.);
    const auto body_normal = rig.axes * glm::dvec3(-std::sin(torso), std::cos(torso), 0.);
    FlightLoads loads;
    loads.body = surface_loads(velocity, body_chord, body_normal, aero, body_share);
    loads.airspeed = loads.body.airspeed;
    loads.lift = loads.body.lift;
    loads.drag = loads.body.drag;
    loads.cl = loads.body.cl * body_share;
    loads.cd = loads.body.cd * body_share;
    for (double side : ski_sides) {
        const auto i = ski_index(side);
        const auto& state = pose.skis[i];
        const SkiAxes axes(rig, side);
        const auto foot = rig.axes * rig.foot_axes(side);
        const auto omega = axes.pitch * state.pitch.angularVelocity + axes.yaw * state.yaw.angularVelocity
                         + axes.roll * state.roll.angularVelocity;
        // The binding constrains the foot. Compute velocity at the pressure
        // centre, then the moment of that same force about the ankle.
        const auto arm = aero.pressureArm * foot[0] - .095 * foot[1];
        const auto centre = ankle_height * foot[1] + arm;
        const auto local_flow = velocity + glm::cross(frameOmega, rig.axes * rig.binding(side) + centre)
                                        + glm::cross(omega, centre);
        const double opening = std::clamp(-side * state.yaw.angle / max_ski_spread, 0., 1.);
        auto& ski = loads.skis[i];
        ski = surface_loads(local_flow, foot[0], foot[1], aero, ski_share, opening);
        ski.moment = glm::cross(arm, ski.lift + ski.drag);
        loads.lift += ski.lift;
        loads.drag += ski.drag;
        loads.cl += ski.cl * ski_share;
        loads.cd += ski.cd * ski_share;
        loads.angleOfAttack += .5 * ski.angleOfAttack;
    }
    return loads;
}
} // namespace

FlightLoads flight_loads(glm::dvec3 relativeVelocity, const JumperPose& pose, glm::dvec3 frameOmega, AeroSettings aero) {
    return evaluate(relativeVelocity, pose, torso_angle(pose), frameOmega, aero);
}

FlightLoads flight_loads(glm::dvec3 relativeVelocity, double skiPitch, double skiSpread, double bank,
                         double torsoRelativePitch) {
    JumperPose pose{.skiPitch = skiPitch, .bank = bank};
    pose.skis[0].yaw.angle = skiSpread;
    pose.skis[1].yaw.angle = -skiSpread;
    return evaluate(relativeVelocity, pose, torsoRelativePitch, {}, {});
}
} // namespace ski::sim::physics
