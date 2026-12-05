#include "ski_render/renderer.hpp"

#include "ski_render/log.hpp"

#include <stdexcept>
#include <string>

namespace ski::render {

namespace {

std::string vk_error(const char* what, VkResult result) {
    return std::string("[VK] ") + what + " failed: " + std::to_string(result);
}

} // namespace

Renderer::Renderer(VkInstance instance, VkDevice device, VkPhysicalDevice gpu,
                   VkQueue graphics_queue, VkQueue present_queue,
                   uint32_t graphics_family, Swapchain& swapchain, SceneData scene)
    : m_instance(instance),
      m_device(device),
      m_gpu(gpu),
      m_graphics_queue(graphics_queue),
      m_present_queue(present_queue),
      m_graphics_family(graphics_family),
      m_swapchain(&swapchain),
      m_scene(std::move(scene)),
      m_strip_revisions(m_scene.markings.size(), 1) {
    m_set_name = reinterpret_cast<PFN_vkSetDebugUtilsObjectNameEXT>(
        vkGetInstanceProcAddr(m_instance, "vkSetDebugUtilsObjectNameEXT"));

    try {
        create_frames();
        create_mesh_resources();
        create_shader_modules();
        create_pipeline_layout();
    } catch (...) {
        destroy_pipeline_layout();
        destroy_shader_modules();
        destroy_mesh_resources();
        destroy_frames();
        throw;
    }

    log::info("Renderer: " + std::to_string(k_frames_in_flight) +
              " frames in flight, dynamicRendering + synchronization2" +
              (m_set_name ? ", debug names on" : ", debug names off"));
}

Renderer::~Renderer() {
    if (m_device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(m_device);
    }
    m_retire.flush_all();
    destroy_pipeline();
    destroy_pipeline_layout();
    destroy_shader_modules();
    destroy_mesh_resources();
    destroy_frames();
    destroy_present_semaphores();
}

void Renderer::set_name(VkObjectType type, uint64_t handle, const char* name) const noexcept {
    if (!m_set_name || handle == 0) return;

    VkDebugUtilsObjectNameInfoEXT info{};
    info.sType        = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT;
    info.objectType   = type;
    info.objectHandle = handle;
    info.pObjectName  = name;
    m_set_name(m_device, &info);
}

void Renderer::create_frames() {
    const VkCommandPoolCreateInfo pool_ci{
        VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        nullptr,
        VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
        m_graphics_family,
    };

    const VkSemaphoreCreateInfo semaphore_ci{
        VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0,
    };

    const VkFenceCreateInfo fence_ci{
        VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, VK_FENCE_CREATE_SIGNALED_BIT,
    };

    for (uint32_t i = 0; i < k_frames_in_flight; ++i) {
        Frame& frame = m_frames[i];
        const std::string suffix = std::to_string(i);

        VkResult result = vkCreateCommandPool(m_device, &pool_ci, nullptr, &frame.command_pool);
        if (result != VK_SUCCESS) throw std::runtime_error(vk_error("vkCreateCommandPool", result));

        const VkCommandBufferAllocateInfo alloc_ci{
            VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            nullptr,
            frame.command_pool,
            VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            1,
        };
        result = vkAllocateCommandBuffers(m_device, &alloc_ci, &frame.command_buffer);
        if (result != VK_SUCCESS) throw std::runtime_error(vk_error("vkAllocateCommandBuffers", result));

        result = vkCreateSemaphore(m_device, &semaphore_ci, nullptr, &frame.image_available);
        if (result != VK_SUCCESS) throw std::runtime_error(vk_error("vkCreateSemaphore", result));

        result = vkCreateFence(m_device, &fence_ci, nullptr, &frame.in_flight);
        if (result != VK_SUCCESS) throw std::runtime_error(vk_error("vkCreateFence", result));

        const std::string name = "frame" + suffix;
        set_name(VK_OBJECT_TYPE_COMMAND_POOL, reinterpret_cast<uint64_t>(frame.command_pool),
                 (name + ".command_pool").c_str());
        set_name(VK_OBJECT_TYPE_COMMAND_BUFFER, reinterpret_cast<uint64_t>(frame.command_buffer),
                 (name + ".command_buffer").c_str());
        set_name(VK_OBJECT_TYPE_SEMAPHORE, reinterpret_cast<uint64_t>(frame.image_available),
                 (name + ".image_available").c_str());
        set_name(VK_OBJECT_TYPE_FENCE, reinterpret_cast<uint64_t>(frame.in_flight),
                 (name + ".in_flight").c_str());
    }
}

void Renderer::destroy_frames() noexcept {
    if (m_device == VK_NULL_HANDLE) return;

    for (Frame& frame : m_frames) {
        if (frame.in_flight != VK_NULL_HANDLE) {
            vkDestroyFence(m_device, frame.in_flight, nullptr);
            frame.in_flight = VK_NULL_HANDLE;
        }
        if (frame.image_available != VK_NULL_HANDLE) {
            vkDestroySemaphore(m_device, frame.image_available, nullptr);
            frame.image_available = VK_NULL_HANDLE;
        }
        if (frame.command_pool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(m_device, frame.command_pool, nullptr);
            frame.command_pool    = VK_NULL_HANDLE;
            frame.command_buffer  = VK_NULL_HANDLE;
        }
    }
}

void Renderer::destroy_present_semaphores() noexcept {
    if (m_device == VK_NULL_HANDLE) return;

    for (VkSemaphore semaphore : m_present_semaphores) {
        if (semaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(m_device, semaphore, nullptr);
        }
    }
    m_present_semaphores.clear();
}

void Renderer::ensure_present_semaphores() {
    const uint64_t generation = m_swapchain->generation();
    const uint32_t image_count = m_swapchain->image_count();

    if (generation == m_swapchain_generation &&
        m_present_semaphores.size() == image_count) {
        return;
    }

    // The device is idle here (swapchain (re)creation waits for it), so the old
    // per-image semaphores can be released safely.
    destroy_present_semaphores();

    const VkSemaphoreCreateInfo semaphore_ci{
        VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0,
    };

    m_present_semaphores.assign(image_count, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < image_count; ++i) {
        const VkResult result =
            vkCreateSemaphore(m_device, &semaphore_ci, nullptr, &m_present_semaphores[i]);
        if (result != VK_SUCCESS) {
            throw std::runtime_error(vk_error("vkCreateSemaphore(present)", result));
        }
        const std::string name = "present_image_" + std::to_string(i);
        set_name(VK_OBJECT_TYPE_SEMAPHORE,
                 reinterpret_cast<uint64_t>(m_present_semaphores[i]), name.c_str());
    }

    const auto& views = m_swapchain->views();
    for (uint32_t i = 0; i < views.size(); ++i) {
        const std::string name = "swapchain_image_" + std::to_string(i);
        set_name(VK_OBJECT_TYPE_IMAGE, reinterpret_cast<uint64_t>(m_swapchain->images()[i]),
                 name.c_str());
        set_name(VK_OBJECT_TYPE_IMAGE_VIEW, reinterpret_cast<uint64_t>(views[i]), name.c_str());
    }
    set_name(VK_OBJECT_TYPE_SWAPCHAIN_KHR,
             reinterpret_cast<uint64_t>(m_swapchain->handle()), "swapchain");

    rebuild_depth();
    m_swapchain_generation = generation;
}

void Renderer::wait_idle() {
    if (m_device == VK_NULL_HANDLE) return;
    vkDeviceWaitIdle(m_device);
    m_retire.flush_all();
}

void Renderer::retire(std::function<void()> deleter) {
    m_retire.retire(m_ring.slot(), std::move(deleter));
}

void Renderer::update_marking(std::size_t index, sim::hill::MeshData mesh) {
    if (index >= m_scene.markings.size()) throw std::out_of_range("Marking index is out of range");
    for (auto vertex : mesh.indices) {
        if (vertex >= mesh.vertices.size()) throw std::out_of_range("Marking references a missing vertex");
    }
    const auto& old = m_scene.markings[index];
    const auto revision = ++m_marking_revision;
    if (old.vertices.size() != mesh.vertices.size() || old.indices.size() != mesh.indices.size())
        m_marking_layout_revision = revision;
    m_scene.markings[index] = std::move(mesh);
    m_strip_revisions[index] = revision;
}

void Renderer::set_instances(std::size_t batch, std::vector<Instance> instances) {
    if (batch >= m_scene.instance_batches.size())
        throw std::out_of_range("Instance batch index is out of range");
    if (!instances.empty() && m_scene.instance_batches[batch].mesh.indices.empty())
        throw std::invalid_argument("Instanced batch has no indices");
    for (const auto& instance : instances)
        if (instance.material >= m_scene.materials.size())
            throw std::out_of_range("Instance material index is out of range");
    m_scene.instance_batches[batch].instances = std::move(instances);
    ++m_instance_revision;
}

bool Renderer::recreate_swapchain(VkExtent2D window_extent) {
    wait_idle();

    const bool usable = m_swapchain->recreate(window_extent);

    destroy_present_semaphores();
    m_swapchain_generation = 0;  // force rebuild for the new image count

    if (usable) {
        const uint64_t generation = m_swapchain->generation();
        log::info(std::string(generation > 1 ? "Swapchain rebuilt: " : "Swapchain created: ") +
                  std::to_string(m_swapchain->extent().width) + "x" +
                  std::to_string(m_swapchain->extent().height) + " (gen " +
                  std::to_string(generation) + ")");
    }
    return usable;
}

void Renderer::draw_geometry(VkCommandBuffer cmd, const Frame& frame, bool shadow) const {
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,shadow ? m_shadow_pipeline : m_pipeline);
    const VkDeviceSize offset = 0;
    if (m_mesh.index_count > 0) {
        vkCmdBindVertexBuffers(cmd, 0, 1, &m_mesh.vertices.handle, &offset);
        vkCmdBindIndexBuffer(cmd, m_mesh.indices.handle, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, m_mesh.index_count, 1, 0, 0, 0);
    }

