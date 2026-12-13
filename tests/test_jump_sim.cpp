#include "ski_sim/physics/jump_sim.hpp"
#include "ski_sim/physics/ski_rig.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <glm/geometric.hpp>

#include <cmath>
#include <limits>
#include <type_traits>
#include <vector>

using namespace ski::sim::physics;
using Catch::Matchers::WithinAbs;

namespace {

void run_to_state(JumpSimulation& simulation, JumpState state) {
    const JumpInput input{.start = true, .parallelLanding = true};
    for (int i = 0; simulation.snapshot().state != state && i < 10'000; ++i)
        simulation.advance_tick(input);
}

} // namespace

TEST_CASE("One-ski takeoffs lose impulse and turn towards the pushing ski", "[phys-06]") {
    const auto hill = ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL);
    struct Trial { double impulse, bank, lateralSpeed, lateralDistance, distance; };
    const auto jump = [&](TakeoffFoot foot) {
        JumpSimulation sim(hill, {.gateNumber = 14});
        for (int tick = 0; tick < 2000 && !sim.takeoff_result(); ++tick) {
            const auto lead = sim.estimated_time_to_lip();
            sim.advance_tick({.start = true, .takeoff = lead && *lead <= ideal_lead_seconds, .takeoffFoot = foot});
        }
        REQUIRE(sim.takeoff_result().value().foot == foot);
        const auto launch = sim.snapshot();
        run_to_state(sim, JumpState::Landing);
        const auto landing = sim.landing_result().value();
        return Trial{sim.takeoff_result()->impulseNs, launch.pose.bank, launch.velocity.z,
                     landing.position.z, landing.distanceMeters.value()};
    };
    const auto both = jump(TakeoffFoot::Both), left = jump(TakeoffFoot::Left), right = jump(TakeoffFoot::Right);
    REQUIRE_THAT(left.impulse, WithinAbs(.7 * both.impulse, 1e-8));
    REQUIRE(left.impulse == right.impulse);
    REQUIRE(left.bank < 0);
    REQUIRE(left.lateralSpeed < 0);
    REQUIRE(left.lateralDistance < -0.1);
    REQUIRE_THAT(right.lateralDistance, WithinAbs(-left.lateralDistance, 1e-4));
    REQUIRE_THAT(both.lateralDistance, WithinAbs(0.0, 1e-4));
    REQUIRE(left.distance == right.distance);
    REQUIRE(left.distance < both.distance);
}

