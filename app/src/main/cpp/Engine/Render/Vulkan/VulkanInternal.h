#pragma once

#include "Engine/Render/Vulkan/VulkanRenderer.h"

#include "Core/Log.h"
#include "Engine/Lighting/SceneLighting.h"
#include "Engine/VFX/ParticleTexture.h"
#include "Engine/Render/Vulkan/OverlayLayout.h"
#include "Engine/Render/Vulkan/Shaders/MeshShaders.h"
#include "Engine/Render/Vulkan/Shaders/ParticleShaders.h"
#include "Engine/Render/Vulkan/Shaders/ShadowShaders.h"
#include "Engine/Render/Vulkan/Shaders/TriangleShaders.h"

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
#include <string_view>
#include <utility>
#include <vector>

namespace EnginePreview::Graphics {
namespace VulkanDetail {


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

inline void SetNormalMatrix(const Matrix4& worldMatrix, MeshPushConstants& constants) noexcept {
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

inline float SafeUnit(float value, float fallback = 1.0f) noexcept {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : fallback;
}

inline float SafeNonNegative(float value, float fallback = 0.0f) noexcept {
    return std::isfinite(value) ? std::max(value, 0.0f) : fallback;
}

inline std::array<float, 4> ToFloat4(const Vector3& vector, float w = 0.0f) noexcept {
    return {std::isfinite(vector.x) ? vector.x : 0.0f,
            std::isfinite(vector.y) ? vector.y : 0.0f,
            std::isfinite(vector.z) ? vector.z : 0.0f,
            w};
}

inline Matrix4 DirectionalShadowMatrix(const Vector3& rayDirection) noexcept {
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

inline TexturePtr MakeSolidTexture(const std::array<std::uint8_t, 4>& color,
                            TextureColorSpace colorSpace) {
    return std::make_shared<Texture2D>(1, 1,
        std::vector<std::uint8_t>(color.begin(), color.end()), colorSpace);
}

inline bool FindMemoryType(VkPhysicalDevice physicalDevice,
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

inline OverlayPushConstants MakeOverlayPushConstants(std::string_view text,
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

inline bool HasInstanceExtension(const std::vector<VkExtensionProperties>& extensions, const char* name) {
    return std::any_of(extensions.begin(), extensions.end(), [name](const VkExtensionProperties& extension) {
        return std::strcmp(extension.extensionName, name) == 0;
    });
}

inline std::string VkResultName(VkResult result) {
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

inline bool FindQueueFamilies(VkPhysicalDevice device,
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

inline VkSurfaceFormatKHR ChooseSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& formats) {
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

inline VkCompositeAlphaFlagBitsKHR ChooseCompositeAlpha(VkCompositeAlphaFlagsKHR supported) {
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


}  // namespace VulkanDetail
}  // namespace EnginePreview::Graphics