    if (m_athlete.index_count) {
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,shadow ? m_athlete_shadow_pipeline : m_athlete_pipeline);
        const VkBuffer buffers[]{m_athlete.vertices.handle, m_skin_weights.handle};
        const VkDeviceSize offsets[]{0,0};
        vkCmdBindVertexBuffers(cmd,0,2,buffers,offsets);
        vkCmdBindIndexBuffer(cmd,m_athlete.indices.handle,0,VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd,m_athlete.index_count,1,0,0,0);
    }
    if (frame.instances.handle != VK_NULL_HANDLE) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow ? m_shadow_instance_pipeline : m_instance_pipeline);
        vkCmdBindVertexBuffers(cmd, 1, 1, &frame.instances.handle, &offset);
        for (const auto& draw : frame.instance_draws) {
            const auto& mesh = m_instance_meshes[draw.batch];
            vkCmdBindVertexBuffers(cmd, 0, 1, &mesh.vertices.handle, &offset);
            vkCmdBindIndexBuffer(cmd, mesh.indices.handle, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, mesh.index_count, draw.instance_count, 0, 0,
                             draw.first_instance);
        }
    }

}

void Renderer::record_frame(VkCommandBuffer cmd, uint32_t image_index,
                            const ClearColor& color) const {
    const VkCommandBufferBeginInfo begin_ci{
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        nullptr,
        VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        nullptr,
    };
    VkResult result = vkBeginCommandBuffer(cmd, &begin_ci);
    if (result != VK_SUCCESS) throw std::runtime_error(vk_error("vkBeginCommandBuffer", result));

    record_shadow(cmd,m_frames[m_ring.slot()]);
    const VkImage image = m_swapchain->images()[image_index];

    VkImageMemoryBarrier2 barrier{};
    barrier.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier.srcStageMask        = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    barrier.srcAccessMask       = VK_ACCESS_2_NONE;
    barrier.dstStageMask        = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    barrier.dstAccessMask       = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    barrier.oldLayout           = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout           = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image               = image;
    barrier.subresourceRange    = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    VkDependencyInfo dependency{};
    dependency.sType                    = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dependency.imageMemoryBarrierCount  = 1;
    dependency.pImageMemoryBarriers     = &barrier;
    vkCmdPipelineBarrier2(cmd, &dependency);

    VkRenderingAttachmentInfo attachment{};
    attachment.sType            = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    attachment.imageView        = m_swapchain->views()[image_index];
    attachment.imageLayout      = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    attachment.loadOp           = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachment.storeOp          = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.clearValue.color.float32[0] = color.r;
    attachment.clearValue.color.float32[1] = color.g;
    attachment.clearValue.color.float32[2] = color.b;
    attachment.clearValue.color.float32[3] = color.a;

    VkImageMemoryBarrier2 depth_barrier = barrier;
    depth_barrier.srcStageMask = depth_barrier.dstStageMask =
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    depth_barrier.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    depth_barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                                  VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    depth_barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depth_barrier.image = m_depth;
    depth_barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    dependency.pImageMemoryBarriers = &depth_barrier;
    vkCmdPipelineBarrier2(cmd, &dependency);

    VkRenderingAttachmentInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depth.imageView = m_depth_view;
    depth.imageLayout = depth_barrier.newLayout;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depth.clearValue.depthStencil.depth = 1.f;

    VkRenderingInfo rendering{};
    rendering.pDepthAttachment = &depth;
    rendering.sType                = VK_STRUCTURE_TYPE_RENDERING_INFO;
    rendering.renderArea.offset    = {0, 0};
    rendering.renderArea.extent    = m_swapchain->extent();
    rendering.layerCount           = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments    = &attachment;

    vkCmdBeginRendering(cmd, &rendering);

    const VkExtent2D extent = m_swapchain->extent();
    const VkViewport viewport{
        0.0f, 0.0f,
        static_cast<float>(extent.width), static_cast<float>(extent.height),
        0.0f, 1.0f,
    };
    const VkRect2D scissor{{0, 0}, extent};

    const Frame& frame = m_frames[m_ring.slot()];
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline);
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_pipeline_layout,
                            0, 1, &frame.descriptor, 0, nullptr);
    draw_geometry(cmd, frame, false);
    if (frame.markings.handle != VK_NULL_HANDLE) {
        const VkDeviceSize offset=0;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_marking_pipeline);
        vkCmdSetDepthBias(cmd, -1.0f, 0.0f, 0.0f); // One depth unit, independent of slope.
        vkCmdBindVertexBuffers(cmd, 0, 1, &frame.markings.handle, &offset);
        vkCmdBindIndexBuffer(cmd, frame.markings.handle, frame.marking_index_offset,
                             VK_INDEX_TYPE_UINT32);
        for (const auto& draw : frame.marking_draws)
            vkCmdDrawIndexed(cmd, draw.index_count, 1, draw.first_index, draw.vertex_offset, 0);
    }

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_sky_pipeline);
    vkCmdDraw(cmd, 3, 1, 0, 0);

    if (m_overlay) m_overlay(cmd, extent, m_swapchain->format(), m_depth_format);
    vkCmdEndRendering(cmd);

    // Hand the image over to the presentation engine.
    VkImageMemoryBarrier2 to_present = barrier;
    to_present.srcStageMask  = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    to_present.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    to_present.dstStageMask  = VK_PIPELINE_STAGE_2_NONE;
    to_present.dstAccessMask = VK_ACCESS_2_NONE;
    to_present.oldLayout     = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    to_present.newLayout     = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkDependencyInfo to_present_dependency{};
    to_present_dependency.sType                   = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    to_present_dependency.imageMemoryBarrierCount = 1;
    to_present_dependency.pImageMemoryBarriers    = &to_present;
    vkCmdPipelineBarrier2(cmd, &to_present_dependency);

    result = vkEndCommandBuffer(cmd);
    if (result != VK_SUCCESS) throw std::runtime_error(vk_error("vkEndCommandBuffer", result));
}

