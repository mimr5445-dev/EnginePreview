#include "Engine/Core/Application/Application.h"

namespace EnginePreview::EngineCore::Application {

bool Application::Initialize() noexcept {
    if (state_ == LifecycleState::Initialized || state_ == LifecycleState::Started ||
        state_ == LifecycleState::Resumed || state_ == LifecycleState::Paused ||
        state_ == LifecycleState::Stopped) {
        return true;
    }
    if (state_ != LifecycleState::Created) {
        return false;
    }
    state_ = LifecycleState::Initialized;
    return true;
}

void Application::Start() noexcept {
    if (state_ == LifecycleState::Initialized || state_ == LifecycleState::Stopped) {
        state_ = LifecycleState::Started;
    }
}

void Application::Resume() noexcept {
    if (state_ == LifecycleState::Initialized || state_ == LifecycleState::Stopped) {
        Start();
    }
    if (state_ == LifecycleState::Started || state_ == LifecycleState::Paused) {
        state_ = LifecycleState::Resumed;
    }
}

void Application::Pause() noexcept {
    if (state_ == LifecycleState::Resumed) {
        state_ = LifecycleState::Paused;
    }
}

void Application::Stop() noexcept {
    if (state_ == LifecycleState::Resumed) {
        Pause();
    }
    if (state_ == LifecycleState::Started || state_ == LifecycleState::Paused) {
        state_ = LifecycleState::Stopped;
    }
}

void Application::Shutdown() noexcept {
    state_ = LifecycleState::Shutdown;
}

bool Application::IsInitialized() const noexcept {
    return state_ != LifecycleState::Created && state_ != LifecycleState::Shutdown;
}

}  // namespace EnginePreview::EngineCore::Application
