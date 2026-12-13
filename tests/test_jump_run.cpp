#include "ski_sim/physics/jump_run.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>
#include <cmath>
#include <fstream>
#include <set>

using namespace ski::sim::physics;
using Catch::Matchers::WithinAbs;

namespace {
RunOptions gusty_bot() {
    RunOptions opts;
    opts.settings.mode = Difficulty::Simulation;
    opts.settings.ai = true;
    opts.settings.config.gateNumber = 14;
    opts.settings.config.weather = {.seed=42, .gustMps=1.5, .turbulenceMps=.4};
    return opts;
}
}

TEST_CASE("Weather is spatial, continuous, seeded and independent of sample order", "[anim-07]") {
    const glm::dvec3 p{40,0,0};
    Weather w{.seed=63, .gustMps=3., .turbulenceMps=1.};
    const WindField a({-1,0,0},w), b({-1,0,0},w);
    const auto sample = a.sample(p,4.8);
    REQUIRE(a.sample(p,4.3) != sample);
    REQUIRE(a.sample({40,0,4},4.8) != sample);
    REQUIRE(b.sample(p,4.8) == sample);
    REQUIRE(glm::length(a.sample({40.000001,0,0},4.800001)-sample) < .0001);
    ++w.seed;
    REQUIRE(WindField({-1,0,0},w).sample(p,4.8) != sample);
    const WindField sheltered({-4,0,2},{.shelters={{10,30,.75}}});
    REQUIRE(sheltered.sample({10,0,0},0) == glm::dvec3(-4,0,2));
    REQUIRE(sheltered.sample({20,0,0},0) == glm::dvec3(-1,0,.5));
    REQUIRE(sheltered.sample({30,0,0},0) == glm::dvec3(-4,0,2));
    REQUIRE_THROWS_AS(WindField({}, {.gustMps=-1}),std::invalid_argument);
    REQUIRE_THROWS_AS(WindField({}, {.shelters={{5,5,.25}}}),std::invalid_argument);
}

TEST_CASE("Wind sensors weight zones and elapsed time without steering the skier", "[anim-07]") {
    auto h = ski::sim::hill::load_hill(SKI_TEST_HILL);
    h.windZones = {{0,10,1},{10,20,3}};
    WindMeasurement sensors(h,ski::sim::hill::HillProfile(h));
    WindField wind({-4,0,0},{.shelters={{10,20,.5}}});
    REQUIRE(sensors.read(wind, 2.) == 2.5);
    sensors.accumulate(2.5,.25);
    sensors.accumulate(-1.5,.75);
    REQUIRE(sensors.mean_headwind() == -.5);
    REQUIRE_THAT(sensors.compensation_points(),WithinAbs(.5*h.tailFactor,1e-10));

    const JumpConfig config{.windMps={-1,0,0}, .weather={.seed=22,.gustMps=.3,.shelters={{10,20,.5}}}};
    JumpSimulation first(h,config);
    h.headFactor *= 10.;
    h.windZones.front().weight = 10.;
    JumpSimulation second(h,config);
    for (int i=0; i<2000 && !first.landing_result(); ++i) {
        const JumpInput in{.start=true,.parallelLanding=true};
        first.advance_tick(in);
        second.advance_tick(in);
        REQUIRE(first.snapshot().position == second.snapshot().position);
        REQUIRE(first.snapshot().velocity == second.snapshot().velocity);
    }
    REQUIRE(first.landing_result());
    REQUIRE(first.wind_measurement().mean_headwind() != second.wind_measurement().mean_headwind());
    REQUIRE(first.wind_measurement().compensation_points() < 0.);
    REQUIRE(first.wind_measurement().compensation_points() != second.wind_measurement().compensation_points());
}

TEST_CASE("A gust changes the trajectory for identical commands only after launch", "[anim-07]") {
    const auto h = ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpSimulation calm(h), gust(h,{.weather={.seed=7,.gustMps=2.,.turbulenceMps=.25}});
    for (int i=0; i<1500 && !gust.lip_speed_kmh(); ++i) {
        REQUIRE(calm.snapshot().position == gust.snapshot().position);
        calm.advance_tick({.start=true});
        gust.advance_tick({.start=true});
    }
    REQUIRE(gust.lip_speed_kmh());
    REQUIRE(calm.lip_speed_kmh() == gust.lip_speed_kmh());
    REQUIRE(gust.input_log().back().wind);
    REQUIRE(gust.snapshot().velocity != calm.snapshot().velocity);
    const auto first = gust.local_wind();
    gust.advance_tick({});
    REQUIRE(first != gust.local_wind());
}

TEST_CASE("Bot decisions are reproducible across frame rates and respond to pressure", "[anim-07]") {
    const auto hill = ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL);
    auto options = gusty_bot();
    options.settings.config.weather.seed = 13;
    options.settings.skill = 1.;
    options.settings.pressure = 0.;
    auto trial = [&](int fps) {
        JumpRun run(hill,options);
        for (int i=0; i<fps*25 && !run.done(); ++i) run.advance_frame(1./fps);
        REQUIRE(run.done());
        const auto& sim = run.simulation();
        return std::pair{sim.takeoff_result()->timingErrorSeconds.value(),sim.landing_result()->position};
    };
    const auto reference = trial(30);
    REQUIRE(trial(144) == reference);
    options.settings.pressure = 1.;
    const auto pressured = trial(60);
    REQUIRE(std::abs(pressured.first) > std::abs(reference.first));
    options.settings.skill = 0.;
    REQUIRE(std::abs(trial(120).first) > std::abs(pressured.first));
}

