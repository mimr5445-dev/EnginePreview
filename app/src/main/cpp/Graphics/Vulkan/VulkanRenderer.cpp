#include "Graphics/Vulkan/VulkanRenderer.h"

#include "Core/Log.h"
#include "Engine/Lighting/SceneLighting.h"
#include "Graphics/Vulkan/OverlayLayout.h"
#include "Graphics/Vulkan/Shaders/MeshShaders.h"
#include "Graphics/Vulkan/Shaders/ParticleShaders.h"
#include "Engine/VFX/ParticleTexture.h"
#include "Graphics/Vulkan/Shaders/ShadowShaders.h"
#include "Graphics/Vulkan/Shaders/TriangleShaders.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace EnginePreview::Graphics {
namespace {

constexpr std::uint32_t kOverlayLines = Vulkan::kOverlayMaximumLines;
constexpr std::uint32_t kOverlayCharactersPerLine = Vulkan::kOverlayCharactersPerLine;
constexpr std::uint32_t kOverlayCharacterCount = kOverlayLines * kOverlayCharactersPerLine;
constexpr std::uint32_t kOverlayTextMargin = Vulkan::kOverlayTextMargin;
constexpr std::uint32_t kShadowMapDimension = 512;
constexpr std::size_t kMaximumGpuLights = 4;
constexpr std::size_t kMaterialTextureCount = 5;
constexpr std::uint32_t kMaximumCachedMaterials = 128;
constexpr std::size_t kMaxCpuParticleInstances = 8192;
constexpr std::uint32_t kMaxGpuParticleEffects = 32;
constexpr std::uint32_t kParticleComputeGroupSize = 64;

using EnginePreview::EngineCore::Geometry::Material;
using EnginePreview::EngineCore::Geometry::Texture2D;
using EnginePreview::EngineCore::Geometry::TextureColorSpace;
using EnginePreview::EngineCore::Geometry::TexturePtr;
using EnginePreview::EngineCore::Geometry::Vertex;
using EnginePreview::EngineCore::Lighting::SceneLighting;
using EnginePreview::EngineCore::Math::Matrix4;
using EnginePreview::EngineCore::VFX::ParticleInstance;
using EnginePreview::EngineCore::Math::Vector3;

struct alignas(16) MeshPushConstants final {
    Matrix4 modelMatrix{};
    // Three vec4 lanes store the inverse-transpose normal matrix plus one
    // scalar material parameter each, within Vulkan's guaranteed 128 bytes.
    std::array<float, 12> normalAndMaterial{};
    std::array<float, 4> baseColor{};
};
static_assert(sizeof(MeshPushConstants) == 128,
              "Mesh PBR draw data must fit Vulkan's guaranteed push-constant size.");
static_assert(offsetof(MeshPushConstants, normalAndMaterial) == 64);
static_assert(offsetof(MeshPushConstants, baseColor) == 112);
static_assert(sizeof(Matrix4) == sizeof(float) * 16);

struct alignas(16) GpuDirectionalLight final {
    std::array<float, 4> direction{};
    std::array<float, 4> colorIntensity{};
    std::array<float, 4> shadowData{};
};
struct alignas(16) GpuPointLight final {
    std::array<float, 4> positionRange{};
    std::array<float, 4> colorIntensity{};
    std::array<float, 4> reserved{};
};
struct alignas(16) GpuSpotLight final {
    std::array<float, 4> positionRange{};
    std::array<float, 4> directionInner{};
    std::array<float, 4> colorIntensity{};
    std::array<float, 4> coneParams{};
};
struct alignas(16) SceneUniforms final {
    Matrix4 viewProjection{};
    Matrix4 shadowViewProjection{};
    std::array<float, 4> cameraPosition{};
    std::array<float, 4> ambientColorIntensity{};
    std::array<float, 4> environmentColorIntensity{};
    std::array<std::uint32_t, 4> lightCounts{};
    std::array<GpuDirectionalLight, kMaximumGpuLights> directionalLights{};
    std::array<GpuPointLight, kMaximumGpuLights> pointLights{};
    std::array<GpuSpotLight, kMaximumGpuLights> spotLights{};
};
static_assert(sizeof(GpuDirectionalLight) == 48);
static_assert(sizeof(GpuPointLight) == 48);
static_assert(sizeof(GpuSpotLight) == 64);
static_assert(offsetof(SceneUniforms, shadowViewProjection) == 64);
static_assert(offsetof(SceneUniforms, cameraPosition) == 128);
static_assert(offsetof(SceneUniforms, lightCounts) == 176);
static_assert(offsetof(SceneUniforms, directionalLights) == 192);
static_assert(offsetof(SceneUniforms, pointLights) == 384);
static_assert(offsetof(SceneUniforms, spotLights) == 576);
static_assert(sizeof(SceneUniforms) == 832);

void SetNormalMatrix(const Matrix4& worldMatrix, MeshPushConstants& constants) noexcept {
    const float a = worldMatrix(0, 0);
    const float b = worldMatrix(0, 1);
    const float c = worldMatrix(0, 2);
    const float d = worldMatrix(1, 0);
    const float e = worldMatrix(1, 1);
    const float f = worldMatrix(1, 2);
    const float g = worldMatrix(2, 0);
    const float h = worldMatrix(2, 1);
    const float i = worldMatrix(2, 2);
    const std::array<std::array<float, 3>, 3> cofactors{{
        {{e * i - f * h, f * g - d * i, d * h - e * g}},
        {{c * h - b * i, a * i - c * g, b * g - a * h}},
        {{b * f - c * e, c * d - a * f, a * e - b * d}},
    }};
    const float determinant = a * cofactors[0][0] +
                              b * cofactors[0][1] +
                              c * cofactors[0][2];
    constants.normalAndMaterial.fill(0.0f);
    constants.normalAndMaterial[3] = 0.0f;
    constants.normalAndMaterial[7] = 0.5f;
    constants.normalAndMaterial[11] = 1.0f;
    if (!std::isfinite(determinant) || std::abs(determinant) < 1.0e-8f) {
        constants.normalAndMaterial[0] = 1.0f;
        constants.normalAndMaterial[5] = 1.0f;
        constants.normalAndMaterial[10] = 1.0f;
        return;
    }
    const float inverseDeterminant = 1.0f / determinant;
    for (std::size_t column = 0; column < 3; ++column) {
        for (std::size_t row = 0; row < 3; ++row) {
            constants.normalAndMaterial[column * 4 + row] =
                cofactors[row][column] * inverseDeterminant;
        }
    }
}

float SafeUnit(float value, float fallback = 1.0f) noexcept {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : fallback;
}

float SafeNonNegative(float value, float fallback = 0.0f) noexcept {
    return std::isfinite(value) ? std::max(value, 0.0f) : fallback;
}

std::array<float, 4> ToFloat4(const Vector3& vector, float w = 0.0f) noexcept {
    return {std::isfinite(vector.x) ? vector.x : 0.0f,
            std::isfinite(vector.y) ? vector.y : 0.0f,
            std::isfinite(vector.z) ? vector.z : 0.0f,
            w};
}

Matrix4 DirectionalShadowMatrix(const Vector3& rayDirection) noexcept {
    Vector3 forward = rayDirection.Normalized();
    if (forward.LengthSquared() < 0.5f) {
        forward = {0.35f, -1.0f, 0.25f};
        forward = forward.Normalized();
    }
    const Vector3 eye = -forward * 8.0f;
    Vector3 up{0.0f, 1.0f, 0.0f};
    if (std::abs(forward.Dot(up)) > 0.96f) {
        up = {0.0f, 0.0f, 1.0f};
    }
    const Vector3 right = forward.Cross(up).Normalized();
    const Vector3 correctedUp = right.Cross(forward).Normalized();
    Matrix4 view = Matrix4::Identity();
    view(0, 0) = right.x; view(0, 1) = right.y; view(0, 2) = right.z;
    view(1, 0) = correctedUp.x; view(1, 1) = correctedUp.y; view(1, 2) = correctedUp.z;
    view(2, 0) = -forward.x; view(2, 1) = -forward.y; view(2, 2) = -forward.z;
    view(0, 3) = -right.Dot(eye);
    view(1, 3) = -correctedUp.Dot(eye);
    view(2, 3) = forward.Dot(eye);

    constexpr float halfExtent = 5.0f;
    constexpr float nearPlane = 0.1f;
    constexpr float farPlane = 20.0f;
    Matrix4 projection = Matrix4::Identity();
    projection(0, 0) = 1.0f / halfExtent;
    projection(1, 1) = -1.0f / halfExtent;
    projection(2, 2) = 1.0f / (nearPlane - farPlane);
    projection(2, 3) = nearPlane / (nearPlane - farPlane);
    return projection * view;
}

TexturePtr MakeSolidTexture(const std::array<std::uint8_t, 4>& color,
                            TextureColorSpace colorSpace) {
    return std::make_shared<Texture2D>(1, 1,
        std::vector<std::uint8_t>(color.begin(), color.end()), colorSpace);
}

bool FindMemoryType(VkPhysicalDevice physicalDevice,
                    std::uint32_t typeBits,
                    VkMemoryPropertyFlags required,
                    VkMemoryPropertyFlags preferred,
                    std::uint32_t& memoryTypeIndex,
                    VkMemoryPropertyFlags& selectedProperties) {
    VkPhysicalDeviceMemoryProperties memoryProperties{};
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memoryProperties);

