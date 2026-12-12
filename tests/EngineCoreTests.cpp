#include "Engine/Core/Engine.h"
#include "Engine/Core/Logger/Logger.h"
#include "Engine/Core/Math/Matrix4.h"
#include "Engine/Core/Math/Quaternion.h"
#include "Engine/Core/Math/Vector2.h"
#include "Engine/Core/Math/Vector3.h"
#include "Engine/Core/Transform/Transform.h"
#include "Engine/Geometry/Material.h"
#include "Engine/Geometry/Mesh.h"
#include "Engine/Geometry/PlanetSurface.h"
#include "Engine/Geometry/Terrain.h"
#include "Engine/Geometry/Texture2D.h"
#include "Engine/Lighting/Pbr.h"
#include "Engine/Lighting/SceneLighting.h"
#include "Engine/Geometry/PrimitiveGenerator.h"
#include "Engine/Scene/Camera.h"
#include "Engine/Scene/CameraTouchController.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Vehicle/Vehicle.h"
#include "Engine/Vehicle/VehicleFollowCamera.h"
#include "Engine/Vehicle/VehicleTouchController.h"
#include "Core/Log.h"
#include "Graphics/ControlPanel.h"
#include "Graphics/ShadowFrustum.h"
#include "Graphics/Vulkan/OverlayLayout.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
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

void TestPlanetGeometryAndCoordinates() {
    using namespace EnginePreview::EngineCore;
    using Geometry::PlanetSurfaceGenerator;

    const Math::Vector3 equator = PlanetSurfaceGenerator::DirectionFromLatitudeLongitude(0.0f, 0.0f);
    const Math::Vector3 east = PlanetSurfaceGenerator::DirectionFromLatitudeLongitude(0.0f, 90.0f);
    const Math::Vector3 northPole = PlanetSurfaceGenerator::DirectionFromLatitudeLongitude(90.0f, 0.0f);
    assert(NearlyEqual(equator.x, 1.0f) && NearlyEqual(equator.y, 0.0f));
    assert(NearlyEqual(east.z, 1.0f) && NearlyEqual(east.x, 0.0f));
    assert(NearlyEqual(northPole.y, 1.0f));

    const auto direction = PlanetSurfaceGenerator::DirectionFromLatitudeLongitude(37.7749f, -122.4194f);
    const auto coordinates = PlanetSurfaceGenerator::LatitudeLongitudeFromDirection(direction);
    assert(NearlyEqual(coordinates.latitudeDegrees, 37.7749f, 0.001f));
    assert(NearlyEqual(coordinates.longitudeDegrees, -122.4194f, 0.001f));
    const auto zeroDirectionCoordinates = PlanetSurfaceGenerator::LatitudeLongitudeFromDirection({});
    assert(NearlyEqual(zeroDirectionCoordinates.latitudeDegrees, 0.0f));
    assert(NearlyEqual(zeroDirectionCoordinates.longitudeDegrees, 0.0f));

    const Geometry::MeshPtr sphere = PlanetSurfaceGenerator::GenerateSphere(2.5f, 32u, 16u);
    assert(sphere->Vertices().size() == 33u * 17u);
    assert(sphere->Indices().size() == 32u * 16u * 6u);
    ValidateGeneratedMesh(sphere);
    for (const Geometry::Vertex& vertex : sphere->Vertices()) {
        assert(NearlyEqual(vertex.position.Length(), 2.5f, 0.001f));
        assert(NearlyEqual(vertex.normal.Length(), 1.0f, 0.001f));
        assert(vertex.normal.Dot(vertex.position) > 0.0f);
        assert(vertex.uv.x >= 0.0f && vertex.uv.x <= 1.0f);
        assert(vertex.uv.y >= 0.0f && vertex.uv.y <= 1.0f);
    }

    const Geometry::TexturePtr earthTexture =
        PlanetSurfaceGenerator::CreateProceduralEarthTexture(128u, 64u, 77u);
    const Geometry::TexturePtr sameEarthTexture =
        PlanetSurfaceGenerator::CreateProceduralEarthTexture(128u, 64u, 77u);
    assert(earthTexture->Width() == 128u && earthTexture->Height() == 64u);
    assert(earthTexture->ColorSpace() == Geometry::TextureColorSpace::SRGB);
    assert(earthTexture->Pixels() == sameEarthTexture->Pixels());
    bool hasDeepBlueOcean = false;
    bool hasGreenLand = false;
    const auto& pixels = earthTexture->Pixels();
    for (std::size_t offset = 0; offset < pixels.size(); offset += 4u) {
        hasDeepBlueOcean = hasDeepBlueOcean || pixels[offset + 2u] > pixels[offset] + 30u;
        hasGreenLand = hasGreenLand ||
            (pixels[offset + 1u] > pixels[offset] + 20u &&
             pixels[offset + 1u] > pixels[offset + 2u] + 10u);
    }
    assert(hasDeepBlueOcean && hasGreenLand);
    for (std::uint32_t y = 0; y < earthTexture->Height(); ++y) {
        const std::size_t first = static_cast<std::size_t>(y) * earthTexture->Width() * 4u;
        const std::size_t last = first + (earthTexture->Width() - 1u) * 4u;
        assert(pixels[first] == pixels[last]);
        assert(pixels[first + 1u] == pixels[last + 1u]);
        assert(pixels[first + 2u] == pixels[last + 2u]);
    }
}

