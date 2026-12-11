#include "Engine/VFX/ParticleSystem.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace EnginePreview::EngineCore::VFX {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;

}  // namespace

void ParticlePool::Reserve(std::size_t capacity) {
    if (capacity <= particles_.size()) {
        return;
    }
    const std::size_t oldCapacity = particles_.size();
    particles_.resize(capacity);
    aliveIndices_.resize(capacity, std::numeric_limits<std::uint32_t>::max());
    used_.resize(capacity, 0u);
    freeSlots_.reserve(capacity);
    aliveSlots_.reserve(capacity);
    for (std::size_t index = oldCapacity; index < capacity; ++index) {
        freeSlots_.push_back(static_cast<std::uint32_t>(capacity - 1u -
                                                        (index - oldCapacity)));
    }
}

void ParticlePool::Clear() noexcept {
    for (const std::uint32_t slot : aliveSlots_) {
        aliveIndices_[slot] = std::numeric_limits<std::uint32_t>::max();
        freeSlots_.push_back(slot);
    }
    aliveSlots_.clear();
}

std::uint32_t ParticlePool::Allocate() noexcept {
    if (freeSlots_.empty()) {
        return std::numeric_limits<std::uint32_t>::max();
    }
    const std::uint32_t slot = freeSlots_.back();
    freeSlots_.pop_back();
    aliveIndices_[slot] = static_cast<std::uint32_t>(aliveSlots_.size());
    aliveSlots_.push_back(slot);
    particles_[slot] = Particle{};
    ++allocationCount_;
    if (used_[slot] != 0u) {
        ++reuseCount_;
    }
    used_[slot] = 1u;
    return slot;
}

bool ParticlePool::Release(std::uint32_t slot) noexcept {
    if (slot >= particles_.size()) {
        return false;
    }
    const std::uint32_t aliveIndex = aliveIndices_[slot];
    if (aliveIndex >= aliveSlots_.size() || aliveSlots_[aliveIndex] != slot) {
        return false;
    }
    const std::uint32_t lastSlot = aliveSlots_.back();
    aliveSlots_[aliveIndex] = lastSlot;
    aliveIndices_[lastSlot] = aliveIndex;
    aliveSlots_.pop_back();
    aliveIndices_[slot] = std::numeric_limits<std::uint32_t>::max();
    freeSlots_.push_back(slot);
    ++recycledCount_;
    return true;
}

bool ParticlePool::IsAlive(std::uint32_t slot) const noexcept {
    if (slot >= aliveIndices_.size()) {
        return false;
    }
    const std::uint32_t aliveIndex = aliveIndices_[slot];
    return aliveIndex < aliveSlots_.size() && aliveSlots_[aliveIndex] == slot;
}

void ParticleSystem::Reserve(std::size_t capacity) {
    pool_.Reserve(capacity);
    gpuSpawns_.reserve(capacity);
}

void ParticleSystem::Configure(const ParticleEmitterConfig& config) noexcept {
    config_ = config;
    config_.capacity = std::min(config_.capacity, pool_.Capacity());
    if (config_.capacity == 0u) {
        config_.capacity = pool_.Capacity();
    }
    config_.emissionRate = std::max(0.0f, config_.emissionRate);
    config_.duration = std::max(0.0f, config_.duration);
    config_.startDelay = std::max(0.0f, config_.startDelay);
    config_.spreadRadians = std::clamp(config_.spreadRadians, 0.0f, kPi);
    pool_.Clear();
    gpuSpawns_.clear();
    age_ = 0.0f;
    effectTime_ = 0.0f;
    cycleTime_ = 0.0f;
    emissionAccumulator_ = 0.0f;
    emissionScale_ = 1.0f;
    pendingBurst_ = 0;
    spawnBudget_ = std::numeric_limits<std::size_t>::max();
    playing_ = true;
    paused_ = false;
    emitting_ = true;
    gpuReset_ = true;
    randomState_ = 0x9e3779b9u ^ static_cast<std::uint32_t>(config_.capacity * 2654435761u);
}

void ParticleSystem::SetTransform(const Math::Vector3& position,
                                  const Math::Quaternion& rotation) noexcept {
    position_ = position;
    rotation_ = rotation;
}

void ParticleSystem::SetEmissionScale(float scale) noexcept {
    emissionScale_ = std::isfinite(scale) ? std::max(0.0f, scale) : 1.0f;
}

void ParticleSystem::Play() noexcept {
    if (pool_.Capacity() == 0u) {
        return;
    }
    pool_.Clear();
    gpuSpawns_.clear();
    gpuReset_ = true;
    age_ = 0.0f;
    effectTime_ = 0.0f;
    cycleTime_ = 0.0f;
    emissionAccumulator_ = 0.0f;
    pendingBurst_ = 0;
    spawnBudget_ = std::numeric_limits<std::size_t>::max();
    playing_ = true;
    paused_ = false;
    emitting_ = true;
}

