#pragma once

#include "Engine/Core/Math/Vector3.h"

#include <cmath>

namespace EnginePreview::EngineCore::Math {

struct Quaternion {
    float w = 1.0f;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Quaternion() noexcept = default;
    constexpr Quaternion(float wValue, float xValue, float yValue, float zValue) noexcept
        : w(wValue), x(xValue), y(yValue), z(zValue) {}

    static constexpr Quaternion Identity() noexcept { return {}; }

    static Quaternion FromAxisAngle(const Vector3& axis, float radians) noexcept {
        const Vector3 normalizedAxis = axis.Normalized();
        if (normalizedAxis.LengthSquared() <= 1.0e-12f) {
            return Identity();
        }
        const float halfAngle = radians * 0.5f;
        const float sine = std::sin(halfAngle);
        return Quaternion(std::cos(halfAngle),
                          normalizedAxis.x * sine,
                          normalizedAxis.y * sine,
                          normalizedAxis.z * sine).Normalized();
    }

    constexpr float LengthSquared() const noexcept { return w * w + x * x + y * y + z * z; }

    Quaternion Normalized() const noexcept {
        const float length = std::sqrt(LengthSquared());
        if (length <= 1.0e-6f) {
            return Identity();
        }
        return {w / length, x / length, y / length, z / length};
    }

    constexpr Quaternion Conjugate() const noexcept { return {w, -x, -y, -z}; }

    constexpr Quaternion operator*(const Quaternion& other) const noexcept {
        return {
            w * other.w - x * other.x - y * other.y - z * other.z,
            w * other.x + x * other.w + y * other.z - z * other.y,
            w * other.y - x * other.z + y * other.w + z * other.x,
            w * other.z + x * other.y - y * other.x + z * other.w,
        };
    }

    Vector3 Rotate(const Vector3& vector) const noexcept {
        const Quaternion unit = Normalized();
        const Vector3 imaginary{unit.x, unit.y, unit.z};
        const Vector3 twiceCross = 2.0f * imaginary.Cross(vector);
        return vector + unit.w * twiceCross + imaginary.Cross(twiceCross);
    }
};

}  // namespace EnginePreview::EngineCore::Math
