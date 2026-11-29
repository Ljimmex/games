#pragma once
#include <cstdint>
#include <string>

namespace ski::platform {

struct WindowSize {
    int32_t w = 1280;
    int32_t h = 720;
};

struct WindowConfig {
    std::string title   = "Skoki narciarskie 2026/2027";
    int32_t     width   = 1280;
    int32_t     height  = 720;
    bool        resizable   = true;
    bool        fullscreen  = false;
};

/// RAII wrapper around an SDL3 window + surface.
/// Does NOT own or initialise SDL itself — AppLoop does that.
class Window {
public:
    explicit Window(const WindowConfig& cfg);
    ~Window();

    Window(const Window&)            = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&&)                 = delete;
    Window& operator=(Window&&)      = delete;

    /// Returns the native SDL_Window pointer (opaque to callers, cast as needed).
    [[nodiscard]] void* native_handle() const noexcept { return m_window; }

    [[nodiscard]] WindowSize size() const noexcept;
    [[nodiscard]] bool       is_minimized() const noexcept;

    void set_title(const std::string& title);
    void toggle_fullscreen();

    /// Programmatic resize (used by tests/stress modes and layout changes).
    void set_size(int32_t w, int32_t h);
    void minimize();
    void restore();

private:
    void* m_window = nullptr;  // SDL_Window*
};

} // namespace ski::platform
