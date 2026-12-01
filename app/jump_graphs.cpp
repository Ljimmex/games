#include "jump_graphs.hpp"

#include <glm/geometric.hpp>
#include <algorithm>
#include <numbers>
#include <stdexcept>

namespace ski::app {

JumpGraphs::JumpGraphs(const render::VkContext& vk) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    info_.ApiVersion = VK_API_VERSION_1_3;
    info_.Instance = vk.instance();
    info_.PhysicalDevice = vk.physical_device();
    info_.Device = vk.device();
    info_.QueueFamily = vk.queue_families().graphics;
    info_.Queue = vk.graphics_queue();
    info_.MinImageCount = 2;
    info_.DescriptorPoolSize = 16;
    info_.UseDynamicRendering = true;
    info_.PipelineInfoMain.PipelineRenderingCreateInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    info_.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    info_.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &color_;
}

JumpGraphs::~JumpGraphs() {
    if (initialized_) {
        vkDeviceWaitIdle(info_.Device);
        ImGui_ImplVulkan_Shutdown();
    }
    ImGui::DestroyContext();
}

void JumpGraphs::sample(const sim::physics::JumpSimulation& jump) {
    const auto& s = jump.snapshot();
    if (s.tick % 4 != 0) return;
    const auto& hill = jump.profile();
    const double x = s.position.x;
    const double surface = x < hill.inrun().max_x() ?
        hill.inrun().sample(std::clamp(x, hill.inrun().min_x(), hill.inrun().max_x())).y :
        hill.sample_height(std::clamp(x, hill.landing().min_x(), hill.outrun().max_x()));
    const bool flying = s.state == sim::physics::JumpState::Takeoff || s.state == sim::physics::JumpState::Flight;
    const auto& loads = jump.last_flight_loads();
    values_[0][next_] = static_cast<float>(glm::length(s.velocity) * 3.6);
    values_[1][next_] = static_cast<float>(std::max(0., s.position.y - surface));
    values_[2][next_] = flying ? static_cast<float>(loads.angleOfAttack * 180. / std::numbers::pi) : 0.f;
    values_[3][next_] = flying ? static_cast<float>(glm::length(loads.lift)) : 0.f;
    values_[4][next_] = flying ? static_cast<float>(glm::length(loads.drag)) : 0.f;
    next_ = (next_ + 1) % capacity;
    count_ = std::min(count_ + 1, capacity);
}

void JumpGraphs::draw(VkCommandBuffer cmd, VkExtent2D extent, VkFormat color, VkFormat depth, uint32_t image_count) {
    // The swapchain is created on first draw and can change on resize.
    if (initialized_ && image_count != info_.ImageCount) {
        ImGui_ImplVulkan_Shutdown();
        initialized_ = false;
    }
    info_.ImageCount = image_count;
    if (!initialized_ || color != color_ || depth != depth_) {
        color_ = color;
        depth_ = depth;
        info_.PipelineInfoMain.PipelineRenderingCreateInfo.depthAttachmentFormat = depth;
        if (initialized_) ImGui_ImplVulkan_CreateMainPipeline(&info_.PipelineInfoMain);
        else if (!(initialized_ = ImGui_ImplVulkan_Init(&info_))) throw std::runtime_error("ImGui Vulkan init failed");
    }
    ImGui_ImplVulkan_NewFrame();
    ImGui::GetIO().DisplaySize = {static_cast<float>(extent.width), static_cast<float>(extent.height)};
    ImGui::NewFrame();
    ImGui::SetNextWindowPos({12, 12});
    ImGui::SetNextWindowBgAlpha(.86f);
    ImGui::Begin("Jump telemetry  [F3]", nullptr, ImGuiWindowFlags_AlwaysAutoResize |
                 ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoCollapse);
    constexpr std::array labels{"Speed (km/h)", "Height above hill (m)", "Angle of attack (deg)", "Lift (N)", "Drag (N)"};
    for (size_t i = 0; i < labels.size(); ++i) {
        ImGui::Text("%s   %.1f", labels[i], count_ ? values_[i][(next_ + capacity - 1) % capacity] : 0.f);
        ImGui::PushID(static_cast<int>(i));
        ImGui::PlotLines("##history", values_[i].data(), count_, count_ == capacity ? next_ : 0,
                         nullptr, FLT_MAX, FLT_MAX, {230, 32});
        ImGui::PopID();
    }
    ImGui::Text("History %.1f s", count_ / 30.f);
    ImGui::End();
    ImGui::Render();
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
}

} // namespace ski::app
