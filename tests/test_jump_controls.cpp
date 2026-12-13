#include "jump_camera.hpp"
#include "jump_controls.hpp"
#include "gate_selection.hpp"

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <optional>
#include <stdexcept>

using ski::app::JumpControls;
using namespace ski::sim::physics;

TEST_CASE("Mouse clicks survive short frames and a held takeoff cannot arm landing", "[phys-06]") {
    JumpControls controls;
    controls.button(true, true, 0, JumpState::OnGate);
    controls.button(false, true, 1, JumpState::OnGate);
    REQUIRE(controls.consume(JumpState::OnGate, {}).start);
    REQUIRE_FALSE(controls.consume(JumpState::Inrun, {}).takeoff);
    controls.button(true, false, 2, JumpState::Inrun);
    controls.button(false, false, 3, JumpState::Inrun);
    controls.button(true, true, 4, JumpState::Inrun);
    controls.button(false, true, 5, JumpState::Inrun);
    const auto takeoff = controls.consume(JumpState::Inrun, {});
    REQUIRE(takeoff.takeoff);
    REQUIRE(takeoff.takeoffFoot == TakeoffFoot::Both);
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
    REQUIRE(pitch > 0);
    REQUIRE(controls.consume(JumpState::Flight, {}).pitch == pitch);
    controls.motion(-45);
    REQUIRE(std::abs(controls.consume(JumpState::Flight, {}).pitch) < 1e-10);
}

TEST_CASE("A gate chord straddling a fixed update only releases the gate", "[phys-06]") {
    JumpControls controls;
    for (bool left_first : {true, false}) {
        controls.button(left_first, true, 1, JumpState::OnGate);
        REQUIRE(controls.consume(JumpState::OnGate, {}).start);
        controls.button(!left_first, true, 2, JumpState::Inrun);
        controls.button(left_first, false, 3, JumpState::Inrun);
        for (int tick = 0; tick < 5; ++tick) REQUIRE_FALSE(controls.consume(JumpState::Inrun, {}).takeoff);
        controls.button(!left_first, false, 4, JumpState::Inrun);
        controls.button(left_first, true, 5, JumpState::Inrun);
        controls.button(left_first, false, 6, JumpState::Inrun);
        auto tap = controls.consume(JumpState::Inrun, {});
        REQUIRE(tap.takeoff);
        REQUIRE(tap.takeoffFoot == (left_first ? TakeoffFoot::Left : TakeoffFoot::Right));
    }
}

TEST_CASE("Held single ski and overlapping takeoff presses select the correct foot", "[phys-06]") {
    JumpControls controls;
    controls.button(false, true, 0, JumpState::Inrun);
    TakeoffFoot expected = TakeoffFoot::Right;
    std::optional<double> lead;
    SECTION("single press commits before the lip") {
        REQUIRE_FALSE(controls.consume(JumpState::Inrun, {}).takeoff);
        REQUIRE_FALSE(controls.consume(JumpState::Inrun, {}).takeoff);
    }
    SECTION("a chord spanning two ticks commits a symmetric takeoff") {
        REQUIRE_FALSE(controls.consume(JumpState::Inrun, {}).takeoff);
        controls.button(true, true, 8'000'000, JumpState::Inrun);
        expected = TakeoffFoot::Both;
    }
    SECTION("the last tick before the lip commits immediately") { lead = fixed_dt; }
    const auto takeoff = controls.consume(JumpState::Inrun, {}, lead);
    REQUIRE(takeoff.takeoff);
    REQUIRE(takeoff.takeoffFoot == expected);
    REQUIRE_FALSE(controls.consume(JumpState::Inrun, {}).takeoff);
}

