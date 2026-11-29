#include "ski_engine/engine_stub.hpp"
#include "ski_platform/app_loop.hpp"
#include "ski_render/vk_context.hpp"
#include "ski_sim/sim_info.hpp"

#include <iostream>

int main() {
    std::cout << ski::engine::engine_banner()
              << " | sim v" << ski::sim::version() << '\n';

    try {
        ski::platform::AppLoop loop;

        ski::platform::WindowConfig cfg;
        cfg.title  = "Skoki narciarskie 2026/2027  |  v0.1 (VK-01)";
        cfg.width  = 1280;
        cfg.height = 720;

        loop.create_window(cfg);

        // VK-01: create Vulkan context (instance + messenger + surface + GPU pick)
        ski::render::VkContext vk(loop.window().native_handle());

        std::cout << "[APP] Vulkan ready — entering main loop (Esc to quit)\n";

        // No swapchain yet (VK-02); just run the event loop until Esc.
        loop.run({
            /* on_fixed_update */ [](const ski::platform::InputDelta& /*d*/, double /*dt*/) {},
            /* on_render       */ [](double /*alpha*/) {},
            /* on_event        */ nullptr
        });

    } catch (const std::exception& e) {
        std::cerr << "[FATAL] " << e.what() << '\n';
        return 1;
    }

    return 0;
}
