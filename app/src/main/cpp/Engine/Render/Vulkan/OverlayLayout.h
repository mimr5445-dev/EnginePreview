#pragma once

#include <algorithm>
#include <cstdint>

namespace EnginePreview::Graphics::Vulkan {

inline constexpr std::uint32_t kOverlayMaximumLines = 8;
inline constexpr std::uint32_t kOverlayCharactersPerLine = 13;
inline constexpr std::uint32_t kOverlayTextMargin = 12;
inline constexpr std::uint32_t kMaterialControlRows = 5;
inline constexpr std::uint32_t kCameraControlRows = 7;

struct PreviewOverlayLayout final {
    std::uint32_t scale = 1;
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
    const std::uint32_t panelGap = 6u * layout.scale;
    layout.materialPanelY = height > layout.materialPanelHeight + kOverlayTextMargin
        ? height - layout.materialPanelHeight - kOverlayTextMargin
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
    layout.vehicleSteeringLabelX = width * 55u / 100u;
    layout.vehicleSteeringLabelY = height * 62u / 100u;
    layout.vehiclePedalLabelX = layout.vehicleSteeringLabelX;
    layout.vehiclePedalLabelY = height * 81u / 100u;
    return layout;
}

inline constexpr std::uint32_t kGameActionRows = 5;

struct DiagnosticsButtonLayout final {
    std::uint32_t scale = 1;
    std::uint32_t x = 0;
    std::uint32_t y = kOverlayTextMargin;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

inline DiagnosticsButtonLayout CalculateDiagnosticsButtonLayout(
    std::uint32_t width, std::uint32_t height) noexcept {
    const std::uint32_t widthScale = std::clamp(width / 360u, 1u, 3u);
    const std::uint32_t heightScale = height > 24u
        ? std::max(1u, (height - 24u) / 140u)
        : 1u;
    DiagnosticsButtonLayout layout{};
    layout.scale = std::min(widthScale, heightScale);
    layout.width = kOverlayCharactersPerLine * 4u * layout.scale;
    layout.height = 24u * layout.scale;
    layout.x = width > layout.width + kOverlayTextMargin
        ? width - layout.width - kOverlayTextMargin : 0u;
    layout.y = height > layout.height + kOverlayTextMargin
        ? kOverlayTextMargin : 0u;
    return layout;
}

struct HomeButtonLayout final {
    std::uint32_t scale = 1;
    std::uint32_t x = kOverlayTextMargin;
    std::uint32_t y = kOverlayTextMargin;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
};

inline HomeButtonLayout CalculateHomeButtonLayout(
    std::uint32_t width, std::uint32_t height) noexcept {
    const DiagnosticsButtonLayout diagnostics =
        CalculateDiagnosticsButtonLayout(width, height);
    HomeButtonLayout layout{};
    layout.scale = diagnostics.scale;
    layout.width = diagnostics.width;
    layout.height = diagnostics.height;
    layout.x = width > layout.width + kOverlayTextMargin
        ? kOverlayTextMargin : 0u;
    layout.y = diagnostics.y;
    return layout;
}

inline std::uint32_t CalculateOverlayTextX(
    std::uint32_t width, std::uint32_t height) noexcept {
    const HomeButtonLayout home = CalculateHomeButtonLayout(width, height);
    const std::uint32_t x = home.x + home.width + kOverlayTextMargin;
    return x < width ? x : kOverlayTextMargin;
}

struct GameActionLayout final {
    std::uint32_t scale = 3;
    std::uint32_t x = kOverlayTextMargin;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t rowHeight = 0;
    std::uint32_t height = 0;
};

inline GameActionLayout CalculateGameActionLayout(std::uint32_t width,
                                                  std::uint32_t height) noexcept {
    GameActionLayout layout{};
    const std::uint32_t widthScale = width >= 1600u ? 4u : (width >= 360u ? 3u : 2u);
    const std::uint32_t heightScale = height >= 500u ? 3u : (height >= 340u ? 2u : 1u);
    layout.scale = std::min(widthScale, heightScale);
    layout.width = kOverlayCharactersPerLine * 4u * layout.scale;
    // Three text rows per button make a large opaque touch target while the
    // middle row carries the readable label.
    layout.rowHeight = 18u * layout.scale;
    layout.height = kGameActionRows * layout.rowHeight;
    layout.x = kOverlayTextMargin;
    layout.y = height > layout.height + kOverlayTextMargin
        ? height - layout.height - kOverlayTextMargin
        : 0u;
    return layout;
}

}  // namespace EnginePreview::Graphics::Vulkan
