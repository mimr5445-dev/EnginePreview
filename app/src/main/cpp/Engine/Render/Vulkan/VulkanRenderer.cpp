#include "Engine/Render/Vulkan/VulkanRenderer.h"
#include "Engine/Render/Vulkan/VulkanInternal.h"

namespace EnginePreview::Graphics {
using namespace VulkanDetail;

VulkanRenderer::VulkanRenderer(Core::RenderSettings settings) : settings_(settings) {}

VulkanRenderer::~VulkanRenderer() {
    Shutdown();
}

void VulkanRenderer::SetBackgroundColor(const Core::Color& color) noexcept {
    settings_.background = color;
}

VulkanRenderer::PerformanceMetrics VulkanRenderer::GetPerformanceMetrics() const noexcept {
    PerformanceMetrics metrics{};
    metrics.gpuFrameMilliseconds = gpuFrameMilliseconds_;
    metrics.drawCalls = drawCalls_;
    metrics.gpuTimestampQueriesAvailable = timestampQueryPool_ != VK_NULL_HANDLE;
    metrics.gpuFrameTimeAvailable = gpuFrameTimeAvailable_;

    std::uint64_t estimatedBytes = sizeof(SceneUniforms);
    const auto addBytes = [&estimatedBytes](std::uint64_t bytes) {
        if (bytes > std::numeric_limits<std::uint64_t>::max() - estimatedBytes) {
            estimatedBytes = std::numeric_limits<std::uint64_t>::max();
        } else {
            estimatedBytes += bytes;
        }
    };
    for (const auto& entry : gpuMeshes_) {
        const auto& mesh = entry.second.source;
        if (mesh != nullptr) {
            addBytes(static_cast<std::uint64_t>(mesh->Vertices().size()) * sizeof(Vertex));
            addBytes(static_cast<std::uint64_t>(mesh->Indices().size()) * sizeof(std::uint32_t));
        }
    }
    for (const auto& entry : gpuTextures_) {
        const auto& texture = entry.second.source;
        if (texture != nullptr) {
            addBytes(static_cast<std::uint64_t>(texture->Width()) * texture->Height() * 4u);
        }
    }
    const std::uint64_t depthBytes = depthFormat_ == VK_FORMAT_D16_UNORM ? 2u : 4u;
    if (depthImage_ != VK_NULL_HANDLE) {
        addBytes(static_cast<std::uint64_t>(swapchainExtent_.width) *
                 swapchainExtent_.height * depthBytes);
    }
    if (shadowMapImage_ != VK_NULL_HANDLE) {
        const std::uint64_t shadowTexelBytes = shadowMapFormat_ == VK_FORMAT_D16_UNORM ? 2u : 4u;
        addBytes(static_cast<std::uint64_t>(kShadowMapDimension) *
                 kShadowMapDimension * shadowTexelBytes);
    }
    if (swapchain_ != VK_NULL_HANDLE) {
        addBytes(static_cast<std::uint64_t>(swapchainImages_.size()) *
                 swapchainExtent_.width * swapchainExtent_.height * 4u);
    }
    addBytes(particleResourceBytes_);
    metrics.estimatedGpuMemoryBytes = estimatedBytes;
    return metrics;
}

bool VulkanRenderer::Initialize(ANativeWindow* window, std::string& error) {
    Shutdown();
    error.clear();
    if (window == nullptr) {
        error = "Android supplied no native window for the Vulkan surface.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }

    window_ = window;
    if (!CreateInstance(error) ||
        !CreateSurface(error) ||
        !SelectPhysicalDevice(error) ||
        !CreateLogicalDevice(error)) {
        Shutdown();
        return false;
    }
    CreateTimestampResources();
    if (!CreateCommandPool(error) ||
        !CreateLightingResources(error) ||
        !CreateParticleResources(error) ||
        !CreateSwapchainResources(error) ||
        !CreateSyncObjects(error)) {
        Shutdown();
        return false;
    }

    ready_ = true;
    EP_LOG_INFO("Vulkan renderer ready on %s (%ux%u swapchain).",
                deviceName_.c_str(), swapchainExtent_.width, swapchainExtent_.height);
    return true;
}

bool VulkanRenderer::CreateInstance(std::string& error) {
    std::uint32_t extensionCount = 0;
    VkResult result = vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkEnumerateInstanceExtensionProperties", error);
    }

    std::vector<VkExtensionProperties> availableExtensions(extensionCount);
    result = vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, availableExtensions.data());
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkEnumerateInstanceExtensionProperties", error);
    }

    if (!HasInstanceExtension(availableExtensions, VK_KHR_SURFACE_EXTENSION_NAME)) {
        error = "Vulkan runtime does not expose VK_KHR_surface.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }
    if (!HasInstanceExtension(availableExtensions, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME)) {
        error = "Vulkan runtime does not expose VK_KHR_android_surface.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }

    const std::array<const char*, 2> requiredExtensions{
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_ANDROID_SURFACE_EXTENSION_NAME,
    };

    VkApplicationInfo applicationInfo{};
    applicationInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    applicationInfo.pApplicationName = "Engine Preview";
    applicationInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    applicationInfo.pEngineName = "Engine Preview Native Core";
    applicationInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    applicationInfo.apiVersion = VK_API_VERSION_1_0;

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &applicationInfo;
    createInfo.enabledExtensionCount = static_cast<std::uint32_t>(requiredExtensions.size());
    createInfo.ppEnabledExtensionNames = requiredExtensions.data();

    result = vkCreateInstance(&createInfo, nullptr, &instance_);
    return result == VK_SUCCESS || SetVulkanError(result, "vkCreateInstance", error);
}

bool VulkanRenderer::CreateSurface(std::string& error) {
    VkAndroidSurfaceCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    createInfo.window = window_;

    const VkResult result = vkCreateAndroidSurfaceKHR(instance_, &createInfo, nullptr, &surface_);
    return result == VK_SUCCESS || SetVulkanError(result, "vkCreateAndroidSurfaceKHR", error);
}

bool VulkanRenderer::SelectPhysicalDevice(std::string& error) {
    std::uint32_t deviceCount = 0;
    VkResult result = vkEnumeratePhysicalDevices(instance_, &deviceCount, nullptr);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkEnumeratePhysicalDevices", error);
    }
    if (deviceCount == 0) {
        error = "No Vulkan-capable physical device was reported by the Android runtime.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    result = vkEnumeratePhysicalDevices(instance_, &deviceCount, devices.data());
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkEnumeratePhysicalDevices", error);
    }

    for (const VkPhysicalDevice candidate : devices) {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(candidate, &properties);
        if (properties.apiVersion < VK_API_VERSION_1_0) {
            continue;
        }

        std::uint32_t extensionCount = 0;
        result = vkEnumerateDeviceExtensionProperties(candidate, nullptr, &extensionCount, nullptr);
        if (result != VK_SUCCESS) {
            continue;
        }
        std::vector<VkExtensionProperties> extensions(extensionCount);
        result = vkEnumerateDeviceExtensionProperties(candidate, nullptr, &extensionCount, extensions.data());
        if (result != VK_SUCCESS || !HasInstanceExtension(extensions, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
            continue;
        }

        std::uint32_t graphicsFamily = UINT32_MAX;
        std::uint32_t presentFamily = UINT32_MAX;
        if (!FindQueueFamilies(candidate, surface_, graphicsFamily, presentFamily)) {
            continue;
        }

        std::uint32_t formatCount = 0;
        std::uint32_t presentModeCount = 0;
        const VkResult formatResult = vkGetPhysicalDeviceSurfaceFormatsKHR(candidate, surface_, &formatCount, nullptr);
        const VkResult modeResult = vkGetPhysicalDeviceSurfacePresentModesKHR(candidate, surface_, &presentModeCount, nullptr);
        if (formatResult != VK_SUCCESS || modeResult != VK_SUCCESS || formatCount == 0 || presentModeCount == 0) {
            continue;
        }

        physicalDevice_ = candidate;
        graphicsQueueFamily_ = graphicsFamily;
        presentQueueFamily_ = presentFamily;
        deviceName_ = properties.deviceName;
        char driverInfo[96]{};
        std::snprintf(driverInfo, sizeof(driverInfo),
                      "%u.%u.%u API %u.%u.%u",
                      VK_VERSION_MAJOR(properties.driverVersion),
                      VK_VERSION_MINOR(properties.driverVersion),
                      VK_VERSION_PATCH(properties.driverVersion),
                      VK_VERSION_MAJOR(properties.apiVersion),
                      VK_VERSION_MINOR(properties.apiVersion),
                      VK_VERSION_PATCH(properties.apiVersion));
        driverInfo_ = driverInfo;
        EP_LOG_INFO("Selected Vulkan device: %s (%s).", deviceName_.c_str(), driverInfo_.c_str());
        return true;
    }

    error = "No Vulkan device supports graphics, Android surface presentation, and VK_KHR_swapchain.";
    EP_LOG_ERROR("%s", error.c_str());
    return false;
}

bool VulkanRenderer::CreateLogicalDevice(std::string& error) {
    const float queuePriority = 1.0f;
    std::vector<VkDeviceQueueCreateInfo> queueInfos;
    const std::array<std::uint32_t, 2> queueFamilies{graphicsQueueFamily_, presentQueueFamily_};
    for (std::size_t index = 0; index < queueFamilies.size(); ++index) {
        if (index == 1 && queueFamilies[index] == queueFamilies[0]) {
            continue;
        }
        VkDeviceQueueCreateInfo queueInfo{};
        queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueInfo.queueFamilyIndex = queueFamilies[index];
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &queuePriority;
        queueInfos.push_back(queueInfo);
    }

    const char* deviceExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkPhysicalDeviceFeatures enabledFeatures{};
    VkDeviceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.queueCreateInfoCount = static_cast<std::uint32_t>(queueInfos.size());
    createInfo.pQueueCreateInfos = queueInfos.data();
    createInfo.enabledExtensionCount = 1;
    createInfo.ppEnabledExtensionNames = deviceExtensions;
    createInfo.pEnabledFeatures = &enabledFeatures;

    VkResult result = vkCreateDevice(physicalDevice_, &createInfo, nullptr, &device_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateDevice", error);
    }

    vkGetDeviceQueue(device_, graphicsQueueFamily_, 0, &graphicsQueue_);
    vkGetDeviceQueue(device_, presentQueueFamily_, 0, &presentQueue_);
    return true;
}

bool VulkanRenderer::CreateCommandPool(std::string& error) {
    VkCommandPoolCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    createInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    createInfo.queueFamilyIndex = graphicsQueueFamily_;

    const VkResult result = vkCreateCommandPool(device_, &createInfo, nullptr, &commandPool_);
    return result == VK_SUCCESS || SetVulkanError(result, "vkCreateCommandPool", error);
}

void VulkanRenderer::CreateTimestampResources() noexcept {
    if (physicalDevice_ == VK_NULL_HANDLE || device_ == VK_NULL_HANDLE) {
        return;
    }
    std::uint32_t familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &familyCount, nullptr);
    if (graphicsQueueFamily_ >= familyCount) {
        return;
    }
    std::vector<VkQueueFamilyProperties> families;
    try {
        families.resize(familyCount);
    } catch (...) {
        timestampValidBits_ = 0u;
        EP_LOG_WARN("GPU timestamp query metadata allocation failed; using engine frame timing instead.");
        return;
    }
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &familyCount, families.data());
    timestampValidBits_ = families[graphicsQueueFamily_].timestampValidBits;
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physicalDevice_, &properties);
    timestampPeriodNanoseconds_ = static_cast<double>(properties.limits.timestampPeriod);
    if (timestampValidBits_ == 0u || !std::isfinite(timestampPeriodNanoseconds_) ||
        timestampPeriodNanoseconds_ <= 0.0) {
        timestampValidBits_ = 0u;
        timestampPeriodNanoseconds_ = 0.0;
        EP_LOG_INFO("GPU timestamp queries are unavailable; frame timing will use the engine delta.");
        return;
    }

    VkQueryPoolCreateInfo queryInfo{};
    queryInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    queryInfo.queryType = VK_QUERY_TYPE_TIMESTAMP;
    queryInfo.queryCount = 2u;
    const VkResult result = vkCreateQueryPool(device_, &queryInfo, nullptr, &timestampQueryPool_);
    if (result != VK_SUCCESS) {
        timestampQueryPool_ = VK_NULL_HANDLE;
        timestampValidBits_ = 0u;
        timestampPeriodNanoseconds_ = 0.0;
        EP_LOG_WARN("GPU timestamp query pool creation failed; using engine frame timing instead.");
        return;
    }
    EP_LOG_INFO("GPU timestamp timing is enabled (timestamp period %.3f ns).",
                timestampPeriodNanoseconds_);
}

