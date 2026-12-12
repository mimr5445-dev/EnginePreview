#include "Engine/Render/Vulkan/VulkanRenderer.h"
#include "Engine/Render/Vulkan/VulkanInternal.h"

namespace EnginePreview::Graphics {
using namespace VulkanDetail;

bool VulkanRenderer::CreateParticleBuffer(VkDeviceSize size,
                                          VkBufferUsageFlags usage,
                                          VkMemoryPropertyFlags required,
                                          VkMemoryPropertyFlags preferred,
                                          VkBuffer& buffer,
                                          VkDeviceMemory& memory,
                                          void** mapped,
                                          VkMemoryPropertyFlags* selectedProperties,
                                          std::string& error) {
    buffer = VK_NULL_HANDLE;
    memory = VK_NULL_HANDLE;
    if (mapped != nullptr) {
        *mapped = nullptr;
    }
    if (size == 0) {
        error = "Cannot allocate a zero-sized particle buffer.";
        return false;
    }
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &buffer);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateBuffer(particle)", error);
    }
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device_, buffer, &requirements);
    std::uint32_t memoryType = 0;
    VkMemoryPropertyFlags properties = 0;
    if (!FindMemoryType(physicalDevice_, requirements.memoryTypeBits, required,
                        preferred, memoryType, properties)) {
        vkDestroyBuffer(device_, buffer, nullptr);
        buffer = VK_NULL_HANDLE;
        error = "Vulkan exposes no compatible memory type for particle buffers.";
        return false;
    }
    VkMemoryAllocateInfo allocationInfo{};
    allocationInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocationInfo.allocationSize = requirements.size;
    allocationInfo.memoryTypeIndex = memoryType;
    result = vkAllocateMemory(device_, &allocationInfo, nullptr, &memory);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, buffer, nullptr);
        buffer = VK_NULL_HANDLE;
        return SetVulkanError(result, "vkAllocateMemory(particle)", error);
    }
    result = vkBindBufferMemory(device_, buffer, memory, 0);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        buffer = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
        return SetVulkanError(result, "vkBindBufferMemory(particle)", error);
    }
    if (mapped != nullptr) {
        result = vkMapMemory(device_, memory, 0, requirements.size, 0, mapped);
        if (result != VK_SUCCESS) {
            vkDestroyBuffer(device_, buffer, nullptr);
            vkFreeMemory(device_, memory, nullptr);
            buffer = VK_NULL_HANDLE;
            memory = VK_NULL_HANDLE;
            *mapped = nullptr;
            return SetVulkanError(result, "vkMapMemory(particle)", error);
        }
    }
    if (selectedProperties != nullptr) {
        *selectedProperties = properties;
    }
    return true;
}

