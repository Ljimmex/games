#include "ski_engine/engine_stub.hpp"
#include "ski_platform/app_loop.hpp"
#include "ski_render/swapchain.hpp"
#include "ski_render/vk_context.hpp"
#include "ski_sim/sim_info.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>
#include <iostream>

namespace {

bool is_resize_event(const SDL_Event& ev) {
    switch (ev.type) {
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_MAXIMIZED:
    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        return true;
    default:
        return false;
    }
}

VkExtent2D window_extent(ski::platform::Window& win) {
    const auto size = win.size();
    return {static_cast<uint32_t>(std::max(size.w, 0)),
            static_cast<uint32_t>(std::max(size.h, 0))};
}

/// VK-02 DoD evidence: 100 rapid resize + minimize/restore cycles.
int run_resize_stress(ski::platform::AppLoop& loop,
                      ski::render::VkContext& vk,
                      ski::render::Swapchain& swapchain) {
    constexpr int k_iterations = 100;
    constexpr VkExtent2D k_sizes[] = {
        {1280, 720}, {800, 600}, {1024, 768}, {640, 480}, {1920, 1080},
    };
    constexpr std::size_t k_size_count = sizeof(k_sizes) / sizeof(k_sizes[0]);

    int recreated = 0;
    int suspended = 0;
    int completed = 0;

    for (int i = 0; i < k_iterations; ++i) {
        if (loop.pump_events()) {
            std::cerr << "[VK02] quit requested during stress\n";
            break;
        }

        auto& win = loop.window();
        const VkExtent2D target = k_sizes[i % k_size_count];
        win.set_size(static_cast<int32_t>(target.width),
                     static_cast<int32_t>(target.height));

        if (i % 4 == 3) {
            win.minimize();
            for (int p = 0; p < 3; ++p) loop.pump_events();
            win.restore();
        }

        for (int p = 0; p < 3; ++p) loop.pump_events();

        vkDeviceWaitIdle(static_cast<VkDevice>(vk.device()));
        if (swapchain.recreate(window_extent(win))) {
            ++recreated;
        } else {
            ++suspended;
        }
        ++completed;

        SDL_Delay(5);
    }

    vkDeviceWaitIdle(static_cast<VkDevice>(vk.device()));

    const std::uint64_t errors = ski::render::validation_error_count();
    std::cout << "[VK02] stress result: cycles=" << completed << '/' << k_iterations
              << "  recreated=" << recreated
              << "  suspended=" << suspended
              << "  validation_errors=" << errors << '\n';

    if (errors == 0 && completed == k_iterations) {
        std::cout << "[VK02] STRESS OK: " << k_iterations
                  << " resize/minimize cycles, 0 validation errors\n";
        return 0;
    }

    std::cerr << "[VK02] STRESS FAILED\n";
    return 1;
}

} // namespace

int main() {
    std::cout << ski::engine::engine_banner()
              << " | sim v" << ski::sim::version() << '\n';

    try {
        ski::platform::AppLoop loop;

        ski::platform::WindowConfig cfg;
        cfg.title  = "Skoki narciarskie 2026/2027  |  v0.2 (VK-02)";
        cfg.width  = 1280;
        cfg.height = 720;

        loop.create_window(cfg);

        // VK-01: instance + debug messenger + surface + GPU selection.
        // VK-02: logical device + queues.
        ski::render::VkContext vk(loop.window().native_handle());

        // VK-02: swapchain + image views, rebuilt on resize.
        ski::render::Swapchain swapchain(
            static_cast<VkDevice>(vk.device()),
            static_cast<VkPhysicalDevice>(vk.physical_device()),
            static_cast<VkSurfaceKHR>(vk.surface()),
            window_extent(loop.window()));
        swapchain.recreate();

        if (SDL_getenv("SKI_VK02_STRESS") != nullptr) {
            return run_resize_stress(loop, vk, swapchain);
        }

        bool needs_recreate = false;

        std::cout << "[APP] Vulkan ready — resize the window freely, Esc to quit\n";

        loop.run({
            /* on_fixed_update */ [](const ski::platform::InputDelta& /*d*/, double /*dt*/) {},
            /* on_render       */
            [&](double /*alpha*/) {
                if (!needs_recreate) return;
                auto& win = loop.window();
                if (win.is_minimized()) return;  // wait until restored
                vkDeviceWaitIdle(static_cast<VkDevice>(vk.device()));
                swapchain.recreate(window_extent(win));
                needs_recreate = false;
            },
            /* on_event        */
            [&](void* raw) {
                if (!raw) return;
                if (is_resize_event(*static_cast<const SDL_Event*>(raw))) {
                    needs_recreate = true;
                }
            }
        });

    } catch (const std::exception& e) {
        std::cerr << "[FATAL] " << e.what() << '\n';
        return 1;
    }

    return 0;
}
