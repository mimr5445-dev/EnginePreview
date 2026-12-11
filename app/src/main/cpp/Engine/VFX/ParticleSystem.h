#pragma once

#include "Engine/Core/Math/Quaternion.h"
#include "Engine/Core/Math/Vector3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace EnginePreview::EngineCore::VFX {

enum class ParticleBlendMode : std::uint8_t {
    Alpha,
    Additive,
};

enum class ParticleSimulationMode : std::uint8_t {
    Cpu,
    Gpu,
};

enum class EmitterShape : std::uint8_t {
    Point,
    Sphere,
    Box,
    Cone,
};

enum class ParticleTexture : std::uint8_t {
    SoftCircle = 0,
    Smoke = 1,
    Flame = 2,
    Dust = 3,
    Spark = 4,
    Fog = 5,
    Flash = 6,
    Ring = 7,
    Count = 8,
};

struct FloatRange final {
    float min = 0.0f;
    float max = 1.0f;
};

struct ParticleEmitterConfig final {
    std::size_t capacity = 512;
    float emissionRate = 60.0f;
    float duration = 2.0f;
    bool loop = true;
    float startDelay = 0.0f;
    EmitterShape shape = EmitterShape::Point;
    float radius = 0.35f;
    float height = 0.5f;
    Math::Vector3 direction{0.0f, 1.0f, 0.0f};
    float spreadRadians = 0.35f;
    FloatRange lifetime{0.6f, 1.4f};
    FloatRange speed{0.5f, 2.0f};
    FloatRange size{0.2f, 0.45f};
    float endSizeScale = 1.4f;
    Math::Vector3 startColor{1.0f, 0.7f, 0.25f};
    Math::Vector3 endColor{0.35f, 0.08f, 0.02f};
    float startAlpha = 1.0f;
    float endAlpha = 0.0f;
    Math::Vector3 gravity{0.0f, -9.8f, 0.0f};
    Math::Vector3 wind{0.0f, 0.0f, 0.0f};
    float drag = 0.25f;
    float turbulence = 0.0f;
    FloatRange rotation{0.0f, 0.0f};
    FloatRange angularVelocity{0.0f, 0.0f};
    float glow = 0.0f;
    float stretch = 0.0f;
    bool alignToVelocity = false;
    ParticleBlendMode blendMode = ParticleBlendMode::Alpha;
    ParticleSimulationMode simulation = ParticleSimulationMode::Cpu;
    ParticleTexture texture = ParticleTexture::SoftCircle;
    float lodNearDistance = 12.0f;
    float lodFarDistance = 55.0f;
};

// The layout deliberately matches the GPU storage-buffer structure. Each
// logical vec4 lane is tightly packed to 16 bytes so CPU and Vulkan share the
// same spawn/state representation.
struct alignas(16) Particle final {
    Math::Vector3 position{};
    float age = 0.0f;
    Math::Vector3 velocity{};
    float lifetime = 1.0f;
    Math::Vector3 startColor{};
    float startSize = 0.1f;
    Math::Vector3 endColor{};
    float endSize = 0.1f;
    float startAlpha = 1.0f;
    float endAlpha = 0.0f;
    float rotation = 0.0f;
    float angularVelocity = 0.0f;
    float textureIndex = 0.0f;
    float seed = 0.0f;
    float glow = 0.0f;
    float stretch = 0.0f;
};
static_assert(sizeof(Particle) == 96, "Particle must match the Vulkan storage layout.");
static_assert(offsetof(Particle, position) == 0);
static_assert(offsetof(Particle, velocity) == 16);
static_assert(offsetof(Particle, startColor) == 32);
static_assert(offsetof(Particle, endColor) == 48);
static_assert(offsetof(Particle, startAlpha) == 64);
static_assert(offsetof(Particle, textureIndex) == 80);

struct alignas(16) ParticleInstance final {
    std::array<float, 4> positionSize{};
    std::array<float, 4> colorAlpha{};
    std::array<float, 4> rotationTexture{};
};
static_assert(sizeof(ParticleInstance) == 48);

struct alignas(16) ParticleSimulationParams final {
    std::array<float, 4> gravityDrag{};
    std::array<float, 4> windTurbulence{};
    std::array<float, 4> step{};  // deltaSeconds, timeSeconds, capacity, unused
};
static_assert(sizeof(ParticleSimulationParams) == 48);

struct ParticleSpawn final {
    std::uint32_t slot = 0;
    std::uint32_t padding[3]{};
    Particle particle{};
};

// Fixed-capacity slot pool. Alive and free indices are kept in contiguous
// storage so updates/rendering do not allocate and retired slots are reused.
class ParticlePool final {
public:
    void Reserve(std::size_t capacity);
    void Clear() noexcept;

