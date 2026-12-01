#pragma once

#include "ski_platform/input.hpp"
#include "ski_sim/physics/jump_sim.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace ski::app {

// Keep short clicks between fixed updates. The takeoff chord must be
// released before the same buttons can select a landing.
class JumpControls {
    using State = sim::physics::JumpState;
    bool left_{}, right_{}, release_takeoff_{};
    bool start_{}, takeoff_{}, telemark_{}, parallel_{}, reverse_{};
    std::uint64_t first_button_ns_{};
    double mouse_pitch_{};
public:
    void start_or_jump(State state) {
        if (state == State::OnGate && !start_) start_ = true;
        else if (state == State::Inrun || start_) takeoff_ = true;
    }

    void telemark() { telemark_ = true; reverse_ = false; }

    void button(bool left, bool down, std::uint64_t time_ns, State state) {
        bool& held = left ? left_ : right_;
        if (held == down) return;
        held = down;
        if (!down) {
            if (!left_ && !right_) release_takeoff_ = false;
            return;
        }
        const bool both = left_ && right_;
        if (!both) first_button_ns_ = time_ns;
        if (state == State::OnGate && !both) start_ = true;
        if ((state == State::Inrun || start_) && both) {
            takeoff_ = true;
            release_takeoff_ = true;
        }
        if (release_takeoff_ || (state != State::Takeoff && state != State::Flight)) return;
        if (both) {
            if (time_ns - first_button_ns_ <= 50'000'000) parallel_ = true;
        } else {
            telemark_ = true;
            reverse_ = !left;
        }
    }

    void motion(double dy) { mouse_pitch_ = std::clamp(mouse_pitch_ - dy * 0.008, -1.0, 1.0); }

    sim::physics::JumpInput consume(State state, const platform::InputState& keys) {
        sim::physics::JumpInput input;
        input.start = std::exchange(start_, false);
        // Two buttons (or two separate Space presses) can arrive in one poll.
        if (state != State::OnGate) input.takeoff = std::exchange(takeoff_, false);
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
