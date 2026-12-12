#include "Platform/Android/native/AndroidInternal.h"

namespace EnginePreview::Platform::Android {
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

}  // namespace EnginePreview::Platform::Android
