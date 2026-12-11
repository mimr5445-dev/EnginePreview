#pragma once

#include <cmath>

namespace EnginePreview::EngineCore::Math {

struct Vector2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr Vector2() noexcept = default;
    constexpr Vector2(float xValue, float yValue) noexcept : x(xValue), y(yValue) {}

    constexpr Vector2 operator+(const Vector2& other) const noexcept { return {x + other.x, y + other.y}; }
    constexpr Vector2 operator-(const Vector2& other) const noexcept { return {x - other.x, y - other.y}; }
    constexpr Vector2 operator*(float scalar) const noexcept { return {x * scalar, y * scalar}; }
    constexpr Vector2 operator/(float scalar) const noexcept { return {x / scalar, y / scalar}; }
    constexpr Vector2& operator+=(const Vector2& other) noexcept { x += other.x; y += other.y; return *this; }
    constexpr Vector2& operator-=(const Vector2& other) noexcept { x -= other.x; y -= other.y; return *this; }
    constexpr bool operator==(const Vector2& other) const noexcept { return x == other.x && y == other.y; }

    constexpr float LengthSquared() const noexcept { return x * x + y * y; }
    float Length() const noexcept { return std::sqrt(LengthSquared()); }
    constexpr float Dot(const Vector2& other) const noexcept { return x * other.x + y * other.y; }

    Vector2 Normalized() const noexcept {
        const float length = Length();
        return length > 1.0e-6f ? *this / length : Vector2{};
    }
};

constexpr Vector2 operator*(float scalar, const Vector2& vector) noexcept { return vector * scalar; }

}  // namespace EnginePreview::EngineCore::Math
