#include "Engine/Vehicle/Vehicle.h"

#include "Engine/Geometry/PrimitiveGenerator.h"
#include "Engine/Scene/SceneObject.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace EnginePreview::EngineCore::VehicleSystem {
namespace {

using EnginePreview::EngineCore::Math::Quaternion;
using EnginePreview::EngineCore::Math::Vector3;
using EnginePreview::EngineCore::Scene::SceneObject;

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;
constexpr float kTrackHalfStraight = 0.84f;
constexpr float kTrackBeltRadius = 0.32f;
constexpr float kTreadSizeFactor = 0.90f;
constexpr double kMaximumPhysicsStepSeconds = 0.05;

bool IsFinite(const Vector3& value) noexcept {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool IsFinite(const Quaternion& value) noexcept {
    return std::isfinite(value.w) && std::isfinite(value.x) &&
           std::isfinite(value.y) && std::isfinite(value.z);
}

float Sign(float value) noexcept {
    return value > 0.0f ? 1.0f : (value < 0.0f ? -1.0f : 0.0f);
}

float WrapUnit(float value) noexcept {
    value -= std::floor(value);
    return value >= 1.0f ? 0.0f : value;
}

struct TrackPose final {
    Vector3 position{};
    float pitchRadians = 0.0f;
};

TrackPose EvaluateTrackPose(float unitPosition) noexcept {
    const float arcLength = kPi * kTrackBeltRadius;
    const float straightLength = 2.0f * kTrackHalfStraight;
    const float perimeter = 2.0f * straightLength + 2.0f * arcLength;
    float distance = WrapUnit(unitPosition) * perimeter;

    if (distance < straightLength) {
        return {{0.0f, kTrackBeltRadius, -kTrackHalfStraight + distance}, 0.0f};
    }
    distance -= straightLength;
    if (distance < arcLength) {
        const float theta = 0.5f * kPi - distance / kTrackBeltRadius;
        const float dy = -std::cos(theta);
        const float dz = std::sin(theta);
        return {{0.0f, kTrackBeltRadius * std::sin(theta),
                 kTrackHalfStraight + kTrackBeltRadius * std::cos(theta)},
                std::atan2(-dy, dz)};
    }
    distance -= arcLength;
    if (distance < straightLength) {
        return {{0.0f, -kTrackBeltRadius, kTrackHalfStraight - distance}, kPi};
    }
    distance -= straightLength;
    const float theta = -0.5f * kPi - distance / kTrackBeltRadius;
    const float dy = -std::cos(theta);
    const float dz = std::sin(theta);
    return {{0.0f, kTrackBeltRadius * std::sin(theta),
             -kTrackHalfStraight + kTrackBeltRadius * std::cos(theta)},
            std::atan2(-dy, dz)};
}

bool IsValidTuning(const VehicleTuning& tuning) noexcept {
    return std::isfinite(tuning.massKilograms) && tuning.massKilograms >= 1.0f &&
           tuning.massKilograms <= 100000.0f &&
           std::isfinite(tuning.engineForceNewtons) && tuning.engineForceNewtons >= 0.0f &&
           tuning.engineForceNewtons <= 10000000.0f &&
           std::isfinite(tuning.brakeForceNewtons) && tuning.brakeForceNewtons >= 0.0f &&
           tuning.brakeForceNewtons <= 10000000.0f &&
           std::isfinite(tuning.rollingResistanceNewtons) &&
           tuning.rollingResistanceNewtons >= 0.0f && tuning.rollingResistanceNewtons <= 1000000.0f &&
           std::isfinite(tuning.aerodynamicDrag) && tuning.aerodynamicDrag >= 0.0f &&
           tuning.aerodynamicDrag <= 100000.0f &&
           std::isfinite(tuning.maximumForwardSpeed) && tuning.maximumForwardSpeed > 0.0f &&
           tuning.maximumForwardSpeed <= 200.0f &&
           std::isfinite(tuning.maximumReverseSpeed) && tuning.maximumReverseSpeed > 0.0f &&
           tuning.maximumReverseSpeed <= 100.0f &&
           std::isfinite(tuning.wheelRadius) && tuning.wheelRadius >= 0.05f &&
           tuning.wheelRadius <= 5.0f &&
           std::isfinite(tuning.wheelbase) && tuning.wheelbase >= 0.1f &&
           tuning.wheelbase <= 20.0f &&
           std::isfinite(tuning.trackWidth) && tuning.trackWidth >= 0.1f &&
           tuning.trackWidth <= 20.0f &&
           std::isfinite(tuning.maximumSteeringRadians) &&
           tuning.maximumSteeringRadians >= 0.0f && tuning.maximumSteeringRadians <= 1.4f;
}

}  // namespace

bool VehicleModel::IsValid() const noexcept {
    return chassisMesh != nullptr && chassisMesh->IsValid() &&
           cabinMesh != nullptr && cabinMesh->IsValid() &&
           bumperMesh != nullptr && bumperMesh->IsValid() &&
           wheelMesh != nullptr && wheelMesh->IsValid() &&
           trackRailMesh != nullptr && trackRailMesh->IsValid() &&
           trackTreadMesh != nullptr && trackTreadMesh->IsValid() &&
           bodyMaterial != nullptr && cabinMaterial != nullptr && trimMaterial != nullptr &&
           wheelMaterial != nullptr && trackMaterial != nullptr;
}

VehicleModel VehicleModel::ProceduralLowPoly() {
    using EnginePreview::EngineCore::Geometry::PrimitiveGenerator;

    VehicleModel model{};
    model.chassisMesh = PrimitiveGenerator::Cube();
    model.cabinMesh = PrimitiveGenerator::Cube();
    model.bumperMesh = PrimitiveGenerator::Cube();
    model.wheelMesh = PrimitiveGenerator::Cylinder(8u);
    model.trackRailMesh = PrimitiveGenerator::Cube();
    model.trackTreadMesh = PrimitiveGenerator::Cube();
    model.bodyMaterial = std::make_shared<EnginePreview::EngineCore::Geometry::Material>(
        Vector3{0.82f, 0.16f, 0.075f});
    model.bodyMaterial->metallic = 0.18f;
    model.bodyMaterial->roughness = 0.34f;
    model.cabinMaterial = std::make_shared<EnginePreview::EngineCore::Geometry::Material>(
        Vector3{0.10f, 0.29f, 0.39f});
    model.cabinMaterial->metallic = 0.10f;
    model.cabinMaterial->roughness = 0.22f;
    model.trimMaterial = std::make_shared<EnginePreview::EngineCore::Geometry::Material>(
        Vector3{0.86f, 0.64f, 0.19f});
    model.trimMaterial->metallic = 0.52f;
    model.trimMaterial->roughness = 0.28f;
    model.wheelMaterial = std::make_shared<EnginePreview::EngineCore::Geometry::Material>(
        Vector3{0.055f, 0.068f, 0.082f});
    model.wheelMaterial->metallic = 0.02f;
    model.wheelMaterial->roughness = 0.82f;
    model.trackMaterial = std::make_shared<EnginePreview::EngineCore::Geometry::Material>(
        Vector3{0.13f, 0.15f, 0.16f});
    model.trackMaterial->metallic = 0.12f;
    model.trackMaterial->roughness = 0.78f;
    return model;
}

VehicleModel VehicleModel::ProceduralHighDetail() {
    VehicleModel model = ProceduralLowPoly();
    model.wheelMesh = EnginePreview::EngineCore::Geometry::PrimitiveGenerator::Cylinder(16u);
    return model;
}

bool Vehicle::Initialize(SceneGraph& graph,
                         const VehicleConfig& config,
                         const VehicleModel& model,
                         std::string name) {
    if (lifecycle_ != VehicleLifecycle::Uninitialized || !model.IsValid() ||
        !IsValidTuning(config.tuning) || !IsFinite(config.spawnPosition) ||
        !IsFinite(config.spawnRotation)) {
        return false;
    }
    if (config.driveMode != VehicleDriveMode::Wheeled &&
        config.driveMode != VehicleDriveMode::Tracked) {
        return false;
    }

    graph_ = &graph;
    tuning_ = config.tuning;
    chassis_.massKilograms = tuning_.massKilograms;
    driveMode_ = config.driveMode;
    spawnPosition_ = config.spawnPosition;
    spawnRotation_ = config.spawnRotation.LengthSquared() > 1.0e-8f
        ? config.spawnRotation.Normalized() : Quaternion::Identity();
    model_ = model;
    if (!BuildSceneObjects(config, name)) {
        SceneObject* const root = graph_->FindObject(rootObjectId_);
        if (root != nullptr) {
            graph_->RemoveObject(*root);
        }
        graph_ = nullptr;
        rootObjectId_ = 0;
        chassis_ = {};
        cabinObjectId_ = 0;
        frontBumperObjectId_ = 0;
        rearBumperObjectId_ = 0;
        wheels_ = {};
        tracks_ = {};
        return false;
    }
    ApplyModel();
    SetDriveModeVisibility();
    lifecycle_ = VehicleLifecycle::Running;
    return true;
}

bool Vehicle::BuildSceneObjects(const VehicleConfig& config, const std::string& name) {
    SceneObject* const root = graph_->AddObject(name);
    if (root == nullptr) {
        return false;
    }
    rootObjectId_ = root->Id();
    root->GetTransform().SetPosition(spawnPosition_);
    root->GetTransform().SetRotation(spawnRotation_);

    SceneObject* const chassisObject = graph_->AddObject("Chassis", root);
    SceneObject* const cabin = graph_->AddObject("Cabin", root);
    SceneObject* const frontBumper = graph_->AddObject("Front Bumper", root);
    SceneObject* const rearBumper = graph_->AddObject("Rear Bumper", root);
    if (chassisObject == nullptr || cabin == nullptr || frontBumper == nullptr || rearBumper == nullptr) {
        return false;
    }
    chassis_.objectId = chassisObject->Id();
    cabinObjectId_ = cabin->Id();
    frontBumperObjectId_ = frontBumper->Id();
    rearBumperObjectId_ = rearBumper->Id();

    chassisObject->GetTransform().SetPosition({0.0f, 0.76f, 0.0f});
    chassisObject->GetTransform().SetScale({1.44f, 0.52f, 2.42f});
    cabin->GetTransform().SetPosition({0.0f, 1.17f, 0.12f});
    cabin->GetTransform().SetScale({1.05f, 0.42f, 1.13f});
    frontBumper->GetTransform().SetPosition({0.0f, 0.58f, -1.30f});
    frontBumper->GetTransform().SetScale({1.52f, 0.16f, 0.20f});
    rearBumper->GetTransform().SetPosition({0.0f, 0.58f, 1.30f});
    rearBumper->GetTransform().SetScale({1.52f, 0.16f, 0.20f});

    constexpr std::array<Vector3, kVehicleWheelCount> wheelPositions{{
        {-0.83f, 0.0f, -0.84f}, {0.83f, 0.0f, -0.84f},
        {-0.83f, 0.0f, 0.84f}, {0.83f, 0.0f, 0.84f},
    }};
    for (std::size_t index = 0; index < wheels_.size(); ++index) {
        SceneObject* const wheel = graph_->AddObject(
            index < 2u ? "Front Wheel" : "Rear Wheel", root);
        if (wheel == nullptr) {
            return false;
        }
        wheels_[index].objectId = wheel->Id();
        wheels_[index].localPosition = wheelPositions[index];
        wheels_[index].localPosition.y = tuning_.wheelRadius;
        wheels_[index].radius = tuning_.wheelRadius;
        wheels_[index].steerable = index < 2u;
    }

    constexpr float trackSide = 0.91f;
    for (std::size_t side = 0; side < tracks_.size(); ++side) {
        const bool leftSide = side == 0u;
        SceneObject* const track = graph_->AddObject(leftSide ? "Left Track" : "Right Track", root);
        if (track == nullptr) {
            return false;
        }
        SceneObject* const rail = graph_->AddObject(leftSide ? "Left Track Rail" : "Right Track Rail",
                                                    track);
        if (rail == nullptr) {
            return false;
        }
        tracks_[side].objectId = track->Id();
        tracks_[side].railObjectId = rail->Id();
        tracks_[side].leftSide = leftSide;
        tracks_[side].effectiveRadius = kTrackBeltRadius;
        track->GetTransform().SetPosition({leftSide ? -trackSide : trackSide,
                                           tuning_.wheelRadius + 0.06f, 0.0f});
        rail->GetTransform().SetScale({0.26f, 0.40f, 1.68f});

        for (std::size_t treadIndex = 0; treadIndex < kVehicleTrackTreadCount; ++treadIndex) {
            SceneObject* const tread = graph_->AddObject("Track Tread", track);
            if (tread == nullptr) {
                return false;
            }
            tracks_[side].treadObjectIds[treadIndex] = tread->Id();
        }
    }

    if (!SetTuning(config.tuning)) {
        return false;
    }
    UpdateWheelVisuals();
    UpdateTrackTreads();
    return true;
}

void Vehicle::Start() noexcept {
    if (lifecycle_ == VehicleLifecycle::Uninitialized || lifecycle_ == VehicleLifecycle::Destroyed) {
        return;
    }
    input_ = {};
    lifecycle_ = VehicleLifecycle::Running;
}

void Vehicle::Stop() noexcept {
    if (lifecycle_ == VehicleLifecycle::Uninitialized || lifecycle_ == VehicleLifecycle::Destroyed) {
        return;
    }
    input_ = {};
    chassis_.speedMetersPerSecond = 0.0f;
    chassis_.velocity = {};
    chassis_.acceleration = {};
    lifecycle_ = VehicleLifecycle::Stopped;
}

void Vehicle::Reset() noexcept {
    if (graph_ == nullptr || lifecycle_ == VehicleLifecycle::Uninitialized ||
        lifecycle_ == VehicleLifecycle::Destroyed) {
        return;
    }
    SceneObject* const root = graph_->FindObject(rootObjectId_);
    if (root == nullptr) {
        lifecycle_ = VehicleLifecycle::Destroyed;
        return;
    }
    root->GetTransform().SetPosition(spawnPosition_);
    root->GetTransform().SetRotation(spawnRotation_);
    input_ = {};
    chassis_.speedMetersPerSecond = 0.0f;
    chassis_.velocity = {};
    chassis_.acceleration = {};
    for (WheelComponent& wheel : wheels_) {
        wheel.rotationRadians = 0.0f;
    }
    for (TrackComponent& track : tracks_) {
        track.rotationRadians = 0.0f;
        track.phase = 0.0f;
    }
    lifecycle_ = VehicleLifecycle::Stopped;
    UpdateWheelVisuals();
    UpdateTrackTreads();
}

void Vehicle::Destroy() noexcept {
    if (lifecycle_ == VehicleLifecycle::Uninitialized || lifecycle_ == VehicleLifecycle::Destroyed) {
        return;
    }
    if (graph_ != nullptr) {
        SceneObject* const root = graph_->FindObject(rootObjectId_);
        if (root != nullptr) {
            graph_->RemoveObject(*root);
        }
    }
    graph_ = nullptr;
    rootObjectId_ = 0;
    chassis_ = {};
    cabinObjectId_ = 0;
    frontBumperObjectId_ = 0;
    rearBumperObjectId_ = 0;
    wheels_ = {};
    tracks_ = {};
    model_ = {};
    input_ = {};
    lifecycle_ = VehicleLifecycle::Destroyed;
}

void Vehicle::Update(double deltaSeconds) noexcept {
    if (lifecycle_ != VehicleLifecycle::Running || graph_ == nullptr ||
        !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0) {
        return;
    }
    SceneObject* const root = graph_->FindObject(rootObjectId_);
    if (root == nullptr) {
        lifecycle_ = VehicleLifecycle::Destroyed;
        return;
    }

    const float delta = static_cast<float>(std::clamp(deltaSeconds, 0.0, kMaximumPhysicsStepSeconds));
    if (delta <= 0.0f) {
        return;
    }
    const float speed = chassis_.speedMetersPerSecond;
    const float speedSign = Sign(speed);
    const float engineForce = input_.throttle * tuning_.engineForceNewtons;
    const float brakeForce = speedSign * input_.brake * tuning_.brakeForceNewtons;
    const float resistanceForce = std::abs(speed) > 0.015f
        ? speedSign * (tuning_.rollingResistanceNewtons +
                       tuning_.aerodynamicDrag * speed * speed)
        : 0.0f;
    const float longitudinalAcceleration =
        (engineForce - brakeForce - resistanceForce) / tuning_.massKilograms;
    float nextSpeed = speed + longitudinalAcceleration * delta;
    nextSpeed = std::clamp(nextSpeed, -tuning_.maximumReverseSpeed,
                           tuning_.maximumForwardSpeed);
    if (input_.throttle == 0.0f &&
        ((speed > 0.0f && nextSpeed < 0.0f) || (speed < 0.0f && nextSpeed > 0.0f))) {
        nextSpeed = 0.0f;
    }
    if (input_.brake > 0.0f &&
        ((speed > 0.0f && nextSpeed < 0.0f) || (speed < 0.0f && nextSpeed > 0.0f))) {
        nextSpeed = 0.0f;
    }

    const float steeringAngle = input_.steering * tuning_.maximumSteeringRadians;
    float yawRate = 0.0f;
    float leftTrackMultiplier = 1.0f;
    float rightTrackMultiplier = 1.0f;
    if (driveMode_ == VehicleDriveMode::Wheeled) {
        yawRate = (nextSpeed / tuning_.wheelbase) * std::tan(steeringAngle);
    } else {
        constexpr float differentialRatio = 0.55f;
        leftTrackMultiplier -= input_.steering * differentialRatio;
        rightTrackMultiplier += input_.steering * differentialRatio;
        const float leftSpeed = nextSpeed * leftTrackMultiplier;
        const float rightSpeed = nextSpeed * rightTrackMultiplier;
        yawRate = (rightSpeed - leftSpeed) / tuning_.trackWidth;
    }

    const float travelDistance = (speed + nextSpeed) * 0.5f * delta;
    const Quaternion oldRotation = root->GetTransform().Rotation();
    const Vector3 forward = oldRotation.Rotate({0.0f, 0.0f, -1.0f}).Normalized();
    root->GetTransform().SetPosition(root->GetTransform().Position() + forward * travelDistance);
    const float yawDelta = std::clamp(yawRate * delta, -0.25f, 0.25f);
    root->GetTransform().SetRotation(
        Quaternion::FromAxisAngle({0.0f, 1.0f, 0.0f}, yawDelta) * oldRotation);

    chassis_.speedMetersPerSecond = nextSpeed;
    chassis_.velocity = forward * nextSpeed;
    chassis_.acceleration = forward * longitudinalAcceleration;
    for (WheelComponent& wheel : wheels_) {
        wheel.rotationRadians = std::remainder(
            wheel.rotationRadians + travelDistance / wheel.radius, kTwoPi);
    }
    const float trackPerimeter = 4.0f * kTrackHalfStraight + 2.0f * kPi * kTrackBeltRadius;
    for (std::size_t side = 0; side < tracks_.size(); ++side) {
        TrackComponent& track = tracks_[side];
        const float sideMultiplier = side == 0u ? leftTrackMultiplier : rightTrackMultiplier;
        const float sideDistance = travelDistance * sideMultiplier;
        track.rotationRadians = std::remainder(
            track.rotationRadians + sideDistance / track.effectiveRadius, kTwoPi);
        track.phase = WrapUnit(track.phase + sideDistance / trackPerimeter);
    }
    UpdateWheelVisuals();
    UpdateTrackTreads();
}

bool Vehicle::SetInput(const VehicleInput& input) noexcept {
    if (lifecycle_ != VehicleLifecycle::Running) {
        input_ = {};
        return false;
    }
    input_.throttle = std::isfinite(input.throttle)
        ? std::clamp(input.throttle, -1.0f, 1.0f) : 0.0f;
    input_.steering = std::isfinite(input.steering)
        ? std::clamp(input.steering, -1.0f, 1.0f) : 0.0f;
    input_.brake = std::isfinite(input.brake)
        ? std::clamp(input.brake, 0.0f, 1.0f) : 0.0f;
    return true;
}

bool Vehicle::SetDriveMode(VehicleDriveMode mode) noexcept {
    if (!IsInitialized() || (mode != VehicleDriveMode::Wheeled && mode != VehicleDriveMode::Tracked)) {
        return false;
    }
    driveMode_ = mode;
    input_ = {};
    SetDriveModeVisibility();
    return true;
}

bool Vehicle::SetModel(const VehicleModel& model) noexcept {
    if (!IsInitialized() || !model.IsValid()) {
        return false;
    }
    model_ = model;
    ApplyModel();
    return true;
}

bool Vehicle::SetTuning(const VehicleTuning& tuning) noexcept {
    if (!IsValidTuning(tuning)) {
        return false;
    }
    tuning_ = tuning;
    chassis_.massKilograms = tuning_.massKilograms;
    for (WheelComponent& wheel : wheels_) {
        wheel.radius = tuning_.wheelRadius;
        wheel.localPosition.y = tuning_.wheelRadius;
    }
    if (graph_ != nullptr) {
        UpdateWheelVisuals();
    }
    return true;
}

float Vehicle::SpeedKilometersPerHour() const noexcept {
    return std::isfinite(chassis_.speedMetersPerSecond)
        ? chassis_.speedMetersPerSecond * 3.6f : 0.0f;
}

bool Vehicle::WorldPose(Vector3& position, Quaternion& rotation) const noexcept {
    if (graph_ == nullptr || !IsInitialized()) {
        return false;
    }
    const SceneObject* const root = graph_->FindObject(rootObjectId_);
    if (root == nullptr) {
        return false;
    }
    position = root->WorldMatrix().TransformPoint({});
    rotation = root->GetTransform().Rotation();
    return IsFinite(position) && IsFinite(rotation);
}

void Vehicle::ApplyModel() noexcept {
    if (graph_ == nullptr) {
        return;
    }
    const auto apply = [this](SceneObjectId id, const MeshPtr& mesh, const MaterialPtr& material) {
        SceneObject* const object = graph_->FindObject(id);
        if (object != nullptr) {
            object->SetMesh(mesh);
            object->SetMaterial(material);
        }
    };
    apply(chassis_.objectId, model_.chassisMesh, model_.bodyMaterial);
    apply(cabinObjectId_, model_.cabinMesh, model_.cabinMaterial);
    apply(frontBumperObjectId_, model_.bumperMesh, model_.trimMaterial);
    apply(rearBumperObjectId_, model_.bumperMesh, model_.trimMaterial);
    for (const WheelComponent& wheel : wheels_) {
        apply(wheel.objectId, model_.wheelMesh, model_.wheelMaterial);
    }
    for (const TrackComponent& track : tracks_) {
        apply(track.railObjectId, model_.trackRailMesh, model_.trackMaterial);
        for (const SceneObjectId treadId : track.treadObjectIds) {
            apply(treadId, model_.trackTreadMesh, model_.trackMaterial);
        }
    }
}

void Vehicle::UpdateWheelVisuals() noexcept {
    if (graph_ == nullptr) {
        return;
    }
    const Quaternion axle = Quaternion::FromAxisAngle({0.0f, 0.0f, 1.0f}, 0.5f * kPi);
    for (const WheelComponent& wheelState : wheels_) {
        SceneObject* const wheel = graph_->FindObject(wheelState.objectId);
        if (wheel == nullptr) {
            continue;
        }
        const Quaternion steering = wheelState.steerable
            ? Quaternion::FromAxisAngle({0.0f, 1.0f, 0.0f}, input_.steering * tuning_.maximumSteeringRadians)
            : Quaternion::Identity();
        const Quaternion spin = Quaternion::FromAxisAngle({0.0f, 1.0f, 0.0f}, -wheelState.rotationRadians);
        wheel->GetTransform().SetPosition(wheelState.localPosition);
        wheel->GetTransform().SetRotation(steering * axle * spin);
        wheel->GetTransform().SetScale({wheelState.radius * 2.0f, 0.22f, wheelState.radius * 2.0f});
    }
}

void Vehicle::UpdateTrackTreads() noexcept {
    if (graph_ == nullptr) {
        return;
    }
    const float perimeter = 4.0f * kTrackHalfStraight + 2.0f * kPi * kTrackBeltRadius;
    const float treadLength = perimeter / static_cast<float>(kVehicleTrackTreadCount) * kTreadSizeFactor;
    for (const TrackComponent& track : tracks_) {
        for (std::size_t index = 0; index < track.treadObjectIds.size(); ++index) {
            SceneObject* const tread = graph_->FindObject(track.treadObjectIds[index]);
            if (tread == nullptr) {
                continue;
            }
            const float position = WrapUnit(track.phase +
                static_cast<float>(index) / static_cast<float>(track.treadObjectIds.size()));
            const TrackPose pose = EvaluateTrackPose(position);
            tread->GetTransform().SetPosition(pose.position);
            tread->GetTransform().SetRotation(
                Quaternion::FromAxisAngle({1.0f, 0.0f, 0.0f}, pose.pitchRadians));
            tread->GetTransform().SetScale({0.24f, 0.12f, treadLength});
        }
    }
}

void Vehicle::SetDriveModeVisibility() noexcept {
    if (graph_ == nullptr) {
        return;
    }
    const bool wheeled = driveMode_ == VehicleDriveMode::Wheeled;
    for (const WheelComponent& wheel : wheels_) {
        SceneObject* const object = graph_->FindObject(wheel.objectId);
        if (object != nullptr) {
            object->SetActive(wheeled);
        }
    }
    for (const TrackComponent& track : tracks_) {
        SceneObject* const object = graph_->FindObject(track.objectId);
        if (object != nullptr) {
            object->SetActive(!wheeled);
        }
    }
}

}  // namespace EnginePreview::EngineCore::VehicleSystem
