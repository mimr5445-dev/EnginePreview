#pragma once

#include <cmath>

namespace EnginePreview::EngineCore::Math {

struct Vector3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    constexpr Vector3() noexcept = default;
    constexpr Vector3(float xValue, float yValue, float zValue) noexcept
        : x(xValue), y(yValue), z(zValue) {}

    constexpr Vector3 operator+(const Vector3& other) const noexcept {
        return {x + other.x, y + other.y, z + other.z};
    }
    constexpr Vector3 operator-(const Vector3& other) const noexcept {
        return {x - other.x, y - other.y, z - other.z};
    }
    constexpr Vector3 operator-() const noexcept { return {-x, -y, -z}; }
    constexpr Vector3 operator*(float scalar) const noexcept { return {x * scalar, y * scalar, z * scalar}; }
    constexpr Vector3 operator/(float scalar) const noexcept { return {x / scalar, y / scalar, z / scalar}; }
    constexpr Vector3& operator+=(const Vector3& other) noexcept { x += other.x; y += other.y; z += other.z; return *this; }
    constexpr Vector3& operator-=(const Vector3& other) noexcept { x -= other.x; y -= other.y; z -= other.z; return *this; }
    constexpr Vector3& operator*=(float scalar) noexcept { x *= scalar; y *= scalar; z *= scalar; return *this; }
    constexpr bool operator==(const Vector3& other) const noexcept { return x == other.x && y == other.y && z == other.z; }

    constexpr float LengthSquared() const noexcept { return x * x + y * y + z * z; }
    float Length() const noexcept { return std::sqrt(LengthSquared()); }
    constexpr float Dot(const Vector3& other) const noexcept { return x * other.x + y * other.y + z * other.z; }
    constexpr Vector3 Cross(const Vector3& other) const noexcept {
        return {y * other.z - z * other.y,
                z * other.x - x * other.z,
                x * other.y - y * other.x};
    }

    Vector3 Normalized() const noexcept {
        const float length = Length();
        return length > 1.0e-6f ? *this / length : Vector3{};
    }
};

constexpr Vector3 operator*(float scalar, const Vector3& vector) noexcept { return vector * scalar; }

}  // namespace EnginePreview::EngineCore::Math
