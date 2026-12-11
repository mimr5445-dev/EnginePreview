#pragma once

#include "Engine/Core/Math/Quaternion.h"
#include "Engine/Core/Math/Vector3.h"
#include "Engine/Geometry/Material.h"
#include "Engine/Geometry/Mesh.h"
#include "Engine/Scene/SceneGraph.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace EnginePreview::EngineCore::VehicleSystem {

using EnginePreview::EngineCore::Geometry::MaterialPtr;
using EnginePreview::EngineCore::Geometry::MeshPtr;
using EnginePreview::EngineCore::Scene::SceneGraph;
using EnginePreview::EngineCore::Scene::SceneObjectId;

inline constexpr std::size_t kVehicleWheelCount = 4;
inline constexpr std::size_t kVehicleTrackCount = 2;
inline constexpr std::size_t kVehicleTrackTreadCount = 12;

enum class VehicleLifecycle : std::uint8_t {
    Uninitialized,
    Running,
    Stopped,
    Destroyed,
};

enum class VehicleDriveMode : std::uint8_t {
    Wheeled,
    Tracked,
};

struct VehicleInput final {
    // Throttle and steering are signed (-1..1); brake is a pedal (0..1).
    float throttle = 0.0f;
    float steering = 0.0f;
    float brake = 0.0f;
};

struct VehicleTuning final {
    float massKilograms = 1200.0f;
    float engineForceNewtons = 9600.0f;
    float brakeForceNewtons = 16800.0f;
    float rollingResistanceNewtons = 180.0f;
    float aerodynamicDrag = 24.0f;
    float maximumForwardSpeed = 22.0f;
    float maximumReverseSpeed = 7.0f;
    float wheelRadius = 0.34f;
    float wheelbase = 1.78f;
    float trackWidth = 1.84f;
    float maximumSteeringRadians = 0.52f;
};

struct VehicleConfig final {
    VehicleTuning tuning{};
    Math::Vector3 spawnPosition{};
    Math::Quaternion spawnRotation{};
    VehicleDriveMode driveMode = VehicleDriveMode::Wheeled;
};

struct ChassisComponent final {
    SceneObjectId objectId = 0;
    float massKilograms = 0.0f;
    float speedMetersPerSecond = 0.0f;
    Math::Vector3 velocity{};
    Math::Vector3 acceleration{};
};

struct WheelComponent final {
    SceneObjectId objectId = 0;
    Math::Vector3 localPosition{};
    float radius = 0.34f;
    float rotationRadians = 0.0f;
    bool steerable = false;
};

struct TrackComponent final {
    SceneObjectId objectId = 0;
    SceneObjectId railObjectId = 0;
    std::array<SceneObjectId, kVehicleTrackTreadCount> treadObjectIds{};
    float rotationRadians = 0.0f;
    float phase = 0.0f;
    float effectiveRadius = 0.32f;
    bool leftSide = false;
};

// Mesh/material handles form a replaceable model boundary: procedural preview
// parts can be swapped for imported resources without changing vehicle physics.
struct VehicleModel final {
    MeshPtr chassisMesh{};
    MeshPtr cabinMesh{};
    MeshPtr bumperMesh{};
    MeshPtr wheelMesh{};
    MeshPtr trackRailMesh{};
    MeshPtr trackTreadMesh{};
    MaterialPtr bodyMaterial{};
    MaterialPtr cabinMaterial{};
    MaterialPtr trimMaterial{};
    MaterialPtr wheelMaterial{};
    MaterialPtr trackMaterial{};

    bool IsValid() const noexcept;
    static VehicleModel ProceduralLowPoly();
    static VehicleModel ProceduralHighDetail();
};

class Vehicle final {
public:
    Vehicle() noexcept = default;
    ~Vehicle() = default;

    Vehicle(const Vehicle&) = delete;
    Vehicle& operator=(const Vehicle&) = delete;
    Vehicle(Vehicle&&) = delete;
    Vehicle& operator=(Vehicle&&) = delete;

    bool Initialize(SceneGraph& graph,
                    const VehicleConfig& config = {},
                    const VehicleModel& model = VehicleModel::ProceduralLowPoly(),
                    std::string name = "Vehicle");
    void Start() noexcept;
    void Stop() noexcept;
    void Reset() noexcept;
    void Destroy() noexcept;
    void Update(double deltaSeconds) noexcept;

    bool SetInput(const VehicleInput& input) noexcept;
    void ClearInput() noexcept { input_ = {}; }
    bool SetDriveMode(VehicleDriveMode mode) noexcept;
    bool SetModel(const VehicleModel& model) noexcept;
    bool SetTuning(const VehicleTuning& tuning) noexcept;

    VehicleLifecycle Lifecycle() const noexcept { return lifecycle_; }
    VehicleDriveMode DriveMode() const noexcept { return driveMode_; }
    const VehicleInput& Input() const noexcept { return input_; }
    const VehicleTuning& Tuning() const noexcept { return tuning_; }
    const ChassisComponent& Chassis() const noexcept { return chassis_; }
    const std::array<WheelComponent, kVehicleWheelCount>& Wheels() const noexcept { return wheels_; }
    const std::array<TrackComponent, kVehicleTrackCount>& Tracks() const noexcept { return tracks_; }
    const VehicleModel& Model() const noexcept { return model_; }
    SceneObjectId RootObjectId() const noexcept { return rootObjectId_; }
    SceneObjectId ChassisObjectId() const noexcept { return chassis_.objectId; }
    float SpeedMetersPerSecond() const noexcept { return chassis_.speedMetersPerSecond; }
    float SpeedKilometersPerHour() const noexcept;
    bool WorldPose(Math::Vector3& position, Math::Quaternion& rotation) const noexcept;
    bool IsInitialized() const noexcept {
        return lifecycle_ == VehicleLifecycle::Running || lifecycle_ == VehicleLifecycle::Stopped;
    }

private:
    bool BuildSceneObjects(const VehicleConfig& config, const std::string& name);
    void ApplyModel() noexcept;
    void UpdateWheelVisuals() noexcept;
    void UpdateTrackTreads() noexcept;
    void SetDriveModeVisibility() noexcept;

    SceneGraph* graph_ = nullptr;
    VehicleLifecycle lifecycle_ = VehicleLifecycle::Uninitialized;
    VehicleDriveMode driveMode_ = VehicleDriveMode::Wheeled;
    VehicleInput input_{};
    VehicleTuning tuning_{};
    VehicleModel model_{};
    ChassisComponent chassis_{};
    std::array<WheelComponent, kVehicleWheelCount> wheels_{};
    std::array<TrackComponent, kVehicleTrackCount> tracks_{};
    SceneObjectId rootObjectId_ = 0;
    SceneObjectId cabinObjectId_ = 0;
    SceneObjectId frontBumperObjectId_ = 0;
    SceneObjectId rearBumperObjectId_ = 0;
    Math::Vector3 spawnPosition_{};
    Math::Quaternion spawnRotation_{};
};

}  // namespace EnginePreview::EngineCore::VehicleSystem