TEST_CASE("Click Space and retry move a completed jump to a clean next attempt", "[phys-06]") {
    for (const auto state : {JumpState::Finished, JumpState::Fall}) {
        JumpControls controls;
        controls.button(true, true, 1, state);
        REQUIRE(controls.consume_next_jump());
        REQUIRE_FALSE(controls.consume_next_jump());
        REQUIRE_FALSE(controls.consume(JumpState::OnGate, {}).start);
        controls.start_or_jump(state);
        REQUIRE(controls.consume_next_jump());
        REQUIRE_FALSE(controls.consume(JumpState::OnGate, {}).takeoff);
    }
    JumpControls right_click;
    right_click.button(false, true, 1, JumpState::Finished);
    REQUIRE(right_click.consume_next_jump());
    right_click.button(false, false, 2, JumpState::OnGate);
    REQUIRE_FALSE(right_click.consume(JumpState::OnGate, {}).start);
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
        bool landing_selected = false;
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
            if (!landing_selected && state == JumpState::Flight) {
                controls.button(true, true, 4, state);
                controls.button(false, true, 5, state);
                landing_selected = true;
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
    SECTION("both starting with right") { left = false; chord = true; }
    controls.start_or_jump(JumpState::OnGate);
    for (int tick = 1; tick <= 670; ++tick) {
        const auto state = jump.snapshot().state;
        if (tick == 643) controls.button(left, true, 0, state);
        if (chord && tick == 644) controls.button(!left, true, 8'333'333, state);
        jump.advance_tick(controls.consume(state, {}));
        if (tick == 643) {
            REQUIRE(jump.snapshot().state == JumpState::Flight);
            REQUIRE(jump.snapshot().pose.footStagger * (left ? 1 : -1) > 0);
            REQUIRE(jump.snapshot().pose.extension < 1);
        }
        if (chord && tick == 644) {
            REQUIRE(jump.snapshot().state == JumpState::Flight);
            REQUIRE(jump.snapshot().pose.footStagger == 0);
        }
    }
    REQUIRE(jump.landing_result().value().style == (chord ? LandingStyle::Parallel : LandingStyle::Telemark));
    if (chord) REQUIRE(jump.snapshot().pose.footStagger == 0);
    else REQUIRE(jump.snapshot().pose.footStagger * (left ? 1 : -1) > 0);
}

TEST_CASE("Mouse lean drives joints without aiming skis during landing preparation", "[anim-04]") {
    JumpSimulation neutral(ski::sim::hill::load_hill(SKI_TEST_HILL));
    for (int tick=0; tick<1500 && neutral.snapshot().state!=JumpState::Flight; ++tick)
        neutral.advance_tick({.start=true});
    REQUIRE(neutral.snapshot().state==JumpState::Flight);
    auto active=neutral;
    JumpControls controls;
    controls.motion(125);
    controls.telemark();
    for (int i=0; i<30; ++i) {
        neutral.advance_tick({.telemark=true});
        active.advance_tick(controls.consume(active.snapshot().state, {}));
        const auto& pose=active.snapshot().pose;
        REQUIRE(pose.bodyLean.angle>neutral.snapshot().pose.bodyLean.angle);
        REQUIRE(pose.bodyLean.angularVelocity<=3.5);
        REQUIRE(std::abs(pose.neck.angle)<=.45);
        REQUIRE(std::abs(pose.arm.angle)<=.7);
        REQUIRE(std::abs(pose.skiPitch-neutral.snapshot().pose.skiPitch)<.001);
    }
    REQUIRE(active.snapshot().pose.hip.angle>0);
    REQUIRE(active.snapshot().pose.neck.angle<0);
    REQUIRE(active.snapshot().pose.arm.angle>neutral.snapshot().pose.arm.angle);
}

TEST_CASE("Landing clicks do not rescue a jumper with unsafe pitch or bank", "[phys-06]") {
    const auto hill = ski::sim::hill::load_hill(SKI_TEST_HILL);
    for (bool parallel : {false, true}) {
        for (bool bank : {false, true}) {
            CAPTURE(parallel, bank);
            auto profile = hill;
            if (!bank) {
                // A slow approach to a steep upturn under the tips creates a
                // real pitch mismatch while the bindings are still over flat snow.
                profile.inrun = {{-1, .25, 4, -.25}, {0, 0, 4, -.25}};
                profile.gates = {{1, .75}};
                profile.landing = {{0,-2,8,0}, {1.38,-2,8,0}, {1.5,-1.94,8,1},
                                   {3,-.44,8,1}, profile.outrun.front()};
            }
            JumpSimulation jump(profile);
            JumpControls controls;
            controls.start_or_jump(JumpState::OnGate);
            for (int tick = 0; tick < 2000 && jump.snapshot().state != JumpState::Flight; ++tick)
                jump.advance_tick(controls.consume(jump.snapshot().state, {}));
            REQUIRE(jump.snapshot().state == JumpState::Flight);
            controls.button(true, true, 0, JumpState::Flight);
            if (parallel) controls.button(false, true, 1, JumpState::Flight);
            ski::platform::InputState keys{};
            keys.key_d = bank;
            for (int tick = 0; tick < 2000 && !jump.landing_result(); ++tick)
                jump.advance_tick(controls.consume(jump.snapshot().state, keys));
            REQUIRE(jump.landing_result().has_value());
            const auto& result = *jump.landing_result();
            REQUIRE(result.normalSpeedMps < 6);
            if (!bank) REQUIRE(std::abs(result.pitchErrorRadians) > .70);
            REQUIRE(result.style == LandingStyle::Fall);
            REQUIRE(jump.snapshot().state == JumpState::Fall);
        }
    }
}

TEST_CASE("Both landing buttons select parallel even after a long chord", "[phys-06]") {
    JumpControls controls;
    controls.button(true, true, 0, JumpState::Flight);
    controls.button(false, true, 100'000'000, JumpState::Flight);
    const auto input = controls.consume(JumpState::Flight, {});
    REQUIRE(input.parallelLanding);
    REQUIRE_FALSE(input.telemark);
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

TEST_CASE("Comma and period select adjacent gates within the authored range", "[phys-06]") {
    const auto hill = ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL);
    REQUIRE(ski::app::gate_at_offset(hill, 12, 1)->number == 13);
    REQUIRE(ski::app::gate_at_offset(hill, 12, -1)->number == 11);
    REQUIRE(ski::app::gate_at_offset(hill, 1, -1)->number == 1);
    REQUIRE(ski::app::gate_at_offset(hill, 34, 1)->number == 34);
    REQUIRE(ski::app::gate_at_offset(hill, 99, 1) == nullptr);
    REQUIRE(ski::app::gate_at_offset(hill, 12, 0) == nullptr);
}

TEST_CASE("Mouse options survive input reset and relative motion has no frame-time scaling", "[phys-06]") {
    JumpControls controls;
    controls.set_mouse_options(.02, true);
    controls.motion(10);
    REQUIRE(std::abs(controls.consume(JumpState::Flight, {}).pitch + .2) < 1e-12);
    controls.reset();
    controls.motion(10);
    REQUIRE(std::abs(controls.consume(JumpState::Flight, {}).pitch + .2) < 1e-12);
    REQUIRE_THROWS_AS(controls.set_mouse_options(0), std::invalid_argument);

    for (const int fps : {30, 60, 144, 240}) {
        JumpControls accumulated;
        for (int frame = 0; frame < fps; ++frame) accumulated.motion(100.0 / fps);
        CAPTURE(fps);
        REQUIRE(std::abs(accumulated.consume(JumpState::Flight, {}).pitch - .8) < 1e-12);
    }
}
