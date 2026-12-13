#pragma once

#include "ski_render/vk_context.hpp"
#include "ski_sim/physics/jump_run.hpp"
#include "ski_sim/physics/telemetry.hpp"

#include <imgui_impl_vulkan.h>
#include <array>

namespace ski::app {

class JumpGraphs {
public:
    explicit JumpGraphs(const render::VkContext& vk);
    ~JumpGraphs();
    JumpGraphs(const JumpGraphs&) = delete;
    JumpGraphs& operator=(const JumpGraphs&) = delete;

    void reset(const sim::physics::JumpRun& run, bool replay);
    void sample(const sim::physics::JumpSimulation& jump);
    void profile_error() { profileError_ = true; }
    void draw(VkCommandBuffer cmd, VkExtent2D extent, VkFormat color, VkFormat depth, uint32_t image_count);
private:
    static constexpr int capacity = 720; // 24 seconds at 30 samples/s
    std::array<std::array<float, capacity>, 6> values_{};
    int count_{}, next_{};
    sim::physics::JumpTelemetry data_{};
    std::string profile_;
    bool replay_{}, profileError_{};
    VkFormat color_ = VK_FORMAT_UNDEFINED, depth_ = VK_FORMAT_UNDEFINED;
    ImGui_ImplVulkan_InitInfo info_{};
    bool initialized_{};
};

} // namespace ski::app
