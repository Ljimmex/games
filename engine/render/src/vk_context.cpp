#include "ski_render/vk_context.hpp"

// Pull in full Vulkan + SDL3 Vulkan headers only inside the .cpp
#include <vulkan/vulkan.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

namespace {

// Counts validation-layer ERROR messages; used as VK-02 DoD evidence.
std::atomic<std::uint64_t> g_validation_errors{0};

// Validation layer we request in Debug builds.
constexpr const char* k_validation_layer = "VK_LAYER_KHRONOS_validation";

// Required instance extensions (beyond SDL3 ones).
constexpr std::array k_extra_instance_exts = {
    VK_EXT_DEBUG_UTILS_EXTENSION_NAME,
};

// Required device extensions (checked during GPU selection).
constexpr std::array k_required_device_exts = {
    VK_KHR_SWAPCHAIN_EXTENSION_NAME,
};

// ---- Validation layer check ------------------------------------------------

bool validation_layer_available() {
    uint32_t count = 0;
    vkEnumerateInstanceLayerProperties(&count, nullptr);
    std::vector<VkLayerProperties> layers(count);
    vkEnumerateInstanceLayerProperties(&count, layers.data());

    for (const auto& l : layers) {
        if (std::strcmp(l.layerName, k_validation_layer) == 0) return true;
    }
    return false;
}

// ---- Debug messenger callback -----------------------------------------------

VKAPI_ATTR VkBool32 VKAPI_CALL debug_callback(
    VkDebugUtilsMessageSeverityFlagBitsEXT      severity,
    VkDebugUtilsMessageTypeFlagsEXT             /*type*/,
    const VkDebugUtilsMessengerCallbackDataEXT* data,
    void*                                       /*user*/)
{
    const char* prefix =
        (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)   ? "[VK ERROR]" :
        (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) ? "[VK WARN] " :
        (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT)    ? "[VK INFO] " :
                                                                        "[VK VERB] ";
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        g_validation_errors.fetch_add(1, std::memory_order_relaxed);
    }
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        std::cerr << prefix << ' ' << data->pMessage << '\n';
    }
    return VK_FALSE;
}

VkDebugUtilsMessengerCreateInfoEXT make_messenger_ci() {
    VkDebugUtilsMessengerCreateInfoEXT ci{};
    ci.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    ci.messageSeverity =
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT    |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    ci.messageType =
        VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT     |
        VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT  |
        VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    ci.pfnUserCallback = debug_callback;
    return ci;
}

// ---- Physical device helpers ------------------------------------------------

struct Vk13Features {
    bool dynamic_rendering = false;
    bool sync2             = false;
};

Vk13Features query_vk13_features(VkPhysicalDevice dev) {
    VkPhysicalDeviceVulkan13Features f13{};
    f13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;

    VkPhysicalDeviceFeatures2 f2{};
    f2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    f2.pNext = &f13;

    vkGetPhysicalDeviceFeatures2(dev, &f2);

    return { f13.dynamicRendering == VK_TRUE, f13.synchronization2 == VK_TRUE };
}

bool device_extensions_supported(VkPhysicalDevice dev) {
    uint32_t count = 0;
    vkEnumerateDeviceExtensionProperties(dev, nullptr, &count, nullptr);
    std::vector<VkExtensionProperties> exts(count);
    vkEnumerateDeviceExtensionProperties(dev, nullptr, &count, exts.data());

    for (const char* req : k_required_device_exts) {
        bool found = false;
        for (const auto& e : exts) {
            if (std::strcmp(e.extensionName, req) == 0) { found = true; break; }
        }
        if (!found) return false;
    }
    return true;
}