    std::uint32_t fallbackIndex = UINT32_MAX;
    VkMemoryPropertyFlags fallbackProperties = 0;
    for (std::uint32_t index = 0; index < memoryProperties.memoryTypeCount; ++index) {
        if ((typeBits & (1u << index)) == 0) {
            continue;
        }
        const VkMemoryPropertyFlags properties = memoryProperties.memoryTypes[index].propertyFlags;
        if ((properties & required) != required) {
            continue;
        }
        if ((properties & preferred) == preferred) {
            memoryTypeIndex = index;
            selectedProperties = properties;
            return true;
        }
        fallbackIndex = index;
        fallbackProperties = properties;
    }
    if (fallbackIndex == UINT32_MAX) {
        return false;
    }
    memoryTypeIndex = fallbackIndex;
    selectedProperties = fallbackProperties;
    return true;
}

struct alignas(16) ParticleBillboardPushConstants final {
    Matrix4 viewProjection{};
    std::array<float, 4> cameraRight{};
    std::array<float, 4> cameraUp{};
    std::array<float, 4> timeSeconds{};
};
static_assert(sizeof(ParticleBillboardPushConstants) == 112);
static_assert(sizeof(EnginePreview::EngineCore::VFX::ParticleSimulationParams) == 48);

struct OverlayPushConstants {
    std::uint32_t mode = 0;
    std::uint32_t textScale = 1;
    std::uint32_t lineCount = kOverlayLines;
    std::uint32_t charactersPerLine = kOverlayCharactersPerLine;
    std::uint32_t originX = kOverlayTextMargin;
    std::uint32_t originY = kOverlayTextMargin;
    std::array<std::uint32_t, (kOverlayCharacterCount + 3u) / 4u> packedText{};
};
static_assert(sizeof(OverlayPushConstants) <= 128, "Vulkan guarantees at least 128 push-constant bytes.");

