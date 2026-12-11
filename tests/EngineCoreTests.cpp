#include "Engine/Core/Engine.h"
#include "Engine/Core/Logger/Logger.h"
#include "Engine/Core/Math/Matrix4.h"
#include "Engine/Core/Math/Quaternion.h"
#include "Engine/Core/Math/Vector2.h"
#include "Engine/Core/Math/Vector3.h"
#include "Engine/Core/Transform/Transform.h"
#include "Engine/Geometry/Material.h"
#include "Engine/Geometry/Mesh.h"
#include "Engine/Geometry/Texture2D.h"
#include "Engine/Lighting/Pbr.h"
#include "Engine/Lighting/SceneLighting.h"
#include "Engine/Geometry/PrimitiveGenerator.h"
#include "Engine/Scene/Camera.h"
#include "Engine/Scene/CameraTouchController.h"
#include "Engine/Scene/SceneManager.h"
#include "Core/Log.h"
#include "Graphics/Vulkan/OverlayLayout.h"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>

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

void AdvanceCameraController(EnginePreview::EngineCore::Scene::CameraTouchController& controller,
                             EnginePreview::EngineCore::Scene::Camera& camera,
                             std::size_t frames = 60) {
    constexpr double deltaSeconds = 1.0 / 60.0;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        controller.Update(camera, deltaSeconds);
    }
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

