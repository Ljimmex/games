#pragma once

// Pure swapchain-planning logic (VK-02).
//
// This header only depends on Vulkan *types* (<vulkan/vulkan_core.h>), never on
// a live instance/device, so the selection rules below can be unit-tested
// headlessly without a GPU or a window.

#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace ski::render {

/// Snapshot of what a surface/driver supports, captured from
/// vkGetPhysicalDeviceSurfaceCapabilitiesKHR / SurfaceFormatsKHR /
/// SurfacePresentModesKHR. Plain data so it can be fabricated in tests.
struct SurfaceSupport {
    VkSurfaceCapabilitiesKHR        caps{};
    std::vector<VkSurfaceFormatKHR> formats{};
    std::vector<VkPresentModeKHR>   present_modes{};
};

/// What the application would like to get.
struct SwapchainRequest {
    uint32_t   preferred_image_count = 3;   // triple buffering
    VkExtent2D preferred_extent{1280, 720};
    bool       prefer_vsync = true;
};

/// Fully resolved parameters for vkCreateSwapchainKHR.
struct SwapchainPlan {
    VkSurfaceFormatKHR            format{};
    VkPresentModeKHR              present_mode = VK_PRESENT_MODE_FIFO_KHR;
    VkExtent2D                    extent{0, 0};
    uint32_t                      image_count = 0;
    VkSurfaceTransformFlagBitsKHR transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    VkCompositeAlphaFlagBitsKHR   composite_alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    uint32_t                      array_layers = 1;
    bool                          clipped = true;
};

enum class PlanOutcome {
    Ok,         ///< plan is usable
    Suspended,  ///< surface has zero extent (minimized) — skip creating
    NoFormats,  ///< driver reported no surface formats (fatal, e.g. surface lost)
};

struct PlanResult {
    PlanOutcome  outcome = PlanOutcome::NoFormats;
    SwapchainPlan plan{};

    [[nodiscard]] bool usable() const noexcept { return outcome == PlanOutcome::Ok; }
};

/// Result classification for vkAcquireNextImageKHR / vkQueuePresentKHR.
enum class PresentStatus {
    Ok,
    Suboptimal,  ///< present worked but the swapchain should be rebuilt soon
    OutOfDate,   ///< swapchain must be rebuilt before the next frame
    Fatal,       ///< surface/device lost or unknown error
};

inline PresentStatus classify_present_status(VkResult result) noexcept {
    switch (result) {
    case VK_SUCCESS:               return PresentStatus::Ok;
    case VK_SUBOPTIMAL_KHR:        return PresentStatus::Suboptimal;
    case VK_ERROR_OUT_OF_DATE_KHR: return PresentStatus::OutOfDate;
    default:                       return PresentStatus::Fatal;
    }
}

namespace detail {

inline VkExtent2D clamp_extent(VkExtent2D want, VkExtent2D lo, VkExtent2D hi) noexcept {
    const auto clamp_axis = [](uint32_t value, uint32_t min_value, uint32_t max_value) {
        if (max_value < min_value) return min_value;  // malformed driver data
        return std::clamp(value, min_value, max_value);
    };
    VkExtent2D out{};
    out.width  = clamp_axis(want.width,  lo.width,  hi.width);
    out.height = clamp_axis(want.height, lo.height, hi.height);
    return out;
}

inline VkSurfaceFormatKHR pick_format(const std::vector<VkSurfaceFormatKHR>& formats) {
    // Prefer an sRGB format so the GPU does the linear -> display conversion.
    for (const auto& f : formats) {
        if (f.format == VK_FORMAT_B8G8R8A8_SRGB &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
            return f;
    }
    for (const auto& f : formats) {
        if (f.format == VK_FORMAT_R8G8B8A8_SRGB &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
            return f;
    }
    for (const auto& f : formats) {
        if (f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
            return f;
    }
    return formats.front();
}

inline VkPresentModeKHR pick_present_mode(const std::vector<VkPresentModeKHR>& modes,
                                          bool vsync) noexcept {
    const auto has = [&modes](VkPresentModeKHR mode) {
        return std::find(modes.begin(), modes.end(), mode) != modes.end();
    };
    if (vsync) return VK_PRESENT_MODE_FIFO_KHR;  // guaranteed by the spec
    if (has(VK_PRESENT_MODE_MAILBOX_KHR))   return VK_PRESENT_MODE_MAILBOX_KHR;
    if (has(VK_PRESENT_MODE_IMMEDIATE_KHR)) return VK_PRESENT_MODE_IMMEDIATE_KHR;
    return VK_PRESENT_MODE_FIFO_KHR;
}

inline VkCompositeAlphaFlagBitsKHR pick_composite_alpha(VkCompositeAlphaFlagsKHR supported) noexcept {
    constexpr VkCompositeAlphaFlagBitsKHR k_order[] = {
        VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
    };
    for (const auto bit : k_order) {
        if (supported & bit) return bit;
    }
    return VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
}

} // namespace detail

/// Resolves driver surface data + application preferences into concrete
/// swapchain parameters. Never throws; inspect PlanResult::outcome.
inline PlanResult plan_swapchain(const SurfaceSupport& support,
                                 const SwapchainRequest& request) {
    PlanResult result;

    if (support.formats.empty()) {
        result.outcome = PlanOutcome::NoFormats;
        return result;
    }

    const VkSurfaceCapabilitiesKHR& caps = support.caps;

    // --- extent ---------------------------------------------------------
    constexpr uint32_t k_undefined = 0xFFFFFFFFu;
    VkExtent2D extent{};
    if (caps.currentExtent.width == k_undefined || caps.currentExtent.height == k_undefined) {
        // Surface size is decided by the swapchain: clamp our preference.
        VkExtent2D hi = caps.maxImageExtent;
        if (hi.width == k_undefined)  hi.width  = request.preferred_extent.width;
        if (hi.height == k_undefined) hi.height = request.preferred_extent.height;
        extent = detail::clamp_extent(request.preferred_extent, caps.minImageExtent, hi);
    } else {
        // Driver knows the real window size; always use it verbatim.
        extent = caps.currentExtent;
    }

    if (extent.width == 0 || extent.height == 0) {
        // Minimized / hidden window — do not create a swapchain yet.
        result.outcome = PlanOutcome::Suspended;
        result.plan.extent = extent;
        return result;
    }

    // --- image count ----------------------------------------------------
    uint32_t image_count = std::max(request.preferred_image_count, caps.minImageCount);
    if (caps.maxImageCount > 0) {
        image_count = std::min(image_count, caps.maxImageCount);
    }

    // --- assemble -------------------------------------------------------
    SwapchainPlan& plan = result.plan;
    plan.format          = detail::pick_format(support.formats);
    plan.present_mode    = detail::pick_present_mode(support.present_modes, request.prefer_vsync);
    plan.extent          = extent;
    plan.image_count     = image_count;
    plan.transform       = caps.currentTransform;
    plan.composite_alpha = detail::pick_composite_alpha(caps.supportedCompositeAlpha);
    plan.array_layers    = 1;
    plan.clipped         = true;

    result.outcome = PlanOutcome::Ok;
    return result;
}

} // namespace ski::render
