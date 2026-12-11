#pragma once

#include "Engine/Core/Transform/Transform.h"

namespace EnginePreview::EngineCore::Scene {

// Right-handed perspective camera targeting Vulkan's zero-to-one clip depth.
// Its transform is suitable for free-camera use; orbit helpers provide the
// small touch-controlled camera used by the Android preview.
class Camera final {
public:
    Camera() noexcept;

    Transform::Transform& GetTransform() noexcept { return transform_; }
    const Transform::Transform& GetTransform() const noexcept { return transform_; }

    float AspectRatio() const noexcept { return aspectRatio_; }
    void SetAspectRatio(float aspectRatio) noexcept;

    float VerticalFieldOfViewDegrees() const noexcept { return verticalFieldOfViewDegrees_; }
    bool SetVerticalFieldOfViewDegrees(float degrees) noexcept;

    float NearPlane() const noexcept { return nearPlane_; }
    float FarPlane() const noexcept { return farPlane_; }
    bool SetClippingPlanes(float nearPlane, float farPlane) noexcept;

    const Math::Vector3& OrbitTarget() const noexcept { return orbitTarget_; }
    float OrbitDistance() const noexcept { return orbitDistance_; }
    void SetOrbitTarget(const Math::Vector3& target) noexcept;
    bool SetOrbitDistance(float distance) noexcept;
    void Orbit(float yawRadians, float pitchRadians) noexcept;
    void Zoom(float distanceDelta) noexcept;

    Math::Matrix4 ViewMatrix() const noexcept;
    Math::Matrix4 ProjectionMatrix() const noexcept;
    Math::Matrix4 ViewProjectionMatrix() const noexcept;

private:
    void UpdateOrbitTransform() noexcept;

    Transform::Transform transform_{};
    Math::Vector3 orbitTarget_{};
    float orbitDistance_ = 4.5f;
    float yawRadians_ = 0.0f;
    float pitchRadians_ = 0.0f;
    float aspectRatio_ = 1.0f;
    float verticalFieldOfViewDegrees_ = 60.0f;
    float nearPlane_ = 0.1f;
    float farPlane_ = 100.0f;
};

}  // namespace EnginePreview::EngineCore::Scene
