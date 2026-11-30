#include "ski_engine/engine_stub.hpp"
#include "ski_platform/app_loop.hpp"
#include "ski_render/renderer.hpp"
#include "ski_scene/free_camera.hpp"
#include "ski_scene/hill_scene.hpp"
#include <charconv>
#include <string_view>
#include "ski_render/swapchain.hpp"
#include "ski_render/vk_context.hpp"
#include "ski_sim/sim_info.hpp"
#include "ski_sim/hill/mesh_data.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <vector>

namespace {

VkExtent2D window_extent(ski::platform::Window& win) {
    const auto size = win.size();
    return {static_cast<uint32_t>(std::max(size.w, 0)),
            static_cast<uint32_t>(std::max(size.h, 0))};
}

/// VK-02 DoD evidence: 100 rapid resize + minimize/restore cycles, each one
/// drawing a frame so swapchain rebuilds go through the real frame path.
int run_resize_stress(ski::platform::AppLoop& loop,
                      ski::render::Swapchain& swapchain,
                      ski::render::Renderer& renderer) {
    constexpr int k_iterations = 100;
    constexpr VkExtent2D k_sizes[] = {
        {1280, 720}, {800, 600}, {1024, 768}, {640, 480}, {1920, 1080},
    };
    constexpr std::size_t k_size_count = sizeof(k_sizes) / sizeof(k_sizes[0]);

    int recreated = 0;
    int skipped   = 0;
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

        const uint64_t generation_before = swapchain.generation();
        if (win.is_minimized()) {
            ++skipped;
        } else if (!renderer.draw_frame(window_extent(win))) {
            ++skipped;
        } else if (swapchain.generation() != generation_before) {
            ++recreated;
        }

        ++completed;
        SDL_Delay(5);
    }

    renderer.wait_idle();

    const std::uint64_t errors = ski::render::validation_error_count();
    std::cout << "[VK02] stress result: cycles=" << completed << '/' << k_iterations
              << "  recreated=" << recreated
              << "  skipped=" << skipped
              << "  frames=" << renderer.frames_rendered()
              << "  validation_errors=" << errors << '\n';

    if (errors == 0 && completed == k_iterations) {
        std::cout << "[VK02] STRESS OK: " << k_iterations
                  << " resize/minimize cycles, 0 validation errors\n";
        return 0;
    }

    std::cerr << "[VK02] STRESS FAILED\n";
    return 1;
}

/// VK-03 DoD evidence: render N frames of solid clear color through
/// dynamicRendering + synchronization2 with 2 frames in flight.
int run_frame_smoke(ski::platform::AppLoop& loop,
                    ski::render::Renderer& renderer,
                    ski::render::SceneData& scene,
                    int frame_target) {
    const bool update_marking = SDL_getenv("SKI_VK06_STRESS") != nullptr &&
                                !scene.markings.empty();
    const auto terrain_uploads = renderer.terrain_upload_count();
    auto marking = update_marking ? scene.markings.front() : ski::sim::hill::MeshData{};
    for (int i = 0; i < frame_target; ++i) {
        if (loop.pump_events()) break;

        auto& win = loop.window();
        if (win.is_minimized()) {
            SDL_Delay(16);
            continue;
        }
        if (update_marking) {
            const float shade = (i & 1) ? 0.65f : 1.0f;
            for (auto& vertex : marking.vertices) vertex.color = glm::vec3(shade, 0.08f, 0.08f);
            renderer.update_marking(0, marking);
        }
        const auto previous_uploads = renderer.marking_upload_count();
        if (!renderer.draw_frame(window_extent(win))) continue;
        if (update_marking && renderer.frames_rendered() > renderer.k_frames_in_flight &&
            renderer.marking_upload_count() != previous_uploads + 1)
            throw std::runtime_error("Expected a single strip upload after both slots were initialized");
        if (renderer.last_draw_calls() != ski::render::scene_draw_call_count(scene))
            throw std::runtime_error("Unexpected draw count for the active batches");
    }

    renderer.wait_idle();

    const std::uint64_t errors = ski::render::validation_error_count();
    std::cout << "[VK03] frames rendered=" << renderer.frames_rendered()
              << "  skipped=" << renderer.frames_skipped()
              << "  validation_errors=" << errors << '\n'
              << "[VK06] terrain_uploads=" << renderer.terrain_upload_count()
              << " marking_uploads=" << renderer.marking_upload_count() << '\n';

    if (errors == 0 && renderer.frames_rendered() >= static_cast<uint64_t>(frame_target) &&
        terrain_uploads == 1 && renderer.terrain_upload_count() == terrain_uploads) {
        std::cout << "[VK03] FRAMES OK: " << frame_target
                  << " frames cleared, 0 validation errors\n";
        return 0;
    }

    std::cerr << "[VK03] FRAMES FAILED\n";
    return 1;
}

} // namespace

