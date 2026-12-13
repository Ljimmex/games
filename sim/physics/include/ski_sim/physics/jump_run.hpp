#pragma once

#include "ski_sim/physics/jump_sim.hpp"
#include <filesystem>
#include <string>

namespace ski::sim::physics {

enum class Difficulty { Arcade, Simulation, Hardcore };
[[nodiscard]] std::string_view mode_name(Difficulty mode);

[[nodiscard]] std::string physics_key(const JumpConfig& config);

struct RunSettings {
    JumpConfig config{};
    Difficulty mode = Difficulty::Hardcore;
    bool ai{};
    double skill = .85, pressure = .15; // controller precision only, 0..1
};

struct RunOptions {
    RunSettings settings;
    std::filesystem::path record, replay, physicsFile;
    bool resetPhysics{};
    void apply_physics(bool reset);
    // Return false for options owned by the caller.
    bool parse(int& i, int argc, char** argv);
};

[[nodiscard]] JumpInput controller_input(const JumpSimulation& sim, const RunSettings& settings,
                                         JumpInput player);

struct JumpReplay {
    RunSettings settings;
    std::vector<TickInput> ticks;
    std::vector<JumpStateEvent> events;
    std::vector<JumpSnapshot> samples; // 30 Hz plus transitions and endpoints
    static JumpReplay load(const std::filesystem::path& path, const hill::HillDefinition& hill);
};

// One clock and one physics instance for live controls, bots and recorded inputs.
class JumpRun {
public:
    JumpRun(const hill::HillDefinition& hill, const RunOptions& options);
    void advance_tick(JumpInput player = {});
    void advance_frame(double seconds, JumpInput player = {});
    void save(const std::filesystem::path& path) const;
    [[nodiscard]] const JumpSimulation& simulation() const noexcept { return sim_; }
    [[nodiscard]] JumpSnapshot interpolated(double alpha) const;
    [[nodiscard]] const RunSettings& settings() const noexcept { return settings_; }
    [[nodiscard]] bool done() const noexcept;
    [[nodiscard]] std::string record_key() const;

private:
    std::string hill_id_, revision_;
    std::optional<JumpReplay> playback_;
    RunSettings settings_;
    JumpSimulation sim_;
    bool recording_;
    std::vector<JumpSnapshot> samples_;
};

} // namespace ski::sim::physics
