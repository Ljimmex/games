#pragma once
#include <cstdint>

namespace ski::platform {

/// Input state captured once per frame from SDL3 events.
/// Keys are stored as a bitmask-free array for simplicity;
/// use is_key_down / is_key_just_pressed for queries.
struct InputState {
    // --- Keyboard ---
    bool key_c = false;
    bool key_ctrl = false;
    bool key_space    = false;
    bool key_q        = false;
    bool key_e        = false;
    bool key_w        = false;
    bool key_s        = false;
    bool key_a        = false;
    bool key_d        = false;
    bool key_escape   = false;
    bool key_f11      = false;
    bool key_r        = false;  // reset

    // --- Mouse ---
    float mouse_dx    = 0.0f;  // relative motion this frame
    float mouse_dy    = 0.0f;
    float mouse_x     = 0.0f;  // absolute position
    float mouse_y     = 0.0f;
    bool  mouse_left  = false;
    bool  mouse_right = false;

    // --- Gamepad (first connected, axis normalised -1..1) ---
    float pad_lx      = 0.0f;  // left stick X
    float pad_ly      = 0.0f;  // left stick Y
    float pad_rx      = 0.0f;  // right stick X
    float pad_ry      = 0.0f;  // right stick Y
    float pad_lt      = 0.0f;  // left trigger  0..1
    float pad_rt      = 0.0f;  // right trigger 0..1
    bool  pad_a       = false; // south button (jump / takeoff)
    bool  pad_b       = false; // east  button (telemark)

    /// Whether any quit was requested this frame (window close / Alt-F4).
    bool quit_requested = false;
};

/// Diff between consecutive InputState snapshots — "just pressed" detection.
struct InputDelta {
    InputState current;
    InputState previous;

    [[nodiscard]] bool just_pressed_space()  const noexcept { return  current.key_space   && !previous.key_space;   }
    [[nodiscard]] bool just_pressed_escape() const noexcept { return  current.key_escape  && !previous.key_escape;  }
    [[nodiscard]] bool just_pressed_f11()    const noexcept { return  current.key_f11     && !previous.key_f11;     }
    [[nodiscard]] bool just_pressed_r()      const noexcept { return  current.key_r       && !previous.key_r;       }
    [[nodiscard]] bool just_pressed_pad_a()  const noexcept { return  current.pad_a       && !previous.pad_a;       }
};

} // namespace ski::platform