void VulkanRenderer::UpdateTimestampMetrics() noexcept {
    if (timestampQueryPool_ == VK_NULL_HANDLE || !timestampResultsPending_) {
        return;
    }
    std::array<std::uint64_t, 2> timestamps{};
    const VkResult result = vkGetQueryPoolResults(device_, timestampQueryPool_, 0u, 2u,
        sizeof(timestamps), timestamps.data(), sizeof(std::uint64_t), VK_QUERY_RESULT_64_BIT);
    if (result == VK_SUCCESS) {
        std::uint64_t difference = timestamps[1] - timestamps[0];
        if (timestampValidBits_ < 64u) {
            difference &= (std::uint64_t{1} << timestampValidBits_) - 1u;
        }
        const double milliseconds = static_cast<double>(difference) *
                                    timestampPeriodNanoseconds_ / 1000000.0;
        if (std::isfinite(milliseconds) && milliseconds >= 0.0) {
            gpuFrameMilliseconds_ = milliseconds;
            gpuFrameTimeAvailable_ = true;
        }
        timestampResultsPending_ = false;
    } else if (result != VK_NOT_READY) {
        timestampResultsPending_ = false;
    }
}

void VulkanRenderer::DestroyTimestampResources() noexcept {
    if (device_ != VK_NULL_HANDLE && timestampQueryPool_ != VK_NULL_HANDLE) {
        vkDestroyQueryPool(device_, timestampQueryPool_, nullptr);
    }
    timestampQueryPool_ = VK_NULL_HANDLE;
    timestampValidBits_ = 0u;
    timestampPeriodNanoseconds_ = 0.0;
    gpuFrameMilliseconds_ = 0.0;
    timestampResultsPending_ = false;
    gpuFrameTimeAvailable_ = false;
}

