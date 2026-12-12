#include "Platform/Android/native/AndroidInternal.h"

namespace EnginePreview::Platform::Android {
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
    if (index == kGamePreviewScene) {
        state.settings.lastScene = "frontline";
    } else if (index < kEngineSceneCount) {
        state.settings.lastScene =
            EnginePreview::EngineCore::App::kEngineScenes[index].id;
    }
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

    Scene& scene = state.engine.Scenes().CreateScene("PBR Material Studio");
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

    Scene& scene = state.engine.Scenes().CreateScene("Earth Orbit");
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

    Scene& scene = state.engine.Scenes().CreateScene("Terrain Explorer");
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

    Scene& scene = state.engine.Scenes().CreateScene("Vehicle Dynamics");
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

}  // namespace EnginePreview::Platform::Android