TEST_CASE("Prediction guides a progressive brace and an IK-limited recovery", "[anim-06]") {
    const auto hill = ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL);
    for (bool reverse : {false, true}) {
        JumpSimulation sim(hill, {.gateNumber = 14});
        REQUIRE_FALSE(sim.predicted_landing());
        bool pressed = false;
        double forecast = 0.;
        for (int i = 0; i < 1500 && !sim.landing_result(); ++i) {
            const auto lead = sim.estimated_time_to_lip();
            const auto prediction = sim.predicted_landing();
            const bool press = !pressed && prediction && prediction->seconds <= .32;
            const auto before = sim.snapshot().pose;
            if (prediction) {
                REQUIRE(prediction->seconds >= 0.);
                REQUIRE(prediction->seconds <= prediction_horizon);
                forecast = sim.snapshot().time + prediction->seconds;
            }
            sim.advance_tick({.start=true, .telemark=press, .takeoff=lead && *lead<=ideal_lead_seconds,
                              .reverseTelemark=reverse});
            const auto& pose = sim.snapshot().pose;
            REQUIRE(std::abs(pose.landingBlend - before.landingBlend) <= 5. * fixed_dt + 1e-10);
            if (press) {
                pressed = true;
                REQUIRE(before.landingBlend == 0.);
                REQUIRE(pose.landingBlend > 0.);
                REQUIRE(sim.interpolated(.5).pose.landingBlend == .5 * pose.landingBlend);
            }
        }
        REQUIRE(pressed);
        REQUIRE_FALSE(sim.predicted_landing());
        REQUIRE(sim.landing_result());
        const auto hit = *sim.landing_result();
        REQUIRE_THAT(forecast, WithinAbs(hit.timeSeconds, fixed_dt));
        REQUIRE(hit.style == LandingStyle::Telemark);
        REQUIRE_THAT(hit.ankleLeadMeters, WithinAbs(reverse ? -.30 : .30, .002));
        REQUIRE(hit.requiredTravelMeters < hit.availableTravelMeters);
        const auto pose = sim.snapshot().pose;
        REQUIRE(pose.landingBlend == 1.);
        REQUIRE(pose.legReserve > 0.);
        const LegRig contact(pose, SkiRig(pose));
        const auto& front = contact.legs[reverse ? 0 : 1];
        const auto& back = contact.legs[reverse ? 1 : 0];
        REQUIRE(glm::length(front.socket-front.ankle) < glm::length(back.socket-back.ankle));
        for (int i = 0; i < 11; ++i) sim.advance_tick({});
        const auto loaded = sim.snapshot().pose;
        REQUIRE_THAT(loaded.impactCompression * max_compression, WithinAbs(hit.requiredTravelMeters, .001));
        REQUIRE(LegRig(loaded, SkiRig(loaded)).pelvis.y < contact.pelvis.y - .06);
        for (int i = 0; i < 150; ++i) sim.advance_tick({});
        REQUIRE(sim.snapshot().pose.impactCompression == 0.);
        REQUIRE(sim.snapshot().pose.footStagger == 0.);
        REQUIRE(sim.landing_result()->style == LandingStyle::Telemark);
    }
}

TEST_CASE("Early braking costs distance and late closure can leave skis too wide", "[anim-06]") {
    const auto hill = ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL);
    struct Trial { LandingResult hit; double drag; };
    auto jump = [&](int press, double spread) {
        JumpSimulation sim(hill, {.gateNumber=14});
        double drag = 0.;
        for (int tick=1; tick<=1500 && !sim.landing_result(); ++tick) {
            const auto lead = sim.estimated_time_to_lip();
            sim.advance_tick({.start=true, .telemark=tick==press,
                              .takeoff=lead && *lead<=ideal_lead_seconds, .skiSpread=spread});
            if (tick == 1000) drag = glm::length(sim.last_flight_loads().body.drag);
        }
        return Trial{sim.landing_result().value(), drag};
    };
    const auto early = jump(959, 0.), timed = jump(1019, 0.);
    REQUIRE(early.hit.style == LandingStyle::Telemark);
    REQUIRE(timed.hit.style == LandingStyle::Telemark);
    REQUIRE(early.drag > timed.drag);
    REQUIRE(early.hit.rawDistanceMeters.value() < timed.hit.rawDistanceMeters.value());
    REQUIRE(early.hit.requiredTravelMeters > timed.hit.requiredTravelMeters);
    const auto narrow = jump(1038, -1.).hit, wide = jump(1038, 1.).hit;
    REQUIRE(narrow.style == LandingStyle::Telemark);
    REQUIRE(wide.telemarkLeadSeconds.value() > .08);
    REQUIRE(wide.ankleLeadMeters > .20);
    REQUIRE(wide.normalSpeedMps < 6.);
    REQUIRE(wide.maxOpeningRadians > .18);
    REQUIRE(wide.style == LandingStyle::Fall);
}

TEST_CASE("Changing to parallel still requires both ankles to line up", "[anim-06]") {
    for (int chord : {1040, 1054}) {
        JumpSimulation sim(ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL), {.gateNumber=14});
        for (int tick=1; tick<=1500 && !sim.landing_result(); ++tick) {
            const auto lead = sim.estimated_time_to_lip();
            sim.advance_tick({.start=true, .telemark=tick==1019, .takeoff=lead && *lead<=ideal_lead_seconds,
                              .parallelLanding=tick==chord});
        }
        const auto hit = sim.landing_result().value();
        REQUIRE(hit.timeSeconds - (chord - 1) * fixed_dt >= .08);
        REQUIRE((std::abs(hit.ankleLeadMeters) <= .05) == (chord == 1040));
        REQUIRE(hit.style == (chord == 1040 ? LandingStyle::Parallel : LandingStyle::Fall));
    }
}

