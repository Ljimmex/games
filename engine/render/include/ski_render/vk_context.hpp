#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Forward-declare Vulkan handles as opaque pointers so this header
// doesn't drag in <vulkan/vulkan.h> for everyone who only needs
// the public interface.
struct VkInstance_T;
struct VkDebugUtilsMessengerEXT_T;
struct VkSurfaceKHR_T;
struct VkPhysicalDevice_T;
struct VkDevice_T;
struct VkQueue_T;

namespace ski::render {

/// Number of validation-layer ERROR messages observed since process start.
/// VK-02 stress evidence: 0 means the run was clean.
[[nodiscard]] std::uint64_t validation_error_count() noexcept;

struct QueueFamilies {
    uint32_t graphics = UINT32_MAX;
    uint32_t present  = UINT32_MAX;

    [[nodiscard]] bool is_complete() const noexcept {
        return graphics != UINT32_MAX && present != UINT32_MAX;
    }
    [[nodiscard]] bool is_unified() const noexcept {
        return graphics == present;
    }
};

struct GpuInfo {
    std::string name;
    uint32_t    api_version    = 0;
    uint32_t    driver_version = 0;
    bool        is_discrete    = false;
};

/// VK-01: Vulkan 1.3 instance + debug messenger + surface + physical device.
/// VK-02: logical device and graphics/present queues.
class VkContext {
public:
    struct Config {
        const char* app_name        = "Skoki narciarskie";
        bool        enable_validation = true;   // auto-forced off if layer absent
    };

    /// @param sdl_window  Native SDL_Window* (void* to avoid SDL3 header dependency)
    explicit VkContext(void* sdl_window) : VkContext(sdl_window, Config{}) {}
    VkContext(void* sdl_window, Config cfg);
    ~VkContext();

    VkContext(const VkContext&)            = delete;
    VkContext& operator=(const VkContext&) = delete;

    // --- Accessors used by VK-02+ (swapchain, frames) ---

    [[nodiscard]] VkInstance_T*            instance()         const noexcept { return m_instance; }
    [[nodiscard]] VkSurfaceKHR_T*          surface()          const noexcept { return m_surface;  }
    [[nodiscard]] VkPhysicalDevice_T*      physical_device()  const noexcept { return m_gpu;      }
    [[nodiscard]] VkDevice_T*              device()           const noexcept { return m_device;   }
    [[nodiscard]] VkQueue_T*               graphics_queue()   const noexcept { return m_graphics_queue; }
    [[nodiscard]] VkQueue_T*               present_queue()    const noexcept { return m_present_queue;  }
    [[nodiscard]] const QueueFamilies&     queue_families()   const noexcept { return m_queues;   }
    [[nodiscard]] const GpuInfo&           gpu_info()         const noexcept { return m_gpu_info; }

private:
    VkInstance_T*                 m_instance       = nullptr;
    VkDebugUtilsMessengerEXT_T*   m_messenger      = nullptr;
    VkSurfaceKHR_T*               m_surface        = nullptr;
    VkPhysicalDevice_T*           m_gpu            = nullptr;
    VkDevice_T*                   m_device         = nullptr;
    VkQueue_T*                    m_graphics_queue = nullptr;
    VkQueue_T*                    m_present_queue  = nullptr;
    QueueFamilies                 m_queues;
    GpuInfo                       m_gpu_info;

    void create_instance(const char* app_name, bool& validation_enabled,
                         const std::vector<const char*>& sdl_extensions);
    void create_debug_messenger();
    void pick_physical_device();
    void create_logical_device();
};

} // namespace ski::render
