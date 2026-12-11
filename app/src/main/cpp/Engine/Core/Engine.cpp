#include "Engine/Core/Engine.h"

#include "Engine/Core/Logger/Logger.h"

#include <algorithm>

namespace EnginePreview::EngineCore {

bool Engine::Initialize() noexcept {
    if (initialized_) {
        return true;
    }
    if (!application_.Initialize()) {
        Logging::Logger::Global().Write(Logging::LogLevel::Error,
                                         "Engine initialization rejected by lifecycle state.");
        return false;
    }

    input_.Reset();
    time_.Initialize();
    rootTransform_ = Transform::Transform{};
    smoothedFramesPerSecond_ = 0.0;
    statistics_ = {};
    statistics_.initialized = true;
    initialized_ = true;
    Logging::Logger::Global().Write(Logging::LogLevel::Info, "Engine Core initialized.");
    return true;
}

void Engine::Start() noexcept {
    if (initialized_) {
        application_.Start();
    }
}

void Engine::Resume() noexcept {
    if (!initialized_) {
        return;
    }
    application_.Resume();
    if (application_.IsResumed()) {
        time_.ResetDelta();
        statistics_.running = true;
        Logging::Logger::Global().Write(Logging::LogLevel::Info, "Engine Core resumed.");
    }
}

void Engine::Pause() noexcept {
    if (!initialized_) {
        return;
    }
    application_.Pause();
    time_.ResetDelta();
    statistics_.running = false;
    Logging::Logger::Global().Write(Logging::LogLevel::Info, "Engine Core paused.");
}

void Engine::Stop() noexcept {
    if (!initialized_) {
        return;
    }
    application_.Stop();
    time_.ResetDelta();
    statistics_.running = false;
    Logging::Logger::Global().Write(Logging::LogLevel::Info, "Engine Core stopped.");
}

void Engine::BeginFrame() noexcept {
    if (initialized_) {
        input_.BeginFrame();
    }
}

void Engine::Update() noexcept {
    if (!initialized_ || !application_.IsResumed()) {
        return;
    }

    const double deltaSeconds = time_.Tick();
    if (deltaSeconds > 1.0e-6) {
        const double instantFramesPerSecond = 1.0 / deltaSeconds;
        smoothedFramesPerSecond_ = smoothedFramesPerSecond_ <= 0.0
            ? instantFramesPerSecond
            : smoothedFramesPerSecond_ + (instantFramesPerSecond - smoothedFramesPerSecond_) * 0.10;
    }

    statistics_.initialized = true;
    statistics_.running = true;
    statistics_.deltaSeconds = deltaSeconds;
    statistics_.elapsedSeconds = time_.ElapsedSeconds();
    statistics_.framesPerSecond = std::max(0.0, smoothedFramesPerSecond_);
    statistics_.frameCount = time_.FrameCount();
    scenes_.Update(deltaSeconds);
}

void Engine::Shutdown() noexcept {
    scenes_.Clear();
    if (!initialized_) {
        application_.Shutdown();
        return;
    }
    application_.Shutdown();
    statistics_.initialized = false;
    statistics_.running = false;
    initialized_ = false;
    Logging::Logger::Global().Write(Logging::LogLevel::Info, "Engine Core shut down.");
}

}  // namespace EnginePreview::EngineCore
