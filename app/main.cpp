#include "ski_engine/engine_stub.hpp"
#include "ski_platform/app_loop.hpp"
#include "ski_sim/sim_info.hpp"

#include <iostream>

int main() {
    std::cout << ski::engine::engine_banner()
              << " | sim v" << ski::sim::version() << '\n';

    try {
        ski::platform::AppLoop loop;

        ski::platform::WindowConfig cfg;
        cfg.title  = "Skoki narciarskie 2026/2027  |  v0.1 (PLAT-01)";
        cfg.width  = 1280;
        cfg.height = 720;

        loop.create_window(cfg);

        // For now, on_render is a no-op — Vulkan swapchain comes in VK-01..VK-03.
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
