#include "jump_graphs.hpp"

#include <algorithm>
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

void JumpGraphs::reset(const sim::physics::JumpRun& run, bool replay) {
    count_ = next_ = 0;
    replay_ = replay;
    profileError_ = false;
    const auto& c = run.settings().config;
    profile_ = c.profileId + "  r" + std::to_string(c.profileRevision);
    sample(run.simulation());
}

void JumpGraphs::sample(const sim::physics::JumpSimulation& jump) {
    data_ = sim::physics::telemetry(jump);
    const auto& d = data_;
    if (d.tick % 4 != 0) return;
    const std::array channels{d.speedKmh,d.heightMeters,d.incidenceDeg[0],d.incidenceDeg[1],d.liftN,d.dragN};
    for (size_t i=0; i<channels.size(); ++i) values_[i][next_] = static_cast<float>(channels[i]);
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
    const auto& d = data_;
    const ImVec4 mint{.32f,.92f,.77f,1}, sky{.51f,.78f,1,1}, amber{1,.76f,.40f,1};
    const ImVec4 muted{.64f,.73f,.81f,1};
    auto& style = ImGui::GetStyle();
    style.WindowRounding = 8;
    style.WindowPadding = {14,12};
    style.ItemSpacing = {6,4};
    style.Colors[ImGuiCol_WindowBg] = {.035f,.072f,.12f,.94f};
    style.Colors[ImGuiCol_FrameBg] = {.09f,.15f,.21f,1};
    style.Colors[ImGuiCol_Border] = {.28f,.42f,.52f,.65f};
    ImGui::SetNextWindowPos({12,12});
    ImGui::Begin("Telemetry", nullptr, ImGuiWindowFlags_AlwaysAutoResize |
                 ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextColored(mint,"NORDLEAP   /   TELEMETRY");
    ImGui::SameLine(264);
    ImGui::TextColored(muted,"[F3]");
    ImGui::Text("%-11s   %6.2f s     #%llu",sim::physics::state_name(d.state).data(),d.seconds,
                static_cast<unsigned long long>(d.tick));
    ImGui::TextColored(muted,"Physics   %s",profile_.c_str());
    if (profileError_) ImGui::TextColored(amber,"Invalid profile - settings unchanged");
    else if (replay_) ImGui::TextColored(amber,"Replay  /  recorded profile");
    else ImGui::TextColored(muted,"F5  Reload file    F6  Reset physics");
    ImGui::Separator();
    constexpr std::array labels{"Speed km/h","Height m","AoA L deg","AoA R deg","Lift N","Drag N"};
    for (size_t i=0; i<labels.size(); ++i) {
        if (i%2) ImGui::SameLine(164);
        ImGui::BeginGroup();
        ImGui::Text("%-10s %6.1f",labels[i],count_ ? values_[i][(next_+capacity-1)%capacity] : 0.f);
        ImGui::PushID(static_cast<int>(i));
        ImGui::PushStyleColor(ImGuiCol_PlotLines,i%2 ? sky : mint);
        ImGui::PlotLines("##history",values_[i].data(),count_,count_==capacity ? next_ : 0,
                         nullptr,FLT_MAX,FLT_MAX,{140,24});
        ImGui::PopStyleColor();
        ImGui::PopID();
        ImGui::EndGroup();
    }
    const auto row = [](const char* label,glm::dvec3 v) {
        ImGui::Text("%-9s %7.2f %7.2f %7.2f",label,v.x,v.y,v.z);
    };
    ImGui::Separator();
    ImGui::TextColored(sky,"POSE  /  degrees");
    ImGui::Text("Torso %5.1f   Hip %5.1f   Lean %+.2f",d.torsoDeg,d.hipDeg,d.lean);
    ImGui::Text("Knee  L %5.1f   R %5.1f   Fly %3.0f%%",d.kneesDeg[0],d.kneesDeg[1],100*d.flightBlend);
    ImGui::TextColored(muted,"             Pitch     Yaw    Roll");
    row("Ski L",d.skiAnglesDeg[0]);
    row("Ski R",d.skiAnglesDeg[1]);
    ImGui::Separator();
    ImGui::TextColored(sky,"FLOW m/s  +  MOMENT Nm   /   X Y Z");
    row("Body",d.bodyFlow);
    row("Flow L",d.skiFlow[0]);
    row("Flow R",d.skiFlow[1]);
    row("Moment L",d.ankleMoment[0]);
    row("Moment R",d.ankleMoment[1]);
    ImGui::TextColored(muted,"Headwind %+.2f    Sensors %+.2f m/s",d.headwind,d.sensorMean);
    ImGui::TextColored(muted,"Wind estimate %+.1f pts",d.windPoints);
    ImGui::Separator();
    ImGui::TextColored(amber,"CONTACT  /  %s",d.contact ? sim::physics::landing_name(d.contact->style).data() :
                       d.prediction ? "Approach" : "No hit");
    ImGui::Text("Brace %3.0f%%    Compression %3.0f%%",100*d.brace,100*d.compression);
    if (d.contact) {
        const auto& hit = *d.contact;
        ImGui::Text("%c  Station %+.3f m   Edge %+.0f mm",hit.contactSki?'R':'L',
                    hit.stationMeters,1000*hit.edgeMeters);
        ImGui::Text("Normal %.2f m/s   Step %+.0f mm",hit.normalSpeedMps,1000*hit.ankleLeadMeters);
        ImGui::Text("Travel %.0f / %.0f mm    Line %s",1000*hit.requiredTravelMeters,1000*hit.availableTravelMeters,
                    d.line == sim::physics::FallLineStatus::Passed ? "passed" :
                    d.line == sim::physics::FallLineStatus::BeforeOrOn ? "before" : "n/a");
    } else if (d.prediction) {
        ImGui::Text("%c  ETA %.0f ms    Normal %.2f m/s",d.prediction->ski?'R':'L',
                    1000*d.prediction->seconds,d.prediction->normalSpeedMps);
        row("Hit m",d.prediction->contactPosition);
    } else {
        ImGui::TextColored(muted,"No contact within 600 ms");
    }
    ImGui::TextColored(muted,"Snow clearance lift  %.1f mm",d.supportMm);
    ImGui::End();
    ImGui::Render();
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
}

} // namespace ski::app
