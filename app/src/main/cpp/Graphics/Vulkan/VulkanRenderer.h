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
#include "Graphics/ControlPanel.h"
#include "Graphics/ShadowFrustum.h"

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
        bool gpuTimestampQueriesAvailable = false;
        bool gpuFrameTimeAvailable = false;
    };

    struct OverlayControls final {
        std::string_view cameraPanelText{};
        std::string_view actionPanelText{};
        std::string_view vehicleSteeringText{};
        std::string_view vehiclePedalText{};
        // Which scene's panel table to draw when actionPanelText is empty.
        ControlPanelScene panelScene = ControlPanelScene::Material;
        VehiclePanelState vehiclePanel{};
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
                     const OverlayControls& overlayControls);
    void Shutdown() noexcept;

    bool IsReady() const noexcept { return ready_; }
    PerformanceMetrics GetPerformanceMetrics() const noexcept;
    const std::string& DeviceName() const noexcept { return deviceName_; }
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
        std::uint32_t mipLevels = 1;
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
        // false = opaque pass (atmosphere skipped), true = transparent pass.
        bool transparentPass = false;
    };

    struct ShadowDrawContext final {
        VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
        VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
        VkDescriptorSet globalDescriptorSet = VK_NULL_HANDLE;
        const std::unordered_map<EnginePreview::EngineCore::Geometry::MeshId, GpuMesh>*
            gpuMeshes = nullptr;
        EnginePreview::EngineCore::Geometry::MeshId lastBoundMesh = 0;
        // false = opaque pass (atmosphere skipped), true = transparent pass.
        bool transparentPass = false;
    };

    bool CreateInstance(std::string& error);
    bool CreateSurface(std::string& error);
    bool SelectPhysicalDevice(std::string& error);
    bool CreateLogicalDevice(std::string& error);
    bool CreateCommandPool(std::string& error);
    void QuerySamplerCapabilities() noexcept;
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
    // The single mesh pipeline shared the depth test/write state, so the
    // atmosphere shell drew depth-tested and opaque. A second pipeline with
    // depth writes disabled and no culling draws it last, blended.
    bool CreateTransparentPipeline(std::string& error);
    bool CreateFramebuffers(std::string& error);
    bool CreateCommandBuffers(std::string& error);
    bool CreateSyncObjects(std::string& error);
    bool EnsureSceneResources(const EnginePreview::EngineCore::Scene::Scene& scene,
                              std::string& error);
    bool EnsureTexture(const EnginePreview::EngineCore::Geometry::TexturePtr& texture,
                       std::string& error);
    // Uploads several not-yet-resident textures through one command buffer and
    // one queue fence, so switching scene/LOD does not stall once per texture.
    bool UploadPendingTextures(const std::vector<EnginePreview::EngineCore::Geometry::TexturePtr>& textures,
                               std::string& error);
    static std::uint32_t MipLevelCount(std::uint32_t width, std::uint32_t height) noexcept;
    void RefreshShadowFrustum(const EnginePreview::EngineCore::Scene::Scene& scene) noexcept;
    bool EnsureMaterial(const EnginePreview::EngineCore::Geometry::MaterialPtr& material,
                        const EnginePreview::EngineCore::Geometry::TexturePtr& environmentTexture,
                        std::string& error);
    // Uploads CPU mesh data through a device-local buffer filled by a staging
    // copy. Uses one reusable staging command buffer + fence instead of
    // mapping DEVICE_LOCAL|HOST_VISIBLE memory, which most mobile drivers do
    // not expose and which makes the data uncached for the GPU.
    bool UploadMesh(const EnginePreview::EngineCore::Geometry::MeshPtr& mesh,
                    std::string& error);
    bool EnsureUploadCommandBuffer(std::string& error);
    void DestroyUploadResources() noexcept;
    bool UpdateSceneUniforms(const EnginePreview::EngineCore::Scene::Scene& scene,
                             std::string& error);
    bool RecordCommandBuffer(VkCommandBuffer commandBuffer,
                             std::uint32_t imageIndex,
                             const EnginePreview::EngineCore::Scene::Scene& scene,
                             std::string_view overlayText,
                             const OverlayControls& overlayControls,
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
    VkPipeline transparentPipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout transparentPipelineLayout_ = VK_NULL_HANDLE;
    std::unordered_map<EnginePreview::EngineCore::Geometry::MeshId, GpuMesh> gpuMeshes_;
    std::unordered_map<EnginePreview::EngineCore::Geometry::TextureId, GpuTexture> gpuTextures_;
    std::unordered_map<const EnginePreview::EngineCore::Geometry::Material*, GpuMaterial> gpuMaterials_;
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
    bool samplerAnisotropyEnabled_ = false;
    float maxSamplerAnisotropy_ = 1.0f;
    ShadowFrustum shadowFrustum_{};
    EnginePreview::EngineCore::Scene::SceneId shadowFrustumSceneId_ = 0;
    std::vector<EnginePreview::EngineCore::Geometry::TexturePtr> pendingTextures_;
    VkCommandPool uploadCommandPool_ = VK_NULL_HANDLE;
    VkCommandBuffer uploadCommandBuffer_ = VK_NULL_HANDLE;
    VkFence uploadFence_ = VK_NULL_HANDLE;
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

    VkSemaphore imageAvailableSemaphore_ = VK_NULL_HANDLE;
    std::vector<VkSemaphore> renderFinishedSemaphores_;
    VkFence inFlightFence_ = VK_NULL_HANDLE;
    VkQueryPool timestampQueryPool_ = VK_NULL_HANDLE;
    std::uint32_t timestampValidBits_ = 0;
    double timestampPeriodNanoseconds_ = 0.0;
    double gpuFrameMilliseconds_ = 0.0;
    bool timestampResultsPending_ = false;
    bool gpuFrameTimeAvailable_ = false;
    bool ready_ = false;
};

}  // namespace EnginePreview::Graphics
