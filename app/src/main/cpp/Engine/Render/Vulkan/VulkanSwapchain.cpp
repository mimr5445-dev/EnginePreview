#include "Engine/Render/Vulkan/VulkanRenderer.h"
#include "Engine/Render/Vulkan/VulkanInternal.h"

namespace EnginePreview::Graphics {
using namespace VulkanDetail;

bool VulkanRenderer::CreateSwapchainResources(std::string& error) {
    VkSurfaceCapabilitiesKHR capabilities{};
    VkResult result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physicalDevice_, surface_, &capabilities);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR", error);
    }
    if ((capabilities.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0) {
        error = "The Android Vulkan surface does not support color-attachment swapchain images.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }

    std::uint32_t formatCount = 0;
    result = vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice_, surface_, &formatCount, nullptr);
    if (result != VK_SUCCESS || formatCount == 0) {
        if (result != VK_SUCCESS) {
            return SetVulkanError(result, "vkGetPhysicalDeviceSurfaceFormatsKHR", error);
        }
        error = "The Android Vulkan surface reports no supported image formats.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    result = vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice_, surface_, &formatCount, formats.data());
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkGetPhysicalDeviceSurfaceFormatsKHR", error);
    }
    formats.resize(formatCount);

    std::uint32_t presentModeCount = 0;
    result = vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice_, surface_, &presentModeCount, nullptr);
    if (result != VK_SUCCESS || presentModeCount == 0) {
        if (result != VK_SUCCESS) {
            return SetVulkanError(result, "vkGetPhysicalDeviceSurfacePresentModesKHR", error);
        }
        error = "The Android Vulkan surface reports no supported present modes.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }
    std::vector<VkPresentModeKHR> presentModes(presentModeCount);
    result = vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice_, surface_, &presentModeCount, presentModes.data());
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkGetPhysicalDeviceSurfacePresentModesKHR", error);
    }
    presentModes.resize(presentModeCount);
    if (std::find(presentModes.begin(), presentModes.end(), VK_PRESENT_MODE_FIFO_KHR) == presentModes.end()) {
        error = "The Android Vulkan surface does not expose the required FIFO present mode.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }

    const VkSurfaceFormatKHR surfaceFormat = ChooseSurfaceFormat(formats);
    swapchainFormat_ = surfaceFormat.format;

    VkExtent2D extent{};
    if (capabilities.currentExtent.width != std::numeric_limits<std::uint32_t>::max()) {
        extent = capabilities.currentExtent;
    } else {
        const std::int32_t nativeWidth = ANativeWindow_getWidth(window_);
        const std::int32_t nativeHeight = ANativeWindow_getHeight(window_);
        if (nativeWidth <= 0 || nativeHeight <= 0) {
            error = "Android surface has no drawable size yet; waiting for a valid window.";
            EP_LOG_WARN("%s", error.c_str());
            return false;
        }
        extent.width = std::clamp(static_cast<std::uint32_t>(nativeWidth),
                                  capabilities.minImageExtent.width,
                                  capabilities.maxImageExtent.width);
        extent.height = std::clamp(static_cast<std::uint32_t>(nativeHeight),
                                   capabilities.minImageExtent.height,
                                   capabilities.maxImageExtent.height);
    }
    if (extent.width == 0 || extent.height == 0) {
        error = "Android Vulkan surface resolved to a zero-sized swapchain.";
        EP_LOG_WARN("%s", error.c_str());
        return false;
    }
    swapchainExtent_ = extent;

    std::uint32_t imageCount = capabilities.minImageCount + 1;
    if (capabilities.maxImageCount > 0 && imageCount > capabilities.maxImageCount) {
        imageCount = capabilities.maxImageCount;
    }

    VkSwapchainCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    createInfo.surface = surface_;
    createInfo.minImageCount = imageCount;
    createInfo.imageFormat = surfaceFormat.format;
    createInfo.imageColorSpace = surfaceFormat.colorSpace;
    createInfo.imageExtent = extent;
    createInfo.imageArrayLayers = 1;
    createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    createInfo.preTransform = capabilities.currentTransform;
    createInfo.compositeAlpha = ChooseCompositeAlpha(capabilities.supportedCompositeAlpha);
    createInfo.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    createInfo.clipped = VK_TRUE;
    createInfo.oldSwapchain = VK_NULL_HANDLE;

    std::array<std::uint32_t, 2> queueFamilyIndices{graphicsQueueFamily_, presentQueueFamily_};
    if (graphicsQueueFamily_ != presentQueueFamily_) {
        createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        createInfo.queueFamilyIndexCount = static_cast<std::uint32_t>(queueFamilyIndices.size());
        createInfo.pQueueFamilyIndices = queueFamilyIndices.data();
    } else {
        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    }

    result = vkCreateSwapchainKHR(device_, &createInfo, nullptr, &swapchain_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateSwapchainKHR", error);
    }

    std::uint32_t actualImageCount = 0;
    result = vkGetSwapchainImagesKHR(device_, swapchain_, &actualImageCount, nullptr);
    if (result != VK_SUCCESS || actualImageCount == 0) {
        if (result != VK_SUCCESS) {
            return SetVulkanError(result, "vkGetSwapchainImagesKHR", error);
        }
        error = "Vulkan created a swapchain with no images.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }
    swapchainImages_.resize(actualImageCount);
    result = vkGetSwapchainImagesKHR(device_, swapchain_, &actualImageCount, swapchainImages_.data());
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkGetSwapchainImagesKHR", error);
    }
    swapchainImages_.resize(actualImageCount);

    imageViews_.reserve(swapchainImages_.size());
    for (const VkImage image : swapchainImages_) {
        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = image;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = swapchainFormat_;
        viewInfo.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
        viewInfo.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
        viewInfo.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
        viewInfo.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.baseMipLevel = 0;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.baseArrayLayer = 0;
        viewInfo.subresourceRange.layerCount = 1;

        VkImageView imageView = VK_NULL_HANDLE;
        result = vkCreateImageView(device_, &viewInfo, nullptr, &imageView);
        if (result != VK_SUCCESS) {
            return SetVulkanError(result, "vkCreateImageView", error);
        }
        imageViews_.push_back(imageView);
    }

    return CreateDepthResources(error) &&
           CreateRenderPass(error) &&
           CreateGraphicsPipeline(error) &&
           CreateMeshPipeline(error) &&
           CreateParticlePipelines(error) &&
           CreateFramebuffers(error) &&
           CreateCommandBuffers(error);
}

