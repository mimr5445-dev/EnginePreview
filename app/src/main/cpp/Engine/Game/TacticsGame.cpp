#include "Engine/Game/TacticsGame.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace EnginePreview::EngineCore::Game {
namespace {

constexpr int kCellCount = kBattlefieldColumns * kBattlefieldRows;
float DistanceXZ(const Math::Vector3& a, const Math::Vector3& b) noexcept {
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

int CellIndex(int column, int row) noexcept {
    return row * kBattlefieldColumns + column;
}

}  // namespace

TacticsGame::TacticsGame() {
    terrain_.resize(kCellCount, TerrainType::Land);
    units_.reserve(48);
    projectiles_.reserve(128);
    strikes_.reserve(8);
    events_.reserve(128);
}

const std::array<ScenarioInfo, kScenarioCount>& TacticsGame::Scenarios() noexcept {
    static constexpr std::array<ScenarioInfo, kScenarioCount> scenarios{{
        {ScenarioId::Valley, "VALLEY", "RIVER CROSS",
         "Cross the river, destroy the eastern force, and use artillery to break armor.",
         "ELIMINATE THE EASTERN FORCE", 240.0f, 150.0f,
         MissionObjective::Annihilation},
        {ScenarioId::Strait, "STRAIT", "BLOCKADE",
         "Control the channel with ships, drones, and coastal defenses.",
         "BREAK THE NAVAL BLOCKADE", 270.0f, 170.0f,
         MissionObjective::Annihilation},
        {ScenarioId::Desert, "DESERT", "ARMORED STORM",
         "Defeat the armored column in open desert. Air strikes are decisive.",
         "DESTROY THE ARMORED COLUMN", 300.0f, 190.0f,
         MissionObjective::Annihilation},
        {ScenarioId::Canyon, "CANYON", "SIEGE LINE",
         "Force a path through the highland corridor and silence the siege batteries.",
         "CLEAR THE HIGHLAND PASS", 180.0f, 175.0f,
         MissionObjective::Survival},
        {ScenarioId::Harbor, "HARBOR", "BEACHHEAD",
         "Land on the defended coast and establish a beachhead before time expires.",
         "SECURE THE LANDING ZONE", 320.0f, 210.0f,
         MissionObjective::Capture},
        {ScenarioId::Citadel, "CITADEL", "FINAL BATTLE",
         "Commit every available force and break the enemy's final garrison.",
         "DEFEAT THE FINAL GARRISON", 360.0f, 240.0f,
         MissionObjective::Annihilation},
    }};
    return scenarios;
}

UnitStats TacticsGame::StatsFor(UnitType type) noexcept {
    switch (type) {
        case UnitType::Infantry:
            return {UnitDomain::Land, 70.0f, 3.7f, 0.48f, 8.5f, 7.0f, 0.55f, 38.0f, 0.0f};
        case UnitType::Armored:
            return {UnitDomain::Land, 190.0f, 5.0f, 0.82f, 11.0f, 12.0f, 0.80f, 42.0f, 0.5f};
        case UnitType::Tank:
            return {UnitDomain::Land, 340.0f, 3.5f, 1.05f, 14.0f, 36.0f, 1.70f, 34.0f, 1.4f};
        case UnitType::Artillery:
            return {UnitDomain::Land, 150.0f, 2.7f, 0.95f, 25.0f, 52.0f, 3.10f, 24.0f, 3.0f};
        case UnitType::Drone:
            return {UnitDomain::Air, 95.0f, 8.0f, 0.62f, 11.0f, 20.0f, 1.15f, 44.0f, 1.2f};
        case UnitType::Warship:
            return {UnitDomain::Sea, 520.0f, 3.1f, 1.55f, 21.0f, 44.0f, 2.00f, 32.0f, 2.1f};
        case UnitType::Sam:
            return {UnitDomain::Land, 175.0f, 2.8f, 0.90f, 22.0f, 34.0f, 1.80f, 46.0f, 1.4f};
        case UnitType::Rocket:
            return {UnitDomain::Land, 165.0f, 2.9f, 1.00f, 29.0f, 66.0f, 4.00f, 22.0f, 4.2f};
    }
    return {};
}

const char* TacticsGame::UnitName(UnitType type) noexcept {
    switch (type) {
        case UnitType::Infantry: return "INFANTRY";
        case UnitType::Armored: return "ARMORED";
        case UnitType::Tank: return "TANK";
        case UnitType::Artillery: return "ARTILLERY";
        case UnitType::Drone: return "DRONE";
        case UnitType::Warship: return "WARSHIP";
        case UnitType::Sam: return "AIR DEFENSE";
        case UnitType::Rocket: return "ROCKET";
    }
    return "UNIT";
}

const ScenarioInfo& TacticsGame::CurrentScenarioInfo() const noexcept {
    const auto index = static_cast<std::size_t>(scenario_);
    return Scenarios()[std::min(index, Scenarios().size() - 1u)];
}

Math::Vector3 TacticsGame::CellCenter(int column, int row) noexcept {
    return {
        (static_cast<float>(column) - (kBattlefieldColumns - 1) * 0.5f) * kBattlefieldCellSize,
        0.0f,
        (static_cast<float>(row) - (kBattlefieldRows - 1) * 0.5f) * kBattlefieldCellSize,
    };
}

bool TacticsGame::WorldToCell(const Math::Vector3& world, int& column, int& row) noexcept {
    if (!std::isfinite(world.x) || !std::isfinite(world.z)) {
        return false;
    }
    const float localX = world.x / kBattlefieldCellSize +
                         (kBattlefieldColumns - 1) * 0.5f + 0.5f;
    const float localZ = world.z / kBattlefieldCellSize +
                         (kBattlefieldRows - 1) * 0.5f + 0.5f;
    column = static_cast<int>(std::floor(localX));
    row = static_cast<int>(std::floor(localZ));
    return column >= 0 && column < kBattlefieldColumns && row >= 0 &&
           row < kBattlefieldRows;
}

bool TacticsGame::IsInsideWorld(const Math::Vector3& world) noexcept {
    return std::abs(world.x) <= kBattlefieldColumns * kBattlefieldCellSize * 0.5f &&
           std::abs(world.z) <= kBattlefieldRows * kBattlefieldCellSize * 0.5f;
}

TerrainType TacticsGame::TerrainAtCell(int column, int row) const noexcept {
    if (column < 0 || column >= kBattlefieldColumns || row < 0 ||
        row >= kBattlefieldRows || terrain_.empty()) {
        return TerrainType::Mountain;
    }
    return terrain_[static_cast<std::size_t>(CellIndex(column, row))];
}

TerrainType TacticsGame::TerrainAtWorld(const Math::Vector3& world) const noexcept {
    int column = 0;
    int row = 0;
    return WorldToCell(world, column, row) ? TerrainAtCell(column, row)
                                           : TerrainType::Mountain;
}

void TacticsGame::ResetToMenu() noexcept {
    screen_ = GameScreen::MainMenu;
    units_.clear();
    projectiles_.clear();
    strikes_.clear();
    events_.clear();
    selectedUnit_ = 0;
    strikeArmed_ = false;
    accumulator_ = 0.0f;
    speedMultiplier_ = 1.0f;
}

void TacticsGame::ShowCampaign() noexcept {
    mode_ = GameMode::Campaign;
    screen_ = GameScreen::Campaign;
    events_.clear();
}

void TacticsGame::ShowSkirmish() noexcept {
    mode_ = GameMode::Skirmish;
    screen_ = GameScreen::Campaign;
    events_.clear();
}

void TacticsGame::ShowBriefing(std::size_t scenarioIndex) noexcept {
    if (scenarioIndex >= kScenarioCount || !IsScenarioUnlocked(scenarioIndex)) {
        return;
    }
    scenario_ = static_cast<ScenarioId>(scenarioIndex);
    screen_ = GameScreen::Briefing;
    events_.clear();
}

void TacticsGame::ShowSettings() noexcept {
    screen_ = GameScreen::Settings;
    events_.clear();
}

void TacticsGame::ShowHelp() noexcept {
    screen_ = GameScreen::Help;
    events_.clear();
}

bool TacticsGame::StartScenario(ScenarioId scenario) noexcept {
    const auto index = static_cast<std::size_t>(scenario);
    if (index >= kScenarioCount ||
        index >= static_cast<std::size_t>(unlockedScenarioCount_)) {
        return false;
    }
    mode_ = GameMode::Campaign;
    scenario_ = scenario;
    return BuildScenario(scenario);
}

bool TacticsGame::StartScenario(std::size_t scenarioIndex) noexcept {
    if (scenarioIndex >= kScenarioCount) {
        return false;
    }
    return StartScenario(static_cast<ScenarioId>(scenarioIndex));
}

bool TacticsGame::StartSkirmish(std::size_t scenarioIndex) noexcept {
    if (scenarioIndex >= kScenarioCount) {
        return false;
    }
    mode_ = GameMode::Skirmish;
    scenario_ = static_cast<ScenarioId>(scenarioIndex);
    return BuildScenario(scenario_);
}

void TacticsGame::RestartScenario() noexcept {
    BuildScenario(scenario_);
}

bool TacticsGame::BuildScenario(ScenarioId scenario) noexcept {
    terrain_.assign(kCellCount, TerrainType::Land);
    units_.clear();
    projectiles_.clear();
    strikes_.clear();
    events_.clear();
    nextUnitId_ = 1;
    selectedUnit_ = 0;
    kills_ = 0;
    waveCount_ = 0;
    captureProgress_ = 0.0f;
    objective_ = Scenarios()[static_cast<std::size_t>(scenario)].objectiveType;
    objectivePosition_ = CellCenter(
        scenario == ScenarioId::Harbor ? 35 : 24, 16);
    objectiveRadius_ = 4.0f;
    commandPoints_ = 55.0f;
    elapsedSeconds_ = 0.0f;
    accumulator_ = 0.0f;
    strikeArmed_ = false;
    speedMultiplier_ = 1.0f;
    randomState_ = 0x6d2b79f5u + static_cast<std::uint32_t>(scenario) * 0x9e37u;
    timeRemaining_ = Scenarios()[static_cast<std::size_t>(scenario)].timeLimitSeconds;

    if (scenario == ScenarioId::Valley) {
        for (int row = 0; row < kBattlefieldRows; ++row) {
            for (int column = 22; column <= 25; ++column) {
                if (row < 14 || row > 17) {
                    terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                        TerrainType::Water;
                }
            }
        }
        for (int row = 3; row <= 9; ++row) {
            for (int column = 10; column <= 14; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Mountain;
            }
        }
        for (int row = 22; row <= 28; ++row) {
            for (int column = 32; column <= 37; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Mountain;
            }
        }
        SpawnUnit(UnitType::Infantry, Faction::Blue, 4, 10);
        SpawnUnit(UnitType::Infantry, Faction::Blue, 4, 15);
        SpawnUnit(UnitType::Infantry, Faction::Blue, 5, 20);
        SpawnUnit(UnitType::Armored, Faction::Blue, 3, 7);
        SpawnUnit(UnitType::Armored, Faction::Blue, 3, 23);
        SpawnUnit(UnitType::Tank, Faction::Blue, 6, 16);
        SpawnUnit(UnitType::Artillery, Faction::Blue, 4, 12);
        SpawnUnit(UnitType::Drone, Faction::Blue, 7, 15);

        SpawnUnit(UnitType::Infantry, Faction::Red, 42, 8);
        SpawnUnit(UnitType::Infantry, Faction::Red, 43, 15);
        SpawnUnit(UnitType::Infantry, Faction::Red, 42, 22);
        SpawnUnit(UnitType::Armored, Faction::Red, 44, 11);
        SpawnUnit(UnitType::Armored, Faction::Red, 44, 20);
        SpawnUnit(UnitType::Tank, Faction::Red, 41, 16);
        SpawnUnit(UnitType::Artillery, Faction::Red, 44, 16);
        SpawnUnit(UnitType::Sam, Faction::Red, 40, 5);
    } else if (scenario == ScenarioId::Strait) {
        for (int row = 0; row < kBattlefieldRows; ++row) {
            for (int column = 13; column <= 35; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Water;
            }
        }
        for (int row = 14; row <= 17; ++row) {
            for (int column = 0; column < kBattlefieldColumns; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Land;
            }
        }
        for (int row = 5; row <= 9; ++row) {
            for (int column = 40; column <= 45; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Mountain;
            }
        }
        SpawnUnit(UnitType::Warship, Faction::Blue, 20, 8);
        SpawnUnit(UnitType::Warship, Faction::Blue, 20, 24);
        SpawnUnit(UnitType::Drone, Faction::Blue, 9, 10);
        SpawnUnit(UnitType::Armored, Faction::Blue, 7, 15);
        SpawnUnit(UnitType::Infantry, Faction::Blue, 8, 17);
        SpawnUnit(UnitType::Sam, Faction::Blue, 10, 6);
        SpawnUnit(UnitType::Artillery, Faction::Blue, 6, 24);

        SpawnUnit(UnitType::Warship, Faction::Red, 30, 8);
        SpawnUnit(UnitType::Warship, Faction::Red, 30, 24);
        SpawnUnit(UnitType::Drone, Faction::Red, 39, 10);
        SpawnUnit(UnitType::Armored, Faction::Red, 40, 15);
        SpawnUnit(UnitType::Infantry, Faction::Red, 39, 17);
        SpawnUnit(UnitType::Sam, Faction::Red, 37, 6);
        SpawnUnit(UnitType::Rocket, Faction::Red, 42, 24);
    } else if (scenario == ScenarioId::Desert) {
        for (int row = 2; row <= 7; ++row) {
            for (int column = 20; column <= 27; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Mountain;
            }
        }
        for (int row = 24; row <= 29; ++row) {
            for (int column = 18; column <= 29; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Mountain;
            }
        }
        for (int row = 13; row <= 18; ++row) {
            for (int column = 22; column <= 25; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Mountain;
            }
        }
        SpawnUnit(UnitType::Tank, Faction::Blue, 5, 10);
        SpawnUnit(UnitType::Tank, Faction::Blue, 5, 21);
        SpawnUnit(UnitType::Armored, Faction::Blue, 7, 15);
        SpawnUnit(UnitType::Infantry, Faction::Blue, 8, 8);
        SpawnUnit(UnitType::Infantry, Faction::Blue, 8, 23);
        SpawnUnit(UnitType::Artillery, Faction::Blue, 4, 17);
        SpawnUnit(UnitType::Rocket, Faction::Blue, 5, 4);
        SpawnUnit(UnitType::Drone, Faction::Blue, 9, 15);

        SpawnUnit(UnitType::Tank, Faction::Red, 42, 9);
        SpawnUnit(UnitType::Tank, Faction::Red, 42, 22);
        SpawnUnit(UnitType::Armored, Faction::Red, 40, 15);
        SpawnUnit(UnitType::Armored, Faction::Red, 43, 6);
        SpawnUnit(UnitType::Infantry, Faction::Red, 39, 8);
        SpawnUnit(UnitType::Infantry, Faction::Red, 40, 24);
        SpawnUnit(UnitType::Artillery, Faction::Red, 44, 17);
        SpawnUnit(UnitType::Rocket, Faction::Red, 43, 27);
        SpawnUnit(UnitType::Sam, Faction::Red, 38, 5);
    } else if (scenario == ScenarioId::Canyon) {
        for (int row = 0; row < kBattlefieldRows; ++row) {
            if (row < 13 || row > 19) {
                for (int column = 18; column <= 22; ++column) {
                    terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                        TerrainType::Water;
                }
            }
        }
        for (int row = 0; row < kBattlefieldRows; ++row) {
            for (int column = 27; column <= 30; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Mountain;
            }
        }
        for (int row = 12; row <= 19; ++row) {
            for (int column = 27; column <= 30; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Land;
            }
        }
        SpawnUnit(UnitType::Infantry, Faction::Blue, 3, 10);
        SpawnUnit(UnitType::Infantry, Faction::Blue, 3, 16);
        SpawnUnit(UnitType::Infantry, Faction::Blue, 4, 22);
        SpawnUnit(UnitType::Armored, Faction::Blue, 5, 14);
        SpawnUnit(UnitType::Tank, Faction::Blue, 6, 8);
        SpawnUnit(UnitType::Tank, Faction::Blue, 6, 24);
        SpawnUnit(UnitType::Artillery, Faction::Blue, 3, 27);
        SpawnUnit(UnitType::Rocket, Faction::Blue, 2, 6);
        SpawnUnit(UnitType::Drone, Faction::Blue, 9, 15);
        SpawnUnit(UnitType::Sam, Faction::Blue, 5, 12);

        SpawnUnit(UnitType::Infantry, Faction::Red, 42, 9);
        SpawnUnit(UnitType::Infantry, Faction::Red, 43, 16);
        SpawnUnit(UnitType::Infantry, Faction::Red, 42, 23);
        SpawnUnit(UnitType::Armored, Faction::Red, 44, 13);
        SpawnUnit(UnitType::Tank, Faction::Red, 41, 20);
        SpawnUnit(UnitType::Artillery, Faction::Red, 45, 8);
        SpawnUnit(UnitType::Artillery, Faction::Red, 45, 24);
        SpawnUnit(UnitType::Rocket, Faction::Red, 44, 27);
        SpawnUnit(UnitType::Sam, Faction::Red, 40, 5);
        SpawnUnit(UnitType::Sam, Faction::Red, 40, 26);
    } else if (scenario == ScenarioId::Harbor) {
        for (int row = 0; row < kBattlefieldRows; ++row) {
            for (int column = 24; column <= 33; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Water;
            }
        }
        for (int row = 14; row <= 17; ++row) {
            for (int column = 24; column <= 33; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Land;
            }
        }
        for (int row = 0; row < kBattlefieldRows; ++row) {
            for (int column = 17; column <= 20; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Mountain;
            }
        }
        for (int row = 12; row <= 19; ++row) {
            for (int column = 17; column <= 20; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Land;
            }
        }
        SpawnUnit(UnitType::Warship, Faction::Blue, 27, 8);
        SpawnUnit(UnitType::Warship, Faction::Blue, 27, 12);
        SpawnUnit(UnitType::Warship, Faction::Blue, 27, 20);
        SpawnUnit(UnitType::Warship, Faction::Blue, 27, 24);
        SpawnUnit(UnitType::Infantry, Faction::Blue, 4, 12);
        SpawnUnit(UnitType::Infantry, Faction::Blue, 4, 18);
        SpawnUnit(UnitType::Armored, Faction::Blue, 5, 15);
        SpawnUnit(UnitType::Tank, Faction::Blue, 7, 10);
        SpawnUnit(UnitType::Artillery, Faction::Blue, 3, 23);
        SpawnUnit(UnitType::Rocket, Faction::Blue, 2, 8);
        SpawnUnit(UnitType::Drone, Faction::Blue, 10, 15);
        SpawnUnit(UnitType::Sam, Faction::Blue, 5, 6);

        SpawnUnit(UnitType::Warship, Faction::Red, 27, 4);
        SpawnUnit(UnitType::Warship, Faction::Red, 27, 27);
        SpawnUnit(UnitType::Infantry, Faction::Red, 39, 10);
        SpawnUnit(UnitType::Infantry, Faction::Red, 40, 17);
        SpawnUnit(UnitType::Infantry, Faction::Red, 44, 24);
        SpawnUnit(UnitType::Armored, Faction::Red, 41, 15);
        SpawnUnit(UnitType::Tank, Faction::Red, 38, 20);
        SpawnUnit(UnitType::Artillery, Faction::Red, 44, 7);
        SpawnUnit(UnitType::Rocket, Faction::Red, 42, 27);
        SpawnUnit(UnitType::Sam, Faction::Red, 37, 5);
        SpawnUnit(UnitType::Sam, Faction::Red, 37, 26);
    } else {
        for (int row = 0; row < kBattlefieldRows; ++row) {
            for (int column = 19; column <= 21; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Mountain;
            }
        }
        for (int row = 9; row <= 15; ++row) {
            for (int column = 19; column <= 21; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Land;
            }
        }
        for (int row = 24; row <= 29; ++row) {
            for (int column = 19; column <= 21; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Land;
            }
        }
        for (int row = 4; row <= 10; ++row) {
            for (int column = 38; column <= 42; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Mountain;
            }
        }
        for (int row = 22; row <= 27; ++row) {
            for (int column = 38; column <= 42; ++column) {
                terrain_[static_cast<std::size_t>(CellIndex(column, row))] =
                    TerrainType::Mountain;
            }
        }
        SpawnUnit(UnitType::Tank, Faction::Blue, 5, 8);
        SpawnUnit(UnitType::Tank, Faction::Blue, 5, 22);
        SpawnUnit(UnitType::Tank, Faction::Blue, 6, 14);
        SpawnUnit(UnitType::Tank, Faction::Blue, 6, 27);
        SpawnUnit(UnitType::Armored, Faction::Blue, 7, 13);
        SpawnUnit(UnitType::Armored, Faction::Blue, 7, 18);
        SpawnUnit(UnitType::Infantry, Faction::Blue, 4, 11);
        SpawnUnit(UnitType::Infantry, Faction::Blue, 4, 20);
        SpawnUnit(UnitType::Infantry, Faction::Blue, 8, 26);
        SpawnUnit(UnitType::Artillery, Faction::Blue, 2, 15);
        SpawnUnit(UnitType::Artillery, Faction::Blue, 3, 27);
        SpawnUnit(UnitType::Rocket, Faction::Blue, 2, 5);
        SpawnUnit(UnitType::Drone, Faction::Blue, 10, 14);
        SpawnUnit(UnitType::Sam, Faction::Blue, 5, 25);

        SpawnUnit(UnitType::Tank, Faction::Red, 43, 8);
        SpawnUnit(UnitType::Tank, Faction::Red, 43, 22);
        SpawnUnit(UnitType::Armored, Faction::Red, 44, 12);
        SpawnUnit(UnitType::Armored, Faction::Red, 44, 19);
        SpawnUnit(UnitType::Infantry, Faction::Red, 44, 7);
        SpawnUnit(UnitType::Infantry, Faction::Red, 44, 24);
        SpawnUnit(UnitType::Artillery, Faction::Red, 45, 15);
        SpawnUnit(UnitType::Artillery, Faction::Red, 45, 27);
        SpawnUnit(UnitType::Rocket, Faction::Red, 44, 5);
        SpawnUnit(UnitType::Drone, Faction::Red, 38, 16);
        SpawnUnit(UnitType::Sam, Faction::Red, 44, 3);
        SpawnUnit(UnitType::Sam, Faction::Red, 40, 28);
    }

    startingBlueCount_ = 0;
    for (const Unit& unit : units_) {
        if (unit.faction == Faction::Blue) {
            ++startingBlueCount_;
        }
    }
    screen_ = GameScreen::Playing;
    SelectNextUnit();
    return true;
}

void TacticsGame::SpawnUnit(UnitType type, Faction faction,
                            int column, int row) noexcept {
    const UnitStats stats = StatsFor(type);
    Unit unit{};
    unit.id = nextUnitId_++;
    unit.type = type;
    unit.faction = faction;
    unit.position = CellCenter(column, row);
    float healthScale = 1.0f;
    if (faction == Faction::Red) {
        healthScale = difficulty_ == Difficulty::Easy
                          ? 0.85f
                          : (difficulty_ == Difficulty::Hard ? 1.08f : 1.0f);
    } else {
        healthScale = difficulty_ == Difficulty::Easy
                          ? 1.15f
                          : (difficulty_ == Difficulty::Hard ? 1.00f : 1.0f);
    }
    unit.maxHealth = stats.maxHealth * healthScale;
    unit.health = unit.maxHealth;
    unit.attackCooldown = RandomRange(0.0f, stats.cooldownSeconds);
    unit.path.reserve(96);
    units_.push_back(std::move(unit));
}

Unit* TacticsGame::MutableUnit(std::uint32_t id) noexcept {
    for (Unit& unit : units_) {
        if (unit.id == id) {
            return &unit;
        }
    }
    return nullptr;
}

const Unit* TacticsGame::FindUnit(std::uint32_t id) const noexcept {
    for (const Unit& unit : units_) {
        if (unit.id == id) {
            return &unit;
        }
    }
    return nullptr;
}

const Unit* TacticsGame::SelectedUnit() const noexcept {
    const Unit* const unit = FindUnit(selectedUnit_);
    return unit != nullptr && unit->alive && unit->faction == Faction::Blue ? unit
                                                                          : nullptr;
}

bool TacticsGame::IsScenarioUnlocked(std::size_t index) const noexcept {
    return mode_ == GameMode::Skirmish
        ? index < static_cast<std::size_t>(kScenarioCount)
        : index < static_cast<std::size_t>(unlockedScenarioCount_);
}

const char* TacticsGame::DifficultyName(Difficulty difficulty) noexcept {
    switch (difficulty) {
    case Difficulty::Easy:
        return "EASY";
    case Difficulty::Hard:
        return "HARD";
    default:
        return "NORMAL";
    }
}

int TacticsGame::BlueLosses() const noexcept {
    int alive = 0;
    for (const Unit& unit : units_) {
        if (unit.faction == Faction::Blue && unit.alive) {
            ++alive;
        }
    }
    return std::max(0, startingBlueCount_ - alive);
}

int TacticsGame::StarsEarned() const noexcept {
    if (!IsMissionWon() || startingBlueCount_ <= 0) {
        return 0;
    }
    const float survival = static_cast<float>(startingBlueCount_ - BlueLosses()) /
                           static_cast<float>(startingBlueCount_);
    int stars = 1;
    if (survival >= 0.55f) {
        ++stars;
    }
    const float par = Scenarios()[static_cast<std::size_t>(scenario_)].parTimeSeconds;
    if (elapsedSeconds_ <= par) {
        ++stars;
    }
    return stars;
}

int TacticsGame::Score() const noexcept {
    const int killScore = kills_ * 100;
    const int timeBonus = static_cast<int>(std::max(0.0f, timeRemaining_)) * 10;
    const int survivalBonus = (startingBlueCount_ - BlueLosses()) * 250;
    const int difficultyBonus = difficulty_ == Difficulty::Hard
                                    ? 1500
                                    : (difficulty_ == Difficulty::Easy ? 0 : 750);
    return (killScore + timeBonus + survivalBonus + difficultyBonus) *
           std::max(1, StarsEarned());
}

void TacticsGame::SetUnlockedScenarioCount(int count) noexcept {
    unlockedScenarioCount_ = std::clamp(count, 1, kScenarioCount);
}

bool TacticsGame::SelectAt(const Math::Vector3& worldPoint,
                           float extraRadius) noexcept {
    if (screen_ != GameScreen::Playing) {
        return false;
    }
    Unit* best = nullptr;
    float bestDistance = std::numeric_limits<float>::max();
    for (Unit& unit : units_) {
        if (!unit.alive || unit.faction != Faction::Blue) {
            continue;
        }
        const UnitStats stats = StatsFor(unit.type);
        const float radius = stats.radius + std::max(0.0f, extraRadius);
        const float distance = DistanceXZ(unit.position, worldPoint);
        if (distance <= radius && distance < bestDistance) {
            best = &unit;
            bestDistance = distance;
        }
    }
    if (best == nullptr) {
        return false;
    }
    selectedUnit_ = best->id;
    strikeArmed_ = false;
    return true;
}

bool TacticsGame::CommandAt(const Math::Vector3& worldPoint) noexcept {
    if (screen_ != GameScreen::Playing || !IsInsideWorld(worldPoint)) {
        return false;
    }
    if (strikeArmed_) {
        if (commandPoints_ + 1.0e-4f < kStrikeCost) {
            strikeArmed_ = false;
            return false;
        }
        commandPoints_ -= kStrikeCost;
        PendingStrike strike{};
        strike.position = worldPoint;
        strike.position.y = 0.0f;
        strikes_.push_back(strike);
        strikeArmed_ = false;
        AddEvent(GameEvent::Type::StrikeOrdered, worldPoint, strike.radius,
                 Faction::Blue, UnitType::Rocket);
        return true;
    }

    Unit* const selected = MutableUnit(selectedUnit_);
    if (selected == nullptr || !selected->alive ||
        selected->faction != Faction::Blue) {
        return false;
    }

    Unit* enemy = nullptr;
    float bestDistance = std::numeric_limits<float>::max();
    for (Unit& unit : units_) {
        if (!unit.alive || unit.faction != Faction::Red) {
            continue;
        }
        const UnitStats stats = StatsFor(unit.type);
        const float distance = DistanceXZ(unit.position, worldPoint);
        if (distance <= stats.radius + 1.5f && distance < bestDistance) {
            enemy = &unit;
            bestDistance = distance;
        }
    }
    if (enemy != nullptr) {
        selected->targetUnit = enemy->id;
        selected->explicitAttack = true;
        selected->aiRepathSeconds = 0.0f;
        selected->path.clear();
        selected->nextWaypoint = 0;
        return true;
    }

    selected->targetUnit = 0;
    selected->explicitAttack = false;
    selected->aiRepathSeconds = 0.0f;
    if (!FindPath(*selected, worldPoint)) {
        AddEvent(GameEvent::Type::OrderRejected, worldPoint, 1.0f,
                 Faction::Blue, selected->type);
        return false;
    }
    return true;
}

bool TacticsGame::SelectNextUnit() noexcept {
    if (screen_ != GameScreen::Playing && screen_ != GameScreen::Paused) {
        return false;
    }
    std::vector<std::uint32_t> blueIds{};
    blueIds.reserve(16);
    for (const Unit& unit : units_) {
        if (unit.alive && unit.faction == Faction::Blue) {
            blueIds.push_back(unit.id);
        }
    }
    if (blueIds.empty()) {
        selectedUnit_ = 0;
        return false;
    }
    const auto current = std::find(blueIds.begin(), blueIds.end(), selectedUnit_);
    const std::size_t next = current == blueIds.end()
        ? 0u : (static_cast<std::size_t>(current - blueIds.begin()) + 1u) % blueIds.size();
    selectedUnit_ = blueIds[next];
    strikeArmed_ = false;
    return true;
}

bool TacticsGame::StopSelectedUnit() noexcept {
    Unit* const selected = MutableUnit(selectedUnit_);
    if (selected == nullptr || !selected->alive ||
        selected->faction != Faction::Blue) {
        return false;
    }
    selected->path.clear();
    selected->nextWaypoint = 0;
    selected->targetUnit = 0;
    selected->explicitAttack = false;
    selected->aiRepathSeconds = 0.0f;
    return true;
}

bool TacticsGame::ArmStrike() noexcept {
    if (screen_ != GameScreen::Playing || commandPoints_ + 1.0e-4f < kStrikeCost) {
        return false;
    }
    strikeArmed_ = !strikeArmed_;
    return true;
}

void TacticsGame::CancelStrike() noexcept {
    strikeArmed_ = false;
}

void TacticsGame::TogglePause() noexcept {
    if (screen_ == GameScreen::Playing) {
        screen_ = GameScreen::Paused;
    } else if (screen_ == GameScreen::Paused) {
        screen_ = GameScreen::Playing;
        accumulator_ = 0.0f;
    }
}

void TacticsGame::SetPaused(bool paused) noexcept {
    if (paused && screen_ == GameScreen::Playing) {
        screen_ = GameScreen::Paused;
    } else if (!paused && screen_ == GameScreen::Paused) {
        screen_ = GameScreen::Playing;
        accumulator_ = 0.0f;
    }
}

void TacticsGame::ToggleSpeed() noexcept {
    SetSpeed(speedMultiplier_ > 1.5f ? 1.0f : 2.0f);
}

void TacticsGame::SetSpeed(float speed) noexcept {
    speedMultiplier_ = speed > 1.5f ? 2.0f : 1.0f;
}

void TacticsGame::Update(double deltaSeconds) noexcept {
    events_.clear();
    if (screen_ != GameScreen::Playing) {
        return;
    }
    const double safeDelta = std::clamp(deltaSeconds, 0.0, 0.25);
    accumulator_ += static_cast<float>(safeDelta) * speedMultiplier_;
    int steps = 0;
    while (accumulator_ + 1.0e-6f >= kSimulationStepSeconds && steps < 60 &&
           screen_ == GameScreen::Playing) {
        accumulator_ -= kSimulationStepSeconds;
        ++steps;
        elapsedSeconds_ += kSimulationStepSeconds;
        timeRemaining_ = std::max(0.0f, timeRemaining_ - kSimulationStepSeconds);
        commandPoints_ = std::min(100.0f, commandPoints_ + 5.0f * kSimulationStepSeconds);

        for (Unit& unit : units_) {
            UpdateUnit(unit, kSimulationStepSeconds);
        }
        UpdateProjectiles(kSimulationStepSeconds);
        UpdateStrikes(kSimulationStepSeconds);
        UpdateReinforcements();
        UpdateObjective(kSimulationStepSeconds);
        CheckEndConditions();
    }
    if (steps == 60 && accumulator_ >= kSimulationStepSeconds) {
        accumulator_ = 0.0f;
    }
}

std::uint32_t TacticsGame::NearestEnemy(const Unit& unit,
                                        float maximumDistance) const noexcept {
    std::uint32_t result = 0;
    float bestScore = maximumDistance;
    const UnitStats attackerStats = StatsFor(unit.type);
    for (const Unit& candidate : units_) {
        if (!candidate.alive || candidate.faction == unit.faction ||
            candidate.faction == Faction::Neutral) {
            continue;
        }
        const float distance = DistanceXZ(unit.position, candidate.position);
        if (distance > maximumDistance) {
            continue;
        }
        const UnitStats candidateStats = StatsFor(candidate.type);
        float preference = 1.0f;
        if (candidateStats.domain == UnitDomain::Air) {
            if (unit.type == UnitType::Sam) {
                preference = 0.30f;
            } else if (unit.type == UnitType::Drone) {
                preference = 0.75f;
            } else {
                preference = 1.65f;
            }
        } else if (candidateStats.domain == UnitDomain::Sea) {
            preference = attackerStats.domain == UnitDomain::Sea ? 0.45f : 1.20f;
        }
        if ((unit.type == UnitType::Artillery || unit.type == UnitType::Rocket) &&
            (candidate.type == UnitType::Artillery ||
             candidate.type == UnitType::Sam)) {
            preference *= 0.65f;
        }
        if (unit.type == UnitType::Sam &&
            candidateStats.domain != UnitDomain::Air) {
            preference *= 1.25f;
        }
        const float score = distance * preference;
        if (score < bestScore) {
            bestScore = score;
            result = candidate.id;
        }
    }
    return result;
}

void TacticsGame::UpdateUnit(Unit& unit, float deltaSeconds) noexcept {
    if (!unit.alive) {
        return;
    }
    const UnitStats stats = StatsFor(unit.type);
    unit.attackCooldown = std::max(0.0f, unit.attackCooldown - deltaSeconds);
    unit.aiRepathSeconds -= deltaSeconds;

    Unit* target = MutableUnit(unit.targetUnit);
    if (target != nullptr && (!target->alive || target->faction == unit.faction)) {
        unit.targetUnit = 0;
        unit.explicitAttack = false;
        target = nullptr;
    }

    if (unit.faction == Faction::Red) {
        if (target == nullptr && unit.aiRepathSeconds <= 0.0f) {
            unit.targetUnit = NearestEnemy(unit, 80.0f);
            unit.aiRepathSeconds = RandomRange(0.8f, 1.5f);
            target = MutableUnit(unit.targetUnit);
        }
    } else if (target == nullptr) {
        const float detection = stats.attackRange + stats.radius + 0.5f;
        unit.targetUnit = NearestEnemy(unit, detection);
        target = MutableUnit(unit.targetUnit);
    }

    if (target != nullptr) {
        const UnitStats targetStats = StatsFor(target->type);
        const float distance = DistanceXZ(unit.position, target->position);
        if (distance <= stats.attackRange + targetStats.radius) {
            // A blue unit on a player movement order stops to defend itself
            // without losing the order. Once the attacker is gone it resumes
            // the planned route instead of becoming stuck in place.
            if (unit.faction == Faction::Red || unit.explicitAttack) {
                unit.path.clear();
                unit.nextWaypoint = 0;
            }
            const float dx = target->position.x - unit.position.x;
            const float dz = target->position.z - unit.position.z;
            if (std::abs(dx) + std::abs(dz) > 1.0e-4f) {
                unit.headingRadians = std::atan2(dx, dz);
            }
            if (unit.attackCooldown <= 0.0f) {
                FireAt(unit, *target);
            }
        } else {
            const bool shouldChase = unit.faction == Faction::Red || unit.explicitAttack;
            if (!shouldChase) {
                unit.targetUnit = 0;
            } else {
                if (unit.aiRepathSeconds <= 0.0f || unit.path.empty()) {
                    FindPath(unit, target->position);
                    unit.aiRepathSeconds = RandomRange(0.9f, 1.5f);
                }
                MoveUnit(unit, deltaSeconds);
            }
        }
    } else {
        MoveUnit(unit, deltaSeconds);
    }
}

void TacticsGame::MoveUnit(Unit& unit, float deltaSeconds) noexcept {
    if (!unit.alive || unit.nextWaypoint >= unit.path.size()) {
        return;
    }
    const UnitStats stats = StatsFor(unit.type);
    const Math::Vector3 destination = unit.path[unit.nextWaypoint];
    const float dx = destination.x - unit.position.x;
    const float dz = destination.z - unit.position.z;
    const float distance = std::sqrt(dx * dx + dz * dz);
    const float step = stats.speed * deltaSeconds;
    if (distance <= std::max(0.18f, step)) {
        unit.position.x = destination.x;
        unit.position.z = destination.z;
        ++unit.nextWaypoint;
        if (unit.nextWaypoint >= unit.path.size()) {
            unit.path.clear();
            unit.nextWaypoint = 0;
        }
        return;
    }
    const float inverse = 1.0f / std::max(distance, 1.0e-5f);
    unit.position.x += dx * inverse * step;
    unit.position.z += dz * inverse * step;
    unit.headingRadians = std::atan2(dx, dz);
}

void TacticsGame::FireAt(Unit& unit, Unit& target) noexcept {
    const UnitStats stats = StatsFor(unit.type);
    unit.attackCooldown = stats.cooldownSeconds * RandomRange(0.90f, 1.10f);
    Projectile projectile{};
    projectile.position = unit.position;
    projectile.position.y = stats.domain == UnitDomain::Air ? 3.0f : 0.8f;
    projectile.targetPosition = target.position;
    projectile.targetPosition.y = StatsFor(target.type).domain == UnitDomain::Air ? 3.0f : 0.8f;
    projectile.targetUnit = target.id;
    projectile.faction = unit.faction;
    projectile.sourceType = unit.type;
    projectile.speed = stats.projectileSpeed;
    float damageScale = 1.0f;
    if (unit.faction == Faction::Red) {
        damageScale = difficulty_ == Difficulty::Easy
                          ? 0.75f
                          : (difficulty_ == Difficulty::Hard ? 1.00f : 1.0f);
    } else {
        damageScale = difficulty_ == Difficulty::Easy
                          ? 1.20f
                          : (difficulty_ == Difficulty::Hard ? 1.00f : 1.0f);
    }
    projectile.damage = stats.damage * damageScale;
    projectile.areaRadius = stats.impactRadius;
    projectile.lifetime = 4.0f;
    projectiles_.push_back(projectile);
    AddEvent(GameEvent::Type::Shot, projectile.position, stats.radius,
             unit.faction, unit.type);
}

void TacticsGame::ApplyDamage(Unit& target, float damage, Faction sourceFaction,
                              UnitType sourceType, float areaRadius) noexcept {
    if (!target.alive || damage <= 0.0f) {
        return;
    }
    target.health -= damage;
    AddEvent(GameEvent::Type::Impact, target.position,
             std::max(0.35f, areaRadius), sourceFaction, sourceType);
    if (target.health > 0.0f) {
        return;
    }
    target.health = 0.0f;
    target.alive = false;
    target.path.clear();
    const UnitStats stats = StatsFor(target.type);
    AddEvent(GameEvent::Type::Explosion, target.position,
             std::max(1.4f, stats.radius * 2.6f), target.faction, target.type);
    if (sourceFaction == Faction::Blue && target.faction == Faction::Red) {
        ++kills_;
    }
    if (selectedUnit_ == target.id) {
        selectedUnit_ = 0;
    }
}

void TacticsGame::UpdateProjectiles(float deltaSeconds) noexcept {
    for (Projectile& projectile : projectiles_) {
        if (!projectile.active) {
            continue;
        }
        projectile.lifetime -= deltaSeconds;
        if (projectile.lifetime <= 0.0f) {
            projectile.active = false;
            continue;
        }
        if (const Unit* target = FindUnit(projectile.targetUnit);
            target != nullptr && target->alive) {
            projectile.targetPosition = target->position;
            projectile.targetPosition.y = StatsFor(target->type).domain == UnitDomain::Air
                ? 3.0f : 0.8f;
        }
        const float dx = projectile.targetPosition.x - projectile.position.x;
        const float dy = projectile.targetPosition.y - projectile.position.y;
        const float dz = projectile.targetPosition.z - projectile.position.z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        const float step = projectile.speed * deltaSeconds;
        if (distance > std::max(0.35f, step)) {
            const float inverse = 1.0f / std::max(distance, 1.0e-5f);
            projectile.position.x += dx * inverse * step;
            projectile.position.y += dy * inverse * step;
            projectile.position.z += dz * inverse * step;
            continue;
        }

        projectile.position = projectile.targetPosition;
        projectile.active = false;
        if (projectile.areaRadius > 0.05f) {
            for (Unit& unit : units_) {
                if (!unit.alive || unit.faction == projectile.faction) {
                    continue;
                }
                const UnitStats stats = StatsFor(unit.type);
                const float hitDistance = DistanceXZ(unit.position, projectile.position);
                if (hitDistance <= projectile.areaRadius + stats.radius) {
                    const float falloff = std::clamp(
                        1.0f - hitDistance / (projectile.areaRadius + stats.radius),
                        0.25f, 1.0f);
                    ApplyDamage(unit, projectile.damage * falloff,
                                projectile.faction, projectile.sourceType,
                                projectile.areaRadius * 0.45f);
                }
            }
        } else if (Unit* target = MutableUnit(projectile.targetUnit);
                   target != nullptr && target->alive) {
            ApplyDamage(*target, projectile.damage, projectile.faction,
                        projectile.sourceType, 0.0f);
        }
        AddEvent(GameEvent::Type::Impact, projectile.position,
                 std::max(0.35f, projectile.areaRadius), projectile.faction,
                 projectile.sourceType);
    }
    projectiles_.erase(
        std::remove_if(projectiles_.begin(), projectiles_.end(),
                       [](const Projectile& projectile) { return !projectile.active; }),
        projectiles_.end());
}

void TacticsGame::UpdateStrikes(float deltaSeconds) noexcept {
    for (PendingStrike& strike : strikes_) {
        if (!strike.active) {
            continue;
        }
        strike.delaySeconds -= deltaSeconds;
        if (strike.delaySeconds > 0.0f) {
            continue;
        }
        strike.active = false;
        for (Unit& unit : units_) {
            if (!unit.alive || unit.faction != Faction::Red) {
                continue;
            }
            const UnitStats stats = StatsFor(unit.type);
            const float distance = DistanceXZ(unit.position, strike.position);
            if (distance <= strike.radius + stats.radius) {
                const float falloff = std::clamp(1.0f - distance / strike.radius,
                                                 0.35f, 1.0f);
                ApplyDamage(unit, strike.damage * falloff, Faction::Blue,
                            UnitType::Rocket, strike.radius * 0.5f);
            }
        }
        AddEvent(GameEvent::Type::Explosion, strike.position, strike.radius,
                 Faction::Blue, UnitType::Rocket);
    }
    strikes_.erase(
        std::remove_if(strikes_.begin(), strikes_.end(),
                       [](const PendingStrike& strike) { return !strike.active; }),
        strikes_.end());
}

int TacticsGame::ScheduledWaveCount() const noexcept {
    if (scenario_ == ScenarioId::Canyon) {
        return 3;
    }
    if (scenario_ == ScenarioId::Harbor) {
        return 1;
    }
    if (scenario_ == ScenarioId::Citadel) {
        return 3;
    }
    return 0;
}

void TacticsGame::UpdateReinforcements() noexcept {
    const int scheduled = ScheduledWaveCount();
    if (scheduled <= 0 || waveCount_ >= scheduled) {
        return;
    }
    int desiredWaves = 0;
    if (scenario_ == ScenarioId::Canyon) {
        desiredWaves = std::min(scheduled, static_cast<int>(elapsedSeconds_ / 45.0f));
    } else if (scenario_ == ScenarioId::Harbor) {
        desiredWaves = elapsedSeconds_ >= 75.0f ? 1 : 0;
    } else if (scenario_ == ScenarioId::Citadel) {
        desiredWaves = std::min(scheduled, static_cast<int>(elapsedSeconds_ / 55.0f));
    }
    while (waveCount_ < desiredWaves) {
        ++waveCount_;
        Math::Vector3 eventPosition = CellCenter(44, 16);
        if (scenario_ == ScenarioId::Canyon) {
            const int row = 6 + waveCount_ * 6;
            SpawnUnit(UnitType::Infantry, Faction::Red, 45, row);
            SpawnUnit(UnitType::Armored, Faction::Red, 44, row + 1);
            if (waveCount_ == 3) {
                SpawnUnit(UnitType::Tank, Faction::Red, 44, 25);
            }
            // Relief columns keep the long survival mission sustainable.
            SpawnUnit(UnitType::Armored, Faction::Blue, 2, 10 + waveCount_ * 4);
            SpawnUnit(UnitType::Infantry, Faction::Blue, 2, 23 - waveCount_ * 2);
            eventPosition = CellCenter(45, row);
        } else if (scenario_ == ScenarioId::Harbor) {
            SpawnUnit(UnitType::Warship, Faction::Red, 27, 4);
            SpawnUnit(UnitType::Warship, Faction::Red, 27, 27);
            SpawnUnit(UnitType::Drone, Faction::Red, 42, 16);
            eventPosition = CellCenter(27, 16);
        } else if (scenario_ == ScenarioId::Citadel) {
            const int row = waveCount_ % 2 == 0 ? 22 : 9;
            SpawnUnit(UnitType::Tank, Faction::Red, 45, row);
            SpawnUnit(UnitType::Infantry, Faction::Red, 45, row + 2);
            SpawnUnit(UnitType::Drone, Faction::Red, 42, 16);
            if (waveCount_ >= 2) {
                SpawnUnit(UnitType::Rocket, Faction::Red, 45, 27);
            }
            if (waveCount_ == 3) {
                SpawnUnit(UnitType::Armored, Faction::Red, 43, 15);
                SpawnUnit(UnitType::Sam, Faction::Red, 45, 5);
            }
            // The final campaign battle is a meeting engagement, not a
            // hopeless last stand: fresh allied armor arrives with each wave.
            SpawnUnit(UnitType::Tank, Faction::Blue, 2, waveCount_ == 2 ? 22 : 9);
            SpawnUnit(UnitType::Armored, Faction::Blue, 2, 16);
            eventPosition = CellCenter(45, row);
        }
        AddEvent(GameEvent::Type::WaveIncoming, eventPosition, 5.0f,
                 Faction::Red, UnitType::Infantry);
    }
}

void TacticsGame::UpdateObjective(float deltaSeconds) noexcept {
    if (objective_ != MissionObjective::Capture) {
        return;
    }
    bool blueInside = false;
    bool redInside = false;
    const float radiusSquared = objectiveRadius_ * objectiveRadius_;
    for (const Unit& unit : units_) {
        if (!unit.alive) {
            continue;
        }
        const float dx = unit.position.x - objectivePosition_.x;
        const float dz = unit.position.z - objectivePosition_.z;
        if (dx * dx + dz * dz > radiusSquared) {
            continue;
        }
        blueInside = blueInside || unit.faction == Faction::Blue;
        redInside = redInside || unit.faction == Faction::Red;
    }
    if (blueInside && !redInside) {
        captureProgress_ = std::min(CaptureRequiredSeconds(),
                                    captureProgress_ + deltaSeconds);
    } else {
        captureProgress_ = std::max(0.0f, captureProgress_ - deltaSeconds * 0.5f);
    }
}

void TacticsGame::CheckEndConditions() noexcept {
    if (screen_ != GameScreen::Playing) {
        return;
    }
    const std::size_t red = AliveCount(Faction::Red);
    const std::size_t blue = AliveCount(Faction::Blue);
    const bool allWavesArrived = waveCount_ >= ScheduledWaveCount();
    const bool captured = objective_ == MissionObjective::Capture &&
                          captureProgress_ + 1.0e-4f >= CaptureRequiredSeconds();
    const bool survived = objective_ == MissionObjective::Survival &&
                          timeRemaining_ <= 0.0f && blue > 0;
    if ((red == 0 && allWavesArrived) || captured || survived) {
        screen_ = GameScreen::Victory;
        selectedUnit_ = 0;
        strikeArmed_ = false;
        if (mode_ == GameMode::Campaign) {
            const int unlocked = static_cast<int>(scenario_) + 2;
            unlockedScenarioCount_ =
                std::max(unlockedScenarioCount_, std::min(unlocked, kScenarioCount));
        }
        AddEvent(GameEvent::Type::Victory, {}, 0.0f, Faction::Blue, UnitType::Infantry);
    } else if (blue == 0 ||
               (timeRemaining_ <= 0.0f &&
                objective_ != MissionObjective::Survival)) {
        screen_ = GameScreen::Defeat;
        selectedUnit_ = 0;
        strikeArmed_ = false;
        AddEvent(GameEvent::Type::Defeat, {}, 0.0f, Faction::Red, UnitType::Infantry);
    }
}

std::size_t TacticsGame::AliveCount(Faction faction) const noexcept {
    return static_cast<std::size_t>(std::count_if(
        units_.begin(), units_.end(), [faction](const Unit& unit) {
            return unit.alive && unit.faction == faction;
        }));
}

float TacticsGame::RandomRange(float minimum, float maximum) noexcept {
    randomState_ ^= randomState_ << 13u;
    randomState_ ^= randomState_ >> 17u;
    randomState_ ^= randomState_ << 5u;
    const float normalized = static_cast<float>(randomState_ & 0x00ffffffu) /
                             static_cast<float>(0x01000000u);
    return minimum + (maximum - minimum) * normalized;
}

void TacticsGame::AddEvent(GameEvent::Type type, const Math::Vector3& position,
                           float radius, Faction faction, UnitType sourceType) noexcept {
    if (events_.size() >= 256u) {
        return;
    }
    events_.push_back({type, position, radius, faction, sourceType});
}

bool TacticsGame::IsTraversable(int column, int row, UnitDomain domain) const noexcept {
    if (column < 0 || column >= kBattlefieldColumns || row < 0 ||
        row >= kBattlefieldRows) {
        return false;
    }
    const TerrainType terrain = TerrainAtCell(column, row);
    if (domain == UnitDomain::Air) {
        return true;
    }
    if (domain == UnitDomain::Sea) {
        return terrain == TerrainType::Water;
    }
    return terrain == TerrainType::Land;
}

bool TacticsGame::NearestTraversableCell(int column, int row, UnitDomain domain,
                                         int& resultColumn,
                                         int& resultRow) const noexcept {
    if (domain == UnitDomain::Air) {
        resultColumn = std::clamp(column, 0, kBattlefieldColumns - 1);
        resultRow = std::clamp(row, 0, kBattlefieldRows - 1);
        return true;
    }
    float bestDistance = std::numeric_limits<float>::max();
    bool found = false;
    constexpr int kSearchRadius = 8;
    for (int y = std::max(0, row - kSearchRadius);
         y <= std::min(kBattlefieldRows - 1, row + kSearchRadius); ++y) {
        for (int x = std::max(0, column - kSearchRadius);
             x <= std::min(kBattlefieldColumns - 1, column + kSearchRadius); ++x) {
            if (!IsTraversable(x, y, domain)) {
                continue;
            }
            const float dx = static_cast<float>(x - column);
            const float dy = static_cast<float>(y - row);
            const float distance = dx * dx + dy * dy;
            if (distance < bestDistance) {
                bestDistance = distance;
                resultColumn = x;
                resultRow = y;
                found = true;
            }
        }
    }
    return found;
}

bool TacticsGame::HasLineOfSight(const Math::Vector3& from, const Math::Vector3& to,
                                 UnitDomain domain) const noexcept {
    if (domain == UnitDomain::Air) {
        return true;
    }
    const float distance = DistanceXZ(from, to);
    const int samples = std::max(1, static_cast<int>(std::ceil(distance / 0.65f)));
    for (int sample = 0; sample <= samples; ++sample) {
        const float t = static_cast<float>(sample) / static_cast<float>(samples);
        const Math::Vector3 point{
            from.x + (to.x - from.x) * t,
            0.0f,
            from.z + (to.z - from.z) * t,
        };
        int column = 0;
        int row = 0;
        if (!WorldToCell(point, column, row) ||
            !IsTraversable(column, row, domain)) {
            return false;
        }
    }
    return true;
}

bool TacticsGame::FindPath(const Unit& unit,
                           const Math::Vector3& destination) noexcept {
    Unit* const mutableUnit = MutableUnit(unit.id);
    if (mutableUnit == nullptr) {
        return false;
    }
    const UnitStats stats = StatsFor(unit.type);
    mutableUnit->path.clear();
    mutableUnit->nextWaypoint = 0;
    if (stats.domain == UnitDomain::Air) {
        if (!IsInsideWorld(destination)) {
            return false;
        }
        mutableUnit->path.push_back({destination.x, 0.0f, destination.z});
        return true;
    }

    int startColumn = 0;
    int startRow = 0;
    int goalColumn = 0;
    int goalRow = 0;
    if (!WorldToCell(unit.position, startColumn, startRow) ||
        !WorldToCell(destination, goalColumn, goalRow)) {
        return false;
    }
    if (!NearestTraversableCell(startColumn, startRow, stats.domain,
                                startColumn, startRow) ||
        !NearestTraversableCell(goalColumn, goalRow, stats.domain,
                                goalColumn, goalRow)) {
        return false;
    }
    const int start = CellIndex(startColumn, startRow);
    const int goal = CellIndex(goalColumn, goalRow);
    if (start == goal) {
        if (IsTraversable(goalColumn, goalRow, stats.domain) &&
            DistanceXZ(unit.position, destination) > 0.2f) {
            mutableUnit->path.push_back({destination.x, 0.0f, destination.z});
        }
        return true;
    }

    std::array<float, kCellCount> cost{};
    std::array<float, kCellCount> estimate{};
    std::array<int, kCellCount> parent{};
    std::array<std::uint8_t, kCellCount> closed{};
    cost.fill(std::numeric_limits<float>::max());
    parent.fill(-1);
    closed.fill(0);
    std::vector<int> open{};
    open.reserve(256);
    cost[static_cast<std::size_t>(start)] = 0.0f;
    estimate[static_cast<std::size_t>(start)] = std::abs(goalColumn - startColumn) +
                                                std::abs(goalRow - startRow);
    open.push_back(start);

    constexpr std::array<int, 8> kDeltaColumns{1, -1, 0, 0, 1, 1, -1, -1};
    constexpr std::array<int, 8> kDeltaRows{0, 0, 1, -1, 1, -1, 1, -1};
    bool found = false;
    while (!open.empty()) {
        std::size_t bestOpenIndex = 0;
        for (std::size_t index = 1; index < open.size(); ++index) {
            if (estimate[static_cast<std::size_t>(open[index])] <
                estimate[static_cast<std::size_t>(open[bestOpenIndex])]) {
                bestOpenIndex = index;
            }
        }
        const int current = open[bestOpenIndex];
        open[bestOpenIndex] = open.back();
        open.pop_back();
        if (current == goal) {
            found = true;
            break;
        }
        if (closed[static_cast<std::size_t>(current)] != 0) {
            continue;
        }
        closed[static_cast<std::size_t>(current)] = 1;
        const int currentColumn = current % kBattlefieldColumns;
        const int currentRow = current / kBattlefieldColumns;
        for (int direction = 0; direction < 8; ++direction) {
            const int nextColumn = currentColumn + kDeltaColumns[direction];
            const int nextRow = currentRow + kDeltaRows[direction];
            if (!IsTraversable(nextColumn, nextRow, stats.domain)) {
                continue;
            }
            if (direction >= 4 &&
                (!IsTraversable(currentColumn + kDeltaColumns[direction], currentRow,
                                stats.domain) ||
                 !IsTraversable(currentColumn, currentRow + kDeltaRows[direction],
                                stats.domain))) {
                continue;
            }
            const int next = CellIndex(nextColumn, nextRow);
            if (closed[static_cast<std::size_t>(next)] != 0) {
                continue;
            }
            const float stepCost = direction >= 4 ? 1.41421356f : 1.0f;
            const float newCost = cost[static_cast<std::size_t>(current)] + stepCost;
            if (newCost >= cost[static_cast<std::size_t>(next)]) {
                continue;
            }
            parent[static_cast<std::size_t>(next)] = current;
            cost[static_cast<std::size_t>(next)] = newCost;
            const float dx = static_cast<float>(goalColumn - nextColumn);
            const float dy = static_cast<float>(goalRow - nextRow);
            estimate[static_cast<std::size_t>(next)] = newCost + std::sqrt(dx * dx + dy * dy);
            open.push_back(next);
        }
    }
    if (!found) {
        return false;
    }

    std::vector<int> cells{};
    cells.reserve(128);
    for (int current = goal; current >= 0;
         current = parent[static_cast<std::size_t>(current)]) {
        cells.push_back(current);
        if (current == start) {
            break;
        }
    }
    std::reverse(cells.begin(), cells.end());
    if (cells.size() < 2u) {
        return true;
    }

    std::vector<Math::Vector3> points{};
    points.reserve(cells.size());
    for (std::size_t index = 1; index < cells.size(); ++index) {
        const int cell = cells[index];
        points.push_back(CellCenter(cell % kBattlefieldColumns,
                                    cell / kBattlefieldColumns));
    }
    const int destinationColumn = goal % kBattlefieldColumns;
    const int destinationRow = goal / kBattlefieldColumns;
    if (IsTraversable(destinationColumn, destinationRow, stats.domain)) {
        const Math::Vector3 finalPoint{destination.x, 0.0f, destination.z};
        if (DistanceXZ(points.back(), finalPoint) > 0.05f) {
            points.push_back(finalPoint);
        }
    }

    std::size_t anchor = 0;
    mutableUnit->path.push_back(points.front());
    for (std::size_t index = 1; index < points.size(); ++index) {
        if (!HasLineOfSight(points[anchor], points[index], stats.domain)) {
            anchor = index - 1u;
            if (DistanceXZ(mutableUnit->path.back(), points[anchor]) > 0.05f) {
                mutableUnit->path.push_back(points[anchor]);
            }
        }
    }
    if (DistanceXZ(mutableUnit->path.back(), points.back()) > 0.05f) {
        mutableUnit->path.push_back(points.back());
    }
    mutableUnit->nextWaypoint = 0;
    return true;
}

}  // namespace EnginePreview::EngineCore::Game