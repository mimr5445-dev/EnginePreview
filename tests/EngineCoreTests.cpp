#include "Engine/Core/Engine.h"
#include "Engine/Core/Logger/Logger.h"
#include "Engine/Core/Math/Matrix4.h"
#include "Engine/Core/Math/Quaternion.h"
#include "Engine/Core/Math/Vector2.h"
#include "Engine/Core/Math/Vector3.h"
#include "Engine/Core/Transform/Transform.h"
#include "Engine/Scene/Camera.h"
#include "Engine/Scene/SceneManager.h"
#include "Core/Log.h"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <thread>

namespace {

bool NearlyEqual(float left, float right, float epsilon = 1.0e-4f) {
    return std::abs(left - right) <= epsilon;
}

struct CapturedLog {
    std::uint32_t messages = 0;
    EnginePreview::EngineCore::Logging::LogLevel lastLevel =
        EnginePreview::EngineCore::Logging::LogLevel::Verbose;
};

void CaptureLog(EnginePreview::EngineCore::Logging::LogLevel level,
                std::string_view message,
                void* context) noexcept {
    auto* captured = static_cast<CapturedLog*>(context);
    if (captured != nullptr && !message.empty()) {
        ++captured->messages;
        captured->lastLevel = level;
    }
}

void CountSceneUpdates(EnginePreview::EngineCore::Scene::Scene&,
                       double deltaSeconds,
                       void* context) noexcept {
    if (context != nullptr && deltaSeconds > 0.0) {
        ++*static_cast<std::uint32_t*>(context);
    }
}

void CountSceneObjects(const EnginePreview::EngineCore::Scene::SceneObject&,
                       void* context) noexcept {
    if (context != nullptr) {
        ++*static_cast<std::uint32_t*>(context);
    }
}

}  // namespace