void ParticleSystem::Stop(bool clearParticles) noexcept {
    playing_ = false;
    emitting_ = false;
    pendingBurst_ = 0;
    if (clearParticles) {
        pool_.Clear();
        gpuSpawns_.clear();
        gpuReset_ = true;
    }
}

float ParticleSystem::Random(float min, float max) noexcept {
    randomState_ ^= randomState_ << 13u;
    randomState_ ^= randomState_ >> 17u;
    randomState_ ^= randomState_ << 5u;
    const float unit = static_cast<float>(randomState_ & 0x00ffffffu) /
                       static_cast<float>(0x01000000u);
    return min + (max - min) * unit;
}

Math::Vector3 ParticleSystem::RandomUnitVector() noexcept {
    const float z = Random(-1.0f, 1.0f);
    const float angle = Random(0.0f, kTwoPi);
    const float radial = std::sqrt(std::max(0.0f, 1.0f - z * z));
    return {radial * std::cos(angle), radial * std::sin(angle), z};
}

void ParticleSystem::SpawnOne() noexcept {
    if (pool_.AliveCount() >= config_.capacity) {
        return;
    }
    const std::uint32_t slot = pool_.Allocate();
    if (slot == std::numeric_limits<std::uint32_t>::max()) {
        return;
    }
    Particle& particle = pool_.At(slot);

    Math::Vector3 localPosition{};
    if (config_.shape == EmitterShape::Sphere) {
        localPosition = RandomUnitVector() * config_.radius;
    } else if (config_.shape == EmitterShape::Box) {
        localPosition = {Random(-config_.radius, config_.radius),
                         Random(0.0f, config_.height),
                         Random(-config_.radius, config_.radius)};
    } else if (config_.shape == EmitterShape::Cone) {
        const float radius = config_.radius * std::sqrt(Random(0.0f, 1.0f));
        const float angle = Random(0.0f, kTwoPi);
        localPosition = {radius * std::cos(angle), 0.0f, radius * std::sin(angle)};
    }

    Math::Vector3 direction = config_.direction.Normalized();
    if (direction.LengthSquared() < 0.5f) {
        direction = {0.0f, 1.0f, 0.0f};
    }
    if (config_.spreadRadians > 0.0001f) {
        const Math::Vector3 tangent = std::abs(direction.y) < 0.95f
            ? direction.Cross({0.0f, 1.0f, 0.0f}).Normalized()
            : direction.Cross({1.0f, 0.0f, 0.0f}).Normalized();
        const Math::Vector3 bitangent = direction.Cross(tangent).Normalized();
        const float cosTheta = std::cos(config_.spreadRadians);
        const float z = Random(cosTheta, 1.0f);
        const float radial = std::sqrt(std::max(0.0f, 1.0f - z * z));
        const float phi = Random(0.0f, kTwoPi);
        direction = (tangent * (radial * std::cos(phi)) +
                     bitangent * (radial * std::sin(phi)) + direction * z).Normalized();
    }

    const float lifetime = std::max(0.01f, Random(config_.lifetime.min, config_.lifetime.max));
    const float size = std::max(0.001f, Random(config_.size.min, config_.size.max));
    particle.position = position_ + rotation_.Rotate(localPosition);
    particle.velocity = rotation_.Rotate(direction) *
                        std::max(0.0f, Random(config_.speed.min, config_.speed.max));
    particle.age = 0.0f;
    particle.lifetime = lifetime;
    particle.startColor = config_.startColor;
    particle.endColor = config_.endColor;
    particle.startSize = size;
    particle.endSize = size * std::max(0.0f, config_.endSizeScale);
    particle.startAlpha = config_.startAlpha;
    particle.endAlpha = config_.endAlpha;
    particle.rotation = Random(config_.rotation.min, config_.rotation.max);
    particle.angularVelocity = Random(config_.angularVelocity.min,
                                      config_.angularVelocity.max);
    particle.textureIndex = static_cast<float>(config_.texture);
    particle.seed = Random(0.0f, 1000.0f);
    particle.glow = config_.glow;
    particle.stretch = config_.stretch;

    if (config_.simulation == ParticleSimulationMode::Gpu) {
        gpuSpawns_.push_back({slot, {}, particle});
    }
}

void ParticleSystem::EmitBurst(std::size_t count) noexcept {
    if (pool_.Capacity() == 0u || count == 0u) {
        return;
    }
    // Bursts requested before the emitter's start delay are held until the
    // same update tick that opens the emission window.
    if (effectTime_ < config_.startDelay) {
        const std::size_t bounded = std::min(count, config_.capacity);
        pendingBurst_ = std::min(config_.capacity, pendingBurst_ + bounded);
        return;
    }
    const std::size_t available = config_.capacity > pool_.AliveCount()
        ? config_.capacity - pool_.AliveCount() : 0u;
    const std::size_t spawnCount = std::min(count, available);
    for (std::size_t index = 0; index < spawnCount; ++index) {
        SpawnOne();
    }
}

