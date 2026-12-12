#include "Engine/Core/Engine.h"
#include "Engine/Core/Logger/Logger.h"
#include "Engine/Application/AppModel.h"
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
#include "samples/frontline_command/TacticsGame.h"
#include "samples/frontline_command/android/WarGame.h"
#include "Engine/Scene/Camera.h"
#include "Engine/Scene/CameraTouchController.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Vehicle/Vehicle.h"
#include "Engine/Vehicle/VehicleFollowCamera.h"
#include "Engine/Vehicle/VehicleTouchController.h"
#include "Engine/VFX/ParticleSystem.h"
#include "Engine/VFX/ParticleTexture.h"
#include "Engine/VFX/VfxManager.h"
#include "Core/Log.h"
#include "Engine/Render/Vulkan/OverlayLayout.h"
#include "Platform/Android/native/AndroidDiagnostics.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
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

    const auto compact = CalculatePreviewOverlayLayout(320u, 240u);
    assert(compact.scale == 1u);
    assert(compact.controlWidth == 52u);
    assert(compact.cameraPanelY + compact.cameraPanelHeight + 6u <= compact.materialPanelY);
    assert(compact.materialPanelY + compact.materialPanelHeight + kOverlayTextMargin <= 240u);
    assert(compact.cameraPanelY > kOverlayTextMargin + kOverlayMaximumLines * 6u * compact.scale);
    assert(compact.cameraPanelHeight == kCameraControlRows * 6u * compact.scale);
    assert(compact.materialPanelHeight == kMaterialControlRows * 6u * compact.scale);
    assert(compact.vehicleControlWidth > 0u);
    assert(compact.vehicleSteeringLabelX == 176u);
    assert(compact.vehiclePedalLabelY > compact.vehicleSteeringLabelY);

    const auto highDensity = CalculatePreviewOverlayLayout(1080u, 1920u);
    assert(highDensity.scale == 3u);
    assert(highDensity.controlWidth == 156u);
    assert(highDensity.cameraPanelY + highDensity.cameraPanelHeight < highDensity.materialPanelY);
    assert(highDensity.materialPanelY + highDensity.materialPanelHeight +
               kOverlayTextMargin <= 1920u);
    assert(highDensity.vehicleControlScale > compact.vehicleControlScale);
    assert(highDensity.vehiclePedalLabelX == highDensity.vehicleSteeringLabelX);

    const auto gameCompact = EnginePreview::Graphics::Vulkan::CalculateGameActionLayout(
        800u, 360u);
    assert(gameCompact.scale == 2u);
    assert(gameCompact.rowHeight >= 36u);
    assert(gameCompact.y + gameCompact.height + kOverlayTextMargin <= 360u);
    const auto gameLarge = EnginePreview::Graphics::Vulkan::CalculateGameActionLayout(
        1080u, 1920u);
    assert(gameLarge.scale == 3u);
    assert(gameLarge.rowHeight > gameCompact.rowHeight);
    assert(gameLarge.y + gameLarge.height + kOverlayTextMargin <= 1920u);

    const auto diagnosticsCompact =
        EnginePreview::Graphics::Vulkan::CalculateDiagnosticsButtonLayout(320u, 240u);
    assert(diagnosticsCompact.width == 52u);
    assert(diagnosticsCompact.height == 24u);
    assert(diagnosticsCompact.x + diagnosticsCompact.width + kOverlayTextMargin <= 320u);
    assert(diagnosticsCompact.y + diagnosticsCompact.height + kOverlayTextMargin <= 240u);
    const auto diagnosticsLarge =
        EnginePreview::Graphics::Vulkan::CalculateDiagnosticsButtonLayout(1080u, 1920u);
    assert(diagnosticsLarge.scale == 3u);
    assert(diagnosticsLarge.x + diagnosticsLarge.width + kOverlayTextMargin <= 1080u);
    assert(diagnosticsLarge.y + diagnosticsLarge.height + kOverlayTextMargin <= 1920u);

    const auto homeCompact =
        EnginePreview::Graphics::Vulkan::CalculateHomeButtonLayout(320u, 240u);
    assert(homeCompact.x == kOverlayTextMargin);
    assert(homeCompact.y == diagnosticsCompact.y);
    assert(homeCompact.width == diagnosticsCompact.width);
    assert(homeCompact.x + homeCompact.width < diagnosticsCompact.x);
    const std::uint32_t compactTextX =
        EnginePreview::Graphics::Vulkan::CalculateOverlayTextX(320u, 240u);
    assert(compactTextX == homeCompact.x + homeCompact.width + kOverlayTextMargin);
    assert(compactTextX + diagnosticsCompact.width < diagnosticsCompact.x);

    const auto homeLarge =
        EnginePreview::Graphics::Vulkan::CalculateHomeButtonLayout(1080u, 1920u);
    assert(homeLarge.scale == diagnosticsLarge.scale);
    assert(homeLarge.x + homeLarge.width < diagnosticsLarge.x);
    assert(EnginePreview::Graphics::Vulkan::CalculateOverlayTextX(1080u, 1920u) +
               homeLarge.width < diagnosticsLarge.x);
}

