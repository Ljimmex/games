#include "ski_sim/physics/jump_sim.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>
#include <type_traits>
#include <vector>

using namespace ski::sim::physics;
using Catch::Matchers::WithinAbs;

namespace {

void run_to_state(JumpSimulation& simulation, JumpState state) {
    const JumpInput input{.start = true};
    for (int i = 0; simulation.snapshot().state != state && i < 10'000; ++i)
        simulation.advance_tick(input);
}

} // namespace

static_assert(std::is_const_v<decltype(JumpSnapshot::tick)>);
static_assert(std::is_const_v<decltype(JumpSnapshot::position)>);

TEST_CASE("Frame time is clamped and every fixed tick records its input", "[phys-01]") {
    const auto definition = ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpSimulation simulation(definition);
    const JumpInput input{.start = true, .pitch = .2, .balance = -.1};
    simulation.advance_frame(-1.0, input);
    REQUIRE(simulation.snapshot().tick == 0);
    REQUIRE(simulation.input_log().empty());
    simulation.advance_frame(.25, input);
    REQUIRE(simulation.snapshot().tick == 30);
    REQUIRE(simulation.input_log().size() == 30);
    for (std::size_t i = 0; i < simulation.input_log().size(); ++i) {
        REQUIRE(simulation.input_log()[i].tick == i + 1);
        REQUIRE(simulation.input_log()[i].input.start);
        REQUIRE(simulation.input_log()[i].input.pitch == .2);
        REQUIRE(simulation.input_log()[i].input.balance == -.1);
    }
    REQUIRE(simulation.snapshot().state == JumpState::Inrun);
    REQUIRE(simulation.events().front().type == JumpEventType::Enter);
    REQUIRE(simulation.events().front().from == JumpState::OnGate);
    REQUIRE_THROWS_AS(simulation.advance_frame(std::numeric_limits<double>::quiet_NaN(), input),
                      std::invalid_argument);

    JumpSimulation clamped(definition);
    clamped.advance_frame(1.0, input);
    REQUIRE(clamped.snapshot().tick == simulation.snapshot().tick);
    REQUIRE(clamped.input_log().size() == simulation.input_log().size());
}

TEST_CASE("30 60 and 144 FPS produce the same jump and event history", "[phys-01]") {
    const auto definition = ski::sim::hill::load_hill(SKI_TEST_HILL);
    std::vector<JumpSnapshot> results;
    std::vector<double> lip_speeds;
    std::vector<std::vector<JumpStateEvent>> histories;
    for (const int fps : {30, 60, 144}) {
        JumpSimulation simulation(definition);
        const JumpInput input{.start = true, .pitch = .1, .balance = .05};
        for (int frame = 0; frame < 10 * fps; ++frame)
            simulation.advance_frame(1.0 / fps, input);
        REQUIRE(simulation.snapshot().state == JumpState::Finished);
        REQUIRE(simulation.input_log().size() == simulation.snapshot().tick);
        results.push_back(simulation.snapshot());
        lip_speeds.push_back(simulation.lip_speed_kmh().value());
        histories.push_back(simulation.events());
    }
    for (std::size_t i = 1; i < results.size(); ++i) {
        REQUIRE(lip_speeds[i] == lip_speeds[0]);
        REQUIRE(results[i].tick == results[0].tick);
        REQUIRE_THAT(results[i].time, WithinAbs(results[0].time, 1e-12));
        REQUIRE(results[i].state == results[0].state);
        REQUIRE_THAT(results[i].position.x, WithinAbs(results[0].position.x, 1e-9));
        REQUIRE_THAT(results[i].position.y, WithinAbs(results[0].position.y, 1e-9));
        REQUIRE_THAT(results[i].position.z, WithinAbs(results[0].position.z, 1e-12));
        REQUIRE(histories[i].size() == histories[0].size());
        for (std::size_t event = 0; event < histories[i].size(); ++event) {
            REQUIRE(histories[i][event].tick == histories[0][event].tick);
            REQUIRE(histories[i][event].type == histories[0][event].type);
            REQUIRE(histories[i][event].from == histories[0][event].from);
            REQUIRE(histories[i][event].to == histories[0][event].to);
        }
    }
    std::vector<JumpState> entered;
    for (const auto& event : histories.front())
        if (event.type == JumpEventType::Enter) entered.push_back(event.to);
    REQUIRE(entered == std::vector<JumpState>{JumpState::OnGate, JumpState::Inrun,
        JumpState::Takeoff, JumpState::Flight, JumpState::Landing, JumpState::Outrun,
        JumpState::Finished});
}

TEST_CASE("Snapshots interpolate between immutable fixed states", "[phys-01]") {
    const auto definition = ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpSimulation simulation(definition);
    const JumpInput input{.start = true};
    simulation.advance_tick(input);
    const auto before = simulation.snapshot();
    simulation.advance_tick(input);
    const auto& after = simulation.snapshot();
    const auto middle = simulation.interpolated(.5);
    REQUIRE(middle.tick == after.tick);
    REQUIRE(middle.state == after.state);
    REQUIRE_THAT(middle.time, WithinAbs((before.time + after.time) * .5, 1e-12));
    REQUIRE_THAT(middle.position.x, WithinAbs((before.position.x + after.position.x) * .5, 1e-12));
    REQUIRE_THAT(middle.position.y, WithinAbs((before.position.y + after.position.y) * .5, 1e-12));
    REQUIRE(simulation.interpolated(-1).position == before.position);
    REQUIRE(simulation.interpolated(2).position == after.position);
}

TEST_CASE("Fall Cancelled and Finished are terminal", "[phys-01]") {
    const auto definition = ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpSimulation falling(definition);
    run_to_state(falling, JumpState::Landing);
    REQUIRE(falling.snapshot().state == JumpState::Landing);
    falling.advance_tick({.balance = 1.0});
    REQUIRE(falling.snapshot().state == JumpState::Fall);
    const auto fall_tick = falling.snapshot().tick;
    const auto fall_events = falling.events().size();
    falling.advance_tick({});
    REQUIRE(falling.snapshot().tick == fall_tick);
    REQUIRE(falling.events().size() == fall_events);

    JumpSimulation cancelled(definition);
    cancelled.advance_tick({.cancel = true});
    REQUIRE(cancelled.snapshot().state == JumpState::Cancelled);
    REQUIRE(cancelled.snapshot().tick == 1);
    cancelled.advance_tick({.start = true});
    REQUIRE(cancelled.snapshot().state == JumpState::Cancelled);
    REQUIRE(cancelled.snapshot().tick == 1);

    JumpSimulation finished(definition);
    run_to_state(finished, JumpState::Finished);
    REQUIRE(finished.snapshot().state == JumpState::Finished);
    const auto finished_tick = finished.snapshot().tick;
    finished.advance_tick({.start = true});
    REQUIRE(finished.snapshot().tick == finished_tick);
}

TEST_CASE("Inrun starts at rest and integrates tangential forces in arc metres", "[phys-02]") {
    auto def = ski::sim::hill::load_hill(SKI_TEST_HILL);
    def.inrun = {{-40., 30., 4., -.75}, {0., 0., 4., -.75}};
    const JumpConfig config{.gateNumber = 2, .skiFriction = .05, .massKg = 60., .dragAreaM2 = .3};
    JumpSimulation simulation(def, config);
    simulation.advance_tick({.start = true});
    REQUIRE(simulation.snapshot().velocity == glm::dvec3(0));
    REQUIRE_FALSE(simulation.lip_speed_kmh());
    REQUIRE_THAT(simulation.snapshot().position.x, WithinAbs(-36., 1e-10));

    double s = 5., speed = 0.;
    for (int i = 0; i < 120; ++i) {
        const double drag = .5 * 1.225 * .3 * speed * speed;
        speed += (9.81 * (.6 - .05 * .8) - drag / 60.) * fixed_dt;
        s += speed * fixed_dt;
        simulation.advance_tick({});
    }
    const auto& snap = simulation.snapshot();
    REQUIRE(snap.state == JumpState::Inrun);
    REQUIRE_THAT(snap.position.x, WithinAbs(-40. + .8 * s, 1e-9));
    REQUIRE_THAT(snap.position.y, WithinAbs(30. - .6 * s, 1e-9));
    REQUIRE_THAT(snap.velocity.x, WithinAbs(.8 * speed, 1e-9));
    REQUIRE_THAT(snap.velocity.y, WithinAbs(-.6 * speed, 1e-9));
}

TEST_CASE("Lip crossing carries tangent velocity through the unused fraction of the tick", "[phys-02]") {
    auto def = ski::sim::hill::load_hill(SKI_TEST_HILL);
    def.inrun = {{-4., 3., 4., -.75}, {0., 0., 4., -.75}};
    const double acceleration = 9.81 * .6;
    const double time_on_track = .6 * fixed_dt;
    def.gates = {{1, 5. - acceleration * time_on_track * time_on_track}};
    JumpSimulation simulation(def, {.skiFriction = 0., .dragAreaM2 = 0.});
    simulation.advance_tick({.start = true});
    simulation.advance_tick({});
    REQUIRE(simulation.snapshot().state == JumpState::Takeoff);
    const double speed = acceleration * time_on_track;
    REQUIRE_THAT(simulation.lip_speed_kmh().value(), WithinAbs(speed * 3.6, 1e-9));
    const double airborne = fixed_dt - time_on_track;
    const auto net_acceleration = [&] {
        const auto& loads = simulation.last_flight_loads();
        return (loads.lift + loads.drag) / 75.0 + glm::dvec3(0, -9.81, 0);
    };
    const auto departure = glm::dvec3(.8 * speed, -.6 * speed, 0);
    const auto velocity = departure + airborne * net_acceleration();
    REQUIRE_THAT(simulation.snapshot().position.x, WithinAbs(velocity.x * airborne, 1e-9));
    REQUIRE_THAT(simulation.snapshot().position.y, WithinAbs(velocity.y * airborne, 1e-9));
    simulation.advance_tick({});
    REQUIRE(simulation.snapshot().state == JumpState::Flight);
    const auto expected = velocity + fixed_dt * net_acceleration();
    REQUIRE_THAT(simulation.snapshot().velocity.x, WithinAbs(expected.x, 1e-9));
    REQUIRE_THAT(simulation.snapshot().velocity.y, WithinAbs(expected.y, 1e-9));
}

TEST_CASE("Each higher Zakopane gate gives a higher lip speed in identical conditions", "[phys-02]") {
    const auto def = ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL);
    double previous_speed = 0.;
    for (int gate = 1; gate <= 34; ++gate) {
        CAPTURE(gate);
        JumpSimulation simulation(def, {.gateNumber = gate});
        run_to_state(simulation, JumpState::Takeoff);
        REQUIRE(simulation.lip_speed_kmh().value() > previous_speed);
        previous_speed = *simulation.lip_speed_kmh();
    }
}