OverlayPushConstants MakeOverlayPushConstants(std::string_view text,
                                             std::uint32_t scale,
                                             std::uint32_t originX,
                                             std::uint32_t originY) {
    OverlayPushConstants constants{};
    constants.mode = 1;
    constants.textScale = scale;
    constants.originX = originX;
    constants.originY = originY;

    std::array<std::uint8_t, kOverlayCharacterCount> characters{};
    characters.fill(static_cast<std::uint8_t>(' '));
    std::uint32_t line = 0;
    std::uint32_t column = 0;
    for (const char value : text) {
        if (value == '\r') {
            continue;
        }
        if (value == '\n') {
            if (line + 1 >= kOverlayLines) {
                break;
            }
            ++line;
            column = 0;
            continue;
        }
        if (column < kOverlayCharactersPerLine) {
            characters[line * kOverlayCharactersPerLine + column] =
                static_cast<std::uint8_t>(std::toupper(static_cast<unsigned char>(value)));
            ++column;
        }
    }
    constants.lineCount = line + 1u;

    for (std::uint32_t index = 0; index < kOverlayCharacterCount; ++index) {
        constants.packedText[index / 4] |=
            static_cast<std::uint32_t>(characters[index]) << ((index % 4) * 8);
    }
    return constants;
}

bool HasInstanceExtension(const std::vector<VkExtensionProperties>& extensions, const char* name) {
    return std::any_of(extensions.begin(), extensions.end(), [name](const VkExtensionProperties& extension) {
        return std::strcmp(extension.extensionName, name) == 0;
    });
}

