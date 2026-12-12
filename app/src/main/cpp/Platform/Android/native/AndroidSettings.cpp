#include "Platform/Android/native/AndroidInternal.h"

#include <cstdio>
#include <string>

namespace EnginePreview::Platform::Android {
namespace {

std::string ReadSettingsFile(const char* path) {
    if (path == nullptr || *path == '\0') {
        return {};
    }
    std::FILE* file = std::fopen(path, "rb");
    if (file == nullptr) {
        return {};
    }
    std::string contents;
    std::array<char, 512> buffer{};
    std::size_t count = 0;
    while ((count = std::fread(buffer.data(), 1u, buffer.size(), file)) > 0u &&
           contents.size() < 16u * 1024u) {
        contents.append(buffer.data(), std::min(count, 16u * 1024u - contents.size()));
    }
    std::fclose(file);
    return contents;
}

}  // namespace

bool LoadAppSettings(ActivityState& state, const char* internalDataPath) {
    state.settingsPath.clear();
    if (internalDataPath != nullptr && *internalDataPath != '\0') {
        state.settingsPath = std::string(internalDataPath) + "/rm_engine_settings.txt";
    }
    const std::string serialized = ReadSettingsFile(state.settingsPath.c_str());
    state.settingsLoaded = !serialized.empty();
    state.settings = state.settingsLoaded
        ? EnginePreview::EngineCore::App::ParseAppSettings(serialized)
        : AppSettings{};
    state.renderSettings.background =
        EnginePreview::EngineCore::App::BackgroundColor(state.settings.background);
    state.cameraTouchController.SetSensitivity(state.settings.cameraSensitivity);
    return state.settingsLoaded;
}

bool SaveAppSettings(ActivityState& state) {
    if (state.settingsPath.empty()) {
        return false;
    }
    if (state.activePreviewSceneIndex == kGamePreviewScene) {
        state.settings.soundEnabled = state.warGame.SoundEnabled();
    }
    const std::string contents =
        EnginePreview::EngineCore::App::SerializeAppSettings(state.settings);
    std::FILE* file = std::fopen(state.settingsPath.c_str(), "wb");
    if (file == nullptr) {
        return false;
    }
    const std::size_t written = std::fwrite(
        contents.data(), 1u, contents.size(), file);
    const bool closed = std::fclose(file) == 0;
    return written == contents.size() && closed;
}

VfxQualityProfile MakeVfxQualityProfile(
    EnginePreview::EngineCore::App::QualityMode quality) noexcept {
    VfxQualityProfile profile{};
    profile.maxTotalParticles = 6144u;
    profile.maxActiveEffects = 24u;
    profile.perEffectCapacity = 512u;
    profile.emissionScale = 0.90f;
    profile.lodNearDistance = 12.0f;
    profile.lodFarDistance = 60.0f;
    profile.dynamicLights = true;
    switch (quality) {
        case EnginePreview::EngineCore::App::QualityMode::High:
            profile.maxTotalParticles = 8192u;
            profile.maxActiveEffects = 32u;
            profile.perEffectCapacity = 768u;
            profile.emissionScale = 1.0f;
            profile.lodNearDistance = 16.0f;
            profile.lodFarDistance = 70.0f;
            profile.dynamicLights = true;
            break;
        case EnginePreview::EngineCore::App::QualityMode::Battery:
            profile.maxTotalParticles = 2048u;
            profile.maxActiveEffects = 12u;
            profile.emissionScale = 0.58f;
            profile.lodNearDistance = 9.0f;
            profile.lodFarDistance = 42.0f;
            profile.lodMediumScale = 0.40f;
            profile.lodFarScale = 0.10f;
            profile.dynamicLights = false;
            break;
        case EnginePreview::EngineCore::App::QualityMode::Balanced:
            break;
    }
    return profile;
}

void ApplyAppSettings(ActivityState& state) {
    state.renderSettings.background =
        EnginePreview::EngineCore::App::BackgroundColor(state.settings.background);
    state.renderer.SetBackgroundColor(state.renderSettings.background);
    state.cameraTouchController.SetSensitivity(state.settings.cameraSensitivity);
    state.vfx.SetQualityProfile(MakeVfxQualityProfile(state.settings.quality));
    if (state.settingsLoaded) {
        state.warGame.SetSoundEnabled(state.settings.soundEnabled);
    }
    state.audio.SetEnabled(state.warGame.SoundEnabled());
}

}  // namespace EnginePreview::Platform::Android