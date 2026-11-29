#pragma once

#include "ski_render/frame_sync.hpp"
#include "ski_render/swapchain.hpp"

#include <vulkan/vulkan_core.h>

#include <vk_mem_alloc.h>
#include <glm/mat4x4.hpp>
#include "ski_sim/hill/mesh_data.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace ski::render {

/// Draws an indexed, depth-tested hill with two frames in flight.
class Renderer {
public:
    static constexpr uint32_t k_frames_in_flight = 2;

    struct ClearColor {
        float r = 0.05f;
        float g = 0.07f;
        float b = 0.12f;
        float a = 1.00f;
    };

    /// All handles are non-owning except the swapchain reference, which must
    /// outlive the renderer.
    Renderer(VkInstance instance, VkDevice device, VkPhysicalDevice gpu,
             VkQueue graphics_queue, VkQueue present_queue,
             uint32_t graphics_family, Swapchain& swapchain, const sim::hill::MeshData& mesh);
    ~Renderer();

    Renderer(const Renderer&)            = delete;
    Renderer& operator=(const Renderer&) = delete;
    Renderer(Renderer&&)                 = delete;
    Renderer& operator=(Renderer&&)      = delete;

    /// Acquires an image, clears it, submits and presents.
    /// Rebuilds the swapchain on resize / OUT_OF_DATE / SUBOPTIMAL.
    /// @return false when the frame was skipped (suspended swapchain or resize).
    bool draw_frame(VkExtent2D window_extent) { return draw_frame(window_extent, ClearColor{}); }
    bool draw_frame(VkExtent2D window_extent, const ClearColor& color);

    void set_view(const glm::mat4& view) noexcept { m_view = view; }

    /// Waits for all submitted work and drains the retire queue.
    void wait_idle();

    /// Destroys `deleter`'s resource after the current frame slot completed.
    void retire(std::function<void()> deleter);

    [[nodiscard]] uint64_t frames_rendered() const noexcept { return m_frames_rendered; }
    [[nodiscard]] uint64_t frames_skipped()  const noexcept { return m_frames_skipped; }

private:
    struct Buffer {
        VkBuffer handle{};
        VmaAllocation memory{};
    };
    struct Frame {
        Buffer uniform{};
        VkDescriptorSet descriptor{};
        VkCommandPool   command_pool    = VK_NULL_HANDLE;
        VkCommandBuffer command_buffer  = VK_NULL_HANDLE;
        VkSemaphore     image_available = VK_NULL_HANDLE;
        VkFence         in_flight       = VK_NULL_HANDLE;
    };

    VkInstance       m_instance       = VK_NULL_HANDLE;
    VkDevice         m_device         = VK_NULL_HANDLE;
    VkPhysicalDevice m_gpu            = VK_NULL_HANDLE;
    VkQueue          m_graphics_queue = VK_NULL_HANDLE;
    VkQueue          m_present_queue  = VK_NULL_HANDLE;
    uint32_t         m_graphics_family = 0;
    Swapchain*       m_swapchain      = nullptr;

    std::array<Frame, k_frames_in_flight> m_frames{};
    std::vector<VkSemaphore>              m_present_semaphores;
    uint64_t                              m_swapchain_generation = 0;

    VkShaderModule m_vert_module     = VK_NULL_HANDLE;
    VkShaderModule m_frag_module     = VK_NULL_HANDLE;
    VkPipelineLayout m_pipeline_layout = VK_NULL_HANDLE;
    VkPipeline       m_pipeline        = VK_NULL_HANDLE;
    VkFormat         m_pipeline_format = VK_FORMAT_UNDEFINED;

    glm::mat4 m_view{1.f};
    VmaAllocator m_allocator{};
    struct RenderMesh {
        Buffer vertices, indices;
        std::array<sim::hill::IndexRange, 4> surfaces{};
    };
    RenderMesh m_mesh{};
    VkDescriptorSetLayout m_set_layout{};
    VkDescriptorPool m_descriptor_pool{};
    VkImage m_depth{};
    VkImageView m_depth_view{};
    VmaAllocation m_depth_memory{};
    static constexpr VkFormat k_depth_format = VK_FORMAT_D16_UNORM;
    void create_mesh_resources(const sim::hill::MeshData& mesh);
    void destroy_mesh_resources() noexcept;
    void rebuild_depth();
    void destroy_depth() noexcept;
    Buffer create_buffer(VkDeviceSize size, VkBufferUsageFlags usage, bool host);
    void update_uniform(Frame& frame);

    FrameRing   m_ring{k_frames_in_flight};
    RetireQueue m_retire{k_frames_in_flight};

    PFN_vkSetDebugUtilsObjectNameEXT m_set_name = nullptr;

    uint64_t m_frames_rendered = 0;
    uint64_t m_frames_skipped  = 0;

    void create_frames();
    void destroy_frames() noexcept;
    void ensure_present_semaphores();
    void destroy_present_semaphores() noexcept;
    bool recreate_swapchain(VkExtent2D window_extent);
    void record_frame(VkCommandBuffer cmd, uint32_t image_index, const ClearColor& color) const;
    void set_name(VkObjectType type, uint64_t handle, const char* name) const noexcept;

    void create_shader_modules();
    void destroy_shader_modules() noexcept;
    void create_pipeline_layout();
    void ensure_pipeline();
    void destroy_pipeline() noexcept;
    void destroy_pipeline_layout() noexcept;
};

} // namespace ski::render
