#pragma once

#include "ski_platform/input.hpp"
#include "ski_sim/physics/jump_sim.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <utility>

namespace ski::app {

// Keep short clicks between fixed updates. The takeoff chord must be
// released before the same buttons can select a landing.
class JumpControls {
    using State = sim::physics::JumpState;
    using Foot = sim::physics::TakeoffFoot;
    bool left_{}, right_{}, wait_for_release_{};
    bool start_{}, takeoff_{}, telemark_{}, parallel_{}, reverse_{}, next_jump_{};
    std::optional<Foot> mouse_takeoff_;
    int chord_ticks_left_{};
    double mouse_pitch_{};
    double mouse_sensitivity_ = .008;
    bool invert_mouse_y_ = false;
public:
    void set_mouse_options(double sensitivity, bool invert_y = false) {
        if (!std::isfinite(sensitivity) || sensitivity <= 0)
            throw std::invalid_argument("Mouse sensitivity must be finite and positive");
        mouse_sensitivity_ = sensitivity;
        invert_mouse_y_ = invert_y;
    }

    void reset() {
        const double sensitivity = mouse_sensitivity_;
        const bool invert_y = invert_mouse_y_;
        *this = {};
        mouse_sensitivity_ = sensitivity;
        invert_mouse_y_ = invert_y;
    }

    void start_or_jump(State state) {
        if (sim::physics::terminal(state)) next_jump_ = true;
        else if (state == State::OnGate && !start_) start_ = true;
        else if (state == State::Inrun || start_) takeoff_ = true;
    }

    [[nodiscard]] bool consume_next_jump() { return std::exchange(next_jump_, false); }

    void telemark() { telemark_ = true; reverse_ = false; }

    void button(bool left, bool down, std::uint64_t /*time_ns*/, State state) {
        bool& held = left ? left_ : right_;
        if (held == down) return;
        held = down;
        if (!down) {
            if (!left_ && !right_) {
                wait_for_release_ = false;
                chord_ticks_left_ = 0;
            }
            return;
        }
        if (sim::physics::terminal(state)) {
            next_jump_ = true;
            wait_for_release_ = true;
            return;
        }
        if (wait_for_release_) return;
        const bool both = left_ && right_;
        if (state == State::OnGate && !start_) {
            start_ = true;
            wait_for_release_ = true;
            return;
        }
        if (state == State::Inrun || start_) {
            if (both) {
                mouse_takeoff_ = Foot::Both;
                chord_ticks_left_ = 0;
                wait_for_release_ = true;
            } else if (!mouse_takeoff_) {
                mouse_takeoff_ = left ? Foot::Left : Foot::Right;
                chord_ticks_left_ = 2;
            }
            return;
        }
        if (state != State::Takeoff && state != State::Flight) return;
        if (both) {
            parallel_ = true;
            telemark_ = false;
        } else {
            telemark_ = true;
            reverse_ = !left;
        }
    }

    void motion(double dy) {
        const double direction = invert_mouse_y_ ? -1.0 : 1.0;
        mouse_pitch_ = std::clamp(mouse_pitch_ + dy * mouse_sensitivity_ * direction, -1.0, 1.0);
    }

    sim::physics::JumpInput consume(State state, const platform::InputState& keys,
                                    std::optional<double> time_to_lip = std::nullopt) {
        sim::physics::JumpInput input;
        input.start = std::exchange(start_, false);
        if (state == State::Inrun) {
            input.takeoff = std::exchange(takeoff_, false);
            if (mouse_takeoff_) {
                // Give overlapping presses two ticks to form a pair, unless
                // waiting would miss the table. A short tap commits on release.
                if (input.takeoff || chord_ticks_left_ == 0 ||
                    (time_to_lip && *time_to_lip <= 2 * sim::physics::fixed_dt)) {
                    if (!input.takeoff) input.takeoffFoot = *mouse_takeoff_;
                    input.takeoff = true;
                    mouse_takeoff_.reset();
                    wait_for_release_ = left_ || right_;
                } else {
                    --chord_ticks_left_;
                }
            }
        }
        input.telemark = std::exchange(telemark_, false) || keys.pad_b;
        input.parallelLanding = std::exchange(parallel_, false);
        input.reverseTelemark = reverse_;
        input.pitch = std::clamp(mouse_pitch_ + keys.key_s - keys.key_w, -1.0, 1.0);
        input.balance = keys.key_d - keys.key_a;
        input.skiSpread = keys.key_e - keys.key_q;
        return input;
    }
};

} // namespace ski::app
