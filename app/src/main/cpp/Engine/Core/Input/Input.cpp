#include "Engine/Core/Input/Input.h"

namespace EnginePreview::EngineCore::Input {

void Input::BeginFrame() noexcept {
    switch (primaryTouch_.phase) {
        case TouchPhase::Began:
        case TouchPhase::Moved:
            primaryTouch_.phase = primaryTouch_.isDown ? TouchPhase::Stationary : TouchPhase::None;
            break;
        case TouchPhase::Ended:
        case TouchPhase::Cancelled:
            primaryTouch_.phase = TouchPhase::None;
            primaryTouch_.pointerId = -1;
            break;
        case TouchPhase::None:
        case TouchPhase::Stationary:
            break;
    }
}

bool Input::SubmitTouch(const TouchEvent& event) noexcept {
    switch (event.phase) {
        case TouchPhase::Began:
            primaryTouch_.phase = TouchPhase::Began;
            primaryTouch_.pointerId = event.pointerId;
            primaryTouch_.position = event.position;
            primaryTouch_.isDown = true;
            return true;

        case TouchPhase::Moved:
            if (!primaryTouch_.isDown || event.pointerId != primaryTouch_.pointerId) {
                return false;
            }
            primaryTouch_.phase = TouchPhase::Moved;
            primaryTouch_.position = event.position;
            return true;

        case TouchPhase::Ended:
        case TouchPhase::Cancelled:
            if (!primaryTouch_.isDown || event.pointerId != primaryTouch_.pointerId) {
                return false;
            }
            primaryTouch_.phase = event.phase;
            primaryTouch_.position = event.position;
            primaryTouch_.isDown = false;
            return true;

        case TouchPhase::None:
        case TouchPhase::Stationary:
            return false;
    }
    return false;
}

void Input::Reset() noexcept {
    primaryTouch_ = {};
}

}  // namespace EnginePreview::EngineCore::Input
