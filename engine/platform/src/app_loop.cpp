#include "ski_platform/app_loop.hpp"

#include <SDL3/SDL.h>
#include <stdexcept>
#include <string>
#include <chrono>
#include <cmath>

namespace ski::platform {

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static constexpr float kAxisNorm = 1.0f / 32767.0f;
static constexpr float kDeadzone = 0.1f;

static float axis_norm(Sint16 raw) noexcept {
    float v = static_cast<float>(raw) * kAxisNorm;
    return (v > -kDeadzone && v < kDeadzone) ? 0.0f : v;
}

static float trigger_norm(Sint16 raw) noexcept {
    // SDL3 triggers: 0..32767
    return static_cast<float>(raw) * kAxisNorm;
}

// ---------------------------------------------------------------------------
// AppLoop
// ---------------------------------------------------------------------------

AppLoop::AppLoop() {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        throw std::runtime_error(
            std::string("SDL_Init failed: ") + SDL_GetError());
    }
}

AppLoop::~AppLoop() {
    if (m_gamepad) {
        SDL_CloseGamepad(static_cast<SDL_Gamepad*>(m_gamepad));
        m_gamepad = nullptr;
    }
    m_window.reset();
    SDL_Quit();
}

Window& AppLoop::create_window(const WindowConfig& cfg) {
    m_window = std::make_unique<Window>(cfg);
    return *m_window;
}

Window& AppLoop::window() {
    if (!m_window) throw std::runtime_error("AppLoop: window not created");
    return *m_window;
}

void AppLoop::open_first_gamepad() {
    int count = 0;
    SDL_JoystickID* joysticks = SDL_GetGamepads(&count);
    if (joysticks && count > 0) {
        m_gamepad = SDL_OpenGamepad(joysticks[0]);
    }
    SDL_free(joysticks);
}

void AppLoop::update_gamepad_state() {
    auto* gp = static_cast<SDL_Gamepad*>(m_gamepad);
    if (!gp) return;

    m_input_current.pad_lx = axis_norm(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFTX));
    m_input_current.pad_ly = axis_norm(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFTY));
    m_input_current.pad_rx = axis_norm(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_RIGHTX));
    m_input_current.pad_ry = axis_norm(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_RIGHTY));
    m_input_current.pad_lt = trigger_norm(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
    m_input_current.pad_rt = trigger_norm(SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
    m_input_current.pad_a  = SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_SOUTH);
    m_input_current.pad_b  = SDL_GetGamepadButton(gp, SDL_GAMEPAD_BUTTON_EAST);
}

void AppLoop::poll_events(bool& should_quit) {
    // Reset per-frame relative motion and frame-level flags.
    m_input_current.mouse_dx       = 0.0f;
    m_input_current.mouse_dy       = 0.0f;
    m_input_current.quit_requested = false;

    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        // Escape hatch: let the application observe raw events (resize, DPI...).
        if (m_on_event) m_on_event(&ev);

        switch (ev.type) {

        case SDL_EVENT_QUIT:
            m_input_current.quit_requested = true;
            should_quit = true;
            break;

        case SDL_EVENT_WINDOW_FOCUS_LOST:
            m_input_current = {};
            SDL_SetWindowRelativeMouseMode(SDL_GetWindowFromID(ev.window.windowID), false);
            break;

        case SDL_EVENT_WINDOW_MINIMIZED:
            break;  // handled via is_minimized() query in render path

        case SDL_EVENT_WINDOW_RESTORED:
            break;

        // --- Keyboard --------------------------------------------------
        case SDL_EVENT_KEY_DOWN: {
            const bool rep = (ev.key.repeat != 0);
            if (!rep) {
                switch (ev.key.scancode) {
                case SDL_SCANCODE_LCTRL:  m_input_current.key_ctrl = true; break;
                case SDL_SCANCODE_SPACE:  m_input_current.key_space  = true; break;
                case SDL_SCANCODE_Q:      m_input_current.key_q      = true; break;
                case SDL_SCANCODE_E:      m_input_current.key_e      = true; break;
                case SDL_SCANCODE_W:      m_input_current.key_w      = true; break;
                case SDL_SCANCODE_S:      m_input_current.key_s      = true; break;
                case SDL_SCANCODE_A:      m_input_current.key_a      = true; break;
                case SDL_SCANCODE_D:      m_input_current.key_d      = true; break;
                case SDL_SCANCODE_R:      m_input_current.key_r      = true; break;
                case SDL_SCANCODE_C:      m_input_current.key_c      = true; break;
                case SDL_SCANCODE_ESCAPE: m_input_current.key_escape = true; break;
                case SDL_SCANCODE_F11:
                    m_input_current.key_f11 = true;
                    if (m_window) m_window->toggle_fullscreen();
                    break;
                default: break;
                }
            }
            break;
        }

        case SDL_EVENT_KEY_UP: {
            switch (ev.key.scancode) {
            case SDL_SCANCODE_LCTRL:  m_input_current.key_ctrl = false; break;
            case SDL_SCANCODE_SPACE:  m_input_current.key_space  = false; break;
            case SDL_SCANCODE_Q:      m_input_current.key_q      = false; break;
            case SDL_SCANCODE_E:      m_input_current.key_e      = false; break;
            case SDL_SCANCODE_W:      m_input_current.key_w      = false; break;
            case SDL_SCANCODE_S:      m_input_current.key_s      = false; break;
            case SDL_SCANCODE_A:      m_input_current.key_a      = false; break;
            case SDL_SCANCODE_D:      m_input_current.key_d      = false; break;
            case SDL_SCANCODE_R:      m_input_current.key_r      = false; break;
            case SDL_SCANCODE_C:      m_input_current.key_c      = false; break;
            case SDL_SCANCODE_ESCAPE: m_input_current.key_escape = false; break;
            case SDL_SCANCODE_F11:    m_input_current.key_f11    = false; break;
            default: break;
            }
            break;
        }

        // --- Mouse -----------------------------------------------------
        case SDL_EVENT_MOUSE_MOTION:
            m_input_current.mouse_x  = ev.motion.x;
            m_input_current.mouse_y  = ev.motion.y;
            m_input_current.mouse_dx += ev.motion.xrel;
            m_input_current.mouse_dy += ev.motion.yrel;
            break;

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (ev.button.button == SDL_BUTTON_LEFT)  m_input_current.mouse_left  = true;
            if (ev.button.button == SDL_BUTTON_RIGHT) {
                m_input_current.mouse_right = true;
                if (m_right_drag_capture) SDL_SetWindowRelativeMouseMode(SDL_GetWindowFromID(ev.button.windowID), true);
            }
            break;

        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (ev.button.button == SDL_BUTTON_LEFT)  m_input_current.mouse_left  = false;
            if (ev.button.button == SDL_BUTTON_RIGHT) {
                m_input_current.mouse_right = false;
                if (m_right_drag_capture) SDL_SetWindowRelativeMouseMode(SDL_GetWindowFromID(ev.button.windowID), false);
            }
            break;

        // --- Gamepad hotplug -------------------------------------------
        case SDL_EVENT_GAMEPAD_ADDED:
            if (!m_gamepad) {
                m_gamepad = SDL_OpenGamepad(ev.gdevice.which);
            }
            break;

        case SDL_EVENT_GAMEPAD_REMOVED:
            if (m_gamepad) {
                SDL_CloseGamepad(static_cast<SDL_Gamepad*>(m_gamepad));
                m_gamepad = nullptr;
                open_first_gamepad();
            }
            break;

        default:
            break;
        }
    }

    // Escape = also quit
    if (m_input_current.key_escape) {
        m_input_current.quit_requested = true;
        should_quit = true;
    }
}

