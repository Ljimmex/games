#include "ski_sim/physics/joint_dynamics.hpp"
#include "ski_sim/physics/jump_sim.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>
#include <stdexcept>
#include <vector>

using namespace ski::sim::physics;
using Catch::Matchers::WithinAbs;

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
