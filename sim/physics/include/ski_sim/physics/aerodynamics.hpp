#pragma once

#include <glm/vec3.hpp>

namespace ski::sim::physics {

inline constexpr double max_flight_speed = 80.0; // m/s
inline constexpr double flight_area_m2 = 0.65;
inline constexpr double air_density = 1.225;
inline constexpr double max_ski_spread = 0.40; // half-angle, radians

struct FlightLoads {
    double angleOfAttack{}; // radians
    double airspeed{}; // m/s used for dynamic pressure
    double cl{}, cd{};
    glm::dvec3 lift{0}, drag{0}; // newtons in hill coordinates
};

glm::dvec3 limit_flight_speed(glm::dvec3 velocity);
// Relative velocity is ground velocity minus wind. All angles are radians.
FlightLoads flight_loads(glm::dvec3 relativeVelocity, double skiPitch, double skiSpread, double bank);

} // namespace ski::sim::physics
