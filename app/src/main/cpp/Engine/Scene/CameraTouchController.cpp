#include "Engine/Scene/CameraTouchController.h"

#include <algorithm>
#include <cmath>

namespace EnginePreview::EngineCore::Scene {
namespace {

constexpr float kRadiansPerPixel = 0.006f;
constexpr float kUiZoomStepPixels = 48.0f;
constexpr float kZoomUnitsPerPixel = 0.012f;
constexpr float kOrthographicZoomPerPixel = 0.003f;
constexpr float kFreeFlyZoomPerPixel = 0.0035f;
constexpr float kOrbitPanPerPixel = 0.002f;
constexpr float kFreeFlyPanPerPixel = 0.004f;
constexpr float kSmoothingRate = 18.0f;
constexpr float kMinimumSensitivity = 0.25f;
constexpr float kMaximumSensitivity = 3.0f;
constexpr float kMinimumMovementSpeed = 0.5f;
constexpr float kMaximumMovementSpeed = 20.0f;
constexpr float kDefaultSensitivity = 1.0f;
constexpr float kDefaultMovementSpeed = 4.0f;

bool IsFinite(const Math::Vector2& position) noexcept {
    return std::isfinite(position.x) && std::isfinite(position.y);
}

Math::Vector2 Midpoint(const Math::Vector2& first, const Math::Vector2& second) noexcept {
    return (first + second) * 0.5f;
}

float Distance(const Math::Vector2& first, const Math::Vector2& second) noexcept {
    return (second - first).Length();
}

float ConsumeSmoothFraction(float& pending, float fraction) noexcept {
    const float step = pending * fraction;
    pending -= step;
    return step;
}

Math::Vector3 FirstPersonForward(const Camera& camera) noexcept {
    const Math::Vector3 forward = camera.Forward();
    const Math::Vector3 horizontal{forward.x, 0.0f, forward.z};
    const Math::Vector3 normalized = horizontal.Normalized();
    return normalized.LengthSquared() > 0.5f ? normalized : Math::Vector3{0.0f, 0.0f, -1.0f};
}

}  // namespace

void CameraTouchController::PointerDown(std::int32_t pointerId,
                                        const Math::Vector2& position) noexcept {
    if (pointerId < 0 || !IsFinite(position)) {
        return;
    }
    if (primaryPointerId_ < 0) {
        primaryPointerId_ = pointerId;
        primaryPosition_ = position;
        return;
    }
    if (pointerId == primaryPointerId_ || secondaryPointerId_ >= 0) {
        return;
    }

    secondaryPointerId_ = pointerId;
    secondaryPosition_ = position;
}

void CameraTouchController::PointerMove(std::int32_t pointerId,
                                        const Math::Vector2& position) noexcept {
    if (!IsActive() || pointerId < 0 || !IsFinite(position)) {
        return;
    }
    if (pointerId == primaryPointerId_) {
        const Math::Vector2 oldPrimary = primaryPosition_;
        const Math::Vector2 oldSecondary = secondaryPosition_;
        primaryPosition_ = position;
        if (IsPinching()) {
            AccumulatePinchMotion(oldPrimary, oldSecondary, primaryPosition_, secondaryPosition_);
        } else {
            const Math::Vector2 delta = primaryPosition_ - oldPrimary;
            pendingYawRadians_ -= delta.x * kRadiansPerPixel;
            pendingPitchRadians_ -= delta.y * kRadiansPerPixel;
        }
        return;
    }
    if (pointerId == secondaryPointerId_) {
        const Math::Vector2 oldPrimary = primaryPosition_;
        const Math::Vector2 oldSecondary = secondaryPosition_;
        secondaryPosition_ = position;
        AccumulatePinchMotion(oldPrimary, oldSecondary, primaryPosition_, secondaryPosition_);
    }
}

void CameraTouchController::PointerUp(std::int32_t pointerId) noexcept {
    if (pointerId < 0) {
        return;
    }
    if (pointerId == secondaryPointerId_) {
        secondaryPointerId_ = -1;
        return;
    }
    if (pointerId != primaryPointerId_) {
        return;
    }
    if (secondaryPointerId_ >= 0) {
        primaryPointerId_ = secondaryPointerId_;
        primaryPosition_ = secondaryPosition_;
        secondaryPointerId_ = -1;
        return;
    }
    primaryPointerId_ = -1;
}

void CameraTouchController::Update(Camera& camera, double deltaSeconds) noexcept {
    if (!std::isfinite(deltaSeconds) || deltaSeconds <= 0.0) {
        return;
    }
    const float delta = std::clamp(static_cast<float>(deltaSeconds), 0.0f, 0.1f);
    const float smoothingFraction = 1.0f - std::exp(-kSmoothingRate * delta);
    const float yaw = ConsumeSmoothFraction(pendingYawRadians_, smoothingFraction) * sensitivity_;
    const float pitch = ConsumeSmoothFraction(pendingPitchRadians_, smoothingFraction) * sensitivity_;

    if (navigationMode_ == CameraNavigationMode::Orbit) {
        camera.Orbit(yaw, pitch);
    } else {
        camera.RotateView(yaw, pitch, navigationMode_ == CameraNavigationMode::FirstPerson);
    }

    const float zoomPixels = ConsumeSmoothFraction(pendingZoomPixels_, smoothingFraction) * sensitivity_;
    if (std::abs(zoomPixels) > 1.0e-5f) {
        if (camera.Projection() == ProjectionType::Orthographic) {
            const float exponent = std::clamp(-zoomPixels * kOrthographicZoomPerPixel, -1.5f, 1.5f);
            const float height = camera.OrthographicHeight() * std::exp(exponent);
            camera.SetOrthographicHeight(std::clamp(height, 0.1f, 1000.0f));
        } else if (navigationMode_ == CameraNavigationMode::Orbit) {
            camera.Zoom(-zoomPixels * kZoomUnitsPerPixel);
        } else {
            const Math::Vector3 forward = navigationMode_ == CameraNavigationMode::FirstPerson
                ? FirstPersonForward(camera) : camera.Forward();
            camera.Translate(forward * (zoomPixels * movementSpeed_ * kFreeFlyZoomPerPixel));
        }
    }

    const float panX = ConsumeSmoothFraction(pendingPanPixels_.x, smoothingFraction) * sensitivity_;
    const float panY = ConsumeSmoothFraction(pendingPanPixels_.y, smoothingFraction) * sensitivity_;
    if (std::abs(panX) > 1.0e-5f || std::abs(panY) > 1.0e-5f) {
        float worldUnitsPerPixel = 0.0f;
        if (navigationMode_ == CameraNavigationMode::Orbit) {
            worldUnitsPerPixel = (camera.Projection() == ProjectionType::Orthographic
                ? camera.OrthographicHeight() : camera.OrbitDistance()) * kOrbitPanPerPixel;
        } else {
            worldUnitsPerPixel = movementSpeed_ * kFreeFlyPanPerPixel;
        }
        const Math::Vector3 vertical = navigationMode_ == CameraNavigationMode::FirstPerson
            ? Math::Vector3{0.0f, 1.0f, 0.0f} : camera.Up();
        const Math::Vector3 worldDelta = camera.Right() * (-panX * worldUnitsPerPixel) +
                                         vertical * (panY * worldUnitsPerPixel);
        if (navigationMode_ == CameraNavigationMode::Orbit) {
            camera.PanOrbit(worldDelta);
        } else {
            camera.Translate(worldDelta);
        }
    }
}

void CameraTouchController::Reset() noexcept {
    primaryPointerId_ = -1;
    secondaryPointerId_ = -1;
    primaryPosition_ = {};
    secondaryPosition_ = {};
    ClearPendingMotion();
}

void CameraTouchController::SetNavigationMode(CameraNavigationMode mode) noexcept {
    switch (mode) {
        case CameraNavigationMode::Orbit:
        case CameraNavigationMode::FreeFly:
        case CameraNavigationMode::FirstPerson:
            navigationMode_ = mode;
            Reset();
            break;
    }
}

void CameraTouchController::SetNavigationMode(CameraNavigationMode mode, Camera& camera) noexcept {
    const CameraNavigationMode previousMode = navigationMode_;
    SetNavigationMode(mode);
    if (previousMode == CameraNavigationMode::Orbit || mode != CameraNavigationMode::Orbit) {
        return;
    }

    const float distance = camera.OrbitDistance();
    const Math::Vector3 target = camera.GetTransform().Position() + camera.Forward() * distance;
    camera.FocusOn(target, distance);
}

void CameraTouchController::SetSensitivity(float sensitivity) noexcept {
    if (std::isfinite(sensitivity)) {
        sensitivity_ = std::clamp(sensitivity, kMinimumSensitivity, kMaximumSensitivity);
    } else {
        sensitivity_ = kDefaultSensitivity;
    }
}

void CameraTouchController::AdjustSensitivity(float delta) noexcept {
    if (std::isfinite(delta)) {
        SetSensitivity(sensitivity_ + delta);
    }
}

void CameraTouchController::SetMovementSpeed(float speed) noexcept {
    if (std::isfinite(speed)) {
        movementSpeed_ = std::clamp(speed, kMinimumMovementSpeed, kMaximumMovementSpeed);
    } else {
        movementSpeed_ = kDefaultMovementSpeed;
    }
}

void CameraTouchController::AdjustMovementSpeed(float delta) noexcept {
    if (std::isfinite(delta)) {
        SetMovementSpeed(movementSpeed_ + delta);
    }
}

void CameraTouchController::RequestZoomStep(float direction) noexcept {
    if (std::isfinite(direction)) {
        pendingZoomPixels_ += std::clamp(direction, -1.0f, 1.0f) * kUiZoomStepPixels;
    }
}

void CameraTouchController::AccumulatePinchMotion(const Math::Vector2& oldPrimary,
                                                   const Math::Vector2& oldSecondary,
                                                   const Math::Vector2& newPrimary,
                                                   const Math::Vector2& newSecondary) noexcept {
    const Math::Vector2 midpointDelta = Midpoint(newPrimary, newSecondary) -
                                        Midpoint(oldPrimary, oldSecondary);
    const float distanceDelta = Distance(newPrimary, newSecondary) -
                                Distance(oldPrimary, oldSecondary);
    if (IsFinite(midpointDelta)) {
        pendingPanPixels_ += midpointDelta;
    }
    if (std::isfinite(distanceDelta)) {
        pendingZoomPixels_ += distanceDelta;
    }
}

void CameraTouchController::ClearPendingMotion() noexcept {
    pendingYawRadians_ = 0.0f;
    pendingPitchRadians_ = 0.0f;
    pendingZoomPixels_ = 0.0f;
    pendingPanPixels_ = {};
}

}  // namespace EnginePreview::EngineCore::Scene