int main(int argc, char** argv) {
    std::cout << ski::engine::engine_banner()
              << " | sim v" << ski::sim::version() << '\n';

    try {
        if (argc > 2) throw std::invalid_argument("Usage: skoki_app [hill.json]");
        ski::platform::AppLoop loop;
        const char* base = SDL_GetBasePath();
        if (argc == 1 && !base) throw std::runtime_error(SDL_GetError());
        const std::filesystem::path path = argc == 2 ? std::filesystem::path(argv[1]) :
            std::filesystem::path(base) / "hills" / "test_hill.json";
        const auto definition = ski::sim::hill::load_hill(path);
        const ski::sim::hill::HillProfile profile(definition);
        uint32_t seed = 2027;
        if (const char* raw = SDL_getenv("SKI_SCENE_SEED")) {
            std::string_view value(raw);
            auto end = raw + value.size();
            auto result = std::from_chars(raw, end, seed);
            if (result.ec != std::errc{} || result.ptr != end)
                throw std::invalid_argument("SKI_SCENE_SEED must be an unsigned 32-bit integer");
        }
        auto scene = ski::scene::build_hill_scene(definition, profile, seed);
        auto low = scene.terrain.vertices.front().position;
        auto high = low;
        for (const auto& vertex : scene.terrain.vertices) {
            low = glm::min(low, vertex.position);
            high = glm::max(high, vertex.position);
        }
        const auto centre = (low + high) * 0.5f;
        const auto offset = glm::normalize(glm::vec3(-0.20f, 0.75f, 1.f)) * glm::length(high - low) * 0.71f;
        ski::scene::FreeCamera camera(centre + offset, centre);
        const auto side_view = glm::lookAtRH(centre + glm::vec3(0, .36, .53) * glm::length(high-low),
                                             centre, glm::vec3(0,1,0));
        bool side_camera = true;
        std::size_t triangles = scene.terrain.indices.size() / 3;
        for (const auto& marking : scene.markings) triangles += marking.indices.size() / 3;
        std::cout << "[HILL] " << definition.id << " | " << triangles << " triangles | "
                  << ski::render::scene_draw_call_count(scene) << " draw calls\n";

        ski::platform::WindowConfig cfg;
        cfg.title  = "Skoki narciarskie 2026/2027  |  " + definition.id;
        cfg.width  = 1280;
        cfg.height = 720;

        loop.create_window(cfg);
        loop.window().set_title(cfg.title + " | Side [C]");

        // VK-01: instance + debug messenger + surface + GPU selection.
        // VK-02: logical device + queues.
        ski::render::VkContext vk(loop.window().native_handle());

        auto& win = loop.window();
        const auto initial = win.size();

        std::vector<uint32_t> families{vk.queue_families().graphics};
        if (!vk.queue_families().is_unified()) {
            families.push_back(vk.queue_families().present);
        }

        // VK-02: swapchain + image views, rebuilt on resize.
        ski::render::Swapchain swapchain(
            static_cast<VkDevice>(vk.device()),
            static_cast<VkPhysicalDevice>(vk.physical_device()),
            static_cast<VkSurfaceKHR>(vk.surface()),
            {static_cast<uint32_t>(initial.w), static_cast<uint32_t>(initial.h)},
            families);

        ski::render::Renderer renderer(
            static_cast<VkInstance>(vk.instance()),
            static_cast<VkDevice>(vk.device()),
            static_cast<VkPhysicalDevice>(vk.physical_device()),
            static_cast<VkQueue>(vk.graphics_queue()),
            static_cast<VkQueue>(vk.present_queue()),
            vk.queue_families().graphics,
            swapchain, scene);
        renderer.set_view(side_view);

        if (SDL_getenv("SKI_VK02_STRESS") != nullptr) {
            return run_resize_stress(loop, swapchain, renderer);
        }

        if (const char* frames = SDL_getenv("SKI_VK03_FRAMES")) {
            return run_frame_smoke(loop, renderer, scene, std::max(1, std::atoi(frames)));
        }

        std::cout << "[APP] Vulkan ready — resize the window freely, Esc to quit\n";

        loop.run({
            /* on_fixed_update */ [](const ski::platform::InputDelta& /*d*/, double /*dt*/) {},
            /* on_render       */
            [&](double /*alpha*/) {
                renderer.draw_frame(window_extent(loop.window()));
            },
            /* on_event        */ nullptr,
            [&](const ski::platform::InputDelta& input, double dt) {
                if (input.current.key_c && !input.previous.key_c) {
                    side_camera = !side_camera;
                    win.set_title(cfg.title + (side_camera ? " | Side [C]" : " | Free [C]"));
                }
                if (!side_camera) camera.update(input.current, static_cast<float>(dt));
                renderer.set_view(side_camera ? side_view : camera.view());
            }
        });

        renderer.wait_idle();
        std::cout << "[APP] frames rendered: " << renderer.frames_rendered() << '\n';

    } catch (const std::exception& e) {
        std::cerr << "[FATAL] " << e.what() << '\n';
        return 1;
    }

    return 0;
}