bool VulkanRenderer::CreateParticleResources(std::string& error) {
    gpuParticlesSupported_ = false;
    if (physicalDevice_ != VK_NULL_HANDLE) {
        std::uint32_t familyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &familyCount, nullptr);
        std::vector<VkQueueFamilyProperties> families(familyCount);
        if (familyCount > 0) {
            vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &familyCount,
                                                      families.data());
        }
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(physicalDevice_, &properties);
        if (graphicsQueueFamily_ < familyCount) {
            const VkQueueFamilyProperties& family = families[graphicsQueueFamily_];
            gpuParticlesSupported_ =
                (family.queueFlags & VK_QUEUE_COMPUTE_BIT) != 0 &&
                properties.limits.maxComputeWorkGroupInvocations >=
                    kParticleComputeGroupSize &&
                properties.limits.maxComputeWorkGroupCount[0] >= 1u &&
                properties.limits.maxComputeWorkGroupSize[0] >= kParticleComputeGroupSize;
        }
    }

    const VkDescriptorSetLayoutBinding textureBinding{
        0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
        VK_SHADER_STAGE_FRAGMENT_BIT, nullptr,
    };
    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 1;
    layoutInfo.pBindings = &textureBinding;
    VkResult result = vkCreateDescriptorSetLayout(device_, &layoutInfo, nullptr,
                                                  &particleTextureSetLayout_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateDescriptorSetLayout(particle texture)", error);
    }

    const std::array<VkDescriptorSetLayoutBinding, 3> computeBindings{{
        {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
    }};
    layoutInfo.bindingCount = static_cast<std::uint32_t>(computeBindings.size());
    layoutInfo.pBindings = computeBindings.data();
    result = vkCreateDescriptorSetLayout(device_, &layoutInfo, nullptr,
                                         &particleComputeSetLayout_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateDescriptorSetLayout(particle compute)", error);
    }

    const std::array<VkDescriptorPoolSize, 2> poolSizes{{
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kMaxGpuParticleEffects * 3u},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1},
    }};
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = kMaxGpuParticleEffects + 1u;
    poolInfo.poolSizeCount = static_cast<std::uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();
    result = vkCreateDescriptorPool(device_, &poolInfo, nullptr, &particleDescriptorPool_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateDescriptorPool(particles)", error);
    }

    const VkDescriptorSetLayout textureLayout = particleTextureSetLayout_;
    VkDescriptorSetAllocateInfo setInfo{};
    setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    setInfo.descriptorPool = particleDescriptorPool_;
    setInfo.descriptorSetCount = 1;
    setInfo.pSetLayouts = &textureLayout;
    result = vkAllocateDescriptorSets(device_, &setInfo, &particleTextureDescriptorSet_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkAllocateDescriptorSets(particle texture)", error);
    }

    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.maxLod = 0.0f;
    result = vkCreateSampler(device_, &samplerInfo, nullptr, &particleSampler_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateSampler(particles)", error);
    }

    try {
        particleAtlasTexture_ = EnginePreview::EngineCore::VFX::ParticleTextureAtlas::Create();
    } catch (...) {
        error = "Could not allocate the procedural particle texture atlas.";
        return false;
    }
    if (!EnsureTexture(particleAtlasTexture_, error)) {
        return false;
    }
    const auto atlas = gpuTextures_.find(particleAtlasTexture_->Id());
    if (atlas == gpuTextures_.end() || atlas->second.view == VK_NULL_HANDLE) {
        error = "The particle texture atlas was not uploaded to Vulkan.";
        return false;
    }
    const VkDescriptorImageInfo imageInfo{
        particleSampler_, atlas->second.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
    };
    VkWriteDescriptorSet textureWrite{};
    textureWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    textureWrite.dstSet = particleTextureDescriptorSet_;
    textureWrite.dstBinding = 0;
    textureWrite.descriptorCount = 1;
    textureWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    textureWrite.pImageInfo = &imageInfo;
    vkUpdateDescriptorSets(device_, 1, &textureWrite, 0, nullptr);

    const VkDeviceSize cpuInstanceBytes =
        static_cast<VkDeviceSize>(kMaxCpuParticleInstances) * sizeof(ParticleInstance);
    if (!CreateParticleBuffer(cpuInstanceBytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
                              VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                  VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                              cpuParticleInstanceBuffer_, cpuParticleInstanceMemory_,
                              &cpuParticleInstanceMapped_, nullptr, error)) {
        return false;
    }
    // The atlas is already counted through gpuTextures_; track only the
    // dedicated particle buffers here to avoid double counting.
    particleResourceBytes_ = static_cast<std::uint64_t>(cpuInstanceBytes);

    if (!gpuParticlesSupported_) {
        EP_LOG_INFO("Vulkan compute particle simulation is unavailable; VFX uses CPU simulation.");
        return true;
    }

    VkShaderModule computeModule = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo shaderInfo{};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = sizeof(Vulkan::Shaders::kParticleCompute);
    shaderInfo.pCode = Vulkan::Shaders::kParticleCompute;
    result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &computeModule);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateShaderModule(particle compute)", error);
    }
    VkPushConstantRange pushRange{};
    pushRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pushRange.offset = 0;
    pushRange.size = sizeof(EnginePreview::EngineCore::VFX::ParticleSimulationParams);
    VkPipelineLayoutCreateInfo computeLayoutInfo{};
    computeLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    computeLayoutInfo.setLayoutCount = 1;
    computeLayoutInfo.pSetLayouts = &particleComputeSetLayout_;
    computeLayoutInfo.pushConstantRangeCount = 1;
    computeLayoutInfo.pPushConstantRanges = &pushRange;
    result = vkCreatePipelineLayout(device_, &computeLayoutInfo, nullptr,
                                    &particleComputePipelineLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, computeModule, nullptr);
        return SetVulkanError(result, "vkCreatePipelineLayout(particle compute)", error);
    }
    VkComputePipelineCreateInfo computeInfo{};
    computeInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    computeInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    computeInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    computeInfo.stage.module = computeModule;
    computeInfo.stage.pName = "main";
    computeInfo.layout = particleComputePipelineLayout_;
    result = vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1, &computeInfo,
                                      nullptr, &particleComputePipeline_);
    vkDestroyShaderModule(device_, computeModule, nullptr);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateComputePipelines(particles)", error);
    }
    EP_LOG_INFO("Vulkan compute particle simulation is enabled.");
    return true;
}