void TestTerrainHeightmapsAndLod() {
    using namespace EnginePreview::EngineCore::Geometry;
    using EnginePreview::EngineCore::Math::Vector3;

    const TerrainHeightmap heightmap = TerrainHeightmap::GenerateProcedural(64u, 64u, 123u);
    assert(heightmap.Width() == 64u && heightmap.Height() == 64u);
    assert(NearlyEqual(heightmap.Sample(0.0f, 0.0f), heightmap.Values().front()));
    assert(NearlyEqual(heightmap.Sample(1.0f, 1.0f), heightmap.Values().back()));
    const auto [minimum, maximum] = std::minmax_element(heightmap.Values().begin(),
                                                        heightmap.Values().end());
    assert(*minimum < 0.30f && *maximum > 0.70f);

    TerrainTileConfig config{};
    config.width = 6.0f;
    config.depth = 4.0f;
    config.elevationScale = 2.3f;
    config.elevationOffset = -0.15f;
    config.textureRepeat = 5.0f;
    config.cellsPerEdge = 20u;
    config.tileX = 1u;
    config.tileZ = 2u;
    config.tilesAcross = 4u;
    config.tilesDeep = 4u;
    const MeshPtr tile = TerrainMeshGenerator::GenerateTile(heightmap, config);
    assert(tile->Vertices().size() == 21u * 21u);
    assert(tile->Indices().size() == 20u * 20u * 6u);
    assert(NearlyEqual(tile->Bounds().minimum.x, -3.0f));
    assert(NearlyEqual(tile->Bounds().maximum.x, 3.0f));
    assert(NearlyEqual(tile->Bounds().minimum.z, -2.0f));
    assert(NearlyEqual(tile->Bounds().maximum.z, 2.0f));
    assert(tile->Bounds().maximum.y - tile->Bounds().minimum.y > 0.5f);
    TerrainTileConfig rightNeighborConfig = config;
    rightNeighborConfig.tileX += 1u;
    const MeshPtr rightNeighbor = TerrainMeshGenerator::GenerateTile(heightmap, rightNeighborConfig);
    TerrainTileConfig lowerNeighborConfig = config;
    lowerNeighborConfig.tileZ += 1u;
    const MeshPtr lowerNeighbor = TerrainMeshGenerator::GenerateTile(heightmap, lowerNeighborConfig);
    constexpr std::uint32_t seamRow = 10u;
    const std::size_t rowOffset = static_cast<std::size_t>(seamRow) * (config.cellsPerEdge + 1u);
    const Vector3 rightSeamA = tile->Vertices()[rowOffset + config.cellsPerEdge].normal;
    const Vector3 rightSeamB = rightNeighbor->Vertices()[rowOffset].normal;
    const Vector3 lowerSeamA = tile->Vertices()[
        static_cast<std::size_t>(config.cellsPerEdge) * (config.cellsPerEdge + 1u) + seamRow].normal;
    const Vector3 lowerSeamB = lowerNeighbor->Vertices()[seamRow].normal;
    assert((rightSeamA - rightSeamB).Length() < 0.001f);
    assert((lowerSeamA - lowerSeamB).Length() < 0.001f);
    for (std::size_t index = 0; index < tile->Indices().size(); index += 3u) {
        const Vertex& first = tile->Vertices()[tile->Indices()[index]];
        const Vertex& second = tile->Vertices()[tile->Indices()[index + 1u]];
        const Vertex& third = tile->Vertices()[tile->Indices()[index + 2u]];
        const Vector3 faceNormal = (second.position - first.position).Cross(
            third.position - first.position);
        assert(faceNormal.Dot(first.normal + second.normal + third.normal) > 0.0f);
    }
    bool hasSlopedNormal = false;
    for (const Vertex& vertex : tile->Vertices()) {
        assert(NearlyEqual(vertex.normal.Length(), 1.0f, 0.001f));
        assert(vertex.normal.y > 0.0f);
        assert(vertex.uv.x >= 0.0f && vertex.uv.x <= 5.0f);
        assert(vertex.uv.y >= 0.0f && vertex.uv.y <= 5.0f);
        hasSlopedNormal = hasSlopedNormal || vertex.normal.y < 0.99f;
    }
    assert(hasSlopedNormal);

    const auto lods = TerrainMeshGenerator::GenerateLodMeshes(heightmap, config, {48u, 24u, 12u});
    assert(lods[0]->Vertices().size() == 49u * 49u);
    assert(lods[1]->Vertices().size() == 25u * 25u);
    assert(lods[2]->Vertices().size() == 13u * 13u);
    assert(lods[0]->Indices().size() > lods[1]->Indices().size());
    assert(lods[1]->Indices().size() > lods[2]->Indices().size());
    constexpr std::array<float, 2> thresholds{10.0f, 18.0f};
    assert(TerrainMeshGenerator::SelectLodLevel(0.0f, thresholds) == 0u);
    assert(TerrainMeshGenerator::SelectLodLevel(9.99f, thresholds) == 0u);
    assert(TerrainMeshGenerator::SelectLodLevel(10.0f, thresholds) == 1u);
    assert(TerrainMeshGenerator::SelectLodLevel(17.99f, thresholds) == 1u);
    assert(TerrainMeshGenerator::SelectLodLevel(18.0f, thresholds) == 2u);
    assert(TerrainMeshGenerator::SelectLodLevel(
        std::numeric_limits<float>::infinity(), thresholds) == 2u);

    const TexturePtr terrainTexture = TerrainMeshGenerator::CreateProceduralTerrainTexture(32u, 32u);
    assert(terrainTexture->Width() == 32u && terrainTexture->Height() == 32u);
    assert(terrainTexture->ColorSpace() == TextureColorSpace::SRGB);
    const auto& terrainPixels = terrainTexture->Pixels();
    for (std::uint32_t y = 0; y < terrainTexture->Height(); ++y) {
        const std::size_t first = static_cast<std::size_t>(y) * terrainTexture->Width() * 4u;
        const std::size_t last = first + (terrainTexture->Width() - 1u) * 4u;
        for (std::size_t channel = 0; channel < 3u; ++channel) {
            assert(terrainPixels[first + channel] == terrainPixels[last + channel]);
        }
    }
    for (std::uint32_t x = 0; x < terrainTexture->Width(); ++x) {
        const std::size_t first = static_cast<std::size_t>(x) * 4u;
        const std::size_t last = (static_cast<std::size_t>(terrainTexture->Height() - 1u) *
                                  terrainTexture->Width() + x) * 4u;
        for (std::size_t channel = 0; channel < 3u; ++channel) {
            assert(terrainPixels[first + channel] == terrainPixels[last + channel]);
        }
    }
}

