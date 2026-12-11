#include "Engine/Core/Time/Time.h"

#include <algorithm>

namespace EnginePreview::EngineCore::Time {

void Time::Initialize() noexcept {
    previousTick_ = Clock::now();
    deltaSeconds_ = 0.0;
    elapsedSeconds_ = 0.0;
    frameCount_ = 0;
    initialized_ = true;
}

void Time::ResetDelta() noexcept {
    previousTick_ = Clock::now();
    deltaSeconds_ = 0.0;
    initialized_ = true;
}

double Time::Tick() noexcept {
    const Clock::time_point now = Clock::now();
    if (!initialized_) {
        previousTick_ = now;
        initialized_ = true;
        deltaSeconds_ = 0.0;
        return deltaSeconds_;
    }

    deltaSeconds_ = std::max(0.0, std::chrono::duration<double>(now - previousTick_).count());
    previousTick_ = now;
    elapsedSeconds_ += deltaSeconds_;
    ++frameCount_;
    return deltaSeconds_;
}

}  // namespace EnginePreview::EngineCore::Time
