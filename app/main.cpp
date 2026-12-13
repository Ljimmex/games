#include <chrono>
#include "jump_camera.hpp"
#include "jump_controls.hpp"
#include "gate_selection.hpp"
#include "jump_graphs.hpp"
#include "ski_engine/engine_stub.hpp"
#include "ski_platform/app_loop.hpp"
#include "ski_render/renderer.hpp"
#include "ski_scene/free_camera.hpp"
#include "ski_scene/hill_scene.hpp"
#include "ski_scene/jumper.hpp"
#include <charconv>
#include <string_view>
#include "ski_render/swapchain.hpp"
#include "ski_render/vk_context.hpp"
#include "ski_sim/sim_info.hpp"
#include "ski_sim/physics/jump_run.hpp"
#include "ski_sim/hill/mesh_data.hpp"

#include <SDL3/SDL.h>
#include <stb_image.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace {

const char* hill_line_status(ski::scene::HillLinePlacement placement) {
    using ski::scene::HillLinePlacement;
    switch (placement) {
    case HillLinePlacement::Ok: return "ok";
    case HillLinePlacement::Hidden: return "hidden";
    case HillLinePlacement::Uncalibrated: return "uncalibrated";
    case HillLinePlacement::BeforeLanding: return "before-landing";
    case HillLinePlacement::AfterOutrun: return "after-outrun";
    }
    return "unknown";
}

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
                    ski::scene::HillLineManager& lines,
                    const ski::sim::hill::HillDefinition& definition,
                    int frame_target, const std::function<void()>& animate) {
    const bool update_marking = SDL_getenv("SKI_VK06_STRESS") != nullptr &&
                                !scene.markings.empty();
    const bool update_target = SDL_getenv("SKI_HILL08_STRESS") != nullptr;
    const bool reload_instances = SDL_getenv("SKI_VK07_RELOAD") != nullptr &&
                                  !scene.instance_batches.empty();
    const auto terrain_uploads = renderer.terrain_upload_count();
    auto marking = update_marking ? scene.markings.front() : ski::sim::hill::MeshData{};
    const auto original_instances = reload_instances ? scene.instance_batches.front().instances
                                                     : std::vector<ski::render::Instance>{};
    bool expect_single_upload = update_marking && !update_target;
    using Clock = std::chrono::steady_clock;
    constexpr int warmup = 120;
    std::vector<double> frame_times;
    for (int i = 0; i < frame_target; ++i) {
        if (loop.pump_events()) break;

        auto& win = loop.window();
        if (win.is_minimized()) {
            SDL_Delay(16);
            continue;
        }
        const auto started = Clock::now();
        if (animate) animate();
        if (update_marking) {
            const float shade = (i & 1) ? 0.65f : 1.0f;
            for (auto& vertex : marking.vertices) vertex.color = glm::vec3(shade, 0.08f, 0.08f);
            renderer.update_marking(0, marking);
        }
        if (reload_instances) {
            auto instances = original_instances;
            // Both slots see the empty, single-instance and full batches in turn.
            if (i % 3 == 0) instances.clear();
            if (i % 3 == 1 && !instances.empty()) instances.resize(1);
            scene.instance_batches.front().instances = instances;
            renderer.set_instances(0, std::move(instances));
        }
        if (update_target) {
            switch ((i / 4) % 5) {
            case 0: lines.set_target_distance(definition.k); break;
            case 1: lines.set_target_distance(definition.hs); break;
            case 2: lines.set_target_distance(-1.); break;
            case 3: lines.set_target_distance(1'000'000.); break;
            default: lines.clear_target(); break;
            }
            const auto target_index = lines.target_index();
            auto target = lines.render_line(target_index);
            const auto& previous = scene.markings[target_index];
            expect_single_upload = !update_marking && i % 4 >= 2 && !target.mesh.indices.empty() &&
                                   previous.vertices.size() == target.mesh.vertices.size() &&
                                   previous.indices.size() == target.mesh.indices.size();
            scene.markings[target_index] = target.mesh;
            renderer.update_marking(target_index, std::move(target.mesh));
        }
        const auto previous_uploads = renderer.marking_upload_count();
        if (!renderer.draw_frame(window_extent(win))) continue;
        if (i >= warmup) {
            frame_times.push_back(std::chrono::duration<double, std::milli>(Clock::now() - started).count());
        }
        if (expect_single_upload && renderer.frames_rendered() > renderer.k_frames_in_flight &&
            renderer.marking_upload_count() != previous_uploads + 1)
            throw std::runtime_error("Expected a single strip upload at frame " + std::to_string(i) +
                                     ": previous=" + std::to_string(previous_uploads) +
                                     " current=" + std::to_string(renderer.marking_upload_count()));
        if (renderer.last_draw_calls() != ski::render::scene_draw_call_count(scene))
            throw std::runtime_error("Unexpected draw count for the active batches");
        std::size_t expected_instances = 0;
        for (const auto& batch : scene.instance_batches) expected_instances += batch.instances.size();
        if (renderer.last_instance_count() != expected_instances)
            throw std::runtime_error("Unexpected number of rendered instances");
    }

    renderer.wait_idle();

    const std::uint64_t errors = ski::render::validation_error_count();
    if (!frame_times.empty()) {
        std::sort(frame_times.begin(), frame_times.end());
        double total = 0;
        for (const double ms : frame_times) total += ms;
        const auto extent = window_extent(loop.window());
        std::cout << "[GFX] " << extent.width << "x" << extent.height << " samples=" << frame_times.size()
                  << " FPS=" << 1000. * frame_times.size() / total
                  << " p50_ms=" << frame_times[frame_times.size()/2]
                  << " p95_ms=" << frame_times[(frame_times.size()-1)*95/100] << '\n';
    }
    const auto target = lines.render_line(lines.target_index());
    std::cout << "[VK03] frames rendered=" << renderer.frames_rendered()
              << "  skipped=" << renderer.frames_skipped()
              << "  validation_errors=" << errors << '\n'
              << "[VK06] terrain_uploads=" << renderer.terrain_upload_count()
              << " marking_uploads=" << renderer.marking_upload_count() << '\n'
              << "[VK07] draw_calls=" << renderer.last_draw_calls()
              << " instances=" << renderer.last_instance_count()
              << " instance_uploads=" << renderer.instance_upload_count() << '\n'
              << "[HILL08] target_status=" << hill_line_status(target.placement)
              << " overlap=" << target.overlap_count << '\n';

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
        namespace physics = ski::sim::physics;
        physics::RunOptions options;
        bool play = false;
        bool show_graphs = false;
        std::optional<std::filesystem::path> hill_file;
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg(argv[i]);
            if (arg == "--easy" || arg == "--hard") {
                options.settings.mode = arg == "--easy" ? physics::Difficulty::Arcade : physics::Difficulty::Hardcore;
                play = true;
            }
            else if (options.parse(i,argc,argv)) play = true;
            else if (arg == "--debug-graphs") show_graphs = true;
            else if (!arg.starts_with("--") && !hill_file)
                hill_file = std::filesystem::path(argv[i]);
            else
                throw std::invalid_argument("Usage: skoki_app [hill.json] [--mode arcade|simulation|hardcore] [--ai] [--seed N] [--gust MPS] [--turbulence MPS] [--physics FILE] [--reset-physics] [--record FILE|--replay FILE] [--debug-graphs]");
        }
        options.apply_physics(options.resetPhysics);
        ski::platform::AppLoop loop;
        if (show_graphs && !play) {
            options.settings.mode = physics::Difficulty::Arcade;
            play = true;
        }
        const char* base = SDL_GetBasePath();
        if (!hill_file && !base) throw std::runtime_error(SDL_GetError());
        const std::filesystem::path path = hill_file ? *hill_file :
            std::filesystem::path(base) / "hills" / "test_hill.json";
        const auto definition = ski::sim::hill::load_hill(path);
        const ski::sim::hill::HillProfile profile(definition);
        uint32_t seed = ski::scene::hill_scene_seed(definition, 2027);
        if (const char* raw = SDL_getenv("SKI_SCENE_SEED")) {
            std::string_view value(raw);
            auto end = raw + value.size();
            auto result = std::from_chars(raw, end, seed);
            if (result.ec != std::errc{} || result.ptr != end)
                throw std::invalid_argument("SKI_SCENE_SEED must be an unsigned 32-bit integer");
        }
        ski::scene::HillLineManager lines(definition, profile);
        if (const char* raw = SDL_getenv("SKI_HILL08_TARGET")) {
            std::string_view value(raw);
            double distance = 0;
            auto result = std::from_chars(raw, raw + value.size(), distance);
            if (result.ec != std::errc{} || result.ptr != raw + value.size())
                throw std::invalid_argument("SKI_HILL08_TARGET must be a finite distance in metres");
            lines.set_target_distance(distance);
        }
        auto scene = ski::scene::build_hill_scene(definition, profile, lines, seed);
        if (const char* raw = SDL_getenv("SKI_VK07_INSTANCES")) {
            std::string_view value(raw);
            std::uint32_t count = 0;
            auto result = std::from_chars(raw, raw + value.size(), count);
            if (result.ec != std::errc{} || result.ptr != raw + value.size())
                throw std::invalid_argument("SKI_VK07_INSTANCES must be an unsigned 32-bit integer");
            if (scene.instance_batches.empty()) throw std::runtime_error("Scene has no instance batch");
            auto& instances = scene.instance_batches.front().instances;
            const auto original = instances;
            if (count && original.empty()) throw std::invalid_argument("No tree available for the instance test");
            instances.clear();
            instances.reserve(count);
            for (std::uint32_t i = 0; i < count; ++i) {
                auto instance = original[i % original.size()];
                instance.transform[3].z -= 3.f * static_cast<float>(i / original.size());
                instance.material = 0; // Compare populations with the same mesh and material.
                instances.push_back(instance);
            }
        }
        auto low = scene.terrain.vertices.front().position;
        auto high = low;
        // Frame the homologated corridor even when a kilometre-scale DEM is loaded.
        const auto last = scene.terrain.surfaces.back();
        for (std::size_t i=0; i<last.first+last.count; ++i) {
            const auto& vertex=scene.terrain.vertices[scene.terrain.indices[i]];
            low = glm::min(low, vertex.position);
            high = glm::max(high, vertex.position);
        }
        const auto centre = (low + high) * 0.5f;
        const auto offset = glm::normalize(glm::vec3(-0.20f, 0.75f, 1.f)) * glm::length(high - low) * 0.71f;
        ski::scene::FreeCamera camera(centre + offset, centre);
        const auto side_view = glm::lookAtRH(centre + glm::vec3(0, .36, .53) * glm::length(high-low),
                                             centre, glm::vec3(0,1,0));
        bool side_camera = true;
        if (const char* camera_mode = SDL_getenv("SKI_HILL08_CAMERA")) {
            const std::string_view mode(camera_mode);
            if (mode == "free") side_camera = false;
            else if (mode != "side") throw std::invalid_argument("SKI_HILL08_CAMERA must be side or free");
        }
        std::size_t triangles = scene.terrain.indices.size() / 3;
        for (const auto& marking : scene.markings) triangles += marking.indices.size() / 3;
        for (const auto& batch : scene.instance_batches)
            triangles += batch.mesh.indices.size() / 3 * batch.instances.size();
        std::cout << "[HILL] " << definition.id << " | " << triangles << " triangles | "
                  << ski::render::scene_draw_call_count(scene) << " draw calls\n";

        ski::platform::WindowConfig cfg;
        cfg.title  = "NordLeap  |  " + definition.id;
        if (definition.reference && definition.reference->approximateGeometry)
            cfg.title += " | Approximate profile";
        cfg.width  = 1280;
        cfg.height = 720;
        if (SDL_getenv("SKI_GFX_1080P")) { cfg.width = 1920; cfg.height = 1080; }

        loop.create_window(cfg);
        if (base) {
            const auto icon_path = std::filesystem::path(base) / "assets" / "nordleap-logo.png";
            int icon_w = 0, icon_h = 0, icon_channels = 0;
            if (unsigned char* pixels = stbi_load(icon_path.string().c_str(),
                                                  &icon_w, &icon_h, &icon_channels, 4)) {
                if (SDL_Surface* icon = SDL_CreateSurfaceFrom(
                        icon_w, icon_h, SDL_PIXELFORMAT_RGBA32, pixels, icon_w * 4)) {
                    SDL_SetWindowIcon(static_cast<SDL_Window*>(loop.window().native_handle()), icon);
                    SDL_DestroySurface(icon);
                }
                stbi_image_free(pixels);
            }
        }
        loop.window().set_title(cfg.title + (side_camera ? " | Side [C]" : " | Free [C]"));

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

        std::optional<physics::JumpRun> run;
        const physics::JumpSimulation* jump = nullptr;
        auto& jump_config = options.settings.config;
        const bool replay = !options.replay.empty();
        std::optional<ski::scene::JumperModel> jumper;
        if (play) {
            if (definition.gates.empty()) throw std::invalid_argument("Jump mode requires a start gate");
            jump_config.gateNumber = definition.start_gate().number;
            run.emplace(definition, options);
            jump = &run->simulation();
            jump_config.gateNumber = run->settings().config.gateNumber;
            const auto gate = std::ranges::find(definition.gates,jump_config.gateNumber,&ski::sim::hill::Gate::number);
            if (!base) throw std::runtime_error(SDL_GetError());
            jumper = ski::scene::add_jumper(scene, std::filesystem::path(base)/"models"/"jumper.glb",
                                             ski::scene::start_seat(profile,*gate),jump->snapshot());
        }
        const bool easy_mode = run && run->settings().mode == physics::Difficulty::Arcade;
        const bool automated = replay || options.settings.ai;
        const auto make_renderer = [&](ski::render::SceneData data) {
            return ski::render::Renderer(
                static_cast<VkInstance>(vk.instance()),
                static_cast<VkDevice>(vk.device()),
                static_cast<VkPhysicalDevice>(vk.physical_device()),
                static_cast<VkQueue>(vk.graphics_queue()),
                static_cast<VkQueue>(vk.present_queue()),
                vk.queue_families().graphics, swapchain, std::move(data));
        };
        const char* frames = SDL_getenv("SKI_VK03_FRAMES");
        if (frames && SDL_getenv("SKI_VK07_RELOAD")) {
            if (!base) throw std::runtime_error(SDL_GetError());
            const auto warmup = ski::sim::hill::load_hill(
                std::filesystem::path(base) / "hills" / "training_hill.json");
            const ski::sim::hill::HillProfile warmup_profile(warmup);
            auto previous = make_renderer(ski::scene::build_hill_scene(warmup, warmup_profile, seed));
            previous.set_view(side_view);
            for (uint32_t i = 0; i < previous.k_frames_in_flight; ++i)
                previous.draw_frame(window_extent(win));
            std::cout << "[VK07] reload " << warmup.id << " -> " << definition.id << '\n';
        }
        auto renderer = make_renderer(frames ? scene : std::move(scene));
        renderer.set_view(side_camera ? side_view : camera.view());

        if (SDL_getenv("SKI_VK02_STRESS") != nullptr) {
            return run_resize_stress(loop, swapchain, renderer);
        }

        std::optional<physics::JumpState> last_pose_state;
        using ski::app::JumpCamera;
        auto jump_camera = side_camera ? JumpCamera::Side : JumpCamera::Free;
        if (jump) loop.set_right_drag_capture(jump_camera == JumpCamera::Free);
        auto gate_position = jump ? glm::vec3(jump->snapshot().position) : glm::vec3{};
        const bool gate_terrace = definition.environment && definition.environment->inrunPrefab == "zakopane.gate-terrace";
        std::optional<ski::app::JumpGraphs> graphs;
        if (jump) {
            graphs.emplace(vk);
            graphs->reset(*run,replay);
            renderer.set_overlay([&](VkCommandBuffer cmd, VkExtent2D extent, VkFormat color, VkFormat depth) {
                if (show_graphs) graphs->draw(cmd, extent, color, depth, swapchain.image_count());
            });
        }
        const auto step_jump = [&](const physics::JumpInput& input) {
            if (run->done()) return;
            run->advance_tick(input);
            if (run->done() && !options.record.empty()) run->save(options.record);
            graphs->sample(*jump);
        };
        const auto draw_jumper = [&](double alpha) {
            const auto state = jump->snapshot().state;
            const bool settling_fall = state == physics::JumpState::Fall && !jump->fall_settled();
            const bool stationary = run->done() || state == physics::JumpState::OnGate ||
                                    (physics::terminal(state) && !settling_fall);
            const auto pose = run->interpolated(stationary ? 1.0 : alpha);
            if (!stationary || last_pose_state != state) {
                renderer.set_athlete_pose(ski::scene::pose_jumper(*jumper, pose, jump->show_takeoff_cue(easy_mode)));
                last_pose_state = state;
            }
            renderer.set_view(ski::app::jump_view(jump_camera, pose, gate_position, profile, camera.view(), gate_terrace));
        };
        if (frames) {
            std::function<void()> animate;
            int test_fps = 0;
            if (const char* value = SDL_getenv("SKI_ANIM08_FPS")) {
                const auto end = value + std::string_view(value).size();
                const auto parsed = std::from_chars(value,end,test_fps);
                if (!jump || !automated || parsed.ec != std::errc{} || parsed.ptr != end ||
                    test_fps < 4 || test_fps > 1000)
                    throw std::invalid_argument("SKI_ANIM08_FPS needs AI or replay and a frame rate of 4..1000");
            }
            const bool test_telemark = SDL_getenv("SKI_ANIM06_TELEMARK") != nullptr;
            if (jump) animate = [&] {
                if (test_fps) {
                    const auto previous = jump->snapshot().tick;
                    run->advance_frame(1. / test_fps);
                    if (jump->snapshot().tick != previous) graphs->sample(*jump);
                    draw_jumper(jump->interpolation_alpha());
                    return;
                }
                const auto lead = jump->estimated_time_to_lip();
                const auto& prediction = jump->predicted_landing();
                step_jump({.start = true, .telemark = test_telemark && prediction && prediction->seconds <= .32,
                           .takeoff = lead && *lead <= physics::ideal_lead_seconds});
                draw_jumper(1.0);
            };
            const int status = run_frame_smoke(loop, renderer, scene, lines, definition,
                                               std::max(1, std::atoi(frames)), animate);
            if (run && (test_fps || !run->done()) && !options.record.empty()) run->save(options.record);
            if (test_fps && status == 0) {
                const auto& hit = jump->landing_result();
                std::cout << "[ANIM08] fps=" << test_fps << " tick=" << jump->snapshot().tick
                          << " state=" << physics::state_name(jump->snapshot().state)
                          << " style=" << (hit ? physics::landing_name(hit->style) : "none")
                          << " profile=" << physics::physics_key(run->settings().config) << '\n';
                if (!run->done() || jump->snapshot().state != physics::JumpState::Finished || !hit)
                    return 1;
            }
            if (test_telemark && status == 0) {
                if (!jump || !jump->landing_result()) {
                    std::cerr << "[ANIM06] No landing recorded\n";
                    return 1;
                }
                const auto& hit = *jump->landing_result();
                std::cout << "[ANIM06] " << physics::landing_name(hit.style) << " t=" << hit.timeSeconds
                          << " step=" << hit.ankleLeadMeters << " travel=" << hit.requiredTravelMeters << '\n';
                if (hit.style != physics::LandingStyle::Telemark) return 1;
            }
            return status;
        }

        std::cout << "[APP] Vulkan ready — resize the window freely, Esc to quit\n";

        ski::app::JumpControls controls;
        auto* sdl_window = static_cast<SDL_Window*>(win.native_handle());
        std::string last_title;
        const auto restart_jump = [&] {
            run.emplace(definition, options);
            jump = &run->simulation();
            gate_position = jump->snapshot().position;
            if (jumper) {
                const auto gate = std::ranges::find_if(definition.gates, [&](const auto& candidate) {
                    return candidate.number == jump_config.gateNumber;
                });
                jumper->seat_top = ski::scene::start_seat(profile, *gate).contact();
                jumper->gate_x = static_cast<float>(jump->snapshot().position.x);
            }
            controls.reset();
            graphs->reset(*run,replay);
            last_pose_state.reset();
        };
        loop.run({
            [&](const ski::platform::InputDelta& input, double) {
                if (!jump) return;
                auto sampled = controls.consume(jump->snapshot().state, input.current, jump->estimated_time_to_lip());
                if (controls.consume_next_jump()) {
                    restart_jump();
                    return;
                }
                if (jump_camera == JumpCamera::Free) sampled.pitch = sampled.balance = 0;
                step_jump(sampled);
            },
            [&](double alpha) {
                if (jump) {
                    draw_jumper(alpha);
                    const auto state = jump->snapshot().state;
                    const bool free_jump_view = jump_camera == JumpCamera::Free;
                    std::string title = cfg.title + " | " + std::string(physics::mode_name(run->settings().mode));
                    if (run->settings().ai) title += " | AI";
                    title += replay ? " | Replay | " : " | ";
                    title += physics::state_name(state);
                    title += " | ";
                    title += ski::app::camera_names[static_cast<size_t>(jump_camera)];
                    title += " [1-5] | Graphs [F3] | Gate " + std::to_string(jump_config.gateNumber);
                    if (!automated && state == physics::JumpState::OnGate) title += " | ,/.: gate";
                    if (!automated && state == physics::JumpState::OnGate) title += free_jump_view ? " | Space: start" : " | Click / Space: start";
                    if (!automated && state == physics::JumpState::Inrun) title += free_jump_view ? " | Space: jump" : " | L / R: one ski | L+R: both";
                    if (!automated && state == physics::JumpState::Flight) title += free_jump_view ? " | T: telemark" : " | Mouse: body lean | L/R: telemark";
                    if (easy_mode && jump->takeoff_result()) {
                        const auto foot = jump->takeoff_result()->foot;
                        if (foot == physics::TakeoffFoot::Left) title += " | Left ski";
                        if (foot == physics::TakeoffFoot::Right) title += " | Right ski";
                    }
                    if (!automated && jump->show_takeoff_cue(easy_mode)) title += free_jump_view ? " | TAKE OFF [Space]" : " | TAKE OFF [L+R]";
                    else if (!automated && easy_mode) {
                        const double lead = jump->estimated_time_to_lip().value_or(2.0);
                        if (lead < 1.0 && lead > 2.0 * physics::ideal_lead_seconds) title += " | Approach";
                    }
                    if (const auto& landing = jump->landing_result()) {
                        title += " | ";
                        title += physics::landing_name(landing->style);
                        if (landing->distanceMeters) {
                            std::ostringstream result;
                            result << " | " << std::fixed << std::setprecision(1)
                                   << *landing->distanceMeters << " m";
                            title += result.str();
                        }
                    }
                    if (physics::terminal(state)) {
                        if (easy_mode && jump->takeoff_result()) {
                            const auto error = jump->takeoff_result()->timingErrorSeconds;
                            if (error) {
                                title += " | Takeoff " + std::to_string(std::lround(1000 * std::abs(*error))) +
                                         (*error < 0 ? " ms early" : " ms late");
                            } else {
                                title += " | Jumped from inrun";
                            }
                        }
                        title += replay ? " | R: replay" : " | Click / Space / R: next jump";
                    }
                    if (title != last_title) {
                        win.set_title(title);
                        last_title = std::move(title);
                    }
                }
                renderer.draw_frame(window_extent(loop.window()));
            },
            [&](void* raw) {
                const auto& event = *static_cast<const SDL_Event*>(raw);
                if (!jump) return;
                const auto state = jump->snapshot().state;
                const bool free_jump_view = jump_camera == JumpCamera::Free;
                if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) controls = {};
                if (!free_jump_view && (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP) &&
                    (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT)) {
                    controls.button(event.button.button == SDL_BUTTON_LEFT, event.type == SDL_EVENT_MOUSE_BUTTON_DOWN,
                                    event.button.timestamp, state);
                }
                if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat) return;
                if ((event.key.scancode == SDL_SCANCODE_COMMA || event.key.scancode == SDL_SCANCODE_PERIOD) &&
                    state == physics::JumpState::OnGate && !automated) {
                    const int direction = event.key.scancode == SDL_SCANCODE_PERIOD ? 1 : -1;
                    const auto* selected = ski::app::gate_at_offset(definition, jump_config.gateNumber, direction);
                    if (selected && selected->number != jump_config.gateNumber) {
                        jump_config.gateNumber = selected->number;
                        restart_jump();
                    }
                }
                if (event.key.scancode == SDL_SCANCODE_SPACE) controls.start_or_jump(state);
                if (event.key.scancode == SDL_SCANCODE_T) controls.telemark();
                if (event.key.scancode == SDL_SCANCODE_F3) show_graphs = !show_graphs;
                if (!replay && (event.key.scancode == SDL_SCANCODE_F5 || event.key.scancode == SDL_SCANCODE_F6)) {
                    const bool reset = event.key.scancode == SDL_SCANCODE_F6;
                    if (!reset && options.physicsFile.empty()) return;
                    show_graphs = true;
                    try {
                        options.apply_physics(reset);
                    } catch (const std::exception& e) {
                        graphs->profile_error();
                        std::cerr << "[ANIM08] " << e.what() << '\n';
                        return;
                    }
                    restart_jump();
                }
                if ((event.key.scancode >= SDL_SCANCODE_1 && event.key.scancode <= SDL_SCANCODE_5) ||
                    event.key.scancode == SDL_SCANCODE_C) {
                    const int selected = event.key.scancode == SDL_SCANCODE_C ?
                        (static_cast<int>(jump_camera) + 1) % static_cast<int>(ski::app::camera_names.size()) :
                        event.key.scancode - SDL_SCANCODE_1;
                    jump_camera = static_cast<JumpCamera>(selected);
                    if (free_jump_view != (jump_camera == JumpCamera::Free)) {
                        controls.reset();
                        SDL_SetWindowRelativeMouseMode(sdl_window, false);
                    }
                    loop.set_right_drag_capture(jump_camera == JumpCamera::Free);
                }
                if (event.key.scancode == SDL_SCANCODE_R) restart_jump();
            },
            [&](const ski::platform::InputDelta& input, double dt) {
                if (jump) {
                    if (jump_camera == JumpCamera::Free) {
                        camera.update(input.current, static_cast<float>(dt));
                        return;
                    }
                    const auto state = jump->snapshot().state;
                    if (state == physics::JumpState::Takeoff || state == physics::JumpState::Flight)
                        controls.motion(input.current.mouse_dy);
                    const bool capture = !automated && (state == physics::JumpState::Takeoff || state == physics::JumpState::Flight) &&
                                         SDL_GetKeyboardFocus() == sdl_window;
                    if (capture != SDL_GetWindowRelativeMouseMode(sdl_window))
                        SDL_SetWindowRelativeMouseMode(sdl_window, capture);
                    return;
                }
                if (input.current.key_c && !input.previous.key_c) {
                    side_camera = !side_camera;
                    if (!jump) win.set_title(cfg.title + (side_camera ? " | Side [C]" : " | Free [C]"));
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
