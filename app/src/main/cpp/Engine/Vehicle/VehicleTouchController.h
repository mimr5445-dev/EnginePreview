#pragma once

#include "Engine/Vehicle/Vehicle.h"

#include <array>
#include <cstdint>

namespace EnginePreview::EngineCore::VehicleSystem {

struct VehicleTouchRect final {
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;

    bool Contains(float x, float y) const noexcept;
};

struct VehicleTouchLayout final {
    VehicleTouchRect steering{};
    VehicleTouchRect brake{};
    VehicleTouchRect throttle{};

    static VehicleTouchLayout ForViewport(float width, float height) noexcept;
    // Variant that reserves `bottomInset` pixels for the system navigation bar.
    static VehicleTouchLayout ForViewport(float width, float height,
                                          float bottomInset) noexcept;
};

// Allocation-free multi-pointer mapping for the on-screen steering pad and
// brake/throttle pedals. The Android event layer supplies pixel positions.
class VehicleTouchController final {
public:
    static constexpr std::size_t kMaximumPointers = 3;

    void SetViewport(float width, float height) noexcept;
    void SetLayout(const VehicleTouchLayout& layout) noexcept;
    bool PointerDown(std::int32_t pointerId, float x, float y) noexcept;
    bool PointerMove(std::int32_t pointerId, float x, float y) noexcept;
    bool PointerUp(std::int32_t pointerId) noexcept;
    void Reset() noexcept;

    VehicleInput Input() const noexcept;
    bool IsActive() const noexcept;
    bool IsPointerActive(std::int32_t pointerId) const noexcept;
    const VehicleTouchLayout& Layout() const noexcept { return layout_; }

private:
    enum class Control : std::uint8_t {
        None,
        Steering,
        Brake,
        Throttle,
    };

    struct Pointer final {
        std::int32_t id = -1;
        Control control = Control::None;
        float value = 0.0f;
    };

    Control FindControl(float x, float y) const noexcept;
    float SteeringAt(float x) const noexcept;
    void UpdatePointer(Pointer& pointer, float x, float y) noexcept;

    VehicleTouchLayout layout_{};
    std::array<Pointer, kMaximumPointers> pointers_{};
    float viewportWidth_ = 0.0f;
    float viewportHeight_ = 0.0f;
};

}  // namespace EnginePreview::EngineCore::VehicleSystem
