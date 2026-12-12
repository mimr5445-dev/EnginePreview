#include "Engine/Render/Vulkan/VulkanRenderer.h"
#include "Engine/Render/Vulkan/VulkanInternal.h"

namespace EnginePreview::Graphics {
using namespace VulkanDetail;

bool VulkanRenderer::CreateLightingResources(std::string& error) {
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = sizeof(SceneUniforms);
    bufferInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &lightingUniformBuffer_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateBuffer(scene lighting)", error);
    }

    VkMemoryRequirements memoryRequirements{};
    vkGetBufferMemoryRequirements(device_, lightingUniformBuffer_, &memoryRequirements);
    std::uint32_t memoryTypeIndex = 0;
    if (!FindMemoryType(physicalDevice_, memoryRequirements.memoryTypeBits,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
                        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                        memoryTypeIndex, lightingUniformMemoryProperties_)) {
        error = "Vulkan exposes no host-visible memory for per-frame light/camera data.";
        return false;
    }
    VkMemoryAllocateInfo allocationInfo{};
    allocationInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocationInfo.allocationSize = memoryRequirements.size;
    allocationInfo.memoryTypeIndex = memoryTypeIndex;
    result = vkAllocateMemory(device_, &allocationInfo, nullptr, &lightingUniformMemory_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkAllocateMemory(scene lighting)", error);
    }
    result = vkBindBufferMemory(device_, lightingUniformBuffer_, lightingUniformMemory_, 0);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkBindBufferMemory(scene lighting)", error);
    }
    result = vkMapMemory(device_, lightingUniformMemory_, 0, memoryRequirements.size,
                          0, &lightingUniformMapped_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkMapMemory(scene lighting)", error);
    }

    const std::array<VkDescriptorSetLayoutBinding, 2> globalBindings{{
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
         VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
         VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    }};
    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = static_cast<std::uint32_t>(globalBindings.size());
    layoutInfo.pBindings = globalBindings.data();
    result = vkCreateDescriptorSetLayout(device_, &layoutInfo, nullptr,
                                         &globalDescriptorSetLayout_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateDescriptorSetLayout(global)", error);
    }

    std::array<VkDescriptorSetLayoutBinding, kMaterialTextureCount> materialBindings{};
    for (std::uint32_t index = 0; index < materialBindings.size(); ++index) {
        materialBindings[index] = {
            index, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
            VK_SHADER_STAGE_FRAGMENT_BIT, nullptr,
        };
    }
    layoutInfo.bindingCount = static_cast<std::uint32_t>(materialBindings.size());
    layoutInfo.pBindings = materialBindings.data();
    result = vkCreateDescriptorSetLayout(device_, &layoutInfo, nullptr,
                                         &materialDescriptorSetLayout_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateDescriptorSetLayout(material)", error);
    }

    constexpr std::uint32_t descriptorSetCount = kMaximumCachedMaterials + 1;
    const std::array<VkDescriptorPoolSize, 2> poolSizes{{
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
         1 + kMaximumCachedMaterials * static_cast<std::uint32_t>(kMaterialTextureCount)},
    }};
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = descriptorSetCount;
    poolInfo.poolSizeCount = static_cast<std::uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();
    result = vkCreateDescriptorPool(device_, &poolInfo, nullptr, &descriptorPool_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateDescriptorPool(PBR)", error);
    }

    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.mipLodBias = 0.0f;
    samplerInfo.anisotropyEnable = VK_FALSE;
    samplerInfo.maxAnisotropy = 1.0f;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = 0.0f;
    samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    result = vkCreateSampler(device_, &samplerInfo, nullptr, &textureSampler_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateSampler(material)", error);
    }

    samplerInfo.magFilter = VK_FILTER_NEAREST;
    samplerInfo.minFilter = VK_FILTER_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    result = vkCreateSampler(device_, &samplerInfo, nullptr, &shadowSampler_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateSampler(shadow)", error);
    }

    defaultBaseColorTexture_ = MakeSolidTexture({255, 255, 255, 255}, TextureColorSpace::SRGB);
    defaultNormalTexture_ = MakeSolidTexture({128, 128, 255, 255}, TextureColorSpace::Linear);
    defaultMetallicRoughnessTexture_ = MakeSolidTexture({255, 255, 0, 255}, TextureColorSpace::Linear);
    defaultOcclusionTexture_ = MakeSolidTexture({255, 255, 255, 255}, TextureColorSpace::Linear);
    defaultEnvironmentTexture_ = MakeSolidTexture({255, 255, 255, 255}, TextureColorSpace::SRGB);
    if (!EnsureTexture(defaultBaseColorTexture_, error) ||
        !EnsureTexture(defaultNormalTexture_, error) ||
        !EnsureTexture(defaultMetallicRoughnessTexture_, error) ||
        !EnsureTexture(defaultOcclusionTexture_, error) ||
        !EnsureTexture(defaultEnvironmentTexture_, error)) {
        return false;
    }

    if (!CreateShadowResources(error)) {
        return false;
    }

    const VkDescriptorSetLayout globalLayout = globalDescriptorSetLayout_;
    VkDescriptorSetAllocateInfo setInfo{};
    setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    setInfo.descriptorPool = descriptorPool_;
    setInfo.descriptorSetCount = 1;
    setInfo.pSetLayouts = &globalLayout;
    result = vkAllocateDescriptorSets(device_, &setInfo, &globalDescriptorSet_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkAllocateDescriptorSets(global)", error);
    }

    VkDescriptorBufferInfo uniformInfo{};
    uniformInfo.buffer = lightingUniformBuffer_;
    uniformInfo.offset = 0;
    uniformInfo.range = sizeof(SceneUniforms);
    VkDescriptorImageInfo shadowImageInfo{};
    shadowImageInfo.sampler = shadowSampler_;
    shadowImageInfo.imageView = shadowMapView_;
    shadowImageInfo.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    const std::array<VkWriteDescriptorSet, 2> globalWrites{{
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, globalDescriptorSet_, 0, 0, 1,
         VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &uniformInfo, nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, globalDescriptorSet_, 1, 0, 1,
         VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &shadowImageInfo, nullptr, nullptr},
    }};
    vkUpdateDescriptorSets(device_, static_cast<std::uint32_t>(globalWrites.size()),
                           globalWrites.data(), 0, nullptr);
    return CreateShadowPipeline(error);
}

