#include "Engine/Scene/CameraTouchController.h"

#include <cmath>

namespace EnginePreview::EngineCore::Scene {
namespace {

constexpr float kRadiansPerPixel = 0.006f;
constexpr float kWorldUnitsPerPixel = 0.012f;
constexpr float kMinimumPinchDistance = 0.001f;

bool IsFinite(const Math::Vector2& position) noexcept {
    return std::isfinite(position.x) && std::isfinite(position.y);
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
    previousPinchDistance_ = (secondaryPosition_ - primaryPosition_).Length();
}

void CameraTouchController::PointerMove(Camera& camera,
                                        std::int32_t pointerId,
                                        const Math::Vector2& position) noexcept {
    if (!IsActive() || pointerId < 0 || !IsFinite(position)) {
        return;
    }

    if (pointerId == primaryPointerId_) {
        const Math::Vector2 previousPosition = primaryPosition_;
        primaryPosition_ = position;
        if (!IsPinching()) {
            camera.Orbit((previousPosition.x - position.x) * kRadiansPerPixel,
                         (previousPosition.y - position.y) * kRadiansPerPixel);
            return;
        }
        UpdatePinch(camera);
        return;
    }
    if (pointerId == secondaryPointerId_) {
        secondaryPosition_ = position;
        UpdatePinch(camera);
    }
}

void CameraTouchController::PointerUp(std::int32_t pointerId) noexcept {
    if (pointerId < 0) {
        return;
    }
    if (pointerId == secondaryPointerId_) {
        secondaryPointerId_ = -1;
        previousPinchDistance_ = 0.0f;
        return;
    }
    if (pointerId != primaryPointerId_) {
        return;
    }
    if (secondaryPointerId_ >= 0) {
        primaryPointerId_ = secondaryPointerId_;
        primaryPosition_ = secondaryPosition_;
        secondaryPointerId_ = -1;
        previousPinchDistance_ = 0.0f;
        return;
    }
    Reset();
}

void CameraTouchController::Reset() noexcept {
    primaryPointerId_ = -1;
    secondaryPointerId_ = -1;
    primaryPosition_ = {};
    secondaryPosition_ = {};
    previousPinchDistance_ = 0.0f;
}

void CameraTouchController::UpdatePinch(Camera& camera) noexcept {
    const float nextDistance = (secondaryPosition_ - primaryPosition_).Length();
    if (!std::isfinite(nextDistance)) {
        return;
    }
    if (previousPinchDistance_ > kMinimumPinchDistance) {
        camera.Zoom((previousPinchDistance_ - nextDistance) * kWorldUnitsPerPixel);
    }
    previousPinchDistance_ = nextDistance;
}

}  // namespace EnginePreview::EngineCore::Scene
