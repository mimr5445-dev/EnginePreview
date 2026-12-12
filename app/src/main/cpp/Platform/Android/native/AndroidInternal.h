#pragma once

#include "Platform/Android/AndroidApp.h"

#include "Core/Log.h"
#include "Core/RenderSettings.h"
#include "Engine/Core/Engine.h"
#include "Engine/Core/Logger/Logger.h"
#include "Engine/Application/AppModel.h"
#include "Engine/Geometry/PlanetSurface.h"
#include "Engine/Geometry/PrimitiveGenerator.h"
#include "Engine/Geometry/Terrain.h"
#include "Engine/Geometry/Texture2D.h"
#include "Engine/Lighting/SceneLighting.h"
#include "Engine/Scene/CameraTouchController.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Vehicle/Vehicle.h"
#include "Engine/Vehicle/VehicleFollowCamera.h"
#include "Engine/Vehicle/VehicleTouchController.h"
#include "Engine/VFX/VfxManager.h"
#include "Engine/Render/Vulkan/OverlayLayout.h"
#include "Engine/Render/Vulkan/VulkanRenderer.h"
#include "Platform/Android/FallbackScreen.h"
#include "Platform/Android/GameAudio.h"
#include "Platform/Android/native/AndroidDiagnostics.h"
#include "Platform/Android/native/AndroidLaunch.h"
#include "samples/frontline_command/android/WarGame.h"

#include <android/input.h>
#include <android/keycodes.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <android/looper.h>
#include <android/native_window.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace EnginePreview::Platform::Android {


using EnginePreview::EngineCore::Engine;
using EnginePreview::EngineCore::EngineStatistics;
using EnginePreview::EngineCore::App::AppSettings;
using EnginePreview::EngineCore::Scene::Camera;
using EnginePreview::EngineCore::Scene::CameraNavigationMode;
using EnginePreview::EngineCore::Geometry::Material;
using EnginePreview::EngineCore::Geometry::MaterialPtr;
using EnginePreview::EngineCore::Geometry::MeshPtr;
using EnginePreview::EngineCore::Geometry::PlanetSurfaceGenerator;
using EnginePreview::EngineCore::Geometry::TerrainHeightmap;
using EnginePreview::EngineCore::Geometry::TerrainMeshGenerator;
using EnginePreview::EngineCore::Geometry::Texture2D;
using EnginePreview::EngineCore::Geometry::TextureColorSpace;
using EnginePreview::EngineCore::Geometry::TexturePtr;
using EnginePreview::EngineCore::Input::TouchEvent;
using EnginePreview::EngineCore::Input::TouchPhase;
using EnginePreview::EngineCore::Logging::LogLevel;
using EnginePreview::EngineCore::Logging::Logger;
using EnginePreview::EngineCore::Scene::Scene;
using EnginePreview::EngineCore::Scene::SceneObject;
using EnginePreview::EngineCore::VehicleSystem::Vehicle;
using EnginePreview::EngineCore::VehicleSystem::VehicleDriveMode;
using EnginePreview::EngineCore::VehicleSystem::VehicleFollowCamera;
using EnginePreview::EngineCore::VehicleSystem::VehicleModel;
using EnginePreview::EngineCore::VehicleSystem::VehicleTouchController;
using EnginePreview::EngineCore::VFX::VfxEffectId;
using EnginePreview::EngineCore::VFX::VfxEffectType;
using EnginePreview::EngineCore::VFX::VfxFrame;
using EnginePreview::EngineCore::VFX::VfxManager;
using EnginePreview::EngineCore::VFX::VfxQualityProfile;
using EnginePreview::EngineCore::VFX::VfxSpawnDesc;
using EnginePreview::EngineCore::VFX::VfxView;

inline constexpr std::size_t kPreviewSceneCount = 6;
inline constexpr std::size_t kEngineSceneCount = 5;
inline constexpr std::size_t kMaterialPreviewScene = 0;
inline constexpr std::size_t kEarthPreviewScene = 1;
inline constexpr std::size_t kTerrainPreviewScene = 2;
inline constexpr std::size_t kVehiclePreviewScene = 3;
inline constexpr std::size_t kVfxPreviewScene = 4;
inline constexpr std::size_t kGamePreviewScene = 5;
inline constexpr std::size_t kVfxLoopEffectCount = 5;
inline constexpr std::array<VfxEffectType, kVfxLoopEffectCount> kVfxLoopTypes{{
    VfxEffectType::Fire,
    VfxEffectType::SmokeHeavy,
    VfxEffectType::SmokeLight,
    VfxEffectType::Dust,
    VfxEffectType::Sparks,
}};

