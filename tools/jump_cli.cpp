#include "ski_sim/hill/hill_definition.hpp"
#include "ski_sim/physics/jump_run.hpp"

#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {

int positive_argument(const char* text, const char* name) {
    int value = 0;
    const std::string_view view(text);
    const auto result = std::from_chars(view.data(), view.data() + view.size(), value);
    if (result.ec != std::errc{} || result.ptr != view.data() + view.size() || value <= 0)
        throw std::invalid_argument(std::string(name) + " must be a positive integer");
    return value;
}

} // namespace

int main(int argc, char** argv) {
    try {
        namespace physics = ski::sim::physics;
        physics::RunOptions options;
        int positional = 1;
        for (int i=1; i<argc; ++i) {
            if (options.parse(i,argc,argv)) continue;
            if (std::string_view(argv[i]).starts_with("--"))
                throw std::invalid_argument("Unknown jump option: " + std::string(argv[i]));
            argv[positional++] = argv[i];
        }
        argc = positional;
        options.apply_physics(options.resetPhysics);
        if (argc > 9) {
            std::cerr << "Usage: ski_jump_cli [hill.json] [fps] [seconds] [gate] [coast|early|ideal|late] [headwind_mps] [telemark_tick] [parallel|telemark|none] [--ai] [--mode NAME] [--seed N] [--gust MPS] [--turbulence MPS] [--physics FILE] [--reset-physics] [--record FILE|--replay FILE]\n";
            return 2;
        }
        const std::filesystem::path path = argc >= 2 ? argv[1] : "data/hills/test_hill.json";
        const int fps = argc >= 3 ? positive_argument(argv[2], "fps") : 120;
        const int seconds = argc >= 4 ? positive_argument(argv[3], "seconds") : 18;
        const auto definition = ski::sim::hill::load_hill(path);
        auto& requested = options.settings.config;
        if (argc >= 5) requested.gateNumber = positive_argument(argv[4], "gate");
        if (argc >= 7) {
            const std::string_view text(argv[6]);
            double headwind = 0;
            const auto result = std::from_chars(text.data(), text.data() + text.size(), headwind);
            if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || !std::isfinite(headwind))
                throw std::invalid_argument("headwind_mps must be a finite number");
            requested.windMps.x = -headwind;
        }
        physics::JumpRun run(definition,options);
        const auto& simulation = run.simulation();
        const auto& config = run.settings().config;
        const std::string_view timing = argc >= 6 ? argv[5] : "coast";
        if (timing != "coast" && timing != "early" && timing != "ideal" && timing != "late")
            throw std::invalid_argument("Takeoff timing must be coast, early, ideal or late");
        const double lead_target = timing == "late" ? 0.025 : ski::sim::physics::ideal_lead_seconds;
        const int telemark_tick = argc >= 8 ? positive_argument(argv[7], "telemark_tick") : 0;
        const std::string_view landing_mode = argc >= 9 ? argv[8] : "parallel";
        if (landing_mode != "parallel" && landing_mode != "telemark" && landing_mode != "none")
            throw std::invalid_argument("Landing must be parallel, telemark or none");
        // Human/scripted buttons are sampled once per frame. Controllers and
        // recorded inputs always run once per physics tick.
        for (std::int64_t frame = 0; !run.done() &&
             (!options.replay.empty() || frame < static_cast<std::int64_t>(fps) * seconds); ++frame) {
            const auto lead = simulation.estimated_time_to_lip();
            const physics::JumpInput input{.start = true, .telemark = landing_mode == "telemark" && telemark_tick > 0 &&
                simulation.snapshot().tick + 1 >= static_cast<std::uint64_t>(telemark_tick),
                .takeoff = timing == "early" ? simulation.snapshot().state == ski::sim::physics::JumpState::Inrun :
                           timing != "coast" && lead && *lead <= lead_target,
                .parallelLanding = landing_mode == "parallel"};
            run.advance_frame(1.0 / fps, input);
            // Legacy probes report the first terminal frame. A recording
            // also needs the subsequent slide and settling animation.
            if (options.record.empty() && options.replay.empty() && physics::terminal(simulation.snapshot().state))
                break;
        }
        if (!options.record.empty()) run.save(options.record);

        for (const auto& event : simulation.events()) {
            std::cout << event.tick << ' '
                      << (event.type == ski::sim::physics::JumpEventType::Enter ? "enter" : "exit") << ' '
                      << ski::sim::physics::state_name(event.from) << " -> "
                      << ski::sim::physics::state_name(event.to) << '\n';
        }
        const auto& snapshot = simulation.snapshot();
        std::cout << std::fixed << std::setprecision(6)
                  << "result=" << ski::sim::physics::state_name(snapshot.state)
                  << " tick=" << snapshot.tick
                  << " time=" << snapshot.time
                  << " position=(" << snapshot.position.x << ',' << snapshot.position.y
                  << ',' << snapshot.position.z << ')'
                  << " inputs=" << simulation.input_log().size();
        if (const auto& landing = simulation.landing_result()) {
            std::cout << " landing=" << ski::sim::physics::landing_name(landing->style)
                      << " contact_s=" << landing->timeSeconds << " normal_mps=" << landing->normalSpeedMps
                      << " pitch_error_rad=" << landing->pitchErrorRadians;
            if (landing->telemarkLeadSeconds) std::cout << " telemark_lead_ms=" << 1000.0 * *landing->telemarkLeadSeconds;
            if (landing->distanceMeters) std::cout << " distance=" << *landing->distanceMeters
                                                   << " raw_distance=" << *landing->rawDistanceMeters;
            std::cout << " measurement_range=" << (landing->inMeasurementRange ?
                (*landing->inMeasurementRange ? "inside" : "outside") : "unknown");
        }
        using ski::sim::physics::FallLineStatus;
        const auto line = simulation.fall_line_status();
        std::cout << " fall_line=" << (line == FallLineStatus::Unverified ? "unverified" :
            line == FallLineStatus::Passed ? "passed" : "before_or_on");
        const auto& wind = simulation.wind_measurement();
        std::cout << " gate=" << config.gateNumber << " category=" << run.record_key()
                  << " seed=" << config.weather.seed << " headwind_mps=" << -config.windMps.x
                  << " measured_mps=" << wind.mean_headwind()
                  << " wind_points=" << wind.compensation_points();
        if (const auto speed = simulation.lip_speed_kmh())
            std::cout << " lip_speed_kmh=" << *speed;
        if (const auto& result = simulation.takeoff_result()) {
            if (result->timingErrorSeconds) std::cout << " takeoff_error_ms=" << 1000.0 * *result->timingErrorSeconds;
            else std::cout << " takeoff_from=inrun";
            std::cout << " impulse_Ns=" << result->impulseNs;
        }
        std::cout << '\n';
        return snapshot.state == ski::sim::physics::JumpState::Finished ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << "ski_jump_cli: " << error.what() << '\n';
        return 2;
    }
}