bool AppLoop::pump_events() {
    bool should_quit = false;
    poll_events(should_quit);
    update_gamepad_state();
    return should_quit;
}

// ---------------------------------------------------------------------------
// Main loop — fixed-timestep with interpolation
// ---------------------------------------------------------------------------

void AppLoop::run(AppCallbacks callbacks, TimingConfig timing) {
    if (!m_window) throw std::runtime_error("AppLoop::run: call create_window first");
    if (!std::isfinite(timing.fixed_dt_seconds) || timing.fixed_dt_seconds <= 0 ||
        !std::isfinite(timing.max_frame_seconds) || timing.max_frame_seconds < 0 ||
        timing.max_substeps == 0)
        throw std::invalid_argument("AppLoop: invalid timing configuration");

    m_on_event = callbacks.on_event;
    open_first_gamepad();

    using Clock = std::chrono::steady_clock;
    using Dur   = std::chrono::duration<double>;

    auto prev_time   = Clock::now();
    double accumulator = 0.0;
    bool should_quit   = false;

    while (!should_quit) {
        // ---- Time -------------------------------------------------------
        auto now      = Clock::now();
        double frame_time = Dur(now - prev_time).count();
        prev_time = now;

        // Clamp to avoid spiral of death on breakpoints / suspend
        if (frame_time > timing.max_frame_seconds)
            frame_time = timing.max_frame_seconds;

        accumulator += frame_time;

        // ---- Events -----------------------------------------------------
        m_input_previous = m_input_current;
        should_quit = pump_events();

        InputDelta delta{ m_input_current, m_input_previous };

        if (callbacks.on_frame_input) callbacks.on_frame_input(delta, frame_time);

        // ---- Fixed updates ----------------------------------------------
        std::uint32_t substeps = 0;
        while (accumulator >= timing.fixed_dt_seconds && substeps < timing.max_substeps) {
            if (callbacks.on_fixed_update)
                callbacks.on_fixed_update(delta, timing.fixed_dt_seconds);
            accumulator -= timing.fixed_dt_seconds;
            ++substeps;
        }
        if (substeps == timing.max_substeps && accumulator >= timing.fixed_dt_seconds)
            accumulator = std::fmod(accumulator, timing.fixed_dt_seconds);

        // ---- Render (skip if minimized) ---------------------------------
        if (!m_window->is_minimized()) {
            const double alpha = accumulator / timing.fixed_dt_seconds;
            if (callbacks.on_render)
                callbacks.on_render(alpha);
        } else {
            // Yield CPU while minimized — avoids 100% busy-spin
            SDL_Delay(16);
        }
    }
}

} // namespace ski::platform
