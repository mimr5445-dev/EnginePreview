#pragma once

#include "Engine/Core/Math/Vector3.h"
#include "Engine/Scene/Camera.h"

namespace EnginePreview::EngineCore::VehicleSystem {

class Vehicle;

// Keeps the camera's orbit target attached to a vehicle while leaving camera
// orbit and pinch-zoom controls in the existing CameraTouchController intact.
class VehicleFollowCamera final {
public:
    void SetEnabled(bool enabled, Scene::Camera& camera, const Vehicle& vehicle) noexcept;
    void Toggle(Scene::Camera& camera, const Vehicle& vehicle) noexcept;
    void Update(Scene::Camera& camera, const Vehicle& vehicle, double deltaSeconds) noexcept;

    bool IsEnabled() const noexcept { return enabled_; }
    const Math::Vector3& WorldOffset() const noexcept { return worldOffset_; }
    void SetWorldOffset(const Math::Vector3& offset) noexcept;

private:
    bool FollowTarget(const Vehicle& vehicle, Math::Vector3& target) const noexcept;

    bool enabled_ = true;
    bool targetInitialized_ = false;
    Math::Vector3 target_{};
    Math::Vector3 worldOffset_{0.0f, 0.94f, 0.0f};
    float smoothingRate_ = 12.0f;
};

}  // namespace EnginePreview::EngineCore::VehicleSystem
