#pragma once

#include "ski_render/frame_sync.hpp"
#include "ski_render/scene_data.hpp"
#include "ski_render/swapchain.hpp"

#include <vulkan/vulkan_core.h>

#include <vk_mem_alloc.h>
#include <glm/mat4x4.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace ski::render {

class Renderer {
public:
    static constexpr uint32_t k_frames_in_flight = 2;

    struct ClearColor {
        float r = 0.21f;
        float g = 0.33f;
        float b = 0.46f;
        float a = 1.00f;
    };

    Renderer(VkInstance instance, VkDevice device, VkPhysicalDevice gpu,
             VkQueue graphics_queue, VkQueue present_queue,
             uint32_t graphics_family, Swapchain& swapchain, SceneData scene);
    ~Renderer();

    Renderer(const Renderer&)            = delete;
    Renderer& operator=(const Renderer&) = delete;
    Renderer(Renderer&&)                 = delete;
    Renderer& operator=(Renderer&&)      = delete;

    bool draw_frame(VkExtent2D window_extent) { return draw_frame(window_extent, ClearColor{}); }
    bool draw_frame(VkExtent2D window_extent, const ClearColor& color);

    void set_athlete_pose(const AthletePose& pose) { m_scene.athlete_pose = pose; }
    void set_view(const glm::mat4& view) noexcept { m_view = view; }
    using Overlay = std::function<void(VkCommandBuffer, VkExtent2D, VkFormat, VkFormat)>;
    void set_overlay(Overlay overlay) { m_overlay = std::move(overlay); }
    void update_marking(std::size_t index, sim::hill::MeshData mesh);
    void set_instances(std::size_t batch, std::vector<Instance> instances);

    void wait_idle();
    void retire(std::function<void()> deleter);

    [[nodiscard]] uint64_t frames_rendered() const noexcept { return m_frames_rendered; }
    [[nodiscard]] uint64_t frames_skipped()  const noexcept { return m_frames_skipped; }
    [[nodiscard]] uint64_t terrain_upload_count() const noexcept { return m_terrain_uploads; }
    [[nodiscard]] uint64_t marking_upload_count() const noexcept { return m_marking_uploads; }
    [[nodiscard]] uint64_t instance_upload_count() const noexcept { return m_instance_uploads; }
    [[nodiscard]] uint32_t last_draw_calls() const noexcept { return m_last_draw_calls; }
    [[nodiscard]] uint32_t last_instance_count() const noexcept { return m_last_instance_count; }
    [[nodiscard]] std::size_t marking_count() const noexcept { return m_scene.markings.size(); }
    [[nodiscard]] std::size_t instance_batch_count() const noexcept { return m_scene.instance_batches.size(); }

private:
    struct SceneUniform {
        glm::mat4 mvp, inverse_vp, light_vp;
        glm::vec4 eye, sun;
        std::array<glm::mat4,14> bones;
        glm::vec4 athlete_cue;
    };
    struct Buffer {
        VkBuffer handle{};
        VmaAllocation memory{};
    };
    struct RenderMesh {
        Buffer vertices, indices;
        uint32_t index_count{};
    };
    struct MarkingDraw {
        uint32_t first_index{};
        uint32_t index_count{};
        int32_t vertex_offset{};
    };
    struct Frame {
        Buffer uniform{};
        Buffer markings{};
        Buffer instances{};
        VkDeviceSize marking_capacity = 0;
        VkDeviceSize marking_index_offset = 0;
        VkDeviceSize instance_capacity = 0;
        uint64_t marking_revision = 0;
        uint64_t instance_revision = 0;
        std::vector<MarkingDraw> marking_draws;
        std::vector<InstanceDraw> instance_draws;
        VkDescriptorSet descriptor{};
        VkCommandPool   command_pool    = VK_NULL_HANDLE;
        VkCommandBuffer command_buffer  = VK_NULL_HANDLE;
        VkSemaphore     image_available = VK_NULL_HANDLE;
        VkFence         in_flight       = VK_NULL_HANDLE;
    };
    struct GpuInstance {
        glm::mat4 transform;
        glm::vec4 tint;
        glm::vec4 atlas_rect;
    };