ski::render::QueueFamilies find_queues(VkPhysicalDevice dev, VkSurfaceKHR surface) {
    ski::render::QueueFamilies q;
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(dev, &count, nullptr);
    std::vector<VkQueueFamilyProperties> props(count);
    vkGetPhysicalDeviceQueueFamilyProperties(dev, &count, props.data());

    for (uint32_t i = 0; i < count; ++i) {
        if (props[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
            q.graphics = i;

        VkBool32 present_support = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(dev, i, surface, &present_support);
        if (present_support) q.present = i;

        if (q.is_complete()) break;
    }
    return q;
}

// Score a device; higher = better. Returns -1 if device is unusable.
int score_device(VkPhysicalDevice dev, VkSurfaceKHR surface) {
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(dev, &props);

    // Must be Vulkan 1.3+
    if (VK_VERSION_MAJOR(props.apiVersion) < 1 ||
        (VK_VERSION_MAJOR(props.apiVersion) == 1 && VK_VERSION_MINOR(props.apiVersion) < 3))
        return -1;

    // Must have required Vulkan 1.3 features
    const auto f13 = query_vk13_features(dev);
    if (!f13.dynamic_rendering || !f13.sync2) return -1;

    // Must have required extensions
    if (!device_extensions_supported(dev)) return -1;

    // Must have usable queues
    const auto q = find_queues(dev, surface);
    if (!q.is_complete()) return -1;

    int score = 0;
    if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)   score += 1000;
    if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) score += 100;

    return score;
}

std::string version_string(uint32_t v) {
    std::ostringstream ss;
    ss << VK_VERSION_MAJOR(v) << '.'
       << VK_VERSION_MINOR(v) << '.'
       << VK_VERSION_PATCH(v);
    return ss.str();
}

} // anonymous namespace

// ---------------------------------------------------------------------------
// VkContext implementation
// ---------------------------------------------------------------------------