void TestPreviewOverlayLayout() {
    using EnginePreview::Graphics::Vulkan::CalculatePreviewOverlayLayout;
    using EnginePreview::Graphics::Vulkan::kCameraControlRows;
    using EnginePreview::Graphics::Vulkan::kMaterialControlRows;
    using EnginePreview::Graphics::Vulkan::kOverlayMaximumLines;
    using EnginePreview::Graphics::Vulkan::kOverlayTextMargin;

    using EnginePreview::Graphics::Vulkan::kOverlaySafeInsetStep;

    const auto compact = CalculatePreviewOverlayLayout(320u, 240u);
    assert(compact.scale == 1u);
    assert(compact.controlWidth == 52u);
    // Safe-area insets keep the stack clear of the status bar and the gesture
    // bar, so everything must fit above the window height.
    assert(compact.topInset == kOverlayTextMargin + kOverlaySafeInsetStep * compact.scale);
    assert(compact.bottomInset == compact.topInset);
    assert(compact.cameraPanelY + compact.cameraPanelHeight + 6u <= compact.materialPanelY);
    assert(compact.materialPanelY + compact.materialPanelHeight + compact.bottomInset <= 240u);
    assert(compact.cameraPanelY > kOverlayTextMargin + kOverlayMaximumLines * 6u * compact.scale);
    assert(compact.cameraPanelHeight == kCameraControlRows * 6u * compact.scale);
    assert(compact.materialPanelHeight == kMaterialControlRows * 6u * compact.scale);
    assert(compact.vehicleControlWidth > 0u);
    // Vehicle pads sit in the right half of the safe area, clear of the panel
    // column on the left and never off-screen.
    assert(compact.vehicleSteeringLabelX > 320u / 2u);
    assert(compact.vehicleSteeringLabelX + compact.vehicleControlWidth <= 320u);
    assert(compact.vehicleSteeringLabelY >= compact.topInset);
    assert(compact.vehiclePedalLabelY > compact.vehicleSteeringLabelY);
    assert(compact.vehiclePedalLabelY + compact.vehicleControlWidth <= 240u - compact.bottomInset);

    const auto highDensity = CalculatePreviewOverlayLayout(1080u, 1920u);
    assert(highDensity.scale == 3u);
    assert(highDensity.controlWidth == 156u);
    assert(highDensity.cameraPanelY + highDensity.cameraPanelHeight < highDensity.materialPanelY);
    assert(highDensity.materialPanelY + highDensity.materialPanelHeight +
               highDensity.bottomInset <= 1920u);
    assert(highDensity.vehicleControlScale > compact.vehicleControlScale);
    assert(highDensity.vehiclePedalLabelX == highDensity.vehicleSteeringLabelX);
    assert(highDensity.vehicleSteeringLabelX + highDensity.vehicleControlWidth <= 1080u);
    assert(highDensity.vehiclePedalLabelY + highDensity.vehicleControlWidth <=
           1920u - highDensity.bottomInset);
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

void TestVehicleSubsystem() {
    using namespace EnginePreview::EngineCore;
    using namespace EnginePreview::EngineCore::VehicleSystem;
    using EnginePreview::EngineCore::Math::Quaternion;
    using EnginePreview::EngineCore::Math::Vector3;

    Scene::SceneGraph graph;
    Vehicle vehicle;
    VehicleConfig config{};
    config.spawnPosition = {1.25f, 0.0f, 4.0f};
    const VehicleModel lowPoly = VehicleModel::ProceduralLowPoly();
    const VehicleModel highDetail = VehicleModel::ProceduralHighDetail();
    assert(lowPoly.IsValid() && highDetail.IsValid());
    assert(lowPoly.wheelMesh->Vertices().size() < highDetail.wheelMesh->Vertices().size());
    assert(vehicle.Initialize(graph, config, lowPoly, "Test Vehicle"));
    assert(vehicle.Lifecycle() == VehicleLifecycle::Running);
    assert(vehicle.DriveMode() == VehicleDriveMode::Wheeled);
    assert(vehicle.Chassis().massKilograms == config.tuning.massKilograms);
    assert(graph.ObjectCount() == 37u);
    graph.UpdateWorldTransforms();

    Scene::SceneObject* root = graph.FindObject(vehicle.RootObjectId());
    Scene::SceneObject* chassis = graph.FindObject(vehicle.ChassisObjectId());
    assert(root != nullptr && chassis != nullptr && chassis->Parent() == root);
    assert(chassis->MeshResource() == lowPoly.chassisMesh);
    assert(vehicle.SetModel(highDetail));
    assert(chassis->MeshResource() == highDetail.chassisMesh);
    assert(graph.FindObject(vehicle.Wheels()[0].objectId)->MeshResource() == highDetail.wheelMesh);
    assert(vehicle.SetModel(lowPoly));
    assert(!vehicle.SetTuning(VehicleTuning{0.0f}));

    assert(vehicle.SetInput({1.0f, 0.0f, 0.0f}));
    for (int frame = 0; frame < 36; ++frame) {
        vehicle.Update(1.0 / 60.0);
    }
    graph.UpdateWorldTransforms();
    assert(vehicle.SpeedMetersPerSecond() > 3.0f);
    assert(root->GetTransform().Position().z < config.spawnPosition.z);
    assert(std::abs(vehicle.Wheels()[0].rotationRadians) > 0.1f);

    const Quaternion straightRotation = root->GetTransform().Rotation();
    assert(vehicle.SetInput({0.65f, 1.0f, 0.0f}));
    for (int frame = 0; frame < 36; ++frame) {
        vehicle.Update(1.0 / 60.0);
    }
    graph.UpdateWorldTransforms();
    const Vector3 turnedForward = root->GetTransform().Rotation().Rotate({0.0f, 0.0f, -1.0f});
    const Vector3 straightForward = straightRotation.Rotate({0.0f, 0.0f, -1.0f});
    assert((turnedForward - straightForward).Length() > 0.1f);
    assert(std::abs(root->GetTransform().Position().x - config.spawnPosition.x) > 0.05f);
    assert(std::abs(vehicle.Wheels()[0].rotationRadians) > 0.5f);

    const float speedBeforeBrake = std::abs(vehicle.SpeedMetersPerSecond());
    assert(vehicle.SetInput({0.0f, 0.0f, 1.0f}));
    for (int frame = 0; frame < 12; ++frame) {
        vehicle.Update(1.0 / 60.0);
    }
    assert(std::abs(vehicle.SpeedMetersPerSecond()) < speedBeforeBrake);
    const float speedBeforeCoast = std::abs(vehicle.SpeedMetersPerSecond());
    assert(vehicle.SetInput({}));
    for (int frame = 0; frame < 120; ++frame) {
        vehicle.Update(1.0 / 60.0);
    }
    assert(std::abs(vehicle.SpeedMetersPerSecond()) < speedBeforeCoast);
    assert(std::isfinite(vehicle.SpeedKilometersPerHour()));

    vehicle.Reset();
    graph.UpdateWorldTransforms();
    assert(vehicle.Lifecycle() == VehicleLifecycle::Stopped);
    assert(NearlyEqual(vehicle.SpeedMetersPerSecond(), 0.0f));
    assert(NearlyEqual(root->GetTransform().Position().x, config.spawnPosition.x));
    assert(NearlyEqual(root->GetTransform().Position().z, config.spawnPosition.z));
    assert(NearlyEqual(vehicle.Wheels()[0].rotationRadians, 0.0f));
    assert(NearlyEqual(vehicle.Tracks()[0].phase, 0.0f));
    assert(!vehicle.SetInput({1.0f, 0.0f, 0.0f}));

    vehicle.Start();
    assert(vehicle.SetDriveMode(VehicleDriveMode::Tracked));
    assert(!graph.FindObject(vehicle.Wheels()[0].objectId)->IsActive());
    assert(graph.FindObject(vehicle.Tracks()[0].objectId)->IsActive());
    const Scene::SceneObject* const trackRail =
        graph.FindObject(vehicle.Tracks()[0].railObjectId);
    assert(trackRail != nullptr);
    assert(trackRail->Parent() == graph.FindObject(vehicle.Tracks()[0].objectId));
    assert(NearlyEqual(trackRail->GetTransform().Scale().y, 0.40f));
    const Scene::SceneObject* const trackGroup = graph.FindObject(vehicle.Tracks()[0].objectId);
    assert(NearlyEqual(trackGroup->GetTransform().Scale().x, 1.0f));
    assert(NearlyEqual(trackGroup->GetTransform().Scale().y, 1.0f));
    assert(NearlyEqual(trackGroup->GetTransform().Scale().z, 1.0f));
    assert(vehicle.SetInput({1.0f, 0.8f, 0.0f}));
    const Vector3 initialTreadPosition = graph.FindObject(
        vehicle.Tracks()[0].treadObjectIds[0])->GetTransform().Position();
    for (int frame = 0; frame < 60; ++frame) {
        vehicle.Update(1.0 / 60.0);
    }
    graph.UpdateWorldTransforms();
    assert(vehicle.SpeedMetersPerSecond() > 0.0f);
    assert(std::abs(vehicle.Tracks()[0].rotationRadians) > 0.1f);
    assert(std::abs(vehicle.Tracks()[0].phase) > 1.0e-4f);
    assert(std::abs(vehicle.Tracks()[1].phase) > 1.0e-4f);
    const Vector3 advancedTreadPosition = graph.FindObject(
        vehicle.Tracks()[0].treadObjectIds[0])->GetTransform().Position();
    assert((advancedTreadPosition - initialTreadPosition).Length() > 0.05f);
    assert(!vehicle.SetDriveMode(static_cast<VehicleDriveMode>(99)));

    const Vector3 stoppedPosition = root->GetTransform().Position();
    vehicle.Stop();
    assert(vehicle.Lifecycle() == VehicleLifecycle::Stopped);
    vehicle.Update(0.5);
    assert((root->GetTransform().Position() - stoppedPosition).Length() < 1.0e-5f);
    vehicle.Reset();
    assert(NearlyEqual(root->GetTransform().Position().z, config.spawnPosition.z));
    vehicle.Destroy();
    assert(vehicle.Lifecycle() == VehicleLifecycle::Destroyed);
    assert(graph.ObjectCount() == 0u);

    Scene::SceneGraph lightGraph;
    Scene::SceneGraph heavyGraph;
    Vehicle lightVehicle;
    Vehicle heavyVehicle;
    VehicleConfig lightConfig{};
    VehicleConfig heavyConfig{};
    lightConfig.tuning.massKilograms = 600.0f;
    heavyConfig.tuning.massKilograms = 2400.0f;
    lightConfig.tuning.engineForceNewtons = 4800.0f;
    heavyConfig.tuning.engineForceNewtons = 4800.0f;
    lightConfig.tuning.rollingResistanceNewtons = 0.0f;
    heavyConfig.tuning.rollingResistanceNewtons = 0.0f;
    lightConfig.tuning.aerodynamicDrag = 0.0f;
    heavyConfig.tuning.aerodynamicDrag = 0.0f;
    assert(lightVehicle.Initialize(lightGraph, lightConfig, lowPoly, "Light Vehicle"));
    assert(heavyVehicle.Initialize(heavyGraph, heavyConfig, lowPoly, "Heavy Vehicle"));
    assert(lightVehicle.SetInput({1.0f, 0.0f, 0.0f}));
    assert(heavyVehicle.SetInput({1.0f, 0.0f, 0.0f}));
    for (int frame = 0; frame < 15; ++frame) {
        lightVehicle.Update(1.0 / 60.0);
        heavyVehicle.Update(1.0 / 60.0);
    }
    assert(lightVehicle.SpeedMetersPerSecond() > heavyVehicle.SpeedMetersPerSecond() * 3.5f);

    VehicleTouchController touchControls;
    touchControls.SetViewport(400.0f, 800.0f);
    const VehicleTouchLayout touchLayout = touchControls.Layout();
    const float steeringX = touchLayout.steering.left +
                            (touchLayout.steering.right - touchLayout.steering.left) * 0.25f;
    const float steeringY = (touchLayout.steering.top + touchLayout.steering.bottom) * 0.5f;
    const float brakeX = (touchLayout.brake.left + touchLayout.brake.right) * 0.5f;
    const float brakeY = (touchLayout.brake.top + touchLayout.brake.bottom) * 0.5f;
    const float throttleX = (touchLayout.throttle.left + touchLayout.throttle.right) * 0.5f;
    const float throttleY = (touchLayout.throttle.top + touchLayout.throttle.bottom) * 0.5f;
    assert(touchControls.PointerDown(10, steeringX, steeringY));
    assert(touchControls.PointerDown(11, brakeX, brakeY));
    assert(touchControls.PointerDown(12, throttleX, throttleY));
    VehicleInput touchInput = touchControls.Input();
    assert(NearlyEqual(touchInput.steering, -0.5f));
    assert(NearlyEqual(touchInput.brake, 1.0f));
    assert(NearlyEqual(touchInput.throttle, 1.0f));
    assert(touchControls.PointerMove(10, touchLayout.steering.right - 0.01f, steeringY));
    assert(touchControls.Input().steering > 0.99f);
    assert(touchControls.PointerMove(12, touchLayout.steering.left, steeringY));
    assert(NearlyEqual(touchControls.Input().throttle, 0.0f));
    assert(touchControls.PointerUp(11));
    assert(NearlyEqual(touchControls.Input().brake, 0.0f));
    assert(touchControls.IsActive() && touchControls.IsPointerActive(10));
    touchControls.Reset();
    assert(!touchControls.IsActive());
    assert(!touchControls.PointerDown(-1, 0.0f, 0.0f));

    Scene::SceneGraph followGraph;
    Vehicle followVehicle;
    assert(followVehicle.Initialize(followGraph, {}, lowPoly, "Follow Vehicle"));
    Scene::Camera followCamera;
    followCamera.SetOrbitDistance(8.0f);
    followGraph.UpdateWorldTransforms();
    VehicleFollowCamera follow;
    follow.SetEnabled(true, followCamera, followVehicle);
    assert(follow.IsEnabled());
    assert(NearlyEqual(followCamera.OrbitTarget().y, 0.94f));
    const float startingCameraDistance = followCamera.OrbitDistance();
    assert(followVehicle.SetInput({1.0f, 0.0f, 0.0f}));
    for (int frame = 0; frame < 60; ++frame) {
        followVehicle.Update(1.0 / 60.0);
    }
    followGraph.UpdateWorldTransforms();
    follow.Update(followCamera, followVehicle, 0.5);
    assert(followCamera.OrbitTarget().z < 0.0f);
    Scene::CameraTouchController cameraTouch;
    cameraTouch.SetNavigationMode(Scene::CameraNavigationMode::Orbit);
    cameraTouch.RequestZoomStep(1.0f);
    for (int frame = 0; frame < 60; ++frame) {
        cameraTouch.Update(followCamera, 1.0 / 60.0);
        follow.Update(followCamera, followVehicle, 1.0 / 60.0);
    }
    assert(followCamera.OrbitDistance() < startingCameraDistance);
    follow.SetEnabled(false, followCamera, followVehicle);
    const Vector3 frozenTarget = followCamera.OrbitTarget();
    followVehicle.Update(1.0 / 30.0);
    followGraph.UpdateWorldTransforms();
    follow.Update(followCamera, followVehicle, 1.0 / 30.0);
    assert((followCamera.OrbitTarget() - frozenTarget).Length() < 1.0e-5f);
}

}  // namespace