TEST_CASE("Telemark uses the airborne press edge and fractional touchdown time", "[phys-05]") {
    const auto hill = ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL);
    JumpSimulation sim(hill, {.gateNumber = 14});
    std::uint64_t press_tick = 1019;
    LandingStyle expected = LandingStyle::Telemark;
    SECTION("timed press") { expected = LandingStyle::Telemark; }
    SECTION("early and held") { press_tick = 959; }
    SECTION("last safe tick") { press_tick = 1059; }
    SECTION("one tick later") { press_tick = 1060; expected = LandingStyle::Fall; }
    SECTION("after landing") { press_tick = 1064; expected = LandingStyle::Fall; }
    SECTION("held from gate") { press_tick = 1; expected = LandingStyle::Fall; }
    for (std::uint64_t tick = 1; tick <= 2000 && !sim.landing_result(); ++tick) {
        const auto lead = sim.estimated_time_to_lip();
        sim.advance_tick({.start = true, .telemark = tick >= press_tick,
                          .takeoff = lead && *lead <= ideal_lead_seconds});
    }
    CAPTURE(press_tick, expected);
    REQUIRE(sim.snapshot().state == (expected == LandingStyle::Fall ? JumpState::Fall : JumpState::Landing));
    REQUIRE(sim.landing_result().has_value());
    const auto result = *sim.landing_result();
    REQUIRE(result.style == expected);
    REQUIRE(result.timeSeconds > sim.snapshot().time - fixed_dt);
    REQUIRE(result.timeSeconds < sim.snapshot().time);
    REQUIRE(result.contactPosition.y == sim.profile().sample_height(result.contactPosition.x));
    if (press_tick == 1019) {
        REQUIRE_THAT(*result.rawDistanceMeters, WithinAbs(89.222582, 1e-6));
        REQUIRE(result.distanceMeters == 89.);
        REQUIRE(*result.rawDistanceMeters == sim.profile().distance_at_contact(result.position.x));
    }
    REQUIRE_FALSE(result.inMeasurementRange.has_value());
    REQUIRE(sim.fall_line_status() == FallLineStatus::BeforeOrOn);
    if (press_tick > sim.snapshot().tick) {
        REQUIRE_FALSE(result.telemarkLeadSeconds);
        while (sim.snapshot().tick + 1 < press_tick) sim.advance_tick({});
        sim.advance_tick({.telemark = true});
        REQUIRE(sim.snapshot().state == JumpState::Fall);
    } else if (press_tick == 1) {
        REQUIRE_FALSE(result.telemarkLeadSeconds);
    } else {
        REQUIRE(result.telemarkLeadSeconds.has_value());
        REQUIRE_THAT(*result.telemarkLeadSeconds,
                     WithinAbs(result.timeSeconds - (press_tick - 1) * fixed_dt, 1e-12));
        REQUIRE((*result.telemarkLeadSeconds < .08) == (expected == LandingStyle::Fall));
    }
    REQUIRE(sim.snapshot().velocity.x > 0);
    if (expected == LandingStyle::Fall) {
        for (int i = 0; i < 4000 && !sim.fall_settled(); ++i) sim.advance_tick({});
        REQUIRE(sim.fall_settled());
    } else {
        REQUIRE(sim.snapshot().pose.footStagger > 0);
        REQUIRE(sim.snapshot().position.x > result.position.x);
        run_to_state(sim, JumpState::Finished);
        REQUIRE(sim.snapshot().state == JumpState::Finished);
        REQUIRE(sim.snapshot().velocity == glm::dvec3(0));
        REQUIRE(sim.fall_line_status() == FallLineStatus::Passed);
    }
    REQUIRE(sim.snapshot().position.x > result.position.x + 50);
    REQUIRE(sim.landing_result()->distanceMeters == result.distanceMeters);
    REQUIRE(sim.landing_result()->style == expected);
}

