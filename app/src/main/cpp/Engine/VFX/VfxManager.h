#pragma once

#include "Engine/Core/Math/Quaternion.h"
#include "Engine/Core/Math/Vector3.h"
#include "Engine/Scene/SceneGraph.h"
#include "Engine/VFX/ParticleSystem.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace EnginePreview::EngineCore::VFX {

using VfxEffectId = std::uint64_t;

enum class VfxEffectType : std::uint8_t {
    Fire,
    SmokeHeavy,
    SmokeLight,
    Dust,
    Sparks,
    Fog,
    Flash,
    Shockwave,
    Explosion,
    Count,
};

struct VfxQualityProfile final {
    std::size_t maxTotalParticles = 4096;
    std::size_t maxActiveEffects = 24;
    std::size_t perEffectCapacity = 768;
    float emissionScale = 0.85f;
    float lodNearDistance = 12.0f;
    float lodFarDistance = 55.0f;
    float lodMediumScale = 0.55f;
    float lodFarScale = 0.16f;
    bool gpuSimulation = false;
    bool dynamicLights = true;
};

struct VfxView final {
    Math::Vector3 cameraPosition{};
    Math::Vector3 cameraRight{1.0f, 0.0f, 0.0f};
    Math::Vector3 cameraUp{0.0f, 1.0f, 0.0f};
};

struct VfxSpawnDesc final {
    VfxEffectType type = VfxEffectType::Fire;
    Math::Vector3 position{};
    Math::Quaternion rotation{};
    Scene::SceneObjectId attachTo = 0;
    Math::Vector3 localOffset{};
    float duration = -1.0f;
    int loop = -1;
    float intensity = 1.0f;
    float scale = 1.0f;
    float startDelay = 0.0f;
};

struct VfxSequenceStep final {
    VfxEffectType type = VfxEffectType::Fire;
    float delay = 0.0f;
    Math::Vector3 offset{};
    float duration = -1.0f;
    int loop = 0;
    float intensity = 1.0f;
    float scale = 1.0f;
};

struct VfxSequenceDesc final {
    std::span<const VfxSequenceStep> steps{};
    Math::Vector3 position{};
    Math::Quaternion rotation{};
    Scene::SceneObjectId attachTo = 0;
    Math::Vector3 localOffset{};
};

struct VfxLight final {
    Math::Vector3 position{};
    Math::Vector3 color{1.0f, 1.0f, 1.0f};
    float intensity = 0.0f;
    float range = 1.0f;
};

struct ParticleRenderBatch final {
    VfxEffectId effectId = 0;
    ParticleBlendMode blendMode = ParticleBlendMode::Alpha;
    std::uint32_t firstInstance = 0;
    std::uint32_t instanceCount = 0;
};

struct GpuParticleEffectFrame final {
    VfxEffectId effectId = 0;
    std::uint32_t capacity = 0;
    ParticleSimulationParams simulation{};
    ParticleBlendMode blendMode = ParticleBlendMode::Alpha;
    bool reset = false;
    bool visible = true;
    std::uint32_t aliveCount = 0;
    std::size_t spawnOffset = 0;
    std::size_t spawnCount = 0;
};

struct VfxFrame final {
    float timeSeconds = 0.0f;
    float deltaSeconds = 0.0f;
    std::vector<ParticleInstance> instances{};
    std::vector<ParticleRenderBatch> batches{};
    std::vector<ParticleSpawn> gpuSpawns{};
    std::vector<GpuParticleEffectFrame> gpuEffects{};
    std::vector<VfxLight> lights{};
};

struct VfxMetrics final {
    std::size_t activeEffects = 0;
    std::size_t activeSequences = 0;
    std::size_t activeParticles = 0;
    std::size_t cpuParticles = 0;
    std::size_t gpuParticles = 0;
    std::size_t culledEffects = 0;
    std::uint64_t spawnedEffects = 0;
    std::uint64_t reusedEffectSlots = 0;
    std::uint64_t spawnedParticles = 0;
    std::uint64_t recycledParticles = 0;
    double cpuUpdateMilliseconds = 0.0;
};

// Owns a bounded effect pool, preset definitions, timed sequences, attachment
// resolution, LOD, and per-frame render data. No Vulkan types are exposed here.
class VfxManager final {
public:
    static constexpr std::size_t kMaximumEffects = 32;
    static constexpr std::size_t kMaximumSequenceSteps = 64;

    bool Initialize(const VfxQualityProfile& profile = {});
    void Shutdown() noexcept;

