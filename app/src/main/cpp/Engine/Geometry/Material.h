#pragma once

#include "Engine/Core/Math/Vector3.h"
#include "Engine/Geometry/Texture2D.h"

#include <memory>

namespace EnginePreview::EngineCore::Geometry {

// Backend-neutral metallic-roughness material. Texture references are shared
// immutable resources; the scalar/color fields remain editable at runtime.
struct Material final {
    Math::Vector3 baseColor{1.0f, 1.0f, 1.0f};
    float opacity = 1.0f;
    bool atmosphere = false;
    float metallic = 0.0f;
    float roughness = 0.5f;
    float occlusion = 1.0f;
    TexturePtr baseColorTexture{};
    TexturePtr normalTexture{};
    TexturePtr metallicRoughnessTexture{};
    TexturePtr occlusionTexture{};

    constexpr Material() noexcept = default;
    constexpr explicit Material(const Math::Vector3& color, float alpha = 1.0f) noexcept
        : baseColor(color), opacity(alpha) {}
};

using MaterialPtr = std::shared_ptr<Material>;

}  // namespace EnginePreview::EngineCore::Geometry
