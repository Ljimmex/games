#include "ski_render/renderer.hpp"

#include <glm/ext/matrix_clip_space.hpp>

#include "surface_detail.hpp"
#include <glm/ext/matrix_transform.hpp>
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

void Renderer::create_material_atlas() {
    const SurfaceDetail texture;
    const auto& pixels = texture.pixels;
    VkImageCreateInfo image{};
    image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = VK_FORMAT_R8G8B8A8_UNORM;
    image.extent = {texture.size, texture.size, 1};
    image.mipLevels = texture.levels;
    image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.tiling = VK_IMAGE_TILING_OPTIMAL;
    image.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    image.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo allocation{};
    allocation.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    check(vmaCreateImage(m_allocator, &image, &allocation, &m_material_atlas,
                         &m_material_atlas_memory, nullptr), "create material atlas");

    Buffer staging = create_buffer(pixels.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    try {
        check(vmaCopyMemoryToAllocation(m_allocator, pixels.data(), staging.memory, 0, pixels.size()),
              "stage material atlas");
        const auto cmd = m_frames.front().command_buffer;
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkResetCommandPool(m_device, m_frames.front().command_pool, 0), "reset upload pool");
        check(vkBeginCommandBuffer(cmd, &begin), "begin atlas upload");

        VkImageMemoryBarrier to_transfer{};
        to_transfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        to_transfer.srcAccessMask = 0;
        to_transfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        to_transfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        to_transfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        to_transfer.srcQueueFamilyIndex = to_transfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        to_transfer.image = m_material_atlas;
        to_transfer.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, texture.levels, 0, 1};
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &to_transfer);
        std::array<VkBufferImageCopy, SurfaceDetail::levels> copies{};
        for (unsigned mip = 0; mip < copies.size(); ++mip) {
            copies[mip].bufferOffset = texture.offsets[mip];
            copies[mip].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, mip, 0, 1};
            copies[mip].imageExtent = {texture.size >> mip, texture.size >> mip, 1};
        }
        vkCmdCopyBufferToImage(cmd, staging.handle, m_material_atlas, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               static_cast<uint32_t>(copies.size()), copies.data());
        VkImageMemoryBarrier to_sample = to_transfer;
        to_sample.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        to_sample.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        to_sample.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        to_sample.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &to_sample);
        check(vkEndCommandBuffer(cmd), "end atlas upload");
        VkSubmitInfo submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        check(vkQueueSubmit(m_graphics_queue, 1, &submit, VK_NULL_HANDLE), "submit atlas upload");
        check(vkQueueWaitIdle(m_graphics_queue), "wait for atlas upload");
    } catch (...) {
        destroy_buffer(staging);
        throw;
    }
    destroy_buffer(staging);

    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = m_material_atlas;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = image.format;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, texture.levels, 0, 1};
    check(vkCreateImageView(m_device, &view, nullptr, &m_material_atlas_view),
          "create material atlas view");

    VkSamplerCreateInfo sampler{};
    sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.maxLod = float(texture.levels - 1);
    VkPhysicalDeviceFeatures supported{};
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceFeatures(m_gpu, &supported);
    vkGetPhysicalDeviceProperties(m_gpu, &props);
    sampler.anisotropyEnable = supported.samplerAnisotropy;
    sampler.maxAnisotropy = std::min(8.f, props.limits.maxSamplerAnisotropy);
    check(vkCreateSampler(m_device, &sampler, nullptr, &m_material_sampler),
          "create material sampler");
}

