#include "Engine/Scene/SceneGraph.h"

#include <algorithm>
#include <utility>

namespace EnginePreview::EngineCore::Scene {

SceneObject* SceneGraph::AddObject(std::string name, SceneObject* parent) {
    if (parent != nullptr && !Owns(parent)) {
        return nullptr;
    }

    objects_.reserve(objects_.size() + 1);
    if (parent == nullptr) {
        roots_.reserve(roots_.size() + 1);
    } else {
        parent->children_.reserve(parent->children_.size() + 1);
    }

    std::unique_ptr<SceneObject> object(new SceneObject(std::move(name)));
    SceneObject* const result = object.get();
    result->parent_ = parent;
    objects_.push_back(std::move(object));
    if (parent == nullptr) {
        roots_.push_back(result);
    } else {
        parent->children_.push_back(result);
    }
    return result;
}

bool SceneGraph::RemoveObject(SceneObject& object) noexcept {
    if (!Owns(&object)) {
        return false;
    }

    if (object.parent_ != nullptr) {
        auto& siblings = object.parent_->children_;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), &object), siblings.end());
        object.parent_ = nullptr;
    } else {
        roots_.erase(std::remove(roots_.begin(), roots_.end(), &object), roots_.end());
    }
    RemoveSubtree(object);
    return true;
}

bool SceneGraph::SetParent(SceneObject& object, SceneObject* parent) {
    if (!Owns(&object) || (parent != nullptr && !Owns(parent))) {
        return false;
    }
    if (object.parent_ == parent) {
        return true;
    }
    for (const SceneObject* ancestor = parent; ancestor != nullptr; ancestor = ancestor->parent_) {
        if (ancestor == &object) {
            return false;
        }
    }

    if (parent == nullptr) {
        roots_.reserve(roots_.size() + 1);
    } else {
        parent->children_.reserve(parent->children_.size() + 1);
        parent->children_.push_back(&object);
    }

    if (object.parent_ != nullptr) {
        auto& oldSiblings = object.parent_->children_;
        oldSiblings.erase(std::remove(oldSiblings.begin(), oldSiblings.end(), &object), oldSiblings.end());
    } else {
        roots_.erase(std::remove(roots_.begin(), roots_.end(), &object), roots_.end());
    }

    object.parent_ = parent;
    if (parent == nullptr) {
        roots_.push_back(&object);
    }
    return true;
}

SceneObject* SceneGraph::FindObject(SceneObjectId id) noexcept {
    for (const auto& object : objects_) {
        if (object->Id() == id) {
            return object.get();
        }
    }
    return nullptr;
}

const SceneObject* SceneGraph::FindObject(SceneObjectId id) const noexcept {
    for (const auto& object : objects_) {
        if (object->Id() == id) {
            return object.get();
        }
    }
    return nullptr;
}

void SceneGraph::UpdateWorldTransforms() noexcept {
    const Math::Matrix4 identity = Math::Matrix4::Identity();
    for (SceneObject* root : roots_) {
        UpdateNode(*root, identity, true);
    }
}

void SceneGraph::Traverse(SceneTraversalCallback callback, void* context) const noexcept {
    if (callback == nullptr) {
        return;
    }
    for (const SceneObject* root : roots_) {
        TraverseNode(*root, callback, context);
    }
}

bool SceneGraph::Owns(const SceneObject* object) const noexcept {
    if (object == nullptr) {
        return false;
    }
    return std::any_of(objects_.begin(), objects_.end(), [object](const auto& owned) {
        return owned.get() == object;
    });
}

void SceneGraph::RemoveSubtree(SceneObject& object) noexcept {
    while (!object.children_.empty()) {
        SceneObject* const child = object.children_.back();
        object.children_.pop_back();
        child->parent_ = nullptr;
        RemoveSubtree(*child);
    }

    const auto found = std::find_if(objects_.begin(), objects_.end(), [&object](const auto& owned) {
        return owned.get() == &object;
    });
    if (found != objects_.end()) {
        objects_.erase(found);
    }
}

void SceneGraph::UpdateNode(SceneObject& object,
                            const Math::Matrix4& parentWorld,
                            bool parentActive) noexcept {
    object.transform_.UpdateWorldMatrix(parentWorld);
    object.activeInHierarchy_ = parentActive && object.active_;
    for (SceneObject* child : object.children_) {
        UpdateNode(*child, object.transform_.WorldMatrix(), object.activeInHierarchy_);
    }
}

void SceneGraph::TraverseNode(const SceneObject& object,
                              SceneTraversalCallback callback,
                              void* context) noexcept {
    callback(object, context);
    for (const SceneObject* child : object.children_) {
        TraverseNode(*child, callback, context);
    }
}

}  // namespace EnginePreview::EngineCore::Scene