std::string VkResultName(VkResult result) {
    switch (result) {
        case VK_SUCCESS: return "VK_SUCCESS";
        case VK_NOT_READY: return "VK_NOT_READY";
        case VK_TIMEOUT: return "VK_TIMEOUT";
        case VK_EVENT_SET: return "VK_EVENT_SET";
        case VK_EVENT_RESET: return "VK_EVENT_RESET";
        case VK_INCOMPLETE: return "VK_INCOMPLETE";
        case VK_ERROR_OUT_OF_HOST_MEMORY: return "VK_ERROR_OUT_OF_HOST_MEMORY";
        case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
        case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
        case VK_ERROR_DEVICE_LOST: return "VK_ERROR_DEVICE_LOST";
        case VK_ERROR_MEMORY_MAP_FAILED: return "VK_ERROR_MEMORY_MAP_FAILED";
        case VK_ERROR_LAYER_NOT_PRESENT: return "VK_ERROR_LAYER_NOT_PRESENT";
        case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
        case VK_ERROR_FEATURE_NOT_PRESENT: return "VK_ERROR_FEATURE_NOT_PRESENT";
        case VK_ERROR_INCOMPATIBLE_DRIVER: return "VK_ERROR_INCOMPATIBLE_DRIVER";
        case VK_ERROR_TOO_MANY_OBJECTS: return "VK_ERROR_TOO_MANY_OBJECTS";
        case VK_ERROR_FORMAT_NOT_SUPPORTED: return "VK_ERROR_FORMAT_NOT_SUPPORTED";
        case VK_ERROR_SURFACE_LOST_KHR: return "VK_ERROR_SURFACE_LOST_KHR";
        case VK_ERROR_NATIVE_WINDOW_IN_USE_KHR: return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
        case VK_SUBOPTIMAL_KHR: return "VK_SUBOPTIMAL_KHR";
        case VK_ERROR_OUT_OF_DATE_KHR: return "VK_ERROR_OUT_OF_DATE_KHR";
        default: return "VK_RESULT_UNKNOWN";
    }
}

bool FindQueueFamilies(VkPhysicalDevice device,
                       VkSurfaceKHR surface,
                       std::uint32_t& graphicsFamily,
                       std::uint32_t& presentFamily) {
    std::uint32_t familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &familyCount, nullptr);
    if (familyCount == 0) {
        return false;
    }

    std::vector<VkQueueFamilyProperties> families(familyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &familyCount, families.data());

    graphicsFamily = UINT32_MAX;
    presentFamily = UINT32_MAX;
    std::uint32_t combinedFamily = UINT32_MAX;

    for (std::uint32_t index = 0; index < familyCount; ++index) {
        if (families[index].queueCount == 0) {
            continue;
        }

        const bool supportsGraphics = (families[index].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
        VkBool32 supportsPresent = VK_FALSE;
        if (vkGetPhysicalDeviceSurfaceSupportKHR(device, index, surface, &supportsPresent) != VK_SUCCESS) {
            continue;
        }

        if (supportsGraphics && graphicsFamily == UINT32_MAX) {
            graphicsFamily = index;
        }
        if (supportsPresent == VK_TRUE && presentFamily == UINT32_MAX) {
            presentFamily = index;
        }
        if (supportsGraphics && supportsPresent == VK_TRUE) {
            combinedFamily = index;
            break;
        }
    }

    if (combinedFamily != UINT32_MAX) {
        graphicsFamily = combinedFamily;
        presentFamily = combinedFamily;
    }
    return graphicsFamily != UINT32_MAX && presentFamily != UINT32_MAX;
}

VkSurfaceFormatKHR ChooseSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& formats) {
    for (const VkFormat preferred : {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM}) {
        const auto found = std::find_if(formats.begin(), formats.end(), [preferred](const VkSurfaceFormatKHR& format) {
            return format.format == preferred && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        });
        if (found != formats.end()) {
            return *found;
        }
    }

    VkSurfaceFormatKHR chosen = formats.front();
    if (chosen.format == VK_FORMAT_UNDEFINED) {
        chosen.format = VK_FORMAT_B8G8R8A8_UNORM;
    }
    return chosen;
}

