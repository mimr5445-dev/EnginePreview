#pragma once

#include <android/native_window.h>
#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Core/RenderSettings.h"
#include "Engine/Geometry/Material.h"
#include "Engine/Geometry/Mesh.h"
#include "Engine/Geometry/Texture2D.h"
#include "Engine/Scene/Scene.h"
#include "Engine/VFX/VfxManager.h"

namespace EnginePreview::Graphics {

enum class FrameResult {
    Rendered,
    RecreateSwapchain,
    Error,
};

// Owns Vulkan objects only. Android lifecycle and NativeActivity callbacks live
// in Platform/Android, so the renderer can later be replaced by another backend.
class VulkanRenderer final {
public:
    struct PerformanceMetrics final {
        std::uint64_t estimatedGpuMemoryBytes = 0;
        double gpuFrameMilliseconds = 0.0;
        std::uint32_t drawCalls = 0;
        bool gpuTimestampQueriesAvailable = false;
        bool gpuFrameTimeAvailable = false;
    };

    struct OverlayControls final {
        std::string_view cameraPanelText{};
        std::string_view actionPanelText{};
        std::string_view vehicleSteeringText{};
        std::string_view vehiclePedalText{};
        bool showCameraPanel = true;
        bool showActionPanel = true;
        bool diagnosticsVisible = false;
    };

    explicit VulkanRenderer(Core::RenderSettings settings = {});
    ~VulkanRenderer();

    VulkanRenderer(const VulkanRenderer&) = delete;
    VulkanRenderer& operator=(const VulkanRenderer&) = delete;

    bool Initialize(ANativeWindow* window, std::string& error);
    bool RecreateSwapchain(std::string& error);
    FrameResult Draw(const EnginePreview::EngineCore::Scene::Scene& scene,
                     std::string_view overlayText,
                     std::string& error,
                     const OverlayControls& overlayControls,
                     const EnginePreview::EngineCore::VFX::VfxFrame* vfxFrame = nullptr);
    void Shutdown() noexcept;

    bool IsReady() const noexcept { return ready_; }
    bool SupportsGpuParticles() const noexcept { return gpuParticlesSupported_; }
    PerformanceMetrics GetPerformanceMetrics() const noexcept;
    const std::string& DeviceName() const noexcept { return deviceName_; }
    const std::string& DriverInfo() const noexcept { return driverInfo_; }
    void SetBackgroundColor(const Core::Color& color) noexcept;

private:
    struct GpuMesh final {
        EnginePreview::EngineCore::Geometry::MeshPtr source;
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkDeviceSize indexOffset = 0;
        std::uint32_t indexCount = 0;
    };

    struct GpuTexture final {
        EnginePreview::EngineCore::Geometry::TexturePtr source;
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
    };

    struct GpuMaterial final {
        EnginePreview::EngineCore::Geometry::MaterialPtr source;
        VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
        std::array<EnginePreview::EngineCore::Geometry::TextureId, 5> textureIds{};
        bool descriptorsValid = false;
    };

    struct MeshUploadContext final {
        VulkanRenderer* renderer = nullptr;
        std::string* error = nullptr;
        EnginePreview::EngineCore::Geometry::TexturePtr environmentTexture{};
        bool success = true;
    };

    struct MeshDrawContext final {
        VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
        VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
        VkDescriptorSet globalDescriptorSet = VK_NULL_HANDLE;
        const std::unordered_map<const EnginePreview::EngineCore::Geometry::Material*, GpuMaterial>*
            gpuMaterials = nullptr;
        const std::unordered_map<EnginePreview::EngineCore::Geometry::MeshId, GpuMesh>*
            gpuMeshes = nullptr;
        EnginePreview::EngineCore::Geometry::MeshId lastBoundMesh = 0;
        std::uint32_t* drawCalls = nullptr;
    };

    struct GpuParticleEffect final {
        VkBuffer stateBuffer = VK_NULL_HANDLE;
        VkDeviceMemory stateMemory = VK_NULL_HANDLE;
        void* stateMapped = nullptr;
        VkMemoryPropertyFlags stateMemoryProperties = 0;
        VkBuffer instanceBuffer = VK_NULL_HANDLE;
        VkDeviceMemory instanceMemory = VK_NULL_HANDLE;
        VkBuffer indirectBuffer = VK_NULL_HANDLE;
        VkDeviceMemory indirectMemory = VK_NULL_HANDLE;
        VkDescriptorSet computeDescriptorSet = VK_NULL_HANDLE;
        std::uint32_t capacity = 0;
        std::uint64_t resourceBytes = 0;
        bool reset = true;
    };