    std::uint32_t Allocate() noexcept;
    bool Release(std::uint32_t slot) noexcept;

    std::size_t Capacity() const noexcept { return particles_.size(); }
    std::size_t AliveCount() const noexcept { return aliveSlots_.size(); }
    bool IsAlive(std::uint32_t slot) const noexcept;
    Particle& At(std::uint32_t slot) noexcept { return particles_[slot]; }
    const Particle& At(std::uint32_t slot) const noexcept { return particles_[slot]; }
    std::span<const std::uint32_t> AliveSlots() const noexcept {
        return {aliveSlots_.data(), aliveSlots_.size()};
    }

    std::uint64_t AllocationCount() const noexcept { return allocationCount_; }
    std::uint64_t ReuseCount() const noexcept { return reuseCount_; }
    std::uint64_t RecycledCount() const noexcept { return recycledCount_; }

private:
    std::vector<Particle> particles_{};
    std::vector<std::uint32_t> freeSlots_{};
    std::vector<std::uint32_t> aliveSlots_{};
    std::vector<std::uint32_t> aliveIndices_{};
    std::vector<std::uint8_t> used_{};
    std::uint64_t allocationCount_ = 0;
    std::uint64_t reuseCount_ = 0;
    std::uint64_t recycledCount_ = 0;
};

// Reusable emitter with fixed-capacity storage. CPU simulation updates the
// same Particle records that the Vulkan compute path consumes, allowing an
// effect to switch backend without changing its public configuration.
class ParticleSystem final {
public:
    void Reserve(std::size_t capacity);
    void Configure(const ParticleEmitterConfig& config) noexcept;
    void SetTransform(const Math::Vector3& position,
                      const Math::Quaternion& rotation = Math::Quaternion::Identity()) noexcept;
    void SetEmissionScale(float scale) noexcept;
    // Maximum number of new particles this emitter may spawn on its next
    // Update. VfxManager uses this to enforce the shared particle budget.
    void SetSpawnBudget(std::size_t count) noexcept { spawnBudget_ = count; }
    void SetPaused(bool paused) noexcept { paused_ = paused; }
    void Play() noexcept;
    void Stop(bool clearParticles = false) noexcept;
    void EmitBurst(std::size_t count) noexcept;

    void Update(double deltaSeconds) noexcept;

    const ParticleEmitterConfig& Config() const noexcept { return config_; }
    std::size_t Capacity() const noexcept { return pool_.Capacity(); }
    std::size_t AliveCount() const noexcept { return pool_.AliveCount(); }
    bool IsPaused() const noexcept { return paused_; }
    bool IsPlaying() const noexcept { return playing_; }
    bool IsFinished() const noexcept {
        return !playing_ && pool_.AliveCount() == 0;
    }
    float Age() const noexcept { return age_; }
    float EffectTime() const noexcept { return effectTime_; }
    const ParticlePool& Pool() const noexcept { return pool_; }
    ParticlePool& Pool() noexcept { return pool_; }

    // CPU path: writes billboard instances into caller-owned contiguous storage.
    std::size_t AppendInstances(std::span<ParticleInstance> destination,
                                const Math::Vector3& cameraRight,
                                const Math::Vector3& cameraUp) const noexcept;
    // GPU path: newly spawned slots since the previous call.
    std::span<const ParticleSpawn> GpuSpawns() const noexcept {
        return {gpuSpawns_.data(), gpuSpawns_.size()};
    }
    void ClearGpuSpawns() noexcept { gpuSpawns_.clear(); }
    bool ConsumeGpuReset() noexcept {
        const bool reset = gpuReset_;
        gpuReset_ = false;
        return reset;
    }

private:
    float Random(float min, float max) noexcept;
    Math::Vector3 RandomUnitVector() noexcept;
    void SpawnOne() noexcept;
    void RetireSlot(std::uint32_t slot) noexcept;

    ParticleEmitterConfig config_{};
    ParticlePool pool_{};
    Math::Vector3 position_{};
    Math::Quaternion rotation_{};
    float emissionScale_ = 1.0f;
    float age_ = 0.0f;
    float effectTime_ = 0.0f;
    float cycleTime_ = 0.0f;
    float emissionAccumulator_ = 0.0f;
    std::uint32_t randomState_ = 0x9e3779b9u;
    std::vector<ParticleSpawn> gpuSpawns_{};
    std::size_t pendingBurst_ = 0;
    std::size_t spawnBudget_ = std::numeric_limits<std::size_t>::max();
    bool playing_ = false;
    bool paused_ = false;
    bool emitting_ = false;
    bool gpuReset_ = false;
};

}  // namespace EnginePreview::EngineCore::VFX