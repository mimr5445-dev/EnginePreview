#include "Engine/Application/AppModel.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <locale>
#include <sstream>

namespace EnginePreview::EngineCore::App {
namespace {

std::string_view Trim(std::string_view value) noexcept {
    constexpr std::string_view whitespace = " \t\r\n";
    const std::size_t first = value.find_first_not_of(whitespace);
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = value.find_last_not_of(whitespace);
    return value.substr(first, last - first + 1u);
}

bool ParseBoolean(std::string_view value, bool fallback) noexcept {
    value = Trim(value);
    if (value == "1" || value == "true" || value == "on" || value == "yes") {
        return true;
    }
    if (value == "0" || value == "false" || value == "off" || value == "no") {
        return false;
    }
    return fallback;
}

float ParseSensitivity(std::string_view value, float fallback) noexcept {
    const std::string text(Trim(value));
    if (text.empty()) {
        return fallback;
    }
    char* end = nullptr;
    errno = 0;
    const float parsed = std::strtof(text.c_str(), &end);
    if (errno != 0 || end != text.c_str() + text.size() || !std::isfinite(parsed)) {
        return fallback;
    }
    return std::clamp(parsed, 0.25f, 3.0f);
}

}  // namespace

const SceneDescriptor* FindEngineScene(std::string_view id) noexcept {
    for (const SceneDescriptor& scene : kEngineScenes) {
        if (scene.id == id) {
            return &scene;
        }
    }
    return nullptr;
}

const SceneDescriptor* FindApplication(std::string_view id) noexcept {
    for (const SceneDescriptor& application : kApplications) {
        if (application.id == id) {
            return &application;
        }
    }
    return nullptr;
}

const SceneDescriptor* FindScene(std::string_view id) noexcept {
    if (const SceneDescriptor* scene = FindEngineScene(id)) {
        return scene;
    }
    return FindApplication(id);
}

std::string_view LanguageCode(Language language) noexcept {
    return language == Language::Arabic ? "ar" : "en";
}

std::string_view QualityCode(QualityMode quality) noexcept {
    switch (quality) {
        case QualityMode::High: return "high";
        case QualityMode::Battery: return "battery";
        case QualityMode::Balanced: break;
    }
    return "balanced";
}

std::string_view BackgroundCode(BackgroundTheme background) noexcept {
    switch (background) {
        case BackgroundTheme::Slate: return "slate";
        case BackgroundTheme::Forest: return "forest";
        case BackgroundTheme::Midnight: break;
    }
    return "midnight";
}

Language ParseLanguage(std::string_view code) noexcept {
    return Trim(code) == "ar" ? Language::Arabic : Language::English;
}

QualityMode ParseQuality(std::string_view code) noexcept {
    const std::string_view value = Trim(code);
    if (value == "high") {
        return QualityMode::High;
    }
    if (value == "battery") {
        return QualityMode::Battery;
    }
    return QualityMode::Balanced;
}

BackgroundTheme ParseBackground(std::string_view code) noexcept {
    const std::string_view value = Trim(code);
    if (value == "slate") {
        return BackgroundTheme::Slate;
    }
    if (value == "forest") {
        return BackgroundTheme::Forest;
    }
    return BackgroundTheme::Midnight;
}

Core::Color BackgroundColor(BackgroundTheme background) noexcept {
    switch (background) {
        case BackgroundTheme::Slate:
            return {0.040f, 0.052f, 0.070f, 1.0f};
        case BackgroundTheme::Forest:
            return {0.018f, 0.045f, 0.038f, 1.0f};
        case BackgroundTheme::Midnight:
            break;
    }
    return {0.025f, 0.035f, 0.060f, 1.0f};
}

AppSettings ParseAppSettings(std::string_view serialized) noexcept {
    AppSettings settings{};
    std::size_t start = 0;
    while (start <= serialized.size()) {
        const std::size_t newline = serialized.find('\n', start);
        const std::size_t end = newline == std::string_view::npos ? serialized.size() : newline;
        const std::string_view line = Trim(serialized.substr(start, end - start));
        if (!line.empty() && line.front() != '#') {
            const std::size_t separator = line.find('=');
            if (separator != std::string_view::npos) {
                const std::string_view key = Trim(line.substr(0, separator));
                const std::string_view value = Trim(line.substr(separator + 1u));
                if (key == "language") {
                    settings.language = ParseLanguage(value);
                } else if (key == "quality") {
                    settings.quality = ParseQuality(value);
                } else if (key == "background") {
                    settings.background = ParseBackground(value);
                } else if (key == "camera_sensitivity") {
                    settings.cameraSensitivity = ParseSensitivity(value, settings.cameraSensitivity);
                } else if (key == "sound") {
                    settings.soundEnabled = ParseBoolean(value, settings.soundEnabled);
                } else if (key == "show_metrics") {
                    settings.showPerformanceMetrics =
                        ParseBoolean(value, settings.showPerformanceMetrics);
                } else if (key == "last_scene" && FindScene(value) != nullptr) {
                    settings.lastScene = std::string(value);
                }
            }
        }
        if (newline == std::string_view::npos) {
            break;
        }
        start = newline + 1u;
    }
    return settings;
}

std::string SerializeAppSettings(const AppSettings& settings) {
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << "version=" << kSettingsSchemaVersion << '\n';
    output << "language=" << LanguageCode(settings.language) << '\n';
    output << "quality=" << QualityCode(settings.quality) << '\n';
    output << "background=" << BackgroundCode(settings.background) << '\n';
    output << "camera_sensitivity=" << std::fixed << std::setprecision(2)
           << std::clamp(settings.cameraSensitivity, 0.25f, 3.0f) << '\n';
    output << "sound=" << (settings.soundEnabled ? "1" : "0") << '\n';
    output << "show_metrics=" << (settings.showPerformanceMetrics ? "1" : "0") << '\n';
    const std::string_view lastScene = FindScene(settings.lastScene) != nullptr
        ? std::string_view(settings.lastScene) : std::string_view("material");
    output << "last_scene=" << lastScene << '\n';
    return output.str();
}

}  // namespace EnginePreview::EngineCore::App