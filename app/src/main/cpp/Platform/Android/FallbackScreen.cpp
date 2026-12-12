#include "Platform/Android/FallbackScreen.h"

#include "Core/Log.h"
#include "Engine/Render/Vulkan/OverlayLayout.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <string>

namespace EnginePreview::Platform::Android {
namespace {

using Glyph = std::array<std::uint8_t, 7>;

Glyph GlyphFor(char character) noexcept {
    switch (static_cast<char>(std::toupper(static_cast<unsigned char>(character)))) {
        case 'A': return {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
        case 'B': return {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E};
        case 'C': return {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E};
        case 'D': return {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E};
        case 'E': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F};
        case 'F': return {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10};
        case 'G': return {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F};
        case 'H': return {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
        case 'I': return {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E};
        case 'J': return {0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0C};
        case 'K': return {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11};
        case 'L': return {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F};
        case 'M': return {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11};
        case 'N': return {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11};
        case 'O': return {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
        case 'P': return {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10};
        case 'Q': return {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D};
        case 'R': return {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11};
        case 'S': return {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E};
        case 'T': return {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
        case 'U': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E};
        case 'V': return {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04};
        case 'W': return {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A};
        case 'X': return {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11};
        case 'Y': return {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04};
        case 'Z': return {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F};
        case '0': return {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E};
        case '1': return {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E};
        case '2': return {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F};
        case '3': return {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E};
        case '4': return {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02};
        case '5': return {0x1F, 0x10, 0x10, 0x1E, 0x01, 0x01, 0x1E};
        case '6': return {0x0E, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x0E};
        case '7': return {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08};
        case '8': return {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E};
        case '9': return {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x0E};
        case '-': return {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00};
        case '_': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F};
        case ':': return {0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00};
        case '.': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C};
        case '/': return {0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10};
        case '?': return {0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04};
        case ' ': return {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        default: return {0x1F, 0x11, 0x15, 0x15, 0x15, 0x11, 0x1F};
    }
}

std::uint8_t ToByte(float value) noexcept {
    const float clamped = std::clamp(value, 0.0f, 1.0f);
    return static_cast<std::uint8_t>(clamped * 255.0f + 0.5f);
}

void PutPixel(ANativeWindow_Buffer& buffer,
              int x,
              int y,
              std::uint8_t red,
              std::uint8_t green,
              std::uint8_t blue,
              std::uint8_t alpha = 255) noexcept {
    if (x < 0 || y < 0 || x >= buffer.width || y >= buffer.height) {
        return;
    }

    auto* row = static_cast<std::uint8_t*>(buffer.bits) +
                static_cast<std::size_t>(y) * static_cast<std::size_t>(buffer.stride) *
                    (buffer.format == WINDOW_FORMAT_RGB_565 ? sizeof(std::uint16_t) : sizeof(std::uint32_t));
    if (buffer.format == WINDOW_FORMAT_RGB_565) {
        auto* pixels = reinterpret_cast<std::uint16_t*>(row);
        pixels[x] = static_cast<std::uint16_t>(((red >> 3) << 11) |
                                               ((green >> 2) << 5) |
                                               (blue >> 3));
    } else {
        auto* pixels = reinterpret_cast<std::uint32_t*>(row);
        pixels[x] = static_cast<std::uint32_t>(red) |
                    (static_cast<std::uint32_t>(green) << 8) |
                    (static_cast<std::uint32_t>(blue) << 16) |
                    (static_cast<std::uint32_t>(alpha) << 24);
    }
}

void Fill(ANativeWindow_Buffer& buffer,
          std::uint8_t red,
          std::uint8_t green,
          std::uint8_t blue) noexcept {
    for (int y = 0; y < buffer.height; ++y) {
        for (int x = 0; x < buffer.width; ++x) {
            PutPixel(buffer, x, y, red, green, blue);
        }
    }
}

void FillTriangle(ANativeWindow_Buffer& buffer, int centerX, int topY, int baseY, int halfWidth) noexcept {
    const int safeTop = std::clamp(topY, 0, buffer.height - 1);
    const int safeBase = std::clamp(baseY, safeTop + 1, buffer.height);
    const int verticalSpan = std::max(1, baseY - topY);
    for (int y = safeTop; y < safeBase; ++y) {
        const float progress = static_cast<float>(y - topY) / static_cast<float>(verticalSpan);
        const int rowHalfWidth = std::max(1, static_cast<int>(progress * static_cast<float>(halfWidth)));
        const std::uint8_t red = static_cast<std::uint8_t>(40 + 30 * progress);
        const std::uint8_t green = static_cast<std::uint8_t>(170 + 45 * progress);
        const std::uint8_t blue = static_cast<std::uint8_t>(235 - 25 * progress);
        for (int x = centerX - rowHalfWidth; x <= centerX + rowHalfWidth; ++x) {
            PutPixel(buffer, x, y, red, green, blue);
        }
    }
}

int TextWidth(const char* text, int scale) noexcept {
    if (text == nullptr || *text == '\0') {
        return 0;
    }
    int characters = 0;
    for (const char* cursor = text; *cursor != '\0'; ++cursor) {
        ++characters;
    }
    return std::max(0, (characters * 6 - 1) * scale);
}

void DrawText(ANativeWindow_Buffer& buffer,
              const char* text,
              int x,
              int y,
              int scale,
              std::uint8_t red,
              std::uint8_t green,
              std::uint8_t blue) noexcept {
    if (text == nullptr) {
        return;
    }
    int cursorX = x;
    for (const char* cursor = text; *cursor != '\0'; ++cursor) {
        const Glyph glyph = GlyphFor(*cursor);
        for (int row = 0; row < static_cast<int>(glyph.size()); ++row) {
            for (int column = 0; column < 5; ++column) {
                if ((glyph[static_cast<std::size_t>(row)] & (1u << (4 - column))) == 0) {
                    continue;
                }
                for (int dy = 0; dy < scale; ++dy) {
                    for (int dx = 0; dx < scale; ++dx) {
                        PutPixel(buffer, cursorX + column * scale + dx, y + row * scale + dy,
                                 red, green, blue);
                    }
                }
            }
        }
        cursorX += 6 * scale;
    }
}

void DrawMultilineText(ANativeWindow_Buffer& buffer,
                       const char* text,
                       int x,
                       int y,
                       int scale,
                       std::uint8_t red,
                       std::uint8_t green,
                       std::uint8_t blue) noexcept {
    if (text == nullptr) {
        return;
    }
    const char* lineStart = text;
    int line = 0;
    for (const char* cursor = text;; ++cursor) {
        if (*cursor != '\n' && *cursor != '\0') {
            continue;
        }
        const std::size_t length = static_cast<std::size_t>(cursor - lineStart);
        std::string lineText(lineStart, length);
        DrawText(buffer, lineText.c_str(), x, y + line * 8 * scale,
                 scale, red, green, blue);
        ++line;
        if (*cursor == '\0') {
            break;
        }
        lineStart = cursor + 1;
    }
}

void DrawDiagnosticsButton(ANativeWindow_Buffer& buffer,
                           bool diagnosticsVisible) noexcept {
    const auto button = EnginePreview::Graphics::Vulkan::
        CalculateDiagnosticsButtonLayout(
            static_cast<std::uint32_t>(buffer.width),
            static_cast<std::uint32_t>(buffer.height));
    const int scale = static_cast<int>(button.scale);
    const int x = static_cast<int>(button.x);
    const int y = static_cast<int>(button.y);
    const int width = static_cast<int>(button.width);
    const int height = static_cast<int>(button.height);
    for (int row = y; row < y + height; ++row) {
        for (int column = x; column < x + width; ++column) {
            PutPixel(buffer, column, row, 20, 34, 52);
        }
    }
    const char* label = diagnosticsVisible ? "HIDE" : "DIAG";
    const int labelWidth = TextWidth(label, scale);
    DrawText(buffer, label, x + std::max(0, (width - labelWidth) / 2),
             y + std::max(0, (height - 7 * scale) / 2), scale, 190, 232, 255);
}

void DrawHomeButton(ANativeWindow_Buffer& buffer) noexcept {
    const auto button = EnginePreview::Graphics::Vulkan::CalculateHomeButtonLayout(
        static_cast<std::uint32_t>(buffer.width), static_cast<std::uint32_t>(buffer.height));
    const int scale = static_cast<int>(button.scale);
    const int x = static_cast<int>(button.x);
    const int y = static_cast<int>(button.y);
    for (int row = y; row < y + static_cast<int>(button.height); ++row) {
        for (int column = x; column < x + static_cast<int>(button.width); ++column) {
            PutPixel(buffer, column, row, 20, 34, 52);
        }
    }
    const int labelWidth = TextWidth("HOME", scale);
    DrawText(buffer, "HOME",
             x + std::max(0, (static_cast<int>(button.width) - labelWidth) / 2),
             y + std::max(0, (static_cast<int>(button.height) - 7 * scale) / 2),
             scale, 190, 232, 255);
}

void DrawCenteredText(ANativeWindow_Buffer& buffer,
                      const char* text,
                      int y,
                      int scale,
                      std::uint8_t red,
                      std::uint8_t green,
                      std::uint8_t blue) noexcept {
    const int x = std::max(0, (buffer.width - TextWidth(text, scale)) / 2);
    DrawText(buffer, text, x, y, scale, red, green, blue);
}

}  // namespace

bool DrawFallbackScreen(ANativeWindow* window,
                        const char* headline,
                        const char* detail,
                        const Core::Color& background,
                        const char* diagnosticsText,
                        bool diagnosticsVisible) noexcept {
    if (window == nullptr) {
        return false;
    }

    ANativeWindow_Buffer buffer{};
    const int lockResult = ANativeWindow_lock(window, &buffer, nullptr);
    if (lockResult != 0) {
        return false;
    }

    const bool supportedFormat = buffer.format == WINDOW_FORMAT_RGBA_8888 ||
                                 buffer.format == WINDOW_FORMAT_RGBX_8888 ||
                                 buffer.format == WINDOW_FORMAT_RGB_565;
    if (!supportedFormat || buffer.bits == nullptr || buffer.width <= 0 || buffer.height <= 0) {
        static bool loggedUnsupportedFormat = false;
        if (!loggedUnsupportedFormat) {
            EP_LOG_WARN("Software error screen cannot draw native-window format %d.", buffer.format);
            loggedUnsupportedFormat = true;
        }
        ANativeWindow_unlockAndPost(window);
        return false;
    }

    Fill(buffer, ToByte(background.red), ToByte(background.green), ToByte(background.blue));
    DrawHomeButton(buffer);
    DrawDiagnosticsButton(buffer, diagnosticsVisible);

    const int scale = std::clamp(std::min(buffer.width / 360, buffer.height / 640), 1, 4);
    if (diagnosticsVisible) {
        const auto button = EnginePreview::Graphics::Vulkan::
            CalculateDiagnosticsButtonLayout(
                static_cast<std::uint32_t>(buffer.width),
                static_cast<std::uint32_t>(buffer.height));
        const int margin = static_cast<int>(EnginePreview::Graphics::Vulkan::
            CalculateOverlayTextX(
                static_cast<std::uint32_t>(buffer.width),
                static_cast<std::uint32_t>(buffer.height)));
        const int diagnosticsY = static_cast<int>(button.y + button.height) + 6 * scale;
        DrawText(buffer, "DIAGNOSTICS", margin, margin, scale, 225, 232, 244);
        DrawMultilineText(buffer,
                          diagnosticsText == nullptr ? "NO DIAGNOSTICS" : diagnosticsText,
                          margin, diagnosticsY, scale, 190, 232, 255);
        return ANativeWindow_unlockAndPost(window) == 0;
    }

    const int centerX = buffer.width / 2;
    const int triangleTop = buffer.height * 27 / 100;
    const int triangleBase = buffer.height * 47 / 100;
    const int halfWidth = std::min(buffer.width / 4, buffer.height / 5);
    FillTriangle(buffer, centerX, triangleTop, triangleBase, std::max(2, halfWidth));

    const int titleY = std::min(buffer.height - 8 * scale, buffer.height * 56 / 100);
    const int headlineY = std::min(buffer.height - 8 * scale, buffer.height * 66 / 100);
    const int detailY = std::min(buffer.height - 8 * scale, buffer.height * 75 / 100);
    DrawCenteredText(buffer, "RM", titleY, scale, 225, 232, 244);
    DrawCenteredText(buffer, headline == nullptr ? "VULKAN ERROR" : headline,
                     headlineY, scale, 255, 130, 120);
    DrawCenteredText(buffer, detail == nullptr ? "SEE LOGCAT FOR DETAILS" : detail,
                     detailY, scale, 145, 163, 189);

    return ANativeWindow_unlockAndPost(window) == 0;
}

}  // namespace EnginePreview::Platform::Android
