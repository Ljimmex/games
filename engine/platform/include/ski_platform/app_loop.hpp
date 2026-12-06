#pragma once
#include "ski_platform/input.hpp"
#include "ski_platform/window.hpp"

#include <cstdint>
#include <functional>
#include <memory>

namespace ski::platform {

/// Fixed-timestep + frame-interpolation timing used by AppLoop.
struct TimingConfig {
    double fixed_dt_seconds  = 1.0 / 120.0;  // physics tick rate (must match ski_sim)
    double max_frame_seconds = 0.25;          // clamp to avoid spiral of death
    std::uint32_t max_substeps = 30;           // explicit per-frame update budget
};

/// Callback signatures handed to AppLoop::run().
/// All callbacks receive the current InputDelta and may be empty (no-ops) initially.
using OnFixedUpdate = std::function<void(const InputDelta&, double dt)>;
using OnRender      = std::function<void(double alpha)>;  // alpha = interpolation factor 0..1
using OnEvent       = std::function<void(void* sdl_event)>; // escape hatch for raw SDL3 events

struct AppCallbacks {
    OnFixedUpdate on_fixed_update;
    OnRender      on_render;
    OnEvent       on_event;  // optional
    std::function<void(const InputDelta&, double)> on_frame_input{};  // once per event poll
};

/// Owns the SDL3 lifecycle (SDL_Init / SDL_Quit) and runs the main loop.
/// One instance per process.
///
/// Usage:
///   AppLoop loop;
///   auto& win = loop.create_window(cfg);
///   loop.run(callbacks);
class AppLoop {
public:
    AppLoop();
    ~AppLoop();

    AppLoop(const AppLoop&)            = delete;
    AppLoop& operator=(const AppLoop&) = delete;

    /// Creates and stores the application window. Must be called before run().
    Window& create_window(const WindowConfig& cfg = {});

    /// Enters the event-process-render loop. Blocks until quit is requested.
    void run(AppCallbacks callbacks, TimingConfig timing = {});

    /// Processes all pending SDL events once (quit, input, gamepad, raw events).
    /// Returns true when quit was requested (Esc, window close, ...).
    /// Used by run() and by custom driver loops (e.g. VK-02 resize stress).
    bool pump_events();

    /// Returns a reference to the current window (created via create_window).
    [[nodiscard]] Window& window();
    void set_right_drag_capture(bool enabled) { m_right_drag_capture = enabled; }

private:
    std::unique_ptr<Window> m_window;
    void* m_gamepad = nullptr;  // SDL_Gamepad*
    OnEvent m_on_event;         // set for the duration of run()/pump_events()
    bool m_right_drag_capture = true;

    InputState m_input_current{};
    InputState m_input_previous{};

    void poll_events(bool& should_quit);
    void update_gamepad_state();
    void open_first_gamepad();
};

} // namespace ski::platform
