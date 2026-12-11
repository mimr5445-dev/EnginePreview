#include "Engine/Scene/Scene.h"

#include <utility>

namespace EnginePreview::EngineCore::Scene {

Scene::Scene(SceneId id, std::string name) noexcept
    : id_(id), name_(std::move(name)) {}

void Scene::Update(double deltaSeconds) noexcept {
    if (!active_) {
        return;
    }
    if (updateCallback_ != nullptr) {
        updateCallback_(*this, deltaSeconds, updateContext_);
    }
    graph_.UpdateWorldTransforms();
}

}  // namespace EnginePreview::EngineCore::Scene
