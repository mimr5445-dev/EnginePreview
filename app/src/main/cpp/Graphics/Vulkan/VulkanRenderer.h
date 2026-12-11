#pragma once

#include <android/native_window.h>
#include <vulkan/vulkan.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Core/RenderSettings.h"
#include "Engine/Geometry/Mesh.h"
#include "Engine/Scene/Scene.h"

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
    explicit VulkanRenderer(Core::RenderSettings settings = {});
    ~VulkanRenderer();

    VulkanRenderer(const VulkanRenderer&) = delete;
    VulkanRenderer& operator=(const VulkanRenderer&) = delete;

    bool Initialize(ANativeWindow* window, std::string& error);
    bool RecreateSwapchain(std::string& error);
    FrameResult Draw(const EnginePreview::EngineCore::Scene::Scene& scene,
                     std::string_view overlayText,
                     std::string& error);
    void Shutdown() noexcept;

    bool IsReady() const noexcept { return ready_; }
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

    struct MeshUploadContext final {
        VulkanRenderer* renderer = nullptr;
        std::string* error = nullptr;
        bool success = true;
    };

    struct MeshDrawContext final {
        VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
        VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
        EnginePreview::EngineCore::Math::Matrix4 viewProjection{};
        const std::unordered_map<EnginePreview::EngineCore::Geometry::MeshId, GpuMesh>*
            gpuMeshes = nullptr;
        EnginePreview::EngineCore::Geometry::MeshId lastBoundMesh = 0;
    };

    bool CreateInstance(std::string& error);
    bool CreateSurface(std::string& error);
    bool SelectPhysicalDevice(std::string& error);
    bool CreateLogicalDevice(std::string& error);
    bool CreateCommandPool(std::string& error);
    bool CreateSwapchainResources(std::string& error);
    bool CreateDepthResources(std::string& error);
    bool CreateRenderPass(std::string& error);
    bool CreateGraphicsPipeline(std::string& error);
    bool CreateMeshPipeline(std::string& error);
    bool CreateFramebuffers(std::string& error);
    bool CreateCommandBuffers(std::string& error);
    bool CreateSyncObjects(std::string& error);
    bool EnsureSceneMeshes(const EnginePreview::EngineCore::Scene::Scene& scene,
                           std::string& error);
    bool UploadMesh(const EnginePreview::EngineCore::Geometry::MeshPtr& mesh,
                    std::string& error);
    bool RecordCommandBuffer(VkCommandBuffer commandBuffer,
                             std::uint32_t imageIndex,
                             const EnginePreview::EngineCore::Scene::Scene& scene,
                             std::string_view overlayText,
                             std::string& error);
    static void EnsureMeshUploaded(const EnginePreview::EngineCore::Scene::SceneObject& object,
                                   void* context) noexcept;
    static void DrawSceneMesh(const EnginePreview::EngineCore::Scene::SceneObject& object,
                              void* context) noexcept;

    void DestroySyncObjects() noexcept;
    void DestroyMeshCache() noexcept;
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
    std::unordered_map<EnginePreview::EngineCore::Geometry::MeshId, GpuMesh> gpuMeshes_;
    std::vector<VkFramebuffer> framebuffers_;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    std::vector<VkCommandBuffer> commandBuffers_;

    VkSemaphore imageAvailableSemaphore_ = VK_NULL_HANDLE;
    std::vector<VkSemaphore> renderFinishedSemaphores_;
    VkFence inFlightFence_ = VK_NULL_HANDLE;
    bool ready_ = false;
};

}  // namespace EnginePreview::Graphics