bool VulkanRenderer::CreateParticlePipelines(std::string& error) {
    if (particleTextureSetLayout_ == VK_NULL_HANDLE) {
        error = "Particle descriptor layout is unavailable.";
        return false;
    }
    VkShaderModule vertexModule = VK_NULL_HANDLE;
    VkShaderModule fragmentModule = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo shaderInfo{};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = sizeof(Vulkan::Shaders::kParticleVertex);
    shaderInfo.pCode = Vulkan::Shaders::kParticleVertex;
    VkResult result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &vertexModule);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateShaderModule(particle vertex)", error);
    }
    shaderInfo.codeSize = sizeof(Vulkan::Shaders::kParticleFragment);
    shaderInfo.pCode = Vulkan::Shaders::kParticleFragment;
    result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &fragmentModule);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, vertexModule, nullptr);
        return SetVulkanError(result, "vkCreateShaderModule(particle fragment)", error);
    }

    VkPushConstantRange pushRange{};
    pushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    pushRange.offset = 0;
    pushRange.size = sizeof(ParticleBillboardPushConstants);
    VkPipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = 1;
    layoutInfo.pSetLayouts = &particleTextureSetLayout_;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &pushRange;
    result = vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &particlePipelineLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, fragmentModule, nullptr);
        vkDestroyShaderModule(device_, vertexModule, nullptr);
        return SetVulkanError(result, "vkCreatePipelineLayout(particles)", error);
    }

    const std::array<VkPipelineShaderStageCreateInfo, 2> stages{{
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
         VK_SHADER_STAGE_VERTEX_BIT, vertexModule, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
         VK_SHADER_STAGE_FRAGMENT_BIT, fragmentModule, "main", nullptr},
    }};
    const VkVertexInputBindingDescription binding{
        0, sizeof(EnginePreview::EngineCore::VFX::ParticleInstance),
        VK_VERTEX_INPUT_RATE_INSTANCE,
    };
    const std::array<VkVertexInputAttributeDescription, 3> attributes{{
        {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 32},
    }};
    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &binding;
    vertexInput.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(attributes.size());
    vertexInput.pVertexAttributeDescriptions = attributes.data();

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterization{};
    rasterization.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterization.polygonMode = VK_POLYGON_MODE_FILL;
    rasterization.cullMode = VK_CULL_MODE_NONE;
    rasterization.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterization.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_FALSE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
    depthStencil.minDepthBounds = 0.0f;
    depthStencil.maxDepthBounds = 1.0f;

    VkPipelineColorBlendAttachmentState blendAttachment{};
    blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                     VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    blendAttachment.blendEnable = VK_TRUE;
    blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;

    VkPipelineColorBlendStateCreateInfo colorBlend{};
    colorBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlend.attachmentCount = 1;
    colorBlend.pAttachments = &blendAttachment;

    const std::array<VkDynamicState, 2> dynamicStates{
        VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
    };
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = static_cast<std::uint32_t>(dynamicStates.size());
    dynamicState.pDynamicStates = dynamicStates.data();

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = static_cast<std::uint32_t>(stages.size());
    pipelineInfo.pStages = stages.data();
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterization;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlend;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = particlePipelineLayout_;
    pipelineInfo.renderPass = renderPass_;
    pipelineInfo.subpass = 0;
    pipelineInfo.basePipelineIndex = -1;

    blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    result = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo,
                                       nullptr, &particleAlphaPipeline_);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, fragmentModule, nullptr);
        vkDestroyShaderModule(device_, vertexModule, nullptr);
        return SetVulkanError(result, "vkCreateGraphicsPipelines(alpha particles)", error);
    }
    blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    result = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo,
                                       nullptr, &particleAdditivePipeline_);
    vkDestroyShaderModule(device_, fragmentModule, nullptr);
    vkDestroyShaderModule(device_, vertexModule, nullptr);
    return result == VK_SUCCESS ||
           SetVulkanError(result, "vkCreateGraphicsPipelines(additive particles)", error);
}