TEST_CASE("Controllers change commands and separate records without force multipliers", "[anim-07]") {
    const auto h = ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL);
    std::set<std::string> keys;
    for (auto mode : {Difficulty::Arcade,Difficulty::Simulation,Difficulty::Hardcore}) {
        auto opts = gusty_bot();
        opts.settings.mode = mode;
        JumpRun run(h,opts);
        keys.insert(run.record_key());
        JumpSimulation human(h,opts.settings.config);
        const auto& sim = run.simulation();
        bool compared = false;
        for (int i=0; i<3000 && !run.done(); ++i) {
            if (sim.snapshot().state == JumpState::Flight && !compared) {
                compared = true;
                RunSettings player{.mode=mode};
                const auto input = controller_input(sim,player,{.pitch=1.});
                if (mode == Difficulty::Arcade) REQUIRE(input.pitch < .75);
                if (mode == Difficulty::Simulation) REQUIRE_THAT(input.pitch,WithinAbs(.901,1e-9));
                if (mode == Difficulty::Hardcore) REQUIRE(input.pitch == 1.);
            }
            run.advance_tick({.cancel=true});
            const auto& tick = sim.input_log().back();
            REQUIRE(std::abs(tick.input.pitch) <= 1.);
            REQUIRE(std::abs(tick.input.balance) <= 1.);
            REQUIRE(std::abs(tick.input.skiSpread) <= 1.);
            human.advance_tick(tick.input);
            REQUIRE(human.snapshot().position == sim.snapshot().position);
            REQUIRE(human.snapshot().velocity == sim.snapshot().velocity);
        }
        REQUIRE(compared);
        REQUIRE(run.done());
        REQUIRE(sim.snapshot().state == JumpState::Finished);
        REQUIRE(sim.landing_result()->style == LandingStyle::Telemark);
        REQUIRE(human.events() == sim.events());
        REQUIRE(human.takeoff_result()->impulseNs == sim.takeoff_result()->impulseNs);
        opts.settings.ai = false;
        keys.insert(JumpRun(h,opts).record_key());
    }
    REQUIRE(keys.size() == 6);
}

TEST_CASE("Arcade only prepares a parallel rescue when the player has not chosen a stance", "[anim-07]") {
    const auto h = ski::sim::hill::load_hill(SKI_TEST_HILL);
    JumpRun run(h,{.settings={.mode=Difficulty::Arcade}});
    for (int i=0; i<2000 && !run.simulation().landing_result(); ++i)
        run.advance_tick({.start=true});
    REQUIRE(run.simulation().landing_result());
    REQUIRE(run.simulation().landing_result()->style == LandingStyle::Parallel);
}

TEST_CASE("Replay retains samples, decisions and exact weather across runs", "[anim-07]") {
    const auto h = ski::sim::hill::load_hill(SKI_ZAKOPANE_HILL);
    auto opts = gusty_bot();
    opts.record = "anim07-roundtrip.cbor";
    JumpRun live(h,opts);
    for (int i=0; i<3000 && !live.done(); ++i) live.advance_tick();
    REQUIRE(live.done());
    live.save(opts.record);
    const auto recording = JumpReplay::load(opts.record,h);
    const auto& original = live.simulation();
    REQUIRE(recording.settings.config.weather.seed == 42);
    REQUIRE(recording.ticks.size() == original.snapshot().tick);
    REQUIRE(recording.events == original.events());
    REQUIRE(recording.samples.size() < recording.ticks.size()/3);
    REQUIRE(recording.samples.back().pose.skiPitch == original.snapshot().pose.skiPitch);
    REQUIRE(recording.samples.back().time == original.snapshot().time);
    REQUIRE_THROWS(JumpReplay::load(opts.record,ski::sim::hill::load_hill(SKI_TEST_HILL)));

    // Perturb the generator metadata in a copy. Both local loads and the
    // weighted sensor stream must still come from the captured samples.
    std::ifstream in(opts.record,std::ios::binary);
    auto data = nlohmann::json::from_cbor(in);
    in.close();
    const auto rewrite = [&] {
        const auto bytes = nlohmann::json::to_cbor(data);
        std::ofstream out(opts.record,std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    };
    data["settings"]["seed"] = 777;
    data["settings"]["baseWind"] = {12.,4.,5.};
    rewrite();
    JumpRun play(h,{.replay=opts.record});
    REQUIRE(play.record_key() == live.record_key());
    const auto& sim = play.simulation();
    size_t sample = 1;
    while (!play.done()) {
        play.advance_tick({.cancel=true});
        const auto i = sim.snapshot().tick;
        if (recording.ticks[i-1].wind)
            REQUIRE(sim.local_wind() == recording.ticks[i-1].wind->local);
        if (i == recording.samples.at(sample).tick) {
            const auto& pose = recording.samples.at(sample++).pose;
            REQUIRE(sim.snapshot().pose.skis[0].roll.angle == pose.skis[0].roll.angle);
            REQUIRE(play.interpolated(1.).pose.landingBlend == pose.landingBlend);
        }
        REQUIRE_THAT(play.interpolated(.5).time,WithinAbs((i-.5)*fixed_dt,1e-10));
    }
    REQUIRE(sim.snapshot().position == original.snapshot().position);
    REQUIRE(sim.landing_result()->rawDistanceMeters == original.landing_result()->rawDistanceMeters);
    REQUIRE(sim.wind_measurement().mean_headwind() == original.wind_measurement().mean_headwind());
    REQUIRE(sim.fall_line_status() == original.fall_line_status());
    data["physics"] = 999;
    rewrite();
    REQUIRE_THROWS(JumpReplay::load(opts.record,h));
    std::filesystem::remove(opts.record);
}