bool VulkanRenderer::CreateDepthResources(std::string& error) {
    constexpr std::array<VkFormat, 3> candidates{
        VK_FORMAT_D32_SFLOAT,
        VK_FORMAT_D24_UNORM_S8_UINT,
        VK_FORMAT_D16_UNORM,
    };
    for (const VkFormat candidate : candidates) {
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(physicalDevice_, candidate, &properties);
        if ((properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0) {
            depthFormat_ = candidate;
            break;
        }
    }
    if (depthFormat_ == VK_FORMAT_UNDEFINED) {
        error = "The selected Vulkan device exposes no supported depth attachment format.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = depthFormat_;
    imageInfo.extent = {swapchainExtent_.width, swapchainExtent_.height, 1};
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkResult result = vkCreateImage(device_, &imageInfo, nullptr, &depthImage_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateImage(depth)", error);
    }

    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(device_, depthImage_, &requirements);
    std::uint32_t memoryTypeIndex = 0;
    VkMemoryPropertyFlags memoryProperties = 0;
    if (!FindMemoryType(physicalDevice_, requirements.memoryTypeBits, 0,
                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                        memoryTypeIndex, memoryProperties)) {
        error = "Vulkan provides no compatible memory type for the depth attachment.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }

    VkMemoryAllocateInfo allocationInfo{};
    allocationInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocationInfo.allocationSize = requirements.size;
    allocationInfo.memoryTypeIndex = memoryTypeIndex;
    result = vkAllocateMemory(device_, &allocationInfo, nullptr, &depthImageMemory_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkAllocateMemory(depth)", error);
    }
    result = vkBindImageMemory(device_, depthImage_, depthImageMemory_, 0);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkBindImageMemory(depth)", error);
    }

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = depthImage_;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = depthFormat_;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;
    result = vkCreateImageView(device_, &viewInfo, nullptr, &depthImageView_);
    return result == VK_SUCCESS || SetVulkanError(result, "vkCreateImageView(depth)", error);
}

bool VulkanRenderer::CreateFramebuffers(std::string& error) {
    framebuffers_.reserve(imageViews_.size());
    for (const VkImageView imageView : imageViews_) {
        const std::array<VkImageView, 2> attachments{imageView, depthImageView_};
        VkFramebufferCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        createInfo.renderPass = renderPass_;
        createInfo.attachmentCount = static_cast<std::uint32_t>(attachments.size());
        createInfo.pAttachments = attachments.data();
        createInfo.width = swapchainExtent_.width;
        createInfo.height = swapchainExtent_.height;
        createInfo.layers = 1;

        VkFramebuffer framebuffer = VK_NULL_HANDLE;
        const VkResult result = vkCreateFramebuffer(device_, &createInfo, nullptr, &framebuffer);
        if (result != VK_SUCCESS) {
            return SetVulkanError(result, "vkCreateFramebuffer", error);
        }
        framebuffers_.push_back(framebuffer);
    }
    return true;
}

bool VulkanRenderer::CreateCommandBuffers(std::string& error) {
    if (framebuffers_.empty()) {
        error = "Cannot allocate Vulkan command buffers without swapchain framebuffers.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }

    commandBuffers_.resize(framebuffers_.size(), VK_NULL_HANDLE);
    VkCommandBufferAllocateInfo allocateInfo{};
    allocateInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocateInfo.commandPool = commandPool_;
    allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocateInfo.commandBufferCount = static_cast<std::uint32_t>(commandBuffers_.size());

    const VkResult result = vkAllocateCommandBuffers(device_, &allocateInfo, commandBuffers_.data());
    if (result != VK_SUCCESS) {
        commandBuffers_.clear();
        return SetVulkanError(result, "vkAllocateCommandBuffers", error);
    }
    return true;
}

bool VulkanRenderer::CreateSyncObjects(std::string& error) {
    VkSemaphoreCreateInfo semaphoreInfo{};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkResult result = vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &imageAvailableSemaphore_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateSemaphore(imageAvailable)", error);
    }
    renderFinishedSemaphores_.resize(swapchainImages_.size(), VK_NULL_HANDLE);
    for (VkSemaphore& semaphore : renderFinishedSemaphores_) {
        result = vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &semaphore);
        if (result != VK_SUCCESS) {
            return SetVulkanError(result, "vkCreateSemaphore(renderFinished)", error);
        }
    }

    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    result = vkCreateFence(device_, &fenceInfo, nullptr, &inFlightFence_);
    return result == VK_SUCCESS || SetVulkanError(result, "vkCreateFence", error);
}

bool VulkanRenderer::RecreateSwapchain(std::string& error) {
    error.clear();
    if (device_ == VK_NULL_HANDLE || surface_ == VK_NULL_HANDLE || window_ == nullptr) {
        error = "Cannot recreate the Vulkan swapchain without a live device, surface, and Android window.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }

    ready_ = false;
    const VkResult idleResult = vkDeviceWaitIdle(device_);
    if (idleResult != VK_SUCCESS) {
        return SetVulkanError(idleResult, "vkDeviceWaitIdle(swapchain recreation)", error);
    }

    DestroySyncObjects();
    DestroySwapchainResources();
    if (!CreateSwapchainResources(error) || !CreateSyncObjects(error)) {
        return false;
    }

    ready_ = true;
    EP_LOG_INFO("Recreated Vulkan swapchain (%ux%u).", swapchainExtent_.width, swapchainExtent_.height);
    return true;
}

void VulkanRenderer::DestroySyncObjects() noexcept {
    if (device_ == VK_NULL_HANDLE) {
        imageAvailableSemaphore_ = VK_NULL_HANDLE;
        renderFinishedSemaphores_.clear();
        inFlightFence_ = VK_NULL_HANDLE;
        return;
    }
    if (inFlightFence_ != VK_NULL_HANDLE) {
        vkDestroyFence(device_, inFlightFence_, nullptr);
        inFlightFence_ = VK_NULL_HANDLE;
    }
    for (const VkSemaphore semaphore : renderFinishedSemaphores_) {
        if (semaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, semaphore, nullptr);
        }
    }
    renderFinishedSemaphores_.clear();
    if (imageAvailableSemaphore_ != VK_NULL_HANDLE) {
        vkDestroySemaphore(device_, imageAvailableSemaphore_, nullptr);
        imageAvailableSemaphore_ = VK_NULL_HANDLE;
    }
}

void VulkanRenderer::DestroyDepthResources() noexcept {
    if (device_ != VK_NULL_HANDLE && depthImageView_ != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, depthImageView_, nullptr);
    }
    depthImageView_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && depthImage_ != VK_NULL_HANDLE) {
        vkDestroyImage(device_, depthImage_, nullptr);
    }
    depthImage_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && depthImageMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, depthImageMemory_, nullptr);
    }
    depthImageMemory_ = VK_NULL_HANDLE;
    depthFormat_ = VK_FORMAT_UNDEFINED;
}