VkCompositeAlphaFlagBitsKHR ChooseCompositeAlpha(VkCompositeAlphaFlagsKHR supported) {
    constexpr std::array<VkCompositeAlphaFlagBitsKHR, 4> candidates{
        VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
        VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
        VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
    };
    for (const VkCompositeAlphaFlagBitsKHR candidate : candidates) {
        if ((supported & candidate) != 0) {
            return candidate;
        }
    }
    return VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
}

}  // namespace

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

bool VulkanRenderer::CreateShadowResources(std::string& error) {
    constexpr std::array<VkFormat, 3> candidates{
        VK_FORMAT_D32_SFLOAT,
        VK_FORMAT_D16_UNORM,
        VK_FORMAT_D24_UNORM_S8_UINT,
    };
    for (const VkFormat candidate : candidates) {
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(physicalDevice_, candidate, &properties);
        const VkFormatFeatureFlags required = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                              VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        if ((properties.optimalTilingFeatures & required) == required) {
            shadowMapFormat_ = candidate;
            break;
        }
    }
    if (shadowMapFormat_ == VK_FORMAT_UNDEFINED) {
        error = "The selected Vulkan device has no sampleable depth format for directional shadows.";
        return false;
    }

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = shadowMapFormat_;
    imageInfo.extent = {kShadowMapDimension, kShadowMapDimension, 1};
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkResult result = vkCreateImage(device_, &imageInfo, nullptr, &shadowMapImage_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateImage(directional shadow map)", error);
    }

    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(device_, shadowMapImage_, &requirements);
    std::uint32_t memoryTypeIndex = 0;
    VkMemoryPropertyFlags selectedProperties = 0;
    if (!FindMemoryType(physicalDevice_, requirements.memoryTypeBits, 0,
                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                        memoryTypeIndex, selectedProperties)) {
        error = "Vulkan exposes no compatible memory for the directional shadow map.";
        return false;
    }
    VkMemoryAllocateInfo allocationInfo{};
    allocationInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocationInfo.allocationSize = requirements.size;
    allocationInfo.memoryTypeIndex = memoryTypeIndex;
    result = vkAllocateMemory(device_, &allocationInfo, nullptr, &shadowMapMemory_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkAllocateMemory(directional shadow map)", error);
    }
    result = vkBindImageMemory(device_, shadowMapImage_, shadowMapMemory_, 0);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkBindImageMemory(directional shadow map)", error);
    }

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = shadowMapImage_;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = shadowMapFormat_;
    viewInfo.components = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
                           VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY};
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;
    result = vkCreateImageView(device_, &viewInfo, nullptr, &shadowMapView_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateImageView(directional shadow map)", error);
    }

    VkAttachmentDescription depthAttachment{};
    depthAttachment.format = shadowMapFormat_;
    depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    VkAttachmentReference depthReference{};
    depthReference.attachment = 0;
    depthReference.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.pDepthStencilAttachment = &depthReference;
    std::array<VkSubpassDependency, 2> dependencies{};
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                   VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependencies[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    dependencies[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[0].dependencyFlags = 0;
    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                   VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    dependencies[1].dependencyFlags = 0;
    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = 1;
    renderPassInfo.pAttachments = &depthAttachment;
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    renderPassInfo.dependencyCount = static_cast<std::uint32_t>(dependencies.size());
    renderPassInfo.pDependencies = dependencies.data();
    result = vkCreateRenderPass(device_, &renderPassInfo, nullptr, &shadowRenderPass_);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateRenderPass(directional shadow)", error);
    }

    VkFramebufferCreateInfo framebufferInfo{};
    framebufferInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebufferInfo.renderPass = shadowRenderPass_;
    framebufferInfo.attachmentCount = 1;
    framebufferInfo.pAttachments = &shadowMapView_;
    framebufferInfo.width = kShadowMapDimension;
    framebufferInfo.height = kShadowMapDimension;
    framebufferInfo.layers = 1;
    result = vkCreateFramebuffer(device_, &framebufferInfo, nullptr, &shadowMapFramebuffer_);
    return result == VK_SUCCESS || SetVulkanError(result, "vkCreateFramebuffer(directional shadow)", error);
}