bool VulkanRenderer::EnsureTexture(const TexturePtr& texture, std::string& error) {
    if (texture == nullptr || texture->Width() == 0 || texture->Height() == 0 ||
        texture->Pixels().empty()) {
        error = "Cannot upload an empty Vulkan texture resource.";
        return false;
    }
    const auto existing = gpuTextures_.find(texture->Id());
    if (existing != gpuTextures_.end()) {
        if (existing->second.source != texture) {
            error = "Two distinct texture resources reported the same resource ID.";
            return false;
        }
        return true;
    }

    const VkFormat format = texture->ColorSpace() == TextureColorSpace::SRGB
        ? VK_FORMAT_R8G8B8A8_SRGB
        : VK_FORMAT_R8G8B8A8_UNORM;
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory imageMemory = VK_NULL_HANDLE;
    VkImageView imageView = VK_NULL_HANDLE;
    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    VkCommandBuffer uploadCommand = VK_NULL_HANDLE;
    const auto cleanup = [&]() {
        if (uploadCommand != VK_NULL_HANDLE && commandPool_ != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(device_, commandPool_, 1, &uploadCommand);
        }
        if (stagingBuffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, stagingBuffer, nullptr);
        }
        if (stagingMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, stagingMemory, nullptr);
        }
        if (imageView != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, imageView, nullptr);
        }
        if (image != VK_NULL_HANDLE) {
            vkDestroyImage(device_, image, nullptr);
        }
        if (imageMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, imageMemory, nullptr);
        }
    };

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = format;
    imageInfo.extent = {texture->Width(), texture->Height(), 1};
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkResult result = vkCreateImage(device_, &imageInfo, nullptr, &image);
    if (result != VK_SUCCESS) {
        cleanup();
        return SetVulkanError(result, "vkCreateImage(material texture)", error);
    }

    VkMemoryRequirements imageRequirements{};
    vkGetImageMemoryRequirements(device_, image, &imageRequirements);
    std::uint32_t imageMemoryType = 0;
    VkMemoryPropertyFlags imageProperties = 0;
    if (!FindMemoryType(physicalDevice_, imageRequirements.memoryTypeBits, 0,
                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                        imageMemoryType, imageProperties)) {
        cleanup();
        error = "Vulkan exposes no compatible memory for a material texture.";
        return false;
    }
    VkMemoryAllocateInfo imageAllocation{};
    imageAllocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    imageAllocation.allocationSize = imageRequirements.size;
    imageAllocation.memoryTypeIndex = imageMemoryType;
    result = vkAllocateMemory(device_, &imageAllocation, nullptr, &imageMemory);
    if (result != VK_SUCCESS) {
        cleanup();
        return SetVulkanError(result, "vkAllocateMemory(material texture)", error);
    }
    result = vkBindImageMemory(device_, image, imageMemory, 0);
    if (result != VK_SUCCESS) {
        cleanup();
        return SetVulkanError(result, "vkBindImageMemory(material texture)", error);
    }

    const VkDeviceSize pixelBytes = static_cast<VkDeviceSize>(texture->Pixels().size());
    VkBufferCreateInfo stagingInfo{};
    stagingInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    stagingInfo.size = pixelBytes;
    stagingInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    stagingInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    result = vkCreateBuffer(device_, &stagingInfo, nullptr, &stagingBuffer);
    if (result != VK_SUCCESS) {
        cleanup();
        return SetVulkanError(result, "vkCreateBuffer(texture staging)", error);
    }
    VkMemoryRequirements stagingRequirements{};
    vkGetBufferMemoryRequirements(device_, stagingBuffer, &stagingRequirements);
    std::uint32_t stagingMemoryType = 0;
    VkMemoryPropertyFlags stagingProperties = 0;
    if (!FindMemoryType(physicalDevice_, stagingRequirements.memoryTypeBits,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
                        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                        stagingMemoryType, stagingProperties)) {
        cleanup();
        error = "Vulkan exposes no host-visible memory for texture staging data.";
        return false;
    }
    VkMemoryAllocateInfo stagingAllocation{};
    stagingAllocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    stagingAllocation.allocationSize = stagingRequirements.size;
    stagingAllocation.memoryTypeIndex = stagingMemoryType;
    result = vkAllocateMemory(device_, &stagingAllocation, nullptr, &stagingMemory);
    if (result != VK_SUCCESS) {
        cleanup();
        return SetVulkanError(result, "vkAllocateMemory(texture staging)", error);
    }
    result = vkBindBufferMemory(device_, stagingBuffer, stagingMemory, 0);
    if (result != VK_SUCCESS) {
        cleanup();
        return SetVulkanError(result, "vkBindBufferMemory(texture staging)", error);
    }
    void* mapped = nullptr;
    result = vkMapMemory(device_, stagingMemory, 0, stagingRequirements.size, 0, &mapped);
    if (result != VK_SUCCESS) {
        cleanup();
        return SetVulkanError(result, "vkMapMemory(texture staging)", error);
    }
    std::memcpy(mapped, texture->Pixels().data(), texture->Pixels().size());
    if ((stagingProperties & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) == 0) {
        VkMappedMemoryRange range{};
        range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
        range.memory = stagingMemory;
        range.offset = 0;
        range.size = VK_WHOLE_SIZE;
        result = vkFlushMappedMemoryRanges(device_, 1, &range);
    }
    vkUnmapMemory(device_, stagingMemory);
    if (result != VK_SUCCESS) {
        cleanup();
        return SetVulkanError(result, "vkFlushMappedMemoryRanges(texture staging)", error);
    }

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.components = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
                           VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY};
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;
    result = vkCreateImageView(device_, &viewInfo, nullptr, &imageView);
    if (result != VK_SUCCESS) {
        cleanup();
        return SetVulkanError(result, "vkCreateImageView(material texture)", error);
    }

    VkCommandBufferAllocateInfo commandAllocation{};
    commandAllocation.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    commandAllocation.commandPool = commandPool_;
    commandAllocation.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commandAllocation.commandBufferCount = 1;
    result = vkAllocateCommandBuffers(device_, &commandAllocation, &uploadCommand);
    if (result != VK_SUCCESS) {
        cleanup();
        return SetVulkanError(result, "vkAllocateCommandBuffers(texture upload)", error);
    }
    VkCommandBufferBeginInfo commandBegin{};
    commandBegin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    commandBegin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = vkBeginCommandBuffer(uploadCommand, &commandBegin);
    if (result != VK_SUCCESS) {
        cleanup();
        return SetVulkanError(result, "vkBeginCommandBuffer(texture upload)", error);
    }
    VkImageMemoryBarrier toTransfer{};
    toTransfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    toTransfer.srcAccessMask = 0;
    toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    toTransfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toTransfer.image = image;
    toTransfer.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    toTransfer.subresourceRange.baseMipLevel = 0;
    toTransfer.subresourceRange.levelCount = 1;
    toTransfer.subresourceRange.baseArrayLayer = 0;
    toTransfer.subresourceRange.layerCount = 1;
    vkCmdPipelineBarrier(uploadCommand, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr,
                         1, &toTransfer);
    VkBufferImageCopy copy{};
    copy.bufferOffset = 0;
    copy.bufferRowLength = 0;
    copy.bufferImageHeight = 0;
    copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    copy.imageSubresource.mipLevel = 0;
    copy.imageSubresource.baseArrayLayer = 0;
    copy.imageSubresource.layerCount = 1;
    copy.imageOffset = {0, 0, 0};
    copy.imageExtent = {texture->Width(), texture->Height(), 1};
    vkCmdCopyBufferToImage(uploadCommand, stagingBuffer, image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    VkImageMemoryBarrier toShader{};
    toShader.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    toShader.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    toShader.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    toShader.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    toShader.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    toShader.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toShader.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toShader.image = image;
    toShader.subresourceRange = toTransfer.subresourceRange;
    vkCmdPipelineBarrier(uploadCommand, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                         1, &toShader);
    result = vkEndCommandBuffer(uploadCommand);
    if (result != VK_SUCCESS) {
        cleanup();
        return SetVulkanError(result, "vkEndCommandBuffer(texture upload)", error);
    }
    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &uploadCommand;
    result = vkQueueSubmit(graphicsQueue_, 1, &submitInfo, VK_NULL_HANDLE);
    if (result == VK_SUCCESS) {
        result = vkQueueWaitIdle(graphicsQueue_);
    }
    if (result != VK_SUCCESS) {
        cleanup();
        return SetVulkanError(result, "vkQueueSubmit(texture upload)", error);
    }

    vkFreeCommandBuffers(device_, commandPool_, 1, &uploadCommand);
    uploadCommand = VK_NULL_HANDLE;
    vkDestroyBuffer(device_, stagingBuffer, nullptr);
    stagingBuffer = VK_NULL_HANDLE;
    vkFreeMemory(device_, stagingMemory, nullptr);
    stagingMemory = VK_NULL_HANDLE;

    GpuTexture gpuTexture{};
    gpuTexture.source = texture;
    gpuTexture.image = image;
    gpuTexture.memory = imageMemory;
    gpuTexture.view = imageView;
    try {
        const auto [entry, inserted] = gpuTextures_.emplace(texture->Id(), std::move(gpuTexture));
        if (!inserted) {
            if (entry->second.source != texture) {
                error = "Two distinct texture resources reported the same resource ID.";
            }
            cleanup();
            return error.empty();
        }
    } catch (...) {
        cleanup();
        error = "Could not allocate the Vulkan texture-cache entry.";
        return false;
    }
    image = VK_NULL_HANDLE;
    imageMemory = VK_NULL_HANDLE;
    imageView = VK_NULL_HANDLE;
    return true;
}