    struct ShadowDrawContext final {
        VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
        VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
        VkDescriptorSet globalDescriptorSet = VK_NULL_HANDLE;
        const std::unordered_map<EnginePreview::EngineCore::Geometry::MeshId, GpuMesh>*
            gpuMeshes = nullptr;
        EnginePreview::EngineCore::Geometry::MeshId lastBoundMesh = 0;
        std::uint32_t* drawCalls = nullptr;
    };

    bool CreateInstance(std::string& error);
    bool CreateSurface(std::string& error);
    bool SelectPhysicalDevice(std::string& error);
    bool CreateLogicalDevice(std::string& error);
    bool CreateCommandPool(std::string& error);
    void CreateTimestampResources() noexcept;
    void UpdateTimestampMetrics() noexcept;
    void DestroyTimestampResources() noexcept;
    bool CreateLightingResources(std::string& error);
    bool CreateShadowResources(std::string& error);
    bool CreateShadowPipeline(std::string& error);
    bool CreateSwapchainResources(std::string& error);
    bool CreateDepthResources(std::string& error);
    bool CreateRenderPass(std::string& error);
    bool CreateGraphicsPipeline(std::string& error);
    bool CreateMeshPipeline(std::string& error);
    bool CreateParticleResources(std::string& error);
    void DestroyParticleResources() noexcept;
    bool CreateParticlePipelines(std::string& error);
    void DestroyParticlePipelines() noexcept;
    bool CreateParticleBuffer(VkDeviceSize size,
                              VkBufferUsageFlags usage,
                              VkMemoryPropertyFlags required,
                              VkMemoryPropertyFlags preferred,
                              VkBuffer& buffer,
                              VkDeviceMemory& memory,
                              void** mapped,
                              VkMemoryPropertyFlags* selectedProperties,
                              std::string& error);
    bool EnsureGpuParticleEffect(const EnginePreview::EngineCore::VFX::GpuParticleEffectFrame& effect,
                                 std::string& error);
    void DestroyGpuParticleEffect(GpuParticleEffect& effect) noexcept;
    void DestroyUnusedGpuParticleEffects(
        const EnginePreview::EngineCore::VFX::VfxFrame* vfxFrame) noexcept;
    bool PrepareParticleFrame(VkCommandBuffer commandBuffer,
                              const EnginePreview::EngineCore::VFX::VfxFrame* vfxFrame,
                              std::string& error);
    void DrawParticles(VkCommandBuffer commandBuffer,
                       const EnginePreview::EngineCore::Scene::Scene& scene,
                       const EnginePreview::EngineCore::VFX::VfxFrame* vfxFrame) noexcept;
    bool CreateFramebuffers(std::string& error);
    bool CreateCommandBuffers(std::string& error);
    bool CreateSyncObjects(std::string& error);
    bool EnsureSceneResources(const EnginePreview::EngineCore::Scene::Scene& scene,
                              std::string& error);
    bool EnsureTexture(const EnginePreview::EngineCore::Geometry::TexturePtr& texture,
                       std::string& error);
    bool EnsureMaterial(const EnginePreview::EngineCore::Geometry::MaterialPtr& material,
                        const EnginePreview::EngineCore::Geometry::TexturePtr& environmentTexture,
                        std::string& error);
    bool UploadMesh(const EnginePreview::EngineCore::Geometry::MeshPtr& mesh,
                    std::string& error);
    bool UpdateSceneUniforms(const EnginePreview::EngineCore::Scene::Scene& scene,
                             const EnginePreview::EngineCore::VFX::VfxFrame* vfxFrame,
                             std::string& error);
    bool RecordCommandBuffer(VkCommandBuffer commandBuffer,
                             std::uint32_t imageIndex,
                             const EnginePreview::EngineCore::Scene::Scene& scene,
                             std::string_view overlayText,
                             const OverlayControls& overlayControls,
                             const EnginePreview::EngineCore::VFX::VfxFrame* vfxFrame,
                             std::string& error);
    static void EnsureMeshUploaded(const EnginePreview::EngineCore::Scene::SceneObject& object,
                                   void* context) noexcept;
    static void DrawSceneMesh(const EnginePreview::EngineCore::Scene::SceneObject& object,
                              void* context) noexcept;
    static void DrawShadowMesh(const EnginePreview::EngineCore::Scene::SceneObject& object,
                               void* context) noexcept;

    void DestroySyncObjects() noexcept;
    void DestroyMeshCache() noexcept;
    void DestroyTextureCache() noexcept;
    void DestroyLightingResources() noexcept;
    void DestroyDepthResources() noexcept;
    void DestroySwapchainResources() noexcept;
    bool SetVulkanError(VkResult result, const char* operation, std::string& error) const;

    Core::RenderSettings settings_;
    ANativeWindow* window_ = nullptr;  // Borrowed; NativeActivity owns the window lifetime.

