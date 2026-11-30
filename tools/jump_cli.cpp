#include "ski_sim/hill/hill_definition.hpp"
#include "ski_sim/physics/jump_sim.hpp"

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
        if (argc > 7) {
            std::cerr << "Usage: ski_jump_cli [hill.json] [fps] [seconds] [gate] [coast|ideal|late] [headwind_mps]\n";
            return 2;
        }
        const std::filesystem::path path = argc >= 2 ? argv[1] : "data/hills/test_hill.json";
        const int fps = argc >= 3 ? positive_argument(argv[2], "fps") : 120;
        const int seconds = argc >= 4 ? positive_argument(argv[3], "seconds") : 10;
        const auto definition = ski::sim::hill::load_hill(path);
        ski::sim::physics::JumpConfig config;
        if (argc >= 5) config.gateNumber = positive_argument(argv[4], "gate");
        if (argc >= 7) {
            const std::string_view text(argv[6]);
            double headwind = 0;
            const auto result = std::from_chars(text.data(), text.data() + text.size(), headwind);
            if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || !std::isfinite(headwind))
                throw std::invalid_argument("headwind_mps must be a finite number");
            config.windMps.x = -headwind;
        }
        ski::sim::physics::JumpSimulation simulation(definition, config);
        const std::string_view timing = argc >= 6 ? argv[5] : "coast";
        if (timing != "coast" && timing != "ideal" && timing != "late")
            throw std::invalid_argument("Takeoff timing must be coast, ideal or late");
        const double lead_target = timing == "late" ? 0.025 : ski::sim::physics::ideal_lead_seconds;
        for (std::int64_t frame = 0; frame < static_cast<std::int64_t>(fps) * seconds &&
             !ski::sim::physics::terminal(simulation.snapshot().state); ++frame) {
            const auto lead = simulation.estimated_time_to_lip();
            simulation.advance_frame(1.0 / fps, {.start = true,
                .takeoff = timing != "coast" && lead && *lead <= lead_target});
        }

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
        const bool missed_surface = snapshot.state == ski::sim::physics::JumpState::Fall &&
            simulation.events().back().from != ski::sim::physics::JumpState::Landing;
        if (!missed_surface && simulation.profile().has_distance_calibration() &&
            snapshot.state != ski::sim::physics::JumpState::Cancelled && simulation.lip_speed_kmh() &&
            snapshot.position.x >= simulation.profile().landing().min_x() &&
            snapshot.position.x <= simulation.profile().outrun().max_x())
            std::cout << " distance=" << simulation.profile().distance_at_contact(snapshot.position.x);
        std::cout << " gate=" << config.gateNumber;
        if (argc >= 7) std::cout << " headwind_mps=" << -config.windMps.x;
        if (const auto speed = simulation.lip_speed_kmh())
            std::cout << " lip_speed_kmh=" << *speed;
        if (const auto& result = simulation.takeoff_result())
            std::cout << " takeoff_error_ms=" << 1000.0 * result->timingErrorSeconds
                      << " impulse_Ns=" << result->impulseNs;
        std::cout << '\n';
        return snapshot.state == ski::sim::physics::JumpState::Finished ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << "ski_jump_cli: " << error.what() << '\n';
        return 2;
    }
}
