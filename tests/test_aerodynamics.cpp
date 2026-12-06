#include "ski_sim/physics/jump_sim.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <glm/geometric.hpp>
#include <cmath>
#include <limits>
#include <numbers>

using namespace ski::sim::physics;
using Catch::Matchers::WithinAbs;

TEST_CASE("Lift and drag follow dynamic pressure and ski attitude", "[phys-04]") {
    const double pitch = std::numbers::pi / 9;
    const auto narrow = flight_loads({20, 0, 0}, pitch, 0, 0);
    const auto wide = flight_loads({20, 0, 0}, pitch, max_ski_spread, 0);
    const auto fast = flight_loads({40, 0, 0}, pitch, 0, 0);
    REQUIRE_THAT(narrow.angleOfAttack, WithinAbs(pitch, 1e-12));
    REQUIRE(narrow.lift.y > 0);
    REQUIRE(narrow.drag.x < 0);
    REQUIRE_THAT(narrow.lift.y, WithinAbs(.5 * air_density * 400 * flight_area_m2 * narrow.cl, 1e-10));
    REQUIRE(wide.cl > narrow.cl);
    REQUIRE(wide.cd > narrow.cd);
    REQUIRE_THAT(fast.lift.y, WithinAbs(4 * narrow.lift.y, 1e-10));
    REQUIRE_THAT(fast.drag.x, WithinAbs(4 * narrow.drag.x, 1e-10));
    REQUIRE(flight_loads({20,0,0}, -pitch, 0, 0).lift.y < 0);
    REQUIRE(flight_loads({20,0,0}, pitch, 0, .25).lift.z > 0);
    REQUIRE(flight_loads({20,0,0}, std::numbers::pi / 3, 0, 0).cl < narrow.cl);
}

TEST_CASE("Forces remain finite through stall, reversed flow and zero airspeed", "[phys-04]") {
    const double largest = std::numeric_limits<double>::max();
    const auto bounded = limit_flight_speed({largest, -largest, largest});
    REQUIRE_THAT(glm::length(bounded), WithinAbs(max_flight_speed, 1e-10));
    for (const auto flow : {glm::dvec3(0), glm::dvec3(1e-15), glm::dvec3(40,0,0),
                            glm::dvec3(0,40,0), glm::dvec3(0,0,40), glm::dvec3(-12,10,5), bounded}) {
        for (int angle = -180; angle <= 180; angle += 3) {
            CAPTURE(angle, flow.x, flow.y, flow.z);
            const auto loads = flight_loads(flow, angle * std::numbers::pi / 180, max_ski_spread, 0);
            REQUIRE(std::isfinite(loads.angleOfAttack));
            REQUIRE(std::isfinite(glm::length(loads.lift)));
            REQUIRE(std::isfinite(glm::length(loads.drag)));
            REQUIRE(loads.cd >= 0);
            REQUIRE_THAT(glm::dot(loads.lift, flow), WithinAbs(0.0, 1e-7));
            REQUIRE(glm::dot(loads.drag, flow) <= 0);
            if (glm::length(flow) < 1e-9) {
                REQUIRE(loads.lift == glm::dvec3(0));
                REQUIRE(loads.drag == glm::dvec3(0));
            }
        }
    }
}

TEST_CASE("Wind acts in flight and controlled ski opening and bank are damped", "[phys-04]") {
    const auto hill = ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL);
    const auto landing = [&](double wind_x) {
        JumpSimulation sim(hill, {.gateNumber = 14, .windMps = {wind_x, 0, 0}});
        for (int i = 0; i < 2500 && sim.snapshot().state != JumpState::Landing; ++i) {
            const auto lead = sim.estimated_time_to_lip();
            sim.advance_tick({.start = true, .takeoff = lead && *lead <= ideal_lead_seconds,
                              .parallelLanding = true});
        }
        REQUIRE(sim.snapshot().state == JumpState::Landing);
        return std::pair{*sim.lip_speed_kmh(), sim.landing_result()->position.x};
    };
    const auto head = landing(-3), calm = landing(0), tail = landing(3);
    REQUIRE(head.first == calm.first);
    REQUIRE(tail.first == calm.first);
    REQUIRE(head.second != calm.second);
    REQUIRE(calm.second != tail.second);

    JumpSimulation sim(hill, {.gateNumber = 14, .windMps = {0, 0, 2}});
    for (int i = 0; i < 1500 && !sim.lip_speed_kmh(); ++i)
        sim.advance_tick({.start = true, .takeoff = sim.show_takeoff_cue(true) &&
            *sim.estimated_time_to_lip() < ideal_lead_seconds});
    for (int i = 0; i < 40; ++i)
        sim.advance_tick({.pitch = 1e50, .balance = 1e50, .skiSpread = 1e50});
    REQUIRE(sim.snapshot().state == JumpState::Flight);
    const auto banked = sim.snapshot();
    REQUIRE(banked.pose.bank > 0);
    REQUIRE(banked.pose.bank < .30);
    REQUIRE(banked.pose.skiSpread > max_ski_spread / 2);
    REQUIRE(banked.position.z > 0);
    sim.advance_tick({.skiSpread = -1});
    REQUIRE(sim.snapshot().pose.bank < banked.pose.bank);
    REQUIRE(sim.snapshot().pose.skiSpread < banked.pose.skiSpread);
}

TEST_CASE("Extreme finite wind and saturated controls cannot corrupt a jump", "[phys-04]") {
    const auto hill = ski::sim::hill::load_hill(SKI_TEST_HILL);
    const double huge = std::numeric_limits<double>::max();
    JumpSimulation sim(hill, {.windMps = {-huge, huge, huge}});
    REQUIRE_THROWS_AS(sim.advance_frame(.2, {.pitch = std::numeric_limits<double>::quiet_NaN()}),
                      std::invalid_argument);
    REQUIRE(sim.snapshot().tick == 0);
    REQUIRE(sim.interpolation_alpha() == 0);
    REQUIRE_THROWS_AS(JumpSimulation(hill, {.windMps = {0, std::numeric_limits<double>::infinity(), 0}}),
                      std::invalid_argument);
    for (int i = 0; i < 4000 && !terminal(sim.snapshot().state); ++i) {
        sim.advance_tick({.start = true, .pitch = i % 2 ? huge : -huge, .balance = huge, .skiSpread = huge});
        REQUIRE(std::isfinite(glm::length(sim.snapshot().position)));
        REQUIRE(glm::length(sim.snapshot().velocity) <= max_flight_speed + 1e-9);
    }
    REQUIRE(sim.lip_speed_kmh().has_value());
    REQUIRE(terminal(sim.snapshot().state));
}