void VulkanRenderer::DestroyParticlePipelines() noexcept {
    if (device_ != VK_NULL_HANDLE && particleAlphaPipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, particleAlphaPipeline_, nullptr);
    }
    if (device_ != VK_NULL_HANDLE && particleAdditivePipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_, particleAdditivePipeline_, nullptr);
    }
    particleAlphaPipeline_ = VK_NULL_HANDLE;
    particleAdditivePipeline_ = VK_NULL_HANDLE;
    if (device_ != VK_NULL_HANDLE && particlePipelineLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_, particlePipelineLayout_, nullptr);
    }
    particlePipelineLayout_ = VK_NULL_HANDLE;
}

void VulkanRenderer::DestroyGpuParticleEffect(GpuParticleEffect& effect) noexcept {
    if (particleResourceBytes_ >= effect.resourceBytes) {
        particleResourceBytes_ -= effect.resourceBytes;
    } else {
        particleResourceBytes_ = 0;
    }
    if (device_ != VK_NULL_HANDLE) {
        if (effect.computeDescriptorSet != VK_NULL_HANDLE &&
            particleDescriptorPool_ != VK_NULL_HANDLE) {
            vkFreeDescriptorSets(device_, particleDescriptorPool_, 1,
                                 &effect.computeDescriptorSet);
        }
        if (effect.stateMapped != nullptr && effect.stateMemory != VK_NULL_HANDLE) {
            vkUnmapMemory(device_, effect.stateMemory);
        }
        if (effect.stateBuffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, effect.stateBuffer, nullptr);
        }
        if (effect.stateMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, effect.stateMemory, nullptr);
        }
        if (effect.instanceBuffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, effect.instanceBuffer, nullptr);
        }
        if (effect.instanceMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, effect.instanceMemory, nullptr);
        }
        if (effect.indirectBuffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, effect.indirectBuffer, nullptr);
        }
        if (effect.indirectMemory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, effect.indirectMemory, nullptr);
        }
    }
    effect = GpuParticleEffect{};
}