void TestPbrLightingAndResources() {
    using namespace EnginePreview::EngineCore;

    const auto baseColorMap = std::make_shared<Geometry::Texture2D>(
        1, 1, std::vector<std::uint8_t>{180, 120, 90, 255}, Geometry::TextureColorSpace::SRGB);
    assert(baseColorMap->Id() != 0);
    assert(baseColorMap->Width() == 1 && baseColorMap->Height() == 1);
    assert(baseColorMap->Pixels().size() == 4);
    assert(baseColorMap->ColorSpace() == Geometry::TextureColorSpace::SRGB);

    bool rejectedInvalidTexture = false;
    try {
        Geometry::Texture2D invalidTexture(2, 2, std::vector<std::uint8_t>{255, 255, 255, 255});
    } catch (const std::invalid_argument&) {
        rejectedInvalidTexture = true;
    }
    assert(rejectedInvalidTexture);

    Geometry::Material editable({0.82f, 0.31f, 0.12f}, 0.9f);
    editable.metallic = 0.65f;
    editable.roughness = 0.24f;
    editable.baseColorTexture = baseColorMap;
    const auto sharedMaterial = std::make_shared<Geometry::Material>(editable);
    sharedMaterial->roughness = 0.37f;
    assert(sharedMaterial->baseColorTexture == baseColorMap);
    assert(NearlyEqual(sharedMaterial->metallic, 0.65f));
    assert(NearlyEqual(sharedMaterial->roughness, 0.37f));

    Lighting::SceneLighting lights;
    assert(lights.AddDirectionalLight({{0.0f, -1.0f, 0.0f}, {1.0f, 0.9f, 0.8f}, 3.5f, true}));
    assert(lights.AddPointLight({{1.0f, 2.0f, 3.0f}, {0.3f, 0.5f, 1.0f}, 20.0f, 9.0f}));
    assert(lights.AddSpotLight({{0.0f, 2.0f, 1.0f}, {0.0f, -1.0f, 0.0f},
                                {1.0f, 0.4f, 0.2f}, 12.0f, 7.0f, 15.0f, 28.0f}));
    assert(lights.DirectionalLightCount() == 1 && lights.PointLightCount() == 1 &&
           lights.SpotLightCount() == 1);
    assert(NearlyEqual(lights.PointLightAt(0).position.x, 1.0f));
    lights.PointLightAt(0).intensity = 42.0f;
    assert(NearlyEqual(lights.PointLightAt(0).intensity, 42.0f));
    lights.ClearLights();
    assert(lights.DirectionalLightCount() == 0 && lights.PointLightCount() == 0 &&
           lights.SpotLightCount() == 0);

    const Math::Vector3 baseColor{0.82f, 0.31f, 0.12f};
    const Math::Vector3 normal{0.0f, 0.0f, 1.0f};
    const Math::Vector3 view{0.0f, 0.0f, 1.0f};
    const Math::Vector3 radiance{4.0f, 4.0f, 4.0f};
    const Math::Vector3 dielectric = Lighting::EvaluateMetallicRoughness(
        baseColor, 0.0f, 0.5f, normal, view, normal, radiance);
    const Math::Vector3 metal = Lighting::EvaluateMetallicRoughness(
        baseColor, 1.0f, 0.85f, normal, view, normal, radiance);
    const Math::Vector3 polished = Lighting::EvaluateMetallicRoughness(
        baseColor, 1.0f, 0.15f, normal, view, normal, radiance);
    const Math::Vector3 rough = Lighting::EvaluateMetallicRoughness(
        baseColor, 1.0f, 0.85f, normal, view, normal, radiance);
    assert(dielectric.x > 0.0f && metal.x > 0.0f);
    assert(dielectric.y > metal.y);
    assert(polished.x > rough.x);

    const Math::Vector3 brightPoint = Lighting::EvaluatePointLight(
        baseColor, 0.0f, 0.5f, normal, view, {}, {0.0f, 0.0f, 2.0f},
        {1.0f, 1.0f, 1.0f}, 12.0f, 10.0f);
    const Math::Vector3 dimPoint = Lighting::EvaluatePointLight(
        baseColor, 0.0f, 0.5f, normal, view, {}, {0.0f, 0.0f, 2.0f},
        {1.0f, 1.0f, 1.0f}, 6.0f, 10.0f);
    const Math::Vector3 distantPoint = Lighting::EvaluatePointLight(
        baseColor, 0.0f, 0.5f, normal, view, {}, {0.0f, 0.0f, 5.0f},
        {1.0f, 1.0f, 1.0f}, 12.0f, 10.0f);
    assert(brightPoint.x > dimPoint.x && brightPoint.z > dimPoint.z);
    assert(brightPoint.x > distantPoint.x);
    const Math::Vector3 displayColor = Lighting::ToneMapReinhardGamma({4.0f, 1.0f, 0.25f});
    assert(displayColor.x > displayColor.y && displayColor.y > displayColor.z);
    assert(displayColor.x <= 1.0f && displayColor.z > 0.0f);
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

void TestPreviewOverlayLayout() {
    using EnginePreview::Graphics::Vulkan::CalculatePreviewOverlayLayout;
    using EnginePreview::Graphics::Vulkan::kCameraControlRows;
    using EnginePreview::Graphics::Vulkan::kMaterialControlRows;
    using EnginePreview::Graphics::Vulkan::kOverlayMaximumLines;
    using EnginePreview::Graphics::Vulkan::kOverlayTextMargin;

    const auto compact = CalculatePreviewOverlayLayout(320u, 240u);
    assert(compact.scale == 1u);
    assert(compact.controlWidth == 64u);
    assert(compact.cameraPanelY + compact.cameraPanelHeight + 6u <= compact.materialPanelY);
    assert(compact.materialPanelY + compact.materialPanelHeight + kOverlayTextMargin <= 240u);
    assert(compact.cameraPanelY > kOverlayTextMargin + kOverlayMaximumLines * 6u * compact.scale);
    assert(compact.cameraPanelHeight == kCameraControlRows * 6u * compact.scale);
    assert(compact.materialPanelHeight == kMaterialControlRows * 6u * compact.scale);

    const auto highDensity = CalculatePreviewOverlayLayout(1080u, 1920u);
    assert(highDensity.scale == 3u);
    assert(highDensity.controlWidth == 192u);
    assert(highDensity.cameraPanelY + highDensity.cameraPanelHeight < highDensity.materialPanelY);
    assert(highDensity.materialPanelY + highDensity.materialPanelHeight +
               kOverlayTextMargin <= 1920u);
}

void TestCameraProjectionAndMultipleCameras() {
    using EnginePreview::EngineCore::Math::Matrix4;
    using EnginePreview::EngineCore::Scene::Camera;
    using EnginePreview::EngineCore::Scene::ProjectionType;
    using EnginePreview::EngineCore::Scene::SceneManager;

    Camera camera;
    assert(camera.Projection() == ProjectionType::Perspective);
    assert(NearlyEqual(camera.VerticalFieldOfViewDegrees(), 60.0f));
    camera.SetAspectRatio(2.0f);
    const Matrix4 perspective = camera.ProjectionMatrix();
    const float focalLength = 1.0f / std::tan(60.0f * 0.5f * 3.14159265358979323846f / 180.0f);
    assert(NearlyEqual(perspective(0, 0), focalLength * 0.5f));
    assert(NearlyEqual(perspective(1, 1), -focalLength));
    assert(NearlyEqual(perspective(2, 2), 100.0f / (0.1f - 100.0f)));
    assert(NearlyEqual(perspective(2, 3), (100.0f * 0.1f) / (0.1f - 100.0f)));
    assert(NearlyEqual(perspective(3, 2), -1.0f));
    assert(camera.SetVerticalFieldOfViewDegrees(90.0f));
    assert(!camera.SetVerticalFieldOfViewDegrees(180.0f));
    assert(camera.SetClippingPlanes(0.5f, 50.0f));
    assert(!camera.SetClippingPlanes(50.0f, 0.5f));
    assert(NearlyEqual(camera.NearPlane(), 0.5f));
    assert(NearlyEqual(camera.FarPlane(), 50.0f));

    camera.SetProjection(ProjectionType::Orthographic);
    assert(camera.SetOrthographicHeight(10.0f));
    assert(!camera.SetOrthographicHeight(0.0f));
    const Matrix4 orthographic = camera.ProjectionMatrix();
    assert(NearlyEqual(orthographic(0, 0), 0.1f));
    assert(NearlyEqual(orthographic(1, 1), -0.2f));
    assert(NearlyEqual(orthographic(2, 2), 1.0f / (0.5f - 50.0f)));
    assert(NearlyEqual(orthographic(2, 3), 0.5f / (0.5f - 50.0f)));
    assert(NearlyEqual(orthographic(3, 3), 1.0f));

    const Camera::State saved = camera.CaptureState();
    camera.SetProjection(ProjectionType::Perspective);
    camera.SetVerticalFieldOfViewDegrees(45.0f);
    camera.SetOrbitTarget({2.0f, 1.0f, 0.0f});
    camera.RestoreState(saved);
    assert(camera.Projection() == ProjectionType::Orthographic);
    assert(NearlyEqual(camera.OrthographicHeight(), 10.0f));
    assert(NearlyEqual(camera.VerticalFieldOfViewDegrees(), 90.0f));
    assert(NearlyEqual(camera.NearPlane(), 0.5f) && NearlyEqual(camera.FarPlane(), 50.0f));

    camera.FocusOn({4.0f, 2.0f, -3.0f}, 6.0f);
    const EnginePreview::EngineCore::Math::Vector3 targetInView =
        camera.ViewMatrix().TransformPoint({4.0f, 2.0f, -3.0f});
    assert(NearlyEqual(targetInView.x, 0.0f, 0.001f));
    assert(NearlyEqual(targetInView.y, 0.0f, 0.001f));
    assert(NearlyEqual(targetInView.z, -6.0f, 0.001f));

    SceneManager scenes;
    auto& scene = scenes.CreateScene("Multiple Cameras");
    assert(scene.CameraCount() == 1u && scene.ActiveCameraIndex() == 0u);
    Camera* const secondCamera = scene.AddCamera();
    assert(secondCamera != nullptr && scene.CameraCount() == 2u);
    secondCamera->SetProjection(ProjectionType::Orthographic);
    assert(scene.SetActiveCamera(1u));
    assert(&scene.ActiveCamera() == secondCamera);
    assert(!scene.SetActiveCamera(scene.CameraCount()));
    assert(scene.AddCamera() != nullptr);
    assert(scene.AddCamera() != nullptr);
    assert(scene.CameraCount() == EnginePreview::EngineCore::Scene::Scene::kMaximumCameraCount);
    assert(scene.AddCamera() == nullptr);
    assert(scene.SetActiveCamera(0u));
}

void TestTouchCameraController() {
    using EnginePreview::EngineCore::Math::Matrix4;
    using EnginePreview::EngineCore::Math::Vector3;
    using EnginePreview::EngineCore::Scene::Camera;
    using EnginePreview::EngineCore::Scene::CameraNavigationMode;
    using EnginePreview::EngineCore::Scene::CameraTouchController;
    using EnginePreview::EngineCore::Scene::ProjectionType;

    Camera camera;
    CameraTouchController controller;
    const Matrix4 initialView = camera.ViewMatrix();
    controller.PointerMove(-1, {50.0f, 50.0f});
    assert(MatrixNearlyEqual(initialView, camera.ViewMatrix()));
    controller.PointerDown(4, {100.0f, 100.0f});
    assert(controller.IsActive() && !controller.IsPinching());
    controller.PointerMove(4, {150.0f, 120.0f});
    assert(MatrixNearlyEqual(initialView, camera.ViewMatrix()));
    controller.Update(camera, 1.0 / 60.0);
    const Matrix4 afterFirstSmoothStep = camera.ViewMatrix();
    assert(!MatrixNearlyEqual(initialView, afterFirstSmoothStep));
    AdvanceCameraController(controller, camera);
    assert(!MatrixNearlyEqual(afterFirstSmoothStep, camera.ViewMatrix()));

    controller.PointerDown(9, {250.0f, 120.0f});
    assert(controller.IsPinching());
    const float initialDistance = camera.OrbitDistance();
    const Vector3 initialTarget = camera.OrbitTarget();
    controller.PointerMove(9, {310.0f, 120.0f});
    assert(NearlyEqual(camera.OrbitDistance(), initialDistance));
    AdvanceCameraController(controller, camera);
    assert(camera.OrbitDistance() < initialDistance);
    assert(!NearlyEqual(camera.OrbitTarget().x, initialTarget.x));
    const float afterPinch = camera.OrbitDistance();
    controller.PointerMove(4, {130.0f, 120.0f});
    AdvanceCameraController(controller, camera);
    assert(camera.OrbitDistance() < afterPinch);

    controller.PointerUp(4);
    assert(controller.IsActive() && !controller.IsPinching());
    assert(controller.PrimaryPointerId() == 9);
    const Matrix4 beforeOneFingerDrag = camera.ViewMatrix();
    controller.PointerMove(9, {320.0f, 160.0f});
    AdvanceCameraController(controller, camera);
    assert(!MatrixNearlyEqual(beforeOneFingerDrag, camera.ViewMatrix()));
    controller.PointerUp(9);
    assert(!controller.IsActive());

    const float distanceBeforeButtonZoom = camera.OrbitDistance();
    controller.RequestZoomStep(1.0f);
    AdvanceCameraController(controller, camera);
    assert(camera.OrbitDistance() < distanceBeforeButtonZoom);
    camera.Zoom(-100.0f);
    assert(NearlyEqual(camera.OrbitDistance(), 0.25f));
    camera.Zoom(500.0f);
    assert(NearlyEqual(camera.OrbitDistance(), 100.0f));

    controller.SetSensitivity(100.0f);
    assert(NearlyEqual(controller.Sensitivity(), 3.0f));
    controller.AdjustSensitivity(-0.5f);
    assert(NearlyEqual(controller.Sensitivity(), 2.5f));
    controller.SetSensitivity(0.1f);
    assert(NearlyEqual(controller.Sensitivity(), 0.25f));
    controller.SetMovementSpeed(100.0f);
    assert(NearlyEqual(controller.MovementSpeed(), 20.0f));
    controller.AdjustMovementSpeed(-1.0f);
    assert(NearlyEqual(controller.MovementSpeed(), 19.0f));
    controller.SetMovementSpeed(4.0f);
    controller.SetSensitivity(1.0f);

    controller.Reset();
    controller.SetNavigationMode(CameraNavigationMode::FreeFly);
    Camera freeCamera;
    const Vector3 initialPosition = freeCamera.GetTransform().Position();
    const Vector3 initialForward = freeCamera.Forward();
    controller.PointerDown(1, {100.0f, 100.0f});
    controller.PointerMove(1, {150.0f, 125.0f});
    assert(freeCamera.GetTransform().Position() == initialPosition);
    AdvanceCameraController(controller, freeCamera);
    assert(freeCamera.Forward() != initialForward);
    assert(freeCamera.GetTransform().Position() == initialPosition);

    controller.PointerDown(2, {250.0f, 125.0f});
    const Vector3 positionBeforeTwoFingerGesture = freeCamera.GetTransform().Position();
    const Vector3 forwardBeforeTwoFingerGesture = freeCamera.Forward();
    controller.PointerMove(2, {320.0f, 125.0f});
    AdvanceCameraController(controller, freeCamera);
    const Vector3 freeFlyTranslation = freeCamera.GetTransform().Position() - positionBeforeTwoFingerGesture;
    assert(freeFlyTranslation.Length() > 0.1f);
    assert(freeFlyTranslation.Dot(forwardBeforeTwoFingerGesture) > 0.1f);

    controller.SetNavigationMode(CameraNavigationMode::FirstPerson);
    assert(controller.NavigationMode() == CameraNavigationMode::FirstPerson);
    const float positionBeforeLook = freeCamera.GetTransform().Position().Length();
    controller.PointerDown(3, {200.0f, 150.0f});
    controller.PointerMove(3, {200.0f, 500.0f});
    AdvanceCameraController(controller, freeCamera);
    assert(std::abs(freeCamera.Forward().y) <= std::sin(1.50f) + 1.0e-4f);
    assert(NearlyEqual(freeCamera.GetTransform().Position().Length(), positionBeforeLook));

    const Vector3 positionBeforeOrbitReentry = freeCamera.GetTransform().Position();
    const float orbitDistanceBeforeReentry = freeCamera.OrbitDistance();
    const Vector3 targetBeforeReentry = positionBeforeOrbitReentry +
                                        freeCamera.Forward() * orbitDistanceBeforeReentry;
    controller.SetNavigationMode(CameraNavigationMode::Orbit, freeCamera);
    assert((freeCamera.GetTransform().Position() - positionBeforeOrbitReentry).Length() < 0.001f);
    assert(NearlyEqual(freeCamera.OrbitDistance(), orbitDistanceBeforeReentry));
    const Vector3 rebasedTargetInView = freeCamera.ViewMatrix().TransformPoint(targetBeforeReentry);
    assert(NearlyEqual(rebasedTargetInView.x, 0.0f, 0.001f));
    assert(NearlyEqual(rebasedTargetInView.y, 0.0f, 0.001f));
    assert(NearlyEqual(rebasedTargetInView.z, -orbitDistanceBeforeReentry, 0.001f));

    controller.Reset();
    controller.SetNavigationMode(CameraNavigationMode::Orbit);
    Camera orthographicCamera;
    orthographicCamera.SetProjection(ProjectionType::Orthographic);
    orthographicCamera.SetOrthographicHeight(10.0f);
    const float initialOrthoHeight = orthographicCamera.OrthographicHeight();
    const float initialOrthoDistance = orthographicCamera.OrbitDistance();
    controller.PointerDown(5, {100.0f, 100.0f});
    controller.PointerDown(6, {200.0f, 100.0f});
    controller.PointerMove(6, {260.0f, 100.0f});
    AdvanceCameraController(controller, orthographicCamera);
    assert(orthographicCamera.OrthographicHeight() < initialOrthoHeight);
    assert(NearlyEqual(orthographicCamera.OrbitDistance(), initialOrthoDistance));
}

}  // namespace

int main() {
    using namespace EnginePreview::EngineCore;

    TestPbrLightingAndResources();
    TestGeometry();
    TestPreviewOverlayLayout();
    TestCameraProjectionAndMultipleCameras();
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
    assert(NearlyEqual(child->GetMaterial().baseColor.x, 0.85f));
    assert(NearlyEqual(child->GetMaterial().opacity, 0.75f));
    auto sharedSceneMaterial = std::make_shared<Geometry::Material>(
        Geometry::Material({0.85f, 0.3f, 0.2f}, 0.75f));
    sharedSceneMaterial->metallic = 0.4f;
    sharedSceneMaterial->roughness = 0.62f;
    child->SetMaterial(sharedSceneMaterial);
    grandchild->SetMaterial(sharedSceneMaterial);
    assert(child->MeshResource() == grandchild->MeshResource());
    assert(child->GetMaterialResource() == grandchild->GetMaterialResource());
    assert(NearlyEqual(child->GetMaterial().baseColor.x, 0.85f));
    assert(NearlyEqual(child->GetMaterial().opacity, 0.75f));
    child->GetMaterial().roughness = 0.31f;
    assert(NearlyEqual(grandchild->GetMaterial().roughness, 0.31f));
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