void TestControlPanelLayoutAndHitTesting() {
    using namespace EnginePreview::Graphics;
    using EnginePreview::Graphics::Vulkan::CalculatePreviewOverlayLayout;

    const auto layout = CalculatePreviewOverlayLayout(1080u, 1920u);

    // Every label must fit the 13-column panel and every polarity pair must be
    // split by the same glyph pair, otherwise the touch halves drift apart.
    for (std::uint32_t row = 0; row < CameraPanelRowCount(); ++row) {
        const std::string_view label = CameraPanelLabel(row);
        assert(!label.empty());
        assert(label.size() <= kControlPanelColumns);
        std::uint32_t decrease = 0;
        std::uint32_t increase = 0;
        if (RowPolarityColumns(label, decrease, increase)) {
            assert(decrease < increase);
            assert(increase < label.size());
            const float split = RowSplitOffsetPixels(label, layout.scale);
            assert(split > 0.0f);
            assert(split < static_cast<float>(layout.controlWidth));
        }
    }

    for (const ControlPanelScene scene : {ControlPanelScene::Material,
                                          ControlPanelScene::Earth,
                                          ControlPanelScene::Terrain,
                                          ControlPanelScene::Vehicle}) {
        for (std::uint32_t row = 0; row < ScenePanelRowCount(scene); ++row) {
            for (const VehiclePanelState vehicle : {VehiclePanelState{true, true},
                                                    VehiclePanelState{false, false}}) {
                const std::string_view label = ScenePanelLabel(scene, row, vehicle);
                assert(!label.empty());
                assert(label.size() <= kControlPanelColumns);
            }
        }
    }

    // A state toggle must not change the row text width, which would move the
    // decrease/increase split under the user's finger.
    for (std::uint32_t row = 0; row < ScenePanelRowCount(ControlPanelScene::Vehicle); ++row) {
        const std::string_view running = ScenePanelLabel(
            ControlPanelScene::Vehicle, row, VehiclePanelState{true, true});
        const std::string_view stopped = ScenePanelLabel(
            ControlPanelScene::Vehicle, row, VehiclePanelState{false, false});
        assert(running.size() == stopped.size());
    }

    // Both state spellings must be reachable, i.e. the toggles are not frozen.
    bool sawStop = false;
    bool sawGo = false;
    bool sawFollow = false;
    bool sawFrame = false;
    for (std::uint32_t row = 0; row < ScenePanelRowCount(ControlPanelScene::Vehicle); ++row) {
        const std::string_view running = ScenePanelLabel(
            ControlPanelScene::Vehicle, row, VehiclePanelState{true, true});
        const std::string_view stopped = ScenePanelLabel(
            ControlPanelScene::Vehicle, row, VehiclePanelState{false, false});
        sawStop = sawStop || running.find("STOP") != std::string_view::npos;
        sawGo = sawGo || stopped.find("GO") != std::string_view::npos;
        sawFollow = sawFollow || running.find("FOLLOW") != std::string_view::npos;
        sawFrame = sawFrame || stopped.find("FRAME") != std::string_view::npos;
    }
    assert(sawStop && sawGo && sawFollow && sawFrame);

    // Row counts must match what the renderer reserves in the layout.
    assert(CameraPanelRowCount() == EnginePreview::Graphics::Vulkan::kCameraControlRows);
    assert(ControlPanelRowCount(ControlPanelKind::Camera, ControlPanelScene::Vehicle) ==
           EnginePreview::Graphics::Vulkan::kCameraControlRows);
    assert(ControlPanelRowCount(ControlPanelKind::Material, ControlPanelScene::Vehicle) ==
           EnginePreview::Graphics::Vulkan::kMaterialControlRows);

    // Geometry facts of the stacked panels at scale 3.
    const float panelRight = static_cast<float>(layout.controlWidth);
    const float insideX = panelRight - 6.0f;
    const float cameraY = static_cast<float>(layout.cameraPanelY) +
                          static_cast<float>(layout.cameraPanelHeight) * 0.5f;
    const float materialY = static_cast<float>(layout.materialPanelY) +
                            static_cast<float>(layout.materialPanelHeight) * 0.5f;

    const auto cameraHit = HitControlPanel(layout, ControlPanelScene::Material,
                                           VehiclePanelState{}, insideX, cameraY);
    assert(cameraHit.panel == ControlPanelKind::Camera);

    const auto materialHit = HitControlPanel(layout, ControlPanelScene::Material,
                                             VehiclePanelState{}, insideX, materialY);
    assert(materialHit.panel == ControlPanelKind::Material);

    // Outside the panel column there is no control: the rest of the screen
    // belongs to the camera/vehicle gestures.
    assert(!HitControlPanel(layout, ControlPanelScene::Material, VehiclePanelState{},
                            panelRight + 40.0f, cameraY).IsValid());
    assert(!HitControlPanel(layout, ControlPanelScene::Material, VehiclePanelState{},
                            4.0f, cameraY).IsValid());

    // Nothing above the HUD safe area is tappable, otherwise the status bar
    // swallows (or the player accidentally triggers) a panel row.
    assert(!HitControlPanel(layout, ControlPanelScene::Material, VehiclePanelState{},
                            insideX, static_cast<float>(layout.topInset) - 1.0f).IsValid());
    // Nothing below the material panel is tappable either.
    assert(!HitControlPanel(layout, ControlPanelScene::Material, VehiclePanelState{},
                            insideX,
                            static_cast<float>(layout.materialPanelY +
                                               layout.materialPanelHeight) + 2.0f).IsValid());

    // Left/right halves must both be reachable for a polarity row.
    const float firstRowY = static_cast<float>(layout.cameraPanelY) + 2.0f;
    const std::string_view firstLabel = CameraPanelLabel(0);
    std::uint32_t decrease = 0;
    std::uint32_t increase = 0;
    assert(RowPolarityColumns(firstLabel, decrease, increase));
    const float split = static_cast<float>(layout.cameraPanelY) +
                        RowSplitOffsetPixels(firstLabel, layout.scale);
    assert(split > firstRowY);
    const float rowCenterY = static_cast<float>(layout.cameraPanelY) +
                             static_cast<float>(layout.cameraPanelHeight) *
                                 (0.5f / static_cast<float>(CameraPanelRowCount()));
    const auto leftHalf = HitControlPanel(layout, ControlPanelScene::Material,
                                          VehiclePanelState{}, insideX * 0.25f, rowCenterY);
    const auto rightHalf = HitControlPanel(layout, ControlPanelScene::Material,
                                           VehiclePanelState{}, insideX, rowCenterY);
    assert(leftHalf.IsValid() && rightHalf.IsValid());
    assert(!leftHalf.rightHalf);
    assert(rightHalf.rightHalf);
}

