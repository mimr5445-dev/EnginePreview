#include "Graphics/ShadowFrustum.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace EnginePreview::Graphics {
namespace {

using EnginePreview::EngineCore::Math::Matrix4;
using EnginePreview::EngineCore::Math::Vector3;

Vector3 SafeLightDirection(const Vector3& rayDirection) noexcept {
    Vector3 forward = rayDirection.Normalized();
    if (forward.LengthSquared() < 0.5f) {
        forward = Vector3{0.35f, -1.0f, 0.25f}.Normalized();
    }
    return forward;
}

// Builds the orthonormal light basis used by both the bounds projection and the
// final view matrix so the two always agree.
void LightBasis(const Vector3& forward, Vector3& right, Vector3& up) noexcept {
    Vector3 approximateUp{0.0f, 1.0f, 0.0f};
    if (std::abs(forward.Dot(approximateUp)) > 0.96f) {
        approximateUp = {0.0f, 0.0f, 1.0f};
    }
    right = forward.Cross(approximateUp).Normalized();
    up = right.Cross(forward).Normalized();
}

}  // namespace

ShadowFrustum ComputeShadowFrustum(const Vector3& lightDirection,
                                   const EnginePreview::EngineCore::Geometry::BoundingBox& bounds,
                                   std::size_t shadowMapDimension) noexcept {
    (void)shadowMapDimension;
    ShadowFrustum frustum{};
    const Vector3 forward = SafeLightDirection(lightDirection);
    Vector3 right{1.0f, 0.0f, 0.0f};
    Vector3 up{0.0f, 1.0f, 0.0f};
    LightBasis(forward, right, up);

    if (!bounds.valid) {
        return frustum;
    }

    // Project the eight corners of the bounds onto the light basis.
    float minX = std::numeric_limits<float>::max();
    float maxX = -std::numeric_limits<float>::max();
    float minY = std::numeric_limits<float>::max();
    float maxY = -std::numeric_limits<float>::max();
    float minZ = std::numeric_limits<float>::max();
    float maxZ = -std::numeric_limits<float>::max();
    for (int corner = 0; corner < 8; ++corner) {
        const Vector3 point{
            (corner & 1) != 0 ? bounds.maximum.x : bounds.minimum.x,
            (corner & 2) != 0 ? bounds.maximum.y : bounds.minimum.y,
            (corner & 4) != 0 ? bounds.maximum.z : bounds.minimum.z,
        };
        const float x = point.Dot(right);
        const float y = point.Dot(up);
        const float z = point.Dot(forward);
        minX = std::min(minX, x);
        maxX = std::max(maxX, x);
        minY = std::min(minY, y);
        maxY = std::max(maxY, y);
        minZ = std::min(minZ, z);
        maxZ = std::max(maxZ, z);
    }

    const bool finite = std::isfinite(minX) && std::isfinite(maxX) &&
                        std::isfinite(minY) && std::isfinite(maxY) &&
                        std::isfinite(minZ) && std::isfinite(maxZ);
    if (!finite) {
        return frustum;
    }

    const float centerX = (minX + maxX) * 0.5f;
    const float centerY = (minY + maxY) * 0.5f;
    const float centerZ = (minZ + maxZ) * 0.5f;
    frustum.halfExtentX = std::max((maxX - minX) * 0.5f + kShadowFrustumPadding,
                                   kShadowFrustumMinimumHalfExtent);
    frustum.halfExtentY = std::max((maxY - minY) * 0.5f + kShadowFrustumPadding,
                                   kShadowFrustumMinimumHalfExtent);
    frustum.center = right * centerX + up * centerY + forward * centerZ;
    // Depth range that still encloses every caster corner once the view matrix
    // has placed the eye behind the light-space centre. The light-space depth
    // extent of the box can exceed its X/Y extents for oblique directions, so
    // both the eye distance and the far plane account for it.
    const float depthExtent = std::max(maxZ - minZ, 0.0f);
    frustum.nearPlane = 0.1f;
    frustum.eyeDistance = depthExtent + frustum.halfExtentX + frustum.halfExtentY +
                          2.0f * kShadowFrustumPadding + 1.0f;
    frustum.farPlane = frustum.eyeDistance + depthExtent +
                       2.0f * kShadowFrustumPadding + 1.0f;
    if (!std::isfinite(frustum.nearPlane) || !std::isfinite(frustum.farPlane) ||
        frustum.farPlane <= frustum.nearPlane + 0.1f) {
        return frustum;
    }
    frustum.valid = true;
    return frustum;
}

Matrix4 ShadowViewProjection(const Vector3& lightDirection,
                             const ShadowFrustum& frustum,
                             std::size_t shadowMapDimension) noexcept {
    const Vector3 forward = SafeLightDirection(lightDirection);
    Vector3 right{1.0f, 0.0f, 0.0f};
    Vector3 up{0.0f, 1.0f, 0.0f};
    LightBasis(forward, right, up);

    if (!frustum.valid) {
        Matrix4 projection = Matrix4::Identity();
        constexpr float halfExtent = kShadowFrustumMinimumHalfExtent;
        projection(0, 0) = 1.0f / halfExtent;
        projection(1, 1) = -1.0f / halfExtent;
        projection(2, 2) = 1.0f / (0.1f - 40.0f);
        projection(2, 3) = 0.1f / (0.1f - 40.0f);
        return projection;
    }

    // Snap the frustum centre to whole shadow-map texels to stop edge shimmer
    // as the light-space projection drifts over the scene. Callers recompute
    // the frustum only when scene content changes; per-frame calls stay stable.
    const std::size_t shadowMapSize = std::max<std::size_t>(shadowMapDimension, 1u);
    const float texelWorldSize = (2.0f * frustum.halfExtentX) /
                                 static_cast<float>(shadowMapSize);
    const float centerX = std::round(frustum.center.Dot(right) / texelWorldSize) * texelWorldSize;
    const float centerY = std::round(frustum.center.Dot(up) / texelWorldSize) * texelWorldSize;
    const float centerZ = frustum.center.Dot(forward);
    // Pull the eye back far enough that every caster corner sits behind the
    // near plane even for corner-on light directions.
    const Vector3 eye = right * centerX + up * centerY +
                        forward * (centerZ - frustum.eyeDistance);

    Matrix4 view = Matrix4::Identity();
    view(0, 0) = right.x; view(0, 1) = right.y; view(0, 2) = right.z;
    view(1, 0) = up.x; view(1, 1) = up.y; view(1, 2) = up.z;
    view(2, 0) = -forward.x; view(2, 1) = -forward.y; view(2, 2) = -forward.z;
    view(0, 3) = -right.Dot(eye);
    view(1, 3) = -up.Dot(eye);
    view(2, 3) = forward.Dot(eye);

    Matrix4 projection = Matrix4::Identity();
    projection(0, 0) = 1.0f / frustum.halfExtentX;
    projection(1, 1) = -1.0f / frustum.halfExtentY;
    projection(2, 2) = 1.0f / (frustum.nearPlane - frustum.farPlane);
    projection(2, 3) = frustum.nearPlane / (frustum.nearPlane - frustum.farPlane);
    return projection * view;
}

}  // namespace EnginePreview::Graphics
