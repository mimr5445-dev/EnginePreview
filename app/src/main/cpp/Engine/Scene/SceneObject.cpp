#include "Engine/Scene/SceneObject.h"

#include <atomic>
#include <utility>

namespace EnginePreview::EngineCore::Scene {
namespace {

std::atomic<SceneObjectId> g_nextSceneObjectId{1};

}  // namespace

SceneObject::SceneObject(std::string name) noexcept
    : id_(g_nextSceneObjectId.fetch_add(1, std::memory_order_relaxed)),
      name_(std::move(name)) {}

}  // namespace EnginePreview::EngineCore::Scene
