#pragma once

#include "ski_sim/physics/jump_sim.hpp"
#include <glm/mat3x3.hpp>
#include <array>

namespace ski::sim::physics {

// Metres in the GLB binding frame. The lowest running surface is at bind Y=.015.
inline constexpr double ski_pivot_height = .040 - .015;
inline constexpr double ankle_height = .130 - .015;
inline constexpr double track_half_width = .14;
inline constexpr double max_stagger = .30;
inline constexpr double max_compression = .32; // metres of pelvis travel
inline constexpr double max_ski_pitch = .20; // relative to the binding frame
inline constexpr double max_ski_roll = .22;
inline constexpr std::array ski_sides{-1., 1.};
constexpr std::size_t ski_index(double side) { return side < 0 ? 0 : 1; }
inline constexpr std::array ski_stations{-1.025, 0., .20, 1.425}; // tail, binding, midpoint, tip

struct SkiRig {
    glm::dmat3 axes; // heading, pitch, bank
    double spread{}, stagger;
    std::array<glm::dmat3, 2> feet;

    explicit SkiRig(const JumperPose& pose);
    [[nodiscard]] glm::dvec3 binding(double side) const;
    [[nodiscard]] glm::dmat3 foot_axes(double side) const { return feet[ski_index(side)]; }
    [[nodiscard]] glm::dvec3 offset(double side, double station, double edge = 0.) const;
};

// Two-bone solution in the binding frame, shared by scoring and skinning.
struct LegPose {
    glm::dvec3 ankle, knee, socket;
    double roll, shin, thigh;
};

struct LegRig {
    glm::dvec3 pelvis;
    std::array<LegPose, 2> legs;
    double travel = max_compression;

    LegRig(const JumperPose& pose, const SkiRig& skis,
           glm::dvec3 seat = glm::dvec3(0), double seated = 0.);
};

// Joint axes in hill coordinates are the instantaneous axes of the Y-Z-X rotation.
struct SkiAxes {
    glm::dvec3 pitch, yaw, roll;
    SkiAxes(const SkiRig& rig, double side);
};

void advance_skis(JumperPose& pose, const FlightLoads& loads, double balance, double dt);

struct SkiContact {
    hill::HillContact hit;
    glm::dvec3 offset; // swept point relative to the midpoint between bindings
    std::size_t ski;
    double station, edge;
};

[[nodiscard]] std::optional<SkiContact> sweep_skis(
    const hill::HillProfile& profile, glm::dvec3 from, glm::dvec3 to,
    const JumperPose& start, const JumperPose& end);

inline constexpr double prediction_horizon = .60;
[[nodiscard]] std::optional<LandingPrediction> predict_landing(
    const hill::HillProfile& profile, glm::dvec3 position, glm::dvec3 velocity,
    glm::dvec3 acceleration, const JumperPose& pose);

[[nodiscard]] double ski_support(const hill::HillProfile& profile, glm::dvec3 position,
                                 const JumperPose& pose);

} // namespace ski::sim::physics
