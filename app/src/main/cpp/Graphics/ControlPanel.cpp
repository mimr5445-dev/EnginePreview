#include "Graphics/ControlPanel.h"

#include <algorithm>
#include <array>

namespace EnginePreview::Graphics {
namespace {

using Vulkan::PreviewOverlayLayout;

// Labels are the single source of truth for both the drawn text and the touch
// split: "RowPolarityColumns" derives the touch boundary from these strings, so
// the "-" and "+" markers must stay in the label.
constexpr std::array<std::string_view, Vulkan::kCameraControlRows> kCameraRows{{
    "SCENE -/+",
    "MODE -/+",
    "CAM -/+ SEL",
    "ZOOM -/+",
    "SENS -/+ ADJ",
    "SPD -/+ ADJ",
    "FOCUS RESET",
}};

constexpr std::array<std::string_view, Vulkan::kMaterialControlRows> kMaterialRows{{
    "MAT -/+ PICK",
    "ROUGH -/+ ADJ",
    "METAL -/+ ADJ",
    "DRAG ORBIT",
    "PINCH ZOOM",
}};

// Rows 1 and 3 are state dependent and supplied by RowLabel below; the static
// entries here only guarantee the array size.
constexpr std::array<std::string_view, Vulkan::kMaterialControlRows> kVehicleRows{{
    "MODE -/+",
    "GO -/+ STOP",
    "RESET -/+",
    "FOLLOW -/+ ON",
    "LOD -/+",
}};

// Pixel offsets: each glyph is 3 pixels wide inside a 4 pixel cell, and the
// spacing column between glyphs is a 1 pixel gap. Splitting in that gap keeps
// both markers fully inside their half of the row.
constexpr float kGlyphWidthPixels = 3.0f;
constexpr float kGlyphStridePixels = 4.0f;
constexpr float kHalfGapPixels = 0.5f;

std::string_view RowLabel(ControlPanelScene scene,
                          std::uint32_t row,
                          const VehiclePanelState& vehicle) noexcept {
    if (scene == ControlPanelScene::Vehicle) {
        if (row >= kVehicleRows.size()) {
            return {};
        }
        if (row == 1u) {
            // Same length in both states so the touch split never moves. The
            // label always reads "<current> -/+ <result>": the left half does
            // the first action, the right half the second, and the text tells
            // the user which one they are about to get.
            return vehicle.running ? "STOP -/+ GO" : "GO -/+ STOP";
        }
        if (row == 3u) {
            // The label stays the same length in both states so the panel
            // never re-flows when the follow camera is toggled.
            return vehicle.followEnabled ? "FOLLOW -/+ ON" : "FRAME -/+ OFF";
        }
        return kVehicleRows[row];
    }
    return CameraPanelLabel(row);
}

}  // namespace

std::uint32_t CameraPanelRowCount() noexcept {
    return static_cast<std::uint32_t>(kCameraRows.size());
}

std::uint32_t ScenePanelRowCount(ControlPanelScene scene) noexcept {
    if (scene == ControlPanelScene::Vehicle) {
        return static_cast<std::uint32_t>(kVehicleRows.size());
    }
    return Vulkan::kMaterialControlRows;
}

std::string_view CameraPanelLabel(std::uint32_t row) noexcept {
    return row < kCameraRows.size() ? kCameraRows[row] : std::string_view{};
}

std::string_view ScenePanelLabel(ControlPanelScene scene,
                                 std::uint32_t row,
                                 const VehiclePanelState& vehicle) noexcept {
    if (scene == ControlPanelScene::Vehicle) {
        return RowLabel(scene, row, vehicle);
    }
    return row < kMaterialRows.size() ? kMaterialRows[row] : std::string_view{};
}

bool RowPolarityColumns(std::string_view label,
                        std::uint32_t& decreaseColumn,
                        std::uint32_t& increaseColumn) noexcept {
    const auto decrease = label.find('-');
    if (decrease == std::string_view::npos) {
        return false;
    }
    const auto increase = label.find('+', decrease + 1u);
    if (increase == std::string_view::npos) {
        return false;
    }
    decreaseColumn = static_cast<std::uint32_t>(decrease);
    increaseColumn = static_cast<std::uint32_t>(increase);
    return true;
}

float RowSplitOffsetPixels(std::string_view label, std::uint32_t scale) noexcept {
    std::uint32_t decreaseColumn = 0;
    std::uint32_t increaseColumn = 0;
    const float safeScale = static_cast<float>(std::max(scale, 1u));
    if (!RowPolarityColumns(label, decreaseColumn, increaseColumn)) {
        // Single-action rows are split at the cell boundary that also separates
        // the label from its trailing glyphs.
        const float columns = static_cast<float>(std::min<std::uint32_t>(
            static_cast<std::uint32_t>(label.size()), kControlPanelColumns));
        return columns * kGlyphStridePixels * safeScale;
    }
    const float decreaseEnd = static_cast<float>(decreaseColumn) * kGlyphStridePixels +
                              kGlyphWidthPixels;
    const float increaseStart = static_cast<float>(increaseColumn) * kGlyphStridePixels;
    // Midpoint between the two markers, snapped to the one-pixel gap that
    // separates the '-' and '+' cells so neither glyph is bisected.
    return ((decreaseEnd + increaseStart) * 0.5f + kHalfGapPixels) * safeScale;
}

ControlPanelHit HitControlPanel(const PreviewOverlayLayout& layout,
                               ControlPanelScene scene,
                               const VehiclePanelState& vehicle,
                               float x,
                               float y) noexcept {
    if (!(x >= 0.0f) || !(y >= 0.0f)) {
        return {};
    }
    const std::uint32_t scale = std::max(layout.scale, 1u);
    if (!(y >= static_cast<float>(layout.topInset)) ||
        y >= static_cast<float>(layout.materialPanelY + layout.materialPanelHeight)) {
        // Outside the stacked panel column; never steal camera/vehicle drags.
        return {};
    }
    const float left = static_cast<float>(Vulkan::kOverlayTextMargin);
    const float right = left + static_cast<float>(layout.controlWidth);
    if (x < left || x >= right) {
        return {};
    }
    const float rowHeight = static_cast<float>(kControlPanelRowHeightPixels * scale);
    const auto resolve = [&](ControlPanelKind panel,
                             std::uint32_t panelY,
                             std::uint32_t panelHeight,
                             ControlPanelScene rowScene) -> ControlPanelHit {
        const float top = static_cast<float>(panelY);
        if (!(y >= top) || y >= top + static_cast<float>(panelHeight)) {
            return {};
        }
        const std::uint32_t row = static_cast<std::uint32_t>((y - top) / rowHeight);
        const ControlPanelScene sceneForRow =
            panel == ControlPanelKind::Camera ? scene : rowScene;
        const std::string_view label = panel == ControlPanelKind::Camera
            ? CameraPanelLabel(row)
            : ScenePanelLabel(sceneForRow, row, vehicle);
        if (label.empty()) {
            return {};
        }
        const float split = left + RowSplitOffsetPixels(label, scale);
        return {panel, row, x >= split};
    };

    ControlPanelHit hit = resolve(ControlPanelKind::Camera, layout.cameraPanelY,
                                  layout.cameraPanelHeight, scene);
    if (hit.IsValid()) {
        return hit;
    }
    return resolve(ControlPanelKind::Material, layout.materialPanelY,
                   layout.materialPanelHeight, scene);
}

std::uint32_t ControlPanelRowCount(ControlPanelKind panel,
                                   ControlPanelScene scene) noexcept {
    if (panel == ControlPanelKind::Camera) {
        return CameraPanelRowCount();
    }
    if (panel == ControlPanelKind::Material) {
        return ScenePanelRowCount(scene);
    }
    return 0u;
}

}  // namespace EnginePreview::Graphics