void VulkanRenderer::DestroySwapchainResources() noexcept {
    if (device_ == VK_NULL_HANDLE) {
        commandBuffers_.clear();
        framebuffers_.clear();
        imageViews_.clear();
        swapchainImages_.clear();
        swapchain_ = VK_NULL_HANDLE;
        renderPass_ = VK_NULL_HANDLE;
        pipelineLayout_ = VK_NULL_HANDLE;
        graphicsPipeline_ = VK_NULL_HANDLE;
        meshPipelineLayout_ = VK_NULL_HANDLE;
        meshPipeline_ = VK_NULL_HANDLE;
        DestroyParticlePipelines();
        DestroyDepthResources();
        return;
    }

    if (commandPool_ != VK_NULL_HANDLE && !commandBuffers_.empty()) {
        vkFreeCommandBuffers(device_, commandPool_, static_cast<std::uint32_t>(commandBuffers_.size()), commandBuffers_.data());
        commandBuffers_.clear();
    }
    for (const VkFramebuffer framebuffer : framebuffers_) {
        if (framebuffer != VK_NULL_HANDLE) {
            vkDestroyFramebuffer(device_, framebuffer, nullptr);
        }
    }
    framebuffers_.clear();
    DestroyDepthResources();

    if (graphicsPipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, graphicsPipeline_, nullptr);
        graphicsPipeline_ = VK_NULL_HANDLE;
    }
    if (pipelineLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, pipelineLayout_, nullptr);
        pipelineLayout_ = VK_NULL_HANDLE;
    }
    if (meshPipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, meshPipeline_, nullptr);
        meshPipeline_ = VK_NULL_HANDLE;
    }
    if (meshPipelineLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, meshPipelineLayout_, nullptr);
        meshPipelineLayout_ = VK_NULL_HANDLE;
    }
    DestroyParticlePipelines();
    if (renderPass_ != VK_NULL_HANDLE) {
        vkDestroyRenderPass(device_, renderPass_, nullptr);
        renderPass_ = VK_NULL_HANDLE;
    }
    for (const VkImageView imageView : imageViews_) {
        if (imageView != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, imageView, nullptr);
        }
    }
    imageViews_.clear();
    swapchainImages_.clear();

    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
        swapchain_ = VK_NULL_HANDLE;
    }
    swapchainFormat_ = VK_FORMAT_UNDEFINED;
    depthFormat_ = VK_FORMAT_UNDEFINED;
    swapchainExtent_ = {};
}

}  // namespace EnginePreview::Graphics