bool VulkanRenderer::EnsureMaterial(const EnginePreview::EngineCore::Geometry::MaterialPtr& material,
                                    const TexturePtr& environmentTexture,
                                    std::string& error) {
    if (material == nullptr) {
        error = "A renderable scene object has no PBR material resource.";
        return false;
    }
    const std::array<TexturePtr, kMaterialTextureCount> textures{{
        material->baseColorTexture != nullptr ? material->baseColorTexture : defaultBaseColorTexture_,
        material->normalTexture != nullptr ? material->normalTexture : defaultNormalTexture_,
        material->metallicRoughnessTexture != nullptr
            ? material->metallicRoughnessTexture : defaultMetallicRoughnessTexture_,
        material->occlusionTexture != nullptr ? material->occlusionTexture : defaultOcclusionTexture_,
        environmentTexture != nullptr ? environmentTexture : defaultEnvironmentTexture_,
    }};
    for (const TexturePtr& texture : textures) {
        if (!EnsureTexture(texture, error)) {
            return false;
        }
    }

    auto found = gpuMaterials_.find(material.get());
    if (found == gpuMaterials_.end()) {
        if (gpuMaterials_.size() >= kMaximumCachedMaterials) {
            error = "Vulkan material descriptor cache reached its configured mobile limit.";
            return false;
        }
        const VkDescriptorSetLayout layout = materialDescriptorSetLayout_;
        VkDescriptorSetAllocateInfo allocateInfo{};
        allocateInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocateInfo.descriptorPool = descriptorPool_;
        allocateInfo.descriptorSetCount = 1;
        allocateInfo.pSetLayouts = &layout;
        VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
        const VkResult result = vkAllocateDescriptorSets(device_, &allocateInfo, &descriptorSet);
        if (result != VK_SUCCESS) {
            return SetVulkanError(result, "vkAllocateDescriptorSets(material)", error);
        }
        GpuMaterial gpuMaterial{};
        gpuMaterial.source = material;
        gpuMaterial.descriptorSet = descriptorSet;
        try {
            found = gpuMaterials_.emplace(material.get(), std::move(gpuMaterial)).first;
        } catch (...) {
            error = "Could not allocate the Vulkan material-cache entry.";
            return false;
        }
    } else if (found->second.source != material) {
        error = "Two distinct material resources share the same host address.";
        return false;
    }

    std::array<EnginePreview::EngineCore::Geometry::TextureId, kMaterialTextureCount> ids{};
    std::array<VkDescriptorImageInfo, kMaterialTextureCount> imageInfos{};
    for (std::size_t index = 0; index < textures.size(); ++index) {
        ids[index] = textures[index]->Id();
        const auto gpuTexture = gpuTextures_.find(ids[index]);
        if (gpuTexture == gpuTextures_.end()) {
            error = "A material texture was not present in the Vulkan image cache.";
            return false;
        }
        imageInfos[index].sampler = textureSampler_;
        imageInfos[index].imageView = gpuTexture->second.view;
        imageInfos[index].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    GpuMaterial& gpuMaterial = found->second;
    if (!gpuMaterial.descriptorsValid || gpuMaterial.textureIds != ids) {
        std::array<VkWriteDescriptorSet, kMaterialTextureCount> writes{};
        for (std::uint32_t index = 0; index < writes.size(); ++index) {
            writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[index].dstSet = gpuMaterial.descriptorSet;
            writes[index].dstBinding = index;
            writes[index].descriptorCount = 1;
            writes[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[index].pImageInfo = &imageInfos[index];
        }
        vkUpdateDescriptorSets(device_, static_cast<std::uint32_t>(writes.size()),
                               writes.data(), 0, nullptr);
        gpuMaterial.textureIds = ids;
        gpuMaterial.descriptorsValid = true;
    }
    return true;
}

bool VulkanRenderer::EnsureSceneResources(
    const EnginePreview::EngineCore::Scene::Scene& scene,
    std::string& error) {
    if (!scene.IsActive()) {
        return true;
    }
    const TexturePtr environmentTexture = scene.Lights().environmentTexture;
    if (environmentTexture != nullptr && !EnsureTexture(environmentTexture, error)) {
        return false;
    }
    MeshUploadContext context{this, &error, environmentTexture, true};
    scene.Graph().Traverse(&VulkanRenderer::EnsureMeshUploaded, &context);
    return context.success;
}

void VulkanRenderer::EnsureMeshUploaded(
    const EnginePreview::EngineCore::Scene::SceneObject& object,
    void* context) noexcept {
    auto* const upload = static_cast<MeshUploadContext*>(context);
    if (upload == nullptr || upload->renderer == nullptr || upload->error == nullptr ||
        !upload->success || !object.IsActiveInHierarchy()) {
        return;
    }
    const auto& mesh = object.MeshResource();
    if (mesh == nullptr) {
        return;
    }
    if (!upload->renderer->UploadMesh(mesh, *upload->error) ||
        !upload->renderer->EnsureMaterial(object.GetMaterialResource(),
                                          upload->environmentTexture, *upload->error)) {
        upload->success = false;
    }
}

bool VulkanRenderer::UploadMesh(
    const EnginePreview::EngineCore::Geometry::MeshPtr& mesh,
    std::string& error) {
    if (mesh == nullptr || !mesh->IsValid()) {
        error = "Cannot upload an empty or invalid scene mesh.";
        return false;
    }
    if (gpuMeshes_.find(mesh->Id()) != gpuMeshes_.end()) {
        return true;
    }
    if (device_ == VK_NULL_HANDLE || physicalDevice_ == VK_NULL_HANDLE) {
        error = "Cannot upload a scene mesh without a live Vulkan device.";
        return false;
    }
    if (mesh->Indices().size() > std::numeric_limits<std::uint32_t>::max()) {
        error = "Scene mesh index count exceeds Vulkan's 32-bit indexed-draw limit.";
        return false;
    }

    const VkDeviceSize vertexBytes =
        static_cast<VkDeviceSize>(mesh->Vertices().size()) * sizeof(Vertex);
    const VkDeviceSize indexOffset = (vertexBytes + sizeof(std::uint32_t) - 1u) &
                                     ~(static_cast<VkDeviceSize>(sizeof(std::uint32_t)) - 1u);
    const VkDeviceSize indexBytes =
        static_cast<VkDeviceSize>(mesh->Indices().size()) * sizeof(std::uint32_t);
    if (indexBytes > std::numeric_limits<VkDeviceSize>::max() - indexOffset) {
        error = "Scene mesh byte size exceeds Vulkan's addressable buffer range.";
        return false;
    }

    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = indexOffset + indexBytes;
    bufferInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &buffer);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateBuffer(scene mesh)", error);
    }

    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device_, buffer, &requirements);
    std::uint32_t memoryTypeIndex = 0;
    VkMemoryPropertyFlags memoryProperties = 0;
    constexpr VkMemoryPropertyFlags preferredProperties =
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    if (!FindMemoryType(physicalDevice_, requirements.memoryTypeBits,
                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, preferredProperties,
                        memoryTypeIndex, memoryProperties)) {
        vkDestroyBuffer(device_, buffer, nullptr);
        error = "Vulkan exposes no host-visible memory for immutable scene meshes.";
        EP_LOG_ERROR("%s", error.c_str());
        return false;
    }

    VkMemoryAllocateInfo allocationInfo{};
    allocationInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocationInfo.allocationSize = requirements.size;
    allocationInfo.memoryTypeIndex = memoryTypeIndex;
    result = vkAllocateMemory(device_, &allocationInfo, nullptr, &memory);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, buffer, nullptr);
        return SetVulkanError(result, "vkAllocateMemory(scene mesh)", error);
    }
    result = vkBindBufferMemory(device_, buffer, memory, 0);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        return SetVulkanError(result, "vkBindBufferMemory(scene mesh)", error);
    }

    void* mapped = nullptr;
    result = vkMapMemory(device_, memory, 0, requirements.size, 0, &mapped);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        return SetVulkanError(result, "vkMapMemory(scene mesh)", error);
    }
    std::memcpy(mapped, mesh->Vertices().data(), static_cast<std::size_t>(vertexBytes));
    auto* const indexData = static_cast<std::uint8_t*>(mapped) + indexOffset;
    std::memcpy(indexData, mesh->Indices().data(), static_cast<std::size_t>(indexBytes));
    if ((memoryProperties & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) == 0) {
        VkMappedMemoryRange range{};
        range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
        range.memory = memory;
        range.offset = 0;
        range.size = VK_WHOLE_SIZE;
        result = vkFlushMappedMemoryRanges(device_, 1, &range);
    }
    vkUnmapMemory(device_, memory);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        return SetVulkanError(result, "vkFlushMappedMemoryRanges(scene mesh)", error);
    }

    GpuMesh gpuMesh{};
    gpuMesh.source = mesh;
    gpuMesh.buffer = buffer;
    gpuMesh.memory = memory;
    gpuMesh.indexOffset = indexOffset;
    gpuMesh.indexCount = static_cast<std::uint32_t>(mesh->Indices().size());
    try {
        const auto [entry, inserted] = gpuMeshes_.emplace(mesh->Id(), std::move(gpuMesh));
        if (!inserted) {
            vkDestroyBuffer(device_, buffer, nullptr);
            vkFreeMemory(device_, memory, nullptr);
            if (entry->second.source != mesh) {
                error = "Two distinct scene meshes reported the same resource ID.";
                return false;
            }
        }
    } catch (...) {
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        error = "Could not allocate the Vulkan scene-mesh cache entry.";
        return false;
    }
    return true;
}