void TestDiagnosticsReport() {
    namespace Diagnostics = EnginePreview::Platform::Android::Diagnostics;
    Diagnostics::Snapshot snapshot{};
    snapshot.renderType = "Vulkan";
    snapshot.gpuName = "Adreno 750\nTest GPU With A Long Name";
    snapshot.driverInfo = "512.0.0 API 1.3.280";
    snapshot.sceneName = "GAME\nSCENE";
    snapshot.framesPerSecond = 59.94;
    snapshot.frameMilliseconds = 16.7;
    snapshot.gpuTiming = true;
    snapshot.drawCalls = 42;
    snapshot.estimatedGpuMemoryBytes = 96ull * 1024ull * 1024ull;
    snapshot.frameCount = 1234;

    const std::string report = Diagnostics::BuildReport(snapshot, 1700000000);
    assert(report.find("RM DIAGNOSTICS\n") == 0u);
    assert(report.find("timestamp_unix=1700000000\n") != std::string::npos);
    assert(report.find("render=Vulkan\n") != std::string::npos);
    assert(report.find("gpu=Adreno 750 Test GPU With A Long Name\n") != std::string::npos);
    assert(report.find("driver=512.0.0 API 1.3.280\n") != std::string::npos);
    assert(report.find("scene=GAME SCENE\n") != std::string::npos);
    assert(report.find("timing=GPU_TIMESTAMP\n") != std::string::npos);
    assert(report.find("draw_calls=42\n") != std::string::npos);
    assert(report.find("frame_count=1234\n") != std::string::npos);

    const std::string overlay = Diagnostics::BuildOverlay(snapshot, true);
    std::size_t lineCount = 1;
    std::size_t lineLength = 0;
    for (const char value : overlay) {
        if (value == '\n') {
            assert(lineLength <= EnginePreview::Graphics::Vulkan::kOverlayCharactersPerLine);
            ++lineCount;
            lineLength = 0;
        } else {
            ++lineLength;
        }
    }
    assert(lineLength <= EnginePreview::Graphics::Vulkan::kOverlayCharactersPerLine);
    assert(lineCount == 8u);
    assert(overlay.find("VULKAN") != std::string::npos);
    assert(overlay.find("G:Adreno 750") != std::string::npos);
    assert(overlay.find("D:512.0.0 API") != std::string::npos);
    assert(overlay.find("DRAW 42") != std::string::npos);
    assert(overlay.find("FILE SAVED") != std::string::npos);

    Diagnostics::Snapshot fallback{};
    fallback.renderType = "Fallback";
    fallback.gpuName = "SOFTWARE";
    fallback.driverInfo = "CPU";
    fallback.framesPerSecond = std::numeric_limits<double>::quiet_NaN();
    fallback.frameMilliseconds = std::numeric_limits<double>::infinity();
    fallback.drawCalls = 0;
    const std::string fallbackOverlay = Diagnostics::BuildOverlay(fallback, false);
    assert(fallbackOverlay.find("FALLBACK") != std::string::npos);
    assert(fallbackOverlay.find("FPS000 000MS") != std::string::npos);
    assert(fallbackOverlay.find("FILE ERROR") != std::string::npos);
    assert(Diagnostics::BuildReport(fallback, 0).find("timing=ENGINE_DELTA") !=
           std::string::npos);

    const char* path = "/tmp/rm-diagnostics-test.txt";
    std::remove(path);
    assert(!Diagnostics::SaveReport("", report));
    assert(Diagnostics::SaveReport(path, report));
    std::FILE* file = std::fopen(path, "rb");
    assert(file != nullptr);
    std::string saved;
    std::array<char, 256> buffer{};
    std::size_t read = 0;
    while ((read = std::fread(buffer.data(), 1u, buffer.size(), file)) > 0u) {
        saved.append(buffer.data(), read);
    }
    assert(std::fclose(file) == 0);
    assert(saved == report);
    std::remove(path);
}

