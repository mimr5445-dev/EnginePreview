#pragma once

#include "Engine/Scene/SceneObject.h"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace EnginePreview::EngineCore::Scene {

using SceneTraversalCallback = void (*)(const SceneObject& object, void* context) noexcept;

// Owns scene objects and their hierarchy. Nodes are allocated only when the
// scene is edited; transform propagation and traversal reuse existing storage.
class SceneGraph final {
public:
    SceneObject* AddObject(std::string name, SceneObject* parent = nullptr);
    bool RemoveObject(SceneObject& object) noexcept;
    bool SetParent(SceneObject& object, SceneObject* parent);

    SceneObject* FindObject(SceneObjectId id) noexcept;
    const SceneObject* FindObject(SceneObjectId id) const noexcept;
    std::size_t ObjectCount() const noexcept { return objects_.size(); }
    const std::vector<SceneObject*>& Roots() const noexcept { return roots_; }

    void UpdateWorldTransforms() noexcept;
    void Traverse(SceneTraversalCallback callback, void* context = nullptr) const noexcept;

private:
    bool Owns(const SceneObject* object) const noexcept;
    void RemoveSubtree(SceneObject& object) noexcept;
    static void UpdateNode(SceneObject& object,
                           const Math::Matrix4& parentWorld,
                           bool parentActive) noexcept;
    static void TraverseNode(const SceneObject& object,
                             SceneTraversalCallback callback,
                             void* context) noexcept;

    std::vector<std::unique_ptr<SceneObject>> objects_;
    std::vector<SceneObject*> roots_;
};

}  // namespace EnginePreview::EngineCore::Scene
