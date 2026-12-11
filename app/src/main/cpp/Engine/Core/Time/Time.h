#pragma once

#include <chrono>
#include <cstdint>

namespace EnginePreview::EngineCore::Time {

class Time final {
public:
    void Initialize() noexcept;
    void ResetDelta() noexcept;
    double Tick() noexcept;

    double DeltaSeconds() const noexcept { return deltaSeconds_; }
    double ElapsedSeconds() const noexcept { return elapsedSeconds_; }
    std::uint64_t FrameCount() const noexcept { return frameCount_; }

private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point previousTick_{};
    double deltaSeconds_ = 0.0;
    double elapsedSeconds_ = 0.0;
    std::uint64_t frameCount_ = 0;
    bool initialized_ = false;
};

}  // namespace EnginePreview::EngineCore::Time
