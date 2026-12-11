#pragma once

#include "Engine/Core/Math/Vector3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace EnginePreview::EngineCore::Game {

inline constexpr int kBattlefieldColumns = 48;
inline constexpr int kBattlefieldRows = 32;
inline constexpr float kBattlefieldCellSize = 2.0f;
inline constexpr float kSimulationStepSeconds = 1.0f / 60.0f;
inline constexpr float kStrikeCost = 40.0f;
inline constexpr int kScenarioCount = 6;

enum class GameScreen : std::uint8_t {
    MainMenu,
    Campaign,
    Briefing,
    Settings,
    Help,
    Playing,
    Paused,
    Victory,
    Defeat,
};

enum class Difficulty : std::uint8_t {
    Easy,
    Normal,
    Hard,
};

enum class GameMode : std::uint8_t {
    Campaign,
    Skirmish,
};

enum class ScenarioId : std::uint8_t {
    Valley = 0,
    Strait = 1,
    Desert = 2,
    Canyon = 3,
    Harbor = 4,
    Citadel = 5,
};

enum class Faction : std::uint8_t {
    Blue,
    Red,
    Neutral,
};

enum class UnitType : std::uint8_t {
    Infantry,
    Armored,
    Tank,
    Artillery,
    Drone,
    Warship,
    Sam,
    Rocket,
};

enum class UnitDomain : std::uint8_t {
    Land,
    Sea,
    Air,
};

enum class TerrainType : std::uint8_t {
    Land,
    Water,
    Mountain,
};

enum class MissionObjective : std::uint8_t {
    Annihilation,
    Survival,
    Capture,
};

struct Unit final {
    std::uint32_t id = 0;
    UnitType type = UnitType::Infantry;
    Faction faction = Faction::Blue;
    Math::Vector3 position{};
    float headingRadians = 0.0f;
    float health = 1.0f;
    float maxHealth = 1.0f;
    float attackCooldown = 0.0f;
    std::uint32_t targetUnit = 0;
    std::vector<Math::Vector3> path{};
    std::size_t nextWaypoint = 0;
    float aiRepathSeconds = 0.0f;
    bool explicitAttack = false;
    bool alive = true;
};

struct Projectile final {
    Math::Vector3 position{};
    Math::Vector3 targetPosition{};
    std::uint32_t targetUnit = 0;
    Faction faction = Faction::Blue;
    UnitType sourceType = UnitType::Infantry;
    float speed = 30.0f;
    float damage = 1.0f;
    float areaRadius = 0.0f;
    float lifetime = 2.0f;
    bool active = true;
};

struct PendingStrike final {
    Math::Vector3 position{};
    float delaySeconds = 0.8f;
    float radius = 6.0f;
    float damage = 120.0f;
    bool active = true;
};

struct GameEvent final {
    enum class Type : std::uint8_t {
        Shot,
        Impact,
        Explosion,
        OrderRejected,
        StrikeOrdered,
        Victory,
        Defeat,
        WaveIncoming,
    };

    Type type = Type::Impact;
    Math::Vector3 position{};
    float radius = 1.0f;
    Faction faction = Faction::Blue;
    UnitType sourceType = UnitType::Infantry;
};

struct ScenarioInfo final {
    ScenarioId id = ScenarioId::Valley;
    const char* name = "";
    const char* region = "";
    const char* briefing = "";
    const char* objective = "";
    float timeLimitSeconds = 240.0f;
    float parTimeSeconds = 180.0f;
    MissionObjective objectiveType = MissionObjective::Annihilation;
};

struct UnitStats final {
    UnitDomain domain = UnitDomain::Land;
    float maxHealth = 100.0f;
    float speed = 3.0f;
    float radius = 0.7f;
    float attackRange = 8.0f;
    float damage = 10.0f;
    float cooldownSeconds = 1.0f;
    float projectileSpeed = 30.0f;
    float impactRadius = 0.0f;
};

// Deterministic, platform-independent real-time tactics simulation. Rendering,
// touch input, audio, and persistence are deliberately kept outside this class.
class TacticsGame final {
public:
    TacticsGame();

    void ResetToMenu() noexcept;
    void ShowCampaign() noexcept;
    void ShowSkirmish() noexcept;
    void ShowBriefing(std::size_t scenarioIndex) noexcept;
    void ShowSettings() noexcept;
    void ShowHelp() noexcept;
    bool StartScenario(ScenarioId scenario) noexcept;
    bool StartScenario(std::size_t scenarioIndex) noexcept;
    bool StartSkirmish(std::size_t scenarioIndex) noexcept;
    void RestartScenario() noexcept;
    void Update(double deltaSeconds) noexcept;

    bool SelectAt(const Math::Vector3& worldPoint, float extraRadius = 1.0f) noexcept;
    bool CommandAt(const Math::Vector3& worldPoint) noexcept;
    bool SelectNextUnit() noexcept;
    bool StopSelectedUnit() noexcept;
    bool ArmStrike() noexcept;
    void CancelStrike() noexcept;
    void TogglePause() noexcept;
    void SetPaused(bool paused) noexcept;
    void ToggleSpeed() noexcept;
    void SetSpeed(float speed) noexcept;

    GameScreen Screen() const noexcept { return screen_; }
    ScenarioId CurrentScenario() const noexcept { return scenario_; }
    const ScenarioInfo& CurrentScenarioInfo() const noexcept;
    static const std::array<ScenarioInfo, kScenarioCount>& Scenarios() noexcept;
    static UnitStats StatsFor(UnitType type) noexcept;
    static const char* UnitName(UnitType type) noexcept;