void VulkanRenderer::DestroyParticleResources() noexcept {
    for (auto& entry : gpuParticleEffects_) {
        DestroyGpuParticleEffect(entry.second);
    }
    gpuParticleEffects_.clear();
    if (device_ != VK_NULL_HANDLE) {
        if (particleComputePipeline_ != VK_NULL_HANDLE) {
            vkDestroyPipeline(device_, particleComputePipeline_, nullptr);
        }
        if (particleComputePipelineLayout_ != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(device_, particleComputePipelineLayout_, nullptr);
        }
        if (particleDescriptorPool_ != VK_NULL_HANDLE) {
            vkDestroyDescriptorPool(device_, particleDescriptorPool_, nullptr);
        }
        if (particleComputeSetLayout_ != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(device_, particleComputeSetLayout_, nullptr);
        }
        if (particleTextureSetLayout_ != VK_NULL_HANDLE) {
            vkDestroyDescriptorSetLayout(device_, particleTextureSetLayout_, nullptr);
        }
        if (particleSampler_ != VK_NULL_HANDLE) {
            vkDestroySampler(device_, particleSampler_, nullptr);
        }
        if (cpuParticleInstanceMapped_ != nullptr && cpuParticleInstanceMemory_ != VK_NULL_HANDLE) {
            vkUnmapMemory(device_, cpuParticleInstanceMemory_);
        }
        if (cpuParticleInstanceBuffer_ != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, cpuParticleInstanceBuffer_, nullptr);
        }
        if (cpuParticleInstanceMemory_ != VK_NULL_HANDLE) {
            vkFreeMemory(device_, cpuParticleInstanceMemory_, nullptr);
        }
    }
    particleComputePipeline_ = VK_NULL_HANDLE;
    particleComputePipelineLayout_ = VK_NULL_HANDLE;
    particleDescriptorPool_ = VK_NULL_HANDLE;
    particleTextureDescriptorSet_ = VK_NULL_HANDLE;
    particleComputeSetLayout_ = VK_NULL_HANDLE;
    particleTextureSetLayout_ = VK_NULL_HANDLE;
    particleSampler_ = VK_NULL_HANDLE;
    cpuParticleInstanceBuffer_ = VK_NULL_HANDLE;
    cpuParticleInstanceMemory_ = VK_NULL_HANDLE;
    cpuParticleInstanceMapped_ = nullptr;
    cpuParticleInstanceCursor_ = 0;
    particleAtlasTexture_.reset();
    particleResourceBytes_ = 0;
    gpuParticlesSupported_ = false;
}