bool VulkanRenderer::CreateShadowPipeline(std::string& error) {
    VkShaderModule vertexModule = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo shaderInfo{};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = sizeof(Vulkan::Shaders::kShadowVertex);
    shaderInfo.pCode = Vulkan::Shaders::kShadowVertex;
    VkResult result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &vertexModule);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateShaderModule(shadow vertex)", error);
    }

    VkPushConstantRange pushRange{};
    pushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    pushRange.offset = 0;
    pushRange.size = sizeof(Matrix4);
    VkPipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = 1;
    layoutInfo.pSetLayouts = &globalDescriptorSetLayout_;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &pushRange;
    result = vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &shadowPipelineLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, vertexModule, nullptr);
        return SetVulkanError(result, "vkCreatePipelineLayout(shadow)", error);
    }

    VkPipelineShaderStageCreateInfo stage{};
    stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stage.stage = VK_SHADER_STAGE_VERTEX_BIT;
    stage.module = vertexModule;
    stage.pName = "main";
    VkVertexInputBindingDescription vertexBinding{};
    vertexBinding.binding = 0;
    vertexBinding.stride = sizeof(Vertex);
    vertexBinding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    const VkVertexInputAttributeDescription positionAttribute{
        0, 0, VK_FORMAT_R32G32B32_SFLOAT,
        static_cast<std::uint32_t>(offsetof(Vertex, position)),
    };
    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &vertexBinding;
    vertexInput.vertexAttributeDescriptionCount = 1;
    vertexInput.pVertexAttributeDescriptions = &positionAttribute;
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
    rasterization.depthBiasEnable = VK_TRUE;
    rasterization.depthBiasConstantFactor = 1.0f;
    rasterization.depthBiasSlopeFactor = 2.0f;
    rasterization.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_TRUE;
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    depthStencil.minDepthBounds = 0.0f;
    depthStencil.maxDepthBounds = 1.0f;
    VkPipelineColorBlendStateCreateInfo colorBlend{};
    colorBlend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    const std::array<VkDynamicState, 3> dynamicStates{
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
        VK_DYNAMIC_STATE_DEPTH_BIAS,
    };
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = static_cast<std::uint32_t>(dynamicStates.size());
    dynamicState.pDynamicStates = dynamicStates.data();
    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = 1;
    pipelineInfo.pStages = &stage;
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterization;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlend;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = shadowPipelineLayout_;
    pipelineInfo.renderPass = shadowRenderPass_;
    pipelineInfo.subpass = 0;
    pipelineInfo.basePipelineIndex = -1;
    result = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo,
                                       nullptr, &shadowPipeline_);
    vkDestroyShaderModule(device_, vertexModule, nullptr);
    return result == VK_SUCCESS || SetVulkanError(result, "vkCreateGraphicsPipelines(shadow)", error);
}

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

bool VulkanRenderer::CreateRenderPass(std::string& error) {
    VkAttachmentDescription colorAttachment{};
    colorAttachment.format = swapchainFormat_;
    colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colorAttachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentDescription depthAttachment{};
    depthAttachment.format = depthFormat_;
    depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference colorReference{};
    colorReference.attachment = 0;
    colorReference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentReference depthReference{};
    depthReference.attachment = 1;
    depthReference.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorReference;
    subpass.pDepthStencilAttachment = &depthReference;

    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                              VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                              VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                              VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                              VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependency.srcAccessMask = 0;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                               VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                               VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    const std::array<VkAttachmentDescription, 2> attachments{colorAttachment, depthAttachment};
    VkRenderPassCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    createInfo.attachmentCount = static_cast<std::uint32_t>(attachments.size());
    createInfo.pAttachments = attachments.data();
    createInfo.subpassCount = 1;
    createInfo.pSubpasses = &subpass;
    createInfo.dependencyCount = 1;
    createInfo.pDependencies = &dependency;

    const VkResult result = vkCreateRenderPass(device_, &createInfo, nullptr, &renderPass_);
    return result == VK_SUCCESS || SetVulkanError(result, "vkCreateRenderPass", error);
}

