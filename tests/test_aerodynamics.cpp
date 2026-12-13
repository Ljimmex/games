#include "ski_sim/physics/jump_sim.hpp"
#include "ski_sim/physics/ski_rig.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <glm/geometric.hpp>
#include <cmath>
#include <limits>
#include <numbers>

using namespace ski::sim::physics;
using Catch::Matchers::WithinAbs;

TEST_CASE("Three aerodynamic surfaces spend one pressure-area budget", "[anim-05]") {
    const auto flat = flight_loads({30,0,0}, 0., 0., 0.);
    const double drag = .5 * air_density * 30. * 30. * flight_area_m2 * .13;
    REQUIRE_THAT(flat.drag.x, WithinAbs(-drag, 1e-10));
    REQUIRE_THAT(flat.body.drag.x, WithinAbs(-.30 * drag, 1e-10));
    for (const auto& ski : flat.skis)
        REQUIRE_THAT(ski.drag.x, WithinAbs(-.35 * drag, 1e-10));

    JumperPose pose{.skiPitch=.3, .bank=.1};
    pose.skis[0].yaw.angle=.22;
    pose.skis[1].yaw.angle=-.14;
    const glm::dvec3 flow{26,-3,4};
    const auto loads = flight_loads(flow, pose);
    REQUIRE_THAT(glm::length(loads.lift-loads.body.lift-loads.skis[0].lift-loads.skis[1].lift),
                 WithinAbs(0., 1e-10));
    REQUIRE_THAT(glm::length(loads.drag-loads.body.drag-loads.skis[0].drag-loads.skis[1].drag),
                 WithinAbs(0., 1e-10));
    for (const auto& surface : {loads.body, loads.skis[0], loads.skis[1]}) {
        REQUIRE_THAT(glm::dot(surface.lift, flow), WithinAbs(0., 1e-9));
        REQUIRE(glm::dot(surface.drag, flow) < 0);
    }
}

TEST_CASE("Only the moving ski sees its own angular velocity and torque", "[anim-05]") {
    JumperPose pose{.skiPitch=.25};
    const glm::dvec3 flow{25,0,0};
    const auto still = flight_loads(flow, pose);
    pose.skis[0].pitch.angularVelocity = 2.;
    const auto moving = flight_loads(flow, pose);
    REQUIRE(moving.skis[0].angleOfAttack < still.skis[0].angleOfAttack);
    REQUIRE(moving.skis[0].airspeed != still.skis[0].airspeed);
    REQUIRE(moving.skis[0].moment != still.skis[0].moment);
    REQUIRE(moving.skis[1].moment == still.skis[1].moment);
    REQUIRE(moving.skis[1].lift == still.skis[1].lift);
    REQUIRE(moving.body.lift == still.body.lift);
    REQUIRE(moving.lift != still.lift);

    pose.skis = {};
    FlightLoads pulse;
    pulse.skis[0].moment = {1., 5., 8.};
    advance_skis(pose, pulse, 0., fixed_dt);
    REQUIRE(pose.skis[0].pitch.angularVelocity > 0.);
    REQUIRE(pose.skis[0].yaw.angularVelocity > 0.);
    REQUIRE(pose.skis[0].roll.angularVelocity > 0.);
    REQUIRE(pose.skis[1].pitch.angularVelocity == 0.);
    REQUIRE(pose.skis[1].yaw.angularVelocity == 0.);
    REQUIRE(pose.skis[1].roll.angularVelocity == 0.);
    REQUIRE(flight_loads(flow, pose).lift != still.lift);
    bool crossed = false;
    for (int tick = 0; tick < 240; ++tick) {
        advance_skis(pose, {}, 0., fixed_dt);
        crossed |= pose.skis[0].pitch.angle < 0.;
    }
    REQUIRE(crossed);
    REQUIRE(std::abs(pose.skis[0].pitch.angle) < 1e-8);
    REQUIRE(std::abs(pose.skis[0].pitch.angularVelocity) < 1e-7);
}