bool VulkanRenderer::EnsureGpuParticleEffect(
    const EnginePreview::EngineCore::VFX::GpuParticleEffectFrame& effect,
    std::string& error) {
    if (effect.capacity == 0 || !gpuParticlesSupported_) {
        return true;
    }
    auto found = gpuParticleEffects_.find(effect.effectId);
    if (found != gpuParticleEffects_.end()) {
        if (found->second.capacity >= effect.capacity) {
            found->second.reset = found->second.reset || effect.reset;
            return true;
        }
        DestroyGpuParticleEffect(found->second);
        gpuParticleEffects_.erase(found);
    }
    if (gpuParticleEffects_.size() >= kMaxGpuParticleEffects) {
        error = "The active GPU particle-effect pool is full.";
        return false;
    }

    GpuParticleEffect gpu{};
    gpu.capacity = effect.capacity;
    const VkDeviceSize stateBytes =
        static_cast<VkDeviceSize>(effect.capacity) *
        sizeof(EnginePreview::EngineCore::VFX::Particle);
    const VkDeviceSize instanceBytes =
        static_cast<VkDeviceSize>(effect.capacity) * sizeof(ParticleInstance);
    constexpr VkDeviceSize indirectBytes = 16;
    if (!CreateParticleBuffer(stateBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
                              VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                  VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                              gpu.stateBuffer, gpu.stateMemory, &gpu.stateMapped,
                              &gpu.stateMemoryProperties, error)) {
        DestroyGpuParticleEffect(gpu);
        return false;
    }
    std::memset(gpu.stateMapped, 0, static_cast<std::size_t>(stateBytes));
    if (!CreateParticleBuffer(instanceBytes,
                              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                  VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                              gpu.instanceBuffer, gpu.instanceMemory,
                              nullptr, nullptr, error) ||
        !CreateParticleBuffer(indirectBytes,
                              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                                  VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                                  VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                              0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                              gpu.indirectBuffer, gpu.indirectMemory,
                              nullptr, nullptr, error)) {
        DestroyGpuParticleEffect(gpu);
        return false;
    }

    const VkDescriptorSetLayout layout = particleComputeSetLayout_;
    VkDescriptorSetAllocateInfo setInfo{};
    setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    setInfo.descriptorPool = particleDescriptorPool_;
    setInfo.descriptorSetCount = 1;
    setInfo.pSetLayouts = &layout;
    const VkResult result = vkAllocateDescriptorSets(device_, &setInfo,
                                                     &gpu.computeDescriptorSet);
    if (result != VK_SUCCESS) {
        DestroyGpuParticleEffect(gpu);
        return SetVulkanError(result, "vkAllocateDescriptorSets(GPU particles)", error);
    }
    const std::array<VkDescriptorBufferInfo, 3> buffers{{
        {gpu.stateBuffer, 0, stateBytes},
        {gpu.instanceBuffer, 0, instanceBytes},
        {gpu.indirectBuffer, 0, indirectBytes},
    }};
    const std::array<VkWriteDescriptorSet, 3> writes{{
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, gpu.computeDescriptorSet,
         0, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &buffers[0], nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, gpu.computeDescriptorSet,
         1, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &buffers[1], nullptr},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, gpu.computeDescriptorSet,
         2, 0, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &buffers[2], nullptr},
    }};
    vkUpdateDescriptorSets(device_, static_cast<std::uint32_t>(writes.size()),
                           writes.data(), 0, nullptr);
    gpu.resourceBytes = static_cast<std::uint64_t>(stateBytes + instanceBytes + indirectBytes);
    gpu.reset = true;
    particleResourceBytes_ += gpu.resourceBytes;
    try {
        gpuParticleEffects_.emplace(effect.effectId, gpu);
    } catch (...) {
        DestroyGpuParticleEffect(gpu);
        error = "Could not allocate the GPU particle-effect cache entry.";
        return false;
    }
    return true;
}

void VulkanRenderer::DestroyUnusedGpuParticleEffects(
    const EnginePreview::EngineCore::VFX::VfxFrame* vfxFrame) noexcept {
    for (auto it = gpuParticleEffects_.begin(); it != gpuParticleEffects_.end();) {
        bool used = false;
        if (vfxFrame != nullptr) {
            for (const auto& effect : vfxFrame->gpuEffects) {
                if (effect.effectId == it->first) {
                    used = true;
                    break;
                }
            }
        }
        if (used) {
            ++it;
            continue;
        }
        DestroyGpuParticleEffect(it->second);
        it = gpuParticleEffects_.erase(it);
    }
}

