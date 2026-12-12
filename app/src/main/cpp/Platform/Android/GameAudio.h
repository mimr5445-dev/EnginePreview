#pragma once

#include "samples/frontline_command/TacticsGame.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

struct android_app;

namespace EnginePreview::Platform::Android {

// Small Android SoundPool bridge. The simulation and host tests do not depend
// on Android audio: when compiled without __ANDROID__ the same API is a no-op.
class GameAudio final {
public:
    enum class Cue : std::uint8_t {
        Ui,
        MoveOrder,
        AttackOrder,
        Gunfire,
        Cannon,
        Artillery,
        Missile,
        Torpedo,
        Explosion,
        Alert,
        Radar,
        Spawn,
        ShipHorn,
        Jet,
        Victory,
        Defeat,
        Count,
    };

    bool Initialize(android_app* app) noexcept;
    void Shutdown() noexcept;
    void SetEnabled(bool enabled) noexcept;
    bool Enabled() const noexcept { return enabled_; }
    void Play(Cue cue, float volume = 1.0f) noexcept;
    void Consume(const EngineCore::Game::TacticsGame& game) noexcept;

    static constexpr std::size_t kCueCount = static_cast<std::size_t>(Cue::Count);

private:
    bool enabled_ = true;
    std::array<int, kCueCount> soundIds_{};
    std::array<std::chrono::steady_clock::time_point, kCueCount> nextPlay_{};
    void* soundPool_ = nullptr;
    void* javaVm_ = nullptr;
    bool attachedHere_ = false;
};

}  // namespace EnginePreview::Platform::Android
