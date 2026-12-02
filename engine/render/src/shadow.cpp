#include "ski_render/renderer.hpp"
#include <stdexcept>

namespace ski::render {
void Renderer::create_shadow() {
    const auto required=VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    bool available=false;
    for (auto format : {VK_FORMAT_D16_UNORM,VK_FORMAT_D32_SFLOAT}) {
        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(m_gpu,format,&props);
        if ((props.optimalTilingFeatures & required)==required) {
            m_shadow_format=format;
            available=true;
            break;
        }
    }
    if (!available) throw std::runtime_error("No sampleable shadow depth format");
    VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    image.imageType=VK_IMAGE_TYPE_2D;
    image.format=m_shadow_format;
    image.extent={m_shadow_size,m_shadow_size,1};
    image.arrayLayers=image.mipLevels=1;
    image.samples=VK_SAMPLE_COUNT_1_BIT;
    image.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    VmaAllocationCreateInfo alloc{};
    alloc.usage=VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if(vmaCreateImage(m_allocator,&image,&alloc,&m_shadow,&m_shadow_memory,nullptr)!=VK_SUCCESS)
        throw std::runtime_error("Cannot allocate shadow map");
    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image=m_shadow;
    view.viewType=VK_IMAGE_VIEW_TYPE_2D;
    view.format=image.format;
    view.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1};
    if(vkCreateImageView(m_device,&view,nullptr,&m_shadow_view)!=VK_SUCCESS)
        throw std::runtime_error("Cannot create shadow view");
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.compareEnable=VK_TRUE;
    sampler.compareOp=VK_COMPARE_OP_LESS_OR_EQUAL;
    sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if(vkCreateSampler(m_device,&sampler,nullptr,&m_shadow_sampler)!=VK_SUCCESS)
        throw std::runtime_error("Cannot create shadow sampler");
}

void Renderer::record_shadow(VkCommandBuffer cmd,const Frame& frame) const {
    // All submissions share the graphics queue. Retire the preceding fragment reads
    // before discarding the old contents, then publish the new depth writes.
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    const auto tests=VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    b.srcStageMask=VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    b.srcAccessMask=VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    b.dstStageMask=tests;
    b.dstAccessMask=VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    b.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    b.image=m_shadow;
    b.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1};
    VkDependencyInfo sync{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    sync.imageMemoryBarrierCount=1;
    sync.pImageMemoryBarriers=&b;
    vkCmdPipelineBarrier2(cmd,&sync);
    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView=m_shadow_view;
    depth.imageLayout=b.newLayout;
    depth.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    depth.clearValue.depthStencil.depth=1.f;
    VkRenderingInfo pass{VK_STRUCTURE_TYPE_RENDERING_INFO};
    pass.pDepthAttachment=&depth;
    pass.layerCount=1;
    pass.renderArea.extent={m_shadow_size,m_shadow_size};
    vkCmdBeginRendering(cmd,&pass);
    const VkViewport vp{0,0,float(m_shadow_size),float(m_shadow_size),0,1};
    vkCmdSetViewport(cmd,0,1,&vp);
    vkCmdSetScissor(cmd,0,1,&pass.renderArea);
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,m_pipeline_layout,0,1,&frame.descriptor,0,nullptr);
    draw_geometry(cmd,frame,true);
    vkCmdEndRendering(cmd);
    b.srcStageMask=tests;
    b.srcAccessMask=VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    b.dstStageMask=VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    b.dstAccessMask=VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    b.oldLayout=b.newLayout;
    b.newLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    vkCmdPipelineBarrier2(cmd,&sync);
}
} // namespace ski::render
