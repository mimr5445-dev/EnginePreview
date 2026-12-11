#include "Platform/Android/AndroidApp.h"

#include "Core/Log.h"
#include "Core/RenderSettings.h"
#include "Graphics/Vulkan/VulkanRenderer.h"
#include "Platform/Android/FallbackScreen.h"

#include <android_native_app_glue.h>
#include <android/looper.h>
#include <android/native_window.h>

#include <cstdint>
#include <string>

namespace EnginePreview::Platform::Android {
namespace {

struct ActivityState {
    Core::RenderSettings renderSettings{};
    Graphics::VulkanRenderer renderer{renderSettings};
    bool resumed = false;
    bool focused = false;
    bool fallbackDirty = true;
    bool swapchainRecreatePending = false;
    bool vulkanInitializationPending = false;
    std::string fallbackHeadline = "VULKAN UNAVAILABLE";
    std::string fallbackDetail = "CHECK DEVICE SUPPORT";
};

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
        EP_LOG_INFO("Vulkan initialization completed.");
        state.fallbackDirty = false;
        return;
    }

    HandleRendererFailure(state, "VULKAN INIT FAILED", error);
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
            state->swapchainRecreatePending = false;
            state->vulkanInitializationPending = false;
            state->fallbackDirty = false;
            break;

        case APP_CMD_RESUME:
            state->resumed = true;
            state->fallbackDirty = true;
            break;

        case APP_CMD_PAUSE:
        case APP_CMD_STOP:
            state->resumed = false;
            break;

        case APP_CMD_GAINED_FOCUS:
            state->focused = true;
            state->fallbackDirty = true;
            break;

        case APP_CMD_LOST_FOCUS:
            state->focused = false;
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
            break;

        default:
            break;
    }
}

}  // namespace

void RunAndroidApp(android_app* app) {
    if (app == nullptr) {
        return;
    }

    ActivityState state{};
    app->userData = &state;
    app->onAppCmd = OnAppCommand;
    EP_LOG_INFO("Engine Preview NativeActivity started.");

    while (app->destroyRequested == 0) {
        const bool drawable = IsForeground(app, state) && HasDrawableSurface(app);
        const int timeout = drawable && state.renderer.IsReady() ? 0 : -1;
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

        if (state.swapchainRecreatePending && state.renderer.IsReady()) {
            state.swapchainRecreatePending = false;
            std::string error;
            if (!state.renderer.RecreateSwapchain(error)) {
                HandleRendererFailure(state, "RENDERING ERROR", error);
            }
        }

        if (state.renderer.IsReady()) {
            std::string error;
            const Graphics::FrameResult frameResult = state.renderer.Draw(error);
            if (frameResult == Graphics::FrameResult::RecreateSwapchain) {
                state.swapchainRecreatePending = true;
            } else if (frameResult == Graphics::FrameResult::Error) {
                HandleRendererFailure(state, "RENDERING ERROR", error);
            }
        } else if (state.fallbackDirty && app->window != nullptr) {
            DrawFallbackScreen(app->window, state.fallbackHeadline.c_str(),
                               state.fallbackDetail.c_str(), state.renderSettings.background);
            state.fallbackDirty = false;
        }
    }

    state.renderer.Shutdown();
    app->userData = nullptr;
    app->onAppCmd = nullptr;
    EP_LOG_INFO("Engine Preview NativeActivity stopped.");
}

}  // namespace EnginePreview::Platform::Android