bool VulkanRenderer::PrepareParticleFrame(
    VkCommandBuffer commandBuffer,
    const EnginePreview::EngineCore::VFX::VfxFrame* vfxFrame,
    std::string& error) {
    cpuParticleInstanceCursor_ = 0;
    if (vfxFrame == nullptr) {
        return true;
    }
    const std::size_t instanceCount = std::min(vfxFrame->instances.size(),
                                               kMaxCpuParticleInstances);
    if (instanceCount > 0 && cpuParticleInstanceMapped_ != nullptr) {
        std::memcpy(cpuParticleInstanceMapped_, vfxFrame->instances.data(),
                    instanceCount * sizeof(ParticleInstance));
        cpuParticleInstanceCursor_ = static_cast<std::uint32_t>(instanceCount);
        VkMappedMemoryRange range{};
        range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
        range.memory = cpuParticleInstanceMemory_;
        range.offset = 0;
        range.size = VK_WHOLE_SIZE;
        const VkResult flushResult = vkFlushMappedMemoryRanges(device_, 1, &range);
        if (flushResult != VK_SUCCESS) {
            return SetVulkanError(flushResult, "vkFlushMappedMemoryRanges(particles)", error);
        }
    }
    VkMemoryBarrier cpuBarrier{};
    cpuBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    cpuBarrier.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT;
    cpuBarrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
    vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_HOST_BIT,
                         VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 1, &cpuBarrier,
                         0, nullptr, 0, nullptr);
    if (!gpuParticlesSupported_ || vfxFrame->gpuEffects.empty()) {
        return true;
    }

    for (const auto& effect : vfxFrame->gpuEffects) {
        if (!EnsureGpuParticleEffect(effect, error)) {
            return false;
        }
    }

    VkMemoryBarrier hostBarrier{};
    hostBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    hostBarrier.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT;
    hostBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_HOST_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &hostBarrier,
                         0, nullptr, 0, nullptr);

    const std::array<std::uint32_t, 4> initialCommand{6u, 0u, 0u, 0u};
    for (const auto& effect : vfxFrame->gpuEffects) {
        auto found = gpuParticleEffects_.find(effect.effectId);
        if (found == gpuParticleEffects_.end() || found->second.capacity == 0) {
            continue;
        }
        GpuParticleEffect& gpu = found->second;
        if (effect.reset || gpu.reset) {
            std::memset(gpu.stateMapped, 0,
                        static_cast<std::size_t>(gpu.capacity) * sizeof(
                            EnginePreview::EngineCore::VFX::Particle));
            gpu.reset = false;
        }
        if (effect.spawnCount > 0 && effect.spawnOffset < vfxFrame->gpuSpawns.size()) {
            const std::size_t available = vfxFrame->gpuSpawns.size() - effect.spawnOffset;
            const std::size_t count = std::min(effect.spawnCount, available);
            auto* const destination = static_cast<EnginePreview::EngineCore::VFX::Particle*>(
                gpu.stateMapped);
            for (std::size_t index = 0; index < count; ++index) {
                const auto& spawn = vfxFrame->gpuSpawns[effect.spawnOffset + index];
                if (spawn.slot < gpu.capacity) {
                    destination[spawn.slot] = spawn.particle;
                }
            }
        }
        if ((gpu.stateMemoryProperties & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) == 0) {
            VkMappedMemoryRange range{};
            range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
            range.memory = gpu.stateMemory;
            range.offset = 0;
            range.size = VK_WHOLE_SIZE;
            const VkResult flushResult = vkFlushMappedMemoryRanges(device_, 1, &range);
            if (flushResult != VK_SUCCESS) {
                return SetVulkanError(flushResult,
                                      "vkFlushMappedMemoryRanges(GPU particles)", error);
            }
        }
        if (!effect.visible || effect.aliveCount == 0 ||
            particleComputePipeline_ == VK_NULL_HANDLE) {
            continue;
        }
        vkCmdUpdateBuffer(commandBuffer, gpu.indirectBuffer, 0,
                          sizeof(initialCommand), initialCommand.data());
        VkMemoryBarrier updateBarrier{};
        updateBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        updateBarrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        updateBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT |
                                      VK_ACCESS_SHADER_WRITE_BIT |
                                      VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
        vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                                 VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                             0, 1, &updateBarrier, 0, nullptr, 0, nullptr);
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                          particleComputePipeline_);
        vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                                particleComputePipelineLayout_, 0, 1,
                                &gpu.computeDescriptorSet, 0, nullptr);
        vkCmdPushConstants(commandBuffer, particleComputePipelineLayout_,
                           VK_SHADER_STAGE_COMPUTE_BIT, 0,
                           sizeof(effect.simulation), &effect.simulation);
        const std::uint32_t groups =
            (effect.capacity + kParticleComputeGroupSize - 1u) / kParticleComputeGroupSize;
        vkCmdDispatch(commandBuffer, groups, 1, 1);
    }

    VkMemoryBarrier computeBarrier{};
    computeBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    computeBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    computeBarrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT |
                                   VK_ACCESS_INDIRECT_COMMAND_READ_BIT;
    vkCmdPipelineBarrier(commandBuffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_VERTEX_INPUT_BIT |
                             VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT,
                         0, 1, &computeBarrier, 0, nullptr, 0, nullptr);
    return true;
}

