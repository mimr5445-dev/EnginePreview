#include "Engine/Scene/Camera.h"

#include <algorithm>
#include <cmath>

namespace EnginePreview::EngineCore::Scene {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kMinimumOrbitDistance = 0.25f;
constexpr float kMaximumOrbitDistance = 100.0f;
constexpr float kMinimumPitch = -1.50f;
constexpr float kMaximumPitch = 1.50f;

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
    yawRadians_ = std::remainder(yawRadians_ + yawRadians, 2.0f * kPi);
    pitchRadians_ = std::clamp(pitchRadians_ + pitchRadians, kMinimumPitch, kMaximumPitch);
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

Math::Matrix4 Camera::ViewMatrix() const noexcept {
    const Math::Matrix4 inverseRotation = Math::Matrix4::Rotation(transform_.Rotation().Conjugate());
    return inverseRotation * Math::Matrix4::Translation(-transform_.Position());
}

Math::Matrix4 Camera::ProjectionMatrix() const noexcept {
    const float radians = verticalFieldOfViewDegrees_ * (kPi / 180.0f);
    const float focalLength = 1.0f / std::tan(radians * 0.5f);
    Math::Matrix4 projection;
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
    const Math::Quaternion yaw = Math::Quaternion::FromAxisAngle({0.0f, 1.0f, 0.0f}, yawRadians_);
    const Math::Quaternion pitch = Math::Quaternion::FromAxisAngle({1.0f, 0.0f, 0.0f}, pitchRadians_);
    const Math::Quaternion orientation = (yaw * pitch).Normalized();
    const Math::Vector3 forward = orientation.Rotate({0.0f, 0.0f, -1.0f});
    transform_.SetPosition(orbitTarget_ - forward * orbitDistance_);
    transform_.SetRotation(orientation);
}

}  // namespace EnginePreview::EngineCore::Scene
