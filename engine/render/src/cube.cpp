#include "ski_render/renderer.hpp"
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <array>
#include <stdexcept>
#include <string>

namespace ski::render {
namespace {
void check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + " failed: " + std::to_string(result));
}
}

Renderer::Buffer Renderer::create_buffer(VkDeviceSize size, VkBufferUsageFlags usage, bool host) {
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

void Renderer::create_cube_resources() {
    VmaAllocatorCreateInfo allocator{};
    allocator.instance = m_instance;
    allocator.device = m_device;
    allocator.physicalDevice = m_gpu;
    allocator.vulkanApiVersion = VK_API_VERSION_1_3;
    check(vmaCreateAllocator(&allocator, &m_allocator), "vmaCreateAllocator");

    constexpr float vertices[][3] = {
        {-1,-1,-1}, {1,-1,-1}, {1,1,-1}, {-1,1,-1},
        {-1,-1, 1}, {1,-1, 1}, {1,1, 1}, {-1,1, 1}
    };
    constexpr uint16_t indices[] = {
        0,2,1, 0,3,2, 4,5,6, 4,6,7, 0,1,5, 0,5,4,
        3,7,6, 3,6,2, 0,4,7, 0,7,3, 1,2,6, 1,6,5
    };
    static_assert(std::size(indices) == k_index_count);
    m_vertices = create_buffer(sizeof(vertices), VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                               VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, false);
    m_indices = create_buffer(sizeof(indices), VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                              VK_BUFFER_USAGE_INDEX_BUFFER_BIT, false);
    Buffer staging = create_buffer(sizeof(vertices) + sizeof(indices), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    try {
        check(vmaCopyMemoryToAllocation(m_allocator, vertices, staging.memory, 0, sizeof(vertices)), "stage vertices");
        check(vmaCopyMemoryToAllocation(m_allocator, indices, staging.memory, sizeof(vertices), sizeof(indices)), "stage indices");
        auto cmd = m_frames.front().command_buffer;
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(cmd, &begin), "begin mesh upload");
        VkBufferCopy vertex_copy{0, 0, sizeof(vertices)};
        VkBufferCopy index_copy{sizeof(vertices), 0, sizeof(indices)};
        vkCmdCopyBuffer(cmd, staging.handle, m_vertices.handle, 1, &vertex_copy);
        vkCmdCopyBuffer(cmd, staging.handle, m_indices.handle, 1, &index_copy);
        VkMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                             0, 1, &barrier, 0, nullptr, 0, nullptr);
        check(vkEndCommandBuffer(cmd), "end mesh upload");
        VkSubmitInfo submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        check(vkQueueSubmit(m_graphics_queue, 1, &submit, VK_NULL_HANDLE), "submit mesh upload");
        check(vkQueueWaitIdle(m_graphics_queue), "wait for mesh upload");
    } catch (...) {
        vmaDestroyBuffer(m_allocator, staging.handle, staging.memory);
        throw;
    }
    vmaDestroyBuffer(m_allocator, staging.handle, staging.memory);

    VkDescriptorSetLayoutBinding binding{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                                         VK_SHADER_STAGE_VERTEX_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout.bindingCount = 1;
    layout.pBindings = &binding;
    check(vkCreateDescriptorSetLayout(m_device, &layout, nullptr, &m_set_layout), "create cube set layout");

    VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, k_frames_in_flight};
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = k_frames_in_flight;
    pool.poolSizeCount = 1;
    pool.pPoolSizes = &size;
    check(vkCreateDescriptorPool(m_device, &pool, nullptr, &m_descriptor_pool), "create cube descriptor pool");
    for (auto& frame : m_frames) {
        frame.uniform = create_buffer(sizeof(glm::mat4), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        VkDescriptorSetAllocateInfo set{};
        set.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        set.descriptorPool = m_descriptor_pool;
        set.descriptorSetCount = 1;
        set.pSetLayouts = &m_set_layout;
        check(vkAllocateDescriptorSets(m_device, &set, &frame.descriptor), "allocate cube descriptor");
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
    auto extent = m_swapchain->extent();
    VkImageCreateInfo image{};
    image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = k_depth_format;
    image.extent = {extent.width, extent.height, 1};
    image.mipLevels = image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    check(vmaCreateImage(m_allocator, &image, &alloc, &m_depth, &m_depth_memory, nullptr), "create depth image");
    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = m_depth;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = image.format;
    view.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    check(vkCreateImageView(m_device, &view, nullptr, &m_depth_view), "create depth view");
}

void Renderer::destroy_depth() noexcept {
    vkDestroyImageView(m_device, m_depth_view, nullptr);
    vmaDestroyImage(m_allocator, m_depth, m_depth_memory);
    m_depth_view = VK_NULL_HANDLE;
    m_depth = VK_NULL_HANDLE;
    m_depth_memory = nullptr;
}

void Renderer::destroy_cube_resources() noexcept {
    if (!m_allocator) return;
    destroy_depth();
    vkDestroyDescriptorPool(m_device, m_descriptor_pool, nullptr);
    vkDestroyDescriptorSetLayout(m_device, m_set_layout, nullptr);
    for (auto& frame : m_frames)
        vmaDestroyBuffer(m_allocator, frame.uniform.handle, frame.uniform.memory);
    vmaDestroyBuffer(m_allocator, m_indices.handle, m_indices.memory);
    vmaDestroyBuffer(m_allocator, m_vertices.handle, m_vertices.memory);
    vmaDestroyAllocator(m_allocator);
}

void Renderer::update_uniform(Frame& frame) {
    const auto extent = m_swapchain->extent();
    auto projection = glm::perspectiveRH_ZO(glm::radians(60.f), float(extent.width) / float(extent.height), 0.1f, 500.f);
    projection[1][1] *= -1;
    const auto view = glm::lookAtRH(glm::vec3(0, 0, 5), glm::vec3(0), glm::vec3(0, 1, 0));
    const float seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - m_start).count();
    const auto model = glm::rotate(glm::mat4(1), seconds, glm::normalize(glm::vec3(1, 2, 0)));
    const auto mvp = projection * view * model;
    check(vmaCopyMemoryToAllocation(m_allocator, &mvp, frame.uniform.memory, 0, sizeof(mvp)), "update cube transform");
}
} // namespace ski::render
