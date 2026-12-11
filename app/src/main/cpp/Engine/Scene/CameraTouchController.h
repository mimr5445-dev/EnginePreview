#pragma once

#include "Engine/Core/Math/Vector2.h"
#include "Engine/Scene/Camera.h"

#include <cstdint>

namespace EnginePreview::EngineCore::Scene {

// Converts one-finger drags to orbit rotation and two-finger pinches to zoom.
// The platform adapter forwards pointer events without allocating per frame.
class CameraTouchController final {
public:
    void PointerDown(std::int32_t pointerId, const Math::Vector2& position) noexcept;
    void PointerMove(Camera& camera,
                     std::int32_t pointerId,
                     const Math::Vector2& position) noexcept;
    void PointerUp(std::int32_t pointerId) noexcept;
    void Reset() noexcept;

    bool IsActive() const noexcept { return primaryPointerId_ >= 0; }
    bool IsPinching() const noexcept { return secondaryPointerId_ >= 0; }
    std::int32_t PrimaryPointerId() const noexcept { return primaryPointerId_; }

private:
    void UpdatePinch(Camera& camera) noexcept;

    std::int32_t primaryPointerId_ = -1;
    std::int32_t secondaryPointerId_ = -1;
    Math::Vector2 primaryPosition_{};
    Math::Vector2 secondaryPosition_{};
    float previousPinchDistance_ = 0.0f;
};

}  // namespace EnginePreview::EngineCore::Scene
