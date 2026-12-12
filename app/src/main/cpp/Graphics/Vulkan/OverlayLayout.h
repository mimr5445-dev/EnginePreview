#pragma once

#include <algorithm>
#include <cstdint>

namespace EnginePreview::Graphics::Vulkan {

inline constexpr std::uint32_t kOverlayMaximumLines = 8;
inline constexpr std::uint32_t kOverlayCharactersPerLine = 13;
inline constexpr std::uint32_t kOverlayTextMargin = 12;
// Extra distance from the screen edges so the HUD and the touch panels stay
// clear of the status bar and the gesture-navigation area on edge-to-edge
// Android 15+ windows. Expressed in the same pixels as the overlay scale.
inline constexpr std::uint32_t kOverlaySafeInsetStep = 12;
inline constexpr std::uint32_t kMaterialControlRows = 5;
inline constexpr std::uint32_t kCameraControlRows = 7;

struct PreviewOverlayLayout final {
    std::uint32_t scale = 1;
    std::uint32_t topInset = kOverlayTextMargin;
    std::uint32_t bottomInset = kOverlayTextMargin;
    std::uint32_t controlWidth = kOverlayCharactersPerLine * 4u;
    std::uint32_t materialPanelY = 0;
    std::uint32_t materialPanelHeight = kMaterialControlRows * 6u;
    std::uint32_t cameraPanelY = 0;
    std::uint32_t cameraPanelHeight = kCameraControlRows * 6u;
    std::uint32_t vehicleControlScale = 1;
    std::uint32_t vehicleControlWidth = kOverlayCharactersPerLine * 4u;
    std::uint32_t vehicleSteeringLabelX = 0;
    std::uint32_t vehicleSteeringLabelY = 0;
    std::uint32_t vehiclePedalLabelX = 0;
    std::uint32_t vehiclePedalLabelY = 0;
};

inline PreviewOverlayLayout CalculatePreviewOverlayLayout(std::uint32_t width,
                                                           std::uint32_t height) noexcept {
    const std::uint32_t widthScale = std::clamp(width / 360u, 1u, 3u);
    const std::uint32_t heightScale = height > 24u
        ? std::max(1u, (height - 24u) / 140u)
        : 1u;
    PreviewOverlayLayout layout{};
    layout.scale = std::min(widthScale, heightScale);
    layout.controlWidth = kOverlayCharactersPerLine * 4u * layout.scale;
    layout.materialPanelHeight = kMaterialControlRows * 6u * layout.scale;
    layout.cameraPanelHeight = kCameraControlRows * 6u * layout.scale;
    layout.topInset = kOverlayTextMargin + kOverlaySafeInsetStep * layout.scale;
    layout.bottomInset = kOverlayTextMargin + kOverlaySafeInsetStep * layout.scale;
    const std::uint32_t panelGap = 6u * layout.scale;
    layout.materialPanelY = height > layout.materialPanelHeight + layout.bottomInset
        ? height - layout.materialPanelHeight - layout.bottomInset
        : 0u;
    layout.cameraPanelY = layout.materialPanelY > layout.cameraPanelHeight + panelGap
        ? layout.materialPanelY - layout.cameraPanelHeight - panelGap
        : 0u;

    const std::uint32_t vehicleAvailableWidth = width > 2u * kOverlayTextMargin
        ? width - 2u * kOverlayTextMargin : width;
    const std::uint32_t vehicleTargetWidth = vehicleAvailableWidth * 44u / 100u;
    const std::uint32_t vehicleWidthScale = std::max(
        1u, vehicleTargetWidth / (kOverlayCharactersPerLine * 4u));
    const std::uint32_t vehicleHeightScale = std::max(1u, height / 160u);
    layout.vehicleControlScale = std::min({vehicleWidthScale, vehicleHeightScale, 6u});
    layout.vehicleControlWidth = kOverlayCharactersPerLine * 4u * layout.vehicleControlScale;
    const std::uint32_t safeWidth = width > 2u * kOverlayTextMargin
        ? width - 2u * kOverlayTextMargin : width;
    layout.vehicleSteeringLabelX = kOverlayTextMargin + safeWidth * 55u / 100u;
    layout.vehiclePedalLabelX = layout.vehicleSteeringLabelX;
    // Pads are anchored to the bottom of the safe area instead of a percentage
    // of the height: on short screens (320x240) a percentage put the pedal pad
    // under the gesture bar, so the bottom of the pad is unreachable.
    const std::uint32_t padGap = 4u * layout.vehicleControlScale;
    const std::uint32_t padSize = layout.vehicleControlWidth;
    const std::uint32_t safeBottom = height > layout.bottomInset
        ? height - layout.bottomInset : height;
    layout.vehiclePedalLabelY = safeBottom > padSize ? safeBottom - padSize : 0u;
    layout.vehicleSteeringLabelY = layout.vehiclePedalLabelY > padSize + padGap
        ? layout.vehiclePedalLabelY - padSize - padGap : 0u;
    if (layout.vehicleSteeringLabelY < layout.topInset) {
        layout.vehicleSteeringLabelY = layout.topInset;
    }
    return layout;
}

}  // namespace EnginePreview::Graphics::Vulkan
