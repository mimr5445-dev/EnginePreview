#include "WarGame.h"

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

const char* VfxQualityName(int level) noexcept {
    if (level <= 0) {
        return "LOW";
    }
    return level >= 2 ? "HIGH" : "NORMAL";
}

void FormatMissionLine(char* buffer, std::size_t size, std::size_t index,
                       bool unlocked, int stars) noexcept {
    if (buffer == nullptr || size == 0) {
        return;
    }
    const auto& mission = Game::TacticsGame::Scenarios()[index];
    if (!unlocked) {
        std::snprintf(buffer, size, "%zu %s LK", index + 1u, mission.name);
    } else if (stars > 0) {
        std::snprintf(buffer, size, "%zu %s %.*s", index + 1u, mission.name,
                      std::clamp(stars, 1, 3), "***");
    } else {
        std::snprintf(buffer, size, "%zu %s", index + 1u, mission.name);
    }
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
    if (engine_ != nullptr && engine_->IsInitialized()) {
        ClearScene();
    } else {
        // Android can report APP_CMD_DESTROY before the native loop exits.
        // Engine::Shutdown has already destroyed the scene graph by then.
        scene_ = nullptr;
        unitVisuals_.clear();
        terrainMeshes_.clear();
        selectionRing_ = 0;
        targetRing_ = 0;
        strikeRing_ = 0;
    }
    engine_ = nullptr;
    vfx_ = nullptr;
    audio_ = nullptr;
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
    waterObject_ = 0;
}

bool WarGame::StartScenario(std::size_t scenarioIndex) noexcept {
    if (!game_.StartScenario(scenarioIndex)) {
        return false;
    }
    statusText_.clear();
    statusSeconds_ = 0.0f;
    strikeMarkerSeconds_ = 0.0f;
    tutorialStep_ = scenarioIndex == 0u && !tutorialCompleted_ ? 1 : 0;
    tutorialSeconds_ = 0.0f;
    BuildScenarioScene();
    return true;
}

bool WarGame::StartSkirmish(std::size_t scenarioIndex) noexcept {
    if (!game_.StartSkirmish(scenarioIndex)) {
        return false;
    }
    statusText_.clear();
    statusSeconds_ = 0.0f;
    strikeMarkerSeconds_ = 0.0f;
    tutorialStep_ = scenarioIndex == 0u && !tutorialCompleted_ ? 1 : 0;
    tutorialSeconds_ = 0.0f;
    BuildScenarioScene();
    return true;
}

void WarGame::RestartScenario() noexcept {
    game_.RestartScenario();
    statusText_.clear();
    statusSeconds_ = 0.0f;
    strikeMarkerSeconds_ = 0.0f;
    BuildScenarioScene();
}

void WarGame::ReturnToMenu() noexcept {
    game_.ResetToMenu();
    statusText_.clear();
    statusSeconds_ = 0.0f;
    strikeMarkerSeconds_ = 0.0f;
    resetConfirm_ = false;
    BuildMenuScene();
}

void WarGame::ShowCampaign() noexcept {
    game_.ShowCampaign();
    resetConfirm_ = false;
    BuildMenuScene();
}

void WarGame::ShowSkirmish() noexcept {
    game_.ShowSkirmish();
    resetConfirm_ = false;
    BuildMenuScene();
}

void WarGame::ShowBriefing(std::size_t scenarioIndex) noexcept {
    if (!game_.IsScenarioUnlocked(scenarioIndex)) {
        SetStatus("MISSION LOCKED", 1.5f);
        return;
    }
    game_.ShowBriefing(scenarioIndex);
    campaignPage_ = static_cast<int>(scenarioIndex / 3u);
    resetConfirm_ = false;
    BuildMenuScene();
}

void WarGame::ShowSettings() noexcept {
    game_.ShowSettings();
    resetConfirm_ = false;
    BuildMenuScene();
}

void WarGame::ShowHelp() noexcept {
    game_.ShowHelp();
    resetConfirm_ = false;
    BuildMenuScene();
}

