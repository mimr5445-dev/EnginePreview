#include "Platform/Android/native/AndroidInternal.h"

namespace EnginePreview::Platform::Android {
ControlPanelHit HitControlPanel(const android_app* app, float x, float y) noexcept {
    if (app == nullptr || app->window == nullptr || !std::isfinite(x) || !std::isfinite(y)) {
        return {};
    }
    const std::int32_t width = ANativeWindow_getWidth(app->window);
    const std::int32_t height = ANativeWindow_getHeight(app->window);
    if (width <= 0 || height <= 0) {
        return {};
    }
    const auto layout = EnginePreview::Graphics::Vulkan::CalculatePreviewOverlayLayout(
        static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height));
    const float left = static_cast<float>(EnginePreview::Graphics::Vulkan::kOverlayTextMargin);
    const float right = left + static_cast<float>(layout.controlWidth);
    if (x < left || x >= right) {
        return {};
    }
    const float rowHeight = static_cast<float>(6u * layout.scale);
    const bool rightHalf = x >= left + static_cast<float>(layout.controlWidth) * 0.5f;
    if (y >= static_cast<float>(layout.cameraPanelY) &&
        y < static_cast<float>(layout.cameraPanelY + layout.cameraPanelHeight)) {
        return {ControlPanelKind::Camera,
                static_cast<std::uint32_t>((y - static_cast<float>(layout.cameraPanelY)) / rowHeight),
                rightHalf};
    }
    if (y >= static_cast<float>(layout.materialPanelY) &&
        y < static_cast<float>(layout.materialPanelY + layout.materialPanelHeight)) {
        return {ControlPanelKind::Material,
                static_cast<std::uint32_t>((y - static_cast<float>(layout.materialPanelY)) / rowHeight),
                rightHalf};
    }
    return {};
}

bool IsControlPanelPoint(const android_app* app, float x, float y) noexcept {
    return HitControlPanel(app, x, y).panel != ControlPanelKind::None;
}

bool HitDiagnosticsButton(const android_app* app, float x, float y) noexcept {
    if (app == nullptr || app->window == nullptr || !std::isfinite(x) || !std::isfinite(y)) {
        return false;
    }
    const std::int32_t width = ANativeWindow_getWidth(app->window);
    const std::int32_t height = ANativeWindow_getHeight(app->window);
    if (width <= 0 || height <= 0) {
        return false;
    }
    const auto button = EnginePreview::Graphics::Vulkan::CalculateDiagnosticsButtonLayout(
        static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height));
    return x >= static_cast<float>(button.x) &&
           x < static_cast<float>(button.x + button.width) &&
           y >= static_cast<float>(button.y) &&
           y < static_cast<float>(button.y + button.height);
}
bool HitHomeButton(const android_app* app, float x, float y) noexcept {
    if (app == nullptr || app->window == nullptr || !std::isfinite(x) || !std::isfinite(y)) {
        return false;
    }
    const std::int32_t width = ANativeWindow_getWidth(app->window);
    const std::int32_t height = ANativeWindow_getHeight(app->window);
    if (width <= 0 || height <= 0) {
        return false;
    }
    const auto button = EnginePreview::Graphics::Vulkan::CalculateHomeButtonLayout(
        static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height));
    return x >= static_cast<float>(button.x) &&
           x < static_cast<float>(button.x + button.width) &&
           y >= static_cast<float>(button.y) &&
           y < static_cast<float>(button.y + button.height);
}

void ResetGameTouch(ActivityState& state) noexcept {
    state.gameTouch = GameTouchState{};
    state.controlPanelPointerId = -1;
}

