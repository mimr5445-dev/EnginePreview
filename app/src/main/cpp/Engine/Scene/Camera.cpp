#include "Engine/Scene/Camera.h"

#include <algorithm>
#include <cmath>

namespace EnginePreview::EngineCore::Scene {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;
constexpr float kMinimumOrbitDistance = 0.25f;
constexpr float kMaximumOrbitDistance = 100.0f;
constexpr float kMinimumPitch = -1.50f;
constexpr float kMaximumPitch = 1.50f;
constexpr float kMinimumOrthographicHeight = 0.1f;
constexpr float kMaximumOrthographicHeight = 1000.0f;

bool IsFinite(const Math::Vector3& value) noexcept {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

}  // namespace

Camera::Camera() noexcept {
    UpdateOrbitTransform();
}

void Camera::SetAspectRatio(float aspectRatio) noexcept {
    if (std::isfinite(aspectRatio) && aspectRatio > 0.0f) {
        aspectRatio_ = aspectRatio;
    }
}

bool Camera::SetVerticalFieldOfViewDegrees(float degrees) noexcept {
    if (!std::isfinite(degrees) || degrees <= 1.0f || degrees >= 179.0f) {
        return false;
    }
    verticalFieldOfViewDegrees_ = degrees;
    return true;
}

bool Camera::SetOrthographicHeight(float height) noexcept {
    if (!std::isfinite(height) || height < kMinimumOrthographicHeight ||
        height > kMaximumOrthographicHeight) {
        return false;
    }
    orthographicHeight_ = height;
    return true;
}

bool Camera::SetClippingPlanes(float nearPlane, float farPlane) noexcept {
    if (!std::isfinite(nearPlane) || !std::isfinite(farPlane) ||
        nearPlane <= 0.0f || farPlane <= nearPlane) {
        return false;
    }
    nearPlane_ = nearPlane;
    farPlane_ = farPlane;
    return true;
}

void Camera::SetOrbitTarget(const Math::Vector3& target) noexcept {
    if (!IsFinite(target)) {
        return;
    }
    orbitTarget_ = target;
    UpdateOrbitTransform();
}

bool Camera::SetOrbitDistance(float distance) noexcept {
    if (!std::isfinite(distance) || distance < kMinimumOrbitDistance ||
        distance > kMaximumOrbitDistance) {
        return false;
    }
    orbitDistance_ = distance;
    UpdateOrbitTransform();
    return true;
}

void Camera::Orbit(float yawRadians, float pitchRadians) noexcept {
    if (!std::isfinite(yawRadians) || !std::isfinite(pitchRadians)) {
        return;
    }
    orbitYawRadians_ = std::remainder(orbitYawRadians_ + yawRadians, kTwoPi);
    orbitPitchRadians_ = std::clamp(orbitPitchRadians_ + pitchRadians,
                                    kMinimumPitch, kMaximumPitch);
    UpdateOrbitTransform();
}

void Camera::Zoom(float distanceDelta) noexcept {
    if (!std::isfinite(distanceDelta)) {
        return;
    }
    const float distance = std::clamp(orbitDistance_ + distanceDelta,
                                      kMinimumOrbitDistance, kMaximumOrbitDistance);
    SetOrbitDistance(distance);
}

void Camera::FocusOn(const Math::Vector3& target, float preferredDistance) noexcept {
    if (!IsFinite(target)) {
        return;
    }
    const Math::Vector3 toTarget = target - transform_.Position();
    const float currentDistance = toTarget.Length();
    Math::Vector3 direction = currentDistance > 1.0e-5f && std::isfinite(currentDistance)
        ? toTarget / currentDistance : Forward();
    if (!IsFinite(direction) || direction.LengthSquared() < 0.5f) {
        direction = {0.0f, 0.0f, -1.0f};
    }

    const float requestedDistance = std::isfinite(preferredDistance) && preferredDistance > 0.0f
        ? preferredDistance
        : (std::isfinite(currentDistance) && currentDistance > 1.0e-5f
               ? currentDistance : orbitDistance_);
    orbitDistance_ = std::clamp(requestedDistance,
                                kMinimumOrbitDistance, kMaximumOrbitDistance);
    orbitTarget_ = target;
    orbitYawRadians_ = std::atan2(-direction.x, -direction.z);
    orbitPitchRadians_ = std::clamp(std::asin(std::clamp(direction.y, -1.0f, 1.0f)),
                                    kMinimumPitch, kMaximumPitch);
    UpdateOrbitTransform();
}

void Camera::PanOrbit(const Math::Vector3& worldDelta) noexcept {
    if (!IsFinite(worldDelta)) {
        return;
    }
    orbitTarget_ += worldDelta;
    transform_.SetPosition(transform_.Position() + worldDelta);
}

Math::Vector3 Camera::Forward() const noexcept {
    return transform_.Rotation().Rotate({0.0f, 0.0f, -1.0f}).Normalized();
}

Math::Vector3 Camera::Right() const noexcept {
    return transform_.Rotation().Rotate({1.0f, 0.0f, 0.0f}).Normalized();
}

Math::Vector3 Camera::Up() const noexcept {
    return transform_.Rotation().Rotate({0.0f, 1.0f, 0.0f}).Normalized();
}

void Camera::RotateView(float yawRadians, float pitchRadians, bool worldUpYaw) noexcept {
    if (!std::isfinite(yawRadians) || !std::isfinite(pitchRadians)) {
        return;
    }
    const Math::Quaternion current = transform_.Rotation().Normalized();
    const Math::Vector3 currentForward = current.Rotate({0.0f, 0.0f, -1.0f}).Normalized();
    const float currentPitch = std::asin(std::clamp(currentForward.y, -1.0f, 1.0f));
    const float nextPitch = std::clamp(currentPitch + pitchRadians, kMinimumPitch, kMaximumPitch);
    const float appliedPitch = nextPitch - currentPitch;

    Math::Vector3 yawAxis = worldUpYaw
        ? Math::Vector3{0.0f, 1.0f, 0.0f}
        : current.Rotate({0.0f, 1.0f, 0.0f}).Normalized();
    if (yawAxis.LengthSquared() < 0.5f) {
        yawAxis = {0.0f, 1.0f, 0.0f};
    }
    const float boundedYaw = std::remainder(yawRadians, kTwoPi);
    const Math::Quaternion yawRotation =
        Math::Quaternion::FromAxisAngle(yawAxis, boundedYaw);
    const Math::Quaternion yawed = (yawRotation * current).Normalized();
    const Math::Vector3 right = yawed.Rotate({1.0f, 0.0f, 0.0f}).Normalized();
    const Math::Quaternion pitchRotation = Math::Quaternion::FromAxisAngle(right, appliedPitch);
    transform_.SetRotation((pitchRotation * yawed).Normalized());
}

void Camera::Translate(const Math::Vector3& worldDelta) noexcept {
    if (IsFinite(worldDelta)) {
        transform_.SetPosition(transform_.Position() + worldDelta);
    }
}

Camera::State Camera::CaptureState() const noexcept {
    return {
        transform_,
        projectionType_,
        aspectRatio_,
        verticalFieldOfViewDegrees_,
        orthographicHeight_,
        nearPlane_,
        farPlane_,
        orbitTarget_,
        orbitDistance_,
        orbitYawRadians_,
        orbitPitchRadians_,
    };
}

void Camera::RestoreState(const State& state) noexcept {
    transform_ = state.transform;
    projectionType_ = state.projectionType == ProjectionType::Orthographic
        ? ProjectionType::Orthographic : ProjectionType::Perspective;
    if (std::isfinite(state.aspectRatio) && state.aspectRatio > 0.0f) {
        aspectRatio_ = state.aspectRatio;
    }
    if (std::isfinite(state.verticalFieldOfViewDegrees) &&
        state.verticalFieldOfViewDegrees > 1.0f && state.verticalFieldOfViewDegrees < 179.0f) {
        verticalFieldOfViewDegrees_ = state.verticalFieldOfViewDegrees;
    }
    if (std::isfinite(state.orthographicHeight) &&
        state.orthographicHeight >= kMinimumOrthographicHeight &&
        state.orthographicHeight <= kMaximumOrthographicHeight) {
        orthographicHeight_ = state.orthographicHeight;
    }
    if (std::isfinite(state.nearPlane) && std::isfinite(state.farPlane) &&
        state.nearPlane > 0.0f && state.farPlane > state.nearPlane) {
        nearPlane_ = state.nearPlane;
        farPlane_ = state.farPlane;
    }
    if (IsFinite(state.orbitTarget)) {
        orbitTarget_ = state.orbitTarget;
    }
    if (std::isfinite(state.orbitDistance)) {
        orbitDistance_ = std::clamp(state.orbitDistance,
                                    kMinimumOrbitDistance, kMaximumOrbitDistance);
    }
    if (std::isfinite(state.orbitYawRadians)) {
        orbitYawRadians_ = std::remainder(state.orbitYawRadians, kTwoPi);
    }
    if (std::isfinite(state.orbitPitchRadians)) {
        orbitPitchRadians_ = std::clamp(state.orbitPitchRadians,
                                        kMinimumPitch, kMaximumPitch);
    }
}

Math::Matrix4 Camera::ViewMatrix() const noexcept {
    const Math::Matrix4 inverseRotation = Math::Matrix4::Rotation(transform_.Rotation().Conjugate());
    return inverseRotation * Math::Matrix4::Translation(-transform_.Position());
}

Math::Matrix4 Camera::ProjectionMatrix() const noexcept {
    Math::Matrix4 projection;
    if (projectionType_ == ProjectionType::Orthographic) {
        const float halfHeight = orthographicHeight_ * 0.5f;
        const float halfWidth = halfHeight * aspectRatio_;
        projection(0, 0) = 1.0f / halfWidth;
        projection(1, 1) = -1.0f / halfHeight;
        projection(2, 2) = 1.0f / (nearPlane_ - farPlane_);
        projection(2, 3) = nearPlane_ / (nearPlane_ - farPlane_);
        projection(3, 3) = 1.0f;
        return projection;
    }

    const float radians = verticalFieldOfViewDegrees_ * (kPi / 180.0f);
    const float focalLength = 1.0f / std::tan(radians * 0.5f);
    projection(0, 0) = focalLength / aspectRatio_;
    projection(1, 1) = -focalLength;
    projection(2, 2) = farPlane_ / (nearPlane_ - farPlane_);
    projection(2, 3) = (farPlane_ * nearPlane_) / (nearPlane_ - farPlane_);
    projection(3, 2) = -1.0f;
    return projection;
}

Math::Matrix4 Camera::ViewProjectionMatrix() const noexcept {
    return ProjectionMatrix() * ViewMatrix();
}

void Camera::UpdateOrbitTransform() noexcept {
    const Math::Quaternion yaw =
        Math::Quaternion::FromAxisAngle({0.0f, 1.0f, 0.0f}, orbitYawRadians_);
    const Math::Quaternion pitch =
        Math::Quaternion::FromAxisAngle({1.0f, 0.0f, 0.0f}, orbitPitchRadians_);
    const Math::Quaternion orientation = (yaw * pitch).Normalized();
    const Math::Vector3 forward = orientation.Rotate({0.0f, 0.0f, -1.0f});
    transform_.SetPosition(orbitTarget_ - forward * orbitDistance_);
    transform_.SetRotation(orientation);
}

}  // namespace EnginePreview::EngineCore::Scene
