#include "Platform/Android/AndroidApp.h"

#include "Core/Log.h"
#include "Core/RenderSettings.h"
#include "Engine/Core/Engine.h"
#include "Engine/Core/Logger/Logger.h"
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
#include "Graphics/Vulkan/OverlayLayout.h"
#include "Graphics/Vulkan/VulkanRenderer.h"
#include "Platform/Android/FallbackScreen.h"
#include "Platform/Android/GameAudio.h"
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
namespace {

using EnginePreview::EngineCore::Engine;
using EnginePreview::EngineCore::EngineStatistics;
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

constexpr std::size_t kPreviewSceneCount = 6;
constexpr std::size_t kMaterialPreviewScene = 0;
constexpr std::size_t kEarthPreviewScene = 1;
constexpr std::size_t kTerrainPreviewScene = 2;
constexpr std::size_t kVehiclePreviewScene = 3;
constexpr std::size_t kVfxPreviewScene = 4;
constexpr std::size_t kGamePreviewScene = 5;
constexpr std::size_t kVfxLoopEffectCount = 5;
constexpr std::array<VfxEffectType, kVfxLoopEffectCount> kVfxLoopTypes{{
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
    __android_log_print(AndroidPriority(level), "FrontlineCommand", "%.*s",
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

std::array<MaterialPtr, 3>& ActiveMaterials(ActivityState& state) noexcept {
    if (state.activePreviewSceneIndex == kEarthPreviewScene) {
        return state.earthMaterials;
    }
    if (state.activePreviewSceneIndex == kTerrainPreviewScene) {
        return state.terrainMaterials;
    }
    if (state.activePreviewSceneIndex == kVehiclePreviewScene) {
        return state.vehicleMaterials;
    }
    if (state.activePreviewSceneIndex == kVfxPreviewScene) {
        return state.vfxMaterials;
    }
    return state.previewMaterials;
}

const std::array<MaterialPtr, 3>& ActiveMaterials(const ActivityState& state) noexcept {
    if (state.activePreviewSceneIndex == kEarthPreviewScene) {
        return state.earthMaterials;
    }
    if (state.activePreviewSceneIndex == kTerrainPreviewScene) {
        return state.terrainMaterials;
    }
    if (state.activePreviewSceneIndex == kVehiclePreviewScene) {
        return state.vehicleMaterials;
    }
    if (state.activePreviewSceneIndex == kVfxPreviewScene) {
        return state.vfxMaterials;
    }
    return state.previewMaterials;
}

void StartVfxScene(ActivityState& state);
void StopVfxSceneEffects(ActivityState& state);
void StartVfxLoopEffect(ActivityState& state, std::size_t index);
void StopVfxLoopEffect(ActivityState& state, std::size_t index);
void TriggerVfxExplosion(ActivityState& state);

std::size_t ActiveMaterialCount(const ActivityState& state) noexcept {
    if (state.activePreviewSceneIndex == kMaterialPreviewScene) {
        return state.previewMaterials.size();
    }
    return 1u;
}

bool ActivatePreviewScene(ActivityState& state, std::size_t index) {
    if (index >= state.previewScenes.size() || state.previewScenes[index] == nullptr ||
        !state.engine.Scenes().ActivateScene(state.previewScenes[index]->Id())) {
        return false;
    }
    const bool leavingVfx = state.activePreviewSceneIndex == kVfxPreviewScene &&
                            index != kVfxPreviewScene;
    if (state.activePreviewSceneIndex == kVehiclePreviewScene) {
        state.vehicle.ClearInput();
        state.vehicleTouchController.Reset();
    }
    if (leavingVfx) {
        StopVfxSceneEffects(state);
    }
    state.activePreviewSceneIndex = index;
    state.previewScene = state.previewScenes[index];
    if (index == kVfxPreviewScene) {
        StartVfxScene(state);
    }
    state.selectedMaterialIndex = 0;
    state.cameraTouchController.SetNavigationMode(CameraNavigationMode::Orbit);
    state.terrainLodSelected = false;
    if (index == kVehiclePreviewScene && state.vehicleFollowCamera.IsEnabled()) {
        state.vehicleFollowCamera.SetEnabled(true, state.previewScene->ActiveCamera(), state.vehicle);
    }
    return true;
}

void SyncWarGameScene(ActivityState& state) noexcept {
    Scene* const gameScene = state.warGame.ActiveScene();
    state.previewScenes[kGamePreviewScene] = gameScene;
    if (state.activePreviewSceneIndex == kGamePreviewScene) {
        state.previewScene = gameScene;
        if (gameScene != nullptr) {
            state.engine.Scenes().ActivateScene(gameScene->Id());
        }
    }
}

void CaptureCameraHomes(ActivityState& state, std::size_t sceneIndex, Scene& scene) noexcept {
    if (sceneIndex >= state.cameraHomes.size()) {
        return;
    }
    state.cameraHomeCounts[sceneIndex] = std::min(scene.CameraCount(),
        state.cameraHomes[sceneIndex].size());
    for (std::size_t index = 0; index < state.cameraHomeCounts[sceneIndex]; ++index) {
        const Camera* const camera = scene.CameraAt(index);
        if (camera != nullptr) {
            state.cameraHomes[sceneIndex][index] = camera->CaptureState();
        }
    }
}

bool SelectedPreviewObjectPosition(const ActivityState& state,
                                   EnginePreview::EngineCore::Math::Vector3& position) noexcept {
    if (state.previewScene == nullptr) {
        return false;
    }
    EnginePreview::EngineCore::Scene::SceneObjectId objectId = 0;
    if (state.activePreviewSceneIndex == kMaterialPreviewScene) {
        if (state.selectedMaterialIndex >= state.previewObjectIds.size()) {
            return false;
        }
        objectId = state.previewObjectIds[state.selectedMaterialIndex];
    } else if (state.activePreviewSceneIndex == kEarthPreviewScene) {
        objectId = state.earthObjectId;
    } else if (state.activePreviewSceneIndex == kTerrainPreviewScene) {
        objectId = state.terrainObjectId;
    } else if (state.activePreviewSceneIndex == kVehiclePreviewScene) {
        objectId = state.vehicle.RootObjectId();
    } else if (state.activePreviewSceneIndex == kVfxPreviewScene) {
        objectId = state.vfxExplosionAnchorId;
    }
    const SceneObject* const object = state.previewScene->Graph().FindObject(objectId);
    if (object == nullptr || !object->IsActiveInHierarchy()) {
        return false;
    }
    position = object->WorldMatrix().TransformPoint({});
    return std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z);
}

void FocusSelectedPreviewObject(ActivityState& state) noexcept {
    if (state.previewScene == nullptr) {
        return;
    }
    EnginePreview::EngineCore::Math::Vector3 position{};
    if (!SelectedPreviewObjectPosition(state, position)) {
        return;
    }
    Camera& camera = state.previewScene->ActiveCamera();
    state.cameraTouchController.SetNavigationMode(CameraNavigationMode::Orbit);
    if (camera.Projection() == EnginePreview::EngineCore::Scene::ProjectionType::Orthographic) {
        const float height = state.activePreviewSceneIndex == kTerrainPreviewScene ? 8.0f
            : (state.activePreviewSceneIndex == kVehiclePreviewScene ? 7.0f
               : (state.activePreviewSceneIndex == kVfxPreviewScene ? 9.0f : 5.0f));
        camera.SetOrthographicHeight(height);
        camera.FocusOn(position, camera.OrbitDistance());
    } else {
        const float distance = state.activePreviewSceneIndex == kEarthPreviewScene ? 5.8f
            : (state.activePreviewSceneIndex == kTerrainPreviewScene ? 8.0f
               : (state.activePreviewSceneIndex == kVehiclePreviewScene ? 8.0f
                  : (state.activePreviewSceneIndex == kVfxPreviewScene ? 10.0f : 4.8f)));
        camera.FocusOn(position, distance);
    }
    if (state.activePreviewSceneIndex == kVehiclePreviewScene) {
        state.vehicleFollowCamera.SetEnabled(true, camera, state.vehicle);
    }
}

void ResetPreviewView(ActivityState& state) {
    if (state.previewScene == nullptr) {
        return;
    }
    Scene& scene = *state.previewScene;
    const std::size_t sceneIndex = state.activePreviewSceneIndex;
    for (std::size_t index = 0; index < state.cameraHomeCounts[sceneIndex]; ++index) {
        Camera* const camera = scene.CameraAt(index);
        if (camera != nullptr) {
            camera->RestoreState(state.cameraHomes[sceneIndex][index]);
        }
    }
    scene.SetActiveCamera(0);
    state.selectedMaterialIndex = 0;
    state.cameraTouchController.SetNavigationMode(CameraNavigationMode::Orbit);
    state.cameraTouchController.SetSensitivity(1.0f);
    state.cameraTouchController.SetMovementSpeed(4.0f);
    state.cameraTouchController.Reset();
    state.vehicleTouchController.Reset();
    if (sceneIndex == kVehiclePreviewScene) {
        state.vehicle.Reset();
        state.vehicle.Start();
        state.vehicleLodOverride = -1;
        state.vehicleFollowCamera.SetEnabled(true, scene.ActiveCamera(), state.vehicle);
    } else if (sceneIndex == kVfxPreviewScene) {
        StartVfxScene(state);
    }
}

void ApplyControlPanelTap(ActivityState& state, const android_app* app,
                          float x, float y) {
    const ControlPanelHit hit = HitControlPanel(app, x, y);
    if (hit.panel == ControlPanelKind::None) {
        return;
    }
    const bool increase = hit.rightHalf;
    if (hit.panel == ControlPanelKind::Material) {
        if (state.activePreviewSceneIndex == kVfxPreviewScene) {
            if (hit.row == 0u) {
                if (increase) {
                    TriggerVfxExplosion(state);
                } else {
                    StopVfxSceneEffects(state);
                }
            } else if (hit.row >= 1u && hit.row <= 4u) {
                const std::size_t first = hit.row == 2u ? 1u
                    : (hit.row == 3u ? 3u : (hit.row == 4u ? 4u : 0u));
                const std::size_t count = hit.row == 2u ? 2u : 1u;
                for (std::size_t index = first; index < first + count; ++index) {
                    if (increase) {
                        StartVfxLoopEffect(state, index);
                    } else {
                        StopVfxLoopEffect(state, index);
                    }
                }
            }
            return;
        }
        if (state.activePreviewSceneIndex == kVehiclePreviewScene) {
            if (state.previewScene == nullptr || !state.vehicle.IsInitialized()) {
                return;
            }
            Camera& camera = state.previewScene->ActiveCamera();
            switch (hit.row) {
                case 0u:
                    state.vehicle.SetDriveMode(increase
                        ? VehicleDriveMode::Tracked : VehicleDriveMode::Wheeled);
                    break;
                case 1u:
                    if (increase) {
                        state.vehicle.Start();
                    } else {
                        state.vehicle.Stop();
                        state.vehicleTouchController.Reset();
                    }
                    break;
                case 2u:
                    state.vehicle.Reset();
                    state.vehicle.Start();
                    state.vehicleTouchController.Reset();
                    state.vehicleLodOverride = -1;
                    state.vehicleFollowCamera.SetEnabled(true, camera, state.vehicle);
                    break;
                case 3u:
                    state.cameraTouchController.SetNavigationMode(CameraNavigationMode::Orbit);
                    state.vehicleFollowCamera.Toggle(camera, state.vehicle);
                    break;
                case 4u:
                    state.vehicleLodOverride = increase ? 0 : -1;
                    break;
                default:
                    break;
            }
            return;
        }
        const std::size_t materialCount = ActiveMaterialCount(state);
        if (hit.row == 0u) {
            if (materialCount > 1u) {
                state.selectedMaterialIndex = increase
                    ? (state.selectedMaterialIndex + 1u) % materialCount
                    : (state.selectedMaterialIndex + materialCount - 1u) % materialCount;
            }
            return;
        }
        std::array<MaterialPtr, 3>& materials = ActiveMaterials(state);
        if (state.selectedMaterialIndex >= materialCount ||
            state.selectedMaterialIndex >= materials.size()) {
            return;
        }
        MaterialPtr& selected = materials[state.selectedMaterialIndex];
        if (selected == nullptr) {
            return;
        }
        const float adjustment = increase ? 0.05f : -0.05f;
        if (hit.row == 1u) {
            selected->roughness = std::clamp(selected->roughness + adjustment, 0.04f, 1.0f);
        } else if (hit.row == 2u) {
            selected->metallic = std::clamp(selected->metallic + adjustment, 0.0f, 1.0f);
        }
        return;
    }

    if (state.previewScene == nullptr) {
        return;
    }
    Scene& scene = *state.previewScene;
    switch (hit.row) {
        case 0u: {
            const std::size_t next = increase
                ? (state.activePreviewSceneIndex + 1u) % kPreviewSceneCount
                : (state.activePreviewSceneIndex + kPreviewSceneCount - 1u) % kPreviewSceneCount;
            ActivatePreviewScene(state, next);
            break;
        }
        case 1u: {
            constexpr std::array<CameraNavigationMode, 3> modes{
                CameraNavigationMode::Orbit,
                CameraNavigationMode::FreeFly,
                CameraNavigationMode::FirstPerson,
            };
            std::size_t current = 0;
            for (std::size_t index = 0; index < modes.size(); ++index) {
                if (state.cameraTouchController.NavigationMode() == modes[index]) {
                    current = index;
                    break;
                }
            }
            current = increase ? (current + 1u) % modes.size()
                               : (current + modes.size() - 1u) % modes.size();
            state.cameraTouchController.SetNavigationMode(modes[current], scene.ActiveCamera());
            if (modes[current] == CameraNavigationMode::Orbit) {
                EnginePreview::EngineCore::Math::Vector3 position{};
                if (SelectedPreviewObjectPosition(state, position)) {
                    scene.ActiveCamera().FocusOn(position);
                }
            }
            if (state.activePreviewSceneIndex == kVehiclePreviewScene) {
                state.vehicleFollowCamera.SetEnabled(
                    modes[current] == CameraNavigationMode::Orbit,
                    scene.ActiveCamera(), state.vehicle);
            }
            break;
        }
        case 2u: {
            const std::size_t cameraCount = scene.CameraCount();
            if (cameraCount > 1u) {
                const std::size_t current = scene.ActiveCameraIndex();
                const std::size_t next = increase ? (current + 1u) % cameraCount
                                                  : (current + cameraCount - 1u) % cameraCount;
                scene.SetActiveCamera(next);
                state.cameraTouchController.Reset();
            }
            break;
        }
        case 3u:
            state.cameraTouchController.RequestZoomStep(increase ? 1.0f : -1.0f);
            break;
        case 4u:
            state.cameraTouchController.AdjustSensitivity(increase ? 0.25f : -0.25f);
            break;
        case 5u:
            state.cameraTouchController.AdjustMovementSpeed(increase ? 0.5f : -0.5f);
            break;
        case 6u:
            if (increase) {
                ResetPreviewView(state);
            } else {
                FocusSelectedPreviewObject(state);
            }
            break;
        default:
            break;
    }
}

float StoneHeight(int x, int y) noexcept {
    constexpr int dimension = 64;
    const int wrappedX = (x % dimension + dimension) % dimension;
    const int wrappedY = (y % dimension + dimension) % dimension;
    const float fx = static_cast<float>(wrappedX);
    const float fy = static_cast<float>(wrappedY);
    const float broad = std::sin(fx * 0.31f + std::sin(fy * 0.17f)) *
                        std::cos(fy * 0.27f - fx * 0.09f);
    const float grain = std::sin((fx + fy) * 1.13f) * std::cos((fx - fy) * 0.83f);
    return 0.5f + 0.27f * broad + 0.12f * grain;
}

std::uint8_t ToByte(float value) noexcept {
    return static_cast<std::uint8_t>(std::clamp(value, 0.0f, 255.0f) + 0.5f);
}

std::array<TexturePtr, 3> CreateStoneMaps() {
    constexpr std::uint32_t dimension = 64;
    constexpr std::size_t pixelCount = dimension * dimension;
    std::vector<std::uint8_t> albedo(pixelCount * 4u);
    std::vector<std::uint8_t> normal(pixelCount * 4u);
    std::vector<std::uint8_t> metallicRoughness(pixelCount * 4u);
    for (std::uint32_t y = 0; y < dimension; ++y) {
        for (std::uint32_t x = 0; x < dimension; ++x) {
            const std::size_t pixel = static_cast<std::size_t>(y) * dimension + x;
            const float height = StoneHeight(static_cast<int>(x), static_cast<int>(y));
            const float grain = std::sin(static_cast<float>(x * 7u + y * 11u) * 0.37f);
            albedo[pixel * 4u + 0u] = ToByte(70.0f + 80.0f * height + 9.0f * grain);
            albedo[pixel * 4u + 1u] = ToByte(68.0f + 77.0f * height + 8.0f * grain);
            albedo[pixel * 4u + 2u] = ToByte(64.0f + 75.0f * height + 7.0f * grain);
            albedo[pixel * 4u + 3u] = 255u;

            const float slopeX = (StoneHeight(static_cast<int>(x) + 1, static_cast<int>(y)) -
                                  StoneHeight(static_cast<int>(x) - 1, static_cast<int>(y))) * 3.4f;
            const float slopeY = (StoneHeight(static_cast<int>(x), static_cast<int>(y) + 1) -
                                  StoneHeight(static_cast<int>(x), static_cast<int>(y) - 1)) * 3.4f;
            const auto n = EnginePreview::EngineCore::Math::Vector3{-slopeX, -slopeY, 1.0f}.Normalized();
            normal[pixel * 4u + 0u] = ToByte((n.x * 0.5f + 0.5f) * 255.0f);
            normal[pixel * 4u + 1u] = ToByte((n.y * 0.5f + 0.5f) * 255.0f);
            normal[pixel * 4u + 2u] = ToByte((n.z * 0.5f + 0.5f) * 255.0f);
            normal[pixel * 4u + 3u] = 255u;

            metallicRoughness[pixel * 4u + 0u] = 255u;
            metallicRoughness[pixel * 4u + 1u] = ToByte(190.0f + 55.0f * height);
            metallicRoughness[pixel * 4u + 2u] = 8u;
            metallicRoughness[pixel * 4u + 3u] = 255u;
        }
    }
    return {
        std::make_shared<Texture2D>(dimension, dimension, std::move(albedo), TextureColorSpace::SRGB),
        std::make_shared<Texture2D>(dimension, dimension, std::move(normal), TextureColorSpace::Linear),
        std::make_shared<Texture2D>(dimension, dimension, std::move(metallicRoughness),
                                    TextureColorSpace::Linear),
    };
}

bool InitializePreviewScene(ActivityState& state) {
    using EnginePreview::EngineCore::Geometry::PrimitiveGenerator;
    using EnginePreview::EngineCore::Lighting::DirectionalLight;
    using EnginePreview::EngineCore::Lighting::PointLight;
    using EnginePreview::EngineCore::Lighting::SpotLight;

    Scene& scene = state.engine.Scenes().CreateScene("PBR Material Preview");
    state.previewScenes[kMaterialPreviewScene] = &scene;
    SceneObject* const root = scene.Graph().AddObject("Scene Root");
    if (root == nullptr) {
        return false;
    }
    SceneObject* const goldSphere = scene.Graph().AddObject("Metallic Gold Sphere", root);
    SceneObject* const stoneSphere = scene.Graph().AddObject("Rough Stone Sphere", root);
    SceneObject* const metalCube = scene.Graph().AddObject("Reflective Metal Cube", root);
    SceneObject* const floor = scene.Graph().AddObject("Shadow Receiving Floor", root);
    if (goldSphere == nullptr || stoneSphere == nullptr || metalCube == nullptr || floor == nullptr) {
        return false;
    }

    MaterialPtr gold = std::make_shared<Material>(EnginePreview::EngineCore::Math::Vector3{0.92f, 0.48f, 0.12f});
    gold->metallic = 1.0f;
    gold->roughness = 0.19f;
    MaterialPtr stone = std::make_shared<Material>(EnginePreview::EngineCore::Math::Vector3{1.0f, 1.0f, 1.0f});
    stone->metallic = 0.02f;
    stone->roughness = 0.88f;
    const auto stoneMaps = CreateStoneMaps();
    stone->baseColorTexture = stoneMaps[0];
    stone->normalTexture = stoneMaps[1];
    stone->metallicRoughnessTexture = stoneMaps[2];
    MaterialPtr silver = std::make_shared<Material>(EnginePreview::EngineCore::Math::Vector3{0.74f, 0.82f, 0.96f});
    silver->metallic = 0.96f;
    silver->roughness = 0.11f;
    MaterialPtr ground = std::make_shared<Material>(EnginePreview::EngineCore::Math::Vector3{0.19f, 0.22f, 0.29f});
    ground->metallic = 0.0f;
    ground->roughness = 0.94f;

    state.previewMaterials = {gold, stone, silver};
    const auto previewSphereMesh = PrimitiveGenerator::Sphere(32, 20);
    goldSphere->SetMesh(previewSphereMesh);
    goldSphere->SetMaterial(gold);
    goldSphere->GetTransform().SetPosition({-1.42f, -0.02f, 0.0f});
    goldSphere->GetTransform().SetScale({1.25f, 1.25f, 1.25f});
    stoneSphere->SetMesh(previewSphereMesh);
    stoneSphere->SetMaterial(stone);
    stoneSphere->GetTransform().SetPosition({0.0f, -0.02f, 0.0f});
    stoneSphere->GetTransform().SetScale({1.25f, 1.25f, 1.25f});
    metalCube->SetMesh(PrimitiveGenerator::Cube());
    metalCube->SetMaterial(silver);
    metalCube->GetTransform().SetPosition({1.42f, -0.02f, 0.0f});
    metalCube->GetTransform().SetScale({1.15f, 1.15f, 1.15f});
    floor->SetMesh(PrimitiveGenerator::Plane());
    floor->SetMaterial(ground);
    floor->GetTransform().SetPosition({0.0f, -0.81f, 0.0f});
    floor->GetTransform().SetScale({9.0f, 1.0f, 6.0f});

    auto& lights = scene.Lights();
    lights.ambientColor = {0.36f, 0.42f, 0.56f};
    lights.ambientIntensity = 0.16f;
    lights.environmentColor = {0.86f, 0.91f, 1.0f};
    lights.environmentIntensity = 0.68f;
    lights.imageBasedLightingStrength = 0.75f;
    constexpr std::uint32_t environmentWidth = 64;
    constexpr std::uint32_t environmentHeight = 32;
    std::vector<std::uint8_t> environmentPixels(environmentWidth * environmentHeight * 4u);
    for (std::uint32_t y = 0; y < environmentHeight; ++y) {
        for (std::uint32_t x = 0; x < environmentWidth; ++x) {
            const float horizon = static_cast<float>(y) / static_cast<float>(environmentHeight - 1u);
            const bool brightPanel = x >= 38u && x <= 45u && y >= 12u && y <= 19u;
            const std::size_t pixel = (static_cast<std::size_t>(y) * environmentWidth + x) * 4u;
            environmentPixels[pixel + 0u] = brightPanel ? 255u : static_cast<std::uint8_t>(55u + 45u * horizon);
            environmentPixels[pixel + 1u] = brightPanel ? 238u : static_cast<std::uint8_t>(92u + 52u * horizon);
            environmentPixels[pixel + 2u] = brightPanel ? 205u : static_cast<std::uint8_t>(152u + 65u * horizon);
            environmentPixels[pixel + 3u] = 255u;
        }
    }
    lights.environmentTexture = std::make_shared<Texture2D>(
        environmentWidth, environmentHeight, std::move(environmentPixels), TextureColorSpace::SRGB);
    lights.AddDirectionalLight({{0.38f, -1.0f, 0.28f}, {1.0f, 0.90f, 0.76f}, 4.0f, true});
    lights.AddPointLight({{1.6f, 1.3f, 2.1f}, {0.35f, 0.60f, 1.0f}, 32.0f, 8.0f});
    lights.AddSpotLight({{-2.1f, 2.4f, 2.6f}, {0.36f, -0.66f, -0.70f},
                         {1.0f, 0.42f, 0.20f}, 15.0f, 8.0f, 17.0f, 29.0f});

    state.previewCubeId = metalCube->Id();
    state.previewObjectIds = {goldSphere->Id(), stoneSphere->Id(), metalCube->Id()};
    Camera& perspectiveCamera = scene.ActiveCamera();
    perspectiveCamera.SetProjection(EnginePreview::EngineCore::Scene::ProjectionType::Perspective);
    perspectiveCamera.SetVerticalFieldOfViewDegrees(58.0f);
    perspectiveCamera.SetClippingPlanes(0.1f, 100.0f);
    perspectiveCamera.SetOrbitTarget({0.0f, -0.16f, 0.0f});
    perspectiveCamera.SetOrbitDistance(7.4f);

    Camera* const orthographicCamera = scene.AddCamera();
    if (orthographicCamera == nullptr) {
        return false;
    }
    orthographicCamera->SetProjection(EnginePreview::EngineCore::Scene::ProjectionType::Orthographic);
    orthographicCamera->SetOrthographicHeight(8.6f);
    orthographicCamera->SetClippingPlanes(0.1f, 100.0f);
    orthographicCamera->SetOrbitTarget({0.0f, -0.16f, 0.0f});
    orthographicCamera->SetOrbitDistance(12.0f);

    CaptureCameraHomes(state, kMaterialPreviewScene, scene);
    scene.SetUpdateCallback([](Scene& updatedScene, double deltaSeconds, void* context) noexcept {
        auto* const activity = static_cast<ActivityState*>(context);
        if (activity == nullptr) {
            return;
        }
        const float animationDelta = std::clamp(static_cast<float>(deltaSeconds), 0.0f, 0.1f);
        constexpr float speed = 0.52f;
        constexpr float twoPi = 6.28318530717958647692f;
        activity->animationTimeSeconds = std::remainder(
            activity->animationTimeSeconds + animationDelta, twoPi);
        activity->cubeRotationRadians = std::remainder(
            activity->cubeRotationRadians + animationDelta * speed, twoPi);
        SceneObject* const animatedCube = updatedScene.Graph().FindObject(activity->previewCubeId);
        if (animatedCube != nullptr) {
            const auto yaw = EnginePreview::EngineCore::Math::Quaternion::FromAxisAngle(
                {0.0f, 1.0f, 0.0f}, activity->cubeRotationRadians);
            const auto pitch = EnginePreview::EngineCore::Math::Quaternion::FromAxisAngle(
                {1.0f, 0.0f, 0.0f}, activity->cubeRotationRadians * 0.63f);
            animatedCube->GetTransform().SetRotation(yaw * pitch);
        }
        auto& sceneLights = updatedScene.Lights();
        if (sceneLights.PointLightCount() > 0) {
            auto& point = sceneLights.PointLightAt(0);
            point.position.x = 1.35f + 0.75f * std::sin(activity->animationTimeSeconds);
            point.position.y = 1.25f + 0.25f * std::sin(activity->animationTimeSeconds * 1.7f);
            point.position.z = 2.1f + 0.3f * std::cos(activity->animationTimeSeconds);
        }
    }, &state);
    return true;
}

bool InitializeEarthScene(ActivityState& state) {
    using EnginePreview::EngineCore::Lighting::DirectionalLight;

    Scene& scene = state.engine.Scenes().CreateScene("Earth Planet Preview");
    state.previewScenes[kEarthPreviewScene] = &scene;
    SceneObject* const earth = scene.Graph().AddObject("Procedural Earth");
    SceneObject* const atmosphere = scene.Graph().AddObject("Blue Atmosphere");
    if (earth == nullptr || atmosphere == nullptr) {
        return false;
    }

    MaterialPtr earthMaterial = std::make_shared<Material>();
    earthMaterial->baseColorTexture = PlanetSurfaceGenerator::CreateProceduralEarthTexture(256u, 128u);
    earthMaterial->metallic = 0.02f;
    earthMaterial->roughness = 0.62f;
    earth->SetMesh(PlanetSurfaceGenerator::GenerateSphere(2.0f, 48u, 24u));
    earth->SetMaterial(earthMaterial);

    MaterialPtr atmosphereMaterial = std::make_shared<Material>(
        EnginePreview::EngineCore::Math::Vector3{0.045f, 0.20f, 0.72f}, 0.62f);
    atmosphereMaterial->atmosphere = true;
    atmosphereMaterial->roughness = 1.0f;
    atmosphere->SetMesh(PlanetSurfaceGenerator::GenerateSphere(2.085f, 48u, 24u));
    atmosphere->SetMaterial(atmosphereMaterial);
    state.earthObjectId = earth->Id();
    state.earthAtmosphereId = atmosphere->Id();
    state.earthMaterials = {earthMaterial, nullptr, nullptr};

    auto& lights = scene.Lights();
    lights.ambientColor = {0.14f, 0.24f, 0.43f};
    lights.ambientIntensity = 0.24f;
    lights.environmentColor = {0.30f, 0.47f, 0.82f};
    lights.environmentIntensity = 0.35f;
    lights.imageBasedLightingStrength = 0.45f;
    lights.AddDirectionalLight({{0.38f, -0.32f, -0.86f}, {1.0f, 0.91f, 0.76f}, 3.8f, false});

    Camera& perspectiveCamera = scene.ActiveCamera();
    perspectiveCamera.SetVerticalFieldOfViewDegrees(46.0f);
    perspectiveCamera.SetClippingPlanes(0.1f, 100.0f);
    perspectiveCamera.SetOrbitTarget({0.0f, 0.0f, 0.0f});
    perspectiveCamera.SetOrbitDistance(7.6f);
    Camera* const orthographicCamera = scene.AddCamera();
    if (orthographicCamera == nullptr) {
        return false;
    }
    orthographicCamera->SetProjection(EnginePreview::EngineCore::Scene::ProjectionType::Orthographic);
    orthographicCamera->SetOrthographicHeight(5.4f);
    orthographicCamera->SetClippingPlanes(0.1f, 100.0f);
    orthographicCamera->SetOrbitTarget({0.0f, 0.0f, 0.0f});
    orthographicCamera->SetOrbitDistance(8.0f);
    CaptureCameraHomes(state, kEarthPreviewScene, scene);

    scene.SetUpdateCallback([](Scene& updatedScene, double deltaSeconds, void* context) noexcept {
        auto* const activity = static_cast<ActivityState*>(context);
        if (activity == nullptr) {
            return;
        }
        constexpr float twoPi = 6.28318530717958647692f;
        activity->earthRotationRadians = std::remainder(
            activity->earthRotationRadians + std::clamp(static_cast<float>(deltaSeconds), 0.0f, 0.1f) * 0.12f,
            twoPi);
        const auto rotation = EnginePreview::EngineCore::Math::Quaternion::FromAxisAngle(
            {0.0f, 1.0f, 0.0f}, activity->earthRotationRadians);
        if (SceneObject* const globe = updatedScene.Graph().FindObject(activity->earthObjectId)) {
            globe->GetTransform().SetRotation(rotation);
        }
        if (SceneObject* const shell = updatedScene.Graph().FindObject(activity->earthAtmosphereId)) {
            shell->GetTransform().SetRotation(rotation);
        }
    }, &state);
    return true;
}

bool InitializeTerrainScene(ActivityState& state) {
    using EnginePreview::EngineCore::Lighting::DirectionalLight;

    Scene& scene = state.engine.Scenes().CreateScene("Terrain Tile Preview");
    state.previewScenes[kTerrainPreviewScene] = &scene;
    SceneObject* const terrain = scene.Graph().AddObject("Streamed Terrain Tile");
    if (terrain == nullptr) {
        return false;
    }
    const TerrainHeightmap heightmap = TerrainHeightmap::GenerateProcedural(128u, 128u);
    EnginePreview::EngineCore::Geometry::TerrainTileConfig tile{};
    tile.width = 7.0f;
    tile.depth = 7.0f;
    tile.elevationScale = 2.4f;
    tile.elevationOffset = -0.12f;
    tile.textureRepeat = 5.0f;
    tile.tileX = 1u;
    tile.tileZ = 1u;
    tile.tilesAcross = 4u;
    tile.tilesDeep = 4u;
    state.terrainLodMeshes = TerrainMeshGenerator::GenerateLodMeshes(
        heightmap, tile, {48u, 24u, 12u});
    for (const MeshPtr& mesh : state.terrainLodMeshes) {
        if (mesh == nullptr) {
            return false;
        }
    }
    state.terrainLodLevel = 0u;
    state.terrainLodSelected = true;
    state.terrainObjectId = terrain->Id();
    terrain->SetMesh(state.terrainLodMeshes[0]);
    MaterialPtr terrainMaterial = std::make_shared<Material>(
        EnginePreview::EngineCore::Math::Vector3{1.0f, 1.0f, 1.0f});
    terrainMaterial->baseColorTexture = TerrainMeshGenerator::CreateProceduralTerrainTexture(64u, 64u);
    terrainMaterial->metallic = 0.0f;
    terrainMaterial->roughness = 0.92f;
    terrain->SetMaterial(terrainMaterial);
    state.terrainMaterials = {terrainMaterial, nullptr, nullptr};

    auto& lights = scene.Lights();
    lights.ambientColor = {0.29f, 0.34f, 0.25f};
    lights.ambientIntensity = 0.30f;
    lights.environmentColor = {0.73f, 0.84f, 0.67f};
    lights.environmentIntensity = 0.26f;
    lights.imageBasedLightingStrength = 0.20f;
    lights.AddDirectionalLight({{0.38f, -1.0f, 0.24f}, {1.0f, 0.95f, 0.84f}, 3.4f, false});

    Camera& camera = scene.ActiveCamera();
    camera.SetVerticalFieldOfViewDegrees(52.0f);
    camera.SetClippingPlanes(0.1f, 100.0f);
    camera.SetOrbitTarget({0.0f, 0.0f, 0.0f});
    camera.SetOrbitDistance(8.2f);
    camera.Orbit(0.12f, -0.24f);
    Camera* const orthographicCamera = scene.AddCamera();
    if (orthographicCamera == nullptr) {
        return false;
    }
    orthographicCamera->SetProjection(EnginePreview::EngineCore::Scene::ProjectionType::Orthographic);
    orthographicCamera->SetOrthographicHeight(8.0f);
    orthographicCamera->SetClippingPlanes(0.1f, 100.0f);
    orthographicCamera->SetOrbitTarget({0.0f, 0.0f, 0.0f});
    orthographicCamera->SetOrbitDistance(9.0f);
    orthographicCamera->Orbit(0.12f, -0.24f);
    CaptureCameraHomes(state, kTerrainPreviewScene, scene);
    return true;
}

bool InitializeVehicleScene(ActivityState& state) {
    using EnginePreview::EngineCore::Geometry::PrimitiveGenerator;
    using EnginePreview::EngineCore::Lighting::DirectionalLight;
    using EnginePreview::EngineCore::Math::Vector3;

    Scene& scene = state.engine.Scenes().CreateScene("Vehicle Drive Preview");
    state.previewScenes[kVehiclePreviewScene] = &scene;

    MaterialPtr groundMaterial = std::make_shared<Material>(Vector3{0.24f, 0.29f, 0.22f});
    groundMaterial->roughness = 0.96f;
    MaterialPtr roadMaterial = std::make_shared<Material>(Vector3{0.075f, 0.09f, 0.12f});
    roadMaterial->roughness = 0.90f;
    MaterialPtr markingMaterial = std::make_shared<Material>(Vector3{0.93f, 0.75f, 0.30f});
    markingMaterial->metallic = 0.05f;
    markingMaterial->roughness = 0.62f;

    SceneObject* const ground = scene.Graph().AddObject("Ground Plane");
    SceneObject* const road = scene.Graph().AddObject("Test Track");
    if (ground == nullptr || road == nullptr) {
        return false;
    }
    ground->SetMesh(PrimitiveGenerator::Plane());
    ground->SetMaterial(groundMaterial);
    ground->GetTransform().SetPosition({0.0f, -0.035f, 0.0f});
    ground->GetTransform().SetScale({48.0f, 1.0f, 120.0f});
    road->SetMesh(PrimitiveGenerator::Plane());
    road->SetMaterial(roadMaterial);
    road->GetTransform().SetScale({5.6f, 1.0f, 100.0f});

    const MeshPtr markingMesh = PrimitiveGenerator::Cube();
    SceneObject* const leftEdge = scene.Graph().AddObject("Left Road Edge");
    SceneObject* const rightEdge = scene.Graph().AddObject("Right Road Edge");
    if (leftEdge == nullptr || rightEdge == nullptr) {
        return false;
    }
    for (SceneObject* const edge : {leftEdge, rightEdge}) {
        edge->SetMesh(markingMesh);
        edge->SetMaterial(markingMaterial);
        edge->GetTransform().SetPosition({0.0f, 0.015f, 0.0f});
        edge->GetTransform().SetScale({0.075f, 0.018f, 100.0f});
    }
    leftEdge->GetTransform().SetPosition({-2.67f, 0.012f, 0.0f});
    rightEdge->GetTransform().SetPosition({2.67f, 0.012f, 0.0f});
    for (int index = 0; index < 14; ++index) {
        SceneObject* const marker = scene.Graph().AddObject("Center Line Marker");
        if (marker == nullptr) {
            return false;
        }
        marker->SetMesh(markingMesh);
        marker->SetMaterial(markingMaterial);
        marker->GetTransform().SetPosition({0.0f, 0.012f,
            -34.0f + static_cast<float>(index) * 5.0f});
        marker->GetTransform().SetScale({0.09f, 0.018f, 2.2f});
    }

    state.vehicleLodModels[0] = VehicleModel::ProceduralHighDetail();
    state.vehicleLodModels[1] = VehicleModel::ProceduralLowPoly();
    EnginePreview::EngineCore::VehicleSystem::VehicleConfig vehicleConfig{};
    vehicleConfig.tuning.massKilograms = 1280.0f;
    vehicleConfig.tuning.engineForceNewtons = 10500.0f;
    vehicleConfig.tuning.brakeForceNewtons = 19000.0f;
    vehicleConfig.tuning.maximumForwardSpeed = 27.0f;
    vehicleConfig.tuning.maximumReverseSpeed = 8.0f;
    vehicleConfig.driveMode = VehicleDriveMode::Wheeled;
    if (!state.vehicle.Initialize(scene.Graph(), vehicleConfig,
                                  state.vehicleLodModels[1], "Player Vehicle")) {
        return false;
    }
    state.vehicleMaterials = {state.vehicle.Model().bodyMaterial, nullptr, nullptr};
    state.vehicleLodLevel = 1u;
    state.vehicleLodOverride = -1;

    auto& lights = scene.Lights();
    lights.ambientColor = {0.38f, 0.43f, 0.50f};
    lights.ambientIntensity = 0.28f;
    lights.environmentColor = {0.72f, 0.83f, 0.96f};
    lights.environmentIntensity = 0.32f;
    lights.imageBasedLightingStrength = 0.24f;
    lights.AddDirectionalLight({{0.32f, -1.0f, -0.42f},
                                {1.0f, 0.94f, 0.82f}, 3.0f, false});

    Camera& camera = scene.ActiveCamera();
    camera.SetVerticalFieldOfViewDegrees(52.0f);
    camera.SetClippingPlanes(0.1f, 160.0f);
    camera.SetOrbitTarget({0.0f, 0.94f, 0.0f});
    camera.SetOrbitDistance(8.6f);
    camera.Orbit(0.0f, -0.20f);
    Camera* const orthographicCamera = scene.AddCamera();
    if (orthographicCamera == nullptr) {
        return false;
    }
    orthographicCamera->SetProjection(EnginePreview::EngineCore::Scene::ProjectionType::Orthographic);
    orthographicCamera->SetOrthographicHeight(7.5f);
    orthographicCamera->SetClippingPlanes(0.1f, 160.0f);
    orthographicCamera->SetOrbitTarget({0.0f, 0.94f, 0.0f});
    orthographicCamera->SetOrbitDistance(10.0f);
    orthographicCamera->Orbit(0.0f, -0.20f);
    CaptureCameraHomes(state, kVehiclePreviewScene, scene);
    scene.Graph().UpdateWorldTransforms();
    state.vehicleFollowCamera.SetWorldOffset({0.0f, 0.94f, 0.0f});
    state.vehicleFollowCamera.SetEnabled(true, scene.ActiveCamera(), state.vehicle);
    scene.SetUpdateCallback([](Scene&, double deltaSeconds, void* context) noexcept {
        auto* const activity = static_cast<ActivityState*>(context);
        if (activity != nullptr) {
            activity->vehicle.Update(deltaSeconds);
        }
    }, &state);
    return true;
}

void StopVfxLoopEffect(ActivityState& state, std::size_t index) {
    if (index >= state.vfxLoopEffects.size()) {
        return;
    }
    if (state.vfxLoopEffects[index] != 0u) {
        state.vfx.Stop(state.vfxLoopEffects[index], true);
        state.vfxLoopEffects[index] = 0;
    }
}

void StartVfxLoopEffect(ActivityState& state, std::size_t index) {
    if (index >= kVfxLoopTypes.size() ||
        state.vfxEffectAnchors[index] == 0u) {
        return;
    }
    StopVfxLoopEffect(state, index);
    VfxSpawnDesc desc{};
    desc.type = kVfxLoopTypes[index];
    desc.attachTo = state.vfxEffectAnchors[index];
    desc.loop = 1;
    if (desc.type == VfxEffectType::SmokeHeavy) {
        desc.scale = 1.20f;
        desc.intensity = 0.90f;
    } else if (desc.type == VfxEffectType::SmokeLight) {
        desc.scale = 1.35f;
        desc.intensity = 0.75f;
    } else if (desc.type == VfxEffectType::Dust) {
        desc.scale = 1.15f;
    } else if (desc.type == VfxEffectType::Sparks) {
        desc.scale = 1.10f;
        desc.intensity = 1.10f;
    }
    state.vfxLoopEffects[index] = state.vfx.Spawn(desc);
}

void TriggerVfxExplosion(ActivityState& state) {
    state.vfxAutoExplosionCountdown = -1.0f;
    VfxSpawnDesc explosion{};
    explosion.type = VfxEffectType::Explosion;
    explosion.attachTo = state.vfxExplosionAnchorId;
    explosion.scale = 1.10f;
    explosion.intensity = 1.15f;
    if (state.previewScene != nullptr) {
        const SceneObject* const anchor =
            state.previewScene->Graph().FindObject(state.vfxExplosionAnchorId);
        if (anchor != nullptr) {
            explosion.position = anchor->WorldMatrix().TransformPoint({});
        }
    }
    if (state.vfxExplosionId != 0u) {
        state.vfx.Stop(state.vfxExplosionId, true);
    }
    state.vfxExplosionId = state.vfx.Spawn(explosion);
}

void StopVfxSceneEffects(ActivityState& state) {
    state.vfxSceneRunning = false;
    state.vfxAutoExplosionCountdown = -1.0f;
    state.vfxExplosionId = 0;
    for (std::size_t index = 0; index < state.vfxLoopEffects.size(); ++index) {
        state.vfxLoopEffects[index] = 0;
    }
    state.vfx.StopAll(true);
}

void StartVfxScene(ActivityState& state) {
    StopVfxSceneEffects(state);
    state.vfxAnimationTimeSeconds = 0.0f;
    state.vfxSceneRunning = true;
    state.vfxAutoExplosionCountdown = 0.80f;
    for (std::size_t index = 0; index < kVfxLoopEffectCount; ++index) {
        StartVfxLoopEffect(state, index);
    }
}

void ApplyVfxGpuSupport(ActivityState& state, bool supported) {
    VfxQualityProfile profile = state.vfx.QualityProfile();
    if (profile.gpuSimulation == supported) {
        return;
    }
    const bool restart = state.activePreviewSceneIndex == kVfxPreviewScene;
    if (restart) {
        StopVfxSceneEffects(state);
    }
    profile.gpuSimulation = supported;
    state.vfx.SetQualityProfile(profile);
    if (restart) {
        StartVfxScene(state);
    }
}

bool InitializeVfxScene(ActivityState& state) {
    using EnginePreview::EngineCore::Geometry::PrimitiveGenerator;
    using EnginePreview::EngineCore::Lighting::DirectionalLight;
    using EnginePreview::EngineCore::Lighting::PointLight;
    using EnginePreview::EngineCore::Math::Vector3;

    Scene& scene = state.engine.Scenes().CreateScene("Visual Effects Preview");
    state.previewScenes[kVfxPreviewScene] = &scene;

    MaterialPtr floorMaterial = std::make_shared<Material>(Vector3{0.16f, 0.18f, 0.20f});
    floorMaterial->roughness = 0.94f;
    MaterialPtr baseMaterial = std::make_shared<Material>(Vector3{0.28f, 0.30f, 0.34f});
    baseMaterial->metallic = 0.45f;
    baseMaterial->roughness = 0.58f;
    MaterialPtr markerMaterial = std::make_shared<Material>(Vector3{0.95f, 0.38f, 0.08f});
    markerMaterial->metallic = 0.15f;
    markerMaterial->roughness = 0.36f;
    state.vfxMaterials = {floorMaterial, baseMaterial, markerMaterial};

    SceneObject* const floor = scene.Graph().AddObject("VFX Ground");
    if (floor == nullptr) {
        return false;
    }
    floor->SetMesh(PrimitiveGenerator::Plane());
    floor->SetMaterial(floorMaterial);
    floor->GetTransform().SetPosition({0.0f, -0.03f, 0.0f});
    floor->GetTransform().SetScale({34.0f, 1.0f, 34.0f});

    constexpr std::array<Vector3, kVfxLoopEffectCount> anchorPositions{{
        {-4.4f, 0.45f, 0.0f},
        {-2.3f, 0.48f, -0.8f},
        {-0.5f, 0.42f, -1.0f},
        {1.5f, 0.28f, 0.2f},
        {3.8f, 0.45f, 0.0f},
    }};
    constexpr std::array<const char*, kVfxLoopEffectCount> anchorNames{{
        "Fire Emitter", "Dense Smoke Emitter", "Light Smoke Emitter",
        "Dust Emitter", "Spark Emitter",
    }};
    for (std::size_t index = 0; index < kVfxLoopEffectCount; ++index) {
        SceneObject* const anchor = scene.Graph().AddObject(anchorNames[index]);
        SceneObject* const base = scene.Graph().AddObject("Emitter Base");
        if (anchor == nullptr || base == nullptr) {
            return false;
        }
        anchor->GetTransform().SetPosition(anchorPositions[index]);
        state.vfxEffectAnchors[index] = anchor->Id();
        base->SetMesh(PrimitiveGenerator::Cylinder());
        base->SetMaterial(baseMaterial);
        base->GetTransform().SetPosition(
            {anchorPositions[index].x, 0.12f, anchorPositions[index].z});
        base->GetTransform().SetScale({0.58f, 0.24f, 0.58f});
    }

    SceneObject* const explosionAnchor = scene.Graph().AddObject("Explosion Anchor");
    if (explosionAnchor == nullptr) {
        return false;
    }
    explosionAnchor->SetMesh(PrimitiveGenerator::Sphere(24, 16));
    explosionAnchor->SetMaterial(markerMaterial);
    explosionAnchor->GetTransform().SetPosition({0.0f, 1.0f, 3.5f});
    explosionAnchor->GetTransform().SetScale({0.35f, 0.35f, 0.35f});
    state.vfxExplosionAnchorId = explosionAnchor->Id();

    auto& lights = scene.Lights();
    lights.ambientColor = {0.30f, 0.35f, 0.45f};
    lights.ambientIntensity = 0.24f;
    lights.environmentColor = {0.55f, 0.70f, 0.95f};
    lights.environmentIntensity = 0.30f;
    lights.imageBasedLightingStrength = 0.28f;
    lights.AddDirectionalLight({{0.32f, -1.0f, 0.24f},
                                {1.0f, 0.94f, 0.84f}, 3.2f, false});
    lights.AddPointLight({{0.0f, 2.5f, 3.5f}, {1.0f, 0.52f, 0.22f}, 10.0f, 9.0f});

    Camera& camera = scene.ActiveCamera();
    camera.SetVerticalFieldOfViewDegrees(58.0f);
    camera.SetClippingPlanes(0.1f, 100.0f);
    camera.SetOrbitTarget({0.0f, 1.2f, 0.4f});
    camera.SetOrbitDistance(13.5f);
    camera.Orbit(0.0f, -0.18f);
    Camera* const orthographicCamera = scene.AddCamera();
    if (orthographicCamera == nullptr) {
        return false;
    }
    orthographicCamera->SetProjection(
        EnginePreview::EngineCore::Scene::ProjectionType::Orthographic);
    orthographicCamera->SetOrthographicHeight(10.0f);
    orthographicCamera->SetClippingPlanes(0.1f, 100.0f);
    orthographicCamera->SetOrbitTarget({0.0f, 1.2f, 0.4f});
    orthographicCamera->SetOrbitDistance(14.0f);
    orthographicCamera->Orbit(0.0f, -0.18f);
    CaptureCameraHomes(state, kVfxPreviewScene, scene);
    scene.SetUpdateCallback([](Scene& updatedScene, double deltaSeconds, void* context) noexcept {
        auto* const activity = static_cast<ActivityState*>(context);
        if (activity == nullptr) {
            return;
        }
        constexpr float twoPi = 6.28318530717958647692f;
        activity->vfxAnimationTimeSeconds = std::remainder(
            activity->vfxAnimationTimeSeconds +
                std::clamp(static_cast<float>(deltaSeconds), 0.0f, 0.1f),
            twoPi);
        SceneObject* const anchor =
            updatedScene.Graph().FindObject(activity->vfxExplosionAnchorId);
        if (anchor != nullptr) {
            anchor->GetTransform().SetPosition({
                0.0f,
                1.0f + 0.25f * std::sin(activity->vfxAnimationTimeSeconds * 1.7f),
                3.5f,
            });
            anchor->GetTransform().SetRotation(
                EnginePreview::EngineCore::Math::Quaternion::FromAxisAngle(
                    {0.0f, 1.0f, 0.0f}, activity->vfxAnimationTimeSeconds * 0.5f));
        }
    }, &state);
    return true;
}

void UpdateVfxScene(ActivityState& state, double deltaSeconds) {
    if (state.activePreviewSceneIndex != kVfxPreviewScene ||
        state.previewScene == nullptr) {
        return;
    }
    if (state.vfxSceneRunning && state.vfxAutoExplosionCountdown >= 0.0f) {
        state.vfxAutoExplosionCountdown -= static_cast<float>(deltaSeconds);
        if (state.vfxAutoExplosionCountdown <= 0.0f) {
            TriggerVfxExplosion(state);
        }
    }
    const Camera& camera = state.previewScene->ActiveCamera();
    VfxView view{};
    view.cameraPosition = camera.GetTransform().Position();
    view.cameraRight = camera.Right();
    view.cameraUp = camera.Up();
    state.vfx.Update(deltaSeconds, &state.previewScene->Graph(), view);
}

void UpdateVehicleLod(ActivityState& state) noexcept {
    if (state.previewScene == nullptr || state.activePreviewSceneIndex != kVehiclePreviewScene ||
        !state.vehicle.IsInitialized()) {
        return;
    }
    std::size_t level = 1u;
    if (state.vehicleLodOverride >= 0) {
        level = static_cast<std::size_t>(state.vehicleLodOverride);
    } else {
        EnginePreview::EngineCore::Math::Vector3 vehiclePosition{};
        EnginePreview::EngineCore::Math::Quaternion vehicleRotation{};
        if (!state.vehicle.WorldPose(vehiclePosition, vehicleRotation)) {
            return;
        }
        const float distance =
            (state.previewScene->ActiveCamera().GetTransform().Position() - vehiclePosition).Length();
        level = distance < 8.5f ? 0u : 1u;
    }
    if (level >= state.vehicleLodModels.size() || level == state.vehicleLodLevel) {
        return;
    }
    if (state.vehicle.SetModel(state.vehicleLodModels[level])) {
        state.vehicleLodLevel = level;
        state.vehicleMaterials[0] = state.vehicle.Model().bodyMaterial;
    }
}

void UpdateTerrainLod(ActivityState& state) noexcept {
    if (state.previewScene == nullptr || state.activePreviewSceneIndex != kTerrainPreviewScene) {
        return;
    }
    SceneObject* const terrain = state.previewScene->Graph().FindObject(state.terrainObjectId);
    if (terrain == nullptr || state.terrainLodMeshes[0] == nullptr) {
        return;
    }
    const EnginePreview::EngineCore::Math::Vector3 center = terrain->WorldMatrix().TransformPoint({});
    const float distance = (state.previewScene->ActiveCamera().GetTransform().Position() - center).Length();
    constexpr std::array<float, 2> thresholds{10.0f, 18.0f};
    const std::size_t level = TerrainMeshGenerator::SelectLodLevel(distance, thresholds);
    if (!state.terrainLodSelected || state.terrainLodLevel != level) {
        terrain->SetMesh(state.terrainLodMeshes[level]);
        state.terrainLodLevel = level;
        state.terrainLodSelected = true;
    }
}

void UpdatePreviewCameraAspect(ActivityState& state, const android_app* app) noexcept {
    if (app == nullptr || app->window == nullptr) {
        return;
    }
    const std::int32_t width = ANativeWindow_getWidth(app->window);
    const std::int32_t height = ANativeWindow_getHeight(app->window);
    if (width > 0 && height > 0) {
        const float aspectRatio = static_cast<float>(width) / static_cast<float>(height);
        for (Scene* const scene : state.previewScenes) {
            if (scene == nullptr) {
                continue;
            }
            for (std::size_t index = 0; index < scene->CameraCount(); ++index) {
                Camera* const camera = scene->CameraAt(index);
                if (camera != nullptr) {
                    camera->SetAspectRatio(aspectRatio);
                }
            }
        }
    }
}

void UpdateVehicleTouchViewport(ActivityState& state, const android_app* app) noexcept {
    if (app == nullptr || app->window == nullptr ||
        state.activePreviewSceneIndex != kVehiclePreviewScene) {
        return;
    }
    const std::int32_t width = ANativeWindow_getWidth(app->window);
    const std::int32_t height = ANativeWindow_getHeight(app->window);
    if (width > 0 && height > 0) {
        state.vehicleTouchController.SetViewport(static_cast<float>(width),
                                                  static_cast<float>(height));
    }
}

void SyncVehicleTouchInput(ActivityState& state) noexcept {
    if (state.activePreviewSceneIndex == kVehiclePreviewScene && state.vehicle.IsInitialized()) {
        state.vehicle.SetInput(state.vehicleTouchController.Input());
    } else {
        state.vehicle.ClearInput();
        state.vehicleTouchController.Reset();
    }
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
        AKeyEvent_getAction(event) == AKEY_EVENT_ACTION_UP &&
        state->activePreviewSceneIndex == kGamePreviewScene) {
        return state->warGame.HandleBack() ? 1 : 0;
    }
    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION ||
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
            break;

        case APP_CMD_STOP:
            state->engine.Stop();
            state->resumed = false;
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
              : (state.activePreviewSceneIndex == kVfxPreviewScene ? "VFX" : "SAMPLE")));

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
    const Graphics::VulkanRenderer::PerformanceMetrics metrics =
        state.renderer.GetPerformanceMetrics();
    const double estimatedMemoryMiB = static_cast<double>(metrics.estimatedGpuMemoryBytes) /
                                      (1024.0 * 1024.0);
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

