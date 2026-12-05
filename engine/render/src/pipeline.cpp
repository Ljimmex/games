#include "ski_render/renderer.hpp"
#include "hill.vert.spv.hpp"
#include "hill.frag.spv.hpp"
#include "instance.vert.spv.hpp"
#include "shadow.vert.spv.hpp"
#include "shadow_instance.vert.spv.hpp"
#include "athlete.vert.spv.hpp"
#include "athlete_shadow.vert.spv.hpp"
#include "sky.vert.spv.hpp"
#include "sky.frag.spv.hpp"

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
    m_shadow_vert = make_shader(m_device, shaders::k_shadow_vert_spv);
    m_shadow_instance_vert = make_shader(m_device, shaders::k_shadow_instance_vert_spv);
    m_athlete_vert = make_shader(m_device,shaders::k_athlete_vert_spv);
    m_athlete_shadow_vert = make_shader(m_device,shaders::k_athlete_shadow_vert_spv);
    m_sky_vert = make_shader(m_device, shaders::k_sky_vert_spv);
    m_sky_frag = make_shader(m_device, shaders::k_sky_frag_spv);
}

void Renderer::destroy_shader_modules() noexcept {
    vkDestroyShaderModule(m_device,m_athlete_vert,nullptr);
    vkDestroyShaderModule(m_device,m_athlete_shadow_vert,nullptr);
    vkDestroyShaderModule(m_device,m_shadow_vert,nullptr);
    vkDestroyShaderModule(m_device,m_shadow_instance_vert,nullptr);
    vkDestroyShaderModule(m_device, m_sky_frag, nullptr);
    vkDestroyShaderModule(m_device, m_sky_vert, nullptr);
    vkDestroyShaderModule(m_device, m_instance_vert_module, nullptr);
    vkDestroyShaderModule(m_device, m_frag_module, nullptr);
    vkDestroyShaderModule(m_device, m_vert_module, nullptr);
    m_sky_frag = m_sky_vert = VK_NULL_HANDLE;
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
    vkDestroyPipeline(m_device,m_athlete_pipeline,nullptr);
    vkDestroyPipeline(m_device,m_athlete_shadow_pipeline,nullptr);
    m_athlete_pipeline = m_athlete_shadow_pipeline = VK_NULL_HANDLE;
    vkDestroyPipeline(m_device,m_shadow_pipeline,nullptr);
    vkDestroyPipeline(m_device,m_shadow_instance_pipeline,nullptr);
    m_shadow_pipeline = m_shadow_instance_pipeline = VK_NULL_HANDLE;
    vkDestroyPipeline(m_device, m_sky_pipeline, nullptr);
    m_sky_pipeline = VK_NULL_HANDLE;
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
        VkVertexInputAttributeDescription{3, 0, VK_FORMAT_R32_SFLOAT, offsetof(MeshVertex, packed_snow)},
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
    std::array<VkVertexInputAttributeDescription, 8> instance_attributes{
        VkVertexInputAttributeDescription{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(MeshVertex, position)},
        VkVertexInputAttributeDescription{1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(MeshVertex, normal)},
        VkVertexInputAttributeDescription{2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(MeshVertex, color)},

    };
    for (std::uint32_t column = 0; column < 4; ++column) {
        instance_attributes[3 + column] = {
            4 + column, 1, VK_FORMAT_R32G32B32A32_SFLOAT,
            static_cast<std::uint32_t>(offsetof(GpuInstance, transform) + column * sizeof(glm::vec4))};
    }
    instance_attributes[7] = {8, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(GpuInstance, tint)};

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
        const bool shadow = frag == VK_NULL_HANDLE;
        raster.depthBiasEnable = marking || shadow;
        raster.depthBiasConstantFactor = shadow ? 1.25f : 0.f;
        raster.depthBiasSlopeFactor = shadow ? 1.6f : 0.f;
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
        auto pass = rendering;
        auto pass_blend = blend;
        if (shadow) {
            pass.depthAttachmentFormat = m_shadow_format;
            pass.colorAttachmentCount = pass_blend.attachmentCount = 0;
        }
        info.pNext = &pass;
        info.stageCount = shadow ? 1u : 2u;
        info.pStages = stages;
        info.pVertexInputState = &vertices;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &samples;
        info.pDepthStencilState = &depth;
        info.pColorBlendState = &pass_blend;
        info.pDynamicState = &dynamic;
        info.layout = m_pipeline_layout;
        check(vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline),
              "vkCreateGraphicsPipelines");
    };

    create(m_vert_module, m_frag_module, static_vertices, false, m_pipeline);
    create(m_vert_module, m_frag_module, static_vertices, true, m_marking_pipeline);
    create(m_instance_vert_module, m_frag_module, instance_vertices, false, m_instance_pipeline);
    VkPipelineVertexInputStateCreateInfo empty{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    create(m_sky_vert, m_sky_frag, empty, false, m_sky_pipeline);
    auto shadow_static = static_vertices;
    shadow_static.vertexAttributeDescriptionCount = 1;
    auto shadow_instanced = instance_vertices;
    std::array<VkVertexInputAttributeDescription,5> shadow_attributes{
        instance_attributes[0],instance_attributes[3],instance_attributes[4],
        instance_attributes[5],instance_attributes[6]};
    shadow_instanced.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(shadow_attributes.size());
    shadow_instanced.pVertexAttributeDescriptions = shadow_attributes.data();
    create(m_shadow_vert,VK_NULL_HANDLE,shadow_static,false,m_shadow_pipeline);
    create(m_shadow_instance_vert,VK_NULL_HANDLE,shadow_instanced,false,m_shadow_instance_pipeline);
    if (m_athlete.index_count) {
        const std::array bindings{static_binding, VkVertexInputBindingDescription{1,sizeof(SkinInfluence),VK_VERTEX_INPUT_RATE_VERTEX}};
        const VkVertexInputAttributeDescription joints{4,1,VK_FORMAT_R16G16B16A16_UINT,offsetof(SkinInfluence,joints)};
        const VkVertexInputAttributeDescription weights{5,1,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(SkinInfluence,weights)};
        const std::array visible{static_attributes[0], static_attributes[1], static_attributes[2], joints, weights};
        const std::array caster{static_attributes[0], joints, weights};
        auto skin = static_vertices;
        skin.vertexBindingDescriptionCount = static_cast<std::uint32_t>(bindings.size());
        skin.pVertexBindingDescriptions = bindings.data();
        skin.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(visible.size());
        skin.pVertexAttributeDescriptions = visible.data();
        create(m_athlete_vert,m_frag_module,skin,false,m_athlete_pipeline);
        skin.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(caster.size());
        skin.pVertexAttributeDescriptions = caster.data();
        create(m_athlete_shadow_vert,VK_NULL_HANDLE,skin,false,m_athlete_shadow_pipeline);
    }
    m_pipeline_format = format;
}

} // namespace ski::render
