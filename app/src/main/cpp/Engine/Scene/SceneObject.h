#pragma once

#include "Engine/Core/Transform/Transform.h"
#include "Engine/Geometry/Material.h"
#include "Engine/Geometry/Mesh.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace EnginePreview::EngineCore::Scene {

using SceneObjectId = std::uint64_t;

// A CPU-side scene node that references shared, backend-neutral geometry and
// material resources; renderers decide how those resources map to the GPU.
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

    const Geometry::MeshPtr& MeshResource() const noexcept { return mesh_; }
    void SetMesh(Geometry::MeshPtr mesh) noexcept { mesh_ = std::move(mesh); }
    Geometry::Material& GetMaterial() noexcept { return *material_; }
    const Geometry::Material& GetMaterial() const noexcept { return *material_; }
    const Geometry::MaterialPtr& GetMaterialResource() const noexcept { return material_; }
    void SetMaterial(const Geometry::Material& material);
    void SetMaterial(Geometry::MaterialPtr material) noexcept;

    SceneObject* Parent() noexcept { return parent_; }
    const SceneObject* Parent() const noexcept { return parent_; }
    const std::vector<SceneObject*>& Children() const noexcept { return children_; }

private:
    friend class SceneGraph;

    explicit SceneObject(std::string name);

    SceneObjectId id_ = 0;
    std::string name_;
    bool active_ = true;
    bool activeInHierarchy_ = true;
    Transform::Transform transform_{};
    Geometry::MeshPtr mesh_{};
    Geometry::MaterialPtr material_ = std::make_shared<Geometry::Material>();
    SceneObject* parent_ = nullptr;
    std::vector<SceneObject*> children_;
};

}  // namespace EnginePreview::EngineCore::Scene
