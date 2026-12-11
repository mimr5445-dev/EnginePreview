#pragma once

#include "Engine/Core/Application/Application.h"
#include "Engine/Core/Input/Input.h"
#include "Engine/Core/Time/Time.h"
#include "Engine/Core/Transform/Transform.h"
#include "Engine/Scene/SceneManager.h"

#include <cstdint>

namespace EnginePreview::EngineCore {

struct EngineStatistics {
    bool initialized = false;
    bool running = false;
    double deltaSeconds = 0.0;
    double elapsedSeconds = 0.0;
    double framesPerSecond = 0.0;
    std::uint64_t frameCount = 0;
};

// Small host-independent coordinator for the reusable engine core systems.
class Engine final {
public:
    bool Initialize() noexcept;
    void Start() noexcept;
    void Resume() noexcept;
    void Pause() noexcept;
    void Stop() noexcept;
    void BeginFrame() noexcept;
    void Update() noexcept;
    void Shutdown() noexcept;

    bool IsInitialized() const noexcept { return initialized_; }
    const EngineStatistics& Statistics() const noexcept { return statistics_; }

    Application::Application& Lifecycle() noexcept { return application_; }
    const Application::Application& Lifecycle() const noexcept { return application_; }
    Input::Input& GetInput() noexcept { return input_; }
    const Input::Input& GetInput() const noexcept { return input_; }
    Time::Time& GetTime() noexcept { return time_; }
    const Time::Time& GetTime() const noexcept { return time_; }
    Transform::Transform& RootTransform() noexcept { return rootTransform_; }
    const Transform::Transform& RootTransform() const noexcept { return rootTransform_; }
    Scene::SceneManager& Scenes() noexcept { return scenes_; }
    const Scene::SceneManager& Scenes() const noexcept { return scenes_; }

private:
    Application::Application application_{};
    Input::Input input_{};
    Time::Time time_{};
    Transform::Transform rootTransform_{};
    Scene::SceneManager scenes_{};
    EngineStatistics statistics_{};
    double smoothedFramesPerSecond_ = 0.0;
    bool initialized_ = false;
};

}  // namespace EnginePreview::EngineCore
