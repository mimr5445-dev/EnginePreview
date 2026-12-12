#include "Engine/Scene/Scene.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace EnginePreview::EngineCore::Scene {
namespace {

struct BoundsAccumulator final {
    Geometry::BoundingBox bounds{};
};

void AccumulateObjectBounds(const SceneObject& object, void* context) noexcept {
    auto* const accumulator = static_cast<BoundsAccumulator*>(context);
    if (accumulator == nullptr || !object.IsActiveInHierarchy()) {
        return;
    }
    const Geometry::MeshPtr& mesh = object.MeshResource();
    if (mesh == nullptr || !mesh->IsValid() || object.GetMaterial().atmosphere) {
        return;
    }
    const Geometry::BoundingBox& local = mesh->Bounds();
    if (!local.valid) {
        return;
    }
    const Math::Matrix4& world = object.WorldMatrix();
    for (int corner = 0; corner < 8; ++corner) {
        const Math::Vector3 point{
            (corner & 1) != 0 ? local.maximum.x : local.minimum.x,
            (corner & 2) != 0 ? local.maximum.y : local.minimum.y,
            (corner & 4) != 0 ? local.maximum.z : local.minimum.z,
        };
        const Math::Vector3 transformed = world.TransformPoint(point);
        if (!std::isfinite(transformed.x) || !std::isfinite(transformed.y) ||
            !std::isfinite(transformed.z)) {
            continue;
        }
        if (!accumulator->bounds.valid) {
            accumulator->bounds.minimum = transformed;
            accumulator->bounds.maximum = transformed;
            accumulator->bounds.valid = true;
            continue;
        }
        accumulator->bounds.minimum.x = std::min(accumulator->bounds.minimum.x, transformed.x);
        accumulator->bounds.minimum.y = std::min(accumulator->bounds.minimum.y, transformed.y);
        accumulator->bounds.minimum.z = std::min(accumulator->bounds.minimum.z, transformed.z);
        accumulator->bounds.maximum.x = std::max(accumulator->bounds.maximum.x, transformed.x);
        accumulator->bounds.maximum.y = std::max(accumulator->bounds.maximum.y, transformed.y);
        accumulator->bounds.maximum.z = std::max(accumulator->bounds.maximum.z, transformed.z);
    }
}

}  // namespace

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

Geometry::BoundingBox Scene::RenderBounds() const noexcept {
    BoundsAccumulator accumulator{};
    graph_.Traverse(&AccumulateObjectBounds, &accumulator);
    return accumulator.bounds;
}

}  // namespace EnginePreview::EngineCore::Scene
