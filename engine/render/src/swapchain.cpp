#include "ski_render/swapchain.hpp"

#include "ski_render/log.hpp"

#include <stdexcept>
#include <string>
#include <utility>

namespace ski::render {

namespace {

const char* format_name(VkFormat format) noexcept {
    switch (format) {
    case VK_FORMAT_B8G8R8A8_SRGB:   return "B8G8R8A8_SRGB";
    case VK_FORMAT_B8G8R8A8_UNORM:  return "B8G8R8A8_UNORM";
    case VK_FORMAT_R8G8B8A8_SRGB:   return "R8G8B8A8_SRGB";
    case VK_FORMAT_R8G8B8A8_UNORM:  return "R8G8B8A8_UNORM";
    case VK_FORMAT_A2B10G10R10_UNORM_PACK32: return "A2B10G10R10_UNORM_PACK32";
    default:                        return "other";
    }
}

const char* present_mode_name(VkPresentModeKHR mode) noexcept {
    switch (mode) {
    case VK_PRESENT_MODE_FIFO_KHR:      return "FIFO";
    case VK_PRESENT_MODE_FIFO_RELAXED_KHR: return "FIFO_RELAXED";
    case VK_PRESENT_MODE_MAILBOX_KHR:   return "MAILBOX";
    case VK_PRESENT_MODE_IMMEDIATE_KHR: return "IMMEDIATE";
    default:                            return "other";
    }
}

} // namespace

Swapchain::Swapchain(VkDevice device, VkPhysicalDevice gpu, VkSurfaceKHR surface,
                     VkExtent2D preferred_extent,
                     std::vector<uint32_t> sharing_families)
    : m_device(device), m_gpu(gpu), m_surface(surface),
      m_preferred_extent(preferred_extent),
      m_sharing_families(std::move(sharing_families)) {}

Swapchain::~Swapchain() {
    destroy();
}

SurfaceSupport Swapchain::query_surface() const {
    SurfaceSupport support{};

    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(m_gpu, m_surface, &support.caps);

    uint32_t count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(m_gpu, m_surface, &count, nullptr);
    if (count > 0) {
        support.formats.resize(count);
        vkGetPhysicalDeviceSurfaceFormatsKHR(m_gpu, m_surface, &count, support.formats.data());
        support.formats.resize(count);
    }

    count = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(m_gpu, m_surface, &count, nullptr);
    if (count > 0) {
        support.present_modes.resize(count);
        vkGetPhysicalDeviceSurfacePresentModesKHR(m_gpu, m_surface, &count,
                                                 support.present_modes.data());
        support.present_modes.resize(count);
    }

    return support;
}

void Swapchain::destroy_views() noexcept {
    for (const VkImageView view : m_views) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(m_device, view, nullptr);
        }
    }
    m_views.clear();
    m_images.clear();
}

void Swapchain::destroy() noexcept {
    if (m_device != VK_NULL_HANDLE) {
        destroy_views();
        if (m_swapchain != VK_NULL_HANDLE) {
            vkDestroySwapchainKHR(m_device, m_swapchain, nullptr);
            m_swapchain = VK_NULL_HANDLE;
        }
    }
    m_image_count = 0;
    m_extent      = {0, 0};
    m_suspended   = false;
}

bool Swapchain::recreate(VkExtent2D preferred_extent) {
    m_preferred_extent = preferred_extent;

    // The old images may still be referenced by submitted work: idle first.
    if (m_device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(m_device);
    }

    const SurfaceSupport support = query_surface();

    SwapchainRequest request;
    request.preferred_extent      = preferred_extent;
    request.preferred_image_count = 3;
    request.prefer_vsync          = true;

    const PlanResult planned = plan_swapchain(support, request);

    if (planned.outcome == PlanOutcome::NoFormats) {
        throw std::runtime_error("[VK] Surface reports no formats (surface lost?)");
    }

    destroy();  // release the old swapchain/views before creating new ones

    if (planned.outcome == PlanOutcome::Suspended) {
        m_suspended = true;
        log::info("Swapchain suspended: window has zero size (minimized?)");
        return false;
    }

    create(planned.plan);
    return true;
}

void Swapchain::create(const SwapchainPlan& plan) {
    VkSwapchainCreateInfoKHR ci{};
    ci.sType            = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    ci.surface          = m_surface;
    ci.minImageCount    = plan.image_count;
    ci.imageFormat      = plan.format.format;
    ci.imageColorSpace  = plan.format.colorSpace;
    ci.imageExtent      = plan.extent;
    ci.imageArrayLayers = plan.array_layers;
    ci.imageUsage       = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (m_sharing_families.size() >= 2) {
        ci.imageSharingMode      = VK_SHARING_MODE_CONCURRENT;
        ci.queueFamilyIndexCount = static_cast<uint32_t>(m_sharing_families.size());
        ci.pQueueFamilyIndices   = m_sharing_families.data();
    } else {
        ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }
    ci.preTransform     = plan.transform;
    ci.compositeAlpha   = plan.composite_alpha;
    ci.presentMode      = plan.present_mode;
    ci.clipped          = plan.clipped ? VK_TRUE : VK_FALSE;
    ci.oldSwapchain     = VK_NULL_HANDLE;

    const VkResult result = vkCreateSwapchainKHR(m_device, &ci, nullptr, &m_swapchain);
    if (result != VK_SUCCESS) {
        m_swapchain = VK_NULL_HANDLE;
        throw std::runtime_error("[VK] vkCreateSwapchainKHR failed: " +
                                 std::to_string(result));
    }

    m_format      = plan.format.format;
    m_color_space = plan.format.colorSpace;
    m_extent      = plan.extent;
    m_suspended   = false;

    uint32_t count = 0;
    vkGetSwapchainImagesKHR(m_device, m_swapchain, &count, nullptr);
    if (count == 0) {
        throw std::runtime_error("[VK] Swapchain reported zero images");
    }
    m_images.resize(count);
    vkGetSwapchainImagesKHR(m_device, m_swapchain, &count, m_images.data());
    m_images.resize(count);
    m_image_count = count;

    m_views.assign(count, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < count; ++i) {
        VkImageViewCreateInfo view{};
        view.sType                           = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view.image                           = m_images[i];
        view.viewType                        = VK_IMAGE_VIEW_TYPE_2D;
        view.format                          = m_format;
        view.components.r                    = VK_COMPONENT_SWIZZLE_IDENTITY;
        view.components.g                    = VK_COMPONENT_SWIZZLE_IDENTITY;
        view.components.b                    = VK_COMPONENT_SWIZZLE_IDENTITY;
        view.components.a                    = VK_COMPONENT_SWIZZLE_IDENTITY;
        view.subresourceRange.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
        view.subresourceRange.baseMipLevel   = 0;
        view.subresourceRange.levelCount     = 1;
        view.subresourceRange.baseArrayLayer = 0;
        view.subresourceRange.layerCount     = 1;

        const VkResult view_result =
            vkCreateImageView(m_device, &view, nullptr, &m_views[i]);
        if (view_result != VK_SUCCESS) {
            throw std::runtime_error("[VK] vkCreateImageView failed: " +
                                     std::to_string(view_result));
        }
    }

    ++m_generation;

    log::info(std::string("Swapchain: ") + std::to_string(m_extent.width) + "x" +
              std::to_string(m_extent.height) +
              "  images=" + std::to_string(m_image_count) +
              "  format=" + format_name(m_format) +
              "  present=" + present_mode_name(plan.present_mode) +
              "  gen=" + std::to_string(m_generation));
}

} // namespace ski::render
