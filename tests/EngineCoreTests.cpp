#include "Engine/Core/Engine.h"
#include "Engine/Core/Logger/Logger.h"
#include "Engine/Core/Math/Matrix4.h"
#include "Engine/Core/Math/Quaternion.h"
#include "Engine/Core/Math/Vector2.h"
#include "Engine/Core/Math/Vector3.h"
#include "Engine/Core/Transform/Transform.h"
#include "Engine/Geometry/Material.h"
#include "Engine/Geometry/Mesh.h"
#include "Engine/Geometry/PrimitiveGenerator.h"
#include "Engine/Scene/Camera.h"
#include "Engine/Scene/CameraTouchController.h"
#include "Engine/Scene/SceneManager.h"
#include "Core/Log.h"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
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

bool MatrixNearlyEqual(const EnginePreview::EngineCore::Math::Matrix4& left,
                       const EnginePreview::EngineCore::Math::Matrix4& right,
                       float epsilon = 1.0e-4f) {
    for (std::size_t index = 0; index < 16; ++index) {
        if (!NearlyEqual(left.Data()[index], right.Data()[index], epsilon)) {
            return false;
        }
    }
    return true;
}

void ValidateGeneratedMesh(const EnginePreview::EngineCore::Geometry::MeshPtr& mesh) {
    using EnginePreview::EngineCore::Math::Vector3;
    using EnginePreview::EngineCore::Geometry::Vertex;

    assert(mesh != nullptr && mesh->IsValid());
    assert(!mesh->Vertices().empty() && !mesh->Indices().empty());
    assert(mesh->Indices().size() % 3 == 0);
    assert(mesh->Bounds().valid);
    for (const Vertex& vertex : mesh->Vertices()) {
        assert(std::isfinite(vertex.position.x) && std::isfinite(vertex.position.y) &&
               std::isfinite(vertex.position.z));
        assert(std::isfinite(vertex.normal.x) && std::isfinite(vertex.normal.y) &&
               std::isfinite(vertex.normal.z));
        assert(std::isfinite(vertex.uv.x) && std::isfinite(vertex.uv.y));
        assert(NearlyEqual(vertex.normal.Length(), 1.0f, 0.002f));
        assert(vertex.uv.x >= 0.0f && vertex.uv.x <= 1.0f);
        assert(vertex.uv.y >= 0.0f && vertex.uv.y <= 1.0f);
    }
    for (const std::uint32_t index : mesh->Indices()) {
        assert(index < mesh->Vertices().size());
    }
    for (std::size_t index = 0; index < mesh->Indices().size(); index += 3) {
        const Vertex& first = mesh->Vertices()[mesh->Indices()[index]];
        const Vertex& second = mesh->Vertices()[mesh->Indices()[index + 1]];
        const Vertex& third = mesh->Vertices()[mesh->Indices()[index + 2]];
        const Vector3 faceNormal = (second.position - first.position).Cross(
            third.position - first.position);
        if (faceNormal.LengthSquared() <= 1.0e-10f) {
            continue;
        }
        const Vector3 vertexNormal = first.normal + second.normal + third.normal;
        assert(faceNormal.Dot(vertexNormal) > 0.0f);
    }
}

