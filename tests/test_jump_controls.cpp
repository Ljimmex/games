#include "jump_camera.hpp"
#include "jump_controls.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <optional>

using ski::app::JumpControls;
using namespace ski::sim::physics;

TEST_CASE("Mouse clicks survive short frames and a held takeoff cannot arm landing", "[phys-06]") {
    JumpControls controls;
    controls.button(true, true, 0, JumpState::OnGate);
    controls.button(false, true, 1, JumpState::OnGate);
    REQUIRE(controls.consume(JumpState::OnGate, {}).start);
    REQUIRE(controls.consume(JumpState::Inrun, {}).takeoff);
    REQUIRE_FALSE(controls.consume(JumpState::Inrun, {}).takeoff);
    controls.button(true, false, 10, JumpState::Flight);
    controls.button(true, true, 20, JumpState::Flight);
    REQUIRE_FALSE(controls.consume(JumpState::Flight, {}).telemark);
    controls.button(true, false, 30, JumpState::Flight);
    controls.button(false, false, 40, JumpState::Flight);
    controls.button(false, true, 100, JumpState::Flight);
    const auto single = controls.consume(JumpState::Flight, {});
    REQUIRE(single.telemark);
    REQUIRE(single.reverseTelemark);
    controls.button(true, true, 30'000'100, JumpState::Flight);
    REQUIRE(controls.consume(JumpState::Flight, {}).parallelLanding);
    controls.motion(45);
    const double pitch = controls.consume(JumpState::Flight, {}).pitch;
    REQUIRE(pitch < 0);
    REQUIRE(controls.consume(JumpState::Flight, {}).pitch == pitch);
    controls.motion(-45);
    REQUIRE(std::abs(controls.consume(JumpState::Flight, {}).pitch) < 1e-10);
}

TEST_CASE("One hundred consecutive jumps restart and reward better takeoff timing", "[phys-06]") {
    const auto hill = ski::sim::hill::load_hill(SKI_TEST_HILL);
    std::optional<JumpSimulation> jump;
    double late_distance{};
    for (int attempt = 0; attempt < 100; ++attempt) {
        CAPTURE(attempt);
        jump.emplace(hill);
        JumpControls controls;
        controls.button(true, true, 0, JumpState::OnGate);
        controls.button(true, false, 1, JumpState::OnGate);
        bool pressed = false;
        for (int tick = 0; tick < 3000 && !terminal(jump->snapshot().state); ++tick) {
            const auto state = jump->snapshot().state;
            const auto lead = jump->estimated_time_to_lip();
            if (!pressed && lead && *lead <= (attempt % 2 ? ideal_lead_seconds : .025)) {
                controls.button(true, true, 0, state);
                controls.button(false, true, 1, state);
                controls.button(true, false, 2, state);
                controls.button(false, false, 3, state);
                pressed = true;
            }
            jump->advance_tick(controls.consume(state, {}));
        }
        REQUIRE(jump->snapshot().state == JumpState::Finished);
        const auto distance = jump->landing_result().value().distanceMeters.value();
        if (attempt % 2) REQUIRE(distance > late_distance);
        else late_distance = distance;
    }
}

TEST_CASE("A single landing button chooses the leading boot and a chord lands parallel", "[phys-06]") {
    JumpSimulation jump(ski::sim::hill::load_hill(SKI_TEST_HILL));
    JumpControls controls;
    bool left = true, chord = false;
    SECTION("left") {}
    SECTION("right") { left = false; }
    SECTION("both across adjacent ticks") { chord = true; }
    controls.start_or_jump(JumpState::OnGate);
    for (int tick = 1; tick <= 670; ++tick) {
        const auto state = jump.snapshot().state;
        if (tick == 643) controls.button(left, true, 0, state);
        if (chord && tick == 644) controls.button(!left, true, 8'333'333, state);
        jump.advance_tick(controls.consume(state, {}));
    }
    REQUIRE(jump.landing_result().value().style == (chord ? LandingStyle::Parallel : LandingStyle::Telemark));
    if (chord) REQUIRE(jump.snapshot().pose.footStagger == 0);
    else REQUIRE(jump.snapshot().pose.footStagger * (left ? 1 : -1) > 0);
}

TEST_CASE("Each jump camera keeps the athlete in front of it", "[phys-06]") {
    JumpSimulation jump(ski::sim::hill::load_hill(SKI_TEST_HILL));
    const glm::vec3 gate{jump.snapshot().position};
    for (int tick = 0; tick < 1600; ++tick) {
        if (tick % 20 == 0) {
            const auto target = glm::vec4(glm::vec3(jump.snapshot().position) + glm::vec3(0, .8f, 0), 1);
            for (auto camera : {ski::app::JumpCamera::Side, ski::app::JumpCamera::Follow,
                                ski::app::JumpCamera::Gate, ski::app::JumpCamera::TV}) {
                const auto centre = ski::app::jump_view(camera, jump.snapshot(), gate, jump.profile(), glm::mat4{1}) * target;
                REQUIRE(std::abs(centre.x) < .001f);
                REQUIRE(std::abs(centre.y) < .001f);
                REQUIRE(centre.z < 0.f);
            }
        }
        jump.advance_tick({.start = true});
    }
}
