#include "Engine/Scene/SceneObject.h"

#include <atomic>
#include <utility>

namespace EnginePreview::EngineCore::Scene {
namespace {

std::atomic<SceneObjectId> g_nextSceneObjectId{1};

}  // namespace

SceneObject::SceneObject(std::string name)
    : id_(g_nextSceneObjectId.fetch_add(1, std::memory_order_relaxed)),
      name_(std::move(name)) {}

void SceneObject::SetMaterial(const Geometry::Material& material) {
    material_ = std::make_shared<Geometry::Material>(material);
}

void SceneObject::SetMaterial(Geometry::MaterialPtr material) noexcept {
    if (material != nullptr) {
        material_ = std::move(material);
    }
}

}  // namespace EnginePreview::EngineCore::Scene
