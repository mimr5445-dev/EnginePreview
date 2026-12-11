#include "Engine/Scene/SceneManager.h"

#include <algorithm>
#include <utility>

namespace EnginePreview::EngineCore::Scene {

Scene& SceneManager::CreateScene(std::string name) {
    scenes_.reserve(scenes_.size() + 1);
    std::unique_ptr<Scene> scene(new Scene(nextSceneId_++, std::move(name)));
    Scene& result = *scene;
    scenes_.push_back(std::move(scene));
    return result;
}

bool SceneManager::DestroyScene(SceneId id) noexcept {
    const auto found = std::find_if(scenes_.begin(), scenes_.end(), [id](const auto& scene) {
        return scene->Id() == id;
    });
    if (found == scenes_.end()) {
        return false;
    }
    if (activeScene_ == found->get()) {
        activeScene_ = nullptr;
    }
    (*found)->SetActive(false);
    scenes_.erase(found);
    return true;
}

bool SceneManager::ActivateScene(SceneId id) noexcept {
    Scene* const scene = FindScene(id);
    if (scene == nullptr) {
        return false;
    }
    if (activeScene_ == scene) {
        return true;
    }
    if (activeScene_ != nullptr) {
        activeScene_->SetActive(false);
    }
    activeScene_ = scene;
    activeScene_->SetActive(true);
    return true;
}

bool SceneManager::DeactivateScene(SceneId id) noexcept {
    Scene* const scene = FindScene(id);
    if (scene == nullptr) {
        return false;
    }
    scene->SetActive(false);
    if (activeScene_ == scene) {
        activeScene_ = nullptr;
    }
    return true;
}

void SceneManager::Clear() noexcept {
    for (const auto& scene : scenes_) {
        scene->SetActive(false);
    }
    activeScene_ = nullptr;
    scenes_.clear();
}

void SceneManager::Update(double deltaSeconds) noexcept {
    if (activeScene_ != nullptr) {
        activeScene_->Update(deltaSeconds);
    }
}

Scene* SceneManager::FindScene(SceneId id) noexcept {
    for (const auto& scene : scenes_) {
        if (scene->Id() == id) {
            return scene.get();
        }
    }
    return nullptr;
}

const Scene* SceneManager::FindScene(SceneId id) const noexcept {
    for (const auto& scene : scenes_) {
        if (scene->Id() == id) {
            return scene.get();
        }
    }
    return nullptr;
}

}  // namespace EnginePreview::EngineCore::Scene