void TestApplicationShell() {
    using namespace EnginePreview::EngineCore::App;

    const AppSettings defaults{};
    assert(defaults.language == Language::English);
    assert(defaults.quality == QualityMode::Balanced);
    assert(defaults.background == BackgroundTheme::Midnight);
    assert(NearlyEqual(defaults.cameraSensitivity, 1.0f));
    assert(defaults.soundEnabled && defaults.showPerformanceMetrics);
    assert(defaults.lastScene == "material");

    const std::string javaSettings =
        "version=1\n"
        "language=ar\n"
        "quality=high\n"
        "background=forest\n"
        "camera_sensitivity=2.50\n"
        "sound=0\n"
        "show_metrics=0\n"
        "last_scene=terrain\n";
    const AppSettings parsed = ParseAppSettings(javaSettings);
    assert(parsed.language == Language::Arabic);
    assert(parsed.quality == QualityMode::High);
    assert(parsed.background == BackgroundTheme::Forest);
    assert(NearlyEqual(parsed.cameraSensitivity, 2.5f));
    assert(!parsed.soundEnabled && !parsed.showPerformanceMetrics);
    assert(parsed.lastScene == "terrain");
    const AppSettings roundTrip = ParseAppSettings(SerializeAppSettings(parsed));
    assert(roundTrip.language == Language::Arabic);
    assert(roundTrip.quality == QualityMode::High);
    assert(roundTrip.background == BackgroundTheme::Forest);
    assert(NearlyEqual(roundTrip.cameraSensitivity, 2.5f));
    assert(!roundTrip.soundEnabled && !roundTrip.showPerformanceMetrics);
    assert(roundTrip.lastScene == "terrain");

    const AppSettings clamped = ParseAppSettings(
        "camera_sensitivity=99\nlast_scene=missing\nquality=unknown\n"
        "background=unknown\nsound=off\nshow_metrics=false\n");
    assert(NearlyEqual(clamped.cameraSensitivity, 3.0f));
    assert(clamped.lastScene == "material");
    assert(clamped.quality == QualityMode::Balanced);
    assert(clamped.background == BackgroundTheme::Midnight);
    assert(!clamped.soundEnabled && !clamped.showPerformanceMetrics);
    const AppSettings invalidSensitivity = ParseAppSettings("camera_sensitivity=nan\n");
    assert(NearlyEqual(invalidSensitivity.cameraSensitivity, 1.0f));

    assert(kEngineScenes.size() == 5u);
    assert(kApplications.size() == 1u);
    for (const SceneDescriptor& scene : kEngineScenes) {
        assert(!scene.id.empty() && scene.engineScene);
        assert(!scene.englishTitle.empty() && !scene.arabicTitle.empty());
        assert(!scene.englishSummary.empty() && !scene.arabicSummary.empty());
        assert(FindEngineScene(scene.id) == &scene);
        assert(FindScene(scene.id) == &scene);
    }
    assert(FindEngineScene("frontline") == nullptr);
    assert(FindApplication("frontline") == &kApplications.front());
    assert(!kApplications.front().engineScene);
    assert(FindScene("missing") == nullptr);

    const EnginePreview::Core::Color midnight =
        BackgroundColor(BackgroundTheme::Midnight);
    const EnginePreview::Core::Color slate =
        BackgroundColor(BackgroundTheme::Slate);
    const EnginePreview::Core::Color forest =
        BackgroundColor(BackgroundTheme::Forest);
    assert(midnight.red != slate.red || midnight.blue != slate.blue);
    assert(forest.green > forest.red && forest.green > forest.blue);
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

void TestParticleSystemAndVfx() {
    using namespace EnginePreview::EngineCore;
    using namespace EnginePreview::EngineCore::VFX;

    // Fixed-capacity slot reuse is the foundation for allocation-free runtime
    // particle recycling.
    ParticlePool pool;
    pool.Reserve(4);
    assert(pool.Capacity() == 4u);
    std::array<std::uint32_t, 4> slots{};
    for (std::size_t index = 0; index < slots.size(); ++index) {
        slots[index] = pool.Allocate();
        assert(slots[index] < pool.Capacity());
        assert(pool.IsAlive(slots[index]));
    }
    for (std::size_t left = 0; left < slots.size(); ++left) {
        for (std::size_t right = left + 1u; right < slots.size(); ++right) {
            assert(slots[left] != slots[right]);
        }
    }
    assert(pool.Allocate() == std::numeric_limits<std::uint32_t>::max());
    assert(pool.Release(slots[1]));
    assert(!pool.IsAlive(slots[1]));
    assert(pool.Allocate() == slots[1]);
    assert(pool.RecycledCount() == 1u);
    assert(pool.ReuseCount() >= 1u);
    pool.Reserve(8);
    assert(pool.Capacity() == 8u);
    assert(pool.AliveCount() == 4u);
    pool.Clear();
    assert(pool.AliveCount() == 0u);

    // Emitter configuration, directional motion, gravity/wind, size and alpha
    // interpolation, and explicit stop/clear behavior.
    ParticleSystem emitter;
    emitter.Reserve(64);
    ParticleEmitterConfig emitterConfig{};
    emitterConfig.capacity = 16;
    emitterConfig.emissionRate = 0.0f;
    emitterConfig.duration = 0.20f;
    emitterConfig.loop = false;
    emitterConfig.shape = EmitterShape::Point;
    emitterConfig.direction = {0.0f, 1.0f, 0.0f};
    emitterConfig.spreadRadians = 0.0f;
    emitterConfig.lifetime = {0.5f, 0.5f};
    emitterConfig.speed = {2.0f, 2.0f};
    emitterConfig.size = {0.4f, 0.4f};
    emitterConfig.endSizeScale = 2.0f;
    emitterConfig.startColor = {1.0f, 0.5f, 0.25f};
    emitterConfig.endColor = {0.0f, 0.25f, 0.5f};
    emitterConfig.startAlpha = 1.0f;
    emitterConfig.endAlpha = 0.0f;
    emitterConfig.gravity = {0.0f, -2.0f, 0.0f};
    emitterConfig.wind = {1.0f, 0.0f, 0.0f};
    emitterConfig.drag = 0.0f;
    emitterConfig.turbulence = 0.0f;
    emitterConfig.texture = ParticleTexture::SoftCircle;
    emitter.Configure(emitterConfig);
    emitter.SetTransform({1.0f, 2.0f, 3.0f});
    emitter.EmitBurst(1);
    assert(emitter.AliveCount() == 1u);
    assert(emitter.Pool().IsAlive(0u));
    const float dt = 1.0f / 60.0f;
    emitter.Update(dt);
    const Particle& particle = emitter.Pool().At(0u);
    assert(NearlyEqual(particle.velocity.x, 1.0f * dt));
    assert(NearlyEqual(particle.velocity.y, 2.0f - 2.0f * dt));
    assert(NearlyEqual(particle.position.x, 1.0f + dt * dt));
    assert(NearlyEqual(particle.position.y, 2.0f + (2.0f - 2.0f * dt) * dt));
    assert(NearlyEqual(particle.position.z, 3.0f));
    std::array<ParticleInstance, 4> instances{};
    assert(emitter.AppendInstances(instances, {1.0f, 0.0f, 0.0f},
                                   {0.0f, 1.0f, 0.0f}) == 1u);
    assert(NearlyEqual(instances[0].positionSize[3], 0.4f + 0.4f * (dt / 0.5f)));
    assert(instances[0].colorAlpha[3] <= 1.0f && instances[0].colorAlpha[3] > 0.0f);
    assert(NearlyEqual(instances[0].rotationTexture[1],
                       static_cast<float>(ParticleTexture::SoftCircle)));
    for (int frame = 0; frame < 40; ++frame) {
        emitter.Update(dt);
    }
    assert(emitter.AliveCount() == 0u);
    assert(emitter.IsFinished());
    emitter.EmitBurst(2);
    emitter.Stop(true);
    assert(emitter.AliveCount() == 0u);
    assert(!emitter.IsPlaying());

    // A burst requested during the start-delay window waits for the same
    // simulation tick that opens emission instead of appearing immediately.
    ParticleSystem delayedBurst;
    delayedBurst.Reserve(4);
    ParticleEmitterConfig delayedConfig = emitterConfig;
    delayedConfig.capacity = 4;
    delayedConfig.startDelay = 0.10f;
    delayedConfig.duration = 0.20f;
    delayedConfig.loop = false;
    delayedConfig.simulation = ParticleSimulationMode::Cpu;
    delayedBurst.Configure(delayedConfig);
    delayedBurst.SetTransform({0.0f, 0.0f, 0.0f});
    delayedBurst.EmitBurst(1);
    assert(delayedBurst.AliveCount() == 0u);
    for (int frame = 0; frame < 3; ++frame) {
        delayedBurst.Update(dt);
    }
    assert(delayedBurst.AliveCount() == 0u);
    for (int frame = 0; frame < 6; ++frame) {
        delayedBurst.Update(dt);
    }
    assert(delayedBurst.AliveCount() == 1u);

    // Procedural atlas is deterministic, bounded, and has real soft-particle
    // coverage instead of being a flat placeholder.
    const Geometry::TexturePtr atlas = ParticleTextureAtlas::Create();
    assert(atlas != nullptr);
    assert(atlas->Width() == ParticleTextureAtlas::kWidth);
    assert(atlas->Height() == ParticleTextureAtlas::kHeight);
    assert(atlas->Pixels().size() ==
           static_cast<std::size_t>(atlas->Width()) * atlas->Height() * 4u);
    const auto texel = [atlas](std::uint32_t x, std::uint32_t y) {
        return atlas->Pixels()[(static_cast<std::size_t>(y) * atlas->Width() + x) * 4u + 3u];
    };
    assert(texel(ParticleTextureAtlas::kTileSize / 2u,
                 ParticleTextureAtlas::kTileSize / 2u) > 200u);
    assert(texel(0u, 0u) == 0u);
    bool hasSoftAlpha = false;
    for (const std::uint8_t alpha : atlas->Pixels()) {
        hasSoftAlpha = hasSoftAlpha || (alpha > 0u && alpha < 255u);
    }
    assert(hasSoftAlpha);

    VfxQualityProfile profile{};
    profile.maxTotalParticles = 2048;
    profile.maxActiveEffects = 16;
    profile.perEffectCapacity = 512;
    profile.emissionScale = 1.0f;
    profile.gpuSimulation = false;
    VfxManager vfx;
    assert(vfx.Initialize(profile));
    for (std::uint8_t type = 0;
         type < static_cast<std::uint8_t>(VfxEffectType::Count); ++type) {
        const ParticleEmitterConfig preset =
            vfx.PresetConfig(static_cast<VfxEffectType>(type));
        assert(preset.capacity > 0u && preset.capacity <= 4096u);
        assert(preset.lifetime.max >= preset.lifetime.min);
        assert(preset.size.max >= preset.size.min);
        assert(preset.emissionRate >= 0.0f);
        assert(static_cast<std::uint8_t>(preset.texture) <
               static_cast<std::uint8_t>(ParticleTexture::Count));
    }

    Scene::SceneGraph graph;
    Scene::SceneObject* const anchor = graph.AddObject("VFX Anchor");
    assert(anchor != nullptr);
    anchor->GetTransform().SetPosition({0.0f, 0.0f, 0.0f});
    graph.UpdateWorldTransforms();
    VfxView view{};
    view.cameraPosition = {0.0f, 2.0f, 8.0f};

    VfxSpawnDesc attached{};
    attached.type = VfxEffectType::Fire;
    attached.attachTo = anchor->Id();
    attached.localOffset = {0.0f, 1.0f, 0.0f};
    attached.duration = 0.4f;
    attached.loop = 0;
    const VfxEffectId fire = vfx.Spawn(attached);
    assert(fire != 0u);
    vfx.Update(dt, &graph, view);
    assert(NearlyEqual(vfx.EffectPosition(fire).y, 1.0f));
    anchor->GetTransform().SetPosition({1.0f, 0.0f, 0.0f});
    graph.UpdateWorldTransforms();
    vfx.Update(dt, &graph, view);
    assert(NearlyEqual(vfx.EffectPosition(fire).x, 1.0f));
    assert(vfx.EffectAliveCount(fire) > 0u);
    const VfxFrame& attachedFrame = vfx.BuildFrame();
    assert(!attachedFrame.batches.empty());
    assert(!attachedFrame.instances.empty());
    assert(attachedFrame.deltaSeconds > 0.0f);
    assert(vfx.Stop(fire, false));
    assert(vfx.IsActive(fire));
    for (int frame = 0; frame < 90; ++frame) {
        vfx.Update(dt, &graph, view);
    }
    assert(!vfx.IsActive(fire));

    VfxSpawnDesc looping{};
    looping.type = VfxEffectType::Sparks;
    looping.duration = 0.15f;
    looping.loop = 1;
    const VfxEffectId loopId = vfx.Spawn(looping);
    assert(loopId != 0u);
    for (int frame = 0; frame < 45; ++frame) {
        vfx.Update(dt, &graph, view);
    }
    assert(vfx.IsActive(loopId));
    assert(vfx.IsPlaying(loopId));
    assert(vfx.EffectAliveCount(loopId) > 0u);
    assert(vfx.Stop(loopId, true));
    assert(!vfx.IsActive(loopId));

    VfxSpawnDesc oneShot{};
    oneShot.type = VfxEffectType::Flash;
    oneShot.duration = 0.38f;
    oneShot.loop = 0;
    const VfxEffectId flash = vfx.Spawn(oneShot);
    assert(flash != 0u);
    for (int frame = 0; frame < 45; ++frame) {
        vfx.Update(dt, &graph, view);
    }
    assert(!vfx.IsActive(flash));

    // Distance LOD and far culling feed render-batch creation.
    const VfxEffectId lodEffect = vfx.Spawn(VfxSpawnDesc{});
    assert(lodEffect != 0u);
    vfx.Update(dt, &graph, view);
    assert(vfx.EffectLod(lodEffect) == 0);
    VfxView farView = view;
    farView.cameraPosition = {0.0f, 2.0f, 200.0f};
    vfx.Update(dt, &graph, farView);
    assert(vfx.EffectLod(lodEffect) == 3);
    assert(vfx.Metrics().culledEffects >= 1u);
    assert(vfx.BuildFrame().batches.empty());
    assert(vfx.Stop(lodEffect, true));

    // Effect-slot reuse is separate from particle-slot reuse.
    const std::uint64_t reusedBefore = vfx.Metrics().reusedEffectSlots;
    for (int index = 0; index < 8; ++index) {
        VfxSpawnDesc transient{};
        transient.type = VfxEffectType::Dust;
        const VfxEffectId id = vfx.Spawn(transient);
        assert(id != 0u);
        assert(vfx.Stop(id, true));
    }
    vfx.Update(dt, &graph, view);
    assert(vfx.Metrics().reusedEffectSlots > reusedBefore);

    // A cinematic explosion is a true sequence: flash/shockwave start on the
    // same update, later smoke stages join deterministically, a dynamic light
    // is exposed, and stopping the group stops every child.
    VfxManager explosionVfx;
    assert(explosionVfx.Initialize(profile));
    const VfxEffectId explosion = explosionVfx.SpawnExplosion({0.0f, 0.5f, 0.0f});
    assert(explosion != 0u);
    assert(explosionVfx.ActiveSequenceCount() == 1u);
    explosionVfx.Update(dt, &graph, view);
    assert(explosionVfx.ActiveEffectCount() >= 2u);
    assert(!explosionVfx.BuildFrame().lights.empty());
    for (int frame = 0; frame < 40; ++frame) {
        explosionVfx.Update(dt, &graph, view);
    }
    assert(explosionVfx.ActiveEffectCount() >= 6u);
    assert(explosionVfx.Stop(explosion, true));
    assert(explosionVfx.ActiveEffectCount() == 0u);
    assert(explosionVfx.ActiveSequenceCount() == 0u);

    VfxSpawnDesc delayed{};
    delayed.type = VfxEffectType::Explosion;
    delayed.position = {1.0f, 0.0f, 0.0f};
    delayed.rotation = Math::Quaternion::FromAxisAngle({0.0f, 1.0f, 0.0f}, 0.5f);
    delayed.startDelay = 0.15f;
    const VfxEffectId delayedExplosion = explosionVfx.Spawn(delayed);
    assert(delayedExplosion != 0u);
    explosionVfx.Update(dt, &graph, view);
    assert(explosionVfx.ActiveEffectCount() == 0u);
    for (int frame = 0; frame < 12; ++frame) {
        explosionVfx.Update(dt, &graph, view);
    }
    assert(explosionVfx.ActiveEffectCount() >= 2u);
    explosionVfx.StopAll(true);
    assert(explosionVfx.ActiveEffectCount() == 0u);
    assert(explosionVfx.ActiveSequenceCount() == 0u);

    // A looping child outlives the finite sequence timeline; the group stays
    // alive so stop/pause/attach operations still control that child.
    VfxManager loopingSequenceVfx;
    assert(loopingSequenceVfx.Initialize(profile));
    VfxSequenceStep loopingStep{};
    loopingStep.type = VfxEffectType::Fire;
    loopingStep.duration = 0.10f;
    loopingStep.loop = 1;
    VfxSequenceDesc loopingSequence{};
    loopingSequence.steps = std::span<const VfxSequenceStep>(&loopingStep, 1u);
    const VfxEffectId loopingSequenceId = loopingSequenceVfx.SpawnSequence(loopingSequence);
    assert(loopingSequenceId != 0u);
    for (int frame = 0; frame < 120; ++frame) {
        loopingSequenceVfx.Update(dt, &graph, view);
        loopingSequenceVfx.BuildFrame();
    }
    assert(loopingSequenceVfx.ActiveSequenceCount() == 1u);
    assert(loopingSequenceVfx.IsPlaying(loopingSequenceId));
    assert(loopingSequenceVfx.Stop(loopingSequenceId, true));
    assert(loopingSequenceVfx.ActiveSequenceCount() == 0u);
    assert(loopingSequenceVfx.ActiveEffectCount() == 0u);

    // The GPU-facing frame exposes the same simulation parameters used by
    // the CPU path, including a non-zero frame delta for compute integration.
    VfxQualityProfile gpuProfile = profile;
    gpuProfile.gpuSimulation = true;
    VfxManager gpuVfx;
    assert(gpuVfx.Initialize(gpuProfile));
    VfxSpawnDesc gpuDesc{};
    gpuDesc.type = VfxEffectType::Fire;
    const VfxEffectId gpuFire = gpuVfx.Spawn(gpuDesc);
    assert(gpuFire != 0u);
    gpuVfx.Update(dt, &graph, view);
    const VfxFrame& gpuFrame = gpuVfx.BuildFrame();
    assert(!gpuFrame.gpuEffects.empty());
    assert(gpuFrame.gpuEffects.front().effectId == gpuFire);
    assert(NearlyEqual(gpuFrame.gpuEffects.front().simulation.step[0], dt));
    assert(gpuFrame.gpuEffects.front().simulation.step[2] > 0.0f);
    assert(gpuFrame.gpuEffects.front().reset);
    assert(gpuFrame.gpuSpawns.size() > 0u);
    assert(gpuFrame.gpuEffects.front().aliveCount > 0u);
    assert(gpuVfx.SetPaused(gpuFire, true));
    gpuVfx.Update(dt, &graph, view);
    const VfxFrame& pausedGpuFrame = gpuVfx.BuildFrame();
    assert(!pausedGpuFrame.gpuEffects.empty());
    assert(pausedGpuFrame.gpuEffects.front().visible);
    assert(pausedGpuFrame.gpuEffects.front().simulation.step[0] == 0.0f);
    gpuVfx.StopAll(true);

    // Pausing a sequence freezes both the clock and already spawned children.
    VfxManager pausedVfx;
    assert(pausedVfx.Initialize(profile));
    const VfxEffectId pausedExplosion = pausedVfx.SpawnExplosion({0.0f, 0.0f, 0.0f});
    assert(pausedExplosion != 0u);
    for (int frame = 0; frame < 15; ++frame) {
        pausedVfx.Update(dt, &graph, view);
    }
    const std::size_t pausedEffects = pausedVfx.ActiveEffectCount();
    assert(pausedEffects >= 2u);
    const std::size_t instancesBeforePause = pausedVfx.BuildFrame().instances.size();
    assert(instancesBeforePause > 0u);
    assert(pausedVfx.SetPaused(pausedExplosion, true));
    pausedVfx.Update(dt, &graph, view);
    assert(pausedVfx.ActiveEffectCount() == pausedEffects);
    assert(pausedVfx.BuildFrame().instances.size() == instancesBeforePause);
    for (int frame = 0; frame < 30; ++frame) {
        pausedVfx.Update(dt, &graph, view);
    }
    assert(pausedVfx.ActiveEffectCount() == pausedEffects);
    assert(pausedVfx.SetPaused(pausedExplosion, false));
    pausedVfx.Update(dt, &graph, view);
    assert(pausedVfx.ActiveEffectCount() >= pausedEffects);
    pausedVfx.StopAll(true);

    // Bounded budgets are exercised with thousands of live CPU particles.
    VfxQualityProfile stressProfile{};
    stressProfile.maxTotalParticles = 4096;
    stressProfile.maxActiveEffects = 24;
    stressProfile.perEffectCapacity = 1024;
    stressProfile.emissionScale = 1.0f;
    stressProfile.gpuSimulation = false;
    VfxManager stress;
    assert(stress.Initialize(stressProfile));
    for (int index = 0; index < 20; ++index) {
        VfxSpawnDesc desc{};
        desc.type = static_cast<VfxEffectType>(index % 5);
        desc.position = {static_cast<float>(index % 5) * 1.5f, 0.0f,
                         static_cast<float>(index / 5) * 1.5f};
        assert(stress.Spawn(desc) != 0u);
    }
    const auto start = std::chrono::steady_clock::now();
    std::size_t peakParticles = 0;
    for (int frame = 0; frame < 120; ++frame) {
        stress.Update(1.0 / 60.0, &graph, view);
        const VfxFrame& frameData = stress.BuildFrame();
        peakParticles = std::max(peakParticles, stress.Metrics().activeParticles);
        assert(frameData.instances.size() <= frameData.instances.capacity());
    }
    const double elapsedMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - start).count();
    assert(peakParticles <= 4096u);
    assert(stress.Metrics().cpuUpdateMilliseconds >= 0.0);
    std::printf("VFX host stress: peak=%zu particles, active=%zu, 120 updates+frames=%.3f ms (%.3f ms/frame)\n",
                peakParticles, stress.Metrics().activeParticles, elapsedMs,
                elapsedMs / 120.0);
}

