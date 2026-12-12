#include "Platform/Android/native/AndroidInternal.h"

namespace EnginePreview::Platform::Android {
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
    __android_log_print(AndroidPriority(level), "RM", "%.*s",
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
    ApplyVfxGpuSupport(state, false);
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
        ApplyVfxGpuSupport(state, state.renderer.SupportsGpuParticles());
        if (state.activePreviewSceneIndex == kVfxPreviewScene) {
            StartVfxScene(state);
        }
        EP_LOG_INFO("Vulkan initialization completed; Engine Core is ready%s.",
                    state.renderer.SupportsGpuParticles()
                        ? " with GPU particle simulation" : " with CPU particle simulation");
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
            state->engine.GetInput().Reset();
            state->cameraTouchController.Reset();
            state->vehicleTouchController.Reset();
            state->vehicle.ClearInput();
            state->controlPanelPointerId = -1;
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
            state->warGame.SetApplicationPaused(false);
            state->audio.SetEnabled(state->warGame.SoundEnabled());
            state->resumed = true;
            state->fallbackDirty = true;
            break;

        case APP_CMD_PAUSE:
            state->warGame.SetApplicationPaused(true);
            state->audio.SetEnabled(false);
            state->engine.Pause();
            state->engine.GetInput().Reset();
            state->cameraTouchController.Reset();
            state->vehicleTouchController.Reset();
            state->vehicle.ClearInput();
            state->controlPanelPointerId = -1;
            state->resumed = false;
            SaveAppSettings(*state);
            break;

        case APP_CMD_STOP:
            state->engine.Stop();
            state->resumed = false;
            SaveAppSettings(*state);
            break;

        case APP_CMD_GAINED_FOCUS:
            state->focused = true;
            state->warGame.SetApplicationPaused(false);
            state->audio.SetEnabled(state->warGame.SoundEnabled());
            state->fallbackDirty = true;
            break;

        case APP_CMD_LOST_FOCUS:
            state->focused = false;
            state->warGame.SetApplicationPaused(true);
            state->audio.SetEnabled(false);
            state->engine.GetInput().Reset();
            state->cameraTouchController.Reset();
            state->vehicleTouchController.Reset();
            state->vehicle.ClearInput();
            state->controlPanelPointerId = -1;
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
            EP_LOG_WARN("Android reported low memory; stopping transient VFX while bounded engine caches remain allocated.");
            if (state->activePreviewSceneIndex == kVfxPreviewScene) {
                StopVfxSceneEffects(*state);
            } else {
                state->vfx.StopAll(true);
            }
            break;

        case APP_CMD_DESTROY:
            state->renderer.Shutdown();
            state->engine.Shutdown();
            break;

        default:
            break;
    }
}
void RunAndroidApp(android_app* app) {
    if (app == nullptr) {
        return;
    }

    Logger::Global().SetSink(AndroidLogSink);
    ActivityState state{};
    app->userData = &state;
    app->onAppCmd = OnAppCommand;
    app->onInputEvent = OnInputEvent;
    EP_LOG_INFO("RM engine viewport started.");

    const char* const internalDataPath = app->activity != nullptr
        ? app->activity->internalDataPath : nullptr;
    LoadAppSettings(state, internalDataPath);
    const std::string launchSceneId = ReadLaunchSceneId(app);
    state.settings.lastScene = EnginePreview::EngineCore::App::FindScene(launchSceneId) != nullptr
        ? launchSceneId : state.settings.lastScene;
    if (EnginePreview::EngineCore::App::FindScene(state.settings.lastScene) == nullptr) {
        state.settings.lastScene = "material";
    }

    if (!state.engine.Initialize()) {
        SetFallback(state, "ENGINE INIT FAILED", "SEE LOGCAT FOR DETAILS");
    } else {
        const char* storagePath = app->activity != nullptr
            ? app->activity->externalDataPath : nullptr;
        if (storagePath == nullptr && app->activity != nullptr) {
            storagePath = app->activity->internalDataPath;
        }
        if (storagePath != nullptr) {
            state.diagnosticsPath = std::string(storagePath) + "/rm-diagnostics.txt";
            if (app->activity != nullptr && app->activity->internalDataPath != nullptr &&
                state.diagnosticsPath.find(app->activity->internalDataPath) != 0u) {
                state.diagnosticsFallbackPath =
                    std::string(app->activity->internalDataPath) + "/rm-diagnostics.txt";
            }
            EP_LOG_INFO("Diagnostics report path: %s.", state.diagnosticsPath.c_str());
        } else {
            EP_LOG_WARN("Diagnostics report path is unavailable; file saving is disabled.");
        }
        VfxQualityProfile vfxProfile = MakeVfxQualityProfile(state.settings.quality);
        vfxProfile.gpuSimulation = false;
        state.audio.Initialize(app);
        state.warGame.SetAudio(&state.audio);
        bool scenesReady = state.vfx.Initialize(vfxProfile) &&
            InitializePreviewScene(state) &&
            InitializeEarthScene(state) &&
            InitializeTerrainScene(state) &&
            InitializeVehicleScene(state) &&
            InitializeVfxScene(state) &&
            state.warGame.Initialize(state.engine, state.vfx);
        if (scenesReady) {
            if (app->activity != nullptr && app->activity->internalDataPath != nullptr) {
                std::string progressPath = app->activity->internalDataPath;
                progressPath += "/frontline_progress.txt";
                state.warGame.SetProgressPath(progressPath);
                state.warGame.LoadProgress(progressPath.c_str());
            }
            state.audio.SetEnabled(state.warGame.SoundEnabled());
            SyncWarGameScene(state);
            ApplyAppSettings(state);
            scenesReady = false;
            if (state.settings.lastScene == "frontline") {
                scenesReady = ActivatePreviewScene(state, kGamePreviewScene);
            } else {
                for (std::size_t index = 0; index < kEngineSceneCount; ++index) {
                    if (state.settings.lastScene ==
                        EnginePreview::EngineCore::App::kEngineScenes[index].id) {
                        scenesReady = ActivatePreviewScene(state, index);
                        break;
                    }
                }
            }
            EP_LOG_INFO("RM scene ready: %s.",
                        state.previewScene != nullptr
                            ? state.previewScene->Name().c_str() : "NONE");
        }
        if (!scenesReady) {
            SetFallback(state, "SCENE INIT FAILED", "SEE LOGCAT FOR DETAILS");
        }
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

        if (state.homeRequested) {
            state.homeRequested = false;
            if (state.activePreviewSceneIndex == kGamePreviewScene) {
                state.warGame.SetApplicationPaused(true);
            }
            SaveAppSettings(state);
            EP_LOG_INFO("Returning to RM application home.");
            if (app->activity != nullptr) {
                ANativeActivity_finish(app->activity);
            }
        }

        if (!IsForeground(app, state) || !HasDrawableSurface(app)) {
            continue;
        }

        state.engine.Update();
        if (state.activePreviewSceneIndex == kGamePreviewScene) {
            state.warGame.Update(state.engine.Statistics().deltaSeconds);
            SyncWarGameScene(state);
            if (state.settings.soundEnabled != state.warGame.SoundEnabled()) {
                state.settings.soundEnabled = state.warGame.SoundEnabled();
                SaveAppSettings(state);
            }
        } else if (state.previewScene != nullptr) {
            if (state.activePreviewSceneIndex == kVehiclePreviewScene) {
                state.vehicleFollowCamera.Update(state.previewScene->ActiveCamera(), state.vehicle,
                                                  state.engine.Statistics().deltaSeconds);
            }
            state.cameraTouchController.Update(state.previewScene->ActiveCamera(),
                                               state.engine.Statistics().deltaSeconds);
        }
        UpdateTerrainLod(state);
        UpdateVehicleLod(state);
        UpdateVfxScene(state, state.engine.Statistics().deltaSeconds);
        UpdatePreviewCameraAspect(state, app);
        if (state.diagnosticsVisible) {
            RefreshDiagnostics(state);
        }
        if (state.swapchainRecreatePending && state.renderer.IsReady()) {
            state.swapchainRecreatePending = false;
            std::string error;
            if (!state.renderer.RecreateSwapchain(error)) {
                HandleRendererFailure(state, "RENDERING ERROR", error);
            }
        }

        if (state.renderer.IsReady() && state.previewScene != nullptr) {
            std::array<char, 128> overlayBuffer{};
            std::string_view overlay;
            if (state.diagnosticsVisible) {
                overlay = state.diagnosticsOverlay;
            } else {
                overlay = BuildOverlayText(state, state.engine.Statistics(),
                                           state.engine.GetInput().IsTouchDown(),
                                           overlayBuffer);
            }
            std::array<char, 128> actionPanelBuffer{};
            Graphics::VulkanRenderer::OverlayControls overlayControls{};
            overlayControls.diagnosticsVisible = state.diagnosticsVisible;
            overlayControls.actionPanelText = BuildActionPanelText(state, actionPanelBuffer);
            if (state.activePreviewSceneIndex == kVehiclePreviewScene) {
                overlayControls.vehicleSteeringText = "STEER L/R";
                overlayControls.vehiclePedalText = "BRAKE / GO";
            } else if (state.activePreviewSceneIndex == kGamePreviewScene) {
                overlayControls.showCameraPanel = false;
            }
            const VfxFrame* vfxFrame = nullptr;
            if (state.activePreviewSceneIndex == kVfxPreviewScene ||
                state.activePreviewSceneIndex == kGamePreviewScene) {
                vfxFrame = &state.vfx.BuildFrame();
            }
            std::string error;
            const Graphics::FrameResult frameResult = state.renderer.Draw(
                *state.previewScene, overlay, error, overlayControls, vfxFrame);
            if (frameResult == Graphics::FrameResult::RecreateSwapchain) {
                state.swapchainRecreatePending = true;
            } else if (frameResult == Graphics::FrameResult::Error) {
                HandleRendererFailure(state, "RENDERING ERROR", error);
            } else {
                const auto now = std::chrono::steady_clock::now();
                if (now >= state.nextMetricsLog) {
                    const auto metrics = state.renderer.GetPerformanceMetrics();
                    const double estimatedMiB = static_cast<double>(metrics.estimatedGpuMemoryBytes) /
                                                (1024.0 * 1024.0);
                    const bool hasGpuTime = metrics.gpuFrameTimeAvailable;
                    const double frameMilliseconds = hasGpuTime
                        ? metrics.gpuFrameMilliseconds
                        : state.engine.Statistics().deltaSeconds * 1000.0;
                    if (state.activePreviewSceneIndex == kVehiclePreviewScene) {
                        EP_LOG_INFO("Perf [%s / %s]: estimated GPU %.2f MiB, %s %.2f ms, vehicle %.1f km/h, %s LOD %zu.",
                                    state.previewScene->Name().c_str(), state.renderer.DeviceName().c_str(),
                                    estimatedMiB, hasGpuTime ? "GPU frame" : "engine delta",
                                    frameMilliseconds, state.vehicle.SpeedKilometersPerHour(),
                                    state.vehicle.DriveMode() == VehicleDriveMode::Tracked ? "track" : "wheel",
                                    state.vehicleLodLevel);
                    } else if (state.activePreviewSceneIndex == kTerrainPreviewScene) {
                        EP_LOG_INFO("Perf [%s / %s]: estimated GPU %.2f MiB, %s %.2f ms, terrain LOD %zu.",
                                    state.previewScene->Name().c_str(), state.renderer.DeviceName().c_str(),
                                    estimatedMiB, hasGpuTime ? "GPU frame" : "engine delta",
                                    frameMilliseconds, state.terrainLodLevel);
                    } else if (state.activePreviewSceneIndex == kVfxPreviewScene) {
                        const auto& vfxMetrics = state.vfx.Metrics();
                        EP_LOG_INFO("Perf [%s / %s]: estimated GPU %.2f MiB, %s %.2f ms, "
                                    "VFX %zu effects/%zu particles (%zu CPU, %zu GPU), "
                                    "%zu culled, CPU update %.3f ms.",
                                    state.previewScene->Name().c_str(),
                                    state.renderer.DeviceName().c_str(), estimatedMiB,
                                    hasGpuTime ? "GPU frame" : "engine delta",
                                    frameMilliseconds, vfxMetrics.activeEffects,
                                    vfxMetrics.activeParticles, vfxMetrics.cpuParticles,
                                    vfxMetrics.gpuParticles, vfxMetrics.culledEffects,
                                    vfxMetrics.cpuUpdateMilliseconds);
                    } else {
                        EP_LOG_INFO("Perf [%s / %s]: estimated GPU %.2f MiB, %s %.2f ms.",
                                    state.previewScene->Name().c_str(), state.renderer.DeviceName().c_str(),
                                    estimatedMiB, hasGpuTime ? "GPU frame" : "engine delta",
                                    frameMilliseconds);
                    }
                    state.nextMetricsLog = now + std::chrono::seconds(3);
                }
            }
        } else {
            const auto now = std::chrono::steady_clock::now();
            if (state.fallbackDirty || now >= state.nextFallbackRefresh) {
                RefreshFallbackStatistics(state);
                DrawFallbackScreen(app->window, state.fallbackHeadline.c_str(),
                                   state.fallbackDetail.c_str(), state.renderSettings.background,
                                   state.diagnosticsOverlay.c_str(),
                                   state.diagnosticsVisible);
                state.fallbackDirty = false;
                state.nextFallbackRefresh = now + std::chrono::milliseconds(500);
            }
        }
    }

    state.renderer.Shutdown();
    state.warGame.Shutdown();
    state.audio.Shutdown();
    state.vfx.Shutdown();
    state.engine.Shutdown();
    app->userData = nullptr;
    app->onAppCmd = nullptr;
    app->onInputEvent = nullptr;
    EP_LOG_INFO("RM NativeActivity stopped.");
    Logger::Global().SetSink(nullptr);
}

}  // namespace EnginePreview::Platform::Android
