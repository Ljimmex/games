#pragma once

#include "ski_render/swapchain_config.hpp"

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <vector>

namespace ski::render {

/// RAII wrapper around VkSwapchainKHR + its VkImageViews (VK-02).
///
/// Responsibilities:
///  - create the swapchain from the surface's real capabilities,
///  - rebuild it on resize / OUT_OF_DATE / SUBOPTIMAL (waiting for the device
///    to go idle first, so no in-flight image is destroyed),
///  - suspend cleanly when the window has zero size (minimized).
///
/// Acquire/present and per-frame synchronization belong to VK-03.
class Swapchain {
public:
    Swapchain(VkDevice device, VkPhysicalDevice gpu, VkSurfaceKHR surface,
              VkExtent2D preferred_extent,
              std::vector<uint32_t> sharing_families = {});
    ~Swapchain();

    Swapchain(const Swapchain&)            = delete;
    Swapchain& operator=(const Swapchain&) = delete;
    Swapchain(Swapchain&&)                 = delete;
    Swapchain& operator=(Swapchain&&)      = delete;

    /// Queries the surface and (re)builds the swapchain.
    /// Waits for the device to go idle before releasing the old one.
    /// @return false when the swapchain is suspended (zero-size surface).
    bool recreate(VkExtent2D preferred_extent);
    bool recreate() { return recreate(m_preferred_extent); }

    /// Destroys image views + swapchain; the object stays reusable.
    void destroy() noexcept;

    [[nodiscard]] bool            is_valid() const noexcept     { return m_swapchain != VK_NULL_HANDLE; }
    [[nodiscard]] bool            is_suspended() const noexcept { return m_suspended; }
    [[nodiscard]] VkSwapchainKHR  handle() const noexcept       { return m_swapchain; }
    [[nodiscard]] VkFormat        format() const noexcept       { return m_format; }
    [[nodiscard]] VkColorSpaceKHR color_space() const noexcept  { return m_color_space; }
    [[nodiscard]] VkExtent2D      extent() const noexcept       { return m_extent; }
    [[nodiscard]] uint32_t        image_count() const noexcept  { return m_image_count; }
    [[nodiscard]] const std::vector<VkImage>&     images() const noexcept { return m_images; }
    [[nodiscard]] const std::vector<VkImageView>& views()  const noexcept { return m_views; }

    /// Incremented on every successful (re)creation. VK-03 uses it to
    /// invalidate per-image state (semaphores, framebuffers, ...).
    [[nodiscard]] uint64_t generation() const noexcept { return m_generation; }

    /// Convenience: classify a vkAcquireNextImageKHR / vkQueuePresentKHR result.
    [[nodiscard]] static PresentStatus classify(VkResult result) noexcept {
        return classify_present_status(result);
    }

private:
    VkDevice         m_device  = VK_NULL_HANDLE;
    VkPhysicalDevice m_gpu     = VK_NULL_HANDLE;
    VkSurfaceKHR     m_surface = VK_NULL_HANDLE;

    VkExtent2D       m_preferred_extent{1280, 720};
    /// Queue families that must be able to use the images. Two distinct
    /// entries switch the swapchain to VK_SHARING_MODE_CONCURRENT.
    std::vector<uint32_t> m_sharing_families;

    VkSwapchainKHR           m_swapchain = VK_NULL_HANDLE;
    std::vector<VkImage>     m_images;
    std::vector<VkImageView> m_views;
    VkFormat                 m_format      = VK_FORMAT_UNDEFINED;
    VkColorSpaceKHR          m_color_space = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    VkExtent2D               m_extent{0, 0};
    uint32_t                 m_image_count = 0;
    bool                     m_suspended   = false;
    uint64_t                 m_generation  = 0;

    [[nodiscard]] SurfaceSupport query_surface() const;
    void create(const SwapchainPlan& plan);
    void destroy_views() noexcept;
};

} // namespace ski::render