void VulkanRenderer::Shutdown() noexcept {
    ready_ = false;
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
    }

    DestroySyncObjects();
    DestroyTimestampResources();
    DestroySwapchainResources();
    DestroyParticleResources();
    DestroyMeshCache();
    DestroyLightingResources();

    if (device_ != VK_NULL_HANDLE && commandPool_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, commandPool_, nullptr);
        commandPool_ = VK_NULL_HANDLE;
    }
    if (device_ != VK_NULL_HANDLE) {
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE;
    }
    if (instance_ != VK_NULL_HANDLE && surface_ != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
        surface_ = VK_NULL_HANDLE;
    }
    if (instance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
    }

    physicalDevice_ = VK_NULL_HANDLE;
    graphicsQueue_ = VK_NULL_HANDLE;
    presentQueue_ = VK_NULL_HANDLE;
    graphicsQueueFamily_ = UINT32_MAX;
    presentQueueFamily_ = UINT32_MAX;
    deviceName_.clear();
    driverInfo_.clear();
    drawCalls_ = 0;
    window_ = nullptr;
}

bool VulkanRenderer::SetVulkanError(VkResult result, const char* operation, std::string& error) const {
    error = std::string(operation) + " failed: " + VkResultName(result) +
            " (" + std::to_string(static_cast<int>(result)) + ").";
    EP_LOG_ERROR("%s", error.c_str());
    return false;
}

}  // namespace EnginePreview::Graphics
