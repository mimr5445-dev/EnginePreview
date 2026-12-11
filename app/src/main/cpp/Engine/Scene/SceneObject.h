#pragma once

#include "Engine/Core/Transform/Transform.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace EnginePreview::EngineCore::Scene {

using SceneObjectId = std::uint64_t;

enum class ScenePrimitive : std::uint8_t {
    None,
    Cube,
};

// A CPU-side scene node. Geometry is described with a backend-neutral primitive
// tag; the renderer decides how that primitive is represented on the GPU.
class SceneObject final {
public:
    SceneObject(const SceneObject&) = delete;
    SceneObject& operator=(const SceneObject&) = delete;
    SceneObject(SceneObject&&) = delete;
    SceneObject& operator=(SceneObject&&) = delete;

    SceneObjectId Id() const noexcept { return id_; }
    const std::string& Name() const noexcept { return name_; }
    void SetName(std::string name) { name_ = std::move(name); }

    bool IsActive() const noexcept { return active_; }
    void SetActive(bool active) noexcept { active_ = active; }
    bool IsActiveInHierarchy() const noexcept { return activeInHierarchy_; }

    Transform::Transform& GetTransform() noexcept { return transform_; }
    const Transform::Transform& GetTransform() const noexcept { return transform_; }
    const Math::Matrix4& WorldMatrix() const noexcept { return transform_.WorldMatrix(); }

    ScenePrimitive Primitive() const noexcept { return primitive_; }
    void SetPrimitive(ScenePrimitive primitive) noexcept { primitive_ = primitive; }

    SceneObject* Parent() noexcept { return parent_; }
    const SceneObject* Parent() const noexcept { return parent_; }
    const std::vector<SceneObject*>& Children() const noexcept { return children_; }

private:
    friend class SceneGraph;

    explicit SceneObject(std::string name) noexcept;

    SceneObjectId id_ = 0;
    std::string name_;
    bool active_ = true;
    bool activeInHierarchy_ = true;
    ScenePrimitive primitive_ = ScenePrimitive::None;
    Transform::Transform transform_{};
    SceneObject* parent_ = nullptr;
    std::vector<SceneObject*> children_;
};

}  // namespace EnginePreview::EngineCore::Scene
