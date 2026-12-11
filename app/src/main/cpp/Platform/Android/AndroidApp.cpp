#include "Platform/Android/AndroidApp.h"

#include "Core/Log.h"
#include "Core/RenderSettings.h"
#include "Engine/Core/Engine.h"
#include "Engine/Core/Logger/Logger.h"
#include "Graphics/Vulkan/VulkanRenderer.h"
#include "Platform/Android/FallbackScreen.h"

#include <android/input.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <android/looper.h>
#include <android/native_window.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>

namespace EnginePreview::Platform::Android {
namespace {

using EnginePreview::EngineCore::Engine;
using EnginePreview::EngineCore::EngineStatistics;
using EnginePreview::EngineCore::Input::TouchEvent;
using EnginePreview::EngineCore::Input::TouchPhase;
using EnginePreview::EngineCore::Logging::LogLevel;
using EnginePreview::EngineCore::Logging::Logger;

struct ActivityState {
    Engine engine{};
    Core::RenderSettings renderSettings{};
    Graphics::VulkanRenderer renderer{renderSettings};
    bool resumed = false;
    bool focused = false;
    bool fallbackDirty = true;
    bool swapchainRecreatePending = false;
    bool vulkanInitializationPending = false;
    std::chrono::steady_clock::time_point nextFallbackRefresh{};
    std::string fallbackHeadline = "VULKAN UNAVAILABLE";
    std::string fallbackDetail = "CHECK DEVICE SUPPORT";
};

int AndroidPriority(LogLevel level) noexcept {
    switch (level) {
        case LogLevel::Verbose: return ANDROID_LOG_VERBOSE;
        case LogLevel::Info: return ANDROID_LOG_INFO;
        case LogLevel::Warning: return ANDROID_LOG_WARN;
        case LogLevel::Error: return ANDROID_LOG_ERROR;
    }
    return ANDROID_LOG_INFO;
}

void AndroidLogSink(LogLevel level, std::string_view message, void*) noexcept {
    const std::size_t safeLength = std::min(
        message.size(), static_cast<std::size_t>(std::numeric_limits<int>::max()));
    const char* text = message.data() == nullptr ? "" : message.data();
    __android_log_print(AndroidPriority(level), "EnginePreview", "%.*s",
                        static_cast<int>(safeLength), text);
}

bool IsForeground(const android_app* app, const ActivityState& state) {
    return app != nullptr && app->window != nullptr && app->destroyRequested == 0 &&
           state.resumed && state.focused;
}

bool HasDrawableSurface(const android_app* app) {
    return app != nullptr && app->window != nullptr &&
           ANativeWindow_getWidth(app->window) > 0 && ANativeWindow_getHeight(app->window) > 0;
}

void SetFallback(ActivityState& state, const char* headline, const char* detail) {
    state.fallbackHeadline = headline;
    state.fallbackDetail = detail;
    state.fallbackDirty = true;
}

void HandleRendererFailure(ActivityState& state, const char* headline, const std::string& error) {
    EP_LOG_ERROR("Renderer error: %s", error.empty() ? "unspecified Vulkan failure" : error.c_str());
    state.renderer.Shutdown();
    state.swapchainRecreatePending = false;
    SetFallback(state, headline, "SEE LOGCAT FOR DETAILS");
}

void InitializeForWindow(android_app* app, ActivityState& state) {
    state.swapchainRecreatePending = false;
    state.renderer.Shutdown();
    state.fallbackDirty = true;

    if (!state.engine.IsInitialized()) {
        state.vulkanInitializationPending = false;
        SetFallback(state, "ENGINE INIT FAILED", "SEE LOGCAT FOR DETAILS");
        return;
    }
    if (app->window == nullptr) {
        state.vulkanInitializationPending = false;
        SetFallback(state, "WINDOW UNAVAILABLE", "WAITING FOR ANDROID SURFACE");
        return;
    }
    if (!HasDrawableSurface(app)) {
        state.vulkanInitializationPending = true;
        SetFallback(state, "WAITING FOR SURFACE", "RENDER SIZE NOT READY");
        return;
    }

    state.vulkanInitializationPending = false;
    std::string error;
    if (state.renderer.Initialize(app->window, error)) {
        state.engine.GetTime().ResetDelta();
        EP_LOG_INFO("Vulkan initialization completed; Engine Core is ready.");
        state.fallbackDirty = false;
        return;
    }

    HandleRendererFailure(state, "VULKAN INIT FAILED", error);
}

std::int32_t OnInputEvent(android_app* app, AInputEvent* event) {
    auto* state = static_cast<ActivityState*>(app->userData);
    if (state == nullptr || event == nullptr || AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION ||
        (AInputEvent_getSource(event) & AINPUT_SOURCE_CLASS_MASK) != AINPUT_SOURCE_CLASS_POINTER) {
        return 0;
    }

    const std::int32_t rawAction = AMotionEvent_getAction(event);
    const std::int32_t action = rawAction & AMOTION_EVENT_ACTION_MASK;
    const std::size_t pointerCount = AMotionEvent_getPointerCount(event);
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

    switch (action) {
        case AMOTION_EVENT_ACTION_DOWN:
            return pointerCount > 0 && submitAt(0, TouchPhase::Began) ? 1 : 0;

        case AMOTION_EVENT_ACTION_POINTER_DOWN: {
            if (input.IsTouchDown() || pointerCount == 0) {
                return input.IsTouchDown() ? 1 : 0;
            }
            const std::size_t pointerIndex = static_cast<std::size_t>(
                (rawAction & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
            return submitAt(pointerIndex, TouchPhase::Began) ? 1 : 0;
        }

        case AMOTION_EVENT_ACTION_MOVE: {
            if (!input.IsTouchDown()) {
                return 0;
            }
            for (std::size_t index = 0; index < pointerCount; ++index) {
                if (AMotionEvent_getPointerId(event, index) == input.PrimaryTouch().pointerId) {
                    return submitAt(index, TouchPhase::Moved) ? 1 : 0;
                }
            }
            return 0;
        }

        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_POINTER_UP: {
            if (!input.IsTouchDown() || pointerCount == 0) {
                return 0;
            }
            const std::size_t pointerIndex = action == AMOTION_EVENT_ACTION_POINTER_UP
                ? static_cast<std::size_t>((rawAction & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                                           AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT)
                : 0;
            if (pointerIndex >= pointerCount ||
                AMotionEvent_getPointerId(event, pointerIndex) != input.PrimaryTouch().pointerId) {
                return 0;
            }
            return submitAt(pointerIndex, TouchPhase::Ended) ? 1 : 0;
        }

        case AMOTION_EVENT_ACTION_CANCEL: {
            const auto& touch = input.PrimaryTouch();
            return input.SubmitTouch({TouchPhase::Cancelled, touch.pointerId, touch.position}) ? 1 : 0;
        }

        default:
            return 0;
    }
}

void OnAppCommand(android_app* app, std::int32_t command) {
    auto* state = static_cast<ActivityState*>(app->userData);
    if (state == nullptr) {
        return;
    }

    switch (command) {
        case APP_CMD_INIT_WINDOW:
            EP_LOG_INFO("NativeActivity window created.");
            InitializeForWindow(app, *state);
            break;

        case APP_CMD_TERM_WINDOW:
            EP_LOG_INFO("NativeActivity window is being destroyed.");
            state->renderer.Shutdown();
            state->engine.GetInput().Reset();
            state->swapchainRecreatePending = false;
            state->vulkanInitializationPending = false;
            state->fallbackDirty = false;
            if (state->engine.IsInitialized()) {
                state->engine.GetTime().ResetDelta();
            }
            break;

        case APP_CMD_START:
            state->engine.Start();
            break;

        case APP_CMD_RESUME:
            state->engine.Resume();
            state->resumed = true;
            state->fallbackDirty = true;
            break;

        case APP_CMD_PAUSE:
            state->engine.Pause();
            state->engine.GetInput().Reset();
            state->resumed = false;
            break;

        case APP_CMD_STOP:
            state->engine.Stop();
            state->resumed = false;
            break;

        case APP_CMD_GAINED_FOCUS:
            state->focused = true;
            state->fallbackDirty = true;
            break;

        case APP_CMD_LOST_FOCUS:
            state->focused = false;
            state->engine.GetInput().Reset();
            break;

        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONTENT_RECT_CHANGED:
        case APP_CMD_CONFIG_CHANGED:
            EP_LOG_INFO("Android surface geometry/configuration changed; scheduling swapchain recreation.");
            state->fallbackDirty = true;
            state->swapchainRecreatePending = state->renderer.IsReady();
            if (state->vulkanInitializationPending && HasDrawableSurface(app)) {
                InitializeForWindow(app, *state);
            }
            break;

        case APP_CMD_WINDOW_REDRAW_NEEDED:
            state->fallbackDirty = true;
            break;

        case APP_CMD_LOW_MEMORY:
            EP_LOG_WARN("Android reported low memory; Engine Preview currently holds no reclaimable assets.");
            break;

        case APP_CMD_DESTROY:
            state->renderer.Shutdown();
            state->engine.Shutdown();
            break;

        default:
            break;
    }
}

std::string_view BuildOverlayText(const EngineStatistics& statistics,
                                 bool isTouchDown,
                                 std::array<char, 96>& buffer) {
    const int framesPerSecond = std::clamp(static_cast<int>(statistics.framesPerSecond + 0.5), 0, 999);
    const double deltaMilliseconds = std::clamp(statistics.deltaSeconds * 1000.0, 0.0, 9999.9);
    const unsigned long long frameCount = static_cast<unsigned long long>(statistics.frameCount % 1'000'000u);
    const int length = std::snprintf(buffer.data(), buffer.size(),
                                     "ENGINE READY\nFPS %03d\nDT %05.1fMS\nFRAME %06llu\nTOUCH %s",
                                     framesPerSecond, deltaMilliseconds, frameCount,
                                     isTouchDown ? "DOWN" : "IDLE");
    if (length <= 0) {
        return {};
    }
    const std::size_t safeLength = std::min(static_cast<std::size_t>(length), buffer.size() - 1);
    return {buffer.data(), safeLength};
}

void RefreshFallbackStatistics(ActivityState& state) {
    if (!state.engine.IsInitialized()) {
        return;
    }
    const EngineStatistics& statistics = state.engine.Statistics();
    const int framesPerSecond = std::clamp(static_cast<int>(statistics.framesPerSecond + 0.5), 0, 999);
    const double deltaMilliseconds = std::clamp(statistics.deltaSeconds * 1000.0, 0.0, 9999.9);
    std::array<char, 48> detail{};
    std::snprintf(detail.data(), detail.size(), "FPS %03d DT %05.1fMS", framesPerSecond, deltaMilliseconds);
    state.fallbackDetail = detail.data();
}

}  // namespace

void RunAndroidApp(android_app* app) {
    if (app == nullptr) {
        return;
    }

    Logger::Global().SetSink(AndroidLogSink);
    ActivityState state{};
    app->userData = &state;
    app->onAppCmd = OnAppCommand;
    app->onInputEvent = OnInputEvent;
    EP_LOG_INFO("Engine Preview NativeActivity started.");

    if (!state.engine.Initialize()) {
        SetFallback(state, "ENGINE INIT FAILED", "SEE LOGCAT FOR DETAILS");
    }

    while (app->destroyRequested == 0) {
        state.engine.BeginFrame();
        const bool drawable = IsForeground(app, state) && HasDrawableSurface(app);
        const int timeout = drawable ? (state.renderer.IsReady() ? 0 : 250) : -1;
        int pollTimeout = timeout;
        int pollResult = ALOOPER_POLL_ERROR;
        do {
            int events = 0;
            android_poll_source* source = nullptr;
            pollResult = ALooper_pollOnce(pollTimeout, nullptr, &events,
                                          reinterpret_cast<void**>(&source));
            if (pollResult >= 0 && source != nullptr) {
                source->process(app, source);
            }
            if (app->destroyRequested != 0) {
                break;
            }
            pollTimeout = 0;
        } while (pollResult >= 0);

        if (app->destroyRequested != 0) {
            break;
        }

        if (!IsForeground(app, state) || !HasDrawableSurface(app)) {
            continue;
        }

        state.engine.Update();
        if (state.swapchainRecreatePending && state.renderer.IsReady()) {
            state.swapchainRecreatePending = false;
            std::string error;
            if (!state.renderer.RecreateSwapchain(error)) {
                HandleRendererFailure(state, "RENDERING ERROR", error);
            }
        }

        if (state.renderer.IsReady()) {
            std::array<char, 96> overlayBuffer{};
            const std::string_view overlay = BuildOverlayText(state.engine.Statistics(),
                                                               state.engine.GetInput().IsTouchDown(),
                                                               overlayBuffer);
            std::string error;
            const Graphics::FrameResult frameResult = state.renderer.Draw(overlay, error);
            if (frameResult == Graphics::FrameResult::RecreateSwapchain) {
                state.swapchainRecreatePending = true;
            } else if (frameResult == Graphics::FrameResult::Error) {
                HandleRendererFailure(state, "RENDERING ERROR", error);
            }
        } else {
            const auto now = std::chrono::steady_clock::now();
            if (state.fallbackDirty || now >= state.nextFallbackRefresh) {
                RefreshFallbackStatistics(state);
                DrawFallbackScreen(app->window, state.fallbackHeadline.c_str(),
                                   state.fallbackDetail.c_str(), state.renderSettings.background);
                state.fallbackDirty = false;
                state.nextFallbackRefresh = now + std::chrono::milliseconds(500);
            }
        }
    }

    state.renderer.Shutdown();
    state.engine.Shutdown();
    app->userData = nullptr;
    app->onAppCmd = nullptr;
    app->onInputEvent = nullptr;
    EP_LOG_INFO("Engine Preview NativeActivity stopped.");
    Logger::Global().SetSink(nullptr);
}

}  // namespace EnginePreview::Platform::Android