void ParticleSystem::RetireSlot(std::uint32_t slot) noexcept {
    pool_.Release(slot);
}

void ParticleSystem::Update(double deltaSeconds) noexcept {
    if (paused_ || pool_.Capacity() == 0u || !std::isfinite(deltaSeconds) ||
        deltaSeconds <= 0.0) {
        return;
    }
    const float delta = static_cast<float>(std::min(deltaSeconds, 0.05));
    effectTime_ += delta;
    if (effectTime_ < config_.startDelay) {
        return;
    }
    age_ += delta;

    std::size_t spawnedThisUpdate = 0;
    const auto spawnOneBudgeted = [&]() {
        if (spawnedThisUpdate >= spawnBudget_) {
            return false;
        }
        SpawnOne();
        ++spawnedThisUpdate;
        return true;
    };

    if (pendingBurst_ > 0u) {
        const std::size_t available = config_.capacity > pool_.AliveCount()
            ? config_.capacity - pool_.AliveCount() : 0u;
        const std::size_t requested = std::min(pendingBurst_, available);
        std::size_t spawned = 0;
        while (spawned < requested && spawnOneBudgeted()) {
            ++spawned;
        }
        pendingBurst_ -= spawned;
    }

    if (playing_ && emitting_) {
        if (config_.duration > 0.0f) {
            cycleTime_ += delta;
            while (cycleTime_ >= config_.duration) {
                cycleTime_ -= config_.duration;
                if (!config_.loop) {
                    playing_ = false;
                    emitting_ = false;
                    break;
                }
            }
        }
        if (emitting_) {
            emissionAccumulator_ += config_.emissionRate * emissionScale_ * delta;
            const float maxAccumulated = static_cast<float>(config_.capacity) + 1.0f;
            emissionAccumulator_ = std::min(emissionAccumulator_, maxAccumulated);
            while (emissionAccumulator_ >= 1.0f &&
                   pool_.AliveCount() < config_.capacity &&
                   spawnedThisUpdate < spawnBudget_) {
                SpawnOne();
                ++spawnedThisUpdate;
                emissionAccumulator_ -= 1.0f;
            }
        }
    }

    const bool simulateOnCpu = config_.simulation == ParticleSimulationMode::Cpu;
    const float drag = std::max(0.0f, config_.drag);
    const float turbulence = std::max(0.0f, config_.turbulence);
    for (std::size_t index = 0; index < pool_.AliveSlots().size();) {
        const std::uint32_t slot = pool_.AliveSlots()[index];
        Particle& particle = pool_.At(slot);
        particle.age += delta;
        if (particle.age >= particle.lifetime) {
            RetireSlot(slot);
            continue;
        }
        if (simulateOnCpu) {
            particle.velocity += (config_.gravity + config_.wind) * delta;
            if (turbulence > 0.0f) {
                const float phase = particle.seed + particle.age * 2.7f;
                const Math::Vector3 noise{
                    std::sin(phase * 1.7f),
                    std::cos(phase * 2.3f + 1.7f),
                    std::sin(phase * 1.3f + 3.1f),
                };
                particle.velocity += noise * (turbulence * delta);
            }
            const float damping = 1.0f / (1.0f + drag * delta);
            particle.velocity *= damping;
            particle.position += particle.velocity * delta;
            particle.rotation += particle.angularVelocity * delta;
        }
        ++index;
    }
}

std::size_t ParticleSystem::AppendInstances(
    std::span<ParticleInstance> destination,
    const Math::Vector3& cameraRight,
    const Math::Vector3& cameraUp) const noexcept {
    std::size_t written = 0;
    for (const std::uint32_t slot : pool_.AliveSlots()) {
        if (written >= destination.size()) {
            break;
        }
        const Particle& particle = pool_.At(slot);
        const float t = std::clamp(particle.age / particle.lifetime, 0.0f, 1.0f);
        const float size = particle.startSize + (particle.endSize - particle.startSize) * t;
        const Math::Vector3 color = particle.startColor +
                                    (particle.endColor - particle.startColor) * t;
        const float alpha = particle.startAlpha +
                            (particle.endAlpha - particle.startAlpha) * t;
        float rotation = particle.rotation;
        if (config_.alignToVelocity && particle.stretch > 0.0f) {
            const float screenX = particle.velocity.Dot(cameraRight);
            const float screenY = particle.velocity.Dot(cameraUp);
            if (screenX * screenX + screenY * screenY > 1.0e-6f) {
                rotation = std::atan2(-screenX, screenY);
            }
        }
        ParticleInstance& instance = destination[written++];
        instance.positionSize = {particle.position.x, particle.position.y,
                                 particle.position.z, size};
        instance.colorAlpha = {color.x, color.y, color.z, alpha};
        instance.rotationTexture = {rotation, particle.textureIndex,
                                    particle.glow, particle.stretch};
    }
    return written;
}

}  // namespace EnginePreview::EngineCore::VFX