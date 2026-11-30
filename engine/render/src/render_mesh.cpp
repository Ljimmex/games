#include "ski_render/renderer.hpp"

#include <glm/ext/matrix_clip_space.hpp>

#include <algorithm>
#include <array>
#include <limits>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace ski::render {
namespace {

void check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + " failed: " + std::to_string(result));
}

} // namespace

Renderer::Buffer Renderer::create_buffer(VkDeviceSize size, VkBufferUsageFlags usage, bool host) {
    if (size == 0) throw std::invalid_argument("Cannot create an empty Vulkan buffer");
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = size;
    info.usage = usage;
    VmaAllocationCreateInfo alloc{};
    alloc.usage = host ? VMA_MEMORY_USAGE_AUTO : VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (host) alloc.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;
    Buffer buffer{};
    check(vmaCreateBuffer(m_allocator, &info, &alloc, &buffer.handle, &buffer.memory, nullptr),
          "vmaCreateBuffer");
    return buffer;
}

void Renderer::destroy_buffer(Buffer& buffer) noexcept {
    if (m_allocator && buffer.handle != VK_NULL_HANDLE)
        vmaDestroyBuffer(m_allocator, buffer.handle, buffer.memory);
    buffer = {};
}

Renderer::RenderMesh Renderer::create_render_mesh(const sim::hill::MeshData& mesh) {
    RenderMesh result{};
    if (mesh.indices.empty()) return result;
    if (mesh.vertices.empty() || mesh.indices.size() > UINT32_MAX)
        throw std::length_error("Scene exceeds indexed draw limits");

    const VkDeviceSize vertex_bytes = mesh.vertices.size() * sizeof(sim::hill::MeshVertex);
    const VkDeviceSize index_bytes = mesh.indices.size() * sizeof(std::uint32_t);
    result.index_count = static_cast<std::uint32_t>(mesh.indices.size());
    try {
        result.vertices = create_buffer(vertex_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, false);
        result.indices = create_buffer(index_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                                       VK_BUFFER_USAGE_INDEX_BUFFER_BIT, false);
        Buffer staging = create_buffer(vertex_bytes + index_bytes,
                                       VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
        try {
            check(vmaCopyMemoryToAllocation(m_allocator, mesh.vertices.data(), staging.memory,
                                            0, vertex_bytes), "stage vertices");
            check(vmaCopyMemoryToAllocation(m_allocator, mesh.indices.data(), staging.memory,
                                            vertex_bytes, index_bytes), "stage indices");
            const auto cmd = m_frames.front().command_buffer;
            VkCommandBufferBeginInfo begin{};
            begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            check(vkResetCommandPool(m_device, m_frames.front().command_pool, 0), "reset upload pool");
            check(vkBeginCommandBuffer(cmd, &begin), "begin mesh upload");
            const VkBufferCopy vertex_copy{0, 0, vertex_bytes};
            const VkBufferCopy index_copy{vertex_bytes, 0, index_bytes};
            vkCmdCopyBuffer(cmd, staging.handle, result.vertices.handle, 1, &vertex_copy);
            vkCmdCopyBuffer(cmd, staging.handle, result.indices.handle, 1, &index_copy);
            VkMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 1, &barrier,
                                 0, nullptr, 0, nullptr);
            check(vkEndCommandBuffer(cmd), "end mesh upload");
            VkSubmitInfo submit{};
            submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            submit.commandBufferCount = 1;
            submit.pCommandBuffers = &cmd;
            check(vkQueueSubmit(m_graphics_queue, 1, &submit, VK_NULL_HANDLE), "submit mesh upload");
            check(vkQueueWaitIdle(m_graphics_queue), "wait for mesh upload");
        } catch (...) {
            destroy_buffer(staging);
            throw;
        }
        destroy_buffer(staging);
    } catch (...) {
        destroy_render_mesh(result);
        throw;
    }
    return result;
}

void Renderer::destroy_render_mesh(RenderMesh& mesh) noexcept {
    destroy_buffer(mesh.indices);
    destroy_buffer(mesh.vertices);
    mesh.index_count = 0;
}