void VulkanRenderer::DrawParticles(
    VkCommandBuffer commandBuffer,
    const EnginePreview::EngineCore::Scene::Scene& scene,
    const EnginePreview::EngineCore::VFX::VfxFrame* vfxFrame) noexcept {
    if (vfxFrame == nullptr || particlePipelineLayout_ == VK_NULL_HANDLE ||
        (vfxFrame->batches.empty() && vfxFrame->gpuEffects.empty())) {
        return;
    }
    ParticleBillboardPushConstants constants{};
    constants.viewProjection = scene.ActiveCamera().ViewProjectionMatrix();
    const Vector3 right = scene.ActiveCamera().Right();
    const Vector3 up = scene.ActiveCamera().Up();
    constants.cameraRight = {right.x, right.y, right.z, 0.0f};
    constants.cameraUp = {up.x, up.y, up.z, 0.0f};
    constants.timeSeconds = {vfxFrame->timeSeconds, 0.0f, 0.0f, 0.0f};
    vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            particlePipelineLayout_, 0, 1,
                            &particleTextureDescriptorSet_, 0, nullptr);
    vkCmdPushConstants(commandBuffer, particlePipelineLayout_, VK_SHADER_STAGE_VERTEX_BIT,
                       0, sizeof(constants), &constants);
    const VkRect2D fullScissor{{0, 0}, swapchainExtent_};
    vkCmdSetScissor(commandBuffer, 0, 1, &fullScissor);

    VkPipeline boundPipeline = VK_NULL_HANDLE;
    const auto bindBlend = [&](EnginePreview::EngineCore::VFX::ParticleBlendMode mode) {
        const VkPipeline pipeline =
            mode == EnginePreview::EngineCore::VFX::ParticleBlendMode::Additive
                ? particleAdditivePipeline_ : particleAlphaPipeline_;
        if (pipeline != boundPipeline) {
            vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            boundPipeline = pipeline;
        }
    };

    for (const auto& batch : vfxFrame->batches) {
        if (batch.instanceCount == 0 ||
            static_cast<std::uint64_t>(batch.firstInstance) + batch.instanceCount >
                vfxFrame->instances.size() ||
            static_cast<std::uint64_t>(batch.firstInstance) + batch.instanceCount >
                cpuParticleInstanceCursor_) {
            continue;
        }
        bindBlend(batch.blendMode);
        const VkDeviceSize offset =
            static_cast<VkDeviceSize>(batch.firstInstance) * sizeof(ParticleInstance);
        vkCmdBindVertexBuffers(commandBuffer, 0, 1, &cpuParticleInstanceBuffer_, &offset);
        vkCmdDraw(commandBuffer, 6, batch.instanceCount, 0, 0);
        ++drawCalls_;
    }

    for (const auto& effect : vfxFrame->gpuEffects) {
        if (!effect.visible || effect.aliveCount == 0) {
            continue;
        }
        const auto found = gpuParticleEffects_.find(effect.effectId);
        if (found == gpuParticleEffects_.end()) {
            continue;
        }
        bindBlend(effect.blendMode);
        const VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(commandBuffer, 0, 1, &found->second.instanceBuffer, &offset);
        vkCmdDrawIndirect(commandBuffer, found->second.indirectBuffer, 0, 1,
                          sizeof(VkDrawIndirectCommand));
        ++drawCalls_;
    }
}

}  // namespace EnginePreview::Graphics