struct GameTouchState final {
    std::int32_t primaryId = -1;
    std::int32_t secondaryId = -1;
    EnginePreview::EngineCore::Math::Vector2 primaryPosition{};
    EnginePreview::EngineCore::Math::Vector2 primaryStart{};
    EnginePreview::EngineCore::Math::Vector2 secondaryPosition{};
    EnginePreview::EngineCore::Math::Vector2 lastMidpoint{};
    float previousPinchDistance = 0.0f;
    double startElapsedSeconds = 0.0;
    bool moved = false;
    bool multiTouch = false;
};

struct ActivityState {
    Engine engine{};
    std::array<Scene*, kPreviewSceneCount> previewScenes{};
    Scene* previewScene = nullptr;
    std::size_t activePreviewSceneIndex = kGamePreviewScene;
    EnginePreview::EngineCore::Scene::SceneObjectId previewCubeId = 0;
    std::array<EnginePreview::EngineCore::Scene::SceneObjectId, 3> previewObjectIds{};
    EnginePreview::EngineCore::Scene::SceneObjectId earthObjectId = 0;
    EnginePreview::EngineCore::Scene::SceneObjectId earthAtmosphereId = 0;
    EnginePreview::EngineCore::Scene::SceneObjectId terrainObjectId = 0;
    std::array<std::array<EnginePreview::EngineCore::Scene::Camera::State,
                          EnginePreview::EngineCore::Scene::Scene::kMaximumCameraCount>,
               kPreviewSceneCount> cameraHomes{};
    std::array<std::size_t, kPreviewSceneCount> cameraHomeCounts{};
    std::array<MaterialPtr, 3> previewMaterials{};
    std::array<MaterialPtr, 3> earthMaterials{};
    std::array<MaterialPtr, 3> terrainMaterials{};
    std::array<MeshPtr, 3> terrainLodMeshes{};
    std::size_t terrainLodLevel = 0;
    bool terrainLodSelected = false;
    std::array<VehicleModel, 2> vehicleLodModels{};
    std::array<MaterialPtr, 3> vehicleMaterials{};
    std::array<MaterialPtr, 3> vfxMaterials{};
    Vehicle vehicle{};
    VehicleFollowCamera vehicleFollowCamera{};
    VehicleTouchController vehicleTouchController{};
    VfxManager vfx{};
    GameAudio audio{};
    WarGame warGame{};
    GameTouchState gameTouch{};
    std::array<EnginePreview::EngineCore::Scene::SceneObjectId, kVfxLoopEffectCount>
        vfxEffectAnchors{};
    std::array<VfxEffectId, kVfxLoopEffectCount> vfxLoopEffects{};
    EnginePreview::EngineCore::Scene::SceneObjectId vfxExplosionAnchorId = 0;
    VfxEffectId vfxExplosionId = 0;
    float vfxAutoExplosionCountdown = -1.0f;
    float vfxAnimationTimeSeconds = 0.0f;
    bool vfxSceneRunning = false;
    std::size_t vehicleLodLevel = 1;
    std::int32_t vehicleLodOverride = -1;
    std::size_t selectedMaterialIndex = 0;
    std::int32_t controlPanelPointerId = -1;
    float cubeRotationRadians = 0.0f;
    float earthRotationRadians = 0.0f;
    float animationTimeSeconds = 0.0f;
    EnginePreview::EngineCore::Scene::CameraTouchController cameraTouchController{};
    AppSettings settings{};
    std::string settingsPath{};
    bool settingsLoaded = false;
    Core::RenderSettings renderSettings{};
    Graphics::VulkanRenderer renderer{renderSettings};
    bool resumed = false;
    bool focused = false;
    bool fallbackDirty = true;
    bool swapchainRecreatePending = false;
    bool vulkanInitializationPending = false;
    std::chrono::steady_clock::time_point nextFallbackRefresh{};
    std::chrono::steady_clock::time_point nextMetricsLog{};
    std::string fallbackHeadline = "VULKAN UNAVAILABLE";
    std::string fallbackDetail = "CHECK DEVICE SUPPORT";
    bool diagnosticsVisible = false;
    bool diagnosticsSaved = false;
    bool homeRequested = false;
    std::string diagnosticsPath{};
    std::string diagnosticsFallbackPath{};
    std::string diagnosticsOverlay{};
    std::string diagnosticsFallbackLine = "DIAGNOSTICS WAITING";
    std::chrono::steady_clock::time_point nextDiagnosticsWrite{};
};

