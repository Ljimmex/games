#include "ski_sim/physics/joint_dynamics.hpp"
#include "ski_sim/physics/jump_sim.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>
#include <stdexcept>
#include <vector>

using namespace ski::sim::physics;
using Catch::Matchers::WithinAbs;

namespace {
JumpSimulation launch() {
    JumpSimulation sim(ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL), {.gateNumber = 14});
    for (int i = 0; i < 1500 && !sim.lip_speed_kmh(); ++i) {
        const auto lead = sim.estimated_time_to_lip();
        sim.advance_tick({.start = true, .takeoff = lead && *lead <= ideal_lead_seconds});
    }
    REQUIRE(sim.snapshot().state == JumpState::Takeoff);
    return sim;
}
}

TEST_CASE("Push-off precedes layover and the V opens progressively", "[anim-04]") {
    auto sim = launch();
    const auto push = sim.snapshot().pose;
    REQUIRE(push.extension > 0.);
    REQUIRE(push.extension < 1.);
    REQUIRE(push.flightBlend.angle < .01);
    REQUIRE(push.skiSpread < .01);
    for (int i = 0; i < 100; ++i) {
        const auto before = sim.snapshot().pose;
        sim.advance_tick({});
        const auto& pose = sim.snapshot().pose;
        REQUIRE(pose.flightBlend.angle >= before.flightBlend.angle);
        REQUIRE(pose.skiSpread >= before.skiSpread);
        REQUIRE(pose.skiSpread - before.skiSpread <= 1.6 * fixed_dt + 1e-10);
        REQUIRE(std::abs(torso_angle(pose) - torso_angle(before)) < .04);
        REQUIRE_THAT(sim.interpolated(.5).pose.flightBlend.angle,
                     WithinAbs(.5 * (before.flightBlend.angle + pose.flightBlend.angle), 1e-10));
    }
    REQUIRE(sim.snapshot().pose.flightBlend.angle > .98);
    REQUIRE(torso_angle(sim.snapshot().pose) < torso_angle(push) - .35);
    REQUIRE(sim.snapshot().pose.skiSpread > .19);
}

TEST_CASE("Early extreme lean reduces lift and range through flight forces", "[anim-04]") {
    auto neutral = launch(), forward = neutral, upright = neutral;
    double lift_loss = 0, drag_gain = 0;
    for (int tick = 0; tick < 90; ++tick) {
        neutral.advance_tick({});
        forward.advance_tick({.pitch = -1});
        upright.advance_tick({.pitch = 1});
        lift_loss += neutral.last_flight_loads().lift.y - forward.last_flight_loads().lift.y;
        drag_gain += neutral.last_flight_loads().drag.x - upright.last_flight_loads().drag.x;
    }
    REQUIRE(lift_loss > 0);
    REQUIRE(drag_gain > 0);
    REQUIRE(forward.snapshot().position.y < neutral.snapshot().position.y);
    for (auto sim : {&neutral, &forward, &upright}) {
        for (int i = 0; i < 500 && !sim->landing_result(); ++i) sim->advance_tick({});
        REQUIRE(sim->landing_result());
        REQUIRE(sim->landing_result()->rawDistanceMeters ==
                sim->profile().distance_at_contact(sim->landing_result()->position.x));
    }
    REQUIRE(forward.landing_result()->position.x < neutral.landing_result()->position.x);
    REQUIRE(upright.landing_result()->position.x < neutral.landing_result()->position.x);
}

