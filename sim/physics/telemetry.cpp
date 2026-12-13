#include "ski_sim/physics/telemetry.hpp"
#include "ski_sim/physics/ski_rig.hpp"
#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace ski::sim::physics {
JumpTelemetry telemetry(const JumpSimulation& sim) {
    constexpr double degrees = 180. / std::numbers::pi;
    const auto& s = sim.snapshot();
    const auto& p = s.pose;
    const auto& hill = sim.profile();
    const auto& loads = sim.last_flight_loads();
    const LegRig legs(p, SkiRig(p));
    JumpTelemetry d{};
    d.state = s.state;
    d.tick = s.tick;
    d.seconds = s.time;
    d.airborne = s.state == JumpState::Takeoff || s.state == JumpState::Flight;
    d.speedKmh = glm::length(s.velocity) * 3.6;
    const double x = std::clamp(s.position.x,hill.inrun().min_x(),hill.outrun().max_x());
    const double surface = x < hill.inrun().max_x() ? hill.inrun().sample(x).y : hill.sample_height(x);
    d.heightMeters = std::max(0.,s.position.y-surface);
    d.torsoDeg = torso_angle(p)*degrees;
    d.hipDeg = p.hip.angle*degrees;
    d.lean = p.bodyLean.angle;
    d.flightBlend = p.flightBlend.angle;
    d.brace = p.landingBlend;
    d.compression = p.impactCompression;
    for (std::size_t i=0; i<2; ++i) {
        const auto& ski = p.skis[i];
        const auto& leg = legs.legs[i];
        d.kneesDeg[i] = std::abs(leg.thigh-leg.shin)*degrees;
        d.skiAnglesDeg[i] = glm::dvec3(ski.pitch.angle,ski.yaw.angle,ski.roll.angle)*degrees;
        if (d.airborne) {
            d.incidenceDeg[i] = loads.skis[i].angleOfAttack*degrees;
            d.skiFlow[i] = loads.skis[i].flow;
            d.ankleMoment[i] = loads.skis[i].moment;
        }
    }
    if (d.airborne) {
        d.liftN = glm::length(loads.lift);
        d.dragN = glm::length(loads.drag);
        d.bodyFlow = loads.body.flow;
        d.headwind = -sim.local_wind().x;
    }
    d.sensorMean = sim.wind_measurement().mean_headwind();
    d.windPoints = sim.wind_measurement().compensation_points();
    d.prediction = sim.predicted_landing();
    d.contact = sim.landing_result();
    d.line = sim.fall_line_status();
    d.supportMm = 1000.*p.supportLift;
    return d;
}
} // namespace ski::sim::physics