namespace ski::render {

std::uint64_t validation_error_count() noexcept {
    return g_validation_errors.load(std::memory_order_relaxed);
}

VkContext::VkContext(void* sdl_window, Config cfg) {
    auto* window = static_cast<SDL_Window*>(sdl_window);

    // 1. Collect SDL3 required instance extensions
    uint32_t sdl_ext_count = 0;
    const char* const* sdl_exts = SDL_Vulkan_GetInstanceExtensions(&sdl_ext_count);
    if (!sdl_exts && sdl_ext_count > 0)
        throw std::runtime_error("SDL_Vulkan_GetInstanceExtensions failed");

    std::vector<const char*> instance_exts(sdl_exts, sdl_exts + sdl_ext_count);

    // 2. Add debug utils extension if validation is requested
    bool validation = cfg.enable_validation && validation_layer_available();
    if (cfg.enable_validation && !validation_layer_available()) {
        std::cerr << "[VK] Validation layer requested but not available — continuing without.\n";
    }
    if (validation) {
        instance_exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    // 3. Create instance
    create_instance(cfg.app_name, validation, instance_exts);

    // 4. Debug messenger
    if (validation) {
        create_debug_messenger();
    }

    // 5. Surface (SDL3 API: SDL_Vulkan_CreateSurface)
    VkSurfaceKHR surface_raw = VK_NULL_HANDLE;
    if (!SDL_Vulkan_CreateSurface(window,
                                  static_cast<VkInstance>(m_instance),
                                  nullptr,          // VkAllocationCallbacks*
                                  &surface_raw)) {
        throw std::runtime_error(
            std::string("SDL_Vulkan_CreateSurface failed: ") + SDL_GetError());
    }
    m_surface = reinterpret_cast<VkSurfaceKHR_T*>(surface_raw);

    // 6. Pick physical device
    pick_physical_device();

    // 7. Logical device + queues (VK-02)
    create_logical_device();
}

VkContext::~VkContext() {
    auto inst = static_cast<VkInstance>(m_instance);

    // The swapchain must be gone before the device; it is owned by the caller
    // (Swapchain), which is destroyed before this context.
    if (m_device) {
        vkDeviceWaitIdle(static_cast<VkDevice>(m_device));
        vkDestroyDevice(static_cast<VkDevice>(m_device), nullptr);
        m_device         = nullptr;
        m_graphics_queue = nullptr;
        m_present_queue  = nullptr;
    }

    if (m_surface) {
        vkDestroySurfaceKHR(inst,
                            reinterpret_cast<VkSurfaceKHR>(m_surface),
                            nullptr);
        m_surface = nullptr;
    }

    if (m_messenger) {
        auto fn = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(inst, "vkDestroyDebugUtilsMessengerEXT"));
        if (fn) fn(inst,
                   reinterpret_cast<VkDebugUtilsMessengerEXT>(m_messenger),
                   nullptr);
        m_messenger = nullptr;
    }

    if (m_instance) {
        vkDestroyInstance(inst, nullptr);
        m_instance = nullptr;
    }
}

// ---------------------------------------------------------------------------

void VkContext::create_instance(const char* app_name,
                                bool& validation_enabled,
                                const std::vector<const char*>& exts) {
    VkApplicationInfo app_info{};
    app_info.sType              = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app_info.pApplicationName   = app_name;
    app_info.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    app_info.pEngineName        = "ski_engine";
    app_info.engineVersion      = VK_MAKE_VERSION(0, 1, 0);
    app_info.apiVersion         = VK_API_VERSION_1_3;

    VkInstanceCreateInfo ci{};
    ci.sType                   = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ci.pApplicationInfo        = &app_info;
    ci.enabledExtensionCount   = static_cast<uint32_t>(exts.size());
    ci.ppEnabledExtensionNames = exts.data();

    // Attach messenger to instance creation/destruction when validation is on.
    VkDebugUtilsMessengerCreateInfoEXT messenger_ci{};
    std::vector<const char*> layers;

    if (validation_enabled) {
        layers.push_back(k_validation_layer);
        ci.enabledLayerCount   = static_cast<uint32_t>(layers.size());
        ci.ppEnabledLayerNames = layers.data();

        messenger_ci = make_messenger_ci();
        ci.pNext = &messenger_ci;
    }

    VkInstance inst = VK_NULL_HANDLE;
    VkResult result = vkCreateInstance(&ci, nullptr, &inst);
    if (result != VK_SUCCESS)
        throw std::runtime_error("vkCreateInstance failed: " + std::to_string(result));

    m_instance = reinterpret_cast<VkInstance_T*>(inst);
}

void VkContext::create_debug_messenger() {
    auto inst = static_cast<VkInstance>(m_instance);
    auto fn = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
        vkGetInstanceProcAddr(inst, "vkCreateDebugUtilsMessengerEXT"));

    if (!fn) {
        std::cerr << "[VK] vkCreateDebugUtilsMessengerEXT not found — no debug messenger.\n";
        return;
    }

    VkDebugUtilsMessengerCreateInfoEXT ci = make_messenger_ci();
    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    fn(inst, &ci, nullptr, &messenger);
    m_messenger = reinterpret_cast<VkDebugUtilsMessengerEXT_T*>(messenger);
}

