#include "ski_sim/physics/aerodynamics.hpp"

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

FlightLoads flight_loads(glm::dvec3 relativeVelocity, double skiPitch, double skiSpread, double bank) {
    if (!std::isfinite(skiPitch) || !std::isfinite(skiSpread) || !std::isfinite(bank))
        throw std::invalid_argument("Flight attitude must be finite");
    const auto flow = limit_flight_speed(relativeVelocity);
    const auto direction = safe_direction(flow);
    FlightLoads loads;
    loads.airspeed = glm::length(flow);
    if (loads.airspeed <= 1e-9) return loads;

    const glm::dvec3 chord{std::cos(skiPitch), std::sin(skiPitch), 0};
    const glm::dvec3 normal{-chord.y * std::cos(bank), chord.x * std::cos(bank), std::sin(bank)};
    const double normal_flow = glm::dot(direction, normal);
    loads.angleOfAttack = std::atan2(-normal_flow, glm::dot(direction, chord));
    const double degrees = std::min(180.0, std::abs(loads.angleOfAttack) / radians);
    const auto hi = std::lower_bound(polar.begin() + 1, polar.end(), degrees,
        [](const PolarPoint& row, double angle) { return row.degrees < angle; });
    const auto& lo = *(hi - 1);
    const double fraction = (degrees - lo.degrees) / (hi->degrees - lo.degrees);
    const double opening = std::clamp(skiSpread / max_ski_spread, 0.0, 1.0);
    loads.cl = std::copysign(std::lerp(lo.cl, hi->cl, fraction) * (1.0 + .22 * opening), loads.angleOfAttack);
    loads.cd = std::lerp(lo.cd, hi->cd, fraction) * (1.0 + .10 * opening);
    const double pressure_area = .5 * air_density * loads.airspeed * loads.airspeed * flight_area_m2;
    loads.drag = -direction * (pressure_area * loads.cd);
    loads.lift = safe_direction(normal - direction * normal_flow) * (pressure_area * loads.cl);
    return loads;
}
} // namespace ski::sim::physics
