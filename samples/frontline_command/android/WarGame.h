#pragma once

#include "Engine/Core/Engine.h"
#include "samples/frontline_command/TacticsGame.h"
#include "Engine/VFX/VfxManager.h"
#include "Engine/Vehicle/Vehicle.h"
#include "Platform/Android/GameAudio.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace EnginePreview::Platform::Android {

// Builds the native 3D presentation for the tactics game. The simulation stays
// in Engine/Game; this class owns scene geometry, unit models, camera controls,
// HUD formatting, and VFX translation.
class WarGame final {
public:
    bool Initialize(EngineCore::Engine& engine,
                    EngineCore::VFX::VfxManager& vfx) noexcept;
    void Shutdown() noexcept;
    void Update(double deltaSeconds) noexcept;

    EngineCore::Scene::Scene* ActiveScene() const noexcept { return scene_; }
    EngineCore::Game::TacticsGame& Simulation() noexcept { return game_; }
    const EngineCore::Game::TacticsGame& Simulation() const noexcept { return game_; }

    bool StartScenario(std::size_t scenarioIndex) noexcept;
    bool StartSkirmish(std::size_t scenarioIndex) noexcept;
    void RestartScenario() noexcept;
    void ReturnToMenu() noexcept;
    void HandleWorldTap(const EngineCore::Math::Vector3& worldPoint) noexcept;
    void HandleAction(std::size_t row, bool rightHalf) noexcept;
    void SetApplicationPaused(bool paused) noexcept;
    void ShowCampaign() noexcept;
    void ShowSkirmish() noexcept;
    void ShowBriefing(std::size_t scenarioIndex) noexcept;
    void ShowSettings() noexcept;
    void ShowHelp() noexcept;
    bool HandleBack() noexcept;

    int VfxQualityLevel() const noexcept { return vfxQualityLevel_; }
    int BestScore(std::size_t scenarioIndex) const noexcept;
    int BestStars(std::size_t scenarioIndex) const noexcept;

    bool ScreenToGround(float x, float y, std::uint32_t width,
                        std::uint32_t height,
                        EngineCore::Math::Vector3& ground) const noexcept;
    void PanCameraPixels(float deltaX, float deltaY,
                         std::uint32_t viewportHeight) noexcept;
    void ZoomCamera(float heightMultiplier) noexcept;
    void FocusSelectedUnit() noexcept;

    std::string_view OverlayText(std::span<char> buffer) noexcept;
    std::string_view ActionPanelText(std::span<char> buffer) noexcept;

    bool LoadProgress(const char* path) noexcept;
    bool SaveProgress(const char* path) const noexcept;
    void SetProgressPath(std::string path) { progressPath_ = std::move(path); }
    void SetAudio(GameAudio* audio) noexcept;
    bool SoundEnabled() const noexcept { return soundEnabled_; }
    void SetSoundEnabled(bool enabled) noexcept;
    bool TutorialCompleted() const noexcept { return tutorialCompleted_; }
    int TutorialStep() const noexcept { return tutorialStep_; }

private:
    struct UnitVisual final {
        std::uint32_t unitId = 0;
        EngineCore::Scene::SceneObjectId root = 0;
        EngineCore::Scene::SceneObjectId healthRoot = 0;
        EngineCore::Scene::SceneObjectId healthFill = 0;
        std::shared_ptr<EngineCore::VehicleSystem::Vehicle> vehicle{};
    };