    VkInstance instance_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    VkQueue presentQueue_ = VK_NULL_HANDLE;
    std::uint32_t graphicsQueueFamily_ = UINT32_MAX;
    std::uint32_t presentQueueFamily_ = UINT32_MAX;
    std::string deviceName_;
    std::string driverInfo_;

    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat swapchainFormat_ = VK_FORMAT_UNDEFINED;
    VkFormat depthFormat_ = VK_FORMAT_UNDEFINED;
    VkExtent2D swapchainExtent_{};
    std::vector<VkImage> swapchainImages_;
    std::vector<VkImageView> imageViews_;
    VkImage depthImage_ = VK_NULL_HANDLE;
    VkDeviceMemory depthImageMemory_ = VK_NULL_HANDLE;
    VkImageView depthImageView_ = VK_NULL_HANDLE;
    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline graphicsPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout meshPipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline meshPipeline_ = VK_NULL_HANDLE;
    std::unordered_map<EnginePreview::EngineCore::Geometry::MeshId, GpuMesh> gpuMeshes_;
    std::unordered_map<EnginePreview::EngineCore::Geometry::TextureId, GpuTexture> gpuTextures_;
    std::unordered_map<const EnginePreview::EngineCore::Geometry::Material*, GpuMaterial> gpuMaterials_;
    std::unordered_map<EnginePreview::EngineCore::VFX::VfxEffectId, GpuParticleEffect>
        gpuParticleEffects_;
    std::vector<VkFramebuffer> framebuffers_;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> commandBuffers_;

    VkBuffer lightingUniformBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory lightingUniformMemory_ = VK_NULL_HANDLE;
    void* lightingUniformMapped_ = nullptr;
    VkMemoryPropertyFlags lightingUniformMemoryProperties_ = 0;
    VkDescriptorSetLayout globalDescriptorSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout materialDescriptorSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkDescriptorSet globalDescriptorSet_ = VK_NULL_HANDLE;
    VkSampler textureSampler_ = VK_NULL_HANDLE;
    VkSampler shadowSampler_ = VK_NULL_HANDLE;
    EnginePreview::EngineCore::Geometry::TexturePtr defaultBaseColorTexture_{};
    EnginePreview::EngineCore::Geometry::TexturePtr defaultNormalTexture_{};
    EnginePreview::EngineCore::Geometry::TexturePtr defaultMetallicRoughnessTexture_{};
    EnginePreview::EngineCore::Geometry::TexturePtr defaultOcclusionTexture_{};
    EnginePreview::EngineCore::Geometry::TexturePtr defaultEnvironmentTexture_{};

    VkFormat shadowMapFormat_ = VK_FORMAT_UNDEFINED;
    VkImage shadowMapImage_ = VK_NULL_HANDLE;
    VkDeviceMemory shadowMapMemory_ = VK_NULL_HANDLE;
    VkImageView shadowMapView_ = VK_NULL_HANDLE;
    VkFramebuffer shadowMapFramebuffer_ = VK_NULL_HANDLE;
    VkRenderPass shadowRenderPass_ = VK_NULL_HANDLE;
    VkPipelineLayout shadowPipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline shadowPipeline_ = VK_NULL_HANDLE;

    bool gpuParticlesSupported_ = false;
    VkDescriptorSetLayout particleTextureSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout particleComputeSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool particleDescriptorPool_ = VK_NULL_HANDLE;
    VkDescriptorSet particleTextureDescriptorSet_ = VK_NULL_HANDLE;
    VkSampler particleSampler_ = VK_NULL_HANDLE;
    VkPipelineLayout particlePipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline particleAlphaPipeline_ = VK_NULL_HANDLE;
    VkPipeline particleAdditivePipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout particleComputePipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline particleComputePipeline_ = VK_NULL_HANDLE;
    VkBuffer cpuParticleInstanceBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory cpuParticleInstanceMemory_ = VK_NULL_HANDLE;
    void* cpuParticleInstanceMapped_ = nullptr;
    std::uint32_t cpuParticleInstanceCursor_ = 0;
    EnginePreview::EngineCore::Geometry::TexturePtr particleAtlasTexture_{};
    std::uint64_t particleResourceBytes_ = 0;

    VkSemaphore imageAvailableSemaphore_ = VK_NULL_HANDLE;
    std::vector<VkSemaphore> renderFinishedSemaphores_;
    VkFence inFlightFence_ = VK_NULL_HANDLE;
    VkQueryPool timestampQueryPool_ = VK_NULL_HANDLE;
    std::uint32_t timestampValidBits_ = 0;
    double timestampPeriodNanoseconds_ = 0.0;
    double gpuFrameMilliseconds_ = 0.0;
    bool timestampResultsPending_ = false;
    bool gpuFrameTimeAvailable_ = false;
    std::uint32_t drawCalls_ = 0;
    bool ready_ = false;
};

}  // namespace EnginePreview::Graphics