void VulkanRenderer::DestroyMeshCache() noexcept {
    for (auto& entry : gpuMeshes_) {
        GpuMesh& mesh = entry.second;
        if (device_ != VK_NULL_HANDLE && mesh.buffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, mesh.buffer, nullptr);
        }
        if (device_ != VK_NULL_HANDLE && mesh.memory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, mesh.memory, nullptr);
        }
        mesh.buffer = VK_NULL_HANDLE;
        mesh.memory = VK_NULL_HANDLE;
    }
    gpuMeshes_.clear();
}

void VulkanRenderer::DestroyTextureCache() noexcept {
    for (auto& entry : gpuTextures_) {
        GpuTexture& texture = entry.second;
        if (device_ != VK_NULL_HANDLE && texture.view != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, texture.view, nullptr);
        }
        if (device_ != VK_NULL_HANDLE && texture.image != VK_NULL_HANDLE) {
            vkDestroyImage(device_, texture.image, nullptr);
        }
        if (device_ != VK_NULL_HANDLE && texture.memory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, texture.memory, nullptr);
        }
        texture.view = VK_NULL_HANDLE;
        texture.image = VK_NULL_HANDLE;
        texture.memory = VK_NULL_HANDLE;
    }
    gpuTextures_.clear();
}

void VulkanRenderer::DestroyLightingResources() noexcept {
    gpuMaterials_.clear();

    if (device_ != VK_NULL_HANDLE && shadowPipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, shadowPipeline_, nullptr);
    }
    shadowPipeline_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && shadowPipelineLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, shadowPipelineLayout_, nullptr);
    }
    shadowPipelineLayout_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && descriptorPool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_, descriptorPool_, nullptr);
    }
    descriptorPool_ = VK_NULL_HANDLE;
    globalDescriptorSet_ = VK_NULL_HANDLE;
    DestroyTextureCache();
    if (device_ != VK_NULL_HANDLE && materialDescriptorSetLayout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, materialDescriptorSetLayout_, nullptr);
    }
    materialDescriptorSetLayout_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && globalDescriptorSetLayout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_, globalDescriptorSetLayout_, nullptr);
    }
    globalDescriptorSetLayout_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && textureSampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device_, textureSampler_, nullptr);
    }
    textureSampler_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && shadowSampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(device_, shadowSampler_, nullptr);
    }
    shadowSampler_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && shadowMapFramebuffer_ != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(device_, shadowMapFramebuffer_, nullptr);
    }
    shadowMapFramebuffer_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && shadowRenderPass_ != VK_NULL_HANDLE) {
        vkDestroyRenderPass(device_, shadowRenderPass_, nullptr);
    }
    shadowRenderPass_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && shadowMapView_ != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, shadowMapView_, nullptr);
    }
    shadowMapView_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && shadowMapImage_ != VK_NULL_HANDLE) {
        vkDestroyImage(device_, shadowMapImage_, nullptr);
    }
    shadowMapImage_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && shadowMapMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, shadowMapMemory_, nullptr);
    }
    shadowMapMemory_ = VK_NULL_HANDLE;
    shadowMapFormat_ = VK_FORMAT_UNDEFINED;

    if (device_ != VK_NULL_HANDLE && lightingUniformMapped_ != nullptr &&
        lightingUniformMemory_ != VK_NULL_HANDLE) {
        vkUnmapMemory(device_, lightingUniformMemory_);
    }
    lightingUniformMapped_ = nullptr;
    if (device_ != VK_NULL_HANDLE && lightingUniformBuffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, lightingUniformBuffer_, nullptr);
    }
    lightingUniformBuffer_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && lightingUniformMemory_ != VK_NULL_HANDLE) {
        vkFreeMemory(device_, lightingUniformMemory_, nullptr);
    }
    lightingUniformMemory_ = VK_NULL_HANDLE;
    lightingUniformMemoryProperties_ = 0;
    defaultBaseColorTexture_.reset();
    defaultNormalTexture_.reset();
    defaultMetallicRoughnessTexture_.reset();
    defaultOcclusionTexture_.reset();
    defaultEnvironmentTexture_.reset();
}

}  // namespace EnginePreview::Graphics