TEST_CASE("Friction can hold a stationary skier and invalid coefficients are rejected", "[phys-02]") {
    const auto def = ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpSimulation stalled(def, {.skiFriction = 1.0});
    const auto gate = stalled.snapshot().position;
    stalled.advance_frame(.25, {.start = true});
    REQUIRE(stalled.snapshot().position == gate);
    REQUIRE(stalled.snapshot().velocity == glm::dvec3(0));
    REQUIRE_FALSE(stalled.lip_speed_kmh());
    JumpConfig config;
    SECTION("mass") { config.massKg = 0; }
    SECTION("friction") { config.skiFriction = -1; }
    SECTION("drag") { config.dragAreaM2 = std::numeric_limits<double>::quiet_NaN(); }
    REQUIRE_THROWS_AS(JumpSimulation(def, config), std::invalid_argument);
}

TEST_CASE("Timing and athlete skill change launch velocity and distance at the same lip", "[phys-03]") {
    const auto hill = ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL);
    struct Trial { JumpSnapshot crossing; TakeoffResult takeoff; glm::dvec3 force; double lipSpeed, distance; };
    const auto run = [&](double leadTarget, double skill) {
        JumpSimulation sim(hill, {.gateNumber = 14, .takeoffSkill = skill});
        bool saw_cue = false;
        for (int i = 0; i < 2000 && !sim.lip_speed_kmh(); ++i) {
            const auto lead = sim.estimated_time_to_lip();
            REQUIRE_FALSE(sim.show_takeoff_cue(false));
            saw_cue |= sim.show_takeoff_cue(true);
            sim.advance_tick({.start = true, .takeoff = lead && *lead <= leadTarget});
        }
        REQUIRE(saw_cue);
        REQUIRE(sim.snapshot().state == JumpState::Takeoff);
        const auto crossing = sim.snapshot();
        const auto force = sim.last_flight_loads().lift + sim.last_flight_loads().drag;
        if (leadTarget < 0) REQUIRE_FALSE(sim.takeoff_result());
        else REQUIRE(sim.takeoff_result().has_value());
        const auto takeoff = sim.takeoff_result().value_or(TakeoffResult{});
        run_to_state(sim, JumpState::Landing);
        REQUIRE(sim.snapshot().state == JumpState::Landing);
        return Trial{crossing, takeoff, force, *sim.lip_speed_kmh(),
                     sim.profile().distance_at_contact(sim.snapshot().position.x)};
    };
    const auto coast = run(-1, 70);
    const auto ideal = run(ideal_lead_seconds, 70);
    const auto late = run(.025, 70);
    const auto novice = run(ideal_lead_seconds, 10);
    REQUIRE(ideal.crossing.tick == coast.crossing.tick);
    REQUIRE(ideal.lipSpeed == coast.lipSpeed);
    REQUIRE(std::abs(ideal.takeoff.timingErrorSeconds) < fixed_dt);
    REQUIRE(late.takeoff.timingErrorSeconds > .08);
    REQUIRE(ideal.takeoff.impulseNs > novice.takeoff.impulseNs);
    REQUIRE(late.takeoff.impulseNs > 0);
    REQUIRE(ideal.distance > late.distance + 5.0);
    REQUIRE(late.distance > coast.distance);

    const double slope = hill.inrun.back().slope;
    const auto dv = ideal.crossing.velocity - coast.crossing.velocity;
    // The only position difference at the crossing is motion during the airborne remainder.
    const auto dp = ideal.crossing.position - coast.crossing.position;
    const double airborne = dp.y / dv.y;
    REQUIRE(airborne >= 0);
    REQUIRE(airborne <= fixed_dt);
    REQUIRE_THAT(dp.x, WithinAbs(dv.x * airborne, 1e-10));
    const auto at_lip = dv - (ideal.force - coast.force) * (airborne / 75.0);
    REQUIRE_THAT(at_lip.x + slope * at_lip.y, WithinAbs(0.0, 1e-10));
    REQUIRE_THAT(std::hypot(at_lip.x, at_lip.y), WithinAbs(ideal.takeoff.impulseNs / 75., 1e-10));
}