void TestShadowFrustumCoverage() {
    using namespace EnginePreview::Graphics;
    using EnginePreview::EngineCore::Math::Vector3;
    using EnginePreview::EngineCore::Geometry::BoundingBox;

    BoundingBox bounds{};
    bounds.minimum = {-24.0f, 0.0f, -60.0f};
    bounds.maximum = {24.0f, 2.0f, 60.0f};
    bounds.valid = true;

    for (const Vector3 light : {Vector3{0.32f, -1.0f, -0.42f},
                                Vector3{0.0f, -1.0f, 0.0f},
                                Vector3{-0.7f, -0.5f, 0.9f}}) {
        const ShadowFrustum frustum = ComputeShadowFrustum(light, bounds, 1024u);
        assert(frustum.valid);
        assert(frustum.farPlane > frustum.nearPlane);
        assert(frustum.eyeDistance > 0.0f);
        assert(frustum.farPlane > frustum.eyeDistance);
        assert(frustum.halfExtentX > 0.0f && frustum.halfExtentY > 0.0f);

        const auto viewProjection = ShadowViewProjection(light, frustum, 1024u);
        // Every corner of the world bounds must land inside the clip cube,
        // otherwise geometry is silently unshadowed.
        for (int corner = 0; corner < 8; ++corner) {
            const Vector3 point{
                (corner & 1) ? bounds.maximum.x : bounds.minimum.x,
                (corner & 2) ? bounds.maximum.y : bounds.minimum.y,
                (corner & 4) ? bounds.maximum.z : bounds.minimum.z};
            const auto projected = viewProjection.TransformPoint(point);
            assert(projected.x >= -1.0001f && projected.x <= 1.0001f);
            assert(projected.y >= -1.0001f && projected.y <= 1.0001f);
            assert(projected.z >= -0.0001f && projected.z <= 1.0001f);
        }
    }

    // Degenerate scenes still produce a usable frustum instead of NaNs.
    BoundingBox empty{};
    empty.minimum = {0.0f, 0.0f, 0.0f};
    empty.maximum = {0.0f, 0.0f, 0.0f};
    empty.valid = true;
    const ShadowFrustum fallback = ComputeShadowFrustum({0.0f, -1.0f, 0.0f}, empty, 1024u);
    assert(fallback.valid);
    assert(fallback.halfExtentX >= kShadowFrustumMinimumHalfExtent);
    assert(fallback.halfExtentY >= kShadowFrustumMinimumHalfExtent);
}

int main() {
    using namespace EnginePreview::EngineCore;

    TestPbrLightingAndResources();
    TestGeometry();
    TestPlanetGeometryAndCoordinates();
    TestTerrainHeightmapsAndLod();
    TestPreviewOverlayLayout();
    TestControlPanelLayoutAndHitTesting();
    TestShadowFrustumCoverage();
    TestCameraProjectionAndMultipleCameras();
    TestTouchCameraController();
    TestVehicleSubsystem();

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
