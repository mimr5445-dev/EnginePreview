#pragma once

#include "Engine/Core/Math/Vector3.h"

namespace EnginePreview::EngineCore::Geometry {

// Backend-neutral flat material data. Vulkan or another renderer owns the
// shader and decides how to consume these values.
struct Material final {
    Math::Vector3 baseColor{1.0f, 1.0f, 1.0f};
    float opacity = 1.0f;

    constexpr Material() noexcept = default;
    constexpr explicit Material(const Math::Vector3& color, float alpha = 1.0f) noexcept
        : baseColor(color), opacity(alpha) {}
};

}  // namespace EnginePreview::EngineCore::Geometry