void VkContext::pick_physical_device() {
    auto inst    = static_cast<VkInstance>(m_instance);
    auto surface = reinterpret_cast<VkSurfaceKHR>(m_surface);

    uint32_t count = 0;
    vkEnumeratePhysicalDevices(inst, &count, nullptr);
    if (count == 0)
        throw std::runtime_error("No Vulkan-capable GPU found");

    std::vector<VkPhysicalDevice> devices(count);
    vkEnumeratePhysicalDevices(inst, &count, devices.data());

    VkPhysicalDevice best = VK_NULL_HANDLE;
    int best_score = -1;

    for (auto dev : devices) {
        int s = score_device(dev, surface);
        if (s > best_score) { best_score = s; best = dev; }
    }

    if (best == VK_NULL_HANDLE)
        throw std::runtime_error(
            "No GPU supports Vulkan 1.3 + dynamicRendering + synchronization2 + swapchain");

    m_gpu    = reinterpret_cast<VkPhysicalDevice_T*>(best);
    m_queues = find_queues(best, surface);

    // Fill GpuInfo and log
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(best, &props);

    m_gpu_info.name           = props.deviceName;
    m_gpu_info.api_version    = props.apiVersion;
    m_gpu_info.driver_version = props.driverVersion;
    m_gpu_info.is_discrete    = (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU);

    std::cout
        << "[VK] GPU selected : " << m_gpu_info.name
        << " (" << (m_gpu_info.is_discrete ? "discrete" : "integrated/other") << ")\n"
        << "[VK] API version  : " << version_string(m_gpu_info.api_version) << '\n'
        << "[VK] Queue families: graphics=" << m_queues.graphics
        << "  present=" << m_queues.present
        << (m_queues.is_unified() ? " (unified)" : " (separate)") << '\n'
        << "[VK] dynamicRendering + synchronization2 : YES\n";
}

void VkContext::create_logical_device() {
    auto gpu = static_cast<VkPhysicalDevice>(m_gpu);

    // --- queues: one graphics + one present (deduplicated when unified) ----
    float priority = 1.0f;

    const std::array<uint32_t, 2> families{m_queues.graphics, m_queues.present};
    const uint32_t family_count = m_queues.is_unified() ? 1u : 2u;

    std::vector<VkDeviceQueueCreateInfo> queue_infos;
    queue_infos.reserve(family_count);
    for (uint32_t i = 0; i < family_count; ++i) {
        VkDeviceQueueCreateInfo qi{};
        qi.sType            = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qi.queueFamilyIndex = families[i];
        qi.queueCount       = 1;
        qi.pQueuePriorities = &priority;
        queue_infos.push_back(qi);
    }

    // --- features required by the renderer (verified during GPU selection) -
    VkPhysicalDeviceVulkan13Features features13{};
    features13.sType            = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    features13.dynamicRendering = VK_TRUE;
    features13.synchronization2 = VK_TRUE;

    const std::array<const char*, 1> device_exts{VK_KHR_SWAPCHAIN_EXTENSION_NAME};

    VkDeviceCreateInfo ci{};
    ci.sType                   = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    ci.pNext                   = &features13;
    ci.queueCreateInfoCount    = static_cast<uint32_t>(queue_infos.size());
    ci.pQueueCreateInfos       = queue_infos.data();
    ci.enabledExtensionCount   = static_cast<uint32_t>(device_exts.size());
    ci.ppEnabledExtensionNames = device_exts.data();
    VkPhysicalDeviceFeatures supported{}, enabled{};
    vkGetPhysicalDeviceFeatures(gpu, &supported);
    enabled.samplerAnisotropy = supported.samplerAnisotropy;
    ci.pEnabledFeatures = &enabled;

    VkDevice device = VK_NULL_HANDLE;
    const VkResult result = vkCreateDevice(gpu, &ci, nullptr, &device);
    if (result != VK_SUCCESS)
        throw std::runtime_error("vkCreateDevice failed: " + std::to_string(result));

    m_device = reinterpret_cast<VkDevice_T*>(device);

    VkQueue graphics = VK_NULL_HANDLE;
    VkQueue present  = VK_NULL_HANDLE;
    vkGetDeviceQueue(device, m_queues.graphics, 0, &graphics);
    vkGetDeviceQueue(device, m_queues.present, 0, &present);

    m_graphics_queue = reinterpret_cast<VkQueue_T*>(graphics);
    m_present_queue  = reinterpret_cast<VkQueue_T*>(present);

    std::cout << "[VK] Logical device: 1 graphics + 1 present queue"
              << (m_queues.is_unified() ? " (same family)" : " (separate families)")
              << ", VK_KHR_swapchain enabled\n";
}

} // namespace ski::render
