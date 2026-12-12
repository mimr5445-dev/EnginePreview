#include "Platform/Android/native/AndroidInternal.h"

namespace EnginePreview::Platform::Android {
std::string_view BuildActionPanelText(ActivityState& state,
                                      std::array<char, 128>& buffer) {
    if (state.activePreviewSceneIndex == kGamePreviewScene) {
        return state.warGame.ActionPanelText(buffer);
    }
    if (state.activePreviewSceneIndex == kVfxPreviewScene) {
        constexpr std::string_view panelText =
            "STOP / BOOM\nFIRE OFF/ON\nSMOKE OFF/ON\nDUST OFF/ON\nSPARK OFF/ON";
        const int length = std::snprintf(buffer.data(), buffer.size(), "%.*s",
                                         static_cast<int>(panelText.size()),
                                         panelText.data());
        if (length <= 0) {
            return {};
        }
        return {buffer.data(), std::min(static_cast<std::size_t>(length),
                                        buffer.size() - 1u)};
    }
    if (state.activePreviewSceneIndex != kVehiclePreviewScene) {
        return {};
    }
    const char* const lifecycle = state.vehicle.Lifecycle() ==
        EnginePreview::EngineCore::VehicleSystem::VehicleLifecycle::Running
        ? "STOP / START" : "START / STOP";
    const char* const follow = state.vehicleFollowCamera.IsEnabled() ? "FOLLOW ON" : "FOLLOW OFF";
    const char* const lod = state.vehicleLodOverride == 0 ? "LOD HIGH" : "LOD AUTO";
    constexpr std::string_view panelText =
        "MODE WHEE/TRK\n";
    const int length = std::snprintf(buffer.data(), buffer.size(),
        "%.*s%s\nRESET VEHICLE\n%s\n%s",
        static_cast<int>(panelText.size()), panelText.data(), lifecycle, follow, lod);
    if (length <= 0) {
        return {};
    }
    return {buffer.data(), std::min(static_cast<std::size_t>(length), buffer.size() - 1u)};
}

std::string_view BuildOverlayText(ActivityState& state,
                                  const EngineStatistics& statistics,
                                  bool isTouchDown,
                                  std::array<char, 128>& buffer) {
    if (state.activePreviewSceneIndex == kGamePreviewScene) {
        return state.warGame.OverlayText(buffer);
    }
    const int framesPerSecond = std::clamp(static_cast<int>(statistics.framesPerSecond + 0.5), 0, 999);
    const auto& materials = ActiveMaterials(state);
    const Material* material = state.selectedMaterialIndex < ActiveMaterialCount(state) &&
                               state.selectedMaterialIndex < materials.size()
        ? materials[state.selectedMaterialIndex].get() : nullptr;
    const float metallic = material != nullptr ? material->metallic : 0.0f;
    const float roughness = material != nullptr ? material->roughness : 0.5f;
    const Camera* camera = state.previewScene != nullptr
        ? &state.previewScene->ActiveCamera() : nullptr;
    const char* modeName = "ORBIT";
    switch (state.cameraTouchController.NavigationMode()) {
        case CameraNavigationMode::Orbit: modeName = "ORBIT"; break;
        case CameraNavigationMode::FreeFly: modeName = "FREE"; break;
        case CameraNavigationMode::FirstPerson: modeName = "FIRST"; break;
    }
    if (state.activePreviewSceneIndex == kVehiclePreviewScene) {
        modeName = "DRIVE";
    }
    const char* projectionName = camera != nullptr &&
        camera->Projection() == EnginePreview::EngineCore::Scene::ProjectionType::Orthographic
        ? "ORTHO" : "PERS";
    const std::size_t cameraIndex = state.previewScene != nullptr
        ? state.previewScene->ActiveCameraIndex() + 1u : 1u;
    const std::size_t cameraCount = state.previewScene != nullptr
        ? state.previewScene->CameraCount() : 1u;
    const char* sceneName = state.activePreviewSceneIndex == kEarthPreviewScene ? "EARTH"
        : (state.activePreviewSceneIndex == kTerrainPreviewScene ? "TERRAIN"
           : (state.activePreviewSceneIndex == kVehiclePreviewScene ? "VEHICLE"
              : (state.activePreviewSceneIndex == kVfxPreviewScene ? "VFX" : "PBR")));

    std::array<char, 16> viewLine{};
    if (state.activePreviewSceneIndex == kVehiclePreviewScene) {
        const int speedKph = std::clamp(static_cast<int>(std::lround(
            state.vehicle.SpeedKilometersPerHour())), -99, 999);
        std::snprintf(viewLine.data(), viewLine.size(), "SPD%+03dKPH", speedKph);
    } else if (camera == nullptr) {
        std::snprintf(viewLine.data(), viewLine.size(), "DIST");
    } else if (camera->Projection() == EnginePreview::EngineCore::Scene::ProjectionType::Orthographic) {
        std::snprintf(viewLine.data(), viewLine.size(), "SIZE %.1f", camera->OrthographicHeight());
    } else if (state.cameraTouchController.NavigationMode() == CameraNavigationMode::Orbit) {
        std::snprintf(viewLine.data(), viewLine.size(), "DIST %.1f", camera->OrbitDistance());
    } else {
        std::snprintf(viewLine.data(), viewLine.size(), "MOVE");
    }

    std::array<char, 16> subjectLine{};
    std::array<char, 4> metallicText{};
    std::array<char, 4> roughnessText{};
    const auto formatCompactFactor = [](float value, std::array<char, 4>& output) {
        const float safeValue = std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f;
        const int tenths = std::clamp(static_cast<int>(std::lround(safeValue * 10.0f)), 0, 10);
        if (tenths == 10) {
            std::snprintf(output.data(), output.size(), "1");
        } else {
            std::snprintf(output.data(), output.size(), ".%d", tenths);
        }
    };
    formatCompactFactor(metallic, metallicText);
    formatCompactFactor(roughness, roughnessText);
    if (state.activePreviewSceneIndex == kTerrainPreviewScene) {
        std::snprintf(subjectLine.data(), subjectLine.size(), "LOD%zu M%s R%s",
                      state.terrainLodLevel, metallicText.data(), roughnessText.data());
    } else if (state.activePreviewSceneIndex == kVehiclePreviewScene) {
        const char* const driveMode = state.vehicle.DriveMode() == VehicleDriveMode::Tracked
            ? "TRACK" : "WHEEL";
        std::snprintf(subjectLine.data(), subjectLine.size(), "%s LOD%s",
                      driveMode, state.vehicleLodLevel == 0u ? "HI" : "LO");
    } else if (state.activePreviewSceneIndex == kVfxPreviewScene) {
        std::snprintf(subjectLine.data(), subjectLine.size(), "FX%zu P%zu C%zu",
                      state.vfx.ActiveEffectCount(), state.vfx.Metrics().activeParticles,
                      state.vfx.Metrics().culledEffects);
    } else {
        std::snprintf(subjectLine.data(), subjectLine.size(), "MAT%zu M%s R%s",
                      state.selectedMaterialIndex + 1u, metallicText.data(), roughnessText.data());
    }

    std::array<char, 20> metricsLine{};
    if (state.settings.showPerformanceMetrics) {
        const Graphics::VulkanRenderer::PerformanceMetrics metrics =
            state.renderer.GetPerformanceMetrics();
        const double estimatedMemoryMiB =
            static_cast<double>(metrics.estimatedGpuMemoryBytes) / (1024.0 * 1024.0);
        const bool hasGpuTime = metrics.gpuFrameTimeAvailable;
        const double frameMilliseconds = hasGpuTime
            ? metrics.gpuFrameMilliseconds : statistics.deltaSeconds * 1000.0;
        const char timingSource = hasGpuTime ? 'G' : 'D';
        const double safeMemoryMiB = std::isfinite(estimatedMemoryMiB)
            ? std::clamp(std::round(estimatedMemoryMiB), 0.0, 9999.0) : 9999.0;
        const double safeFrameMilliseconds = std::isfinite(frameMilliseconds)
            ? std::clamp(std::round(frameMilliseconds), 0.0, 999.0) : 0.0;
        std::snprintf(metricsLine.data(), metricsLine.size(), "%dMB %c%dMS",
                      static_cast<int>(safeMemoryMiB), timingSource,
                      static_cast<int>(safeFrameMilliseconds));
    } else {
        std::snprintf(metricsLine.data(), metricsLine.size(), "METRICS OFF");
    }

    std::array<char, 20> titleLine{};
    if (state.settings.showPerformanceMetrics) {
        std::snprintf(titleLine.data(), titleLine.size(), "FPS%03d T%s",
                      framesPerSecond, isTouchDown ? "DOWN" : "IDLE");
    } else {
        std::snprintf(titleLine.data(), titleLine.size(), "RM VIEWPORT");
    }

    const int length = std::snprintf(buffer.data(), buffer.size(),
        "%s\nSCENE %s\nMODE %s\nCAM%zu/%zu %s\n%s\nS%.1f V%.1f\n%s\n%s",
        titleLine.data(), sceneName, modeName,
        cameraIndex, cameraCount, projectionName, viewLine.data(),
        state.cameraTouchController.Sensitivity(), state.cameraTouchController.MovementSpeed(),
        subjectLine.data(), metricsLine.data());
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

}  // namespace EnginePreview::Platform::Android
