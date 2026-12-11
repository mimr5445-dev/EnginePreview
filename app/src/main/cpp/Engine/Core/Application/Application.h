#pragma once

namespace EnginePreview::EngineCore::Application {

enum class LifecycleState {
    Created,
    Initialized,
    Started,
    Resumed,
    Paused,
    Stopped,
    Shutdown,
};

// Small platform-agnostic lifecycle model driven by the host application.
class Application final {
public:
    bool Initialize() noexcept;
    void Start() noexcept;
    void Resume() noexcept;
    void Pause() noexcept;
    void Stop() noexcept;
    void Shutdown() noexcept;

    LifecycleState State() const noexcept { return state_; }
    bool IsInitialized() const noexcept;
    bool IsResumed() const noexcept { return state_ == LifecycleState::Resumed; }

private:
    LifecycleState state_ = LifecycleState::Created;
};

}  // namespace EnginePreview::EngineCore::Application
