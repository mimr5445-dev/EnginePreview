#pragma once

#include "Engine/Core/Math/Matrix4.h"
#include "Engine/Core/Math/Vector3.h"
#include "Engine/Geometry/Mesh.h"

#include <cstddef>

namespace EnginePreview::Graphics {

using EnginePreview::EngineCore::Math::Matrix4;
using EnginePreview::EngineCore::Math::Vector3;
using EnginePreview::EngineCore::Geometry::BoundingBox;

// How far outside the caster bounds the directional shadow frustum reaches.
// Shadow receivers (ground, track, floor) sit around the casters, so the box
// must be padded while remaining constant per scene to avoid shimmer.
inline constexpr float kShadowFrustumPadding = 2.0f;
// Half-extent used when a scene has no renderable geometry at all.
inline constexpr float kShadowFrustumMinimumHalfExtent = 6.0f;

// An axis-aligned box in light space: the orthographic shadow projection.
struct ShadowFrustum final {
    float halfExtentX = kShadowFrustumMinimumHalfExtent;
    float halfExtentY = kShadowFrustumMinimumHalfExtent;
    float nearPlane = 0.1f;
    float farPlane = 40.0f;
    // Distance from the light-space centre back to the orthographic eye. Chosen
    // so every caster corner lies comfortably inside [nearPlane, farPlane].
    float eyeDistance = 20.0f;
    Vector3 center{};
    bool valid = false;
};

// Builds a frustum that encloses the whole world-space bounds when viewed
// along the light direction. Called once per scene activation, not per frame,
// because the bounds grow as the vehicle drives but the frustum must stay put
// (otherwise shadows would swim). Snapping to a texel grid happens in
// VulkanRenderer::UpdateSceneUniforms.
ShadowFrustum ComputeShadowFrustum(const Vector3& lightDirection,
                                   const BoundingBox& bounds,
                                   std::size_t shadowMapDimension) noexcept;

// Light-space view-projection for the given frustum. Depth is written with the
// same [0, 1] convention as Camera::ProjectionMatrix. The frustum centre is
// snapped to whole shadow-map texels so edges do not shimmer when the light
// direction changes.
Matrix4 ShadowViewProjection(const Vector3& lightDirection,
                                   const ShadowFrustum& frustum,
                                   std::size_t shadowMapDimension) noexcept;

}  // namespace EnginePreview::Graphics