    VkInstance       m_instance       = VK_NULL_HANDLE;
    VkDevice         m_device         = VK_NULL_HANDLE;
    VkPhysicalDevice m_gpu            = VK_NULL_HANDLE;
    VkQueue          m_graphics_queue = VK_NULL_HANDLE;
    VkQueue          m_present_queue  = VK_NULL_HANDLE;
    uint32_t         m_graphics_family = 0;
    Swapchain*       m_swapchain      = nullptr;
    SceneData        m_scene;

    std::array<Frame, k_frames_in_flight> m_frames{};
    std::vector<VkSemaphore>              m_present_semaphores;
    uint64_t                              m_swapchain_generation = 0;

    VkShaderModule m_vert_module     = VK_NULL_HANDLE;
    VkShaderModule m_frag_module     = VK_NULL_HANDLE;
    VkShaderModule m_instance_vert_module = VK_NULL_HANDLE;
    VkShaderModule m_sky_vert{}, m_sky_frag{};
    VkPipeline m_sky_pipeline{};
    VkPipelineLayout m_pipeline_layout = VK_NULL_HANDLE;
    VkPipeline       m_pipeline        = VK_NULL_HANDLE;
    VkPipeline       m_marking_pipeline = VK_NULL_HANDLE;
    VkPipeline       m_instance_pipeline = VK_NULL_HANDLE;
    VkFormat         m_pipeline_format = VK_FORMAT_UNDEFINED;

    glm::mat4 m_view{1.f};
    Overlay m_overlay;
    VmaAllocator m_allocator{};
    RenderMesh m_mesh{}, m_athlete{};
    Buffer m_skin_weights{};
    VkShaderModule m_athlete_vert{}, m_athlete_shadow_vert{};
    VkPipeline m_athlete_pipeline{}, m_athlete_shadow_pipeline{};
    std::vector<RenderMesh> m_instance_meshes;
    VkDescriptorSetLayout m_set_layout{};
    VkDescriptorPool m_descriptor_pool{};
    VkImage m_shadow{};
    VkImageView m_shadow_view{};
    VmaAllocation m_shadow_memory{};
    VkSampler m_shadow_sampler{};
    VkShaderModule m_shadow_vert{}, m_shadow_instance_vert{};
    VkPipeline m_shadow_pipeline{}, m_shadow_instance_pipeline{};
    uint32_t m_shadow_size = 2048;
    VkFormat m_shadow_format = VK_FORMAT_D16_UNORM;
    void create_shadow();
    void record_shadow(VkCommandBuffer cmd, const Frame& frame) const;
    void draw_geometry(VkCommandBuffer cmd, const Frame& frame, bool shadow) const;
    VkImage m_depth{};
    VkImageView m_depth_view{};
    VmaAllocation m_depth_memory{};
    VkFormat m_depth_format = VK_FORMAT_D16_UNORM;
    VkImage m_material_atlas{};
    VkImageView m_material_atlas_view{};
    VmaAllocation m_material_atlas_memory{};
    VkSampler m_material_sampler{};

    std::vector<uint64_t> m_strip_revisions;
    uint64_t m_marking_layout_revision = 1;
    uint64_t m_marking_revision = 1;
    uint64_t m_instance_revision = 1;
    uint64_t m_terrain_uploads = 0;
    uint64_t m_marking_uploads = 0;
    uint64_t m_instance_uploads = 0;
    uint32_t m_last_draw_calls = 0;
    uint32_t m_last_instance_count = 0;

    void create_mesh_resources();
    void destroy_mesh_resources() noexcept;
    RenderMesh create_render_mesh(const sim::hill::MeshData& mesh);
    void destroy_render_mesh(RenderMesh& mesh) noexcept;
    void create_material_atlas();
    void destroy_material_atlas() noexcept;
    void rebuild_depth();
    void destroy_depth() noexcept;
    Buffer create_buffer(VkDeviceSize size, VkBufferUsageFlags usage, bool host);
    void destroy_buffer(Buffer& buffer) noexcept;
    void update_uniform(Frame& frame);
    void update_markings(Frame& frame);
    void update_instances(Frame& frame);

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