void TestTacticsGame() {
    using namespace EnginePreview::EngineCore::Game;

    TacticsGame game;
    assert(game.Screen() == GameScreen::MainMenu);
    assert(game.IsScenarioUnlocked(0));
    assert(!game.IsScenarioUnlocked(1));
    assert(!game.StartScenario(1));
    assert(game.StartScenario(ScenarioId::Valley));
    assert(game.Screen() == GameScreen::Playing);
    assert(game.AliveCount(Faction::Blue) > 0);
    assert(game.AliveCount(Faction::Red) > 0);

    TacticsGame flow;
    flow.ShowCampaign();
    assert(flow.Screen() == GameScreen::Campaign);
    assert(flow.Mode() == GameMode::Campaign);
    flow.ShowBriefing(0);
    assert(flow.Screen() == GameScreen::Briefing);
    flow.ShowSkirmish();
    assert(flow.Screen() == GameScreen::Campaign);
    assert(flow.Mode() == GameMode::Skirmish);
    flow.ShowSettings();
    assert(flow.Screen() == GameScreen::Settings);
    flow.ShowHelp();
    assert(flow.Screen() == GameScreen::Help);
    flow.SetDifficulty(Difficulty::Easy);
    assert(flow.CurrentDifficulty() == Difficulty::Easy);
    flow.SetDifficulty(Difficulty::Hard);
    assert(flow.CurrentDifficulty() == Difficulty::Hard);
    assert(std::string_view(TacticsGame::DifficultyName(Difficulty::Easy)) == "EASY");

    TacticsGame easy;
    easy.SetDifficulty(Difficulty::Easy);
    assert(easy.StartScenario(ScenarioId::Valley));
    const UnitStats easyStats = TacticsGame::StatsFor(UnitType::Tank);
    const Unit* easyTank = nullptr;
    for (const Unit& unit : easy.Units()) {
        if (unit.faction == Faction::Blue && unit.type == UnitType::Tank) {
            easyTank = &unit;
            break;
        }
    }
    assert(easyTank != nullptr);
    assert(easyTank->maxHealth > easyStats.maxHealth);

    assert(TacticsGame::Scenarios().size() == static_cast<std::size_t>(kScenarioCount));
    assert(kScenarioCount == 6);
    assert(TacticsGame::Scenarios()[3].objectiveType == MissionObjective::Survival);
    assert(TacticsGame::Scenarios()[4].objectiveType == MissionObjective::Capture);
    assert(TacticsGame::Scenarios()[5].objectiveType == MissionObjective::Annihilation);

    const Unit* firstBlue = nullptr;
    const Unit* firstRed = nullptr;
    for (const Unit& unit : game.Units()) {
        if (firstBlue == nullptr && unit.faction == Faction::Blue) {
            firstBlue = &unit;
        }
        if (firstRed == nullptr && unit.faction == Faction::Red) {
            firstRed = &unit;
        }
    }
    assert(firstBlue != nullptr && firstRed != nullptr);
    assert(game.SelectAt(firstBlue->position));
    assert(game.SelectedUnit() != nullptr);
    const EnginePreview::EngineCore::Math::Vector3 destination = TacticsGame::CellCenter(16, 15);
    assert(game.CommandAt(destination));
    assert(game.SelectedUnit()->explicitAttack == false);
    assert(!game.SelectedUnit()->path.empty());
    const std::uint32_t movingId = game.SelectedUnit()->id;
    const EnginePreview::EngineCore::Math::Vector3 beforeMove = game.SelectedUnit()->position;
    game.Update(0.25);
    const Unit* const afterMove = game.FindUnit(movingId);
    assert(afterMove != nullptr);
    const float movedX = afterMove->position.x - beforeMove.x;
    const float movedZ = afterMove->position.z - beforeMove.z;
    assert(movedX * movedX + movedZ * movedZ > 0.01f);

    assert(game.SelectAt(firstBlue->position, 1.0f));
    assert(game.CommandAt(firstRed->position));
    assert(game.SelectedUnit() != nullptr);
    assert(game.SelectedUnit()->explicitAttack);
    assert(game.SelectedUnit()->targetUnit == firstRed->id);

    game.TogglePause();
    assert(game.Screen() == GameScreen::Paused);
    const float pausedRemaining = game.TimeRemainingSeconds();
    game.Update(1.0);
    assert(NearlyEqual(game.TimeRemainingSeconds(), pausedRemaining));
    game.TogglePause();
    assert(game.Screen() == GameScreen::Playing);
    game.ToggleSpeed();
    assert(NearlyEqual(game.SpeedMultiplier(), 2.0f));
    game.ToggleSpeed();
    assert(NearlyEqual(game.SpeedMultiplier(), 1.0f));

    TacticsGame strikeGame;
    assert(strikeGame.StartScenario(ScenarioId::Valley));
    assert(strikeGame.ArmStrike());
    const float pointsBeforeStrike = strikeGame.CommandPoints();
    assert(strikeGame.CommandAt({0.0f, 0.0f, 0.0f}));
    assert(NearlyEqual(strikeGame.CommandPoints(), pointsBeforeStrike - kStrikeCost));
    bool strikeEvent = false;
    for (int step = 0; step < 180; ++step) {
        strikeGame.Update(kSimulationStepSeconds);
        strikeEvent = strikeEvent ||
            std::any_of(strikeGame.Events().begin(), strikeGame.Events().end(),
                        [](const GameEvent& event) {
                            return event.type == GameEvent::Type::Explosion;
                        });
    }
    assert(strikeEvent);
    assert(!strikeGame.IsStrikeArmed());

    TacticsGame first;
    TacticsGame second;
    assert(first.StartScenario(ScenarioId::Valley));
    assert(second.StartScenario(ScenarioId::Valley));
    first.SetSpeed(2.0f);
    second.SetSpeed(2.0f);
    for (int step = 0; step < 300; ++step) {
        first.Update(kSimulationStepSeconds);
        second.Update(kSimulationStepSeconds);
    }
    assert(first.AliveCount(Faction::Blue) == second.AliveCount(Faction::Blue));
    assert(first.AliveCount(Faction::Red) == second.AliveCount(Faction::Red));
    assert(NearlyEqual(first.TimeRemainingSeconds(), second.TimeRemainingSeconds()));

    // Every campaign mission must be winnable through the public order API.
    for (std::size_t scenarioIndex = 0;
         scenarioIndex < static_cast<std::size_t>(kScenarioCount);
         ++scenarioIndex) {
        TacticsGame mission;
        mission.SetUnlockedScenarioCount(kScenarioCount);
        assert(mission.StartScenario(scenarioIndex));
        assert(mission.Objective() == TacticsGame::Scenarios()[scenarioIndex].objectiveType);
        for (const Unit& unit : mission.Units()) {
            const TerrainType terrain = mission.TerrainAtWorld(unit.position);
            const UnitDomain domain = TacticsGame::StatsFor(unit.type).domain;
            if (domain == UnitDomain::Land) {
                assert(terrain == TerrainType::Land);
            } else if (domain == UnitDomain::Sea) {
                assert(terrain == TerrainType::Water);
            }
        }
        mission.SetSpeed(2.0f);
        float nextOrder = 0.0f;
        int guard = 0;
        while (mission.Screen() == GameScreen::Playing && guard++ < 60000) {
            if (mission.ElapsedSeconds() >= nextOrder) {
                nextOrder = mission.ElapsedSeconds() + 1.0f;
                for (const Unit& unit : mission.Units()) {
                    if (!unit.alive || unit.faction != Faction::Blue) {
                        continue;
                    }
                    const Unit* target = nullptr;
                    float bestDistance = std::numeric_limits<float>::max();
                    for (const Unit& candidate : mission.Units()) {
                        if (!candidate.alive || candidate.faction != Faction::Red) {
                            continue;
                        }
                        const float dx = candidate.position.x - unit.position.x;
                        const float dz = candidate.position.z - unit.position.z;
                        const float distance = dx * dx + dz * dz;
                        if (distance < bestDistance) {
                            bestDistance = distance;
                            target = &candidate;
                        }
                    }
                    if (target != nullptr) {
                        assert(mission.SelectAt(unit.position, 2.0f));
                        assert(mission.CommandAt(target->position));
                    }
                }
                if (mission.CommandPoints() >= kStrikeCost) {
                    for (const Unit& candidate : mission.Units()) {
                        if (candidate.alive && candidate.faction == Faction::Red) {
                            assert(mission.ArmStrike());
                            assert(mission.CommandAt(candidate.position));
                            break;
                        }
                    }
                }
            }
            mission.Update(1.0 / 30.0);
        }
        assert(mission.Screen() == GameScreen::Victory);
        assert(mission.AliveCount(Faction::Red) == 0);
        assert(mission.KillCount() > 0);
        assert(mission.StarsEarned() >= 1);
        assert(mission.Score() > 0);
        assert(mission.UnlockedScenarioCount() >= 2);
    }

    TacticsGame reinforcementMission;
    reinforcementMission.SetUnlockedScenarioCount(kScenarioCount);
    reinforcementMission.SetDifficulty(Difficulty::Easy);
    assert(reinforcementMission.StartScenario(ScenarioId::Canyon));
    assert(reinforcementMission.Objective() == MissionObjective::Survival);
    reinforcementMission.SetSpeed(2.0f);
    int reinforcementGuard = 0;
    while (reinforcementMission.WaveCount() == 0 &&
           reinforcementMission.Screen() == GameScreen::Playing &&
           reinforcementGuard++ < 20000) {
        reinforcementMission.Update(1.0 / 30.0);
    }
    assert(reinforcementMission.WaveCount() >= 1);
    bool waveEvent = false;
    for (const GameEvent& event : reinforcementMission.Events()) {
        waveEvent = waveEvent || event.type == GameEvent::Type::WaveIncoming;
    }
    assert(waveEvent);

    TacticsGame captureMission;
    captureMission.SetUnlockedScenarioCount(kScenarioCount);
    assert(captureMission.StartScenario(ScenarioId::Harbor));
    assert(captureMission.Objective() == MissionObjective::Capture);
    captureMission.SetSpeed(2.0f);
    bool captureOrdered = false;
    float nextCaptureOrder = 0.0f;
    int captureGuard = 0;
    while (captureMission.Screen() == GameScreen::Playing &&
           captureGuard++ < 5000) {
        if (captureMission.ElapsedSeconds() >= nextCaptureOrder) {
            nextCaptureOrder = captureMission.ElapsedSeconds() + 1.0f;
            for (const Unit& unit : captureMission.Units()) {
                if (!unit.alive || unit.faction != Faction::Blue) {
                    continue;
                }
                const bool sendArmor =
                    captureMission.ElapsedSeconds() >= 20.0f &&
                    captureMission.AliveCount(Faction::Red) <= 4u &&
                    TacticsGame::StatsFor(unit.type).domain == UnitDomain::Land;
                if (sendArmor) {
                    assert(captureMission.SelectAt(unit.position, 1.0f));
                    assert(captureMission.CommandAt(
                        captureMission.ObjectivePosition()));
                    captureOrdered = true;
                    continue;
                }
                const Unit* nearest = nullptr;
                float bestDistanceSquared = 0.0f;
                for (const Unit& candidate : captureMission.Units()) {
                    if (!candidate.alive || candidate.faction != Faction::Red) {
                        continue;
                    }
                    const float dx = candidate.position.x - unit.position.x;
                    const float dz = candidate.position.z - unit.position.z;
                    const float distanceSquared = dx * dx + dz * dz;
                    if (nearest == nullptr || distanceSquared < bestDistanceSquared) {
                        nearest = &candidate;
                        bestDistanceSquared = distanceSquared;
                    }
                }
                if (nearest != nullptr) {
                    assert(captureMission.SelectAt(unit.position, 1.0f));
                    assert(captureMission.CommandAt(nearest->position));
                }
            }
            if (captureMission.CommandPoints() >= kStrikeCost) {
                for (const Unit& candidate : captureMission.Units()) {
                    if (candidate.alive && candidate.faction == Faction::Red) {
                        assert(captureMission.ArmStrike());
                        assert(captureMission.CommandAt(candidate.position));
                        break;
                    }
                }
            }
        }
        captureMission.Update(1.0 / 30.0);
    }
    assert(captureOrdered);
    assert(captureMission.CaptureProgress() > 0.0f);
    assert(captureMission.Screen() == GameScreen::Victory);

    std::printf("Tactics game: 6 missions, objectives, reinforcements, pathing, combat, strike, and win paths passed\n");
}

