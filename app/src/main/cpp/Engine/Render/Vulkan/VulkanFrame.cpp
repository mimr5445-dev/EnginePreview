#include "Engine/Render/Vulkan/VulkanRenderer.h"
#include "Engine/Render/Vulkan/VulkanInternal.h"

namespace EnginePreview::Graphics {
using namespace VulkanDetail;

bool VulkanRenderer::UpdateSceneUniforms(
    const EnginePreview::EngineCore::Scene::Scene& scene,
    const EnginePreview::EngineCore::VFX::VfxFrame* vfxFrame,
    std::string& error) {
    if (lightingUniformMapped_ == nullptr) {
        error = "Vulkan scene-light uniform storage is not mapped.";
        return false;
    }
    SceneUniforms uniforms{};
    const auto& camera = scene.ActiveCamera();
    uniforms.viewProjection = camera.ViewProjectionMatrix();
    uniforms.shadowViewProjection = Matrix4::Identity();
    uniforms.cameraPosition = ToFloat4(camera.GetTransform().Position(), 1.0f);

    const SceneLighting& lights = scene.Lights();
    uniforms.ambientColorIntensity = ToFloat4(lights.ambientColor,
        SafeNonNegative(lights.ambientIntensity));
    uniforms.environmentColorIntensity = ToFloat4(lights.environmentColor,
        SafeNonNegative(lights.environmentIntensity) *
        SafeUnit(lights.imageBasedLightingStrength));

    const std::size_t directionalCount =
        std::min(lights.DirectionalLightCount(), kMaximumGpuLights);
    std::size_t pointCount = std::min(lights.PointLightCount(), kMaximumGpuLights);
    const std::size_t spotCount = std::min(lights.SpotLightCount(), kMaximumGpuLights);
    const bool swapchainEncodesSrgb = swapchainFormat_ == VK_FORMAT_B8G8R8A8_SRGB ||
                                      swapchainFormat_ == VK_FORMAT_R8G8B8A8_SRGB;

    Vector3 shadowDirection{};
    bool hasShadowCaster = false;
    for (std::size_t index = 0; index < directionalCount; ++index) {
        const auto& light = lights.DirectionalLightAt(index);
        auto& gpu = uniforms.directionalLights[index];
        gpu.direction = ToFloat4(light.direction);
        gpu.colorIntensity = ToFloat4(light.color, SafeNonNegative(light.intensity));
        const bool castsShadow = !hasShadowCaster && light.castsShadows &&
                                 SafeNonNegative(light.intensity) > 0.0f &&
                                 light.direction.LengthSquared() > 1.0e-8f;
        gpu.shadowData[0] = castsShadow ? 1.0f : 0.0f;
        if (castsShadow) {
            shadowDirection = light.direction;
            hasShadowCaster = true;
        }
    }
    if (hasShadowCaster) {
        uniforms.shadowViewProjection = DirectionalShadowMatrix(shadowDirection);
    }

    for (std::size_t index = 0; index < pointCount; ++index) {
        const auto& light = lights.PointLightAt(index);
        auto& gpu = uniforms.pointLights[index];
        gpu.positionRange = ToFloat4(light.position, std::max(SafeNonNegative(light.range), 0.001f));
        gpu.colorIntensity = ToFloat4(light.color, SafeNonNegative(light.intensity));
    }
    if (vfxFrame != nullptr) {
        for (const EnginePreview::EngineCore::VFX::VfxLight& light : vfxFrame->lights) {
            if (pointCount >= kMaximumGpuLights) {
                break;
            }
            auto& gpu = uniforms.pointLights[pointCount++];
            gpu.positionRange = ToFloat4(light.position,
                                         std::max(SafeNonNegative(light.range), 0.001f));
            gpu.colorIntensity = ToFloat4(light.color, SafeNonNegative(light.intensity));
        }
    }
    uniforms.lightCounts = {static_cast<std::uint32_t>(directionalCount),
                            static_cast<std::uint32_t>(pointCount),
                            static_cast<std::uint32_t>(spotCount),
                            swapchainEncodesSrgb ? 1u : 0u};
    constexpr float kRadiansPerDegree = 0.01745329251994329577f;
    for (std::size_t index = 0; index < spotCount; ++index) {
        const auto& light = lights.SpotLightAt(index);
        auto& gpu = uniforms.spotLights[index];
        gpu.positionRange = ToFloat4(light.position, std::max(SafeNonNegative(light.range), 0.001f));
        Vector3 direction = light.direction.Normalized();
        if (direction.LengthSquared() < 0.5f) {
            direction = {0.0f, -1.0f, 0.0f};
        }
        const float innerDegrees = std::clamp(SafeNonNegative(light.innerConeDegrees, 18.0f),
                                              1.0f, 88.0f);
        const float outerDegrees = std::clamp(
            SafeNonNegative(light.outerConeDegrees, 30.0f), innerDegrees, 89.0f);
        gpu.directionInner = ToFloat4(direction,
            std::cos(innerDegrees * kRadiansPerDegree));
        gpu.colorIntensity = ToFloat4(light.color, SafeNonNegative(light.intensity));
        gpu.coneParams[0] = std::cos(outerDegrees * kRadiansPerDegree);
    }

    std::memcpy(lightingUniformMapped_, &uniforms, sizeof(uniforms));
    if ((lightingUniformMemoryProperties_ & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) == 0) {
        VkMappedMemoryRange range{};
        range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
        range.memory = lightingUniformMemory_;
        range.offset = 0;
        range.size = VK_WHOLE_SIZE;
        const VkResult result = vkFlushMappedMemoryRanges(device_, 1, &range);
        if (result != VK_SUCCESS) {
            return SetVulkanError(result, "vkFlushMappedMemoryRanges(scene lighting)", error);
        }
    }
    return true;
}

void VulkanRenderer::DrawSceneMesh(
    const EnginePreview::EngineCore::Scene::SceneObject& object,
    void* context) noexcept {
    auto* const draw = static_cast<MeshDrawContext*>(context);
    if (draw == nullptr || draw->gpuMeshes == nullptr || draw->gpuMaterials == nullptr ||
        !object.IsActiveInHierarchy() || object.MeshResource() == nullptr) {
        return;
    }
    const auto& mesh = object.MeshResource();
    const auto meshFound = draw->gpuMeshes->find(mesh->Id());
    const auto materialFound = draw->gpuMaterials->find(object.GetMaterialResource().get());
    if (meshFound == draw->gpuMeshes->end() || materialFound == draw->gpuMaterials->end()) {
        return;
    }
    const GpuMesh& gpuMesh = meshFound->second;
    if (draw->lastBoundMesh != mesh->Id()) {
        const VkDeviceSize vertexOffset = 0;
        vkCmdBindVertexBuffers(draw->commandBuffer, 0, 1, &gpuMesh.buffer, &vertexOffset);
        vkCmdBindIndexBuffer(draw->commandBuffer, gpuMesh.buffer, gpuMesh.indexOffset,
                             VK_INDEX_TYPE_UINT32);
        draw->lastBoundMesh = mesh->Id();
    }

    const std::array<VkDescriptorSet, 2> descriptorSets{
        draw->globalDescriptorSet, materialFound->second.descriptorSet,
    };
    vkCmdBindDescriptorSets(draw->commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            draw->pipelineLayout, 0,
                            static_cast<std::uint32_t>(descriptorSets.size()),
                            descriptorSets.data(), 0, nullptr);
    MeshPushConstants constants{};
    constants.modelMatrix = object.WorldMatrix();
    SetNormalMatrix(object.WorldMatrix(), constants);
    const Material& material = object.GetMaterial();
    constants.normalAndMaterial[3] = material.atmosphere
        ? -1.0f : SafeUnit(material.metallic, 0.0f);
    constants.normalAndMaterial[7] = std::clamp(SafeUnit(material.roughness, 0.5f),
                                                 0.04f, 1.0f);
    constants.normalAndMaterial[11] = SafeUnit(material.occlusion);
    constants.baseColor = {
        SafeUnit(material.baseColor.x),
        SafeUnit(material.baseColor.y),
        SafeUnit(material.baseColor.z),
        SafeUnit(material.opacity),
    };
    vkCmdPushConstants(draw->commandBuffer, draw->pipelineLayout,
                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, static_cast<std::uint32_t>(sizeof(constants)), &constants);
    vkCmdDrawIndexed(draw->commandBuffer, gpuMesh.indexCount, 1, 0, 0, 0);
    if (draw->drawCalls != nullptr) {
        ++*draw->drawCalls;
    }
}

void VulkanRenderer::DrawShadowMesh(
    const EnginePreview::EngineCore::Scene::SceneObject& object,
    void* context) noexcept {
    auto* const draw = static_cast<ShadowDrawContext*>(context);
    if (draw == nullptr || draw->gpuMeshes == nullptr || !object.IsActiveInHierarchy() ||
        object.MeshResource() == nullptr || object.GetMaterial().atmosphere) {
        return;
    }
    const auto& mesh = object.MeshResource();
    const auto found = draw->gpuMeshes->find(mesh->Id());
    if (found == draw->gpuMeshes->end()) {
        return;
    }
    const GpuMesh& gpuMesh = found->second;
    if (draw->lastBoundMesh != mesh->Id()) {
        const VkDeviceSize vertexOffset = 0;
        vkCmdBindVertexBuffers(draw->commandBuffer, 0, 1, &gpuMesh.buffer, &vertexOffset);
        vkCmdBindIndexBuffer(draw->commandBuffer, gpuMesh.buffer, gpuMesh.indexOffset,
                             VK_INDEX_TYPE_UINT32);
        draw->lastBoundMesh = mesh->Id();
    }
    const Matrix4 model = object.WorldMatrix();
    vkCmdPushConstants(draw->commandBuffer, draw->pipelineLayout,
                       VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(model), &model);
    vkCmdDrawIndexed(draw->commandBuffer, gpuMesh.indexCount, 1, 0, 0, 0);
    if (draw->drawCalls != nullptr) {
        ++*draw->drawCalls;
    }
}

bool VulkanRenderer::RecordCommandBuffer(VkCommandBuffer commandBuffer,
                                         std::uint32_t imageIndex,
                                         const EnginePreview::EngineCore::Scene::Scene& scene,
                                         std::string_view overlayText,
                                         const OverlayControls& overlayControls,
                                         const EnginePreview::EngineCore::VFX::VfxFrame* vfxFrame,
                                         std::string& error) {
    VkResult result = vkResetCommandBuffer(commandBuffer, 0);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkResetCommandBuffer", error);
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    result = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkBeginCommandBuffer", error);
    }
    drawCalls_ = 0;
    if (timestampQueryPool_ != VK_NULL_HANDLE) {
        vkCmdResetQueryPool(commandBuffer, timestampQueryPool_, 0u, 2u);
        vkCmdWriteTimestamp(commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                            timestampQueryPool_, 0u);
    }
    if (!PrepareParticleFrame(commandBuffer, vfxFrame, error)) {
        return false;
    }

