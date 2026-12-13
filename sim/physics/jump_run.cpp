#include "ski_sim/physics/jump_run.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>

namespace ski::sim::physics {
namespace {
template<class T>
T number(std::string_view text) {
    T value{};
    auto end = text.data()+text.size();
    auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(value))
        throw std::invalid_argument("Invalid run parameter: " + std::string(text));
    return value;
}

double variation(std::uint32_t seed, std::uint32_t channel) {
    auto h = seed + 0x9e3779b9u * channel;
    h = (h ^ (h >> 16)) * 0x21f0aaadu;
    h = (h ^ (h >> 15)) * 0x735a2d97u;
    return (h ^ (h >> 15)) / 2147483647.5 - 1.;
}

JumpInput bot_input(const JumpSimulation& sim, const RunSettings& s) {
    const auto& snap = sim.snapshot();
    const auto seed = s.config.weather.seed ^ 0xb07caffeu;
    const double error = std::clamp(1. - s.skill + .4*s.pressure, 0., 1.);
    JumpInput input{.start = snap.state == JumpState::OnGate};
    if (const auto lead = sim.estimated_time_to_lip()) {
        input.takeoff = !sim.takeoff_result() && *lead <= ideal_lead_seconds + .085*error*variation(seed,1);
    }
    if (snap.state == JumpState::Flight || snap.state == JumpState::Takeoff) {
        const double phase = snap.time * 2.;
        const auto n = static_cast<std::uint32_t>(phase);
        const double drift = std::lerp(variation(seed,4+n), variation(seed,5+n), phase-n);
        input.pitch = -.05 + .45*error*drift - .08*snap.pose.bodyLean.angle;
        input.balance = -.22*snap.position.z - .28*snap.velocity.z + .16*error*drift;
        input.skiSpread = .18*error*variation(seed,3);
        if (const auto& hit = sim.predicted_landing();
            hit && hit->seconds <= .28 + .19*error*variation(seed,2)) {
            input.parallelLanding = hit->normalSpeedMps > 5.5;
            input.telemark = !input.parallelLanding;
            input.reverseTelemark = variation(seed,3) < 0.;
        }
    }
    return input;
}
}

std::string_view mode_name(Difficulty mode) {
    switch (mode) {
    case Difficulty::Arcade: return "arcade";
    case Difficulty::Simulation: return "simulation";
    case Difficulty::Hardcore: return "hardcore";
    }
    throw std::invalid_argument("Unknown difficulty");
}

bool RunOptions::parse(int& i, int argc, char** argv) {
    const std::string_view arg(argv[i]);
    const auto next = [&]() -> std::string_view {
        if (++i >= argc || std::string_view(argv[i]).empty() || std::string_view(argv[i]).starts_with("--"))
            throw std::invalid_argument("Missing value for " + std::string(arg));
        return argv[i];
    };
    auto& weather = settings.config.weather;
    if (arg == "--mode") {
        const auto name = next();
        if (name == "arcade") settings.mode = Difficulty::Arcade;
        else if (name == "simulation") settings.mode = Difficulty::Simulation;
        else if (name == "hardcore") settings.mode = Difficulty::Hardcore;
        else throw std::invalid_argument("Expected arcade, simulation or hardcore");
    } else if (arg == "--ai") settings.ai = true;
    else if (arg == "--skill") settings.skill = number<double>(next());
    else if (arg == "--pressure") settings.pressure = number<double>(next());
    else if (arg == "--seed") weather.seed = number<std::uint32_t>(next());
    else if (arg == "--gust") weather.gustMps = number<double>(next());
    else if (arg == "--turbulence") weather.turbulenceMps = number<double>(next());
    else if (arg == "--headwind") settings.config.windMps.x = -number<double>(next());
    else if (arg == "--physics") physicsFile = next();
    else if (arg == "--reset-physics") resetPhysics = true;
    else if (arg == "--record") record = next();
    else if (arg == "--replay") replay = next();
    else return false;
    return true;
}

