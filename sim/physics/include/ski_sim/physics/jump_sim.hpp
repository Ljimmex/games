#pragma once

#include "ski_sim/hill/hill_profile.hpp"

#include <glm/vec3.hpp>

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace ski::sim::physics {

inline constexpr double fixed_dt = 1.0 / 120.0;
inline constexpr double max_frame_time = 0.25;

enum class JumpState {
    OnGate,
    Inrun,
    Takeoff,
    Flight,
    Landing,
    Outrun,
    Finished,
    Fall,
    Cancelled,
};

[[nodiscard]] std::string_view state_name(JumpState state) noexcept;
[[nodiscard]] bool terminal(JumpState state) noexcept;

struct JumpInput {
    bool start = false;
    bool telemark = false;
    bool cancel = false;
    double pitch = 0.0;
    double balance = 0.0;
};

struct TickInput {
    std::uint64_t tick = 0;
    JumpState state = JumpState::OnGate;
    JumpInput input;
};

enum class JumpEventType { Enter, Exit };

struct JumpStateEvent {
    std::uint64_t tick = 0;
    JumpEventType type = JumpEventType::Enter;
    JumpState from = JumpState::OnGate;
    JumpState to = JumpState::OnGate;
};

struct JumpSnapshot {
    const std::uint64_t tick;
    const double time;
    const JumpState state;
    const glm::dvec3 position;
    const glm::dvec3 velocity;
    const double pitch;
    const double balance;
};

struct JumpConfig {
    int gateNumber = 1;
    double skiFriction = 0.03; // Sliding friction coefficient on the inrun.
    double massKg = 75.0; // Athlete and equipment.
    double dragAreaM2 = 0.20; // Effective drag area Cd * A in still air.
    std::uint32_t landingTicks = 24;
    std::uint32_t outrunTicks = 240;
};

class JumpSimulation {
public:
    explicit JumpSimulation(const hill::HillDefinition& definition,
                            JumpConfig config = {});

    void advance_tick(const JumpInput& input);
    void advance_frame(double frame_time, const JumpInput& input);

    [[nodiscard]] const JumpSnapshot& snapshot() const noexcept { return *current_; }
    [[nodiscard]] JumpSnapshot interpolated(double alpha) const noexcept;
    [[nodiscard]] double interpolation_alpha() const noexcept { return accumulator_ / fixed_dt; }
    [[nodiscard]] std::optional<double> lip_speed_kmh() const noexcept { return lip_speed_kmh_; }
    [[nodiscard]] const hill::HillProfile& profile() const noexcept { return profile_; }
    [[nodiscard]] const std::vector<TickInput>& input_log() const noexcept { return input_log_; }
    [[nodiscard]] const std::vector<JumpStateEvent>& events() const noexcept { return events_; }

private:
    hill::HillProfile profile_;
    JumpConfig config_;
    double inrun_s_ = 0.0;
    double inrun_speed_ = 0.0;
    std::optional<double> lip_speed_kmh_;
    std::uint64_t tick_ = 0;
    std::uint32_t state_ticks_ = 0;
    JumpState state_ = JumpState::OnGate;
    glm::dvec3 position_{0.0};
    glm::dvec3 velocity_{0.0};
    double pitch_ = 0.0;
    double balance_ = 0.0;
    double accumulator_ = 0.0;
    std::optional<JumpSnapshot> previous_;
    std::optional<JumpSnapshot> current_;
    std::vector<TickInput> input_log_;
    std::vector<JumpStateEvent> events_;

    void transition(JumpState next);
    void publish_snapshot();
    void advance_inrun();
    void advance_flight(double dt);
};

} // namespace ski::sim::physics
