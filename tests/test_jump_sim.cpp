#include "ski_sim/physics/jump_sim.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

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
    std::vector<std::vector<JumpStateEvent>> histories;
    for (const int fps : {30, 60, 144}) {
        JumpSimulation simulation(definition);
        const JumpInput input{.start = true, .pitch = .1, .balance = .05};
        for (int frame = 0; frame < 10 * fps; ++frame)
            simulation.advance_frame(1.0 / fps, input);
        REQUIRE(simulation.snapshot().state == JumpState::Finished);
        REQUIRE(simulation.input_log().size() == simulation.snapshot().tick);
        results.push_back(simulation.snapshot());
        histories.push_back(simulation.events());
    }
    for (std::size_t i = 1; i < results.size(); ++i) {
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