void WarGame::HandleWorldTap(const Math::Vector3& worldPoint) noexcept {
    if (game_.Screen() != Game::GameScreen::Playing) {
        return;
    }
    if (audio_ != nullptr) {
        audio_->Play(GameAudio::Cue::Ui, 0.7f);
    }
    if (game_.IsStrikeArmed()) {
        game_.CommandAt(worldPoint);
        strikeMarkerPosition_ = worldPoint;
        strikeMarkerSeconds_ = 1.0f;
        SetStatus("STRIKE INBOUND", 1.2f);
        if (tutorialStep_ == 3) {
            tutorialStep_ = 0;
            tutorialCompleted_ = true;
            SaveProfile();
        }
        return;
    }
    if (game_.SelectAt(worldPoint)) {
        if (const Game::Unit* selected = game_.SelectedUnit(); selected != nullptr) {
            SetStatus(Game::TacticsGame::UnitName(selected->type), 1.0f);
            if (tutorialStep_ == 1 && selected->faction == Game::Faction::Blue) {
                tutorialStep_ = 2;
                tutorialSeconds_ = 0.0f;
            }
            if (audio_ != nullptr) {
                audio_->Play(selected->type == Game::UnitType::Warship
                                 ? GameAudio::Cue::ShipHorn
                                 : GameAudio::Cue::Spawn);
            }
        }
        return;
    }
    if (game_.CommandAt(worldPoint)) {
        const bool attack = game_.SelectedUnit() != nullptr &&
            game_.FindUnit(game_.SelectedUnit()->targetUnit) != nullptr;
        SetStatus(attack ? "ATTACK ORDER" : "MOVE ORDER", 1.0f);
        if (tutorialStep_ == 2) {
            tutorialStep_ = 3;
            tutorialSeconds_ = 0.0f;
        }
        if (audio_ != nullptr) {
            audio_->Play(attack ? GameAudio::Cue::AttackOrder
                                : GameAudio::Cue::MoveOrder);
        }
    }
}

void WarGame::HandleAction(std::size_t row, bool rightHalf) noexcept {
    if (audio_ != nullptr) {
        audio_->Play(GameAudio::Cue::Ui);
    }
    switch (game_.Screen()) {
        case Game::GameScreen::MainMenu:
            if (row == 0u) {
                ShowCampaign();
            } else if (row == 1u) {
                ShowSkirmish();
            } else if (row == 2u) {
                ShowSettings();
            } else if (row == 3u) {
                ShowHelp();
            }
            break;
        case Game::GameScreen::Campaign: {
            const std::size_t first = static_cast<std::size_t>(campaignPage_ * 3);
            if (row < 3u) {
                ShowBriefing(first + row);
            } else if (row == 3u) {
                campaignPage_ = campaignPage_ == 0 ? 1 : 0;
            } else if (row == 4u) {
                ReturnToMenu();
            }
            break;
        }
        case Game::GameScreen::Briefing:
            if (row == 0u) {
                const std::size_t scenario = game_.SelectedScenarioIndex();
                const bool started = game_.Mode() == Game::GameMode::Campaign
                                         ? StartScenario(scenario)
                                         : StartSkirmish(scenario);
                if (!started) {
                    SetStatus("MISSION LOCKED", 1.5f);
                }
            } else if (row == 1u) {
                CycleDifficulty();
            } else if (row == 3u) {
                if (game_.Mode() == Game::GameMode::Campaign) {
                    ShowCampaign();
                } else {
                    ShowSkirmish();
                }
            } else if (row == 4u) {
                ReturnToMenu();
            }
            break;
        case Game::GameScreen::Settings:
            if (row == 0u) {
                CycleDifficulty();
            } else if (row == 1u) {
                CycleVfxQuality();
            } else if (row == 2u) {
                if (!resetConfirm_) {
                    resetConfirm_ = true;
                } else {
                    game_.SetUnlockedScenarioCount(1);
                    bestScores_.fill(0);
                    bestStars_.fill(0);
                    tutorialCompleted_ = false;
                    tutorialStep_ = 0;
                    resetConfirm_ = false;
                    SaveProfile();
                }
            } else if (row == 3u) {
                soundEnabled_ = !soundEnabled_;
                if (audio_ != nullptr) {
                    audio_->SetEnabled(soundEnabled_);
                    if (soundEnabled_) {
                        audio_->Play(GameAudio::Cue::Ui);
                    }
                }
                SaveProfile();
            } else if (row == 4u) {
                ReturnToMenu();
            }
            break;
        case Game::GameScreen::Help:
            if (row == 4u) {
                ReturnToMenu();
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
                if (rightHalf) {
                    if (game_.StopSelectedUnit()) {
                        SetStatus("HOLD POSITION", 1.0f);
                    }
                } else {
                    game_.SelectNextUnit();
                }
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
                const std::size_t next = game_.SelectedScenarioIndex() + 1u;
                if (next < Game::kScenarioCount && game_.IsScenarioUnlocked(next)) {
                    const bool started = game_.Mode() == Game::GameMode::Campaign
                                             ? StartScenario(next)
                                             : StartSkirmish(next);
                    if (!started) {
                        ShowCampaign();
                    }
                } else {
                    ShowCampaign();
                }
            } else if (row == 2u) {
                if (game_.Mode() == Game::GameMode::Campaign) {
                    ShowCampaign();
                } else {
                    ShowSkirmish();
                }
            } else if (row == 4u) {
                ReturnToMenu();
            }
            break;
        case Game::GameScreen::Defeat:
            if (row == 0u) {
                RestartScenario();
            } else if (row == 1u) {
                ShowBriefing(game_.SelectedScenarioIndex());
            } else if (row == 2u) {
                if (game_.Mode() == Game::GameMode::Campaign) {
                    ShowCampaign();
                } else {
                    ShowSkirmish();
                }
            } else if (row == 4u) {
                ReturnToMenu();
            }
            break;
    }
}