bool VulkanRenderer::CreateGraphicsPipeline(std::string& error) {
    VkShaderModule vertexModule = VK_NULL_HANDLE;
    VkShaderModule fragmentModule = VK_NULL_HANDLE;

    VkShaderModuleCreateInfo shaderInfo{};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = sizeof(Vulkan::Shaders::kTriangleVertex);
    shaderInfo.pCode = Vulkan::Shaders::kTriangleVertex;
    VkResult result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &vertexModule);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateShaderModule(vertex)", error);
    }

    shaderInfo.codeSize = sizeof(Vulkan::Shaders::kTriangleFragment);
    shaderInfo.pCode = Vulkan::Shaders::kTriangleFragment;
    result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &fragmentModule);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, vertexModule, nullptr);
        return SetVulkanError(result, "vkCreateShaderModule(fragment)", error);
    }

    VkPushConstantRange pushConstantRange{};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pushConstantRange.offset = 0;
    pushConstantRange.size = static_cast<std::uint32_t>(sizeof(OverlayPushConstants));

    VkPipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &pushConstantRange;
    result = vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &pipelineLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, fragmentModule, nullptr);
        vkDestroyShaderModule(device_, vertexModule, nullptr);
        return SetVulkanError(result, "vkCreatePipelineLayout", error);
    }

    std::array<VkPipelineShaderStageCreateInfo, 2> shaderStages{};
    shaderStages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shaderStages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    shaderStages[0].module = vertexModule;
    shaderStages[0].pName = "main";
    shaderStages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shaderStages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    shaderStages[1].module = fragmentModule;
    shaderStages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    inputAssembly.primitiveRestartEnable = VK_FALSE;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterization{};
    rasterization.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterization.depthClampEnable = VK_FALSE;
    rasterization.rasterizerDiscardEnable = VK_FALSE;
    rasterization.polygonMode = VK_POLYGON_MODE_FILL;
    rasterization.cullMode = VK_CULL_MODE_NONE;
    rasterization.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterization.depthBiasEnable = VK_FALSE;
    rasterization.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = VK_FALSE;
    depthStencil.depthWriteEnable = VK_FALSE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_ALWAYS;
    depthStencil.minDepthBounds = 0.0f;
    depthStencil.maxDepthBounds = 1.0f;

    VkPipelineColorBlendAttachmentState colorBlendAttachment{};
    colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT |
                                          VK_COLOR_COMPONENT_G_BIT |
                                          VK_COLOR_COMPONENT_B_BIT |
                                          VK_COLOR_COMPONENT_A_BIT;
    colorBlendAttachment.blendEnable = VK_FALSE;

    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.logicOpEnable = VK_FALSE;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &colorBlendAttachment;

    const std::array<VkDynamicState, 2> dynamicStates{
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
    };
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = static_cast<std::uint32_t>(dynamicStates.size());
    dynamicState.pDynamicStates = dynamicStates.data();

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = static_cast<std::uint32_t>(shaderStages.size());
    pipelineInfo.pStages = shaderStages.data();
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterization;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = pipelineLayout_;
    pipelineInfo.renderPass = renderPass_;
    pipelineInfo.subpass = 0;
    pipelineInfo.basePipelineIndex = -1;

    result = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &graphicsPipeline_);
    vkDestroyShaderModule(device_, fragmentModule, nullptr);
    vkDestroyShaderModule(device_, vertexModule, nullptr);
    return result == VK_SUCCESS || SetVulkanError(result, "vkCreateGraphicsPipelines", error);
}

