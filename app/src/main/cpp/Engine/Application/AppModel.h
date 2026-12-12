#pragma once

#include "Core/RenderSettings.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace EnginePreview::EngineCore::App {

inline constexpr int kSettingsSchemaVersion = 1;

enum class Language : std::uint8_t {
    English,
    Arabic,
};

enum class QualityMode : std::uint8_t {
    Balanced,
    High,
    Battery,
};

enum class BackgroundTheme : std::uint8_t {
    Midnight,
    Slate,
    Forest,
};

struct AppSettings final {
    Language language = Language::English;
    QualityMode quality = QualityMode::Balanced;
    BackgroundTheme background = BackgroundTheme::Midnight;
    float cameraSensitivity = 1.0f;
    bool soundEnabled = true;
    bool showPerformanceMetrics = true;
    std::string lastScene = "material";
};

struct SceneDescriptor final {
    std::string_view id{};
    std::string_view englishTitle{};
    std::string_view arabicTitle{};
    std::string_view englishSummary{};
    std::string_view arabicSummary{};
    bool engineScene = true;
};

inline constexpr std::array<SceneDescriptor, 5> kEngineScenes{{
    {"material", "PBR Material Studio", "استوديو خامات PBR",
     "Metallic-roughness materials, image lighting, and shadow inspection.",
     "فحص الخامات والإضاءة والظلال بتقنية PBR.", true},
    {"earth", "Earth Orbit", "مدار الأرض",
     "Procedural planet, atmosphere, and orbit camera controls.",
     "كوكب ومحيط جوي وإضاءة مدارية وتحكم بالكاميرا.", true},
    {"terrain", "Terrain Explorer", "مستكشف التضاريس",
     "Height-field terrain with runtime level-of-detail selection.",
     "تضاريس ثلاثية الأبعاد مع تبديل مستويات التفصيل.", true},
    {"vehicle", "Vehicle Dynamics", "ديناميكية المركبات",
     "Wheeled and tracked vehicle simulation with follow cameras.",
     "محاكاة مركبات بعجلات وجنازير مع كاميرا متابعة.", true},
    {"vfx", "VFX Studio", "استوديو المؤثرات",
     "Particle effects, sequences, quality controls, and GPU fallback.",
     "مؤثرات وجسيمات وتسلسلات مع جودة وبديل GPU.", true},
}};

inline constexpr std::array<SceneDescriptor, 1> kApplications{{
    {"frontline", "Frontline Command", "قيادة الجبهة",
     "A complete tactical campaign and skirmish sample built on RM.",
     "حملة تكتيكية ومناوشات كاملة مبنية على محرك RM.", false},
}};

const SceneDescriptor* FindEngineScene(std::string_view id) noexcept;
const SceneDescriptor* FindApplication(std::string_view id) noexcept;
const SceneDescriptor* FindScene(std::string_view id) noexcept;

std::string_view LanguageCode(Language language) noexcept;
std::string_view QualityCode(QualityMode quality) noexcept;
std::string_view BackgroundCode(BackgroundTheme background) noexcept;

Language ParseLanguage(std::string_view code) noexcept;
QualityMode ParseQuality(std::string_view code) noexcept;
BackgroundTheme ParseBackground(std::string_view code) noexcept;

Core::Color BackgroundColor(BackgroundTheme background) noexcept;

AppSettings ParseAppSettings(std::string_view serialized) noexcept;
std::string SerializeAppSettings(const AppSettings& settings);

}  // namespace EnginePreview::EngineCore::App