TEST_CASE("Parallel landing needs time to prepare before ski contact", "[phys-05]") {
    JumpSimulation sim(ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL), {.gateNumber = 14});
    int press_tick = 1019;
    LandingStyle expected = LandingStyle::Parallel;
    SECTION("on time") {}
    SECTION("last safe tick") { press_tick = 1060; }
    SECTION("too late in flight") { press_tick = 1061; expected = LandingStyle::Fall; }
    for (int tick = 1; tick <= 2000 && !sim.landing_result(); ++tick) {
        const auto lead = sim.estimated_time_to_lip();
        sim.advance_tick({.start = true, .takeoff = lead && *lead <= ideal_lead_seconds,
                          .parallelLanding = tick >= press_tick});
    }
    REQUIRE(sim.landing_result().has_value());
    const auto& result = *sim.landing_result();
    const double lead = result.timeSeconds - (press_tick - 1) * fixed_dt;
    CAPTURE(lead, result.style, result.normalSpeedMps, result.pitchErrorRadians);
    REQUIRE(lead > 0);
    REQUIRE((lead < .08) == (expected == LandingStyle::Fall));
    REQUIRE(result.style == expected);
    REQUIRE(sim.snapshot().state == (expected == LandingStyle::Fall ? JumpState::Fall : JumpState::Landing));
}

TEST_CASE("Verified fall line distinguishes falls before, exactly on and after it", "[phys-05]") {
    auto hill = ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpSimulation reference(hill);
    run_to_state(reference, JumpState::Outrun);
    for (int i = 0; i < 2000 && reference.snapshot().position.x < 76; ++i) reference.advance_tick({});
    REQUIRE(reference.snapshot().position.x >= 76);
    const auto fall_at = reference.snapshot();
    double line_x = fall_at.position.x;
    FallLineStatus expected = FallLineStatus::BeforeOrOn;
    SECTION("before") { line_x += 0.01; }
    SECTION("on") {}
    SECTION("after") { line_x -= 0.01; expected = FallLineStatus::Passed; }
    hill.reference.emplace().fallLineX = line_x;
    hill.reference->measurementRangeMeters = ski::sim::hill::MeasurementRange{10, 20};
    JumpSimulation sim(hill);
    for (std::uint64_t i = 0; i < fall_at.tick; ++i) sim.advance_tick({.start = true, .parallelLanding = true});
    REQUIRE(sim.snapshot().position == fall_at.position);
    sim.advance_tick({.balance = 1});
    REQUIRE(sim.snapshot().state == JumpState::Fall);
    REQUIRE(sim.fall_line_status() == expected);
    REQUIRE(sim.landing_result()->style == LandingStyle::Parallel);
    REQUIRE(sim.landing_result()->inMeasurementRange == true);
}

TEST_CASE("A fast impact is caught inside the tick even without distance markers", "[phys-05]") {
    auto hill = ski::sim::hill::load_hill(SKI_TEST_HILL);
    hill.landing = {{0, -40, 20, 0}, {68, -40, 20, 0}};
    hill.outrun = {{68, -40, 20, 0}, {95, -40, 20, 0}};
    hill.measuredMarkers.clear();
    JumpSimulation sim(hill);
    run_to_state(sim, JumpState::Fall);
    REQUIRE(sim.snapshot().state == JumpState::Fall);
    const auto hit = sim.landing_result().value();
    REQUIRE(hit.style == LandingStyle::Fall);
    REQUIRE(hit.normalSpeedMps > 8);
    REQUIRE(hit.requiredTravelMeters > hit.availableTravelMeters);
    REQUIRE(hit.timeSeconds > sim.snapshot().time - fixed_dt);
    REQUIRE(hit.timeSeconds < sim.snapshot().time);
    REQUIRE(sim.snapshot().position == hit.position);
    REQUIRE(hit.contactPosition.y == -40);
    REQUIRE_FALSE(hit.rawDistanceMeters);
    REQUIRE_FALSE(hit.distanceMeters);
    REQUIRE(sim.fall_line_status() == FallLineStatus::Unverified);
}

