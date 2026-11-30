#include "ski_render/renderer.hpp"
#include "hill.vert.spv.hpp"
#include "hill.frag.spv.hpp"
#include "instance.vert.spv.hpp"
#include "instance.frag.spv.hpp"

#include <array>
#include <span>
#include <stdexcept>
#include <string>

namespace ski::render {

namespace {
void check(VkResult result, const char* operation) {
    if (result != VK_SUCCESS) {
        throw std::runtime_error(std::string(operation) + " failed: " + std::to_string(result));
    }
}

VkShaderModule make_shader(VkDevice device, std::span<const uint32_t> code) {
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = code.size_bytes();
    info.pCode = code.data();
    VkShaderModule module{};
    check(vkCreateShaderModule(device, &info, nullptr, &module), "vkCreateShaderModule");
    return module;
}
} // namespace

void Renderer::create_shader_modules() {
    m_vert_module = make_shader(m_device, shaders::k_hill_vert_spv);
    m_frag_module = make_shader(m_device, shaders::k_hill_frag_spv);
    m_instance_vert_module = make_shader(m_device, shaders::k_instance_vert_spv);
    m_instance_frag_module = make_shader(m_device, shaders::k_instance_frag_spv);
}

void Renderer::destroy_shader_modules() noexcept {
    vkDestroyShaderModule(m_device, m_instance_frag_module, nullptr);
    vkDestroyShaderModule(m_device, m_instance_vert_module, nullptr);
    vkDestroyShaderModule(m_device, m_frag_module, nullptr);
    vkDestroyShaderModule(m_device, m_vert_module, nullptr);
    m_instance_frag_module = VK_NULL_HANDLE;
    m_instance_vert_module = VK_NULL_HANDLE;
    m_frag_module = VK_NULL_HANDLE;
    m_vert_module = VK_NULL_HANDLE;
}

void Renderer::create_pipeline_layout() {
    VkPipelineLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    info.setLayoutCount = 1;
    info.pSetLayouts = &m_set_layout;
    check(vkCreatePipelineLayout(m_device, &info, nullptr, &m_pipeline_layout),
          "vkCreatePipelineLayout");
}

void Renderer::destroy_pipeline_layout() noexcept {
    vkDestroyPipelineLayout(m_device, m_pipeline_layout, nullptr);
    m_pipeline_layout = VK_NULL_HANDLE;
}

void Renderer::destroy_pipeline() noexcept {
    vkDestroyPipeline(m_device, m_instance_pipeline, nullptr);
    vkDestroyPipeline(m_device, m_marking_pipeline, nullptr);
    vkDestroyPipeline(m_device, m_pipeline, nullptr);
    m_instance_pipeline = VK_NULL_HANDLE;
    m_marking_pipeline = VK_NULL_HANDLE;
    m_pipeline = VK_NULL_HANDLE;
}

void Renderer::ensure_pipeline() {
    const VkFormat format = m_swapchain->format();
    if (m_pipeline && m_marking_pipeline && m_instance_pipeline && m_pipeline_format == format) return;
    destroy_pipeline();

    using sim::hill::MeshVertex;
    const VkVertexInputBindingDescription static_binding{
        0, sizeof(MeshVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    const std::array static_attributes{
        VkVertexInputAttributeDescription{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(MeshVertex, position)},
        VkVertexInputAttributeDescription{1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(MeshVertex, normal)},
        VkVertexInputAttributeDescription{2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(MeshVertex, color)},
    };
    VkPipelineVertexInputStateCreateInfo static_vertices{};
    static_vertices.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    static_vertices.vertexBindingDescriptionCount = 1;
    static_vertices.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(static_attributes.size());
    static_vertices.pVertexBindingDescriptions = &static_binding;
    static_vertices.pVertexAttributeDescriptions = static_attributes.data();

    const std::array instance_bindings{
        static_binding,
        VkVertexInputBindingDescription{1, sizeof(GpuInstance), VK_VERTEX_INPUT_RATE_INSTANCE},
    };
    std::array<VkVertexInputAttributeDescription, 10> instance_attributes{
        VkVertexInputAttributeDescription{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(MeshVertex, position)},
        VkVertexInputAttributeDescription{1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(MeshVertex, normal)},
        VkVertexInputAttributeDescription{2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(MeshVertex, color)},
        VkVertexInputAttributeDescription{3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(MeshVertex, uv)},
    };
    for (std::uint32_t column = 0; column < 4; ++column) {
        instance_attributes[4 + column] = {
            4 + column, 1, VK_FORMAT_R32G32B32A32_SFLOAT,
            static_cast<std::uint32_t>(offsetof(GpuInstance, transform) + column * sizeof(glm::vec4))};
    }
    instance_attributes[8] = {8, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(GpuInstance, tint)};
    instance_attributes[9] = {9, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(GpuInstance, atlas_rect)};
    VkPipelineVertexInputStateCreateInfo instance_vertices{};
    instance_vertices.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    instance_vertices.vertexBindingDescriptionCount = static_cast<std::uint32_t>(instance_bindings.size());
    instance_vertices.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(instance_attributes.size());
    instance_vertices.pVertexBindingDescriptions = instance_bindings.data();
    instance_vertices.pVertexAttributeDescriptions = instance_attributes.data();

    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineMultisampleStateCreateInfo samples{};
    samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState color{};
    color.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                           VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &color;
    VkPipelineRenderingCreateInfo rendering{};
    rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    rendering.depthAttachmentFormat = m_depth_format;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &format;

    const auto create = [&](VkShaderModule vert, VkShaderModule frag,
                            const VkPipelineVertexInputStateCreateInfo& vertices,
                            bool marking, VkPipeline& pipeline) {
        const VkPipelineShaderStageCreateInfo stages[] = {
            {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
             VK_SHADER_STAGE_VERTEX_BIT, vert, "main", nullptr},
            {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
             VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main", nullptr},
        };
        VkPipelineDepthStencilStateCreateInfo depth{};
        depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depth.depthTestEnable = VK_TRUE;
        depth.depthWriteEnable = marking ? VK_FALSE : VK_TRUE;
        depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        VkPipelineRasterizationStateCreateInfo raster{};
        raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = VK_CULL_MODE_NONE;
        raster.lineWidth = 1.0f;
        raster.depthBiasEnable = marking ? VK_TRUE : VK_FALSE;
        raster.depthBiasClamp = 0.0f;
        const std::array static_states{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        const std::array marking_states{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                                        VK_DYNAMIC_STATE_DEPTH_BIAS};
        VkPipelineDynamicStateCreateInfo dynamic{};
        dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dynamic.dynamicStateCount = marking ? static_cast<std::uint32_t>(marking_states.size())
                                            : static_cast<std::uint32_t>(static_states.size());
        dynamic.pDynamicStates = marking ? marking_states.data() : static_states.data();
        VkGraphicsPipelineCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        info.pNext = &rendering;
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &vertices;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &samples;
        info.pDepthStencilState = &depth;
        info.pColorBlendState = &blend;
        info.pDynamicState = &dynamic;
        info.layout = m_pipeline_layout;
        check(vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline),
              "vkCreateGraphicsPipelines");
    };

    create(m_vert_module, m_frag_module, static_vertices, false, m_pipeline);
    create(m_vert_module, m_frag_module, static_vertices, true, m_marking_pipeline);
    create(m_instance_vert_module, m_instance_frag_module, instance_vertices, false, m_instance_pipeline);
    m_pipeline_format = format;
}

} // namespace ski::render
