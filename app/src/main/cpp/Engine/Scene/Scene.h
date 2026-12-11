#pragma once

#include "Engine/Scene/Camera.h"
#include "Engine/Scene/SceneGraph.h"

#include <cstdint>
#include <string>

namespace EnginePreview::EngineCore::Scene {

using SceneId = std::uint64_t;

class Scene final {
public:
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;
    Scene(Scene&&) = delete;
    Scene& operator=(Scene&&) = delete;

    SceneId Id() const noexcept { return id_; }
    const std::string& Name() const noexcept { return name_; }
    bool IsActive() const noexcept { return active_; }

    SceneGraph& Graph() noexcept { return graph_; }
    const SceneGraph& Graph() const noexcept { return graph_; }
    Camera& ActiveCamera() noexcept { return activeCamera_; }
    const Camera& ActiveCamera() const noexcept { return activeCamera_; }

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
    Camera activeCamera_{};
    UpdateCallback updateCallback_ = nullptr;
    void* updateContext_ = nullptr;
};

}  // namespace EnginePreview::EngineCore::Scene