TEST_CASE("Ground motion follows the profile and brakes before leaving the outrun", "[phys-05]") {
    const auto hill = ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpSimulation sim(hill);
    run_to_state(sim, JumpState::Landing);
    unsigned slowing_ticks = 0;
    for (int i = 0; i < 2000 && !terminal(sim.snapshot().state); ++i) {
        const auto before = sim.snapshot();
        sim.advance_tick({});
        const auto& after = sim.snapshot();
        REQUIRE(after.position.x >= before.position.x);
        REQUIRE(after.position.y == sim.profile().sample_height(after.position.x));
        REQUIRE_THAT(glm::dot(after.velocity, sim.profile().sample_normal(after.position.x)), WithinAbs(0, 1e-10));
        if (after.position.x >= hill.outrun.front().x && after.velocity.x < before.velocity.x)
            ++slowing_ticks;
    }
    REQUIRE(slowing_ticks > 100);
    REQUIRE(sim.snapshot().state == JumpState::Finished);
    REQUIRE_THAT(sim.snapshot().position.x, WithinAbs(hill.outrun.back().x, 1e-8));
    REQUIRE(sim.snapshot().velocity == glm::dvec3(0));
}

TEST_CASE("Touchdown distances round down across the half-metre boundary", "[phys-05]") {
    auto hill = ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpSimulation baseline(hill);
    run_to_state(baseline, JumpState::Landing);
    const double x = baseline.landing_result().value().position.x;
    hill.reference.emplace().measurementRangeMeters = ski::sim::hill::MeasurementRange{10.5, 15.0};
    struct DistanceCase { double raw, awarded; bool in_range; };
    for (auto [raw, awarded, in_range] : {DistanceCase{10.499999, 10., false}, {10.5, 10.5, true},
                                          {10.999999, 10.5, true}, {11., 11., true}}) {
        hill.measuredMarkers = {{x, raw}, {x + 1, raw + 1}};
        JumpSimulation sim(hill);
        run_to_state(sim, JumpState::Landing);
        const auto result = sim.landing_result().value();
        REQUIRE(result.rawDistanceMeters == raw);
        REQUIRE(result.distanceMeters == awarded);
        REQUIRE(result.inMeasurementRange == in_range);
    }
}

TEST_CASE("No landing button causes a fall even on a soft impact", "[phys-05]") {
    JumpSimulation sim(ski::sim::hill::load_hill(SKI_TEST_HILL));
    for (int i = 0; i < 2000 && sim.snapshot().state != JumpState::Flight; ++i) sim.advance_tick({.start = true});
    REQUIRE(sim.snapshot().state == JumpState::Flight);
    for (int i = 0; i < 2000 && !terminal(sim.snapshot().state); ++i) sim.advance_tick({});
    const auto hit = sim.landing_result().value();
    REQUIRE(hit.normalSpeedMps < 8);
    REQUIRE(std::abs(hit.pitchErrorRadians) < .40);
    REQUIRE(hit.style == LandingStyle::Fall);
}

TEST_CASE("Landing buttons prepare telemark or parallel posture during flight", "[phys-05]") {
    const auto hill = ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpSimulation telemark(hill);
    for (int i = 0; i < 2000 && telemark.snapshot().state != JumpState::Flight; ++i)
        telemark.advance_tick({.start = true});
    const auto flight_pose = telemark.snapshot().pose;
    for (int i = 0; i < 12; ++i) telemark.advance_tick({.telemark = true});
    REQUIRE(telemark.snapshot().pose.footStagger > 0);
    REQUIRE(telemark.snapshot().pose.skiSpread < flight_pose.skiSpread);
    REQUIRE_THAT(telemark.snapshot().pose.extension, WithinAbs(.35, 1e-12));
    for (int i = 0; i < 2000 && telemark.snapshot().state != JumpState::Landing; ++i)
        telemark.advance_tick({});
    REQUIRE(telemark.landing_result().value().style == LandingStyle::Telemark);

    JumpSimulation parallel(hill);
    for (int i = 0; i < 2000 && parallel.snapshot().state != JumpState::Flight; ++i)
        parallel.advance_tick({.start = true});
    parallel.advance_tick({.parallelLanding = true});
    for (int i = 0; i < 2000 && parallel.snapshot().state != JumpState::Landing; ++i)
        parallel.advance_tick({});
    REQUIRE(parallel.landing_result().value().style == LandingStyle::Parallel);
    REQUIRE(parallel.snapshot().pose.footStagger == 0);
}

