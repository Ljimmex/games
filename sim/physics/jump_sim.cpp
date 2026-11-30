#include "ski_sim/physics/jump_sim.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ski::sim::physics {

namespace {
constexpr double gravity = 9.81;
constexpr double air_density = 1.225;
}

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
    if (!std::isfinite(config_.massKg) || config_.massKg <= 0 ||
        !std::isfinite(config_.skiFriction) || config_.skiFriction < 0 ||
        !std::isfinite(config_.dragAreaM2) || config_.dragAreaM2 < 0 ||
        config_.landingTicks == 0 || config_.outrunTicks == 0)
        throw std::invalid_argument("Invalid jump simulation configuration");
    const auto gate = std::ranges::find_if(definition.gates, [this](const auto& candidate) {
        return candidate.number == config_.gateNumber;
    });
    if (gate == definition.gates.end()) throw std::invalid_argument("Selected start gate does not exist");
    inrun_s_ = gate->sInrunMeters;
    const auto gate_position = profile_.inrun().sample(profile_.inrun_x_at_s(inrun_s_));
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
    if (next == JumpState::Landing || next == JumpState::Fall || next == JumpState::Cancelled)
        velocity_ = {0.0, 0.0, 0.0};
}

void JumpSimulation::advance_inrun() {
    const auto& track = profile_.inrun();
    const double slope = track.sample(position_.x).slope;
    const double cos_angle = 1.0 / std::hypot(1.0, slope);
    const double drag = 0.5 * air_density * config_.dragAreaM2 * inrun_speed_ * inrun_speed_;
    const double acceleration = gravity * cos_angle * (-slope - config_.skiFriction) - drag / config_.massKg;
    const double next_speed = std::max(0.0, inrun_speed_ + acceleration * fixed_dt);
    const double remaining = profile_.inrun_length() - inrun_s_;
    const bool crosses_lip = next_speed * fixed_dt >= remaining;
    double track_time = fixed_dt;
    if (crosses_lip) {
        // Solve remaining = (v + a*t) * t using the same semi-implicit step.
        // The rationalized root also handles constant speed.
        const double discriminant = inrun_speed_ * inrun_speed_ + 4.0 * acceleration * remaining;
        track_time = remaining == 0.0 ? 0.0 : std::min(fixed_dt, 2.0 * remaining /
            (inrun_speed_ + std::sqrt(std::max(0.0, discriminant))));
        inrun_speed_ = std::max(0.0, inrun_speed_ + acceleration * track_time);
        inrun_s_ = profile_.inrun_length();
    } else {
        inrun_speed_ = next_speed;
        inrun_s_ += inrun_speed_ * fixed_dt;
    }

    const auto point = track.sample(profile_.inrun_x_at_s(inrun_s_));
    position_ = {point.x, point.y, 0.0};
    const double vx = inrun_speed_ / std::hypot(1.0, point.slope);
    velocity_ = {vx, vx * point.slope, 0.0};
    if (!crosses_lip) return;
    lip_speed_kmh_ = 3.6 * inrun_speed_;
    transition(JumpState::Takeoff);
    advance_flight(fixed_dt - track_time);
}

void JumpSimulation::advance_flight(double dt) {
    velocity_.y -= gravity * dt;
    const auto next = position_ + velocity_ * dt;
    if (const auto contact = profile_.sweep_contact(position_, next)) {
        if (state_ == JumpState::Takeoff) transition(JumpState::Flight);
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
        transition(JumpState::Flight);
        [[fallthrough]];
    case JumpState::Flight:
        advance_flight(fixed_dt);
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
