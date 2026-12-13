#pragma once

#include <glm/vec3.hpp>
#include <array>

namespace ski::sim::physics {

inline constexpr double max_flight_speed = 80.0; // m/s
inline constexpr double flight_area_m2 = 0.65;
inline constexpr double air_density = 1.225;
inline constexpr double max_ski_spread = 0.40; // half-angle, radians

struct AeroSettings {
    double density = air_density; // kg/m^3
    double area = flight_area_m2;
    double pressureArm = .055; // metres ahead of the ankle
};

struct JumperPose;

struct SurfaceLoads {
    double angleOfAttack{}; // radians
    double airspeed{}; // m/s used for dynamic pressure
    double cl{}, cd{};
    glm::dvec3 lift{0}, drag{0}; // newtons in hill coordinates
    glm::dvec3 flow{0}; // surface velocity relative to air, m/s
    glm::dvec3 moment{0}; // N m about the ankle, in hill coordinates (skis only)
};

struct FlightLoads {
    double angleOfAttack{}; // mean ski incidence
    double airspeed{}; // reference speed
    double cl{}, cd{}; // area-weighted coefficients
    glm::dvec3 lift{0}, drag{0};
    SurfaceLoads body{};
    std::array<SurfaceLoads, 2> skis{}; // left, right
};

glm::dvec3 limit_flight_speed(glm::dvec3 velocity);
FlightLoads flight_loads(glm::dvec3 relativeVelocity, const JumperPose& pose,
                         glm::dvec3 frameOmega = glm::dvec3(0), AeroSettings aero = {});
// Relative velocity is ground velocity minus wind. All angles are radians.
FlightLoads flight_loads(glm::dvec3 relativeVelocity, double skiPitch, double skiSpread, double bank,
                         double torsoRelativePitch = 0.);

} // namespace ski::sim::physics
