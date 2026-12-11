#pragma once

#include "Engine/Core/Math/Vector3.h"
#include "Engine/Geometry/Texture2D.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace EnginePreview::EngineCore::Lighting {

inline constexpr std::size_t kMaximumLightsPerType = 4;

struct DirectionalLight final {
    // Direction travelled by the light rays (the shader negates it to obtain L).
    Math::Vector3 direction{0.35f, -1.0f, 0.25f};
    Math::Vector3 color{1.0f, 0.91f, 0.78f};
    float intensity = 4.0f;
    bool castsShadows = true;
};

struct PointLight final {
    Math::Vector3 position{1.8f, 1.5f, 2.0f};
    Math::Vector3 color{0.38f, 0.62f, 1.0f};
    float intensity = 28.0f;
    float range = 8.0f;
};

struct SpotLight final {
    Math::Vector3 position{-2.0f, 2.5f, 2.0f};
    Math::Vector3 direction{0.35f, -0.65f, -0.65f};
    Math::Vector3 color{1.0f, 0.38f, 0.18f};
    float intensity = 12.0f;
    float range = 7.0f;
    float innerConeDegrees = 18.0f;
    float outerConeDegrees = 30.0f;
};

// Small, bounded scene-light collection suited to mobile fragment shaders.
// Four lights of each type keep loops and uniform storage predictable.
class SceneLighting final {
public:
    bool AddDirectionalLight(const DirectionalLight& light) noexcept;
    bool AddPointLight(const PointLight& light) noexcept;
    bool AddSpotLight(const SpotLight& light) noexcept;
    void ClearLights() noexcept;

    std::size_t DirectionalLightCount() const noexcept { return directionalCount_; }
    std::size_t PointLightCount() const noexcept { return pointCount_; }
    std::size_t SpotLightCount() const noexcept { return spotCount_; }

    DirectionalLight& DirectionalLightAt(std::size_t index) noexcept { return directional_[index]; }
    const DirectionalLight& DirectionalLightAt(std::size_t index) const noexcept { return directional_[index]; }
    PointLight& PointLightAt(std::size_t index) noexcept { return points_[index]; }
    const PointLight& PointLightAt(std::size_t index) const noexcept { return points_[index]; }
    SpotLight& SpotLightAt(std::size_t index) noexcept { return spots_[index]; }
    const SpotLight& SpotLightAt(std::size_t index) const noexcept { return spots_[index]; }

    Math::Vector3 ambientColor{0.31f, 0.38f, 0.52f};
    float ambientIntensity = 0.20f;
    Math::Vector3 environmentColor{0.58f, 0.70f, 0.92f};
    float environmentIntensity = 0.42f;
    float imageBasedLightingStrength = 0.72f;
    Geometry::TexturePtr environmentTexture{};  // Optional equirectangular lat-long map.

private:
    std::array<DirectionalLight, kMaximumLightsPerType> directional_{};
    std::array<PointLight, kMaximumLightsPerType> points_{};
    std::array<SpotLight, kMaximumLightsPerType> spots_{};
    std::size_t directionalCount_ = 0;
    std::size_t pointCount_ = 0;
    std::size_t spotCount_ = 0;
};

}  // namespace EnginePreview::EngineCore::Lighting