void TestGeometry() {
    using namespace EnginePreview::EngineCore::Geometry;

    const MeshPtr cube = PrimitiveGenerator::Cube();
    const MeshPtr sphere = PrimitiveGenerator::Sphere();
    const MeshPtr plane = PrimitiveGenerator::Plane();
    const MeshPtr cylinder = PrimitiveGenerator::Cylinder();
    assert(cube == PrimitiveGenerator::Cube());
    assert(sphere == PrimitiveGenerator::Sphere());
    assert(plane == PrimitiveGenerator::Plane());
    assert(cylinder == PrimitiveGenerator::Cylinder());
    assert(cube->Id() != sphere->Id() && sphere->Id() != plane->Id());
    assert(cube->Vertices().size() == 24 && cube->Indices().size() == 36);
    assert(sphere->Vertices().size() == 425 && sphere->Indices().size() == 2304);
    assert(plane->Vertices().size() == 4 && plane->Indices().size() == 6);
    assert(cylinder->Vertices().size() == 102 && cylinder->Indices().size() == 288);

    ValidateGeneratedMesh(cube);
    ValidateGeneratedMesh(sphere);
    ValidateGeneratedMesh(plane);
    ValidateGeneratedMesh(cylinder);

    const auto& cubeBounds = cube->Bounds();
    assert(NearlyEqual(cubeBounds.minimum.x, -0.5f));
    assert(NearlyEqual(cubeBounds.minimum.y, -0.5f));
    assert(NearlyEqual(cubeBounds.minimum.z, -0.5f));
    assert(NearlyEqual(cubeBounds.maximum.x, 0.5f));
    assert(NearlyEqual(cubeBounds.maximum.y, 0.5f));
    assert(NearlyEqual(cubeBounds.maximum.z, 0.5f));
    for (const MeshPtr& mesh : {sphere, cylinder}) {
        assert(NearlyEqual(mesh->Bounds().minimum.x, -0.5f));
        assert(NearlyEqual(mesh->Bounds().minimum.y, -0.5f));
        assert(NearlyEqual(mesh->Bounds().minimum.z, -0.5f));
        assert(NearlyEqual(mesh->Bounds().maximum.x, 0.5f));
        assert(NearlyEqual(mesh->Bounds().maximum.y, 0.5f));
        assert(NearlyEqual(mesh->Bounds().maximum.z, 0.5f));
    }
    assert(NearlyEqual(plane->Bounds().minimum.x, -0.5f));
    assert(NearlyEqual(plane->Bounds().minimum.y, 0.0f));
    assert(NearlyEqual(plane->Bounds().minimum.z, -0.5f));
    assert(NearlyEqual(plane->Bounds().maximum.x, 0.5f));
    assert(NearlyEqual(plane->Bounds().maximum.y, 0.0f));
    assert(NearlyEqual(plane->Bounds().maximum.z, 0.5f));

    const MeshPtr customSphere = PrimitiveGenerator::Sphere(8, 4);
    const MeshPtr customCylinder = PrimitiveGenerator::Cylinder(8);
    assert(customSphere->Vertices().size() == 45 && customSphere->Indices().size() == 192);
    assert(customCylinder->Indices().size() == 96);
    ValidateGeneratedMesh(customSphere);
    ValidateGeneratedMesh(customCylinder);

    bool rejectedInvalidIndex = false;
    try {
        Mesh invalid({{{0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f}},
                      {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f}},
                      {{0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f}}},
                     {0, 1, 3});
    } catch (const std::invalid_argument&) {
        rejectedInvalidIndex = true;
    }
    assert(rejectedInvalidIndex);
}

void TestTouchCameraController() {
    using EnginePreview::EngineCore::Math::Matrix4;
    using EnginePreview::EngineCore::Scene::Camera;
    using EnginePreview::EngineCore::Scene::CameraTouchController;

    Camera camera;
    CameraTouchController controller;
    const Matrix4 initialView = camera.ViewMatrix();
    controller.PointerMove(camera, -1, {50.0f, 50.0f});
    assert(MatrixNearlyEqual(initialView, camera.ViewMatrix()));
    controller.PointerDown(4, {100.0f, 100.0f});
    assert(controller.IsActive() && !controller.IsPinching());
    controller.PointerMove(camera, 4, {150.0f, 120.0f});
    assert(!MatrixNearlyEqual(initialView, camera.ViewMatrix()));

    controller.PointerDown(9, {250.0f, 120.0f});
    assert(controller.IsPinching());
    const float initialDistance = camera.OrbitDistance();
    controller.PointerMove(camera, 9, {310.0f, 120.0f});
    assert(camera.OrbitDistance() < initialDistance);
    const float afterPinch = camera.OrbitDistance();
    controller.PointerMove(camera, 4, {130.0f, 120.0f});
    assert(camera.OrbitDistance() < afterPinch);

    controller.PointerUp(4);
    assert(controller.IsActive() && !controller.IsPinching());
    assert(controller.PrimaryPointerId() == 9);
    const Matrix4 beforeOneFingerDrag = camera.ViewMatrix();
    controller.PointerMove(camera, 9, {320.0f, 160.0f});
    assert(!MatrixNearlyEqual(beforeOneFingerDrag, camera.ViewMatrix()));
    controller.PointerUp(9);
    assert(!controller.IsActive());

    camera.Zoom(-100.0f);
    assert(NearlyEqual(camera.OrbitDistance(), 0.25f));
    camera.Zoom(500.0f);
    assert(NearlyEqual(camera.OrbitDistance(), 100.0f));
}

}  // namespace

int main() {
    using namespace EnginePreview::EngineCore;

    TestGeometry();
    TestTouchCameraController();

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
    const auto sharedCubeMesh = Geometry::PrimitiveGenerator::Cube();
    child->SetMesh(sharedCubeMesh);
    grandchild->SetMesh(sharedCubeMesh);
    child->SetMaterial(Geometry::Material({0.85f, 0.3f, 0.2f}, 0.75f));
    assert(child->MeshResource() == grandchild->MeshResource());
    assert(NearlyEqual(child->GetMaterial().baseColor.x, 0.85f));
    assert(NearlyEqual(child->GetMaterial().opacity, 0.75f));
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