    const std::vector<Unit>& Units() const noexcept { return units_; }
    const Unit* FindUnit(std::uint32_t id) const noexcept;
    const Unit* SelectedUnit() const noexcept;
    std::uint32_t SelectedUnitId() const noexcept { return selectedUnit_; }
    const std::vector<GameEvent>& Events() const noexcept { return events_; }
    const std::vector<TerrainType>& Terrain() const noexcept { return terrain_; }
    TerrainType TerrainAtCell(int column, int row) const noexcept;
    TerrainType TerrainAtWorld(const Math::Vector3& world) const noexcept;
    static Math::Vector3 CellCenter(int column, int row) noexcept;
    static bool WorldToCell(const Math::Vector3& world, int& column, int& row) noexcept;
    static bool IsInsideWorld(const Math::Vector3& world) noexcept;

    float TimeRemainingSeconds() const noexcept { return timeRemaining_; }
    float ElapsedSeconds() const noexcept { return elapsedSeconds_; }
    float CommandPoints() const noexcept { return commandPoints_; }
    float SpeedMultiplier() const noexcept { return speedMultiplier_; }
    bool IsStrikeArmed() const noexcept { return strikeArmed_; }
    std::size_t AliveCount(Faction faction) const noexcept;
    int KillCount() const noexcept { return kills_; }
    std::uint32_t RandomState() const noexcept { return randomState_; }

    int UnlockedScenarioCount() const noexcept { return unlockedScenarioCount_; }
    bool IsScenarioUnlocked(std::size_t index) const noexcept;
    void SetUnlockedScenarioCount(int count) noexcept;

    GameMode Mode() const noexcept { return mode_; }
    void SetMode(GameMode mode) noexcept { mode_ = mode; }
    std::size_t SelectedScenarioIndex() const noexcept {
        return static_cast<std::size_t>(scenario_);
    }
    Difficulty CurrentDifficulty() const noexcept { return difficulty_; }
    void SetDifficulty(Difficulty difficulty) noexcept { difficulty_ = difficulty; }
    static const char* DifficultyName(Difficulty difficulty) noexcept;
    int StartingBlueCount() const noexcept { return startingBlueCount_; }
    int BlueLosses() const noexcept;
    int StarsEarned() const noexcept;
    int Score() const noexcept;
    bool IsMissionWon() const noexcept { return screen_ == GameScreen::Victory; }
    MissionObjective Objective() const noexcept { return objective_; }
    float CaptureProgress() const noexcept { return captureProgress_; }
    float CaptureRequiredSeconds() const noexcept { return 10.0f; }
    Math::Vector3 ObjectivePosition() const noexcept { return objectivePosition_; }
    float ObjectiveRadius() const noexcept { return objectiveRadius_; }
    int WaveCount() const noexcept { return waveCount_; }

private:
    bool BuildScenario(ScenarioId scenario) noexcept;
    void SpawnUnit(UnitType type, Faction faction, int column, int row) noexcept;
    Unit* MutableUnit(std::uint32_t id) noexcept;
    std::uint32_t NearestEnemy(const Unit& unit, float maximumDistance) const noexcept;
    bool FindPath(const Unit& unit, const Math::Vector3& destination) noexcept;
    bool HasLineOfSight(const Math::Vector3& from, const Math::Vector3& to,
                        UnitDomain domain) const noexcept;
    bool IsTraversable(int column, int row, UnitDomain domain) const noexcept;
    bool NearestTraversableCell(int column, int row, UnitDomain domain,
                                int& resultColumn, int& resultRow) const noexcept;
    void UpdateUnit(Unit& unit, float deltaSeconds) noexcept;
    void MoveUnit(Unit& unit, float deltaSeconds) noexcept;
    void FireAt(Unit& unit, Unit& target) noexcept;
    void UpdateProjectiles(float deltaSeconds) noexcept;
    void UpdateStrikes(float deltaSeconds) noexcept;
    void ApplyDamage(Unit& target, float damage, Faction sourceFaction,
                     UnitType sourceType, float areaRadius) noexcept;
    void UpdateReinforcements() noexcept;
    void UpdateObjective(float deltaSeconds) noexcept;
    int ScheduledWaveCount() const noexcept;
    void CheckEndConditions() noexcept;
    float RandomRange(float minimum, float maximum) noexcept;
    void AddEvent(GameEvent::Type type, const Math::Vector3& position, float radius,
                  Faction faction, UnitType sourceType) noexcept;

    GameScreen screen_ = GameScreen::MainMenu;
    ScenarioId scenario_ = ScenarioId::Valley;
    GameMode mode_ = GameMode::Campaign;
    Difficulty difficulty_ = Difficulty::Normal;
    std::vector<TerrainType> terrain_{};
    std::vector<Unit> units_{};
    std::vector<Projectile> projectiles_{};
    std::vector<PendingStrike> strikes_{};
    std::vector<GameEvent> events_{};
    std::uint32_t nextUnitId_ = 1;
    std::uint32_t selectedUnit_ = 0;
    std::uint32_t randomState_ = 0x6d2b79f5u;
    float timeRemaining_ = 0.0f;
    float elapsedSeconds_ = 0.0f;
    float commandPoints_ = 50.0f;
    float speedMultiplier_ = 1.0f;
    float accumulator_ = 0.0f;
    int kills_ = 0;
    int startingBlueCount_ = 0;
    int unlockedScenarioCount_ = 1;
    int waveCount_ = 0;
    MissionObjective objective_ = MissionObjective::Annihilation;
    Math::Vector3 objectivePosition_{};
    float objectiveRadius_ = 0.0f;
    float captureProgress_ = 0.0f;
    bool strikeArmed_ = false;
};

}  // namespace EnginePreview::EngineCore::Game