void Renderer::create_mesh_resources() {
    VkFormatProperties depth_support{};
    vkGetPhysicalDeviceFormatProperties(m_gpu, VK_FORMAT_D32_SFLOAT, &depth_support);
    if (depth_support.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
        m_depth_format = VK_FORMAT_D32_SFLOAT;
    VmaAllocatorCreateInfo allocator{};
    allocator.instance = m_instance;
    allocator.device = m_device;
    allocator.physicalDevice = m_gpu;
    allocator.vulkanApiVersion = VK_API_VERSION_1_3;
    check(vmaCreateAllocator(&allocator, &m_allocator), "vmaCreateAllocator");

    m_mesh = create_render_mesh(m_scene.terrain);
    if (m_mesh.index_count > 0) {
        ++m_terrain_uploads;
        set_name(VK_OBJECT_TYPE_BUFFER, reinterpret_cast<uint64_t>(m_mesh.vertices.handle), "terrain.vertices");
        set_name(VK_OBJECT_TYPE_BUFFER, reinterpret_cast<uint64_t>(m_mesh.indices.handle), "terrain.indices");
    }
    VkDescriptorSetLayoutBinding binding{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                                         VK_SHADER_STAGE_VERTEX_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout.bindingCount = 1;
    layout.pBindings = &binding;
    check(vkCreateDescriptorSetLayout(m_device, &layout, nullptr, &m_set_layout), "create mesh set layout");

    VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, k_frames_in_flight};
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = k_frames_in_flight;
    pool.poolSizeCount = 1;
    pool.pPoolSizes = &size;
    check(vkCreateDescriptorPool(m_device, &pool, nullptr, &m_descriptor_pool), "create mesh descriptor pool");
    for (auto& frame : m_frames) {
        frame.uniform = create_buffer(sizeof(glm::mat4), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        VkDescriptorSetAllocateInfo set{};
        set.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        set.descriptorPool = m_descriptor_pool;
        set.descriptorSetCount = 1;
        set.pSetLayouts = &m_set_layout;
        check(vkAllocateDescriptorSets(m_device, &set, &frame.descriptor), "allocate mesh descriptor");
        VkDescriptorBufferInfo buffer{frame.uniform.handle, 0, sizeof(glm::mat4)};
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = frame.descriptor;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        write.descriptorCount = 1;
        write.pBufferInfo = &buffer;
        vkUpdateDescriptorSets(m_device, 1, &write, 0, nullptr);
    }
}

void Renderer::rebuild_depth() {
    destroy_depth();
    const auto extent = m_swapchain->extent();
    VkImageCreateInfo image{};
    image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = m_depth_format;
    image.extent = {extent.width, extent.height, 1};
    image.mipLevels = image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    check(vmaCreateImage(m_allocator, &image, &alloc, &m_depth, &m_depth_memory, nullptr),
          "create depth image");
    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = m_depth;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = image.format;
    view.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    check(vkCreateImageView(m_device, &view, nullptr, &m_depth_view), "create depth view");
}

void Renderer::destroy_depth() noexcept {
    if (m_depth_view != VK_NULL_HANDLE) vkDestroyImageView(m_device, m_depth_view, nullptr);
    if (m_depth != VK_NULL_HANDLE) vmaDestroyImage(m_allocator, m_depth, m_depth_memory);
    m_depth_view = VK_NULL_HANDLE;
    m_depth = VK_NULL_HANDLE;
    m_depth_memory = nullptr;
}

void Renderer::destroy_mesh_resources() noexcept {
    if (!m_allocator) return;
    destroy_depth();
    if (m_descriptor_pool != VK_NULL_HANDLE) vkDestroyDescriptorPool(m_device, m_descriptor_pool, nullptr);
    if (m_set_layout != VK_NULL_HANDLE)
        vkDestroyDescriptorSetLayout(m_device, m_set_layout, nullptr);
    for (auto& frame : m_frames) {
        destroy_buffer(frame.markings);
        destroy_buffer(frame.uniform);
    }
    destroy_render_mesh(m_mesh);
    VmaTotalStatistics stats{};
    vmaCalculateStatistics(m_allocator, &stats);
    std::clog << "[VMA] live allocations at shutdown=" << stats.total.statistics.allocationCount << '\n';
    vmaDestroyAllocator(m_allocator);
    m_allocator = nullptr;
}

void Renderer::update_uniform(Frame& frame) {
    const auto extent = m_swapchain->extent();
    auto projection = glm::perspectiveRH_ZO(glm::radians(60.f),
        float(extent.width) / float(extent.height), 0.1f, 500.f);
    projection[1][1] *= -1;
    const auto mvp = projection * m_view;
    check(vmaCopyMemoryToAllocation(m_allocator, &mvp, frame.uniform.memory, 0, sizeof(mvp)),
          "update mesh transform");
}

void Renderer::update_markings(Frame& frame) {
    if (frame.marking_revision == m_marking_revision) return;

    VkDeviceSize vertex_bytes = 0;
    VkDeviceSize index_bytes = 0;
    std::uint64_t vertex_count = 0;
    std::uint64_t index_count = 0;
    for (const auto& marking : m_scene.markings) {
        if (marking.indices.empty()) continue;
        if (marking.vertices.empty()) throw std::invalid_argument("Marking has indices but no vertices");
        vertex_bytes += marking.vertices.size() * sizeof(sim::hill::MeshVertex);
        index_bytes += marking.indices.size() * sizeof(std::uint32_t);
        vertex_count += marking.vertices.size();
        index_count += marking.indices.size();
    }
    if (vertex_count > static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max()) ||
        index_count > UINT32_MAX)
        throw std::length_error("Dynamic markings exceed draw limits");

    if (index_bytes == 0) {
        destroy_buffer(frame.markings);
        frame.marking_capacity = 0;
        frame.marking_draws.clear();
    } else {
        const VkDeviceSize required = vertex_bytes + index_bytes;
        if (frame.marking_capacity < required) {
            destroy_buffer(frame.markings);
            frame.markings = create_buffer(required, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                                           VK_BUFFER_USAGE_INDEX_BUFFER_BIT, true);
            frame.marking_capacity = required;
            const auto name = "markings.slot" + std::to_string(m_ring.slot());
            set_name(VK_OBJECT_TYPE_BUFFER, reinterpret_cast<uint64_t>(frame.markings.handle), name.c_str());
        }
        frame.marking_draws.clear();
        VkDeviceSize vertex_offset = 0;
        VkDeviceSize index_offset = vertex_bytes;
        std::uint32_t first_vertex = 0;
        std::uint32_t first_index = 0;
        for (std::size_t i = 0; i < m_scene.markings.size(); ++i) {
            const auto& marking = m_scene.markings[i];
            if (marking.indices.empty()) continue;
            const VkDeviceSize vertices_size = marking.vertices.size() * sizeof(sim::hill::MeshVertex);
            const VkDeviceSize indices_size = marking.indices.size() * sizeof(std::uint32_t);
            if (frame.marking_revision < m_marking_layout_revision ||
                frame.marking_revision < m_strip_revisions[i]) {
                check(vmaCopyMemoryToAllocation(m_allocator, marking.vertices.data(), frame.markings.memory,
                                                vertex_offset, vertices_size), "update marking vertices");
                check(vmaCopyMemoryToAllocation(m_allocator, marking.indices.data(), frame.markings.memory,
                                                index_offset, indices_size), "update marking indices");
                ++m_marking_uploads;
            }
            frame.marking_draws.push_back({first_index, static_cast<std::uint32_t>(marking.indices.size()),
                                           static_cast<std::int32_t>(first_vertex)});
            vertex_offset += vertices_size;
            index_offset += indices_size;
            first_vertex += static_cast<std::uint32_t>(marking.vertices.size());
            first_index += static_cast<std::uint32_t>(marking.indices.size());
        }
        frame.marking_index_offset = vertex_bytes;
    }
    frame.marking_revision = m_marking_revision;
}

} // namespace ski::render