    const auto& directionalLights = scene.Lights();
    bool renderDirectionalShadow = false;
    for (std::size_t index = 0; index < directionalLights.DirectionalLightCount(); ++index) {
        const auto& light = directionalLights.DirectionalLightAt(index);
        if (light.castsShadows && light.intensity > 0.0f && light.direction.LengthSquared() > 1.0e-8f) {
            renderDirectionalShadow = true;
            break;
        }
    }
    if (scene.IsActive() && shadowRenderPass_ != VK_NULL_HANDLE) {
        VkClearValue shadowClear{};
        shadowClear.depthStencil.depth = 1.0f;
        VkRenderPassBeginInfo shadowPassInfo{};
        shadowPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        shadowPassInfo.renderPass = shadowRenderPass_;
        shadowPassInfo.framebuffer = shadowMapFramebuffer_;
        shadowPassInfo.renderArea.offset = {0, 0};
        shadowPassInfo.renderArea.extent = {kShadowMapDimension, kShadowMapDimension};
        shadowPassInfo.clearValueCount = 1;
        shadowPassInfo.pClearValues = &shadowClear;
        vkCmdBeginRenderPass(commandBuffer, &shadowPassInfo, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipeline_);
        const VkViewport shadowViewport{
            0.0f, 0.0f, static_cast<float>(kShadowMapDimension),
            static_cast<float>(kShadowMapDimension), 0.0f, 1.0f,
        };
        const VkRect2D shadowScissor{{0, 0}, {kShadowMapDimension, kShadowMapDimension}};
        vkCmdSetViewport(commandBuffer, 0, 1, &shadowViewport);
        vkCmdSetScissor(commandBuffer, 0, 1, &shadowScissor);
        vkCmdSetDepthBias(commandBuffer, 1.0f, 0.0f, 2.0f);
        vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                shadowPipelineLayout_, 0, 1, &globalDescriptorSet_, 0, nullptr);
        if (renderDirectionalShadow) {
            ShadowDrawContext shadowDraw{};
            shadowDraw.commandBuffer = commandBuffer;
            shadowDraw.pipelineLayout = shadowPipelineLayout_;
            shadowDraw.globalDescriptorSet = globalDescriptorSet_;
            shadowDraw.gpuMeshes = &gpuMeshes_;
            shadowDraw.drawCalls = &drawCalls_;
            scene.Graph().Traverse(&VulkanRenderer::DrawShadowMesh, &shadowDraw);
        }
        vkCmdEndRenderPass(commandBuffer);
    }

    std::array<VkClearValue, 2> clearValues{};
    clearValues[0].color.float32[0] = settings_.background.red;
    clearValues[0].color.float32[1] = settings_.background.green;
    clearValues[0].color.float32[2] = settings_.background.blue;
    clearValues[0].color.float32[3] = settings_.background.alpha;
    clearValues[1].depthStencil.depth = 1.0f;
    clearValues[1].depthStencil.stencil = 0;

    VkRenderPassBeginInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderPassInfo.renderPass = renderPass_;
    renderPassInfo.framebuffer = framebuffers_[imageIndex];
    renderPassInfo.renderArea.offset = {0, 0};
    renderPassInfo.renderArea.extent = swapchainExtent_;
    renderPassInfo.clearValueCount = static_cast<std::uint32_t>(clearValues.size());
    renderPassInfo.pClearValues = clearValues.data();

    vkCmdBeginRenderPass(commandBuffer, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipeline_);

    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(swapchainExtent_.width);
    viewport.height = static_cast<float>(swapchainExtent_.height);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = swapchainExtent_;
    vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
    vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

    OverlayPushConstants triangleConstants{};
    triangleConstants.mode = 0;
    vkCmdPushConstants(commandBuffer, pipelineLayout_,
                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, static_cast<std::uint32_t>(sizeof(triangleConstants)), &triangleConstants);
    vkCmdDraw(commandBuffer, 3, 1, 0, 0);
    ++drawCalls_;

    if (scene.IsActive() && scene.Graph().ObjectCount() > 0) {
        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, meshPipeline_);
        MeshDrawContext drawContext{};
        drawContext.commandBuffer = commandBuffer;
        drawContext.pipelineLayout = meshPipelineLayout_;
        drawContext.globalDescriptorSet = globalDescriptorSet_;
        drawContext.gpuMaterials = &gpuMaterials_;
        drawContext.gpuMeshes = &gpuMeshes_;
        drawContext.drawCalls = &drawCalls_;
        scene.Graph().Traverse(&VulkanRenderer::DrawSceneMesh, &drawContext);
    }
    DrawParticles(commandBuffer, scene, vfxFrame);
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, graphicsPipeline_);

    const Vulkan::PreviewOverlayLayout overlayLayout = Vulkan::CalculatePreviewOverlayLayout(
        swapchainExtent_.width, swapchainExtent_.height);
    const bool gameOverlay = !overlayControls.showCameraPanel;
    const Vulkan::GameActionLayout gameLayout = Vulkan::CalculateGameActionLayout(
        swapchainExtent_.width, swapchainExtent_.height);
    const std::uint32_t overlayTextX = Vulkan::CalculateOverlayTextX(
        swapchainExtent_.width, swapchainExtent_.height);
    const std::uint32_t overlayScale = gameOverlay ? gameLayout.scale : overlayLayout.scale;
    const std::uint32_t overlayWidth = gameOverlay ? gameLayout.width
                                                   : overlayLayout.controlWidth;
    if (!overlayText.empty() && swapchainExtent_.width > overlayTextX &&
        swapchainExtent_.height > kOverlayTextMargin) {
        const OverlayPushConstants overlayConstants = MakeOverlayPushConstants(
            overlayText, overlayScale, overlayTextX, kOverlayTextMargin);
        vkCmdPushConstants(commandBuffer, pipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, static_cast<std::uint32_t>(sizeof(overlayConstants)), &overlayConstants);

        VkRect2D overlayScissor{};
        overlayScissor.offset = {static_cast<std::int32_t>(overlayTextX),
                                 static_cast<std::int32_t>(kOverlayTextMargin)};
        overlayScissor.extent.width = std::min(overlayWidth,
                                               swapchainExtent_.width - overlayTextX);
        overlayScissor.extent.height = std::min(overlayConstants.lineCount * 6u * overlayScale,
                                                swapchainExtent_.height - kOverlayTextMargin);
        if (overlayScissor.extent.width > 0 && overlayScissor.extent.height > 0) {
            vkCmdSetScissor(commandBuffer, 0, 1, &overlayScissor);
            vkCmdDraw(commandBuffer, 6, 1, 0, 0);
            ++drawCalls_;
        }
    }

    if (swapchainExtent_.width > kOverlayTextMargin &&
        swapchainExtent_.height > kOverlayTextMargin) {
        const auto drawControlPanel = [&](std::string_view text,
                                          std::uint32_t panelY,
                                          std::uint32_t panelHeight) {
            const OverlayPushConstants panelConstants = MakeOverlayPushConstants(
                text, overlayScale, kOverlayTextMargin, panelY);
            vkCmdPushConstants(commandBuffer, pipelineLayout_,
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, static_cast<std::uint32_t>(sizeof(panelConstants)), &panelConstants);
            VkRect2D panelScissor{};
            panelScissor.offset = {static_cast<std::int32_t>(kOverlayTextMargin),
                                   static_cast<std::int32_t>(panelY)};
            panelScissor.extent.width = std::min(overlayLayout.controlWidth,
                                                 swapchainExtent_.width - kOverlayTextMargin);
            panelScissor.extent.height = panelY < swapchainExtent_.height
                ? std::min(panelHeight, swapchainExtent_.height - panelY) : 0u;
            if (panelScissor.extent.width > 0 && panelScissor.extent.height > 0) {
                vkCmdSetScissor(commandBuffer, 0, 1, &panelScissor);
                vkCmdDraw(commandBuffer, 6, 1, 0, 0);
                ++drawCalls_;
            }
        };
        const auto drawGameActionPanel = [&](std::string_view text) {
            std::array<std::string_view, Vulkan::kGameActionRows> rows{};
            std::size_t rowCount = 0;
            std::size_t start = 0;
            while (rowCount < rows.size()) {
                const std::size_t end = text.find('\n', start);
                rows[rowCount++] = text.substr(start,
                    end == std::string_view::npos ? std::string_view::npos
                                                  : end - start);
                if (end == std::string_view::npos) {
                    break;
                }
                start = end + 1u;
            }
            for (std::size_t rowIndex = 0; rowIndex < rowCount; ++rowIndex) {
                if (rows[rowIndex].empty()) {
                    continue;
                }
                const std::uint32_t rowY = gameLayout.y +
                    static_cast<std::uint32_t>(rowIndex) * gameLayout.rowHeight;
                std::array<char, 64> padded{};
                const int labelLength = static_cast<int>(std::min<std::size_t>(
                    rows[rowIndex].size(),
                    static_cast<std::size_t>(Vulkan::kOverlayCharactersPerLine)));
                std::snprintf(padded.data(), padded.size(), "\n%.*s\n", labelLength,
                              rows[rowIndex].data());
                const OverlayPushConstants buttonConstants = MakeOverlayPushConstants(
                    std::string_view(padded.data()), gameLayout.scale,
                    gameLayout.x, rowY);
                vkCmdPushConstants(commandBuffer, pipelineLayout_,
                                   VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0, static_cast<std::uint32_t>(sizeof(buttonConstants)),
                                   &buttonConstants);
                VkRect2D buttonScissor{};
                buttonScissor.offset = {static_cast<std::int32_t>(gameLayout.x),
                                        static_cast<std::int32_t>(rowY)};
                buttonScissor.extent.width = std::min(gameLayout.width,
                    swapchainExtent_.width - gameLayout.x);
                buttonScissor.extent.height = std::min(gameLayout.rowHeight,
                    swapchainExtent_.height - rowY);
                if (buttonScissor.extent.width > 0 && buttonScissor.extent.height > 0) {
                    vkCmdSetScissor(commandBuffer, 0, 1, &buttonScissor);
                    vkCmdDraw(commandBuffer, 6, 1, 0, 0);
                    ++drawCalls_;
                }
            }
        };
        constexpr std::string_view defaultCameraControlText =
            "SCENE -/+\nMODE -/+\nCAM -/+ SEL\nZOOM -/+\nSENS -/+ ADJ\nSPD -/+ ADJ\nFOCUS RESET";
        constexpr std::string_view defaultActionPanelText =
            "MAT -/+ PICK\nROUGH -/+ ADJ\nMETAL -/+ ADJ\nDRAG ORBIT\nPINCH ZOOM";
        const std::string_view cameraControlText = overlayControls.cameraPanelText.empty()
            ? defaultCameraControlText : overlayControls.cameraPanelText;
        const std::string_view actionPanelText = overlayControls.actionPanelText.empty()
            ? defaultActionPanelText : overlayControls.actionPanelText;
        if (overlayControls.showCameraPanel) {
            drawControlPanel(cameraControlText, overlayLayout.cameraPanelY,
                             overlayLayout.cameraPanelHeight);
        }
        if (overlayControls.showActionPanel) {
            if (gameOverlay) {
                drawGameActionPanel(actionPanelText);
            } else {
                drawControlPanel(actionPanelText, overlayLayout.materialPanelY,
                                 overlayLayout.materialPanelHeight);
            }
        }

        const auto drawVehicleHint = [&](std::string_view text,
                                         std::uint32_t originX,
                                         std::uint32_t originY) {
            if (text.empty() || originX >= swapchainExtent_.width ||
                originY >= swapchainExtent_.height) {
                return;
            }
            const OverlayPushConstants hintConstants = MakeOverlayPushConstants(
                text, overlayLayout.vehicleControlScale, originX, originY);
            vkCmdPushConstants(commandBuffer, pipelineLayout_,
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, static_cast<std::uint32_t>(sizeof(hintConstants)), &hintConstants);
            VkRect2D hintScissor{};
            hintScissor.offset = {static_cast<std::int32_t>(originX),
                                  static_cast<std::int32_t>(originY)};
            hintScissor.extent.width = std::min(overlayLayout.vehicleControlWidth,
                                                swapchainExtent_.width - originX);
            hintScissor.extent.height = std::min(6u * overlayLayout.vehicleControlScale,
                                                 swapchainExtent_.height - originY);
            if (hintScissor.extent.width > 0 && hintScissor.extent.height > 0) {
                vkCmdSetScissor(commandBuffer, 0, 1, &hintScissor);
                vkCmdDraw(commandBuffer, 6, 1, 0, 0);
                ++drawCalls_;
            }
        };
        drawVehicleHint(overlayControls.vehicleSteeringText,
                        overlayLayout.vehicleSteeringLabelX,
                        overlayLayout.vehicleSteeringLabelY);
        drawVehicleHint(overlayControls.vehiclePedalText,
                        overlayLayout.vehiclePedalLabelX,
                        overlayLayout.vehiclePedalLabelY);

        const Vulkan::HomeButtonLayout homeButton =
            Vulkan::CalculateHomeButtonLayout(
                swapchainExtent_.width, swapchainExtent_.height);
        if (homeButton.width > 0u && homeButton.height > 0u) {
            const OverlayPushConstants homeConstants = MakeOverlayPushConstants(
                "\n\n   HOME", homeButton.scale, homeButton.x, homeButton.y);
            vkCmdPushConstants(commandBuffer, pipelineLayout_,
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, static_cast<std::uint32_t>(sizeof(homeConstants)),
                               &homeConstants);
            VkRect2D homeScissor{};
            homeScissor.offset = {static_cast<std::int32_t>(homeButton.x),
                                  static_cast<std::int32_t>(homeButton.y)};
            homeScissor.extent.width = std::min(
                homeButton.width, swapchainExtent_.width - homeButton.x);
            homeScissor.extent.height = std::min(
                homeButton.height, swapchainExtent_.height - homeButton.y);
            vkCmdSetScissor(commandBuffer, 0, 1, &homeScissor);
            vkCmdDraw(commandBuffer, 6, 1, 0, 0);
            ++drawCalls_;
        }

        const Vulkan::DiagnosticsButtonLayout diagnosticsButton =
            Vulkan::CalculateDiagnosticsButtonLayout(
                swapchainExtent_.width, swapchainExtent_.height);
        if (diagnosticsButton.width > 0u && diagnosticsButton.height > 0u) {
            const OverlayPushConstants diagnosticsConstants = MakeOverlayPushConstants(
                overlayControls.diagnosticsVisible ? "\n\n   HIDE" : "\n\n   DIAG",
                diagnosticsButton.scale, diagnosticsButton.x, diagnosticsButton.y);
            vkCmdPushConstants(commandBuffer, pipelineLayout_,
                               VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, static_cast<std::uint32_t>(sizeof(diagnosticsConstants)),
                               &diagnosticsConstants);
            VkRect2D diagnosticsScissor{};
            diagnosticsScissor.offset = {static_cast<std::int32_t>(diagnosticsButton.x),
                                         static_cast<std::int32_t>(diagnosticsButton.y)};
            diagnosticsScissor.extent.width = std::min(
                diagnosticsButton.width, swapchainExtent_.width - diagnosticsButton.x);
            diagnosticsScissor.extent.height = std::min(
                diagnosticsButton.height, swapchainExtent_.height - diagnosticsButton.y);
            vkCmdSetScissor(commandBuffer, 0, 1, &diagnosticsScissor);
            vkCmdDraw(commandBuffer, 6, 1, 0, 0);
            ++drawCalls_;
        }
    }
    vkCmdEndRenderPass(commandBuffer);
    if (timestampQueryPool_ != VK_NULL_HANDLE) {
        vkCmdWriteTimestamp(commandBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                            timestampQueryPool_, 1u);
    }

    result = vkEndCommandBuffer(commandBuffer);
    return result == VK_SUCCESS || SetVulkanError(result, "vkEndCommandBuffer", error);
}