bool VulkanRenderer::CreateMeshPipeline(std::string& error) {
    VkShaderModule vertexModule = VK_NULL_HANDLE;
    VkShaderModule fragmentModule = VK_NULL_HANDLE;

    VkShaderModuleCreateInfo shaderInfo{};
    shaderInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shaderInfo.codeSize = sizeof(Vulkan::Shaders::kMeshVertex);
    shaderInfo.pCode = Vulkan::Shaders::kMeshVertex;
    VkResult result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &vertexModule);
    if (result != VK_SUCCESS) {
        return SetVulkanError(result, "vkCreateShaderModule(mesh vertex)", error);
    }

    shaderInfo.codeSize = sizeof(Vulkan::Shaders::kMeshFragment);
    shaderInfo.pCode = Vulkan::Shaders::kMeshFragment;
    result = vkCreateShaderModule(device_, &shaderInfo, nullptr, &fragmentModule);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, vertexModule, nullptr);
        return SetVulkanError(result, "vkCreateShaderModule(mesh fragment)", error);
    }

    VkPushConstantRange pushConstantRange{};
    pushConstantRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pushConstantRange.offset = 0;
    pushConstantRange.size = static_cast<std::uint32_t>(sizeof(MeshPushConstants));
    const std::array<VkDescriptorSetLayout, 2> descriptorSetLayouts{
        globalDescriptorSetLayout_, materialDescriptorSetLayout_,
    };
    VkPipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = static_cast<std::uint32_t>(descriptorSetLayouts.size());
    layoutInfo.pSetLayouts = descriptorSetLayouts.data();
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &pushConstantRange;
    result = vkCreatePipelineLayout(device_, &layoutInfo, nullptr, &meshPipelineLayout_);
    if (result != VK_SUCCESS) {
        vkDestroyShaderModule(device_, fragmentModule, nullptr);
        vkDestroyShaderModule(device_, vertexModule, nullptr);
        return SetVulkanError(result, "vkCreatePipelineLayout(mesh)", error);
    }

    std::array<VkPipelineShaderStageCreateInfo, 2> shaderStages{};
    shaderStages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shaderStages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    shaderStages[0].module = vertexModule;
    shaderStages[0].pName = "main";
    shaderStages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shaderStages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    shaderStages[1].module = fragmentModule;
    shaderStages[1].pName = "main";

    VkVertexInputBindingDescription vertexBinding{};
    vertexBinding.binding = 0;
    vertexBinding.stride = sizeof(Vertex);
    vertexBinding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
    const std::array<VkVertexInputAttributeDescription, 3> vertexAttributes{{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<std::uint32_t>(offsetof(Vertex, position))},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<std::uint32_t>(offsetof(Vertex, normal))},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, static_cast<std::uint32_t>(offsetof(Vertex, uv))},
    }};
    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount = 1;
    vertexInput.pVertexBindingDescriptions = &vertexBinding;
    vertexInput.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(vertexAttributes.size());
    vertexInput.pVertexAttributeDescriptions = vertexAttributes.data();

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
    depthStencil.depthWriteEnable = VK_TRUE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
    depthStencil.minDepthBounds = 0.0f;
    depthStencil.maxDepthBounds = 1.0f;

    VkPipelineColorBlendAttachmentState colorBlendAttachment{};
    colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT |
                                          VK_COLOR_COMPONENT_G_BIT |
                                          VK_COLOR_COMPONENT_B_BIT |
                                          VK_COLOR_COMPONENT_A_BIT;
    colorBlendAttachment.blendEnable = VK_TRUE;
    colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    colorBlendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    colorBlendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;

    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &colorBlendAttachment;

    const std::array<VkDynamicState, 2> dynamicStates{
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
    };
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = static_cast<std::uint32_t>(dynamicStates.size());
    dynamicState.pDynamicStates = dynamicStates.data();

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = static_cast<std::uint32_t>(shaderStages.size());
    pipelineInfo.pStages = shaderStages.data();
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterization;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = meshPipelineLayout_;
    pipelineInfo.renderPass = renderPass_;
    pipelineInfo.subpass = 0;
    pipelineInfo.basePipelineIndex = -1;

    result = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &meshPipeline_);
    vkDestroyShaderModule(device_, fragmentModule, nullptr);
    vkDestroyShaderModule(device_, vertexModule, nullptr);
    return result == VK_SUCCESS || SetVulkanError(result, "vkCreateGraphicsPipelines(mesh)", error);
}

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
    const std::uint32_t overlayScale = gameOverlay ? gameLayout.scale : overlayLayout.scale;
    const std::uint32_t overlayWidth = gameOverlay ? gameLayout.width
                                                   : overlayLayout.controlWidth;
    if (!overlayText.empty() && swapchainExtent_.width > kOverlayTextMargin &&
        swapchainExtent_.height > kOverlayTextMargin) {
        const OverlayPushConstants overlayConstants = MakeOverlayPushConstants(
            overlayText, overlayScale, kOverlayTextMargin, kOverlayTextMargin);
        vkCmdPushConstants(commandBuffer, pipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, static_cast<std::uint32_t>(sizeof(overlayConstants)), &overlayConstants);

        VkRect2D overlayScissor{};
        overlayScissor.offset = {static_cast<std::int32_t>(kOverlayTextMargin),
                                 static_cast<std::int32_t>(kOverlayTextMargin)};
        overlayScissor.extent.width = std::min(overlayWidth,
                                               swapchainExtent_.width - kOverlayTextMargin);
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