TEST_CASE("Ski tips report the actual snow contact while the body stays above it", "[phys-05]") {
    JumpSimulation sim(ski::sim::hill::load_hill(SKI_TEST_HILL));
    run_to_state(sim, JumpState::Landing);
    const auto result = sim.landing_result().value();
    REQUIRE(result.contactPosition.y == sim.profile().sample_height(result.contactPosition.x));
    REQUIRE(result.position.y >= sim.profile().sample_height(result.position.x) - 1e-9);
    REQUIRE(glm::length(result.contactPosition - result.position) > .1);
    REQUIRE_THAT(glm::dot(sim.snapshot().velocity, sim.profile().sample_normal(sim.snapshot().position.x)),
                 WithinAbs(0.0, 1e-9));
}

TEST_CASE("A fall slides to rest with continuous body and ski motion", "[phys-05]") {
    JumpSimulation sim(ski::sim::hill::load_hill(SKI_TEST_HILL));
    for (int i = 0; i < 2000 && sim.snapshot().state != JumpState::Flight; ++i) sim.advance_tick({.start = true});
    REQUIRE(sim.snapshot().state == JumpState::Flight);
    for (int i = 0; i < 2000 && sim.snapshot().state != JumpState::Fall; ++i)
        sim.advance_tick({.pitch = 1.0});
    REQUIRE(sim.snapshot().state == JumpState::Fall);
    const auto initial = sim.snapshot();
    REQUIRE(initial.velocity.x > 0);
    REQUIRE(initial.pose.impactCompression > 0);
    double progress = initial.pose.fallProgress;
    for (int i = 0; i < 4000 && !sim.fall_settled(); ++i) {
        const auto before = sim.snapshot();
        sim.advance_tick({});
        const auto& after = sim.snapshot();
        REQUIRE(after.position.x >= before.position.x);
        REQUIRE(glm::length(after.velocity) <= glm::length(before.velocity) + 1e-9);
        REQUIRE(after.pose.fallProgress >= progress);
        REQUIRE(after.pose.fallProgress <= 1.0);
        progress = after.pose.fallProgress;
    }
    REQUIRE(sim.fall_settled());
    REQUIRE(sim.snapshot().position.x > initial.position.x);
    REQUIRE(sim.snapshot().pose.fallProgress == 1.0);
    REQUIRE(std::abs(sim.snapshot().pose.bank) > 1.0);
    REQUIRE(sim.snapshot().pose.impactCompression == 0);
    REQUIRE(sim.snapshot().velocity == glm::dvec3(0));
    const auto tick = sim.snapshot().tick;
    sim.advance_tick({});
    REQUIRE(sim.snapshot().tick == tick);
}

TEST_CASE("An early inrun fall also follows the track to rest", "[phys-05]") {
    JumpSimulation sim(ski::sim::hill::load_hill(SKI_TEST_HILL));
    sim.advance_tick({.start = true});
    sim.advance_tick({.takeoff = true});
    for (int i = 0; i < 4000 && !sim.fall_settled(); ++i) sim.advance_tick({});
    REQUIRE(sim.snapshot().state == JumpState::Fall);
    REQUIRE(sim.fall_settled());
    REQUIRE(sim.snapshot().position.x >= sim.profile().inrun().min_x());
    REQUIRE(sim.snapshot().position.x <= 0);
    REQUIRE(sim.snapshot().position.y == sim.profile().inrun().sample(sim.snapshot().position.x).y);
    REQUIRE(sim.snapshot().velocity == glm::dvec3(0));
}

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

