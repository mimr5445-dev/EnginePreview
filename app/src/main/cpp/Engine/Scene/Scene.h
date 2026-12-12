#pragma once

#include "Engine/Lighting/SceneLighting.h"
#include "Engine/Scene/Camera.h"
#include "Engine/Scene/SceneGraph.h"

#include "Engine/Geometry/Mesh.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace EnginePreview::EngineCore::Scene {

using SceneId = std::uint64_t;

class Scene final {
public:
    static constexpr std::size_t kMaximumCameraCount = 4;

    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;
    Scene(Scene&&) = delete;
    Scene& operator=(Scene&&) = delete;

    SceneId Id() const noexcept { return id_; }
    const std::string& Name() const noexcept { return name_; }
    bool IsActive() const noexcept { return active_; }

    SceneGraph& Graph() noexcept { return graph_; }
    const SceneGraph& Graph() const noexcept { return graph_; }
    Camera& ActiveCamera() noexcept { return cameras_[activeCameraIndex_]; }
    const Camera& ActiveCamera() const noexcept { return cameras_[activeCameraIndex_]; }
    Camera* CameraAt(std::size_t index) noexcept {
        return index < cameraCount_ ? &cameras_[index] : nullptr;
    }
    const Camera* CameraAt(std::size_t index) const noexcept {
        return index < cameraCount_ ? &cameras_[index] : nullptr;
    }
    Camera* AddCamera() noexcept {
        if (cameraCount_ >= cameras_.size()) {
            return nullptr;
        }
        cameras_[cameraCount_] = Camera{};
        return &cameras_[cameraCount_++];
    }
    bool SetActiveCamera(std::size_t index) noexcept {
        if (index >= cameraCount_) {
            return false;
        }
        activeCameraIndex_ = index;
        return true;
    }
    std::size_t ActiveCameraIndex() const noexcept { return activeCameraIndex_; }
    std::size_t CameraCount() const noexcept { return cameraCount_; }

    // World-space bounds of every active, renderable (non-atmosphere) object.
    // The renderer derives its directional shadow frustum from this so shadowed
    // geometry stays covered no matter how far it travels from the origin.
    Geometry::BoundingBox RenderBounds() const noexcept;

    Lighting::SceneLighting& Lights() noexcept { return lighting_; }
    const Lighting::SceneLighting& Lights() const noexcept { return lighting_; }

    using UpdateCallback = void (*)(Scene& scene, double deltaSeconds, void* context) noexcept;
    void SetUpdateCallback(UpdateCallback callback, void* context = nullptr) noexcept {
        updateCallback_ = callback;
        updateContext_ = context;
    }

private:
    friend class SceneManager;

    Scene(SceneId id, std::string name) noexcept;
    void SetActive(bool active) noexcept { active_ = active; }
    void Update(double deltaSeconds) noexcept;

    SceneId id_ = 0;
    std::string name_;
    bool active_ = false;
    SceneGraph graph_{};
    std::array<Camera, kMaximumCameraCount> cameras_{};
    std::size_t cameraCount_ = 1;
    std::size_t activeCameraIndex_ = 0;
    Lighting::SceneLighting lighting_{};
    UpdateCallback updateCallback_ = nullptr;
    void* updateContext_ = nullptr;
};

}  // namespace EnginePreview::EngineCore::Scene