int main() {
    using namespace EnginePreview::EngineCore;

    const Math::Vector2 point2{3.0f, 4.0f};
    assert(NearlyEqual(point2.Length(), 5.0f));

    const Math::Vector3 cross = Math::Vector3{1.0f, 0.0f, 0.0f}.Cross({0.0f, 1.0f, 0.0f});
    assert((cross == Math::Vector3{0.0f, 0.0f, 1.0f}));

    constexpr float halfPi = 1.57079632679f;
    const Math::Quaternion rotation = Math::Quaternion::FromAxisAngle({0.0f, 0.0f, 1.0f}, halfPi);
    const Math::Vector3 rotated = rotation.Rotate({1.0f, 0.0f, 0.0f});
    assert(NearlyEqual(rotated.x, 0.0f));
    assert(NearlyEqual(rotated.y, 1.0f));

    Transform::Transform transform;
    transform.SetPosition({2.0f, 0.0f, 0.0f});
    transform.SetRotation(rotation);
    transform.SetScale({2.0f, 2.0f, 2.0f});
    const Math::Vector3 transformed = transform.LocalMatrix().TransformPoint({1.0f, 0.0f, 0.0f});
    assert(NearlyEqual(transformed.x, 2.0f));
    assert(NearlyEqual(transformed.y, 2.0f));

    Scene::SceneManager sceneManager;
    Scene::Scene& firstScene = sceneManager.CreateScene("Hierarchy Test");
    Scene::Scene& secondScene = sceneManager.CreateScene("Activation Test");
    Scene::SceneGraph& graph = firstScene.Graph();
    Scene::SceneObject* root = graph.AddObject("Root");
    assert(root != nullptr);
    Scene::SceneObject* child = graph.AddObject("Child", root);
    assert(child != nullptr);
    Scene::SceneObject* grandchild = graph.AddObject("Grandchild", child);
    assert(grandchild != nullptr);
    assert(root->Id() != child->Id() && child->Id() != grandchild->Id());
    assert(child->Parent() == root && grandchild->Parent() == child);
    root->GetTransform().SetPosition({1.0f, 0.0f, 0.0f});
    root->GetTransform().SetScale({2.0f, 2.0f, 2.0f});
    child->GetTransform().SetPosition({0.0f, 1.0f, 0.0f});
    grandchild->GetTransform().SetPosition({0.0f, 0.0f, 3.0f});
    child->SetPrimitive(Scene::ScenePrimitive::Cube);
    graph.UpdateWorldTransforms();
    const Math::Vector3 childWorld = child->WorldMatrix().TransformPoint({});
    const Math::Vector3 grandchildWorld = grandchild->WorldMatrix().TransformPoint({});
    assert(NearlyEqual(childWorld.x, 1.0f) && NearlyEqual(childWorld.y, 2.0f));
    assert(NearlyEqual(grandchildWorld.x, 1.0f) && NearlyEqual(grandchildWorld.y, 2.0f));
    assert(NearlyEqual(grandchildWorld.z, 6.0f));
    assert(!graph.SetParent(*root, grandchild));
    std::uint32_t traversedObjects = 0;
    graph.Traverse(CountSceneObjects, &traversedObjects);
    assert(traversedObjects == 3);
    child->SetActive(false);
    graph.UpdateWorldTransforms();
    assert(!child->IsActiveInHierarchy() && !grandchild->IsActiveInHierarchy());
    child->SetActive(true);
    graph.UpdateWorldTransforms();
    assert(graph.RemoveObject(*child));
    assert(graph.ObjectCount() == 1 && root->Children().empty());
    assert(sceneManager.ActivateScene(firstScene.Id()));
    assert(firstScene.IsActive() && sceneManager.ActiveScene() == &firstScene);
    assert(sceneManager.ActivateScene(secondScene.Id()));
    assert(!firstScene.IsActive() && secondScene.IsActive());
    assert(sceneManager.DeactivateScene(secondScene.Id()));
    assert(sceneManager.ActiveScene() == nullptr && !secondScene.IsActive());
    assert(sceneManager.DestroyScene(firstScene.Id()));
    assert(sceneManager.SceneCount() == 1);

    Scene::Camera camera;
    camera.SetAspectRatio(16.0f / 9.0f);
    assert(camera.SetVerticalFieldOfViewDegrees(90.0f));
    assert(camera.SetClippingPlanes(0.1f, 100.0f));
    assert(!camera.SetClippingPlanes(1.0f, 1.0f));
    const Math::Matrix4 projection = camera.ProjectionMatrix();
    assert(NearlyEqual(projection(0, 0), 0.5625f));
    assert(NearlyEqual(projection(1, 1), -1.0f));
    assert(NearlyEqual(projection.TransformPoint({0.0f, 0.0f, -0.1f}).z, 0.0f));
    assert(NearlyEqual(projection.TransformPoint({0.0f, 0.0f, -100.0f}).z, 1.0f));
    assert(NearlyEqual(camera.ViewMatrix().TransformPoint({0.0f, 0.0f, 0.0f}).z, -4.5f));
    camera.Orbit(0.5f, 0.25f);
    const Math::Vector3 targetInView = camera.ViewMatrix().TransformPoint(camera.OrbitTarget());
    assert(NearlyEqual(targetInView.x, 0.0f) && NearlyEqual(targetInView.y, 0.0f));
    assert(NearlyEqual(targetInView.z, -camera.OrbitDistance()));

    Input::Input input;
    assert(input.SubmitTouch({Input::TouchPhase::Began, 7, {12.0f, 24.0f}}));
    assert(input.IsTouchDown() && input.WasTouchPressed());
    input.BeginFrame();
    assert(input.PrimaryTouch().phase == Input::TouchPhase::Stationary);
    assert(input.SubmitTouch({Input::TouchPhase::Moved, 7, {18.0f, 30.0f}}));
    assert(input.SubmitTouch({Input::TouchPhase::Ended, 7, {18.0f, 30.0f}}));
    assert(!input.IsTouchDown() && input.WasTouchReleased());
    input.BeginFrame();
    assert(input.PrimaryTouch().phase == Input::TouchPhase::None);

    Time::Time clock;
    clock.Initialize();
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    const double delta = clock.Tick();
    assert(delta > 0.0);
    assert(clock.FrameCount() == 1);

    CapturedLog captured;
    Logging::Logger::Global().SetSink(CaptureLog, &captured);
    EnginePreview::Core::LogInfo("logger adapter %d", 7);
    assert(captured.messages == 1);
    Engine engine;
    assert(engine.Initialize());
    assert(engine.Lifecycle().State() == Application::LifecycleState::Initialized);
    std::uint32_t sceneUpdateCount = 0;
    Scene::Scene& engineScene = engine.Scenes().CreateScene("Engine Scene");
    engineScene.Graph().AddObject("Engine Object");
    engineScene.SetUpdateCallback(CountSceneUpdates, &sceneUpdateCount);
    assert(engine.Scenes().ActivateScene(engineScene.Id()));
    engine.Start();
    engine.Resume();
    engine.BeginFrame();
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    engine.Update();
    assert(engine.Statistics().initialized && engine.Statistics().running);
    assert(engine.Statistics().frameCount == 1);
    assert(engine.Statistics().deltaSeconds > 0.0);
    assert(sceneUpdateCount == 1);
    assert(captured.messages > 0);
    assert(captured.lastLevel == Logging::LogLevel::Info);
    engine.Pause();
    assert(!engine.Statistics().running);
    engine.Resume();
    engine.BeginFrame();
    engine.Update();
    assert(engine.Statistics().frameCount == 2);
    assert(sceneUpdateCount == 2);
    engine.Shutdown();
    assert(!engine.IsInitialized());
    assert(engine.Scenes().SceneCount() == 0);
    Logging::Logger::Global().SetSink(nullptr);

    return 0;
}