TEST_CASE("30 60 144 and 240 FPS produce the same jump and event history", "[phys-01]") {
    const auto definition = ski::sim::hill::load_hill(SKI_TEST_HILL);
    std::vector<JumpSnapshot> results;
    std::vector<double> lip_speeds;
    std::vector<std::vector<JumpStateEvent>> histories;
    for (const int fps : {30, 60, 144, 240}) {
        JumpSimulation simulation(definition);
        const JumpInput input{.start = true, .pitch = .1, .balance = .05, .parallelLanding = true};
        for (int frame = 0; frame < 18 * fps; ++frame)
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
    for (int i = 0; i < 5000 && !falling.fall_settled(); ++i) falling.advance_tick({});
    REQUIRE(falling.fall_settled());
    REQUIRE(falling.snapshot().tick > fall_tick);
    REQUIRE(falling.snapshot().velocity == glm::dvec3(0));
    const auto settled_tick = falling.snapshot().tick;
    const auto fall_events = falling.events().size();
    falling.advance_tick({});
    REQUIRE(falling.snapshot().tick == settled_tick);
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
                     sim.landing_result()->rawDistanceMeters.value()};
    };
    const auto coast = run(-1, 70);
    const auto ideal = run(ideal_lead_seconds, 70);
    const auto late = run(.025, 70);
    const auto novice = run(ideal_lead_seconds, 10);
    REQUIRE(ideal.crossing.tick == coast.crossing.tick);
    REQUIRE(ideal.lipSpeed == coast.lipSpeed);
    REQUIRE(std::abs(ideal.takeoff.timingErrorSeconds.value()) < fixed_dt);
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

TEST_CASE("An inrun takeoff near the table can clear the lip and reach the landing hill", "[phys-06]") {
    JumpSimulation sim(ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL), {.gateNumber = 14});
    for (int i = 0; i < 2000 && !sim.takeoff_result(); ++i) {
        const auto lead = sim.estimated_time_to_lip();
        sim.advance_tick({.start = true, .takeoff = lead && *lead <= .32});
    }
    REQUIRE(sim.snapshot().state == JumpState::Takeoff);
    REQUIRE(sim.snapshot().position.x < 0);
    REQUIRE_FALSE(sim.takeoff_result().value().timingErrorSeconds);
    REQUIRE_FALSE(sim.lip_speed_kmh());
    for (int i = 0; i < 3000 && !terminal(sim.snapshot().state); ++i) sim.advance_tick({});
    REQUIRE(terminal(sim.snapshot().state));
    REQUIRE(sim.lip_speed_kmh().value() > 0);
    REQUIRE(sim.landing_result().value().position.x > 0);
}

TEST_CASE("Early, held and airborne presses cannot produce a second takeoff", "[phys-03]") {
    const auto hill = ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpSimulation sim(hill);
    SECTION("The first tick after release launches from the gate and falls back onto the track") {
        sim.advance_tick({.start = true});
        sim.advance_tick({.takeoff = true});
        REQUIRE(sim.snapshot().state == JumpState::Takeoff);
        REQUIRE(sim.snapshot().position.x < 0);
        REQUIRE(sim.snapshot().position.y > sim.profile().inrun().sample(sim.snapshot().position.x).y);
        for (int i = 0; i < 200 && !terminal(sim.snapshot().state); ++i)
            sim.advance_tick({.takeoff = true});
        REQUIRE(sim.snapshot().state == JumpState::Fall);
        REQUIRE(sim.snapshot().position.y == sim.profile().inrun().sample(sim.snapshot().position.x).y);
        REQUIRE(sim.takeoff_result().value().impulseNs > 0);
        REQUIRE_FALSE(sim.takeoff_result()->timingErrorSeconds);
        REQUIRE_FALSE(sim.lip_speed_kmh());
        REQUIRE_FALSE(sim.landing_result());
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