enum class ControlPanelKind : std::uint8_t {
    None,
    Camera,
    Material,
};

struct ControlPanelHit final {
    ControlPanelKind panel = ControlPanelKind::None;
    std::uint32_t row = 0;
    bool rightHalf = false;
};

// Shared operations implemented by the native Android modules.
bool IsForeground(const android_app* app, const ActivityState& state);
bool HasDrawableSurface(const android_app* app);
void SetFallback(ActivityState& state, const char* headline, const char* detail);

ControlPanelHit HitControlPanel(const android_app* app, float x, float y) noexcept;
bool IsControlPanelPoint(const android_app* app, float x, float y) noexcept;
bool HitDiagnosticsButton(const android_app* app, float x, float y) noexcept;
bool HitHomeButton(const android_app* app, float x, float y) noexcept;

std::array<MaterialPtr, 3>& ActiveMaterials(ActivityState& state) noexcept;
const std::array<MaterialPtr, 3>& ActiveMaterials(const ActivityState& state) noexcept;
std::size_t ActiveMaterialCount(const ActivityState& state) noexcept;
bool ActivatePreviewScene(ActivityState& state, std::size_t index);
void SyncWarGameScene(ActivityState& state) noexcept;
void CaptureCameraHomes(ActivityState& state, std::size_t sceneIndex, Scene& scene) noexcept;
bool SelectedPreviewObjectPosition(
    const ActivityState& state, EnginePreview::EngineCore::Math::Vector3& position) noexcept;
void FocusSelectedPreviewObject(ActivityState& state) noexcept;
void ResetPreviewView(ActivityState& state);
void ApplyControlPanelTap(ActivityState& state, const android_app* app, float x, float y);

bool InitializePreviewScene(ActivityState& state);
bool InitializeEarthScene(ActivityState& state);
bool InitializeTerrainScene(ActivityState& state);
bool InitializeVehicleScene(ActivityState& state);
bool InitializeVfxScene(ActivityState& state);

void StartVfxScene(ActivityState& state);
void StopVfxSceneEffects(ActivityState& state);
void StartVfxLoopEffect(ActivityState& state, std::size_t index);
void StopVfxLoopEffect(ActivityState& state, std::size_t index);
void TriggerVfxExplosion(ActivityState& state);
void ApplyVfxGpuSupport(ActivityState& state, bool supported);
void UpdateVfxScene(ActivityState& state, double deltaSeconds);

void UpdateVehicleLod(ActivityState& state) noexcept;
void UpdateTerrainLod(ActivityState& state) noexcept;
void UpdatePreviewCameraAspect(ActivityState& state, const android_app* app) noexcept;
void UpdateVehicleTouchViewport(ActivityState& state, const android_app* app) noexcept;
void SyncVehicleTouchInput(ActivityState& state) noexcept;

void HandleRendererFailure(ActivityState& state, const char* headline, const std::string& error);
void InitializeForWindow(android_app* app, ActivityState& state);

bool LoadAppSettings(ActivityState& state, const char* internalDataPath);
bool SaveAppSettings(ActivityState& state);
void ApplyAppSettings(ActivityState& state);
VfxQualityProfile MakeVfxQualityProfile(
    EnginePreview::EngineCore::App::QualityMode quality) noexcept;

std::int32_t OnInputEvent(android_app* app, AInputEvent* event);
void OnAppCommand(android_app* app, std::int32_t command);
std::string_view BuildActionPanelText(ActivityState& state, std::array<char, 128>& buffer);
std::string_view BuildOverlayText(ActivityState& state, const EngineStatistics& statistics,
                                  bool isTouchDown, std::array<char, 128>& buffer);
void RefreshFallbackStatistics(ActivityState& state);
void ToggleDiagnostics(ActivityState& state);
void RefreshDiagnostics(ActivityState& state);

}  // namespace EnginePreview::Platform::Android