void TestWarGamePresentation() {
    EnginePreview::EngineCore::Engine engine;
    assert(engine.Initialize());
    EnginePreview::EngineCore::VFX::VfxManager vfx;
    EnginePreview::EngineCore::VFX::VfxQualityProfile profile{};
    profile.maxTotalParticles = 1024;
    profile.maxActiveEffects = 16;
    profile.perEffectCapacity = 256;
    profile.gpuSimulation = false;
    profile.dynamicLights = true;
    assert(vfx.Initialize(profile));
    {
        EnginePreview::Platform::Android::GameAudio audio;
        assert(audio.Initialize(nullptr));
        EnginePreview::Platform::Android::WarGame game;
        game.SetAudio(&audio);
        assert(audio.Enabled());
        assert(game.Initialize(engine, vfx));
        assert(game.ActiveScene() != nullptr);
        game.Simulation().SetUnlockedScenarioCount(
            EnginePreview::EngineCore::Game::kScenarioCount);
        for (std::size_t scenario = 0;
             scenario < EnginePreview::EngineCore::Game::kScenarioCount; ++scenario) {
            assert(game.StartScenario(scenario));
            assert(game.ActiveScene() != nullptr);
            if (scenario == 0u) {
                assert(game.TutorialStep() == 1);
                const auto& blueUnit = game.Simulation().Units().front();
                game.HandleWorldTap(blueUnit.position);
                assert(game.TutorialStep() == 2);
                game.HandleWorldTap(
                    EnginePreview::EngineCore::Math::Vector3{0.0f, 0.0f, 0.0f});
                assert(game.TutorialStep() == 3);
            }
            game.HandleAction(2, false);
            game.Update(1.0 / 60.0);
            std::array<char, 128> overlay{};
            std::array<char, 128> actions{};
            assert(!game.OverlayText(overlay).empty());
            assert(!game.ActionPanelText(actions).empty());
            EnginePreview::EngineCore::Math::Vector3 ground{};
            assert(game.ScreenToGround(480.0f, 270.0f, 960, 540, ground));
            game.HandleWorldTap(ground);
            game.PanCameraPixels(8.0f, -4.0f, 540);
            game.ZoomCamera(1.1f);
            game.FocusSelectedUnit();
            game.Update(1.0 / 60.0);
            game.ReturnToMenu();
            assert(game.ActiveScene() != nullptr);
        }
        std::array<char, 128> menuOverlay{};
        std::array<char, 128> menuActions{};
        game.Simulation().SetDifficulty(
            EnginePreview::EngineCore::Game::Difficulty::Hard);
        game.ShowCampaign();
        assert(game.Simulation().Screen() ==
               EnginePreview::EngineCore::Game::GameScreen::Campaign);
        assert(!game.OverlayText(menuOverlay).empty());
        assert(!game.ActionPanelText(menuActions).empty());
        game.ShowSkirmish();
        assert(game.Simulation().Mode() ==
               EnginePreview::EngineCore::Game::GameMode::Skirmish);
        game.ShowBriefing(2);
        assert(game.Simulation().Screen() ==
               EnginePreview::EngineCore::Game::GameScreen::Briefing);
        game.ShowSettings();
        assert(!game.OverlayText(menuOverlay).empty());
        assert(!game.ActionPanelText(menuActions).empty());
        game.HandleAction(1, false);
        assert(game.VfxQualityLevel() == 2);
        game.HandleAction(3, false);
        assert(!game.SoundEnabled());
        assert(!audio.Enabled());
        game.HandleAction(3, false);
        assert(game.SoundEnabled());
        assert(audio.Enabled());
        game.HandleAction(3, false);
        assert(!game.SoundEnabled());
        const char* profilePath = "/tmp/frontline-command-profile-test.txt";
        std::remove(profilePath);
        assert(game.SaveProgress(profilePath));
        game.Simulation().SetDifficulty(
            EnginePreview::EngineCore::Game::Difficulty::Easy);
        game.Simulation().SetUnlockedScenarioCount(1);
        assert(game.LoadProgress(profilePath));
        assert(game.Simulation().CurrentDifficulty() ==
               EnginePreview::EngineCore::Game::Difficulty::Hard);
        assert(game.Simulation().UnlockedScenarioCount() >= 1);
        assert(game.VfxQualityLevel() == 2);
        assert(!game.SoundEnabled());
        assert(!audio.Enabled());
        std::remove(profilePath);
        game.ShowHelp();
        assert(game.Simulation().Screen() ==
               EnginePreview::EngineCore::Game::GameScreen::Help);
        assert(!game.OverlayText(menuOverlay).empty());
        assert(game.StartSkirmish(2));
        assert(game.Simulation().Mode() ==
               EnginePreview::EngineCore::Game::GameMode::Skirmish);
        assert(game.Simulation().Screen() ==
               EnginePreview::EngineCore::Game::GameScreen::Playing);
        game.Simulation().SetDifficulty(
            EnginePreview::EngineCore::Game::Difficulty::Easy);
        assert(game.StartScenario(3));
        game.Simulation().SetSpeed(2.0f);
        const std::size_t objectsBeforeWave = game.ActiveScene()->Graph().ObjectCount();
        int visualWaveGuard = 0;
        while (game.Simulation().WaveCount() == 0 &&
               game.Simulation().Screen() ==
                   EnginePreview::EngineCore::Game::GameScreen::Playing &&
               visualWaveGuard++ < 20000) {
            game.Update(1.0 / 30.0);
        }
        assert(game.Simulation().WaveCount() >= 1);
        assert(game.ActiveScene()->Graph().ObjectCount() > objectsBeforeWave);
        game.Shutdown();
        audio.Shutdown();
    }
    engine.Shutdown();
    std::printf("War game presentation: menus, campaign flow, HUD, touch, persistence, camera, and VFX passed\n");
}

}  // namespace

int main() {
    using namespace EnginePreview::EngineCore;

    TestPbrLightingAndResources();
    TestGeometry();
    TestPlanetGeometryAndCoordinates();
    TestTerrainHeightmapsAndLod();
    TestPreviewOverlayLayout();
    TestApplicationShell();
    TestDiagnosticsReport();
    TestCameraProjectionAndMultipleCameras();
    TestTouchCameraController();
    TestVehicleSubsystem();
    TestParticleSystemAndVfx();
    TestTacticsGame();
    TestWarGamePresentation();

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
