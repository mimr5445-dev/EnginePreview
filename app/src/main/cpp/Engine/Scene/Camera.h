#pragma once

#include "Engine/Core/Transform/Transform.h"

#include <cstdint>

namespace EnginePreview::EngineCore::Scene {

enum class ProjectionType : std::uint8_t {
    Perspective,
    Orthographic,
};

enum class CameraNavigationMode : std::uint8_t {
    Orbit,
    FreeFly,
    FirstPerson,
};

// Right-handed camera supporting perspective/orthographic Vulkan projections,
// zero-to-one clip depth, orbit framing, and free-look transforms.
class Camera final {
public:
    struct State final {
        Transform::Transform transform{};
        ProjectionType projectionType = ProjectionType::Perspective;
        float aspectRatio = 1.0f;
        float verticalFieldOfViewDegrees = 60.0f;
        float orthographicHeight = 10.0f;
        float nearPlane = 0.1f;
        float farPlane = 100.0f;
        Math::Vector3 orbitTarget{};
        float orbitDistance = 4.5f;
        float orbitYawRadians = 0.0f;
        float orbitPitchRadians = 0.0f;
    };

    Camera() noexcept;

    Transform::Transform& GetTransform() noexcept { return transform_; }
    const Transform::Transform& GetTransform() const noexcept { return transform_; }

    ProjectionType Projection() const noexcept { return projectionType_; }
    void SetProjection(ProjectionType projection) noexcept { projectionType_ = projection; }

    float AspectRatio() const noexcept { return aspectRatio_; }
    void SetAspectRatio(float aspectRatio) noexcept;

    float VerticalFieldOfViewDegrees() const noexcept { return verticalFieldOfViewDegrees_; }
    bool SetVerticalFieldOfViewDegrees(float degrees) noexcept;

    float OrthographicHeight() const noexcept { return orthographicHeight_; }
    bool SetOrthographicHeight(float height) noexcept;

    float NearPlane() const noexcept { return nearPlane_; }
    float FarPlane() const noexcept { return farPlane_; }
    bool SetClippingPlanes(float nearPlane, float farPlane) noexcept;

    const Math::Vector3& OrbitTarget() const noexcept { return orbitTarget_; }
    float OrbitDistance() const noexcept { return orbitDistance_; }
    void SetOrbitTarget(const Math::Vector3& target) noexcept;
    bool SetOrbitDistance(float distance) noexcept;
    void Orbit(float yawRadians, float pitchRadians) noexcept;
    void Zoom(float distanceDelta) noexcept;
    void FocusOn(const Math::Vector3& target, float preferredDistance = 0.0f) noexcept;
    void PanOrbit(const Math::Vector3& worldDelta) noexcept;

    Math::Vector3 Forward() const noexcept;
    Math::Vector3 Right() const noexcept;
    Math::Vector3 Up() const noexcept;
    void RotateView(float yawRadians, float pitchRadians, bool worldUpYaw) noexcept;
    void Translate(const Math::Vector3& worldDelta) noexcept;

    State CaptureState() const noexcept;
    void RestoreState(const State& state) noexcept;

    Math::Matrix4 ViewMatrix() const noexcept;
    Math::Matrix4 ProjectionMatrix() const noexcept;
    Math::Matrix4 ViewProjectionMatrix() const noexcept;

private:
    void UpdateOrbitTransform() noexcept;

    Transform::Transform transform_{};
    Math::Vector3 orbitTarget_{};
    float orbitDistance_ = 4.5f;
    float orbitYawRadians_ = 0.0f;
    float orbitPitchRadians_ = 0.0f;
    ProjectionType projectionType_ = ProjectionType::Perspective;
    float aspectRatio_ = 1.0f;
    float verticalFieldOfViewDegrees_ = 60.0f;
    float orthographicHeight_ = 10.0f;
    float nearPlane_ = 0.1f;
    float farPlane_ = 100.0f;
};

}  // namespace EnginePreview::EngineCore::Scene