    void BuildMenuScene() noexcept;
    void BuildScenarioScene() noexcept;
    void BuildCommonScene(const char* name) noexcept;
    void BuildTerrain(bool menuTerrain) noexcept;
    void BuildUnitModels() noexcept;
    void CreateUnitVisual(const EngineCore::Game::Unit& unit) noexcept;
    EngineCore::Scene::SceneObject* BuildUnitModel(
        EngineCore::Game::UnitType type, EngineCore::Game::Faction faction,
        EngineCore::Scene::SceneObject* root) noexcept;
    void CreateStaticDisplayUnit(EngineCore::Game::UnitType type,
                                 EngineCore::Game::Faction faction,
                                 const EngineCore::Math::Vector3& position,
                                 float heading) noexcept;
    void SyncVisuals() noexcept;
    void ConsumeEvents() noexcept;
    void ConfigureCamera() noexcept;
    void ClearScene() noexcept;
    EngineCore::Scene::SceneObject* AddPart(
        EngineCore::Scene::SceneObject* parent, const char* name,
        const EngineCore::Geometry::MeshPtr& mesh,
        const EngineCore::Geometry::MaterialPtr& material,
        const EngineCore::Math::Vector3& position,
        const EngineCore::Math::Vector3& scale,
        const EngineCore::Math::Quaternion& rotation = {}) noexcept;
    EngineCore::Geometry::MeshPtr BuildTerrainMesh(
        EngineCore::Game::TerrainType wanted, bool menuTerrain) const noexcept;
    EngineCore::Geometry::MeshPtr BuildRingMesh() const noexcept;
    void UpdateProgressAfterVictory() noexcept;
    void ApplyVfxQuality() noexcept;
    void SaveProfile() const noexcept;
    void CycleDifficulty() noexcept;
    void CycleVfxQuality() noexcept;
    void SetStatus(const char* text, float seconds = 2.0f) noexcept;

    EngineCore::Engine* engine_ = nullptr;
    EngineCore::VFX::VfxManager* vfx_ = nullptr;
    GameAudio* audio_ = nullptr;
    EngineCore::Scene::Scene* scene_ = nullptr;
    EngineCore::Game::TacticsGame game_{};
    std::vector<UnitVisual> unitVisuals_{};
    EngineCore::Scene::SceneObjectId selectionRing_ = 0;
    EngineCore::Scene::SceneObjectId targetRing_ = 0;
    EngineCore::Scene::SceneObjectId strikeRing_ = 0;
    EngineCore::Scene::SceneObjectId waterObject_ = 0;
    EngineCore::Geometry::MaterialPtr blueMaterial_{};
    EngineCore::Geometry::MaterialPtr redMaterial_{};
    EngineCore::Geometry::MaterialPtr darkMaterial_{};
    EngineCore::Geometry::MaterialPtr metalMaterial_{};
    EngineCore::Geometry::MaterialPtr glassMaterial_{};
    EngineCore::Geometry::MaterialPtr healthMaterial_{};
    EngineCore::Geometry::MaterialPtr damageMaterial_{};
    EngineCore::Geometry::MaterialPtr selectionMaterial_{};
    EngineCore::Geometry::MaterialPtr landMaterial_{};
    EngineCore::Geometry::MaterialPtr waterMaterial_{};
    EngineCore::Geometry::MaterialPtr mountainMaterial_{};
    EngineCore::Geometry::MaterialPtr roadMaterial_{};
    EngineCore::Geometry::MeshPtr ringMesh_{};
    std::vector<EngineCore::Geometry::MeshPtr> terrainMeshes_{};
    float visualTimeSeconds_ = 0.0f;
    float statusSeconds_ = 0.0f;
    float strikeMarkerSeconds_ = 0.0f;
    EngineCore::Math::Vector3 strikeMarkerPosition_{};
    bool applicationPaused_ = false;
    bool resetConfirm_ = false;
    bool soundEnabled_ = true;
    bool tutorialCompleted_ = false;
    int tutorialStep_ = 0;
    float tutorialSeconds_ = 0.0f;
    int campaignPage_ = 0;
    int vfxQualityLevel_ = 1;
    std::array<int, EngineCore::Game::kScenarioCount> bestScores_{};
    std::array<int, EngineCore::Game::kScenarioCount> bestStars_{};
    std::string statusText_{};
    std::string progressPath_{};
};

}  // namespace EnginePreview::Platform::Android