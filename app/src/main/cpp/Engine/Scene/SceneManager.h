#pragma once

#include "Engine/Scene/Scene.h"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace EnginePreview::EngineCore::Scene {

// Owns scenes and permits one active scene at a time. Scene storage only grows
// when a scene is created; frame updates use the stable active-scene pointer.
class SceneManager final {
public:
    Scene& CreateScene(std::string name);
    bool DestroyScene(SceneId id) noexcept;
    bool ActivateScene(SceneId id) noexcept;
    bool DeactivateScene(SceneId id) noexcept;
    void Clear() noexcept;
    void Update(double deltaSeconds) noexcept;

    Scene* FindScene(SceneId id) noexcept;
    const Scene* FindScene(SceneId id) const noexcept;
    Scene* ActiveScene() noexcept { return activeScene_; }
    const Scene* ActiveScene() const noexcept { return activeScene_; }
    std::size_t SceneCount() const noexcept { return scenes_.size(); }

private:
    std::vector<std::unique_ptr<Scene>> scenes_;
    Scene* activeScene_ = nullptr;
    SceneId nextSceneId_ = 1;
};

}  // namespace EnginePreview::EngineCore::Scene
