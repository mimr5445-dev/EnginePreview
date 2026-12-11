#pragma once

#include "Engine/Core/Math/Vector2.h"

#include <cstdint>

namespace EnginePreview::EngineCore::Input {

enum class TouchPhase {
    None,
    Began,
    Moved,
    Stationary,
    Ended,
    Cancelled,
};

struct TouchEvent {
    TouchPhase phase = TouchPhase::None;
    std::int32_t pointerId = -1;
    Math::Vector2 position{};
};

struct TouchState {
    TouchPhase phase = TouchPhase::None;
    std::int32_t pointerId = -1;
    Math::Vector2 position{};
    bool isDown = false;
};

// Platform adapters translate their native events into this small touch API.
class Input final {
public:
    void BeginFrame() noexcept;
    bool SubmitTouch(const TouchEvent& event) noexcept;
    void Reset() noexcept;

    const TouchState& PrimaryTouch() const noexcept { return primaryTouch_; }
    bool IsTouchDown() const noexcept { return primaryTouch_.isDown; }
    bool WasTouchPressed() const noexcept { return primaryTouch_.phase == TouchPhase::Began; }
    bool WasTouchReleased() const noexcept { return primaryTouch_.phase == TouchPhase::Ended; }

private:
    TouchState primaryTouch_{};
};

}  // namespace EnginePreview::EngineCore::Input
