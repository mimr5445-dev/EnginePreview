#include "Engine/Vehicle/VehicleTouchController.h"

#include <algorithm>
#include <cmath>

namespace EnginePreview::EngineCore::VehicleSystem {
namespace {

bool IsFinite(float value) noexcept {
    return std::isfinite(value);
}

bool IsValidRect(const VehicleTouchRect& rect) noexcept {
    return IsFinite(rect.left) && IsFinite(rect.top) && IsFinite(rect.right) &&
           IsFinite(rect.bottom) && rect.right > rect.left && rect.bottom > rect.top;
}

}  // namespace

bool VehicleTouchRect::Contains(float x, float y) const noexcept {
    return IsValidRect(*this) && IsFinite(x) && IsFinite(y) &&
           x >= left && x < right && y >= top && y < bottom;
}

VehicleTouchLayout VehicleTouchLayout::ForViewport(float width, float height) noexcept {
    return ForViewport(width, height, 0.0f);
}

VehicleTouchLayout VehicleTouchLayout::ForViewport(float width, float height,
                                                   float bottomInset) noexcept {
    VehicleTouchLayout layout{};
    if (!IsFinite(width) || !IsFinite(height) || width <= 0.0f || height <= 0.0f) {
        return layout;
    }
    const float inset = IsFinite(bottomInset) && bottomInset > 0.0f
        ? std::min(bottomInset, height * 0.2f) : 0.0f;
    const float usableHeight = height - inset;
    const float left = width * 0.55f;
    const float right = width * 0.975f;
    const float steeringTop = usableHeight * 0.62f;
    const float steeringBottom = usableHeight * 0.79f;
    const float pedalTop = usableHeight * 0.81f;
    const float pedalBottom = usableHeight * 0.975f;
    const float split = (left + right) * 0.5f;
    layout.steering = {left, steeringTop, right, steeringBottom};
    layout.brake = {left, pedalTop, split, pedalBottom};
    layout.throttle = {split, pedalTop, right, pedalBottom};
    return layout;
}

void VehicleTouchController::SetViewport(float width, float height) noexcept {
    if (!IsFinite(width) || !IsFinite(height) || width <= 0.0f || height <= 0.0f) {
        Reset();
        viewportWidth_ = 0.0f;
        viewportHeight_ = 0.0f;
        layout_ = {};
        return;
    }
    if (width == viewportWidth_ && height == viewportHeight_) {
        return;
    }
    Reset();
    viewportWidth_ = width;
    viewportHeight_ = height;
    layout_ = VehicleTouchLayout::ForViewport(width, height);
}

void VehicleTouchController::SetLayout(const VehicleTouchLayout& layout) noexcept {
    if (IsValidRect(layout.steering) && IsValidRect(layout.brake) && IsValidRect(layout.throttle)) {
        Reset();
        layout_ = layout;
    }
}

bool VehicleTouchController::PointerDown(std::int32_t pointerId, float x, float y) noexcept {
    if (pointerId < 0 || !IsFinite(x) || !IsFinite(y)) {
        return false;
    }
    for (Pointer& pointer : pointers_) {
        if (pointer.id == pointerId) {
            UpdatePointer(pointer, x, y);
            return true;
        }
    }
    const Control control = FindControl(x, y);
    if (control == Control::None) {
        return false;
    }
    for (const Pointer& pointer : pointers_) {
        if (pointer.control == control) {
            return false;
        }
    }
    for (Pointer& pointer : pointers_) {
        if (pointer.id < 0) {
            pointer.id = pointerId;
            pointer.control = control;
            UpdatePointer(pointer, x, y);
            return true;
        }
    }
    return false;
}

bool VehicleTouchController::PointerMove(std::int32_t pointerId, float x, float y) noexcept {
    if (pointerId < 0 || !IsFinite(x) || !IsFinite(y)) {
        return false;
    }
    for (Pointer& pointer : pointers_) {
        if (pointer.id == pointerId) {
            UpdatePointer(pointer, x, y);
            return true;
        }
    }
    return false;
}

bool VehicleTouchController::PointerUp(std::int32_t pointerId) noexcept {
    if (pointerId < 0) {
        return false;
    }
    for (Pointer& pointer : pointers_) {
        if (pointer.id == pointerId) {
            pointer = {};
            pointer.id = -1;
            return true;
        }
    }
    return false;
}

void VehicleTouchController::Reset() noexcept {
    for (Pointer& pointer : pointers_) {
        pointer = {};
        pointer.id = -1;
    }
}

VehicleInput VehicleTouchController::Input() const noexcept {
    VehicleInput input{};
    for (const Pointer& pointer : pointers_) {
        if (pointer.id < 0) {
            continue;
        }
        switch (pointer.control) {
            case Control::Steering:
                input.steering = pointer.value;
                break;
            case Control::Brake:
                input.brake = pointer.value;
                break;
            case Control::Throttle:
                input.throttle = pointer.value;
                break;
            case Control::None:
                break;
        }
    }
    return input;
}

bool VehicleTouchController::IsActive() const noexcept {
    for (const Pointer& pointer : pointers_) {
        if (pointer.id >= 0) {
            return true;
        }
    }
    return false;
}

bool VehicleTouchController::IsPointerActive(std::int32_t pointerId) const noexcept {
    for (const Pointer& pointer : pointers_) {
        if (pointer.id == pointerId) {
            return true;
        }
    }
    return false;
}

VehicleTouchController::Control VehicleTouchController::FindControl(float x, float y) const noexcept {
    if (layout_.steering.Contains(x, y)) {
        return Control::Steering;
    }
    if (layout_.brake.Contains(x, y)) {
        return Control::Brake;
    }
    if (layout_.throttle.Contains(x, y)) {
        return Control::Throttle;
    }
    return Control::None;
}

float VehicleTouchController::SteeringAt(float x) const noexcept {
    const float width = layout_.steering.right - layout_.steering.left;
    if (width <= 0.0f) {
        return 0.0f;
    }
    const float normalized = (x - layout_.steering.left) / width;
    return std::clamp(normalized * 2.0f - 1.0f, -1.0f, 1.0f);
}

void VehicleTouchController::UpdatePointer(Pointer& pointer, float x, float y) noexcept {
    switch (pointer.control) {
        case Control::Steering:
            pointer.value = layout_.steering.Contains(x, y) ? SteeringAt(x) : 0.0f;
            break;
        case Control::Brake:
            pointer.value = layout_.brake.Contains(x, y) ? 1.0f : 0.0f;
            break;
        case Control::Throttle:
            pointer.value = layout_.throttle.Contains(x, y) ? 1.0f : 0.0f;
            break;
        case Control::None:
            pointer.value = 0.0f;
            break;
    }
}

}  // namespace EnginePreview::EngineCore::VehicleSystem
