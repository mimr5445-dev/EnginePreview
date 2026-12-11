#include "Platform/Android/WarGame.h"

#include "Engine/Core/Math/Quaternion.h"
#include "Engine/Geometry/PrimitiveGenerator.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

namespace EnginePreview::Platform::Android {
namespace {

namespace Game = EnginePreview::EngineCore::Game;
namespace Geometry = EnginePreview::EngineCore::Geometry;
namespace Math = EnginePreview::EngineCore::Math;
namespace Scene = EnginePreview::EngineCore::Scene;
namespace VFX = EnginePreview::EngineCore::VFX;

using Scene::Camera;
using Scene::SceneObject;
using Scene::SceneObjectId;

constexpr float kPi = 3.14159265358979323846f;

Game::TerrainType MenuTerrain(int column, int row) noexcept {
    if (column >= 22 && column <= 25 && (row < 14 || row > 17)) {
        return Game::TerrainType::Water;
    }
    if ((column >= 9 && column <= 13 && row >= 3 && row <= 8) ||
        (column >= 34 && column <= 39 && row >= 23 && row <= 28) ||
        (column >= 20 && column <= 27 && row >= 2 && row <= 5)) {
        return Game::TerrainType::Mountain;
    }
    return Game::TerrainType::Land;
}

const char* ShortUnitName(Game::UnitType type) noexcept {
    switch (type) {
        case Game::UnitType::Infantry: return "INF";
        case Game::UnitType::Armored: return "APC";
        case Game::UnitType::Tank: return "TANK";
        case Game::UnitType::Artillery: return "ARTY";
        case Game::UnitType::Drone: return "DRONE";
        case Game::UnitType::Warship: return "SHIP";
        case Game::UnitType::Sam: return "SAM";
        case Game::UnitType::Rocket: return "MLRS";
    }
    return "UNIT";
}

}  // namespace

bool WarGame::Initialize(EngineCore::Engine& engine,
                         VFX::VfxManager& vfx) noexcept {
    engine_ = &engine;
    vfx_ = &vfx;
    if (engine_ == nullptr || vfx_ == nullptr) {
        return false;
    }

    blueMaterial_ = std::make_shared<Geometry::Material>(Math::Vector3{0.10f, 0.42f, 0.88f});
    redMaterial_ = std::make_shared<Geometry::Material>(Math::Vector3{0.82f, 0.13f, 0.09f});
    darkMaterial_ = std::make_shared<Geometry::Material>(Math::Vector3{0.055f, 0.065f, 0.075f});
    metalMaterial_ = std::make_shared<Geometry::Material>(Math::Vector3{0.32f, 0.36f, 0.38f});
    glassMaterial_ = std::make_shared<Geometry::Material>(Math::Vector3{0.10f, 0.26f, 0.34f});
    healthMaterial_ = std::make_shared<Geometry::Material>(Math::Vector3{0.16f, 0.92f, 0.34f});
    damageMaterial_ = std::make_shared<Geometry::Material>(Math::Vector3{0.34f, 0.035f, 0.025f});
    selectionMaterial_ = std::make_shared<Geometry::Material>(Math::Vector3{1.0f, 0.78f, 0.10f});
    landMaterial_ = std::make_shared<Geometry::Material>(Math::Vector3{0.29f, 0.37f, 0.20f});
    waterMaterial_ = std::make_shared<Geometry::Material>(Math::Vector3{0.035f, 0.22f, 0.34f});
    mountainMaterial_ = std::make_shared<Geometry::Material>(Math::Vector3{0.31f, 0.29f, 0.25f});
    roadMaterial_ = std::make_shared<Geometry::Material>(Math::Vector3{0.39f, 0.34f, 0.24f});
    blueMaterial_->metallic = 0.28f;
    redMaterial_->metallic = 0.28f;
    metalMaterial_->metallic = 0.72f;
    metalMaterial_->roughness = 0.34f;
    glassMaterial_->metallic = 0.45f;
    glassMaterial_->roughness = 0.18f;
    waterMaterial_->metallic = 0.32f;
    waterMaterial_->roughness = 0.22f;
    landMaterial_->roughness = 0.96f;
    mountainMaterial_->roughness = 0.98f;
    roadMaterial_->roughness = 0.94f;
    selectionMaterial_->metallic = 0.15f;
    selectionMaterial_->roughness = 0.35f;
    healthMaterial_->roughness = 0.40f;
    damageMaterial_->roughness = 0.55f;

    ringMesh_ = BuildRingMesh();
    unitVisuals_.reserve(32);
    terrainMeshes_.reserve(4);
    BuildMenuScene();
    return scene_ != nullptr;
}

void WarGame::Shutdown() noexcept {
    ClearScene();
    engine_ = nullptr;
    vfx_ = nullptr;
}

void WarGame::ClearScene() noexcept {
    if (engine_ != nullptr && scene_ != nullptr) {
        engine_->Scenes().DestroyScene(scene_->Id());
    }
    scene_ = nullptr;
    unitVisuals_.clear();
    terrainMeshes_.clear();
    selectionRing_ = 0;
    targetRing_ = 0;
    strikeRing_ = 0;
}

bool WarGame::StartScenario(std::size_t scenarioIndex) noexcept {
    if (!game_.StartScenario(scenarioIndex)) {
        return false;
    }
    helpVisible_ = false;
    statusText_.clear();
    statusSeconds_ = 0.0f;
    strikeMarkerSeconds_ = 0.0f;
    BuildScenarioScene();
    return true;
}

void WarGame::RestartScenario() noexcept {
    game_.RestartScenario();
    helpVisible_ = false;
    statusText_.clear();
    statusSeconds_ = 0.0f;
    strikeMarkerSeconds_ = 0.0f;
    BuildScenarioScene();
}

void WarGame::ReturnToMenu() noexcept {
    game_.ResetToMenu();
    helpVisible_ = false;
    statusText_.clear();
    statusSeconds_ = 0.0f;
    strikeMarkerSeconds_ = 0.0f;
    BuildMenuScene();
}

void WarGame::HandleWorldTap(const Math::Vector3& worldPoint) noexcept {
    if (game_.Screen() != Game::GameScreen::Playing) {
        return;
    }
    if (game_.IsStrikeArmed()) {
        game_.CommandAt(worldPoint);
        strikeMarkerPosition_ = worldPoint;
        strikeMarkerSeconds_ = 1.0f;
        SetStatus("STRIKE INBOUND", 1.2f);
        return;
    }
    if (game_.SelectAt(worldPoint)) {
        if (const Game::Unit* selected = game_.SelectedUnit(); selected != nullptr) {
            SetStatus(Game::TacticsGame::UnitName(selected->type), 1.0f);
        }
        return;
    }
    if (game_.CommandAt(worldPoint)) {
        SetStatus(game_.SelectedUnit() != nullptr &&
                          game_.FindUnit(game_.SelectedUnit()->targetUnit) != nullptr
                      ? "ATTACK ORDER"
                      : "MOVE ORDER",
                  1.0f);
    }
}

void WarGame::HandleAction(std::size_t row, bool rightHalf) noexcept {
    if (helpVisible_) {
        if (row == 4u) {
            helpVisible_ = false;
        }
        return;
    }

    switch (game_.Screen()) {
        case Game::GameScreen::MainMenu:
            if (row < static_cast<std::size_t>(Game::kScenarioCount)) {
                if (!StartScenario(row)) {
                    SetStatus("MISSION LOCKED", 1.5f);
                }
            } else if (row == 3u) {
                helpVisible_ = true;
            }
            break;
        case Game::GameScreen::Playing:
        case Game::GameScreen::Paused:
            if (row == 0u) {
                game_.TogglePause();
            } else if (row == 1u && game_.Screen() == Game::GameScreen::Playing) {
                if (rightHalf) {
                    if (!game_.ArmStrike()) {
                        SetStatus("NEED 40 CP", 1.2f);
                    }
                } else {
                    game_.CancelStrike();
                }
            } else if (row == 2u && game_.Screen() == Game::GameScreen::Playing) {
                game_.SelectNextUnit();
            } else if (row == 3u && game_.Screen() == Game::GameScreen::Playing) {
                game_.ToggleSpeed();
            } else if (row == 4u) {
                if (rightHalf) {
                    RestartScenario();
                } else {
                    ReturnToMenu();
                }
            }
            break;
        case Game::GameScreen::Victory:
            if (row == 0u) {
                RestartScenario();
            } else if (row == 1u) {
                const std::size_t next = static_cast<std::size_t>(game_.CurrentScenario()) + 1u;
                if (next < static_cast<std::size_t>(Game::kScenarioCount) &&
                    !StartScenario(next)) {
                    SetStatus("MISSION LOCKED", 1.5f);
                }
            } else if (row == 4u) {
                ReturnToMenu();
            }
            break;
        case Game::GameScreen::Defeat:
            if (row == 0u) {
                RestartScenario();
            } else if (row == 4u) {
                ReturnToMenu();
            }
            break;
    }
}

void WarGame::SetApplicationPaused(bool paused) noexcept {
    applicationPaused_ = paused;
    if (paused) {
        game_.SetPaused(true);
    }
}

void WarGame::Update(double deltaSeconds) noexcept {
    const float dt = static_cast<float>(std::clamp(deltaSeconds, 0.0, 0.1));
    visualTimeSeconds_ += dt;
    statusSeconds_ = std::max(0.0f, statusSeconds_ - dt);
    strikeMarkerSeconds_ = std::max(0.0f, strikeMarkerSeconds_ - dt);

    if (applicationPaused_) {
        return;
    }
    const Game::GameScreen previousScreen = game_.Screen();
    game_.Update(deltaSeconds);
    if (previousScreen != Game::GameScreen::Victory &&
        game_.Screen() == Game::GameScreen::Victory) {
        UpdateProgressAfterVictory();
    }
    ConsumeEvents();
    SyncVisuals();

    if (vfx_ != nullptr && scene_ != nullptr) {
        const Camera& camera = scene_->ActiveCamera();
        VFX::VfxView view{};
        view.cameraPosition = camera.GetTransform().Position();
        view.cameraRight = camera.Right();
        view.cameraUp = camera.Up();
        vfx_->Update(deltaSeconds, &scene_->Graph(), view);
    }
}

void WarGame::ConsumeEvents() noexcept {
    if (vfx_ == nullptr || scene_ == nullptr) {
        return;
    }
    for (const Game::GameEvent& event : game_.Events()) {
        switch (event.type) {
            case Game::GameEvent::Type::Impact: {
                VFX::VfxSpawnDesc effect{};
                effect.type = VFX::VfxEffectType::Sparks;
                effect.position = event.position;
                effect.position.y = std::max(0.25f, event.position.y);
                effect.scale = std::clamp(event.radius * 0.35f, 0.18f, 0.9f);
                effect.intensity = 0.8f;
                effect.loop = 0;
                effect.duration = 0.35f;
                vfx_->Spawn(effect);
                break;
            }
            case Game::GameEvent::Type::Explosion:
                vfx_->SpawnExplosion(event.position, 0, {},
                                     std::clamp(event.radius * 0.45f, 0.45f, 2.4f),
                                     1.15f);
                break;
            case Game::GameEvent::Type::StrikeOrdered:
                strikeMarkerPosition_ = event.position;
                strikeMarkerSeconds_ = 1.0f;
                break;
            case Game::GameEvent::Type::OrderRejected:
                SetStatus("INVALID ORDER", 1.4f);
                break;
            case Game::GameEvent::Type::Victory:
                SetStatus("AREA SECURED", 4.0f);
                break;
            case Game::GameEvent::Type::Defeat:
                SetStatus("FORCES LOST", 4.0f);
                break;
            case Game::GameEvent::Type::Shot:
                break;
        }
    }
}

void WarGame::SetStatus(const char* text, float seconds) noexcept {
    statusText_ = text != nullptr ? text : "";
    statusSeconds_ = seconds;
}

void WarGame::UpdateProgressAfterVictory() noexcept {
    if (!progressPath_.empty()) {
        SaveProgress(progressPath_.c_str());
    }
}

bool WarGame::LoadProgress(const char* path) noexcept {
    if (path == nullptr || *path == '\0') {
        return false;
    }
    std::FILE* file = std::fopen(path, "rb");
    if (file == nullptr) {
        return false;
    }
    char magic[16]{};
    int unlocked = 1;
    const bool valid = std::fgets(magic, sizeof(magic), file) != nullptr &&
                       std::strcmp(magic, "FRONTLINE1\n") == 0 &&
                       std::fscanf(file, "%d", &unlocked) == 1;
    std::fclose(file);
    if (!valid) {
        return false;
    }
    game_.SetUnlockedScenarioCount(unlocked);
    return true;
}

bool WarGame::SaveProgress(const char* path) const noexcept {
    if (path == nullptr || *path == '\0') {
        return false;
    }
    std::FILE* file = std::fopen(path, "wb");
    if (file == nullptr) {
        return false;
    }
    const int written = std::fprintf(file, "FRONTLINE1\n%d\n",
                                     game_.UnlockedScenarioCount());
    const bool closed = std::fclose(file) == 0;
    return written > 0 && closed;
}

bool WarGame::ScreenToGround(float x, float y, std::uint32_t width,
                             std::uint32_t height,
                             Math::Vector3& ground) const noexcept {
    if (scene_ == nullptr || width == 0 || height == 0 ||
        !std::isfinite(x) || !std::isfinite(y)) {
        return false;
    }
    const Camera& camera = scene_->ActiveCamera();
    const float ndcX = (2.0f * x / static_cast<float>(width)) - 1.0f;
    const float ndcY = 1.0f - (2.0f * y / static_cast<float>(height));
    const Math::Vector3 cameraPosition = camera.GetTransform().Position();
    const Math::Vector3 forward = camera.Forward();
    const Math::Vector3 right = camera.Right();
    const Math::Vector3 up = camera.Up();
    Math::Vector3 origin = cameraPosition;
    Math::Vector3 direction = forward;
    if (camera.Projection() == Scene::ProjectionType::Orthographic) {
        const float halfHeight = camera.OrthographicHeight() * 0.5f;
        const float halfWidth = halfHeight * camera.AspectRatio();
        origin = origin + right * (ndcX * halfWidth) + up * (ndcY * halfHeight);
    } else {
        const float halfFovTangent = std::tan(
            camera.VerticalFieldOfViewDegrees() * kPi / 360.0f);
        direction = (forward + right * (ndcX * halfFovTangent * camera.AspectRatio()) +
                     up * (ndcY * halfFovTangent)).Normalized();
    }
    if (direction.y >= -1.0e-5f || !std::isfinite(direction.y)) {
        return false;
    }
    const float distance = -origin.y / direction.y;
    if (!std::isfinite(distance) || distance < 0.0f || distance > 500.0f) {
        return false;
    }
    ground = origin + direction * distance;
    ground.y = 0.0f;
    return Game::TacticsGame::IsInsideWorld(ground);
}

void WarGame::PanCameraPixels(float deltaX, float deltaY,
                              std::uint32_t viewportHeight) noexcept {
    if (scene_ == nullptr || viewportHeight == 0) {
        return;
    }
    Camera& camera = scene_->ActiveCamera();
    const float worldPerPixel = camera.OrthographicHeight() /
                                static_cast<float>(viewportHeight);
    Math::Vector3 groundUp = camera.Up();
    groundUp.y = 0.0f;
    if (groundUp.LengthSquared() < 1.0e-5f) {
        groundUp = {0.0f, 0.0f, -1.0f};
    } else {
        groundUp = groundUp.Normalized();
    }
    const Math::Vector3 delta = camera.Right() * (-deltaX * worldPerPixel) +
                                groundUp * (deltaY * worldPerPixel);
    Math::Vector3 target = camera.OrbitTarget() + delta;
    target.x = std::clamp(target.x, -38.0f, 38.0f);
    target.z = std::clamp(target.z, -26.0f, 26.0f);
    target.y = 0.0f;
    camera.SetOrbitTarget(target);
}

void WarGame::ZoomCamera(float heightMultiplier) noexcept {
    if (scene_ == nullptr || !std::isfinite(heightMultiplier) ||
        heightMultiplier <= 0.0f) {
        return;
    }
    Camera& camera = scene_->ActiveCamera();
    camera.SetOrthographicHeight(std::clamp(
        camera.OrthographicHeight() * heightMultiplier, 22.0f, 92.0f));
}

void WarGame::FocusSelectedUnit() noexcept {
    if (scene_ == nullptr) {
        return;
    }
    if (const Game::Unit* selected = game_.SelectedUnit(); selected != nullptr) {
        scene_->ActiveCamera().SetOrbitTarget(selected->position);
    }
}

void WarGame::BuildMenuScene() noexcept {
    BuildCommonScene("Frontline Command");
    if (scene_ == nullptr) {
        return;
    }
    BuildTerrain(true);
    CreateStaticDisplayUnit(Game::UnitType::Tank, Game::Faction::Blue,
                            {-12.0f, 0.0f, -4.0f}, 0.7f);
    CreateStaticDisplayUnit(Game::UnitType::Warship, Game::Faction::Blue,
                            {-4.0f, 0.0f, 12.0f}, 0.2f);
    CreateStaticDisplayUnit(Game::UnitType::Tank, Game::Faction::Red,
                            {13.0f, 0.0f, 5.0f}, -1.1f);
    CreateStaticDisplayUnit(Game::UnitType::Drone, Game::Faction::Red,
                            {8.0f, 0.0f, -11.0f}, 0.4f);
}

void WarGame::BuildScenarioScene() noexcept {
    BuildCommonScene(game_.CurrentScenarioInfo().name);
    if (scene_ == nullptr) {
        return;
    }
    BuildTerrain(false);
    BuildUnitModels();
    SyncVisuals();
    if (vfx_ != nullptr) {
        vfx_->StopAll(true);
    }
}

void WarGame::BuildCommonScene(const char* name) noexcept {
    if (engine_ == nullptr) {
        return;
    }
    if (vfx_ != nullptr) {
        vfx_->StopAll(true);
    }
    ClearScene();
    scene_ = &engine_->Scenes().CreateScene(name != nullptr ? name : "Frontline Command");
    if (scene_ == nullptr) {
        return;
    }
    engine_->Scenes().ActivateScene(scene_->Id());

    auto& lights = scene_->Lights();
    lights.ClearLights();
    lights.ambientColor = {0.38f, 0.45f, 0.56f};
    lights.ambientIntensity = 0.30f;
    lights.environmentColor = {0.66f, 0.78f, 0.95f};
    lights.environmentIntensity = 0.44f;
    lights.imageBasedLightingStrength = 0.36f;
    lights.AddDirectionalLight({{0.38f, -1.0f, 0.28f},
                                {1.0f, 0.93f, 0.80f}, 3.6f, true});
    lights.AddPointLight({{0.0f, 10.0f, 0.0f}, {0.34f, 0.52f, 0.90f}, 24.0f, 30.0f});

    const Geometry::MeshPtr cube = Geometry::PrimitiveGenerator::Cube();
    auto addMarker = [&](const char* name, SceneObjectId& id) {
        SceneObject* marker = scene_->Graph().AddObject(name);
        if (marker != nullptr) {
            marker->SetMesh(ringMesh_ != nullptr ? ringMesh_ : cube);
            marker->SetMaterial(selectionMaterial_);
            marker->GetTransform().SetPosition({0.0f, 0.12f, 0.0f});
            marker->SetActive(false);
            id = marker->Id();
        }
    };
    addMarker("Selection Ring", selectionRing_);
    addMarker("Target Ring", targetRing_);
    addMarker("Strike Ring", strikeRing_);
    ConfigureCamera();
}

void WarGame::ConfigureCamera() noexcept {
    if (scene_ == nullptr) {
        return;
    }
    Camera& camera = scene_->ActiveCamera();
    camera.SetProjection(Scene::ProjectionType::Orthographic);
    camera.SetOrthographicHeight(54.0f);
    camera.SetClippingPlanes(0.1f, 180.0f);
    camera.SetOrbitTarget({0.0f, 0.0f, 0.0f});
    camera.SetOrbitDistance(72.0f);
    camera.Orbit(0.0f, -0.92f);
    if (scene_->CameraCount() == 1) {
        Camera* tactical = scene_->AddCamera();
        if (tactical != nullptr) {
            *tactical = camera;
            tactical->SetOrthographicHeight(34.0f);
        }
    }
}

Geometry::MeshPtr WarGame::BuildRingMesh() const noexcept {
    constexpr int kSegments = 48;
    std::vector<Geometry::Vertex> vertices{};
    std::vector<std::uint32_t> indices{};
    vertices.reserve((kSegments + 1) * 2);
    indices.reserve(kSegments * 6);
    for (int segment = 0; segment <= kSegments; ++segment) {
        const float angle = static_cast<float>(segment) / kSegments * 2.0f * kPi;
        const float c = std::cos(angle);
        const float s = std::sin(angle);
        vertices.push_back({{0.78f * c, 0.0f, 0.78f * s}, {0.0f, 1.0f, 0.0f},
                            {static_cast<float>(segment) / kSegments, 0.0f}});
        vertices.push_back({{1.0f * c, 0.0f, 1.0f * s}, {0.0f, 1.0f, 0.0f},
                            {static_cast<float>(segment) / kSegments, 1.0f}});
    }
    for (int segment = 0; segment < kSegments; ++segment) {
        const std::uint32_t base = static_cast<std::uint32_t>(segment * 2);
        indices.insert(indices.end(), {base, base + 2, base + 1,
                                       base + 1, base + 2, base + 3});
    }
    return std::make_shared<Geometry::Mesh>(std::move(vertices), std::move(indices));
}

Geometry::MeshPtr WarGame::BuildTerrainMesh(Game::TerrainType wanted,
                                            bool menuTerrain) const noexcept {
    std::vector<Geometry::Vertex> vertices{};
    std::vector<std::uint32_t> indices{};
    vertices.reserve(1800);
    indices.reserve(2700);
    constexpr float half = Game::kBattlefieldCellSize * 0.5f;
    for (int row = 0; row < Game::kBattlefieldRows; ++row) {
        for (int column = 0; column < Game::kBattlefieldColumns; ++column) {
            const Game::TerrainType terrain = menuTerrain
                ? MenuTerrain(column, row) : game_.TerrainAtCell(column, row);
            if (terrain != wanted) {
                continue;
            }
            const Math::Vector3 center = Game::TacticsGame::CellCenter(column, row);
            const float y = wanted == Game::TerrainType::Water
                ? -0.32f : (wanted == Game::TerrainType::Mountain ? 0.22f : 0.0f);
            const std::uint32_t base = static_cast<std::uint32_t>(vertices.size());
            const std::array<Math::Vector3, 4> corners{{
                {center.x - half, y, center.z - half},
                {center.x + half, y, center.z - half},
                {center.x + half, y, center.z + half},
                {center.x - half, y, center.z + half},
            }};
            constexpr std::array<Math::Vector2, 4> uvs{{
                {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f},
            }};
            for (std::size_t corner = 0; corner < 4; ++corner) {
                vertices.push_back({corners[corner], {0.0f, 1.0f, 0.0f}, uvs[corner]});
            }
            indices.insert(indices.end(), {base, base + 2u, base + 1u,
                                           base, base + 3u, base + 2u});
        }
    }
    if (vertices.empty()) {
        return {};
    }
    return std::make_shared<Geometry::Mesh>(std::move(vertices), std::move(indices));
}

void WarGame::BuildTerrain(bool menuTerrain) noexcept {
    if (scene_ == nullptr) {
        return;
    }
    const std::array<Game::TerrainType, 3> terrainTypes{
        Game::TerrainType::Land, Game::TerrainType::Water, Game::TerrainType::Mountain,
    };
    const std::array<Geometry::MaterialPtr, 3> materials{
        landMaterial_, waterMaterial_, mountainMaterial_,
    };
    for (std::size_t index = 0; index < terrainTypes.size(); ++index) {
        Geometry::MeshPtr mesh = BuildTerrainMesh(terrainTypes[index], menuTerrain);
        if (mesh == nullptr) {
            continue;
        }
        terrainMeshes_.push_back(mesh);
        SceneObject* object = scene_->Graph().AddObject(
            terrainTypes[index] == Game::TerrainType::Land ? "Battlefield"
            : (terrainTypes[index] == Game::TerrainType::Water ? "Water"
                                                               : "Highlands"));
        if (object != nullptr) {
            object->SetMesh(mesh);
            object->SetMaterial(materials[index]);
        }
    }

    const Geometry::MeshPtr cube = Geometry::PrimitiveGenerator::Cube();
    const Geometry::MeshPtr rock = Geometry::PrimitiveGenerator::Sphere(10, 6);
    int decorationCount = 0;
    for (int row = 0; row < Game::kBattlefieldRows; row += 2) {
        for (int column = 0; column < Game::kBattlefieldColumns; column += 2) {
            const Game::TerrainType terrain = menuTerrain
                ? MenuTerrain(column, row) : game_.TerrainAtCell(column, row);
            const Math::Vector3 center = Game::TacticsGame::CellCenter(column, row);
            if (terrain == Game::TerrainType::Mountain && decorationCount < 56) {
                SceneObject* stone = scene_->Graph().AddObject("Highland Rock");
                if (stone != nullptr) {
                    stone->SetMesh(rock);
                    stone->SetMaterial(mountainMaterial_);
                    const float scale = 1.2f + 0.25f *
                        static_cast<float>((row * 13 + column * 7) % 5);
                    stone->GetTransform().SetPosition(
                        {center.x, 0.55f + scale * 0.25f, center.z});
                    stone->GetTransform().SetScale({scale * 1.3f, scale, scale});
                }
                ++decorationCount;
            } else if (terrain == Game::TerrainType::Land && !menuTerrain) {
                const bool waterWest = menuTerrain
                    ? false : game_.TerrainAtCell(column - 1, row) == Game::TerrainType::Water;
                const bool waterEast = menuTerrain
                    ? false : game_.TerrainAtCell(column + 1, row) == Game::TerrainType::Water;
                if ((waterWest || waterEast) && decorationCount < 96) {
                    SceneObject* bridge = scene_->Graph().AddObject("Crossing");
                    if (bridge != nullptr) {
                        bridge->SetMesh(cube);
                        bridge->SetMaterial(roadMaterial_);
                        bridge->GetTransform().SetPosition({center.x, 0.08f, center.z});
                        bridge->GetTransform().SetScale(
                            {Game::kBattlefieldCellSize * 0.96f, 0.16f,
                             Game::kBattlefieldCellSize * 0.96f});
                    }
                    ++decorationCount;
                }
            }
        }
    }
}

SceneObject* WarGame::AddPart(SceneObject* parent, const char* name,
                              const Geometry::MeshPtr& mesh,
                              const Geometry::MaterialPtr& material,
                              const Math::Vector3& position,
                              const Math::Vector3& scale,
                              const Math::Quaternion& rotation) noexcept {
    if (scene_ == nullptr || parent == nullptr || mesh == nullptr) {
        return nullptr;
    }
    SceneObject* part = scene_->Graph().AddObject(name, parent);
    if (part == nullptr) {
        return nullptr;
    }
    part->SetMesh(mesh);
    part->SetMaterial(material);
    part->GetTransform().SetPosition(position);
    part->GetTransform().SetScale(scale);
    part->GetTransform().SetRotation(rotation);
    return part;
}

SceneObject* WarGame::BuildUnitModel(Game::UnitType type,
                                     Game::Faction faction,
                                     SceneObject* root) noexcept {
    if (root == nullptr) {
        return nullptr;
    }
    const Geometry::MeshPtr cube = Geometry::PrimitiveGenerator::Cube();
    const Geometry::MeshPtr sphere = Geometry::PrimitiveGenerator::Sphere(16, 10);
    const Geometry::MeshPtr cylinder = Geometry::PrimitiveGenerator::Cylinder(16);
    const Geometry::MaterialPtr team = faction == Game::Faction::Blue
        ? blueMaterial_ : redMaterial_;
    const Geometry::MaterialPtr neutral = metalMaterial_;

    switch (type) {
        case Game::UnitType::Infantry:
            AddPart(root, "Body", cube, team, {0.0f, 0.82f, 0.0f}, {0.48f, 0.85f, 0.34f});
            AddPart(root, "Head", sphere, darkMaterial_, {0.0f, 1.47f, 0.0f},
                    {0.34f, 0.38f, 0.34f});
            AddPart(root, "Rifle", cube, darkMaterial_, {0.26f, 1.00f, 0.34f},
                    {0.10f, 0.10f, 1.05f});
            break;
        case Game::UnitType::Armored:
            AddPart(root, "Hull", cube, team, {0.0f, 0.62f, 0.0f}, {1.45f, 0.58f, 2.05f});
            AddPart(root, "Turret", cylinder, team, {0.0f, 1.12f, -0.1f},
                    {0.72f, 0.42f, 0.72f});
            AddPart(root, "Gun", cube, darkMaterial_, {0.0f, 1.18f, 0.88f},
                    {0.12f, 0.12f, 1.35f});
            AddPart(root, "Wheel L", cylinder, darkMaterial_, {-0.78f, 0.42f, 0.0f},
                    {0.34f, 1.25f, 0.34f}, Math::Quaternion::FromAxisAngle(
                        {0.0f, 0.0f, 1.0f}, kPi * 0.5f));
            AddPart(root, "Wheel R", cylinder, darkMaterial_, {0.78f, 0.42f, 0.0f},
                    {0.34f, 1.25f, 0.34f}, Math::Quaternion::FromAxisAngle(
                        {0.0f, 0.0f, 1.0f}, kPi * 0.5f));
            break;
        case Game::UnitType::Tank:
            AddPart(root, "Track L", cube, darkMaterial_, {-0.86f, 0.36f, 0.0f},
                    {0.38f, 0.52f, 2.15f});
            AddPart(root, "Track R", cube, darkMaterial_, {0.86f, 0.36f, 0.0f},
                    {0.38f, 0.52f, 2.15f});
            AddPart(root, "Hull", cube, team, {0.0f, 0.67f, 0.0f}, {1.42f, 0.55f, 2.02f});
            AddPart(root, "Turret", cylinder, team, {0.0f, 1.18f, -0.12f},
                    {0.92f, 0.48f, 0.92f});
            AddPart(root, "Barrel", cube, darkMaterial_, {0.0f, 1.24f, 1.18f},
                    {0.16f, 0.16f, 1.85f});
            AddPart(root, "Hatch", cylinder, neutral, {0.0f, 1.48f, -0.12f},
                    {0.32f, 0.12f, 0.32f});
            break;
        case Game::UnitType::Artillery:
            AddPart(root, "Hull", cube, team, {0.0f, 0.60f, 0.0f}, {1.35f, 0.55f, 1.90f});
            AddPart(root, "Cab", cube, glassMaterial_, {0.0f, 1.06f, -0.45f},
                    {1.12f, 0.55f, 0.75f});
            AddPart(root, "Cannon", cube, darkMaterial_, {0.0f, 1.37f, 1.05f},
                    {0.22f, 0.22f, 2.50f}, Math::Quaternion::FromAxisAngle(
                        {1.0f, 0.0f, 0.0f}, -0.20f));
            break;
        case Game::UnitType::Drone:
            AddPart(root, "Fuselage", sphere, team, {0.0f, 3.00f, 0.0f},
                    {0.68f, 0.38f, 1.05f});
            AddPart(root, "Wing", cube, team, {0.0f, 3.00f, 0.0f}, {2.25f, 0.09f, 0.48f});
            AddPart(root, "Tail", cube, neutral, {0.0f, 3.10f, -0.62f},
                    {0.82f, 0.08f, 0.28f});
            AddPart(root, "Sensor", sphere, glassMaterial_, {0.0f, 2.82f, 0.36f},
                    {0.24f, 0.24f, 0.24f});
            break;
        case Game::UnitType::Warship:
            AddPart(root, "Hull", cube, team, {0.0f, 0.35f, 0.0f}, {2.20f, 0.62f, 4.20f});
            AddPart(root, "Bow", sphere, team, {0.0f, 0.38f, 2.08f},
                    {2.18f, 0.58f, 1.40f});
            AddPart(root, "Deck", cube, neutral, {0.0f, 0.76f, -0.15f},
                    {1.70f, 0.18f, 2.70f});
            AddPart(root, "Tower", cube, team, {0.0f, 1.32f, -0.48f},
                    {0.90f, 0.90f, 0.80f});
            AddPart(root, "Radar", cylinder, glassMaterial_, {0.0f, 1.98f, -0.48f},
                    {0.56f, 0.18f, 0.56f});
            AddPart(root, "Naval Gun", cube, darkMaterial_, {0.0f, 1.10f, 1.12f},
                    {0.18f, 0.18f, 1.75f});
            break;
        case Game::UnitType::Sam:
            AddPart(root, "Carrier", cube, team, {0.0f, 0.62f, 0.0f}, {1.45f, 0.58f, 2.0f});
            AddPart(root, "Launcher", cube, neutral, {0.0f, 1.18f, -0.15f},
                    {1.12f, 0.62f, 1.12f}, Math::Quaternion::FromAxisAngle(
                        {1.0f, 0.0f, 0.0f}, -0.24f));
            AddPart(root, "Tube L", cylinder, darkMaterial_, {-0.35f, 1.50f, 0.40f},
                    {0.20f, 1.55f, 0.20f}, Math::Quaternion::FromAxisAngle(
                        {1.0f, 0.0f, 0.0f}, kPi * 0.5f));
            AddPart(root, "Tube R", cylinder, darkMaterial_, {0.35f, 1.50f, 0.40f},
                    {0.20f, 1.55f, 0.20f}, Math::Quaternion::FromAxisAngle(
                        {1.0f, 0.0f, 0.0f}, kPi * 0.5f));
            break;
        case Game::UnitType::Rocket:
            AddPart(root, "Carrier", cube, team, {0.0f, 0.62f, 0.0f}, {1.50f, 0.60f, 2.20f});
            AddPart(root, "Cab", cube, glassMaterial_, {0.0f, 1.08f, -0.62f},
                    {1.18f, 0.58f, 0.70f});
            AddPart(root, "Rocket Pod", cube, neutral, {0.0f, 1.34f, 0.45f},
                    {1.28f, 0.72f, 1.45f}, Math::Quaternion::FromAxisAngle(
                        {1.0f, 0.0f, 0.0f}, -0.22f));
            for (int tube = 0; tube < 4; ++tube) {
                const float x = tube < 2 ? -0.34f : 0.34f;
                const float y = tube % 2 == 0 ? 1.22f : 1.54f;
                AddPart(root, "Rocket Tube", cylinder, darkMaterial_, {x, y, 0.72f},
                        {0.18f, 1.45f, 0.18f}, Math::Quaternion::FromAxisAngle(
                            {1.0f, 0.0f, 0.0f}, kPi * 0.5f));
            }
            break;
    }
    return root;
}

void WarGame::CreateUnitVisual(const Game::Unit& unit) noexcept {
    if (scene_ == nullptr) {
        return;
    }
    SceneObject* root = scene_->Graph().AddObject(Game::TacticsGame::UnitName(unit.type));
    if (root == nullptr) {
        return;
    }
    BuildUnitModel(unit.type, unit.faction, root);
    UnitVisual visual{};
    visual.unitId = unit.id;
    visual.root = root->Id();

    SceneObject* healthRoot = scene_->Graph().AddObject("Unit Health");
    if (healthRoot != nullptr) {
        visual.healthRoot = healthRoot->Id();
        const float width = std::clamp(Game::TacticsGame::StatsFor(unit.type).radius * 2.4f,
                                       1.0f, 3.4f);
        AddPart(healthRoot, "Health Back", Geometry::PrimitiveGenerator::Cube(),
                damageMaterial_, {0.0f, 0.0f, 0.0f}, {width, 0.12f, 0.14f});
        SceneObject* fill = AddPart(healthRoot, "Health Fill",
                                    Geometry::PrimitiveGenerator::Cube(), healthMaterial_,
                                    {0.0f, 0.02f, -0.02f}, {width - 0.08f, 0.14f, 0.16f});
        if (fill != nullptr) {
            visual.healthFill = fill->Id();
        }
    }
    unitVisuals_.push_back(visual);
}

void WarGame::CreateStaticDisplayUnit(Game::UnitType type, Game::Faction faction,
                                      const Math::Vector3& position,
                                      float heading) noexcept {
    if (scene_ == nullptr) {
        return;
    }
    SceneObject* root = scene_->Graph().AddObject("Display Unit");
    if (root == nullptr) {
        return;
    }
    root->GetTransform().SetPosition(position);
    root->GetTransform().SetRotation(
        Math::Quaternion::FromAxisAngle({0.0f, 1.0f, 0.0f}, heading));
    BuildUnitModel(type, faction, root);
}

void WarGame::BuildUnitModels() noexcept {
    unitVisuals_.clear();
    for (const Game::Unit& unit : game_.Units()) {
        CreateUnitVisual(unit);
    }
}

void WarGame::SyncVisuals() noexcept {
    if (scene_ == nullptr) {
        return;
    }
    const Game::Unit* selected = game_.SelectedUnit();
    const Game::Unit* target = selected != nullptr
        ? game_.FindUnit(selected->targetUnit) : nullptr;

    for (UnitVisual& visual : unitVisuals_) {
        const Game::Unit* unit = game_.FindUnit(visual.unitId);
        SceneObject* root = scene_->Graph().FindObject(visual.root);
        SceneObject* healthRoot = scene_->Graph().FindObject(visual.healthRoot);
        SceneObject* healthFill = scene_->Graph().FindObject(visual.healthFill);
        if (root == nullptr) {
            continue;
        }
        if (unit == nullptr || !unit->alive) {
            root->SetActive(false);
            if (healthRoot != nullptr) {
                healthRoot->SetActive(false);
            }
            continue;
        }
        root->SetActive(true);
        const Game::UnitStats stats = Game::TacticsGame::StatsFor(unit->type);
        float y = 0.0f;
        if (stats.domain == Game::UnitDomain::Air) {
            y = 0.35f + 0.18f * std::sin(visualTimeSeconds_ * 2.4f +
                                         static_cast<float>(unit->id));
        } else if (stats.domain == Game::UnitDomain::Sea) {
            y = -0.05f;
        }
        root->GetTransform().SetPosition({unit->position.x, y, unit->position.z});
        root->GetTransform().SetRotation(Math::Quaternion::FromAxisAngle(
            {0.0f, 1.0f, 0.0f}, unit->headingRadians));
        if (healthRoot != nullptr) {
            healthRoot->SetActive(true);
            const float healthY = stats.domain == Game::UnitDomain::Air ? 4.25f : 2.25f;
            healthRoot->GetTransform().SetPosition(
                {unit->position.x, healthY, unit->position.z});
        }
        if (healthFill != nullptr) {
            const float ratio = std::clamp(unit->health / unit->maxHealth, 0.0f, 1.0f);
            const float width = std::clamp(stats.radius * 2.4f, 1.0f, 3.4f) - 0.08f;
            healthFill->GetTransform().SetScale({width * ratio, 0.14f, 0.16f});
            healthFill->GetTransform().SetPosition(
                {-width * (1.0f - ratio) * 0.5f, 0.02f, -0.02f});
        }
    }

    if (SceneObject* ring = scene_->Graph().FindObject(selectionRing_); ring != nullptr) {
        const bool visible = selected != nullptr && selected->alive &&
                             game_.Screen() == Game::GameScreen::Playing;
        ring->SetActive(visible);
        if (visible) {
            const Game::UnitStats stats = Game::TacticsGame::StatsFor(selected->type);
            const float radius = std::max(1.0f, stats.radius * 1.65f);
            ring->GetTransform().SetPosition(
                {selected->position.x, 0.14f, selected->position.z});
            ring->GetTransform().SetScale({radius, 1.0f, radius});
        }
    }
    if (SceneObject* ring = scene_->Graph().FindObject(targetRing_); ring != nullptr) {
        const bool visible = target != nullptr && target->alive &&
                             game_.Screen() == Game::GameScreen::Playing;
        ring->SetActive(visible);
        if (visible) {
            const Game::UnitStats stats = Game::TacticsGame::StatsFor(target->type);
            const float radius = std::max(1.0f, stats.radius * 1.7f);
            ring->GetTransform().SetPosition(
                {target->position.x, 0.16f, target->position.z});
            ring->GetTransform().SetScale({radius, 1.0f, radius});
        }
    }
    if (SceneObject* ring = scene_->Graph().FindObject(strikeRing_); ring != nullptr) {
        const bool visible = game_.IsStrikeArmed() || strikeMarkerSeconds_ > 0.0f;
        ring->SetActive(visible);
        if (visible) {
            Math::Vector3 position = strikeMarkerPosition_;
            if (game_.IsStrikeArmed() && selected != nullptr) {
                position = selected->position;
            }
            const float pulse = 1.0f + 0.08f * std::sin(visualTimeSeconds_ * 8.0f);
            ring->GetTransform().SetPosition({position.x, 0.18f, position.z});
            ring->GetTransform().SetScale({6.0f * pulse, 1.0f, 6.0f * pulse});
        }
    }
}

std::string_view WarGame::OverlayText(std::span<char> buffer) noexcept {
    if (buffer.empty()) {
        return {};
    }
    int length = 0;
    if (helpVisible_) {
        length = std::snprintf(
            buffer.data(), buffer.size(),
            "HOW TO PLAY\n"
            "TAP UNIT: SEL\n"
            "TAP GROUND: GO\n"
            "TAP ENEMY: FIRE\n"
            "STRIKE: ARM+TAP\n"
            "DRAG/PINCH MAP\n"
            "KILL ALL RED\n"
            "BACK: PANEL");
    } else {
        switch (game_.Screen()) {
            case Game::GameScreen::MainMenu:
                length = std::snprintf(
                    buffer.data(), buffer.size(),
                    "FRONTLINE\n"
                    "COMMAND\n"
                    "VERSION 1.0\n"
                    "\n"
                    "CHOOSE MISSION\n"
                    "DRAG/PINCH MAP\n"
                    "KILL ALL RED\n"
                    "SAVE %d/%d",
                    game_.UnlockedScenarioCount(), Game::kScenarioCount);
                break;
            case Game::GameScreen::Playing:
            case Game::GameScreen::Paused: {
                const Game::Unit* selected = game_.SelectedUnit();
                const int seconds = static_cast<int>(std::ceil(game_.TimeRemainingSeconds()));
                const int minutes = seconds / 60;
                const int remainingSeconds = seconds % 60;
                const int selectedHealth = selected != nullptr
                    ? static_cast<int>(std::ceil(selected->health)) : 0;
                length = std::snprintf(
                    buffer.data(), buffer.size(),
                    "%s\n"
                    "B%zu R%zu T%02d:%02d\n"
                    "CP %03d SP%dX\n"
                    "SEL %s HP%d\n"
                    "KILLS %02d\n"
                    "%s\n"
                    "%s\n"
                    "%s",
                    game_.CurrentScenarioInfo().name,
                    game_.AliveCount(Game::Faction::Blue),
                    game_.AliveCount(Game::Faction::Red), minutes, remainingSeconds,
                    static_cast<int>(game_.CommandPoints()),
                    static_cast<int>(game_.SpeedMultiplier()),
                    selected != nullptr ? ShortUnitName(selected->type) : "NONE",
                    selectedHealth, game_.KillCount(),
                    game_.Screen() == Game::GameScreen::Paused ? "PAUSED" : "AUTO FIRE ON",
                    game_.IsStrikeArmed() ? "TAP STRIKE POS"
                                          : (statusSeconds_ > 0.0f ? statusText_.c_str()
                                                                   : "HOLD THE LINE"),
                    "KILL ALL RED");
                break;
            }
            case Game::GameScreen::Victory:
                length = std::snprintf(
                    buffer.data(), buffer.size(),
                    "VICTORY\n"
                    "AREA SECURED\n"
                    "TIME %05.1f\n"
                    "KILLS %02d\n"
                    "SAVE %d/%d\n"
                    "\n"
                    "NEXT MISSION\n"
                    "READY",
                    game_.ElapsedSeconds(), game_.KillCount(),
                    game_.UnlockedScenarioCount(), Game::kScenarioCount);
                break;
            case Game::GameScreen::Defeat:
                length = std::snprintf(
                    buffer.data(), buffer.size(),
                    "DEFEAT\n"
                    "FORCES LOST\n"
                    "TIME %05.1f\n"
                    "KILLS %02d\n"
                    "\n"
                    "RETRY MISSION\n"
                    "USE AIR STRIKE\n"
                    "AGAIN",
                    game_.ElapsedSeconds(), game_.KillCount());
                break;
        }
    }
    if (length <= 0) {
        return {};
    }
    const std::size_t safeLength = std::min(static_cast<std::size_t>(length),
                                            buffer.size() - 1u);
    return {buffer.data(), safeLength};
}

std::string_view WarGame::ActionPanelText(std::span<char> buffer) noexcept {
    if (buffer.empty()) {
        return {};
    }
    int length = 0;
    if (helpVisible_) {
        length = std::snprintf(buffer.data(), buffer.size(),
                               "SELECT\nMOVE\nATTACK\nSTRIKE\nBACK");
    } else {
        switch (game_.Screen()) {
            case Game::GameScreen::MainMenu:
                length = std::snprintf(
                    buffer.data(), buffer.size(),
                    "1 VALLEY %s\n"
                    "2 STRAIT %s\n"
                    "3 DESERT %s\n"
                    "HOW TO PLAY\n"
                    "SAVE %d/%d",
                    game_.IsScenarioUnlocked(0) ? "OPEN" : "LOCK",
                    game_.IsScenarioUnlocked(1) ? "OPEN" : "LOCK",
                    game_.IsScenarioUnlocked(2) ? "OPEN" : "LOCK",
                    game_.UnlockedScenarioCount(), Game::kScenarioCount);
                break;
            case Game::GameScreen::Playing:
            case Game::GameScreen::Paused:
                length = std::snprintf(
                    buffer.data(), buffer.size(),
                    "%s\n"
                    "%s\n"
                    "NEXT UNIT\n"
                    "SPEED %dX\n"
                    "MENU / RETRY",
                    game_.Screen() == Game::GameScreen::Paused ? "RESUME" : "PAUSE",
                    game_.IsStrikeArmed() ? "STRIKE ARMED" : "STRIKE 40CP",
                    static_cast<int>(game_.SpeedMultiplier()));
                break;
            case Game::GameScreen::Victory:
                length = std::snprintf(buffer.data(), buffer.size(),
                                       "RETRY\nNEXT MISSION\n\n\nMAIN MENU");
                break;
            case Game::GameScreen::Defeat:
                length = std::snprintf(buffer.data(), buffer.size(),
                                       "RETRY\n\n\n\nMAIN MENU");
                break;
        }
    }
    if (length <= 0) {
        return {};
    }
    const std::size_t safeLength = std::min(static_cast<std::size_t>(length),
                                            buffer.size() - 1u);
    return {buffer.data(), safeLength};
}

}  // namespace EnginePreview::Platform::Android