#include "Platform/Android/native/AndroidInternal.h"

namespace EnginePreview::Platform::Android {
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

}  // namespace EnginePreview::Platform::Android