TEST_CASE("Early, held and airborne presses cannot produce a second takeoff", "[phys-03]") {
    const auto hill = ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpSimulation sim(hill);
    SECTION("An early attempt consumes the window") {
        sim.advance_tick({.start = true});
        sim.advance_tick({.takeoff = true});
        sim.advance_tick({});
        for (int i = 0; i < 2000 && !sim.lip_speed_kmh(); ++i)
            sim.advance_tick({.takeoff = true});
        REQUIRE(sim.takeoff_result().value().impulseNs == 0);
    }
    SECTION("Holding through release and pressing again in flight gives no impulse") {
        for (int i = 0; i < 2000 && !sim.lip_speed_kmh(); ++i)
            sim.advance_tick({.start = true, .takeoff = true});
        sim.advance_tick({});
        sim.advance_tick({.takeoff = true});
        REQUIRE(sim.snapshot().state == JumpState::Flight);
        REQUIRE_FALSE(sim.takeoff_result());
    }
    SECTION("Skill is a finite rating between zero and one hundred") {
        REQUIRE_THROWS_AS(JumpSimulation(hill, {.takeoffSkill = 101}), std::invalid_argument);
        REQUIRE_THROWS_AS(JumpSimulation(hill, {.takeoffSkill = -1}), std::invalid_argument);
        REQUIRE_THROWS_AS(JumpSimulation(hill, {.takeoffSkill = std::numeric_limits<double>::quiet_NaN()}),
                          std::invalid_argument);
    }
}
