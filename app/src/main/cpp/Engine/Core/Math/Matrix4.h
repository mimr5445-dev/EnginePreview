#pragma once

#include "Engine/Core/Math/Quaternion.h"
#include "Engine/Core/Math/Vector3.h"

#include <array>
#include <cmath>
#include <cstddef>

namespace EnginePreview::EngineCore::Math {

// Column-major storage with column-vector multiplication, matching Vulkan's
// conventional transform layout: element(row, column) is stored at column * 4 + row.
class Matrix4 final {
public:
    constexpr Matrix4() noexcept = default;

    static constexpr Matrix4 Identity() noexcept {
        Matrix4 result;
        result(0, 0) = 1.0f;
        result(1, 1) = 1.0f;
        result(2, 2) = 1.0f;
        result(3, 3) = 1.0f;
        return result;
    }

    static constexpr Matrix4 Translation(const Vector3& translation) noexcept {
        Matrix4 result = Identity();
        result(0, 3) = translation.x;
        result(1, 3) = translation.y;
        result(2, 3) = translation.z;
        return result;
    }

    static constexpr Matrix4 Scaling(const Vector3& scale) noexcept {
        Matrix4 result = Identity();
        result(0, 0) = scale.x;
        result(1, 1) = scale.y;
        result(2, 2) = scale.z;
        return result;
    }

    static Matrix4 Rotation(const Quaternion& rotation) noexcept {
        const Quaternion q = rotation.Normalized();
        const float xx = q.x * q.x;
        const float yy = q.y * q.y;
        const float zz = q.z * q.z;
        const float xy = q.x * q.y;
        const float xz = q.x * q.z;
        const float yz = q.y * q.z;
        const float wx = q.w * q.x;
        const float wy = q.w * q.y;
        const float wz = q.w * q.z;

        Matrix4 result = Identity();
        result(0, 0) = 1.0f - 2.0f * (yy + zz);
        result(0, 1) = 2.0f * (xy - wz);
        result(0, 2) = 2.0f * (xz + wy);
        result(1, 0) = 2.0f * (xy + wz);
        result(1, 1) = 1.0f - 2.0f * (xx + zz);
        result(1, 2) = 2.0f * (yz - wx);
        result(2, 0) = 2.0f * (xz - wy);
        result(2, 1) = 2.0f * (yz + wx);
        result(2, 2) = 1.0f - 2.0f * (xx + yy);
        return result;
    }

    constexpr float& operator()(std::size_t row, std::size_t column) noexcept {
        return values_[column * 4 + row];
    }
    constexpr float operator()(std::size_t row, std::size_t column) const noexcept {
        return values_[column * 4 + row];
    }

    constexpr const float* Data() const noexcept { return values_.data(); }
    constexpr float* Data() noexcept { return values_.data(); }

    constexpr Matrix4 operator*(const Matrix4& other) const noexcept {
        Matrix4 result;
        for (std::size_t column = 0; column < 4; ++column) {
            for (std::size_t row = 0; row < 4; ++row) {
                float sum = 0.0f;
                for (std::size_t inner = 0; inner < 4; ++inner) {
                    sum += (*this)(row, inner) * other(inner, column);
                }
                result(row, column) = sum;
            }
        }
        return result;
    }

    Vector3 TransformPoint(const Vector3& point) const noexcept {
        const float x = (*this)(0, 0) * point.x + (*this)(0, 1) * point.y +
                        (*this)(0, 2) * point.z + (*this)(0, 3);
        const float y = (*this)(1, 0) * point.x + (*this)(1, 1) * point.y +
                        (*this)(1, 2) * point.z + (*this)(1, 3);
        const float z = (*this)(2, 0) * point.x + (*this)(2, 1) * point.y +
                        (*this)(2, 2) * point.z + (*this)(2, 3);
        const float w = (*this)(3, 0) * point.x + (*this)(3, 1) * point.y +
                        (*this)(3, 2) * point.z + (*this)(3, 3);
        if (std::abs(w) > 1.0e-6f && std::abs(w - 1.0f) > 1.0e-6f) {
            return {x / w, y / w, z / w};
        }
        return {x, y, z};
    }

private:
    std::array<float, 16> values_{};
};

}  // namespace EnginePreview::EngineCore::Math