bool WarGame::HandleBack() noexcept {
    if (audio_ != nullptr) {
        audio_->Play(GameAudio::Cue::Ui);
    }
    switch (game_.Screen()) {
        case Game::GameScreen::MainMenu:
            return false;
        case Game::GameScreen::Campaign:
            ReturnToMenu();
            return true;
        case Game::GameScreen::Briefing:
            if (game_.Mode() == Game::GameMode::Campaign) {
                ShowCampaign();
            } else {
                ShowSkirmish();
            }
            return true;
        case Game::GameScreen::Settings:
        case Game::GameScreen::Help:
            ReturnToMenu();
            return true;
        case Game::GameScreen::Playing:
            if (game_.IsStrikeArmed()) {
                game_.CancelStrike();
            } else {
                game_.TogglePause();
            }
            return true;
        case Game::GameScreen::Paused:
            game_.TogglePause();
            return true;
        case Game::GameScreen::Victory:
        case Game::GameScreen::Defeat:
            if (game_.Mode() == Game::GameMode::Campaign) {
                ShowCampaign();
            } else {
                ShowSkirmish();
            }
            return true;
    }
    return false;
}

void WarGame::SetAudio(GameAudio* audio) noexcept {
    audio_ = audio;
    if (audio_ != nullptr) {
        audio_->SetEnabled(soundEnabled_);
    }
}