bool Renderer::draw_frame(VkExtent2D window_extent, const ClearColor& color) {
    if (!m_swapchain->is_valid()) {
        if (!recreate_swapchain(window_extent)) {
            ++m_frames_skipped;
            return false;
        }
    }
    ensure_present_semaphores();
    ensure_pipeline();

    const uint32_t slot = m_ring.slot();
    Frame& frame = m_frames[slot];

    // Wait until this slot's previous submission finished, then release the
    // resources retired while it was in flight.
    const auto waited = vkWaitForFences(m_device, 1, &frame.in_flight, VK_TRUE, UINT64_MAX);
    if (waited != VK_SUCCESS) throw std::runtime_error(vk_error("vkWaitForFences", waited));
    m_retire.flush(slot);
    update_markings(frame);
    update_instances(frame);
    m_last_draw_calls = (m_mesh.index_count > 0 ? 1u : 0u) + (m_athlete.index_count ? 1u : 0u) +
                        static_cast<uint32_t>(frame.marking_draws.size() + frame.instance_draws.size());
    m_last_instance_count = 0;
    for (const auto& draw : frame.instance_draws) m_last_instance_count += draw.instance_count;

    uint32_t image_index = 0;
    const VkResult acquire = vkAcquireNextImageKHR(
        m_device, m_swapchain->handle(), UINT64_MAX,
        frame.image_available, VK_NULL_HANDLE, &image_index);

    if (acquire == VK_ERROR_OUT_OF_DATE_KHR) {
        // No semaphore was signalled and no fence was reset: just rebuild.
        recreate_swapchain(window_extent);
        ++m_frames_skipped;
        return false;
    }
    if (acquire != VK_SUCCESS && acquire != VK_SUBOPTIMAL_KHR) {
        throw std::runtime_error(vk_error("vkAcquireNextImageKHR", acquire));
    }

    vkResetFences(m_device, 1, &frame.in_flight);
    vkResetCommandPool(m_device, frame.command_pool, 0);

    update_uniform(frame);
    record_frame(frame.command_buffer, image_index, color);

    VkSemaphoreSubmitInfo wait_info{};
    wait_info.sType     = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    wait_info.semaphore = frame.image_available;
    wait_info.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

    VkSemaphoreSubmitInfo signal_info{};
    signal_info.sType     = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    signal_info.semaphore = m_present_semaphores[image_index];
    signal_info.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;

    VkCommandBufferSubmitInfo cmd_info{};
    cmd_info.sType         = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    cmd_info.commandBuffer = frame.command_buffer;

    VkSubmitInfo2 submit{};
    submit.sType                    = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submit.waitSemaphoreInfoCount   = 1;
    submit.pWaitSemaphoreInfos      = &wait_info;
    submit.commandBufferInfoCount   = 1;
    submit.pCommandBufferInfos      = &cmd_info;
    submit.signalSemaphoreInfoCount = 1;
    submit.pSignalSemaphoreInfos    = &signal_info;

    const VkResult submitted = vkQueueSubmit2(m_graphics_queue, 1, &submit, frame.in_flight);
    if (submitted != VK_SUCCESS) throw std::runtime_error(vk_error("vkQueueSubmit2", submitted));

    VkSwapchainKHR swapchain_handle = m_swapchain->handle();
    VkPresentInfoKHR present{};
    present.sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores    = &m_present_semaphores[image_index];
    present.swapchainCount     = 1;
    present.pSwapchains        = &swapchain_handle;
    present.pImageIndices      = &image_index;

    const VkResult presented = vkQueuePresentKHR(m_present_queue, &present);

    const PresentStatus status = classify_present_status(presented);
    const bool suboptimal = (acquire == VK_SUBOPTIMAL_KHR) ||
                            (status == PresentStatus::Suboptimal);

    if (status == PresentStatus::Fatal) {
        throw std::runtime_error(vk_error("vkQueuePresentKHR", presented));
    }

    m_ring.advance();
    ++m_frames_rendered;

    if (status == PresentStatus::OutOfDate || suboptimal) {
        recreate_swapchain(window_extent);
    }

    return true;
}

} // namespace ski::render