TEST_CASE("Late corrections move the body without rotating skis on input", "[anim-04]") {
    auto sim = launch();
    for (int i = 0; i < 270; ++i) sim.advance_tick({});
    auto lower = sim, raise = sim;
    lower.advance_tick({.pitch = -1});
    raise.advance_tick({.pitch = 1});
    REQUIRE(lower.snapshot().pose.skiPitch == raise.snapshot().pose.skiPitch);
    REQUIRE(lower.snapshot().pose.skiSpread == raise.snapshot().pose.skiSpread);
    REQUIRE(torso_angle(lower.snapshot().pose) < torso_angle(raise.snapshot().pose));
    for (int i = 0; i < 55; ++i) {
        lower.advance_tick({.pitch = -1});
        raise.advance_tick({.pitch = 1});
    }
    REQUIRE(raise.snapshot().state == JumpState::Flight);
    REQUIRE(lower.snapshot().state == JumpState::Flight);
    REQUIRE(raise.snapshot().pose.hip.angle > lower.snapshot().pose.hip.angle);
    REQUIRE(raise.snapshot().pose.neck.angle < lower.snapshot().pose.neck.angle);
    REQUIRE(raise.snapshot().pose.arm.angle > lower.snapshot().pose.arm.angle);
    REQUIRE(raise.snapshot().pose.knee.angle < lower.snapshot().pose.knee.angle);
    REQUIRE(raise.snapshot().velocity.x < lower.snapshot().velocity.x);
}

TEST_CASE("Joint spring starts smoothly and converges without overshoot", "[anim-02]") {
    JointState joint;
    constexpr JointSpec spec{70., 16., -1., 1., 3.5};
    update_joint(joint, 1., spec, fixed_dt);
    REQUIRE(joint.angle > 0.);
    REQUIRE(joint.angle < 1.);
    REQUIRE(joint.angularVelocity > 0.);
    for (int tick = 0; tick < 480; ++tick) {
        update_joint(joint, 1., spec, fixed_dt);
        REQUIRE(joint.angle <= 1.);
    }
    REQUIRE_THAT(joint.angle, WithinAbs(1., .002));
    REQUIRE(std::abs(joint.angularVelocity) < .02);
}

TEST_CASE("Joint constraints clamp angle and stop outward angular velocity", "[anim-02]") {
    JointState joint;
    constexpr JointSpec spec{100., 0., -.2, .2, .5};
    for (int i = 0; i < 40; ++i) update_joint(joint, 1., spec, .01);
    REQUIRE(joint.angle == .2);
    REQUIRE(joint.angularVelocity == 0.);
    for (int i = 0; i < 80; ++i) update_joint(joint, -1., spec, .01);
    REQUIRE(joint.angle == -.2);
    REQUIRE(joint.angularVelocity == 0.);
    REQUIRE_THROWS_AS(update_joint(joint, 0., spec, 0.), std::invalid_argument);
}

TEST_CASE("Joint dynamics remain stable across render rates", "[anim-02]") {
    std::vector<double> angles;
    for (const int fps : {30, 60, 144, 240}) {
        JointState joint;
        for (int frame = 0; frame < 2 * fps; ++frame) update_joint(joint, .7, {}, 1. / fps);
        angles.push_back(joint.angle);
    }
    for (const double angle : angles) REQUIRE_THAT(angle, WithinAbs(angles.front(), .0005));
}

TEST_CASE("Flight pose carries interpolated joint dynamics independently of FPS", "[anim-02]") {
    const auto hill = ski::sim::hill::load_hill(SKI_TEST_HILL);
    std::vector<double> angles;
    for (const int fps : {30, 60, 144, 240}) {
        JumpSimulation sim(hill);
        for (int tick = 0; tick < 2000 && sim.snapshot().state != JumpState::Flight; ++tick)
            sim.advance_tick({.start = true, .parallelLanding = true});
        sim.advance_tick({.pitch = 1.});
        REQUIRE(sim.snapshot().pose.bodyLean.angle > 0.);
        REQUIRE(sim.snapshot().pose.bodyLean.angle < 1.);
        REQUIRE(sim.snapshot().pose.bodyLean.angularVelocity > 0.);
        const auto interpolated = sim.interpolated(.5);
        REQUIRE(interpolated.pose.bodyLean.angle < sim.snapshot().pose.bodyLean.angle);
        for (int frame = 0; frame < fps / 2; ++frame) sim.advance_frame(1. / fps, {.pitch = 1.});
        angles.push_back(sim.snapshot().pose.bodyLean.angle);
    }
    for (const double angle : angles) REQUIRE_THAT(angle, WithinAbs(angles.front(), 1e-10));
}
