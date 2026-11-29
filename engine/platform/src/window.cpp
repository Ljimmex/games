#include "ski_platform/window.hpp"

#include <SDL3/SDL.h>
#include <stdexcept>
#include <string>

namespace ski::platform {

Window::Window(const WindowConfig& cfg) {
    SDL_WindowFlags flags = SDL_WINDOW_VULKAN;

    if (cfg.resizable)  flags |= SDL_WINDOW_RESIZABLE;
    if (cfg.fullscreen) flags |= SDL_WINDOW_FULLSCREEN;

    m_window = SDL_CreateWindow(cfg.title.c_str(), cfg.width, cfg.height, flags);

    if (!m_window) {
        throw std::runtime_error(
            std::string("SDL_CreateWindow failed: ") + SDL_GetError());
    }
}

Window::~Window() {
    if (m_window) {
        SDL_DestroyWindow(static_cast<SDL_Window*>(m_window));
        m_window = nullptr;
    }
}

WindowSize Window::size() const noexcept {
    WindowSize s{};
    SDL_GetWindowSize(static_cast<SDL_Window*>(m_window), &s.w, &s.h);
    return s;
}

bool Window::is_minimized() const noexcept {
    const auto flags = SDL_GetWindowFlags(static_cast<SDL_Window*>(m_window));
    return (flags & SDL_WINDOW_MINIMIZED) != 0u;
}

void Window::set_title(const std::string& title) {
    SDL_SetWindowTitle(static_cast<SDL_Window*>(m_window), title.c_str());
}

void Window::toggle_fullscreen() {
    const auto flags    = SDL_GetWindowFlags(static_cast<SDL_Window*>(m_window));
    const bool is_full  = (flags & SDL_WINDOW_FULLSCREEN) != 0u;
    SDL_SetWindowFullscreen(static_cast<SDL_Window*>(m_window), !is_full);
}

void Window::set_size(int32_t w, int32_t h) {
    SDL_SetWindowSize(static_cast<SDL_Window*>(m_window), w, h);
}

void Window::minimize() {
    SDL_MinimizeWindow(static_cast<SDL_Window*>(m_window));
}

void Window::restore() {
    SDL_RestoreWindow(static_cast<SDL_Window*>(m_window));
}

} // namespace ski::platform