void WarGame::SetSoundEnabled(bool enabled) noexcept {
    soundEnabled_ = enabled;
    if (audio_ != nullptr) {
        audio_->SetEnabled(soundEnabled_);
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
    if (scene_ != nullptr) {
        if (SceneObject* water = scene_->Graph().FindObject(waterObject_);
            water != nullptr) {
            water->GetTransform().SetPosition(
                {0.0f, 0.035f * std::sin(visualTimeSeconds_ * 0.85f), 0.0f});
        }
    }
    statusSeconds_ = std::max(0.0f, statusSeconds_ - dt);
    strikeMarkerSeconds_ = std::max(0.0f, strikeMarkerSeconds_ - dt);

    if (applicationPaused_) {
        return;
    }
    if (tutorialStep_ > 0) {
        tutorialSeconds_ += dt;
        const float timeout = tutorialStep_ == 1 ? 45.0f
            : (tutorialStep_ == 2 ? 35.0f : 22.0f);
        if (tutorialSeconds_ >= timeout) {
            if (tutorialStep_ < 3) {
                ++tutorialStep_;
                tutorialSeconds_ = 0.0f;
            } else {
                tutorialStep_ = 0;
                tutorialCompleted_ = true;
                SaveProfile();
            }
        }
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
    if (audio_ != nullptr) {
        audio_->Consume(game_);
    }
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
            case Game::GameEvent::Type::WaveIncoming:
                SetStatus("ENEMY WAVE", 2.5f);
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

int WarGame::BestScore(std::size_t scenarioIndex) const noexcept {
    return scenarioIndex < bestScores_.size() ? bestScores_[scenarioIndex] : 0;
}

int WarGame::BestStars(std::size_t scenarioIndex) const noexcept {
    return scenarioIndex < bestStars_.size() ? bestStars_[scenarioIndex] : 0;
}

void WarGame::CycleDifficulty() noexcept {
    int next = static_cast<int>(game_.CurrentDifficulty()) + 1;
    if (next > static_cast<int>(Game::Difficulty::Hard)) {
        next = 0;
    }
    game_.SetDifficulty(static_cast<Game::Difficulty>(next));
    SaveProfile();
}

void WarGame::CycleVfxQuality() noexcept {
    vfxQualityLevel_ = (vfxQualityLevel_ + 1) % 3;
    ApplyVfxQuality();
    SaveProfile();
}

void WarGame::ApplyVfxQuality() noexcept {
    if (vfx_ == nullptr) {
        return;
    }
    VFX::VfxQualityProfile profile = vfx_->QualityProfile();
    if (vfxQualityLevel_ == 0) {
        profile.maxTotalParticles = 3072;
        profile.maxActiveEffects = 16;
        profile.emissionScale = 0.55f;
        profile.dynamicLights = false;
    } else if (vfxQualityLevel_ == 2) {
        profile.maxTotalParticles = 8192;
        profile.maxActiveEffects = 32;
        profile.emissionScale = 1.10f;
        profile.dynamicLights = true;
    } else {
        profile.maxTotalParticles = 6144;
        profile.maxActiveEffects = 24;
        profile.emissionScale = 0.90f;
        profile.dynamicLights = true;
    }
    vfx_->SetQualityProfile(profile);
}

void WarGame::SaveProfile() const noexcept {
    if (!progressPath_.empty()) {
        SaveProgress(progressPath_.c_str());
    }
}

void WarGame::UpdateProgressAfterVictory() noexcept {
    const std::size_t scenario = game_.SelectedScenarioIndex();
    if (scenario < bestScores_.size()) {
        bestScores_[scenario] = std::max(bestScores_[scenario], game_.Score());
        bestStars_[scenario] = std::max(bestStars_[scenario], game_.StarsEarned());
    }
    SaveProfile();
}

bool WarGame::LoadProgress(const char* path) noexcept {
    if (path == nullptr || *path == '\0') {
        return false;
    }
    std::FILE* file = std::fopen(path, "rb");
    if (file == nullptr) {
        return false;
    }
    char magic[32]{};
    int unlocked = 1;
    int difficulty = static_cast<int>(Game::Difficulty::Normal);
    int vfxQuality = 1;
    int soundEnabled = 1;
    int tutorialCompleted = 0;
    if (std::fgets(magic, sizeof(magic), file) == nullptr) {
        std::fclose(file);
        return false;
    }
    const bool version4 = std::strcmp(magic, "FRONTLINE4\n") == 0;
    const bool version3 = std::strcmp(magic, "FRONTLINE3\n") == 0;
    const bool modern = std::strcmp(magic, "FRONTLINE2\n") == 0;
    const bool legacy = std::strcmp(magic, "FRONTLINE1\n") == 0;
    if ((!version4 && !version3 && !modern && !legacy) ||
        (version4 && std::fscanf(file, "%d %d %d %d %d", &unlocked, &difficulty,
                                 &vfxQuality, &soundEnabled,
                                 &tutorialCompleted) != 5) ||
        (version3 && std::fscanf(file, "%d %d %d %d", &unlocked, &difficulty,
                                 &vfxQuality, &soundEnabled) != 4) ||
        (modern && std::fscanf(file, "%d %d %d", &unlocked, &difficulty,
                               &vfxQuality) != 3) ||
        (legacy && std::fscanf(file, "%d", &unlocked) != 1)) {
        std::fclose(file);
        return false;
    }
    std::array<int, EngineCore::Game::kScenarioCount> scores{};
    std::array<int, EngineCore::Game::kScenarioCount> stars{};
    if (modern || version3 || version4) {
        for (std::size_t index = 0; index < scores.size(); ++index) {
            if (std::fscanf(file, "%d %d", &scores[index], &stars[index]) != 2) {
                scores[index] = 0;
                stars[index] = 0;
            }
        }
    }
    std::fclose(file);
    game_.SetUnlockedScenarioCount(unlocked);
    game_.SetDifficulty(static_cast<Game::Difficulty>(std::clamp(difficulty, 0, 2)));
    vfxQualityLevel_ = std::clamp(vfxQuality, 0, 2);
    soundEnabled_ = soundEnabled != 0;
    tutorialCompleted_ = tutorialCompleted != 0;
    if (audio_ != nullptr) {
        audio_->SetEnabled(soundEnabled_);
    }
    for (std::size_t index = 0; index < scores.size(); ++index) {
        bestScores_[index] = std::max(0, scores[index]);
        bestStars_[index] = std::clamp(stars[index], 0, 3);
    }
    ApplyVfxQuality();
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
    int written = std::fprintf(
        file, "FRONTLINE4\n%d %d %d %d %d\n", game_.UnlockedScenarioCount(),
        static_cast<int>(game_.CurrentDifficulty()), vfxQualityLevel_,
        soundEnabled_ ? 1 : 0, tutorialCompleted_ ? 1 : 0);
    for (std::size_t index = 0; index < bestScores_.size(); ++index) {
        written += std::fprintf(file, "%d %d\n", bestScores_[index],
                                bestStars_[index]);
    }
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
    if (landMaterial_ != nullptr) {
        landMaterial_->baseColor = {0.29f, 0.37f, 0.20f};
    }
    if (waterMaterial_ != nullptr) {
        waterMaterial_->baseColor = {0.035f, 0.22f, 0.34f};
    }
    if (mountainMaterial_ != nullptr) {
        mountainMaterial_->baseColor = {0.31f, 0.29f, 0.25f};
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
    if (landMaterial_ != nullptr && waterMaterial_ != nullptr &&
        mountainMaterial_ != nullptr) {
        switch (game_.CurrentScenario()) {
            case Game::ScenarioId::Valley:
                landMaterial_->baseColor = {0.25f, 0.37f, 0.18f};
                waterMaterial_->baseColor = {0.035f, 0.22f, 0.34f};
                mountainMaterial_->baseColor = {0.30f, 0.31f, 0.25f};
                break;
            case Game::ScenarioId::Strait:
                landMaterial_->baseColor = {0.30f, 0.37f, 0.23f};
                waterMaterial_->baseColor = {0.025f, 0.20f, 0.36f};
                mountainMaterial_->baseColor = {0.32f, 0.31f, 0.28f};
                break;
            case Game::ScenarioId::Desert:
                landMaterial_->baseColor = {0.52f, 0.40f, 0.22f};
                waterMaterial_->baseColor = {0.04f, 0.24f, 0.34f};
                mountainMaterial_->baseColor = {0.43f, 0.34f, 0.24f};
                break;
            case Game::ScenarioId::Canyon:
                landMaterial_->baseColor = {0.36f, 0.31f, 0.20f};
                waterMaterial_->baseColor = {0.04f, 0.21f, 0.32f};
                mountainMaterial_->baseColor = {0.39f, 0.32f, 0.25f};
                break;
            case Game::ScenarioId::Harbor:
                landMaterial_->baseColor = {0.29f, 0.36f, 0.22f};
                waterMaterial_->baseColor = {0.02f, 0.25f, 0.36f};
                mountainMaterial_->baseColor = {0.30f, 0.30f, 0.27f};
                break;
            case Game::ScenarioId::Citadel:
                landMaterial_->baseColor = {0.25f, 0.28f, 0.20f};
                waterMaterial_->baseColor = {0.03f, 0.18f, 0.29f};
                mountainMaterial_->baseColor = {0.28f, 0.27f, 0.25f};
                break;
        }
    }
    BuildTerrain(false);
    if (scene_ != nullptr && scene_->Lights().DirectionalLightCount() > 0u) {
        auto& lights = scene_->Lights();
        auto& sun = lights.DirectionalLightAt(0);
        switch (game_.CurrentScenario()) {
            case Game::ScenarioId::Valley:
                lights.ambientColor = {0.38f, 0.45f, 0.56f};
                lights.ambientIntensity = 0.30f;
                sun.color = {1.0f, 0.93f, 0.80f};
                sun.intensity = 3.6f;
                break;
            case Game::ScenarioId::Strait:
                lights.ambientColor = {0.34f, 0.45f, 0.58f};
                lights.ambientIntensity = 0.34f;
                sun.color = {0.94f, 0.97f, 1.0f};
                sun.intensity = 3.8f;
                break;
            case Game::ScenarioId::Desert:
                lights.ambientColor = {0.52f, 0.42f, 0.31f};
                lights.ambientIntensity = 0.36f;
                sun.color = {1.0f, 0.82f, 0.57f};
                sun.intensity = 4.1f;
                break;
            case Game::ScenarioId::Canyon:
                lights.ambientColor = {0.43f, 0.35f, 0.31f};
                lights.ambientIntensity = 0.27f;
                sun.color = {1.0f, 0.69f, 0.42f};
                sun.intensity = 3.3f;
                break;
            case Game::ScenarioId::Harbor:
                lights.ambientColor = {0.33f, 0.43f, 0.54f};
                lights.ambientIntensity = 0.32f;
                sun.color = {0.89f, 0.93f, 1.0f};
                sun.intensity = 3.2f;
                break;
            case Game::ScenarioId::Citadel:
                lights.ambientColor = {0.24f, 0.28f, 0.40f};
                lights.ambientIntensity = 0.24f;
                lights.environmentIntensity = 0.32f;
                sun.color = {0.85f, 0.73f, 0.62f};
                sun.intensity = 2.8f;
                break;
        }
    }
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
            if (terrainTypes[index] == Game::TerrainType::Water) {
                waterObject_ = object->Id();
            }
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
    UnitVisual visual{};
    visual.unitId = unit.id;
    // Armored cars use the engine's Vehicle System for their wheeled chassis,
    // while the other unit families use the procedural military models below.
    if (unit.type == Game::UnitType::Armored) {
        auto vehicle = std::make_shared<EngineCore::VehicleSystem::Vehicle>();
        EngineCore::VehicleSystem::VehicleConfig config{};
        config.driveMode = EngineCore::VehicleSystem::VehicleDriveMode::Wheeled;
        auto model = EngineCore::VehicleSystem::VehicleModel::ProceduralLowPoly();
        model.bodyMaterial = unit.faction == Game::Faction::Blue ? blueMaterial_
                                                               : redMaterial_;
        model.cabinMaterial = glassMaterial_;
        model.trimMaterial = metalMaterial_;
        model.wheelMaterial = darkMaterial_;
        model.trackMaterial = darkMaterial_;
        if (vehicle->Initialize(scene_->Graph(), config, model,
                                Game::TacticsGame::UnitName(unit.type))) {
            visual.root = vehicle->RootObjectId();
            visual.vehicle = std::move(vehicle);
        }
    }
    if (visual.root == 0) {
        SceneObject* root = scene_->Graph().AddObject(Game::TacticsGame::UnitName(unit.type));
        if (root == nullptr) {
            return;
        }
        BuildUnitModel(unit.type, unit.faction, root);
        visual.root = root->Id();
    }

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
    const Game::GameScreen screen = game_.Screen();
    if (screen != Game::GameScreen::Playing &&
        screen != Game::GameScreen::Paused &&
        screen != Game::GameScreen::Victory &&
        screen != Game::GameScreen::Defeat) {
        return;
    }
    // Reinforcements enter the simulation after the initial scene build, so
    // give every newly spawned unit a procedural model and health bar.
    for (const Game::Unit& unit : game_.Units()) {
        const bool hasVisual = std::any_of(
            unitVisuals_.begin(), unitVisuals_.end(),
            [&unit](const UnitVisual& visual) { return visual.unitId == unit.id; });
        if (!hasVisual) {
            CreateUnitVisual(unit);
        }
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
        const bool strikeVisible = game_.IsStrikeArmed() || strikeMarkerSeconds_ > 0.0f;
        const bool objectiveVisible =
            game_.Objective() == Game::MissionObjective::Capture &&
            game_.Screen() == Game::GameScreen::Playing;
        ring->SetActive(strikeVisible || objectiveVisible);
        if (strikeVisible || objectiveVisible) {
            const float pulse = 1.0f + 0.08f * std::sin(visualTimeSeconds_ * 8.0f);
            if (strikeVisible) {
                Math::Vector3 position = strikeMarkerPosition_;
                if (game_.IsStrikeArmed() && selected != nullptr) {
                    position = selected->position;
                }
                ring->GetTransform().SetPosition({position.x, 0.18f, position.z});
                ring->GetTransform().SetScale({6.0f * pulse, 1.0f, 6.0f * pulse});
            } else {
                const Math::Vector3 position = game_.ObjectivePosition();
                ring->GetTransform().SetPosition({position.x, 0.16f, position.z});
                ring->GetTransform().SetScale(
                    {game_.ObjectiveRadius() * pulse, 1.0f,
                     game_.ObjectiveRadius() * pulse});
            }
        }
    }
}

std::string_view WarGame::OverlayText(std::span<char> buffer) noexcept {
    if (buffer.empty()) {
        return {};
    }
    int length = 0;
    switch (game_.Screen()) {
        case Game::GameScreen::MainMenu:
            length = std::snprintf(
                buffer.data(), buffer.size(),
                "FRONTLINE\n"
                "COMMAND\n"
                "RELEASE 3.0\n"
                "CAMPAIGN\n"
                "SKIRMISH\n"
                "SETTINGS\n"
                "HELP\n"
                "SAVE %d/%d",
                game_.UnlockedScenarioCount(), Game::kScenarioCount);
            break;
        case Game::GameScreen::Campaign: {
            int totalStars = 0;
            for (int stars : bestStars_) {
                totalStars += stars;
            }
            const std::size_t first = static_cast<std::size_t>(campaignPage_ * 3);
            char line0[24]{};
            char line1[24]{};
            char line2[24]{};
            FormatMissionLine(line0, sizeof(line0), first,
                              game_.IsScenarioUnlocked(first), BestStars(first));
            FormatMissionLine(line1, sizeof(line1), first + 1u,
                              game_.IsScenarioUnlocked(first + 1u),
                              BestStars(first + 1u));
            FormatMissionLine(line2, sizeof(line2), first + 2u,
                              game_.IsScenarioUnlocked(first + 2u),
                              BestStars(first + 2u));
            length = std::snprintf(
                buffer.data(), buffer.size(),
                "%s\n"
                "PAGE %d/2\n"
                "%s\n"
                "%s\n"
                "%s\n"
                "STARS %d/%d\n"
                "BEST %d\n"
                "%s",
                game_.Mode() == Game::GameMode::Campaign ? "CAMPAIGN" : "SKIRMISH",
                campaignPage_ + 1, line0, line1, line2, totalStars,
                Game::kScenarioCount * 3, BestScore(first),
                statusSeconds_ > 0.0f ? statusText_.c_str() : "SELECT MISSION");
            break;
        }
        case Game::GameScreen::Briefing: {
            const Game::ScenarioInfo& mission = game_.CurrentScenarioInfo();
            const int seconds = static_cast<int>(mission.parTimeSeconds);
            length = std::snprintf(
                buffer.data(), buffer.size(),
                "MISSION %zu\n"
                "%s\n"
                "%s\n"
                "%s\n"
                "PAR %02d:%02d\n"
                "BEST %d %d*\n"
                "%s\n"
                "TAP START",
                game_.SelectedScenarioIndex() + 1u, mission.name,
                mission.region, Game::TacticsGame::DifficultyName(
                                    game_.CurrentDifficulty()),
                seconds / 60, seconds % 60,
                BestScore(game_.SelectedScenarioIndex()),
                BestStars(game_.SelectedScenarioIndex()),
                mission.objectiveType == Game::MissionObjective::Survival
                    ? "SURVIVE ATTACK"
                    : (mission.objectiveType == Game::MissionObjective::Capture
                           ? "CAPTURE ZONE"
                           : "DESTROY RED"));
            break;
        }
        case Game::GameScreen::Settings:
            length = std::snprintf(
                buffer.data(), buffer.size(),
                "SETTINGS\n"
                "DIFFICULTY\n"
                "%s\n"
                "VFX QUALITY\n"
                "%s\n"
                "SOUND\n"
                "%s\n"
                "PROFILE %s\n"
                "TAP TO CHANGE",
                Game::TacticsGame::DifficultyName(game_.CurrentDifficulty()),
                VfxQualityName(vfxQualityLevel_), soundEnabled_ ? "ON" : "OFF",
                resetConfirm_ ? "CONFIRM" : "AUTO SAVE");
            break;
        case Game::GameScreen::Help:
            length = std::snprintf(
                buffer.data(), buffer.size(),
                "HOW TO PLAY\n"
                "TAP UNIT: SEL\n"
                "TAP GROUND: GO\n"
                "TAP ENEMY:FIRE\n"
                "STRIKE:ARM+TAP\n"
                "DRAG/PINCH MAP\n"
                "KILL ALL RED\n"
                "BACK: PANEL");
            break;
        case Game::GameScreen::Playing:
        case Game::GameScreen::Paused: {
            const Game::Unit* selected = game_.SelectedUnit();
            const int seconds = static_cast<int>(std::ceil(game_.TimeRemainingSeconds()));
            const int minutes = seconds / 60;
            const int remainingSeconds = seconds % 60;
            const int selectedHealth = selected != nullptr
                ? static_cast<int>(std::ceil(selected->health)) : 0;
            char statusLine[24]{};
            if (tutorialStep_ == 1) {
                std::snprintf(statusLine, sizeof(statusLine), "TUTORIAL:TAP BLUE");
            } else if (tutorialStep_ == 2) {
                std::snprintf(statusLine, sizeof(statusLine), "TUTORIAL:TAP GROUND");
            } else if (tutorialStep_ == 3) {
                std::snprintf(statusLine, sizeof(statusLine), "TUTORIAL:STRIKE");
            } else if (game_.IsStrikeArmed()) {
                std::snprintf(statusLine, sizeof(statusLine), "STRIKE TARGET");
            } else if (statusSeconds_ > 0.0f) {
                std::snprintf(statusLine, sizeof(statusLine), "%s", statusText_.c_str());
            } else if (game_.Objective() == Game::MissionObjective::Capture) {
                const int capturePercent = static_cast<int>(std::round(
                    100.0f * game_.CaptureProgress() /
                    game_.CaptureRequiredSeconds()));
                std::snprintf(statusLine, sizeof(statusLine), "CAP %d%%",
                              capturePercent);
            } else {
                std::snprintf(statusLine, sizeof(statusLine),
                              game_.Objective() == Game::MissionObjective::Survival
                                  ? "SURVIVE"
                                  : "HOLD THE LINE");
            }
            const char* objectiveLine = "KILL ALL RED";
            if (game_.Objective() == Game::MissionObjective::Survival) {
                objectiveLine = "SURVIVE";
            } else if (game_.Objective() == Game::MissionObjective::Capture) {
                objectiveLine = "CAPTURE ZONE";
            }
            length = std::snprintf(
                buffer.data(), buffer.size(),
                "%s\n"
                "B%zu R%zu %02d:%02d\n"
                "CP %03d SP%dX\n"
                "%s HP%d\n"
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
                statusLine, objectiveLine);
            break;
        }
        case Game::GameScreen::Victory: {
            const int stars = game_.StarsEarned();
            const bool campaignComplete =
                game_.Mode() == Game::GameMode::Campaign &&
                game_.SelectedScenarioIndex() + 1u >=
                    static_cast<std::size_t>(Game::kScenarioCount);
            if (campaignComplete) {
                int totalStars = 0;
                for (int value : bestStars_) {
                    totalStars += value;
                }
                length = std::snprintf(
                    buffer.data(), buffer.size(),
                    "CAMPAIGN\n"
                    "COMPLETE\n"
                    "THEATER SECURED\n"
                    "STARS %d/%d\n"
                    "FINAL SCORE %d\n"
                    "KILLS %02d\n"
                    "LOSSES %d\n"
                    "THANK YOU",
                    totalStars, Game::kScenarioCount * 3, game_.Score(),
                    game_.KillCount(), game_.BlueLosses());
            } else {
                length = std::snprintf(
                    buffer.data(), buffer.size(),
                    "VICTORY\n"
                    "STARS %.*s\n"
                    "SCORE %d\n"
                    "TIME %05.1f\n"
                    "KILLS %02d\n"
                    "LOSSES %d\n"
                    "BEST %d\n"
                    "AREA SECURED",
                    std::max(1, stars), "***", game_.Score(),
                    game_.ElapsedSeconds(), game_.KillCount(), game_.BlueLosses(),
                    BestScore(game_.SelectedScenarioIndex()));
            }
            break;
        }
        case Game::GameScreen::Defeat:
            length = std::snprintf(
                buffer.data(), buffer.size(),
                "DEFEAT\n"
                "%s\n"
                "TIME %05.1f\n"
                "KILLS %02d\n"
                "LOSSES %d\n"
                "RETRY MISSION\n"
                "CHANGE TACTICS\n"
                "USE AIR STRIKE",
                game_.TimeRemainingSeconds() <= 0.0f ? "TIME EXPIRED"
                                                     : "FORCES LOST",
                game_.ElapsedSeconds(), game_.KillCount(), game_.BlueLosses());
            break;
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
    switch (game_.Screen()) {
        case Game::GameScreen::MainMenu:
            length = std::snprintf(buffer.data(), buffer.size(),
                                   "CAMPAIGN\nSKIRMISH\nSETTINGS\nHOW TO PLAY\n");
            break;
        case Game::GameScreen::Campaign: {
            const std::size_t first = static_cast<std::size_t>(campaignPage_ * 3);
            char line0[24]{};
            char line1[24]{};
            char line2[24]{};
            FormatMissionLine(line0, sizeof(line0), first,
                              game_.IsScenarioUnlocked(first), BestStars(first));
            FormatMissionLine(line1, sizeof(line1), first + 1u,
                              game_.IsScenarioUnlocked(first + 1u),
                              BestStars(first + 1u));
            FormatMissionLine(line2, sizeof(line2), first + 2u,
                              game_.IsScenarioUnlocked(first + 2u),
                              BestStars(first + 2u));
            length = std::snprintf(
                buffer.data(), buffer.size(), "%s\n%s\n%s\n%s\nMAIN MENU",
                line0, line1, line2,
                campaignPage_ == 0 ? "NEXT PAGE" : "PREV PAGE");
            break;
        }
        case Game::GameScreen::Briefing:
            length = std::snprintf(
                buffer.data(), buffer.size(),
                "START MISSION\nDIFF:%s\n\nCAMPAIGN\nMAIN MENU",
                Game::TacticsGame::DifficultyName(game_.CurrentDifficulty()));
            break;
        case Game::GameScreen::Settings:
            length = std::snprintf(
                buffer.data(), buffer.size(),
                "DIFF:%s\nVFX:%s\nSOUND:%s\n%s\nMAIN MENU",
                Game::TacticsGame::DifficultyName(game_.CurrentDifficulty()),
                VfxQualityName(vfxQualityLevel_), soundEnabled_ ? "ON" : "OFF",
                resetConfirm_ ? "CONFIRM RESET" : "RESET SAVE");
            break;
        case Game::GameScreen::Help:
            length = std::snprintf(buffer.data(), buffer.size(),
                                   "\n\n\n\nBACK");
            break;
        case Game::GameScreen::Playing:
        case Game::GameScreen::Paused:
            length = std::snprintf(
                buffer.data(), buffer.size(),
                "%s\n"
                "%s\n"
                "NEXT / HOLD\n"
                "SPEED %dX\n"
                "MENU / RETRY",
                game_.Screen() == Game::GameScreen::Paused ? "RESUME" : "PAUSE",
                game_.IsStrikeArmed() ? "STRIKE ARMED" : "STRIKE 40CP",
                static_cast<int>(game_.SpeedMultiplier()));
            break;
        case Game::GameScreen::Victory:
            length = std::snprintf(
                buffer.data(), buffer.size(),
                "RETRY\n%s\nCAMPAIGN\n\nMAIN MENU",
                game_.SelectedScenarioIndex() + 1u < Game::kScenarioCount
                    ? "NEXT MISSION"
                    : "CAMPAIGN");
            break;
        case Game::GameScreen::Defeat:
            length = std::snprintf(buffer.data(), buffer.size(),
                                   "RETRY\nBRIEFING\nCAMPAIGN\n\nMAIN MENU");
            break;
    }
    if (length <= 0) {
        return {};
    }
    const std::size_t safeLength = std::min(static_cast<std::size_t>(length),
                                            buffer.size() - 1u);
    return {buffer.data(), safeLength};
}

}  // namespace EnginePreview::Platform::Android
