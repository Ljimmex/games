#pragma once

#include "ski_sim/physics/jump_sim.hpp"

namespace ski::sim::physics {

// Read-only view of a completed physics tick. Local ski angles are relative
// to the binding frame. Flow and ankle moments use the hill's XYZ axes.
struct JumpTelemetry {
    JumpState state{};
    std::uint64_t tick{};
    double seconds{};
    double speedKmh{}, heightMeters{}, liftN{}, dragN{};
    double torsoDeg{}, hipDeg{}, lean{}, flightBlend{}, brace{}, compression{};
    std::array<double,2> kneesDeg{}, incidenceDeg{};
    std::array<glm::dvec3,2> skiAnglesDeg{}, skiFlow{}, ankleMoment{};
    glm::dvec3 bodyFlow{0};
    double headwind{}, sensorMean{}, windPoints{}, supportMm{};
    std::optional<LandingPrediction> prediction;
    std::optional<LandingResult> contact;
    FallLineStatus line{};
    bool airborne{};
};

[[nodiscard]] JumpTelemetry telemetry(const JumpSimulation& sim);
} // namespace ski::sim::physics