TEST_CASE("Reversed crosswind mirrors ski moments, attitudes and lateral travel", "[anim-05]") {
    const auto hill = ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL);
    const auto fly = [&](double wind, double balance) {
        JumpSimulation sim(hill, {.gateNumber=14, .windMps={0,0,wind}});
        for (int i=0; i<880; ++i) {
            const auto lead=sim.estimated_time_to_lip();
            sim.advance_tick({.start=true, .balance=balance, .takeoff=lead && *lead<=ideal_lead_seconds});
        }
        REQUIRE(sim.snapshot().state==JumpState::Flight);
        return sim;
    };
    const auto calm=fly(0,0), right=fly(5,0), left=fly(-5,0), steering=fly(0,.6);
    REQUIRE_THAT(calm.snapshot().position.z, WithinAbs(0., 1e-10));
    REQUIRE(right.snapshot().position.z > .01);
    REQUIRE_THAT(right.snapshot().position.z, WithinAbs(-left.snapshot().position.z, 1e-9));
    REQUIRE(steering.snapshot().position.z > .1);
    const auto& controlled=steering.snapshot().pose.skis;
    REQUIRE(controlled[0].pitch.angle < controlled[1].pitch.angle);
    REQUIRE(controlled[0].yaw.angle < -controlled[1].yaw.angle);
    REQUIRE(controlled[0].roll.angle != -controlled[1].roll.angle);
    const auto& loads=right.last_flight_loads().skis;
    REQUIRE(std::abs(loads[0].angleOfAttack-loads[1].angleOfAttack) > 1e-5);
    REQUIRE(std::abs(loads[0].lift.y-loads[1].lift.y) > 1.);
    for (size_t i : {0,1}) {
        const auto& a=right.snapshot().pose.skis[i];
        const auto& b=left.snapshot().pose.skis[1-i];
        REQUIRE_THAT(a.pitch.angle, WithinAbs(b.pitch.angle, 1e-10));
        REQUIRE_THAT(a.yaw.angle, WithinAbs(-b.yaw.angle, 1e-10));
        REQUIRE_THAT(a.roll.angle, WithinAbs(-b.roll.angle, 1e-10));
        REQUIRE_THAT(loads[i].lift.y, WithinAbs(left.last_flight_loads().skis[1-i].lift.y, 1e-9));
        REQUIRE_THAT(loads[i].moment.x, WithinAbs(-left.last_flight_loads().skis[1-i].moment.x, 1e-9));
    }

    // Starting from identical flight states, opening the V first changes the
    // angular velocity. The trajectory can change only through subsequent loads.
    auto wide=calm, narrow=calm;
    wide.advance_tick({.skiSpread=1.});
    narrow.advance_tick({.skiSpread=-1.});
    REQUIRE(wide.snapshot().velocity==narrow.snapshot().velocity);
    REQUIRE(wide.snapshot().pose.skis[0].yaw.angularVelocity >
            narrow.snapshot().pose.skis[0].yaw.angularVelocity);
    for (int tick=0; tick<60; ++tick) {
        const auto initial=wide.snapshot().velocity;
        wide.advance_tick({.skiSpread=1.});
        narrow.advance_tick({.skiSpread=-1.});
        const auto& forces=wide.last_flight_loads();
        const auto acceleration=(forces.lift+forces.drag)/75. + glm::dvec3(0,-9.81,-2.5*initial.z);
        REQUIRE_THAT(glm::length(wide.snapshot().velocity-initial-fixed_dt*acceleration), WithinAbs(0.,1e-10));
    }
    REQUIRE(std::abs(wide.snapshot().position.y-narrow.snapshot().position.y)>.001);
}

