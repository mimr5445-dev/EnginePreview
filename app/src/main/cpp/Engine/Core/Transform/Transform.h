#pragma once

#include "Engine/Core/Math/Matrix4.h"
#include "Engine/Core/Math/Quaternion.h"
#include "Engine/Core/Math/Vector3.h"

namespace EnginePreview::EngineCore::Transform {

class Transform final {
public:
    constexpr Transform() noexcept = default;

    constexpr const Math::Vector3& Position() const noexcept { return position_; }
    constexpr const Math::Quaternion& Rotation() const noexcept { return rotation_; }
    constexpr const Math::Vector3& Scale() const noexcept { return scale_; }

    constexpr void SetPosition(const Math::Vector3& position) noexcept { position_ = position; }
    void SetRotation(const Math::Quaternion& rotation) noexcept { rotation_ = rotation.Normalized(); }
    constexpr void SetScale(const Math::Vector3& scale) noexcept { scale_ = scale; }

    Math::Matrix4 LocalMatrix() const noexcept {
        return Math::Matrix4::Translation(position_) *
               Math::Matrix4::Rotation(rotation_) *
               Math::Matrix4::Scaling(scale_);
    }

    // The scene graph refreshes this cached matrix after local changes and
    // parent propagation. No heap allocation is performed during the update.
    constexpr const Math::Matrix4& WorldMatrix() const noexcept { return worldMatrix_; }
    void UpdateWorldMatrix(const Math::Matrix4& parentWorld) noexcept {
        worldMatrix_ = parentWorld * LocalMatrix();
    }

private:
    Math::Vector3 position_{};
    Math::Quaternion rotation_{};
    Math::Vector3 scale_{1.0f, 1.0f, 1.0f};
    Math::Matrix4 worldMatrix_ = Math::Matrix4::Identity();
};

}  // namespace EnginePreview::EngineCore::Transform
