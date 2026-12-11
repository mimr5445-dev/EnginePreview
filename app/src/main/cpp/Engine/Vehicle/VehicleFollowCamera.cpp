#include "Engine/Vehicle/VehicleFollowCamera.h"

#include "Engine/Vehicle/Vehicle.h"

#include <algorithm>
#include <cmath>

namespace EnginePreview::EngineCore::VehicleSystem {
namespace {

bool IsFinite(const Math::Vector3& value) noexcept {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

}  // namespace

void VehicleFollowCamera::SetEnabled(bool enabled,
                                      Scene::Camera& camera,
                                      const Vehicle& vehicle) noexcept {
    enabled_ = enabled;
    targetInitialized_ = false;
    if (enabled_) {
        Math::Vector3 nextTarget{};
        if (FollowTarget(vehicle, nextTarget)) {
            target_ = nextTarget;
            targetInitialized_ = true;
            camera.SetOrbitTarget(target_);
        }
    }
}

void VehicleFollowCamera::Toggle(Scene::Camera& camera, const Vehicle& vehicle) noexcept {
    SetEnabled(!enabled_, camera, vehicle);
}

void VehicleFollowCamera::Update(Scene::Camera& camera,
                                 const Vehicle& vehicle,
                                 double deltaSeconds) noexcept {
    if (!enabled_) {
        return;
    }
    Math::Vector3 desiredTarget{};
    if (!FollowTarget(vehicle, desiredTarget)) {
        return;
    }
    if (!targetInitialized_ || !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0) {
        target_ = desiredTarget;
        targetInitialized_ = true;
    } else {
        const float delta = std::clamp(static_cast<float>(deltaSeconds), 0.0f, 0.1f);
        const float blend = 1.0f - std::exp(-smoothingRate_ * delta);
        target_ += (desiredTarget - target_) * blend;
    }
    camera.SetOrbitTarget(target_);
}

void VehicleFollowCamera::SetWorldOffset(const Math::Vector3& offset) noexcept {
    if (IsFinite(offset)) {
        worldOffset_ = offset;
        targetInitialized_ = false;
    }
}

bool VehicleFollowCamera::FollowTarget(const Vehicle& vehicle,
                                        Math::Vector3& target) const noexcept {
    Math::Vector3 vehiclePosition{};
    Math::Quaternion vehicleRotation{};
    if (!vehicle.WorldPose(vehiclePosition, vehicleRotation)) {
        return false;
    }
    target = vehiclePosition + vehicleRotation.Rotate(worldOffset_);
    return IsFinite(target);
}

}  // namespace EnginePreview::EngineCore::VehicleSystem
