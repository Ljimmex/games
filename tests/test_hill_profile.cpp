#include "ski_sim/hill/hill_profile.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>
#include <limits>

using namespace ski::sim::hill;
using Catch::Matchers::WithinAbs;

TEST_CASE("Hill profile preserves the takeoff gap and continuous joins", "[hill-profile]") {
    const auto definition = load_hill(SKI_TEST_HILL);
    const HillProfile hill(definition);
    REQUIRE(hill.inrun().sample(0).y == 0);
    REQUIRE(hill.landing().sample(0).y == -2);
    const double join = hill.outrun().min_x();
    REQUIRE(hill.landing().sample(join).y == hill.outrun().sample(join).y);
    REQUIRE(hill.landing().sample(join).slope == hill.outrun().sample(join).slope);

    const auto& knot = definition.landing.at(1);
    for (double side : {-1e-8, 1e-8}) {
        const auto p = hill.landing().sample(knot.x + side);
        REQUIRE_THAT(p.y, WithinAbs(knot.y, 1e-8));
        REQUIRE_THAT(p.slope, WithinAbs(knot.slope, 1e-8));
    }
    REQUIRE_THAT(hill.landing().sample(17.5).width, WithinAbs(11.5, 1e-12));
    for (const auto& gate : definition.gates) {
        const double x = hill.inrun_x_at_s(gate.sInrunMeters);
        REQUIRE_THAT(hill.inrun_s_at_x(x), WithinAbs(gate.sInrunMeters, 1e-10));
    }
}

TEST_CASE("Constant slopes have exact arc lengths across unequal spans", "[hill-profile]") {
    auto definition = load_hill(SKI_TEST_HILL);
    definition.inrun = {{-12,9,4,-0.75}, {-4,3,4,-0.75}, {0,0,4,-0.75}};
    const HillProfile hill(definition);
    REQUIRE_THAT(hill.inrun_length(), WithinAbs(15, 1e-12));
    REQUIRE(hill.inrun_s_at_x(-12) == 0);
    REQUIRE(hill.inrun_x_at_s(hill.inrun_length()) == 0);
    REQUIRE_THAT(hill.inrun_s_at_x(-3), WithinAbs(11.25, 1e-12));
    REQUIRE_THAT(hill.inrun_x_at_s(10), WithinAbs(-4, 1e-12));
}

TEST_CASE("Horizontal endpoint tangents still produce curvature inside a span", "[hill-profile]") {
    auto definition = load_hill(SKI_TEST_HILL);
    definition.inrun = {{-10,10,4,0}, {0,0,4,0}};
    const HillProfile hill(definition);
    const auto p = hill.inrun().sample(-7.5);
    REQUIRE_THAT(p.y, WithinAbs(8.4375, 1e-12));
    REQUIRE_THAT(p.slope, WithinAbs(-1.125, 1e-12));
    REQUIRE(hill.inrun_length() > std::hypot(10., 10.));
}

TEST_CASE("Curved inrun agrees with independent parabolic arc integral", "[hill-profile]") {
    auto definition = load_hill(SKI_TEST_HILL);
    definition.inrun = {{-3,9,4,-6}, {-0.5,0.25,4,-1}, {0,0,4,0}};
    definition.gates.clear();
    const HillProfile hill(definition);
    const auto integral = [](double x) {
        return 0.5 * x * std::hypot(1., 2*x) + 0.25 * std::asinh(2*x);
    };
    REQUIRE_THAT(hill.inrun_length(), WithinAbs(-integral(-3), 3e-7));
    for (double x : {-2.91, -2.1, -1.275, -0.5, -0.13}) {
        const auto p = hill.inrun().sample(x);
        REQUIRE_THAT(p.y, WithinAbs(x*x, 1e-12));
        REQUIRE_THAT(p.slope, WithinAbs(2*x, 1e-12));
        REQUIRE_THAT(hill.inrun().angle_radians(x), WithinAbs(std::atan(2*x), 1e-12));
        const double s = integral(x) - integral(-3);
        REQUIRE_THAT(hill.inrun_s_at_x(x), WithinAbs(s, 1e-4));
        REQUIRE_THAT(hill.inrun_x_at_s(s), WithinAbs(x, 1e-4));
    }
}

TEST_CASE("Invalid geometry and out-of-range queries fail explicitly", "[hill-profile]") {
    auto definition = load_hill(SKI_TEST_HILL);
    const HillProfile hill(definition);
    REQUIRE_THROWS_AS(hill.inrun().sample(0.01), std::out_of_range);
    REQUIRE_THROWS_AS(hill.inrun().sample(std::numeric_limits<double>::quiet_NaN()), std::out_of_range);
    REQUIRE_THROWS_AS(hill.inrun_s_at_x(-51), std::out_of_range);
    REQUIRE_THROWS_AS(hill.inrun_x_at_s(-1), std::out_of_range);
    REQUIRE_THROWS_AS(hill.inrun_x_at_s(hill.inrun_length() + 1), std::out_of_range);
    definition.gates.front().sInrunMeters = hill.inrun_length() + 1;
    REQUIRE_THROWS_AS(HillProfile{definition}, std::invalid_argument);
    definition.gates.clear();
    definition.inrun.back().x = definition.inrun.front().x;
    REQUIRE_THROWS_AS(HillProfile{definition}, std::invalid_argument);
}