    const int length = std::snprintf(buffer.data(), buffer.size(),
        "FPS%03d T%s\nSCENE %s\nMODE %s\nCAM%zu/%zu %s\n%s\nS%.1f V%.1f\n%s\n%s",
        framesPerSecond, isTouchDown ? "DOWN" : "IDLE", sceneName, modeName,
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
    EP_LOG_INFO("Frontline Command NativeActivity started.");

    if (!state.engine.Initialize()) {
        SetFallback(state, "ENGINE INIT FAILED", "SEE LOGCAT FOR DETAILS");
    } else {
        VfxQualityProfile vfxProfile{};
        vfxProfile.maxTotalParticles = 6144;
        vfxProfile.maxActiveEffects = 24;
        // Every built-in preset fits in 512 slots; keeping the pool at that
        // bound avoids reserving the larger custom-effect ceiling per slot.
        vfxProfile.perEffectCapacity = 512;
        vfxProfile.emissionScale = 0.90f;
        vfxProfile.lodNearDistance = 12.0f;
        vfxProfile.lodFarDistance = 60.0f;
        vfxProfile.gpuSimulation = false;
        vfxProfile.dynamicLights = true;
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
            scenesReady = ActivatePreviewScene(state, kGamePreviewScene);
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

        if (!IsForeground(app, state) || !HasDrawableSurface(app)) {
            continue;
        }

        state.engine.Update();
        if (state.activePreviewSceneIndex == kGamePreviewScene) {
            state.warGame.Update(state.engine.Statistics().deltaSeconds);
            SyncWarGameScene(state);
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
        if (state.swapchainRecreatePending && state.renderer.IsReady()) {
            state.swapchainRecreatePending = false;
            std::string error;
            if (!state.renderer.RecreateSwapchain(error)) {
                HandleRendererFailure(state, "RENDERING ERROR", error);
            }
        }

        if (state.renderer.IsReady() && state.previewScene != nullptr) {
            std::array<char, 128> overlayBuffer{};
            const std::string_view overlay = BuildOverlayText(state,
                                                               state.engine.Statistics(),
                                                               state.engine.GetInput().IsTouchDown(),
                                                               overlayBuffer);
            std::array<char, 128> actionPanelBuffer{};
            Graphics::VulkanRenderer::OverlayControls overlayControls{};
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
                                   state.fallbackDetail.c_str(), state.renderSettings.background);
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
    EP_LOG_INFO("Engine Preview NativeActivity stopped.");
    Logger::Global().SetSink(nullptr);
}

}  // namespace EnginePreview::Platform::Android