    VfxEffectId Spawn(const VfxSpawnDesc& desc);
    VfxEffectId SpawnExplosion(const Math::Vector3& position,
                               Scene::SceneObjectId attachTo = 0,
                               const Math::Vector3& localOffset = {},
                               float scale = 1.0f,
                               float intensity = 1.0f);
    VfxEffectId SpawnExplosion(const VfxSpawnDesc& desc);
    VfxEffectId SpawnSequence(const VfxSequenceDesc& desc);
    bool Stop(VfxEffectId id, bool clearParticles = false) noexcept;
    bool SetPaused(VfxEffectId id, bool paused) noexcept;
    bool Attach(VfxEffectId id, Scene::SceneObjectId objectId,
                const Math::Vector3& localOffset) noexcept;
    void StopAll(bool clearParticles = true) noexcept;
    void SetQualityProfile(const VfxQualityProfile& profile) noexcept;

    void Update(double deltaSeconds, const Scene::SceneGraph* graph,
                const VfxView& view) noexcept;
    const VfxFrame& BuildFrame();

    const VfxQualityProfile& QualityProfile() const noexcept { return profile_; }
    const VfxMetrics& Metrics() const noexcept { return metrics_; }
    std::size_t ActiveEffectCount() const noexcept;
    std::size_t ActiveSequenceCount() const noexcept;
    bool IsPlaying(VfxEffectId id) const noexcept;
    bool IsActive(VfxEffectId id) const noexcept;
    VfxEffectType EffectType(VfxEffectId id) const noexcept;
    std::size_t EffectAliveCount(VfxEffectId id) const noexcept;
    int EffectLod(VfxEffectId id) const noexcept;
    Math::Vector3 EffectPosition(VfxEffectId id) const noexcept;
    Math::Quaternion EffectRotation(VfxEffectId id) const noexcept;
    std::size_t EffectCapacity(VfxEffectId id) const noexcept;
    const ParticleSystem* EffectParticles(VfxEffectId id) const noexcept;
    ParticleEmitterConfig PresetConfig(VfxEffectType type) const noexcept;

private:
    struct EffectSlot final {
        VfxEffectId id = 0;
        VfxEffectId groupId = 0;
        VfxEffectType type = VfxEffectType::Fire;
        ParticleSystem particles{};
        Math::Vector3 position{};
        Math::Quaternion rotation{};
        Math::Quaternion localRotation{};
        Scene::SceneObjectId attachTo = 0;
        Math::Vector3 localOffset{};
        Math::Vector3 sequenceOffset{};
        float age = 0.0f;
        float duration = 0.0f;
        float intensity = 1.0f;
        float scale = 1.0f;
        float emissionScale = 1.0f;
        int lod = 0;
        std::uint32_t uses = 0;
        bool active = false;
        bool sequence = false;
        bool paused = false;
        bool loop = false;
        bool gpu = false;
    };

    struct ScheduledStep final {
        VfxEffectId groupId = 0;
        VfxSequenceStep step{};
        float remaining = 0.0f;
        bool active = false;
    };

    static ParticleEmitterConfig MakePreset(VfxEffectType type) noexcept;
    VfxEffectId AllocateEffectSlot(VfxEffectType type, VfxEffectId groupId);
    VfxEffectId SpawnInternal(const VfxSpawnDesc& desc, VfxEffectId groupId);
    void DeactivateSlot(EffectSlot& slot) noexcept;
    EffectSlot* FindSlot(VfxEffectId id) noexcept;
    const EffectSlot* FindSlot(VfxEffectId id) const noexcept;
    static Math::Vector3 ResolveAttachedPosition(const EffectSlot& slot,
                                                   const Scene::SceneGraph* graph) noexcept;
    std::size_t AliveParticleTotal() const noexcept;
    void ScheduleStep(VfxEffectId groupId, const VfxSequenceStep& step) noexcept;

    VfxQualityProfile profile_{};
    std::array<EffectSlot, kMaximumEffects> effects_{};
    std::array<ScheduledStep, kMaximumSequenceSteps> scheduledSteps_{};
    VfxFrame frame_{};
    VfxMetrics metrics_{};
    VfxView lastView_{};
    float timeSeconds_ = 0.0f;
    float lastDeltaSeconds_ = 0.0f;
    VfxEffectId nextEffectId_ = 1;
    std::uint64_t spawnedEffects_ = 0;
    std::uint64_t reusedEffectSlots_ = 0;
    bool initialized_ = false;
};

}  // namespace EnginePreview::EngineCore::VFX