void Renderer::destroy_material_atlas() noexcept {
    if (m_material_sampler != VK_NULL_HANDLE) vkDestroySampler(m_device, m_material_sampler, nullptr);
    if (m_material_atlas_view != VK_NULL_HANDLE)
        vkDestroyImageView(m_device, m_material_atlas_view, nullptr);
    if (m_material_atlas != VK_NULL_HANDLE)
        vmaDestroyImage(m_allocator, m_material_atlas, m_material_atlas_memory);
    m_material_sampler = VK_NULL_HANDLE;
    m_material_atlas_view = VK_NULL_HANDLE;
    m_material_atlas = VK_NULL_HANDLE;
    m_material_atlas_memory = nullptr;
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

    m_athlete = create_render_mesh(m_scene.athlete);
    if (m_athlete.index_count) {
        if (m_scene.skin.size() != m_scene.athlete.vertices.size())
            throw std::invalid_argument("Missing skin weights for athlete");
        const auto bytes = m_scene.skin.size() * sizeof(SkinInfluence);
        m_skin_weights = create_buffer(bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
        check(vmaCopyMemoryToAllocation(m_allocator,m_scene.skin.data(),m_skin_weights.memory,0,bytes),
              "upload athlete skin");
    }
    m_mesh = create_render_mesh(m_scene.terrain);
    if (m_mesh.index_count > 0) {
        ++m_terrain_uploads;
        set_name(VK_OBJECT_TYPE_BUFFER, reinterpret_cast<uint64_t>(m_mesh.vertices.handle), "terrain.vertices");
        set_name(VK_OBJECT_TYPE_BUFFER, reinterpret_cast<uint64_t>(m_mesh.indices.handle), "terrain.indices");
    }
    m_instance_meshes.reserve(m_scene.instance_batches.size());
    for (const auto& batch : m_scene.instance_batches)
        m_instance_meshes.push_back(create_render_mesh(batch.mesh));
    create_material_atlas();

    create_shadow();
    const std::array<VkDescriptorSetLayoutBinding, 3> bindings{
        VkDescriptorSetLayoutBinding{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                                     VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        VkDescriptorSetLayoutBinding{1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                                     VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        VkDescriptorSetLayoutBinding{2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    };
    VkDescriptorSetLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout.bindingCount = static_cast<std::uint32_t>(bindings.size());
    layout.pBindings = bindings.data();
    check(vkCreateDescriptorSetLayout(m_device, &layout, nullptr, &m_set_layout),
          "create mesh set layout");

    const std::array<VkDescriptorPoolSize, 2> sizes{
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, k_frames_in_flight},
        VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2*k_frames_in_flight},
    };
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = k_frames_in_flight;
    pool.poolSizeCount = static_cast<std::uint32_t>(sizes.size());
    pool.pPoolSizes = sizes.data();
    check(vkCreateDescriptorPool(m_device, &pool, nullptr, &m_descriptor_pool),
          "create mesh descriptor pool");
    for (auto& frame : m_frames) {
        frame.uniform = create_buffer(sizeof(SceneUniform), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        VkDescriptorSetAllocateInfo set{};
        set.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        set.descriptorPool = m_descriptor_pool;
        set.descriptorSetCount = 1;
        set.pSetLayouts = &m_set_layout;
        check(vkAllocateDescriptorSets(m_device, &set, &frame.descriptor), "allocate mesh descriptor");
        const VkDescriptorBufferInfo buffer{frame.uniform.handle, 0, sizeof(SceneUniform)};
        const VkDescriptorImageInfo atlas{m_material_sampler, m_material_atlas_view,
                                         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet uniform_write{};
        uniform_write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        uniform_write.dstSet = frame.descriptor;
        uniform_write.dstBinding = 0;
        uniform_write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        uniform_write.descriptorCount = 1;
        uniform_write.pBufferInfo = &buffer;
        VkWriteDescriptorSet atlas_write = uniform_write;
        atlas_write.dstBinding = 1;
        atlas_write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        atlas_write.pBufferInfo = nullptr;
        atlas_write.pImageInfo = &atlas;
        const VkDescriptorImageInfo shadow{m_shadow_sampler,m_shadow_view,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        auto shadow_write=atlas_write;
        shadow_write.dstBinding=2;
        shadow_write.pImageInfo=&shadow;
        const std::array writes{uniform_write, atlas_write,shadow_write};
        vkUpdateDescriptorSets(m_device, static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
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
    vkDestroySampler(m_device,m_shadow_sampler,nullptr);
    vkDestroyImageView(m_device,m_shadow_view,nullptr);
    if (m_shadow) vmaDestroyImage(m_allocator,m_shadow,m_shadow_memory);
    destroy_material_atlas();
    for (auto& frame : m_frames) {
        destroy_buffer(frame.instances);
        destroy_buffer(frame.markings);
        destroy_buffer(frame.uniform);
    }
    for (auto& mesh : m_instance_meshes) destroy_render_mesh(mesh);
    m_instance_meshes.clear();
    destroy_buffer(m_skin_weights);
    destroy_render_mesh(m_athlete);
    destroy_render_mesh(m_mesh);
    VmaTotalStatistics stats{};
    vmaCalculateStatistics(m_allocator, &stats);
    std::cout << "[VMA] live allocations at shutdown=" << stats.total.statistics.allocationCount << '\n';
    vmaDestroyAllocator(m_allocator);
    m_allocator = nullptr;
}

void Renderer::update_uniform(Frame& frame) {
    const auto extent = m_swapchain->extent();
    auto projection = glm::perspectiveRH_ZO(glm::radians(48.f),
        float(extent.width) / float(extent.height), 0.12f, 3200.f);
    projection[1][1] *= -1;
    SceneUniform u{};
    u.bones = m_scene.athlete_pose.bones;
    u.athlete_cue.x = float(m_scene.athlete_pose.takeoff_cue);
    u.mvp = projection * m_view;
    u.inverse_vp = glm::inverse(u.mvp);
    u.eye = glm::inverse(m_view)[3];
    u.sun = glm::vec4(glm::normalize(glm::vec3(-.62f,.72f,.33f)), 0.f);
    const float radius=std::clamp(std::abs(u.eye.z)*1.3f+24.f,36.f,220.f);
    auto focus=glm::vec3(u.eye)-glm::vec3(glm::inverse(m_view)[2])*std::min(radius*.45f,std::abs(u.eye.z));
    auto light=glm::lookAtRH(glm::vec3(u.sun)*450.f,glm::vec3(0),glm::vec3(0,1,0));
    const auto centre=glm::vec3(light*glm::vec4(focus,1));
    float spacing=2.f*radius/m_shadow_size;
    auto snapped=glm::round(glm::vec2(centre)/spacing)*spacing;
    u.light_vp=glm::orthoRH_ZO(snapped.x-radius,snapped.x+radius,snapped.y-radius,snapped.y+radius,
                               -centre.z-360.f,-centre.z+360.f)*light;
    check(vmaCopyMemoryToAllocation(m_allocator, &u, frame.uniform.memory, 0, sizeof(u)),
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

void Renderer::update_instances(Frame& frame) {
    if (frame.instance_revision == m_instance_revision) return;

    auto draws = plan_instance_draws(m_scene);
    std::vector<GpuInstance> gpu_instances;
    for (const auto& draw : draws) {
        const auto& batch = m_scene.instance_batches[draw.batch];
        if (gpu_instances.size() != draw.first_instance)
            throw std::logic_error("Instance draw plan is not contiguous");
        for (const auto& instance : batch.instances) {
            if (instance.material != draw.material) continue;
            const auto& material = m_scene.materials[instance.material];
            gpu_instances.push_back({instance.transform, material.tint, material.atlas_rect});
        }
    }

    if (gpu_instances.empty()) {
        destroy_buffer(frame.instances);
        frame.instance_capacity = 0;
    } else {
        const VkDeviceSize bytes = gpu_instances.size() * sizeof(GpuInstance);
        if (frame.instance_capacity < bytes) {
            destroy_buffer(frame.instances);
            frame.instances = create_buffer(bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
            frame.instance_capacity = bytes;
            const auto name = "instances.slot" + std::to_string(m_ring.slot());
            set_name(VK_OBJECT_TYPE_BUFFER, reinterpret_cast<uint64_t>(frame.instances.handle), name.c_str());
        }
        check(vmaCopyMemoryToAllocation(m_allocator, gpu_instances.data(), frame.instances.memory,
                                        0, bytes), "update instance buffer");
    }
    frame.instance_draws = std::move(draws);
    frame.instance_revision = m_instance_revision;
    ++m_instance_uploads;
}

} // namespace ski::render
