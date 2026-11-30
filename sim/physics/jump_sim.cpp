#include "ski_sim/physics/jump_sim.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ski::sim::physics {

std::string_view state_name(JumpState state) noexcept {
    switch (state) {
    case JumpState::OnGate: return "OnGate";
    case JumpState::Inrun: return "Inrun";
    case JumpState::Takeoff: return "Takeoff";
    case JumpState::Flight: return "Flight";
    case JumpState::Landing: return "Landing";
    case JumpState::Outrun: return "Outrun";
    case JumpState::Finished: return "Finished";
    case JumpState::Fall: return "Fall";
    case JumpState::Cancelled: return "Cancelled";
    }
    return "Unknown";
}

bool terminal(JumpState state) noexcept {
    return state == JumpState::Finished || state == JumpState::Fall || state == JumpState::Cancelled;
}

JumpSimulation::JumpSimulation(const hill::HillDefinition& definition, JumpConfig config)
    : profile_(definition), config_(config) {
    if (!(config_.inrunSpeed > 0) || !std::isfinite(config_.inrunSpeed) ||
        !std::isfinite(config_.takeoffHorizontalSpeed) || !std::isfinite(config_.takeoffVerticalSpeed) ||
        config_.takeoffHorizontalSpeed <= 0 || config_.takeoffTicks == 0 ||
        config_.landingTicks == 0 || config_.outrunTicks == 0)
        throw std::invalid_argument("Invalid jump simulation configuration");
    const auto gate = std::ranges::find_if(definition.gates, [this](const auto& candidate) {
        return candidate.number == config_.gateNumber;
    });
    if (gate == definition.gates.end()) throw std::invalid_argument("Selected start gate does not exist");
    gate_s_ = gate->sInrunMeters;
    const double remaining = profile_.inrun_length() - gate_s_;
    inrun_ticks_ = std::max(1u, static_cast<std::uint32_t>(
        std::ceil(remaining / config_.inrunSpeed / fixed_dt)));
    const auto gate_position = profile_.inrun().sample(profile_.inrun_x_at_s(gate_s_));
    position_ = {gate_position.x, gate_position.y, 0.0};
    events_.push_back({0, JumpEventType::Enter, JumpState::OnGate, JumpState::OnGate});
    publish_snapshot();
    previous_.emplace(*current_);
}

void JumpSimulation::publish_snapshot() {
    current_.emplace(JumpSnapshot{tick_, tick_ * fixed_dt, state_, position_, velocity_, pitch_, balance_});
}

void JumpSimulation::transition(JumpState next) {
    if (next == state_) return;
    const auto previous = state_;
    events_.push_back({tick_, JumpEventType::Exit, previous, next});
    events_.push_back({tick_, JumpEventType::Enter, previous, next});
    state_ = next;
    state_ticks_ = 0;
    if (next == JumpState::Takeoff) {
        position_ = {0.0, 0.0, 0.0};
        velocity_ = {config_.takeoffHorizontalSpeed, config_.takeoffVerticalSpeed, 0.0};
    }
    if (next == JumpState::Landing || next == JumpState::Fall || next == JumpState::Cancelled)
        velocity_ = {0.0, 0.0, 0.0};
}

void JumpSimulation::advance_inrun() {
    ++state_ticks_;
    const double progress = std::min(1.0, static_cast<double>(state_ticks_) / inrun_ticks_);
    const double s = std::lerp(gate_s_, profile_.inrun_length(), progress);
    const double x = profile_.inrun_x_at_s(s);
    const auto point = profile_.inrun().sample(x);
    position_ = {point.x, point.y, 0.0};
    const double length = std::hypot(1.0, point.slope);
    velocity_ = {config_.inrunSpeed / length, config_.inrunSpeed * point.slope / length, 0.0};
    if (state_ticks_ >= inrun_ticks_) transition(JumpState::Takeoff);
}

void JumpSimulation::advance_flight() {
    ++state_ticks_;
    constexpr double gravity = 9.81;
    velocity_.y -= gravity * fixed_dt;
    const auto next = position_ + velocity_ * fixed_dt;
    if (const auto contact = profile_.sweep_contact(position_, next)) {
        position_ = contact->position;
        transition(JumpState::Landing);
    } else {
        position_ = next;
    }
}

void JumpSimulation::advance_tick(const JumpInput& input) {
    if (terminal(state_)) return;
    ++tick_;
    input_log_.push_back({tick_, state_, input});
    previous_.emplace(*current_);
    pitch_ = input.pitch;
    balance_ = input.balance;
    if (input.cancel) {
        transition(JumpState::Cancelled);
        publish_snapshot();
        return;
    }

    switch (state_) {
    case JumpState::OnGate:
        if (input.start) transition(JumpState::Inrun);
        break;
    case JumpState::Inrun:
        advance_inrun();
        break;
    case JumpState::Takeoff:
        if (++state_ticks_ >= config_.takeoffTicks) transition(JumpState::Flight);
        break;
    case JumpState::Flight:
        advance_flight();
        break;
    case JumpState::Landing:
        ++state_ticks_;
        if (std::abs(input.balance) > 0.95)
            transition(JumpState::Fall);
        else if (state_ticks_ >= config_.landingTicks)
            transition(JumpState::Outrun);
        break;
    case JumpState::Outrun:
        if (++state_ticks_ >= config_.outrunTicks) transition(JumpState::Finished);
        break;
    case JumpState::Finished:
    case JumpState::Fall:
    case JumpState::Cancelled:
        break;
    }
    publish_snapshot();
}

void JumpSimulation::advance_frame(double frame_time, const JumpInput& input) {
    if (!std::isfinite(frame_time)) throw std::invalid_argument("Frame time must be finite");
    accumulator_ += std::clamp(frame_time, 0.0, max_frame_time);
    while (accumulator_ + 1e-12 >= fixed_dt) {
        advance_tick(input);
        accumulator_ -= fixed_dt;
        if (accumulator_ < 0 && accumulator_ > -1e-12) accumulator_ = 0.0;
    }
}

JumpSnapshot JumpSimulation::interpolated(double alpha) const noexcept {
    if (!(alpha >= 0.0)) alpha = 0.0;
    if (alpha > 1.0) alpha = 1.0;
    const auto& a = *previous_;
    const auto& b = *current_;
    const auto interpolate = [alpha](const auto& x, const auto& y) { return x + (y - x) * alpha; };
    return JumpSnapshot{b.tick, std::lerp(a.time, b.time, alpha), b.state,
                        interpolate(a.position, b.position), interpolate(a.velocity, b.velocity),
                        std::lerp(a.pitch, b.pitch, alpha), std::lerp(a.balance, b.balance, alpha)};
}

} // namespace ski::sim::physics