bool HitGameActionPanel(const android_app* app, float x, float y,
                        std::size_t& row, bool& rightHalf) noexcept {
    if (app == nullptr || app->window == nullptr ||
        !std::isfinite(x) || !std::isfinite(y)) {
        return false;
    }
    const std::int32_t width = ANativeWindow_getWidth(app->window);
    const std::int32_t height = ANativeWindow_getHeight(app->window);
    if (width <= 0 || height <= 0) {
        return false;
    }
    const auto layout = EnginePreview::Graphics::Vulkan::CalculateGameActionLayout(
        static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height));
    const float left = static_cast<float>(layout.x);
    const float right = left + static_cast<float>(layout.width);
    if (x < left || x >= right ||
        y < static_cast<float>(layout.y) ||
        y >= static_cast<float>(layout.y + layout.height)) {
        return false;
    }
    const std::size_t hitRow = static_cast<std::size_t>(
        (y - static_cast<float>(layout.y)) / static_cast<float>(layout.rowHeight));
    if (hitRow >= EnginePreview::Graphics::Vulkan::kGameActionRows) {
        return false;
    }
    row = hitRow;
    rightHalf = x >= left + static_cast<float>(layout.width) * 0.5f;
    return true;
}
std::int32_t OnGameInputEvent(android_app* app, const AInputEvent* event,
                              ActivityState& state, std::int32_t rawAction,
                              std::int32_t action,
                              std::size_t pointerCount) noexcept {
    if (app == nullptr || event == nullptr) {
        return 0;
    }
    auto& touch = state.gameTouch;
    const auto pointerIndexForId = [event, pointerCount](std::int32_t pointerId) {
        for (std::size_t index = 0; index < pointerCount; ++index) {
            if (AMotionEvent_getPointerId(event, index) == pointerId) {
                return index;
            }
        }
        return pointerCount;
    };
    const auto positionForIndex = [event](std::size_t index) {
        return EnginePreview::EngineCore::Math::Vector2{
            AMotionEvent_getX(event, index), AMotionEvent_getY(event, index)};
    };

    switch (action) {
        case AMOTION_EVENT_ACTION_DOWN: {
            ResetGameTouch(state);
            if (pointerCount == 0) {
                return 0;
            }
            const std::int32_t pointerId = AMotionEvent_getPointerId(event, 0);
            const auto position = positionForIndex(0);
            std::size_t row = 0;
            bool rightHalf = false;
            if (HitGameActionPanel(app, position.x, position.y, row, rightHalf)) {
                state.controlPanelPointerId = pointerId;
                return 1;
            }
            touch.primaryId = pointerId;
            touch.primaryPosition = position;
            touch.primaryStart = position;
            touch.lastMidpoint = position;
            touch.startElapsedSeconds = state.engine.Statistics().elapsedSeconds;
            return 1;
        }
        case AMOTION_EVENT_ACTION_POINTER_DOWN: {
            if (state.controlPanelPointerId >= 0) {
                return 1;
            }
            const std::size_t pointerIndex = static_cast<std::size_t>(
                (rawAction & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
            if (pointerIndex >= pointerCount) {
                return 0;
            }
            const std::int32_t pointerId = AMotionEvent_getPointerId(event, pointerIndex);
            const auto position = positionForIndex(pointerIndex);
            if (touch.primaryId < 0) {
                touch.primaryId = pointerId;
                touch.primaryPosition = position;
                touch.primaryStart = position;
                touch.lastMidpoint = position;
                touch.startElapsedSeconds = state.engine.Statistics().elapsedSeconds;
            } else if (touch.secondaryId < 0 && pointerId != touch.primaryId) {
                touch.secondaryId = pointerId;
                touch.secondaryPosition = position;
                touch.multiTouch = true;
                touch.moved = true;
                const auto delta = position - touch.primaryPosition;
                touch.previousPinchDistance = std::sqrt(
                    delta.x * delta.x + delta.y * delta.y);
                touch.lastMidpoint = (position + touch.primaryPosition) * 0.5f;
            }
            return 1;
        }
        case AMOTION_EVENT_ACTION_MOVE: {
            if (state.controlPanelPointerId >= 0) {
                return 1;
            }
            if (touch.primaryId >= 0) {
                const std::size_t index = pointerIndexForId(touch.primaryId);
                if (index < pointerCount) {
                    touch.primaryPosition = positionForIndex(index);
                }
            }
            if (touch.secondaryId >= 0) {
                const std::size_t index = pointerIndexForId(touch.secondaryId);
                if (index < pointerCount) {
                    touch.secondaryPosition = positionForIndex(index);
                }
            }
            const std::int32_t windowHeight = ANativeWindow_getHeight(app->window);
            if (touch.primaryId >= 0 && touch.secondaryId >= 0 && windowHeight > 0) {
                const auto midpoint = (touch.primaryPosition + touch.secondaryPosition) * 0.5f;
                const auto delta = touch.secondaryPosition - touch.primaryPosition;
                const float distance = std::sqrt(delta.x * delta.x + delta.y * delta.y);
                if (touch.previousPinchDistance > 1.0f && distance > 1.0f) {
                    state.warGame.ZoomCamera(touch.previousPinchDistance / distance);
                }
                state.warGame.PanCameraPixels(midpoint.x - touch.lastMidpoint.x,
                                              midpoint.y - touch.lastMidpoint.y,
                                              static_cast<std::uint32_t>(windowHeight));
                touch.previousPinchDistance = distance;
                touch.lastMidpoint = midpoint;
                touch.moved = true;
                touch.multiTouch = true;
            } else if (touch.primaryId >= 0 && windowHeight > 0) {
                const auto deltaFromStart = touch.primaryPosition - touch.primaryStart;
                if (deltaFromStart.x * deltaFromStart.x +
                        deltaFromStart.y * deltaFromStart.y >
                    144.0f) {
                    touch.moved = true;
                }
                if (touch.moved) {
                    state.warGame.PanCameraPixels(
                        touch.primaryPosition.x - touch.lastMidpoint.x,
                        touch.primaryPosition.y - touch.lastMidpoint.y,
                        static_cast<std::uint32_t>(windowHeight));
                }
                touch.lastMidpoint = touch.primaryPosition;
            }
            return 1;
        }
        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_POINTER_UP: {
            if (pointerCount == 0) {
                ResetGameTouch(state);
                return 0;
            }
            const std::size_t pointerIndex = action == AMOTION_EVENT_ACTION_POINTER_UP
                ? static_cast<std::size_t>(
                      (rawAction & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                      AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT)
                : 0;
            if (pointerIndex >= pointerCount) {
                return 0;
            }
            const std::int32_t liftedId = AMotionEvent_getPointerId(event, pointerIndex);
            const auto liftedPosition = positionForIndex(pointerIndex);
            if (state.controlPanelPointerId >= 0) {
                if (liftedId == state.controlPanelPointerId) {
                    std::size_t row = 0;
                    bool rightHalf = false;
                    if (HitGameActionPanel(app, liftedPosition.x, liftedPosition.y,
                                           row, rightHalf)) {
                        state.warGame.HandleAction(row, rightHalf);
                        SyncWarGameScene(state);
                    }
                    state.controlPanelPointerId = -1;
                }
                return 1;
            }
            if (liftedId == touch.secondaryId) {
                touch.secondaryId = -1;
                touch.previousPinchDistance = 0.0f;
                touch.multiTouch = true;
                return 1;
            }
            if (liftedId == touch.primaryId) {
                const bool tap = !touch.moved && !touch.multiTouch &&
                    state.engine.Statistics().elapsedSeconds - touch.startElapsedSeconds <= 0.60;
                if (tap) {
                    EnginePreview::EngineCore::Math::Vector3 ground{};
                    const std::int32_t width = ANativeWindow_getWidth(app->window);
                    const std::int32_t height = ANativeWindow_getHeight(app->window);
                    if (width > 0 && height > 0 &&
                        state.warGame.ScreenToGround(
                            liftedPosition.x, liftedPosition.y,
                            static_cast<std::uint32_t>(width),
                            static_cast<std::uint32_t>(height), ground)) {
                        state.warGame.HandleWorldTap(ground);
                    }
                }
                if (touch.secondaryId >= 0) {
                    touch.primaryId = touch.secondaryId;
                    touch.primaryPosition = touch.secondaryPosition;
                    touch.primaryStart = touch.secondaryPosition;
                    touch.lastMidpoint = touch.secondaryPosition;
                    touch.secondaryId = -1;
                    touch.moved = true;
                    touch.multiTouch = true;
                } else {
                    touch.primaryId = -1;
                    touch.moved = false;
                    touch.multiTouch = false;
                }
            }
            return 1;
        }
        case AMOTION_EVENT_ACTION_CANCEL:
            ResetGameTouch(state);
            return 1;
        default:
            return 0;
    }
}
std::int32_t OnInputEvent(android_app* app, AInputEvent* event) {
    auto* state = static_cast<ActivityState*>(app->userData);
    if (state == nullptr || event == nullptr) {
        return 0;
    }
    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY &&
        AKeyEvent_getKeyCode(event) == AKEYCODE_BACK &&
        AKeyEvent_getAction(event) == AKEY_EVENT_ACTION_UP) {
        if (state->activePreviewSceneIndex == kGamePreviewScene &&
            state->warGame.HandleBack()) {
            return 1;
        }
        state->homeRequested = true;
        return 1;
    }
    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION ||
        (AInputEvent_getSource(event) & AINPUT_SOURCE_CLASS_MASK) != AINPUT_SOURCE_CLASS_POINTER) {
        return 0;
    }

    const std::int32_t rawAction = AMotionEvent_getAction(event);
    const std::int32_t action = rawAction & AMOTION_EVENT_ACTION_MASK;
    const std::size_t pointerCount = AMotionEvent_getPointerCount(event);
    if (action == AMOTION_EVENT_ACTION_DOWN && pointerCount > 0) {
        const float x = AMotionEvent_getX(event, 0);
        const float y = AMotionEvent_getY(event, 0);
        if (HitHomeButton(app, x, y)) {
            state->homeRequested = true;
            return 1;
        }
        if (HitDiagnosticsButton(app, x, y)) {
            ToggleDiagnostics(*state);
            return 1;
        }
    }
    auto& input = state->engine.GetInput();

    const auto submitAt = [event, &input](std::size_t pointerIndex, TouchPhase phase) {
        if (pointerIndex >= AMotionEvent_getPointerCount(event)) {
            return false;
        }
        const TouchEvent touch{
            phase,
            AMotionEvent_getPointerId(event, pointerIndex),
            {AMotionEvent_getX(event, pointerIndex), AMotionEvent_getY(event, pointerIndex)},
        };
        return input.SubmitTouch(touch);
    };

    const auto pointerIndexForId = [event](std::int32_t pointerId) {
        for (std::size_t index = 0; index < AMotionEvent_getPointerCount(event); ++index) {
            if (AMotionEvent_getPointerId(event, index) == pointerId) {
                return index;
            }
        }
        return AMotionEvent_getPointerCount(event);
    };

    if (state->activePreviewSceneIndex == kGamePreviewScene) {
        return OnGameInputEvent(app, event, *state, rawAction, action, pointerCount);
    }

    switch (action) {
        case AMOTION_EVENT_ACTION_DOWN: {
            state->cameraTouchController.Reset();
            state->controlPanelPointerId = -1;
            state->vehicleTouchController.Reset();
            if (state->activePreviewSceneIndex == kVehiclePreviewScene) {
                UpdateVehicleTouchViewport(*state, app);
                state->vehicle.ClearInput();
            }
            if (pointerCount == 0) {
                return 0;
            }
            const std::int32_t pointerId = AMotionEvent_getPointerId(event, 0);
            const float x = AMotionEvent_getX(event, 0);
            const float y = AMotionEvent_getY(event, 0);
            if (state->activePreviewSceneIndex == kVehiclePreviewScene &&
                state->vehicleTouchController.PointerDown(pointerId, x, y)) {
                SyncVehicleTouchInput(*state);
                return 1;
            }
            if (IsControlPanelPoint(app, x, y)) {
                state->controlPanelPointerId = pointerId;
                return 1;
            }
            if (!submitAt(0, TouchPhase::Began)) {
                return 0;
            }
            if (state->previewScene != nullptr) {
                state->cameraTouchController.PointerDown(pointerId, {x, y});
            }
            return 1;
        }

        case AMOTION_EVENT_ACTION_POINTER_DOWN: {
            if (state->controlPanelPointerId >= 0) {
                return 1;
            }
            const std::size_t pointerIndex = static_cast<std::size_t>(
                (rawAction & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
            if (pointerIndex >= pointerCount) {
                return 0;
            }
            const std::int32_t pointerId = AMotionEvent_getPointerId(event, pointerIndex);
            const float x = AMotionEvent_getX(event, pointerIndex);
            const float y = AMotionEvent_getY(event, pointerIndex);
            if (state->activePreviewSceneIndex == kVehiclePreviewScene &&
                state->vehicleTouchController.PointerDown(pointerId, x, y)) {
                SyncVehicleTouchInput(*state);
                return 1;
            }
            if (state->previewScene != nullptr) {
                state->cameraTouchController.PointerDown(
                    AMotionEvent_getPointerId(event, pointerIndex),
                    {AMotionEvent_getX(event, pointerIndex), AMotionEvent_getY(event, pointerIndex)});
            }
            return 1;
        }

        case AMOTION_EVENT_ACTION_MOVE: {
            if (state->controlPanelPointerId >= 0) {
                return 1;
            }
            bool handled = false;
            bool vehiclePointerHandled = false;
            for (std::size_t index = 0; index < pointerCount; ++index) {
                const std::int32_t pointerId = AMotionEvent_getPointerId(event, index);
                const EnginePreview::EngineCore::Math::Vector2 position{
                    AMotionEvent_getX(event, index), AMotionEvent_getY(event, index)};
                if (state->activePreviewSceneIndex == kVehiclePreviewScene &&
                    state->vehicleTouchController.PointerMove(pointerId, position.x, position.y)) {
                    vehiclePointerHandled = true;
                    continue;
                }
                if (state->previewScene != nullptr) {
                    state->cameraTouchController.PointerMove(pointerId, position);
                }
                if (input.IsTouchDown() && pointerId == input.PrimaryTouch().pointerId) {
                    handled = input.SubmitTouch({TouchPhase::Moved, pointerId, position}) || handled;
                }
            }
            if (vehiclePointerHandled) {
                SyncVehicleTouchInput(*state);
            }
            return handled || vehiclePointerHandled ||
                   (state->cameraTouchController.IsActive() && pointerCount > 0) ? 1 : 0;
        }

        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_POINTER_UP: {
            if (pointerCount == 0) {
                state->controlPanelPointerId = -1;
                state->cameraTouchController.Reset();
                state->vehicleTouchController.Reset();
                state->vehicle.ClearInput();
                return 0;
            }
            const std::size_t pointerIndex = action == AMOTION_EVENT_ACTION_POINTER_UP
                ? static_cast<std::size_t>((rawAction & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                                           AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT)
                : 0;
            if (pointerIndex >= pointerCount) {
                return 0;
            }

            const std::int32_t liftedPointerId = AMotionEvent_getPointerId(event, pointerIndex);
            if (state->activePreviewSceneIndex == kVehiclePreviewScene &&
                state->vehicleTouchController.PointerUp(liftedPointerId)) {
                SyncVehicleTouchInput(*state);
                return 1;
            }
            if (state->controlPanelPointerId >= 0) {
                if (liftedPointerId == state->controlPanelPointerId) {
                    ApplyControlPanelTap(*state, app,
                                            AMotionEvent_getX(event, pointerIndex),
                                            AMotionEvent_getY(event, pointerIndex));
                    state->controlPanelPointerId = -1;
                }
                return 1;
            }
            if (state->previewScene != nullptr) {
                state->cameraTouchController.PointerUp(liftedPointerId);
            }
            if (input.IsTouchDown() && liftedPointerId == input.PrimaryTouch().pointerId) {
                submitAt(pointerIndex, TouchPhase::Ended);
                if (action == AMOTION_EVENT_ACTION_POINTER_UP && pointerCount > 1) {
                    std::size_t replacementIndex = state->cameraTouchController.IsActive()
                        ? pointerIndexForId(state->cameraTouchController.PrimaryPointerId())
                        : pointerCount;
                    if (replacementIndex >= pointerCount || replacementIndex == pointerIndex) {
                        replacementIndex = pointerIndex == 0 ? 1 : 0;
                    }
                    if (replacementIndex < pointerCount && replacementIndex != pointerIndex) {
                        submitAt(replacementIndex, TouchPhase::Began);
                    }
                }
            }
            return 1;
        }

        case AMOTION_EVENT_ACTION_CANCEL: {
            state->controlPanelPointerId = -1;
            state->cameraTouchController.Reset();
            state->vehicleTouchController.Reset();
            state->vehicle.ClearInput();
            if (!input.IsTouchDown()) {
                return 0;
            }
            const auto& touch = input.PrimaryTouch();
            return input.SubmitTouch({TouchPhase::Cancelled, touch.pointerId, touch.position}) ? 1 : 0;
        }

        default:
            return 0;
    }
}

}  // namespace EnginePreview::Platform::Android
