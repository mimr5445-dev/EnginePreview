#pragma once

#include "Engine/Core/Math/Vector2.h"
#include "Engine/Scene/Camera.h"

#include <cstdint>

namespace EnginePreview::EngineCore::Scene {

// Smoothly maps one-finger look/orbit, two-finger pinch dolly/zoom, and
// two-finger translation to the selected camera. Sensitivity and movement speed
// are runtime-adjustable and the controller has no platform dependencies.
class CameraTouchController final {
public:
    void PointerDown(std::int32_t pointerId, const Math::Vector2& position) noexcept;
    void PointerMove(std::int32_t pointerId, const Math::Vector2& position) noexcept;
    void PointerUp(std::int32_t pointerId) noexcept;
    void Update(Camera& camera, double deltaSeconds) noexcept;
    void Reset() noexcept;

    CameraNavigationMode NavigationMode() const noexcept { return navigationMode_; }
    void SetNavigationMode(CameraNavigationMode mode) noexcept;
    void SetNavigationMode(CameraNavigationMode mode, Camera& camera) noexcept;

    float Sensitivity() const noexcept { return sensitivity_; }
    void SetSensitivity(float sensitivity) noexcept;
    void AdjustSensitivity(float delta) noexcept;

    float MovementSpeed() const noexcept { return movementSpeed_; }
    void SetMovementSpeed(float speed) noexcept;
    void AdjustMovementSpeed(float delta) noexcept;

    void RequestZoomStep(float direction) noexcept;

    bool IsActive() const noexcept { return primaryPointerId_ >= 0; }
    bool IsPinching() const noexcept { return secondaryPointerId_ >= 0; }
    std::int32_t PrimaryPointerId() const noexcept { return primaryPointerId_; }

private:
    void AccumulatePinchMotion(const Math::Vector2& oldPrimary,
                               const Math::Vector2& oldSecondary,
                               const Math::Vector2& newPrimary,
                               const Math::Vector2& newSecondary) noexcept;
    void ClearPendingMotion() noexcept;

    CameraNavigationMode navigationMode_ = CameraNavigationMode::Orbit;
    float sensitivity_ = 1.0f;
    float movementSpeed_ = 4.0f;
    std::int32_t primaryPointerId_ = -1;
    std::int32_t secondaryPointerId_ = -1;
    Math::Vector2 primaryPosition_{};
    Math::Vector2 secondaryPosition_{};
    float pendingYawRadians_ = 0.0f;
    float pendingPitchRadians_ = 0.0f;
    float pendingZoomPixels_ = 0.0f;
    Math::Vector2 pendingPanPixels_{};
};

}  // namespace EnginePreview::EngineCore::Scene