JumpInput controller_input(const JumpSimulation& sim, const RunSettings& s, JumpInput player) {
    auto input = s.ai ? bot_input(sim,s) : player;
    const auto& snap = sim.snapshot();
    if (snap.state == JumpState::Flight || snap.state == JumpState::Takeoff) {
        // Assist only through the same axes and button edges available to the player.
        if (s.mode != Difficulty::Hardcore) {
            const bool arcade = s.mode == Difficulty::Arcade;
            const double help = arcade ? .65 : .18;
            input.balance -= help * (snap.pose.bank + .4*snap.velocity.z + .25*snap.position.z);
            input.pitch *= 1. - .55*help;
            if (arcade && sim.predicted_landing()) {
                input.skiSpread = std::min(input.skiSpread, -.5);
                if (sim.predicted_landing()->seconds <= .22 && !sim.preparing_landing() && !input.telemark)
                    input.parallelLanding = true;
            }
        }
    }
    input.pitch = std::clamp(input.pitch,-1.,1.);
    input.balance = std::clamp(input.balance,-1.,1.);
    input.skiSpread = std::clamp(input.skiSpread,-1.,1.);
    return input;
}

JumpRun::JumpRun(const hill::HillDefinition& hill, const RunOptions& options)
    : hill_id_(hill.id), revision_(hill.revision),
      playback_(options.replay.empty() ? std::nullopt : std::optional{JumpReplay::load(options.replay,hill)}),
      settings_(playback_ ? playback_->settings : options.settings), sim_(hill, settings_.config),
      recording_(!options.record.empty()) {
    if (playback_ && recording_) throw std::invalid_argument("Cannot record over a replay");
    if (!(settings_.skill >= 0. && settings_.skill <= 1. && settings_.pressure >= 0. && settings_.pressure <= 1.))
        throw std::invalid_argument("Expected skill and pressure between 0 and 1");
    sim_.replaying_ = playback_.has_value();
    if (recording_) samples_.push_back(sim_.snapshot());
}

bool JumpRun::done() const noexcept {
    const auto& snap = sim_.snapshot();
    if (playback_) return snap.tick >= playback_->ticks.size();
    return snap.state == JumpState::Fall ? sim_.fall_settled() : terminal(snap.state);
}

void JumpRun::advance_tick(JumpInput player) {
    if (done()) return;
    const auto before = sim_.snapshot().state;
    if (playback_) {
        const auto& tick = playback_->ticks.at(sim_.snapshot().tick);
        if (tick.state != before) throw std::runtime_error("Replay diverged before input");
        sim_.advance_tick_impl(tick.input, tick.wind);
        if (tick.tick != sim_.snapshot().tick ||
            (done() && (sim_.snapshot().state != playback_->samples.back().state || sim_.events() != playback_->events)))
            throw std::runtime_error("Replay diverged after input");
    } else {
        sim_.advance_tick(controller_input(sim_,settings_,player));
    }
    const auto& snap = sim_.snapshot();
    if (recording_ && (snap.tick%4 == 0 || snap.state != before || done())) samples_.push_back(snap);
}

void JumpRun::advance_frame(double seconds, JumpInput player) {
    for (auto steps = sim_.frame_steps(seconds); steps > 0 && !done(); --steps) advance_tick(player);
}

JumpSnapshot JumpRun::interpolated(double alpha) const {
    const auto tick = sim_.snapshot().tick;
    if (!playback_ || !tick) return sim_.interpolated(alpha);
    // Display recorded joint trajectories even if floating-point arithmetic
    // on the playback machine differs slightly from the original run.
    const auto next = std::ranges::lower_bound(playback_->samples,tick,{},&JumpSnapshot::tick);
    const auto& prev = *(next-1);
    const double t = (static_cast<double>(tick-1-prev.tick) + std::clamp(alpha,0.,1.)) /
                     static_cast<double>(next->tick-prev.tick);
    if (t == 1.) return *next;
    return sim_.interpolate_samples(prev,*next,t);
}

std::string JumpRun::record_key() const {
    return hill_id_ + "/" + revision_ + "/" + physics_key(settings_.config) + "/" + std::string(mode_name(settings_.mode)) +
           (settings_.ai ? "/ai" : "/player");
}
} // namespace ski::sim::physics
