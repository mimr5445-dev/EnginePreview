#include "Platform/Android/native/AndroidInternal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace EnginePreview::Platform::Android {
namespace {

std::uint64_t UnixSeconds() {
    const std::time_t value = std::time(nullptr);
    return value < 0 ? 0u : static_cast<std::uint64_t>(value);
}

}  // namespace

void ToggleDiagnostics(ActivityState& state) {
    state.diagnosticsVisible = !state.diagnosticsVisible;
    state.nextDiagnosticsWrite = {};
    state.fallbackDirty = true;
    EP_LOG_INFO("Diagnostics overlay %s.", state.diagnosticsVisible ? "shown" : "hidden");
}

void RefreshDiagnostics(ActivityState& state) {
    const EngineStatistics& statistics = state.engine.Statistics();
    const Graphics::VulkanRenderer::PerformanceMetrics metrics =
        state.renderer.GetPerformanceMetrics();
    Diagnostics::Snapshot snapshot{};
    snapshot.renderType = state.renderer.IsReady() ? "Vulkan" : "Fallback";
    snapshot.gpuName = state.renderer.IsReady() ? state.renderer.DeviceName() : "SOFTWARE";
    snapshot.driverInfo = state.renderer.IsReady() ? state.renderer.DriverInfo() : "CPU";
    snapshot.sceneName = state.previewScene != nullptr ? state.previewScene->Name() : "NONE";
    snapshot.framesPerSecond = statistics.framesPerSecond;
    snapshot.frameMilliseconds = metrics.gpuFrameTimeAvailable
        ? metrics.gpuFrameMilliseconds : statistics.deltaSeconds * 1000.0;
    snapshot.gpuTiming = metrics.gpuFrameTimeAvailable;
    snapshot.drawCalls = metrics.drawCalls;
    snapshot.estimatedGpuMemoryBytes = metrics.estimatedGpuMemoryBytes;
    snapshot.frameCount = statistics.frameCount;

    const auto now = std::chrono::steady_clock::now();
    if (state.diagnosticsVisible && now >= state.nextDiagnosticsWrite) {
        const std::string report = Diagnostics::BuildReport(
            snapshot, static_cast<std::int64_t>(UnixSeconds()));
        state.diagnosticsSaved = Diagnostics::SaveReport(state.diagnosticsPath, report);
        if (!state.diagnosticsSaved && !state.diagnosticsFallbackPath.empty() &&
            state.diagnosticsFallbackPath != state.diagnosticsPath) {
            if (Diagnostics::SaveReport(state.diagnosticsFallbackPath, report)) {
                state.diagnosticsSaved = true;
                state.diagnosticsPath = state.diagnosticsFallbackPath;
                EP_LOG_WARN("Diagnostics external path failed; switched to %s.",
                            state.diagnosticsPath.c_str());
            }
        }
        state.nextDiagnosticsWrite = now + std::chrono::seconds(1);
        if (state.diagnosticsSaved) {
            EP_LOG_INFO("Diagnostics written to %s.", state.diagnosticsPath.c_str());
        } else {
            EP_LOG_WARN("Diagnostics file write failed: %s.", state.diagnosticsPath.c_str());
        }
    }

    state.diagnosticsOverlay = Diagnostics::BuildOverlay(snapshot, state.diagnosticsSaved);
    const double safeFps = std::isfinite(statistics.framesPerSecond)
        ? std::clamp(statistics.framesPerSecond, 0.0, 999.0) : 0.0;
    std::array<char, 80> fallback{};
    std::snprintf(fallback.data(), fallback.size(), "FPS %03d DRAW %u %s",
                  static_cast<int>(std::lround(safeFps)), metrics.drawCalls,
                  state.diagnosticsSaved ? "FILE SAVED" : "FILE WAIT");
    state.diagnosticsFallbackLine = fallback.data();
}

}  // namespace EnginePreview::Platform::Android
