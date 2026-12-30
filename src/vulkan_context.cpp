#include "vulkan_context.hpp"

#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace vk {

void require(VkResult result, const char* operation) {
    if (result != VK_SUCCESS)
        throw std::runtime_error(std::string(operation) + " failed (VkResult "
                                 + std::to_string(result) + ")");
}

std::uint32_t findMemoryType(VkPhysicalDevice device, std::uint32_t compatibleTypes,
                             VkMemoryPropertyFlags required) {
    VkPhysicalDeviceMemoryProperties properties{};
    vkGetPhysicalDeviceMemoryProperties(device, &properties);
    for (std::uint32_t i = 0; i < properties.memoryTypeCount; ++i) {
        const auto flags = properties.memoryTypes[i].propertyFlags;
        if ((compatibleTypes & (1u << i)) && (flags & required) == required) return i;
    }
    throw std::runtime_error("No Vulkan memory type supports the required properties");
}

namespace {

bool hasExtension(const std::vector<VkExtensionProperties>& extensions, const char* name) {
    return std::ranges::any_of(extensions, [name](const VkExtensionProperties& entry) {
        return std::strcmp(entry.extensionName, name) == 0;
    });
}

std::optional<std::uint32_t> findGraphicsQueue(VkPhysicalDevice device, VkSurfaceKHR surface) {
    std::uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());
    for (std::uint32_t i = 0; i < count; ++i) {
        if (!(families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) continue;

        if (!surface) return i;
        VkBool32 present = VK_FALSE;
        require(vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &present),
                "vkGetPhysicalDeviceSurfaceSupportKHR");
        if (present) return i;
    }
    return std::nullopt;
}

}

std::unique_ptr<Context> Context::create(SDL_Window* window) {
    std::unique_ptr<Context> context(new Context);
    context->initialize(window);
    return context;
}

Context::~Context() {
    if (device_) {
        vkDeviceWaitIdle(device_);
        vkDestroyDevice(device_, nullptr);
    }
    if (surface_) SDL_Vulkan_DestroySurface(instance_, surface_, nullptr);
    if (instance_) vkDestroyInstance(instance_, nullptr);
}

void Context::initialize(SDL_Window* window) {

    std::uint32_t extensionCount = 0;
    const char* const* extensions = nullptr;
    if (window) {
        const auto getProc =
            reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
        if (!getProc || getProc(VK_NULL_HANDLE, "vkCreateInstance")
                        != vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkCreateInstance"))
            throw std::runtime_error("SDL and the game loaded different Vulkan loaders");
        extensions = SDL_Vulkan_GetInstanceExtensions(&extensionCount);
        if (!extensions) throw std::runtime_error(SDL_GetError());
    }

    VkApplicationInfo application{};
    application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    application.pApplicationName = "town";
    application.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo instanceInfo{};
    instanceInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instanceInfo.pApplicationInfo = &application;
    instanceInfo.enabledExtensionCount = extensionCount;
    instanceInfo.ppEnabledExtensionNames = extensions;
    require(vkCreateInstance(&instanceInfo, nullptr, &instance_), "vkCreateInstance");

    if (window && !SDL_Vulkan_CreateSurface(window, instance_, nullptr, &surface_))
        throw std::runtime_error(SDL_GetError());

    std::uint32_t count = 0;
    require(vkEnumeratePhysicalDevices(instance_, &count, nullptr), "vkEnumeratePhysicalDevices");
    std::vector<VkPhysicalDevice> devices(count);
    require(vkEnumeratePhysicalDevices(instance_, &count, devices.data()), "vkEnumeratePhysicalDevices");

    int bestScore = -1;
    for (VkPhysicalDevice candidate : devices) {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(candidate, &properties);
        if (properties.apiVersion < application.apiVersion) continue;

        const auto queue = findGraphicsQueue(candidate, surface_);
        if (!queue) continue;

        std::uint32_t deviceExtensionCount = 0;
        require(vkEnumerateDeviceExtensionProperties(candidate, nullptr, &deviceExtensionCount, nullptr),
                "vkEnumerateDeviceExtensionProperties");
        std::vector<VkExtensionProperties> deviceExtensions(deviceExtensionCount);
        require(vkEnumerateDeviceExtensionProperties(candidate, nullptr, &deviceExtensionCount,
                                                      deviceExtensions.data()),
                "vkEnumerateDeviceExtensionProperties");
        if (window && !hasExtension(deviceExtensions, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) continue;

        const int score = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 1 : 0;
        if (score <= bestScore) continue;
        physicalDevice_ = candidate;
        queueFamily_ = *queue;
        bestScore = score;
    }
    if (!physicalDevice_) throw std::runtime_error("No Vulkan GPU supports graphics and presentation");

    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo{};
    queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueInfo.queueFamilyIndex = queueFamily_;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &priority;

    VkPhysicalDeviceFeatures available{}, enabled{};
    vkGetPhysicalDeviceFeatures(physicalDevice_, &available);
    enabled.pipelineStatisticsQuery = available.pipelineStatisticsQuery;
    enabled.occlusionQueryPrecise = available.occlusionQueryPrecise;
    dualSourceBlend_ = enabled.dualSrcBlend = available.dualSrcBlend;
    const char* swapchain = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    VkDeviceCreateInfo deviceInfo{};
    deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceInfo.queueCreateInfoCount = 1;
    deviceInfo.pQueueCreateInfos = &queueInfo;
    deviceInfo.enabledExtensionCount = window ? 1u : 0u;
    deviceInfo.ppEnabledExtensionNames = &swapchain;
    deviceInfo.pEnabledFeatures = &enabled;
    require(vkCreateDevice(physicalDevice_, &deviceInfo, nullptr, &device_), "vkCreateDevice");
    vkGetDeviceQueue(device_, queueFamily_, 0, &queue_);
}

}