TEST_CASE("Both ski drives respect travel and rate limits under sustained overload", "[anim-05]") {
    JumperPose pose{};
    FlightLoads loads;
    for (int i=0; i<500; ++i) {
        const double sign = i%60 < 30 ? 1. : -1.;
        loads.skis[0].moment = glm::dvec3(1e5*sign);
        loads.skis[1].moment = -loads.skis[0].moment;
        advance_skis(pose, loads, 0., fixed_dt);
        for (double side : ski_sides) {
            const auto& ski=pose.skis[ski_index(side)];
            REQUIRE(std::abs(ski.pitch.angle)<=max_ski_pitch);
            REQUIRE(std::abs(ski.roll.angle)<=max_ski_roll);
            REQUIRE(-side*ski.yaw.angle>=0.);
            REQUIRE(-side*ski.yaw.angle<=max_ski_spread);
            REQUIRE(std::abs(ski.pitch.angularVelocity)<=2.4);
            REQUIRE(std::abs(ski.yaw.angularVelocity)<=2.8);
            REQUIRE(std::abs(ski.roll.angularVelocity)<=3.5);
        }
    }
}

TEST_CASE("Independent ski angles and rates interpolate and replay across frame rates", "[anim-05]") {
    JumpSimulation launch(ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL), {.gateNumber=14, .windMps={0,0,4}});
    for (int tick=0; tick<1500 && !launch.lip_speed_kmh(); ++tick) {
        const auto lead=launch.estimated_time_to_lip();
        launch.advance_tick({.start=true, .takeoff=lead && *lead<=ideal_lead_seconds});
    }
    REQUIRE(launch.snapshot().state==JumpState::Takeoff);
    const JumpInput input{.pitch=-.25, .balance=.5, .skiSpread=.4};
    auto reference=launch;
    for (int i=0; i<120; ++i) reference.advance_tick(input);
    for (int fps : {30,60,144,240}) {
        auto sim=launch;
        for (int i=0; i<fps; ++i) sim.advance_frame(1./fps,input);
        const auto before=sim.snapshot();
        REQUIRE(before.state==JumpState::Flight);
        REQUIRE(before.position==reference.snapshot().position);
        sim.advance_tick({.balance=-1., .skiSpread=-1.});
        const auto mid=sim.interpolated(.5);
        for (size_t i : {0,1}) {
            for (auto axis : {&SkiState::pitch, &SkiState::yaw, &SkiState::roll}) {
                const auto& a=before.pose.skis[i].*axis;
                const auto& b=sim.snapshot().pose.skis[i].*axis;
                const auto& m=mid.pose.skis[i].*axis;
                REQUIRE(a.angle==(reference.snapshot().pose.skis[i].*axis).angle);
                REQUIRE(a.angularVelocity==(reference.snapshot().pose.skis[i].*axis).angularVelocity);
                REQUIRE_THAT(m.angle, WithinAbs(.5*(a.angle+b.angle), 1e-12));
                REQUIRE_THAT(m.angularVelocity, WithinAbs(.5*(a.angularVelocity+b.angularVelocity), 1e-12));
            }
        }
    }
}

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
    JumperPose invalid;
    invalid.skis[1].roll.angularVelocity = std::numeric_limits<double>::quiet_NaN();
    REQUIRE_THROWS_AS(flight_loads({25,0,0}, invalid), std::invalid_argument);
    for (int i = 0; i < 4000 && !terminal(sim.snapshot().state); ++i) {
        sim.advance_tick({.start = true, .pitch = i % 2 ? huge : -huge, .balance = huge, .skiSpread = huge});
        REQUIRE(std::isfinite(glm::length(sim.snapshot().position)));
        REQUIRE(glm::length(sim.snapshot().velocity) <= max_flight_speed + 1e-9);
        if (sim.snapshot().state==JumpState::Flight) {
            for (const auto& ski : sim.last_flight_loads().skis) {
                REQUIRE(std::isfinite(glm::length(ski.moment)));
                REQUIRE(std::isfinite(ski.angleOfAttack));
                REQUIRE(ski.airspeed<=max_flight_speed+1e-9);
            }
        }
    }
    REQUIRE(sim.lip_speed_kmh().has_value());
    REQUIRE(terminal(sim.snapshot().state));
}