FrameResult VulkanRenderer::Draw(const EnginePreview::EngineCore::Scene::Scene& scene,
                                 std::string_view overlayText,
                                 std::string& error,
                                 const OverlayControls& overlayControls,
                                 const EnginePreview::EngineCore::VFX::VfxFrame* vfxFrame) {
    error.clear();
    if (!ready_) {
        error = "Vulkan renderer is not ready.";
        return FrameResult::Error;
    }
    VkResult result = vkWaitForFences(device_, 1, &inFlightFence_, VK_TRUE,
                                      std::numeric_limits<std::uint64_t>::max());
    if (result != VK_SUCCESS) {
        ready_ = false;
        SetVulkanError(result, "vkWaitForFences", error);
        return FrameResult::Error;
    }
    UpdateTimestampMetrics();
    if (!EnsureSceneResources(scene, error) ||
        !UpdateSceneUniforms(scene, vfxFrame, error)) {
        return FrameResult::Error;
    }
    DestroyUnusedGpuParticleEffects(vfxFrame);

    std::uint32_t imageIndex = 0;
    result = vkAcquireNextImageKHR(device_, swapchain_, std::numeric_limits<std::uint64_t>::max(),
                                   imageAvailableSemaphore_, VK_NULL_HANDLE, &imageIndex);
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        return FrameResult::RecreateSwapchain;
    }
    const bool acquireSuboptimal = result == VK_SUBOPTIMAL_KHR;
    if (result != VK_SUCCESS && !acquireSuboptimal) {
        ready_ = false;
        SetVulkanError(result, "vkAcquireNextImageKHR", error);
        return FrameResult::Error;
    }
    if (imageIndex >= commandBuffers_.size()) {
        ready_ = false;
        error = "Vulkan returned a swapchain image index outside the recorded command buffer range.";
        EP_LOG_ERROR("%s", error.c_str());
        return FrameResult::Error;
    }

    if (imageIndex >= renderFinishedSemaphores_.size()) {
        ready_ = false;
        error = "Vulkan returned a swapchain image without a matching presentation semaphore.";
        EP_LOG_ERROR("%s", error.c_str());
        return FrameResult::Error;
    }

    if (!RecordCommandBuffer(commandBuffers_[imageIndex], imageIndex, scene, overlayText,
                              overlayControls, vfxFrame, error)) {
        ready_ = false;
        return FrameResult::Error;
    }

    result = vkResetFences(device_, 1, &inFlightFence_);
    if (result != VK_SUCCESS) {
        ready_ = false;
        SetVulkanError(result, "vkResetFences", error);
        return FrameResult::Error;
    }

    const VkSemaphore renderFinishedSemaphore = renderFinishedSemaphores_[imageIndex];
    const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &imageAvailableSemaphore_;
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffers_[imageIndex];
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &renderFinishedSemaphore;

    result = vkQueueSubmit(graphicsQueue_, 1, &submitInfo, inFlightFence_);
    if (result != VK_SUCCESS) {
        ready_ = false;
        SetVulkanError(result, "vkQueueSubmit", error);
        return FrameResult::Error;
    }
    timestampResultsPending_ = timestampQueryPool_ != VK_NULL_HANDLE;

    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = &renderFinishedSemaphore;
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = &swapchain_;
    presentInfo.pImageIndices = &imageIndex;

    result = vkQueuePresentKHR(presentQueue_, &presentInfo);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR || acquireSuboptimal) {
        return FrameResult::RecreateSwapchain;
    }
    if (result != VK_SUCCESS) {
        ready_ = false;
        SetVulkanError(result, "vkQueuePresentKHR", error);
        return FrameResult::Error;
    }
    return FrameResult::Rendered;
}

}  // namespace EnginePreview::Graphics
