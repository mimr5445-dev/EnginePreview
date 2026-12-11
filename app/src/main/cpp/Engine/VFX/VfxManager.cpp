#include "Engine/VFX/VfxManager.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace EnginePreview::EngineCore::VFX {
namespace {

constexpr float kPi = 3.14159265358979323846f;

float Saturate(float value) noexcept {
    return std::clamp(value, 0.0f, 1.0f);
}

float SafeScale(float value, float fallback = 1.0f) noexcept {
    return std::isfinite(value) ? std::clamp(value, 0.01f, 100.0f) : fallback;
}

ParticleEmitterConfig MakeFire() noexcept {
    ParticleEmitterConfig config{};
    config.capacity = 384;
    config.emissionRate = 105.0f;
    config.duration = 2.0f;
    config.loop = true;
    config.shape = EmitterShape::Cone;
    config.radius = 0.34f;
    config.direction = {0.0f, 1.0f, 0.0f};
    config.spreadRadians = 0.30f;
    config.lifetime = {0.45f, 1.05f};
    config.speed = {1.2f, 2.6f};
    config.size = {0.32f, 0.62f};
    config.endSizeScale = 0.38f;
    config.startColor = {1.0f, 0.58f, 0.09f};
    config.endColor = {0.55f, 0.025f, 0.002f};
    config.startAlpha = 0.92f;
    config.endAlpha = 0.0f;
    config.gravity = {0.0f, 0.35f, 0.0f};
    config.wind = {0.12f, 0.0f, 0.02f};
    config.drag = 0.55f;
    config.turbulence = 0.65f;
    config.rotation = {0.0f, kPi};
    config.angularVelocity = {-1.4f, 1.4f};
    config.glow = 0.85f;
    config.blendMode = ParticleBlendMode::Additive;
    config.texture = ParticleTexture::Flame;
    config.simulation = ParticleSimulationMode::Gpu;
    return config;
}

ParticleEmitterConfig MakeSmoke(bool heavy) noexcept {
    ParticleEmitterConfig config{};
    config.capacity = heavy ? 448 : 320;
    config.emissionRate = heavy ? 38.0f : 24.0f;
    config.duration = 3.0f;
    config.loop = true;
    config.shape = EmitterShape::Sphere;
    config.radius = heavy ? 0.46f : 0.30f;
    config.direction = {0.0f, 1.0f, 0.0f};
    config.spreadRadians = heavy ? 0.55f : 0.38f;
    config.lifetime = heavy ? FloatRange{2.4f, 4.6f} : FloatRange{1.8f, 3.4f};
    config.speed = heavy ? FloatRange{0.45f, 1.15f} : FloatRange{0.35f, 0.9f};
    config.size = heavy ? FloatRange{0.72f, 1.25f} : FloatRange{0.48f, 0.86f};
    config.endSizeScale = heavy ? 2.5f : 2.0f;
    config.startColor = heavy ? Math::Vector3{0.19f, 0.20f, 0.22f}
                              : Math::Vector3{0.55f, 0.58f, 0.62f};
    config.endColor = heavy ? Math::Vector3{0.055f, 0.06f, 0.07f}
                            : Math::Vector3{0.30f, 0.32f, 0.35f};
    config.startAlpha = heavy ? 0.64f : 0.25f;
    config.endAlpha = 0.0f;
    config.gravity = {0.0f, 0.22f, 0.0f};
    config.wind = {0.32f, 0.0f, 0.08f};
    config.drag = 0.42f;
    config.turbulence = heavy ? 0.42f : 0.25f;
    config.rotation = {0.0f, kPi};
    config.angularVelocity = {-0.35f, 0.35f};
    config.blendMode = ParticleBlendMode::Alpha;
    config.texture = ParticleTexture::Smoke;
    config.simulation = ParticleSimulationMode::Gpu;
    return config;
}

ParticleEmitterConfig MakeDust() noexcept {
    ParticleEmitterConfig config{};
    config.capacity = 512;
    config.emissionRate = 72.0f;
    config.duration = 2.4f;
    config.loop = true;
    config.shape = EmitterShape::Box;
    config.radius = 0.85f;
    config.height = 0.15f;
    config.direction = {0.0f, 1.0f, 0.0f};
    config.spreadRadians = 1.2f;
    config.lifetime = {1.1f, 2.4f};
    config.speed = {0.55f, 1.9f};
    config.size = {0.4f, 0.9f};
    config.endSizeScale = 2.3f;
    config.startColor = {0.56f, 0.40f, 0.22f};
    config.endColor = {0.28f, 0.23f, 0.17f};
    config.startAlpha = 0.42f;
    config.endAlpha = 0.0f;
    config.gravity = {0.0f, -0.35f, 0.0f};
    config.wind = {0.75f, 0.0f, 0.2f};
    config.drag = 0.8f;
    config.turbulence = 0.5f;
    config.rotation = {0.0f, kPi};
    config.angularVelocity = {-0.45f, 0.45f};
    config.blendMode = ParticleBlendMode::Alpha;
    config.texture = ParticleTexture::Dust;
    config.simulation = ParticleSimulationMode::Gpu;
    return config;
}

ParticleEmitterConfig MakeSparks() noexcept {
    ParticleEmitterConfig config{};
    config.capacity = 320;
    config.emissionRate = 90.0f;
    config.duration = 1.4f;
    config.loop = true;
    config.shape = EmitterShape::Cone;
    config.radius = 0.12f;
    config.direction = {0.0f, 1.0f, 0.0f};
    config.spreadRadians = 0.8f;
    config.lifetime = {0.35f, 0.95f};
    config.speed = {3.0f, 8.0f};
    config.size = {0.055f, 0.12f};
    config.endSizeScale = 0.2f;
    config.startColor = {1.0f, 0.86f, 0.38f};
    config.endColor = {1.0f, 0.18f, 0.015f};
    config.startAlpha = 1.0f;
    config.endAlpha = 0.0f;
    config.gravity = {0.0f, -9.8f, 0.0f};
    config.wind = {0.25f, 0.0f, 0.1f};
    config.drag = 0.12f;
    config.turbulence = 0.15f;
    config.rotation = {0.0f, 0.0f};
    config.angularVelocity = {0.0f, 0.0f};
    config.glow = 1.4f;
    config.stretch = 3.5f;
    config.alignToVelocity = true;
    config.blendMode = ParticleBlendMode::Additive;
    config.texture = ParticleTexture::Spark;
    config.simulation = ParticleSimulationMode::Gpu;
    return config;
}

ParticleEmitterConfig MakeFog() noexcept {
    ParticleEmitterConfig config{};
    config.capacity = 256;
    config.emissionRate = 16.0f;
    config.duration = 5.0f;
    config.loop = true;
    config.shape = EmitterShape::Box;
    config.radius = 3.0f;
    config.height = 0.25f;
    config.direction = {0.0f, 1.0f, 0.0f};
    config.spreadRadians = 0.18f;
    config.lifetime = {6.0f, 10.0f};
    config.speed = {0.08f, 0.32f};
    config.size = {2.2f, 4.2f};
    config.endSizeScale = 1.35f;
    config.startColor = {0.64f, 0.70f, 0.78f};
    config.endColor = {0.42f, 0.48f, 0.56f};
    config.startAlpha = 0.13f;
    config.endAlpha = 0.0f;
    config.gravity = {0.0f, 0.0f, 0.0f};
    config.wind = {0.18f, 0.0f, 0.06f};
    config.drag = 0.1f;
    config.turbulence = 0.08f;
    config.rotation = {0.0f, kPi};
    config.angularVelocity = {-0.08f, 0.08f};
    config.blendMode = ParticleBlendMode::Alpha;
    config.texture = ParticleTexture::Fog;
    config.simulation = ParticleSimulationMode::Gpu;
    return config;
}

ParticleEmitterConfig MakeFlash() noexcept {
    ParticleEmitterConfig config{};
    config.capacity = 8;
    config.emissionRate = 0.0f;
    config.duration = 0.38f;
    config.loop = false;
    config.shape = EmitterShape::Point;
    config.direction = {0.0f, 1.0f, 0.0f};
    config.spreadRadians = 0.0f;
    config.lifetime = {0.28f, 0.42f};
    config.speed = {0.0f, 0.0f};
    config.size = {1.8f, 2.6f};
    config.endSizeScale = 3.4f;
    config.startColor = {1.0f, 0.87f, 0.58f};
    config.endColor = {1.0f, 0.32f, 0.04f};
    config.startAlpha = 1.0f;
    config.endAlpha = 0.0f;
    config.gravity = {0.0f, 0.0f, 0.0f};
    config.drag = 0.0f;
    config.glow = 2.0f;
    config.blendMode = ParticleBlendMode::Additive;
    config.texture = ParticleTexture::Flash;
    config.simulation = ParticleSimulationMode::Cpu;
    return config;
}

ParticleEmitterConfig MakeShockwave() noexcept {
    ParticleEmitterConfig config{};
    config.capacity = 8;
    config.emissionRate = 0.0f;
    config.duration = 0.75f;
    config.loop = false;
    config.shape = EmitterShape::Point;
    config.direction = {0.0f, 1.0f, 0.0f};
    config.spreadRadians = 0.0f;
    config.lifetime = {0.55f, 0.75f};
    config.speed = {0.0f, 0.0f};
    config.size = {0.6f, 0.8f};
    config.endSizeScale = 11.0f;
    config.startColor = {1.0f, 0.66f, 0.24f};
    config.endColor = {0.5f, 0.12f, 0.02f};
    config.startAlpha = 0.85f;
    config.endAlpha = 0.0f;
    config.gravity = {0.0f, 0.0f, 0.0f};
    config.drag = 0.0f;
    config.glow = 1.1f;
    config.blendMode = ParticleBlendMode::Additive;
    config.texture = ParticleTexture::Ring;
    config.simulation = ParticleSimulationMode::Cpu;
    return config;
}

}  // namespace

bool VfxManager::Initialize(const VfxQualityProfile& profile) {
    profile_ = profile;
    profile_.maxActiveEffects = std::clamp<std::size_t>(profile_.maxActiveEffects, 1u,
                                                       kMaximumEffects);
    profile_.perEffectCapacity = std::clamp<std::size_t>(profile_.perEffectCapacity, 8u, 4096u);
    profile_.maxTotalParticles = std::clamp<std::size_t>(profile_.maxTotalParticles, 64u, 65536u);
    profile_.emissionScale = std::clamp(profile_.emissionScale, 0.05f, 4.0f);
    profile_.lodNearDistance = std::max(0.1f, profile_.lodNearDistance);
    profile_.lodFarDistance = std::max(profile_.lodNearDistance + 0.1f,
                                       profile_.lodFarDistance);
    profile_.lodMediumScale = Saturate(profile_.lodMediumScale);
    profile_.lodFarScale = Saturate(profile_.lodFarScale);
    for (std::size_t index = 0; index < effects_.size(); ++index) {
        EffectSlot& slot = effects_[index];
        slot = EffectSlot{};
        if (index < profile_.maxActiveEffects) {
            slot.particles.Reserve(profile_.perEffectCapacity);
        }
    }
    for (ScheduledStep& step : scheduledSteps_) {
        step = ScheduledStep{};
    }
    frame_ = VfxFrame{};
    frame_.instances.reserve(profile_.maxTotalParticles + 64u);
    frame_.batches.reserve(profile_.maxActiveEffects);
    frame_.gpuSpawns.reserve(profile_.maxTotalParticles + 64u);
    frame_.gpuEffects.reserve(profile_.maxActiveEffects);
    frame_.lights.reserve(8u);
    metrics_ = VfxMetrics{};
    timeSeconds_ = 0.0f;
    lastDeltaSeconds_ = 0.0f;
    nextEffectId_ = 1;
    spawnedEffects_ = 0;
    reusedEffectSlots_ = 0;
    initialized_ = true;
    return true;
}

void VfxManager::Shutdown() noexcept {
    StopAll(true);
    initialized_ = false;
}

ParticleEmitterConfig VfxManager::MakePreset(VfxEffectType type) noexcept {
    switch (type) {
        case VfxEffectType::Fire: return MakeFire();
        case VfxEffectType::SmokeHeavy: return MakeSmoke(true);
        case VfxEffectType::SmokeLight: return MakeSmoke(false);
        case VfxEffectType::Dust: return MakeDust();
        case VfxEffectType::Sparks: return MakeSparks();
        case VfxEffectType::Fog: return MakeFog();
        case VfxEffectType::Flash: return MakeFlash();
        case VfxEffectType::Shockwave: return MakeShockwave();
        case VfxEffectType::Explosion:
        case VfxEffectType::Count:
            break;
    }
    return {};
}

VfxManager::EffectSlot* VfxManager::FindSlot(VfxEffectId id) noexcept {
    if (id == 0) {
        return nullptr;
    }
    for (EffectSlot& slot : effects_) {
        if (slot.active && slot.id == id) {
            return &slot;
        }
    }
    return nullptr;
}

const VfxManager::EffectSlot* VfxManager::FindSlot(VfxEffectId id) const noexcept {
    if (id == 0) {
        return nullptr;
    }
    for (const EffectSlot& slot : effects_) {
        if (slot.active && slot.id == id) {
            return &slot;
        }
    }
    return nullptr;
}

VfxEffectId VfxManager::AllocateEffectSlot(VfxEffectType type, VfxEffectId groupId) {
    for (std::size_t index = 0; index < profile_.maxActiveEffects; ++index) {
        EffectSlot& slot = effects_[index];
        if (slot.active) {
            continue;
        }
        if (slot.particles.Capacity() < profile_.perEffectCapacity) {
            try {
                slot.particles.Reserve(profile_.perEffectCapacity);
            } catch (...) {
                if (slot.particles.Capacity() == 0u) {
                    continue;
                }
            }
        }
        if (slot.uses > 0u) {
            ++reusedEffectSlots_;
        }
        ++slot.uses;
        const std::uint32_t uses = slot.uses;
        slot.id = nextEffectId_++;
        slot.groupId = groupId == 0 ? slot.id : groupId;
        slot.type = type;
        slot.position = {};
        slot.rotation = {};
        slot.localRotation = {};
        slot.attachTo = 0;
        slot.localOffset = {};
        slot.sequenceOffset = {};
        slot.age = 0.0f;
        slot.duration = 0.0f;
        slot.intensity = 1.0f;
        slot.scale = 1.0f;
        slot.emissionScale = 1.0f;
        slot.lod = 0;
        slot.uses = uses;
        slot.active = true;
        slot.sequence = false;
        slot.paused = false;
        slot.loop = false;
        slot.gpu = false;
        return slot.id;
    }
    return 0;
}

VfxEffectId VfxManager::Spawn(const VfxSpawnDesc& desc) {
    if (!initialized_ || desc.type == VfxEffectType::Count) {
        return 0;
    }
    if (desc.type == VfxEffectType::Explosion) {
        return SpawnExplosion(desc);
    }
    return SpawnInternal(desc, 0);
}

VfxEffectId VfxManager::SpawnInternal(const VfxSpawnDesc& desc, VfxEffectId groupId) {
    if (desc.type == VfxEffectType::Count || desc.type == VfxEffectType::Explosion) {
        return 0;
    }
    const VfxEffectId id = AllocateEffectSlot(desc.type, groupId);
    if (id == 0) {
        return 0;
    }
    EffectSlot* found = FindSlot(id);
    if (found == nullptr) {
        return 0;
    }
    EffectSlot& slot = *found;
    slot.position = desc.position;
    slot.rotation = desc.rotation;
    slot.localRotation = desc.rotation;
    slot.attachTo = desc.attachTo;
    slot.localOffset = desc.localOffset;
    slot.sequenceOffset = {};
    slot.intensity = SafeScale(desc.intensity);
    slot.scale = SafeScale(desc.scale);
    slot.age = 0.0f;
    slot.paused = false;

    ParticleEmitterConfig config = MakePreset(desc.type);
    config.capacity = std::min(config.capacity, profile_.perEffectCapacity);
    config.emissionRate *= profile_.emissionScale * slot.intensity;
    config.radius *= slot.scale;
    config.height *= slot.scale;
    config.speed.min *= slot.scale;
    config.speed.max *= slot.scale;
    config.size.min *= slot.scale;
    config.size.max *= slot.scale;
    config.startColor.x *= slot.intensity;
    config.startColor.y *= slot.intensity;
    config.startColor.z *= slot.intensity;
    config.endColor.x *= slot.intensity;
    config.endColor.y *= slot.intensity;
    config.endColor.z *= slot.intensity;
    config.lodNearDistance = profile_.lodNearDistance;
    config.lodFarDistance = profile_.lodFarDistance;
    if (desc.duration >= 0.0f) {
        config.duration = desc.duration;
    }
    if (desc.loop >= 0) {
        config.loop = desc.loop != 0;
    }
    config.startDelay = std::max(0.0f, desc.startDelay);
    if (!profile_.gpuSimulation) {
        config.simulation = ParticleSimulationMode::Cpu;
    }
    slot.gpu = config.simulation == ParticleSimulationMode::Gpu;
    slot.loop = config.loop;
    slot.duration = config.duration;
    slot.particles.Configure(config);
    slot.particles.SetTransform(slot.position, slot.rotation);
    if (config.emissionRate <= 0.0f &&
        AliveParticleTotal() < profile_.maxTotalParticles) {
        slot.particles.EmitBurst(1);
    }
    ++spawnedEffects_;
    return id;
}

VfxEffectId VfxManager::SpawnSequence(const VfxSequenceDesc& desc) {
    if (!initialized_ || desc.steps.empty()) {
        return 0;
    }
    const std::size_t stepCount = std::min(desc.steps.size(), kMaximumSequenceSteps);
    const VfxEffectId groupId = AllocateEffectSlot(VfxEffectType::Explosion, 0);
    if (groupId == 0) {
        return 0;
    }
    EffectSlot* group = FindSlot(groupId);
    if (group == nullptr) {
        return 0;
    }
    group->sequence = true;
    group->position = desc.position;
    group->rotation = desc.rotation;
    group->localRotation = desc.rotation;
    group->attachTo = desc.attachTo;
    group->localOffset = desc.localOffset;
    group->duration = 0.0f;
    bool hasLoopingStep = false;
    for (std::size_t index = 0; index < stepCount; ++index) {
        const VfxSequenceStep& step = desc.steps[index];
        if (step.type == VfxEffectType::Count || step.type == VfxEffectType::Explosion) {
            continue;
        }
        const float childDuration = step.duration >= 0.0f
            ? step.duration : MakePreset(step.type).duration;
        group->duration = std::max(group->duration, step.delay + childDuration + 5.0f);
        hasLoopingStep = hasLoopingStep || step.loop != 0;
        ScheduleStep(groupId, step);
    }
    if (group->duration <= 0.0f) {
        DeactivateSlot(*group);
        return 0;
    }
    if (hasLoopingStep) {
        // A looping child outlives the finite sequence timeline; keep the
        // group alive so Stop/SetPaused/Attach continue to control it.
        group->duration = std::numeric_limits<float>::infinity();
    }
    ++spawnedEffects_;
    return groupId;
}

void VfxManager::ScheduleStep(VfxEffectId groupId,
                              const VfxSequenceStep& step) noexcept {
    for (ScheduledStep& scheduled : scheduledSteps_) {
        if (scheduled.active) {
            continue;
        }
        scheduled.groupId = groupId;
        scheduled.step = step;
        scheduled.remaining = std::max(0.0f, step.delay);
        scheduled.active = true;
        return;
    }
}

VfxEffectId VfxManager::SpawnExplosion(const Math::Vector3& position,
                                       Scene::SceneObjectId attachTo,
                                       const Math::Vector3& localOffset,
                                       float scale,
                                       float intensity) {
    VfxSpawnDesc desc{};
    desc.type = VfxEffectType::Explosion;
    desc.position = position;
    desc.attachTo = attachTo;
    desc.localOffset = localOffset;
    desc.scale = scale;
    desc.intensity = intensity;
    return SpawnExplosion(desc);
}

VfxEffectId VfxManager::SpawnExplosion(const VfxSpawnDesc& desc) {
    const float safeScale = SafeScale(desc.scale);
    const float safeIntensity = SafeScale(desc.intensity);
    const float startDelay = std::isfinite(desc.startDelay)
        ? std::max(0.0f, desc.startDelay) : 0.0f;
    const std::array<VfxSequenceStep, 7> steps{{
        {VfxEffectType::Flash, startDelay, {}, 0.40f, 0,
         safeIntensity * 2.4f, safeScale * 1.5f},
        {VfxEffectType::Shockwave, startDelay, {}, 0.75f, 0,
         safeIntensity, safeScale * 1.4f},
        {VfxEffectType::Fire, startDelay + 0.02f, {}, 0.95f, 0,
         safeIntensity * 2.0f, safeScale * 2.1f},
        {VfxEffectType::Sparks, startDelay + 0.03f, {}, 0.80f, 0,
         safeIntensity * 1.7f, safeScale * 1.7f},
        {VfxEffectType::Dust, startDelay + 0.06f, {0.0f, 0.05f, 0.0f}, 1.50f, 0,
         safeIntensity, safeScale * 1.6f},
        {VfxEffectType::SmokeHeavy, startDelay + 0.12f, {0.0f, 0.3f, 0.0f}, 2.50f, 0,
         safeIntensity, safeScale * 2.0f},
        {VfxEffectType::SmokeLight, startDelay + 0.35f, {0.0f, 0.8f, 0.0f}, 3.0f, 0,
         safeIntensity * 0.8f, safeScale * 1.8f},
    }};
    VfxSequenceDesc sequence{};
    sequence.steps = steps;
    sequence.position = desc.position;
    sequence.rotation = desc.rotation;
    sequence.attachTo = desc.attachTo;
    sequence.localOffset = desc.localOffset;
    return SpawnSequence(sequence);
}

bool VfxManager::Stop(VfxEffectId id, bool clearParticles) noexcept {
    EffectSlot* slot = FindSlot(id);
    if (slot == nullptr) {
        return false;
    }
    if (slot->sequence) {
        const VfxEffectId groupId = slot->id;
        DeactivateSlot(*slot);
        for (ScheduledStep& step : scheduledSteps_) {
            if (step.active && step.groupId == groupId) {
                step.active = false;
            }
        }
        for (EffectSlot& child : effects_) {
            if (child.active && child.groupId == groupId && !child.sequence) {
                child.particles.Stop(clearParticles);
                if (clearParticles) {
                    DeactivateSlot(child);
                }
            }
        }
        return true;
    }
    slot->particles.Stop(clearParticles);
    if (clearParticles) {
        DeactivateSlot(*slot);
    }
    return true;
}

bool VfxManager::SetPaused(VfxEffectId id, bool paused) noexcept {
    EffectSlot* slot = FindSlot(id);
    if (slot == nullptr) {
        return false;
    }
    slot->paused = paused;
    if (slot->sequence) {
        for (EffectSlot& child : effects_) {
            if (child.active && child.groupId == slot->id && !child.sequence) {
                child.paused = paused;
                child.particles.SetPaused(paused);
            }
        }
    } else {
        slot->particles.SetPaused(paused);
    }
    return true;
}

bool VfxManager::Attach(VfxEffectId id, Scene::SceneObjectId objectId,
                        const Math::Vector3& localOffset) noexcept {
    EffectSlot* slot = FindSlot(id);
    if (slot == nullptr) {
        return false;
    }
    slot->attachTo = objectId;
    slot->localOffset = localOffset;
    if (slot->sequence) {
        for (EffectSlot& child : effects_) {
            if (child.active && child.groupId == slot->id && !child.sequence) {
                child.attachTo = objectId;
                child.localOffset = localOffset + child.sequenceOffset;
                child.localRotation = slot->localRotation;
            }
        }
    }
    return true;
}

void VfxManager::StopAll(bool clearParticles) noexcept {
    for (ScheduledStep& step : scheduledSteps_) {
        step.active = false;
    }
    for (EffectSlot& slot : effects_) {
        if (!slot.active) {
            continue;
        }
        if (!slot.sequence) {
            slot.particles.Stop(clearParticles);
        }
        if (clearParticles || slot.sequence) {
            DeactivateSlot(slot);
        }
    }
}

void VfxManager::SetQualityProfile(const VfxQualityProfile& profile) noexcept {
    profile_ = profile;
    profile_.maxActiveEffects = std::clamp<std::size_t>(profile_.maxActiveEffects, 1u,
                                                       kMaximumEffects);
    profile_.perEffectCapacity = std::clamp<std::size_t>(profile_.perEffectCapacity, 8u, 4096u);
    profile_.maxTotalParticles = std::clamp<std::size_t>(profile_.maxTotalParticles, 64u, 65536u);
    profile_.emissionScale = std::clamp(profile_.emissionScale, 0.05f, 4.0f);
    profile_.lodNearDistance = std::max(0.1f, profile_.lodNearDistance);
    profile_.lodFarDistance = std::max(profile_.lodNearDistance + 0.1f,
                                       profile_.lodFarDistance);
    profile_.lodMediumScale = Saturate(profile_.lodMediumScale);
    profile_.lodFarScale = Saturate(profile_.lodFarScale);
    try {
        for (std::size_t index = 0; index < profile_.maxActiveEffects; ++index) {
            if (effects_[index].particles.Capacity() < profile_.perEffectCapacity) {
                effects_[index].particles.Reserve(profile_.perEffectCapacity);
            }
        }
        frame_.instances.reserve(profile_.maxTotalParticles + 64u);
        frame_.batches.reserve(profile_.maxActiveEffects);
        frame_.gpuSpawns.reserve(profile_.maxTotalParticles + 64u);
        frame_.gpuEffects.reserve(profile_.maxActiveEffects);
        frame_.lights.reserve(8u);
    } catch (...) {
        // Keep the previous bounded storage if a quality increase cannot be
        // backed by memory; allocation will retry lazily on a later spawn.
    }
}

void VfxManager::DeactivateSlot(EffectSlot& slot) noexcept {
    slot.active = false;
    slot.paused = false;
    slot.sequence = false;
    slot.particles.Stop(true);
}

Math::Vector3 VfxManager::ResolveAttachedPosition(
    const EffectSlot& slot, const Scene::SceneGraph* graph) noexcept {
    if (slot.attachTo == 0 || graph == nullptr) {
        return slot.position;
    }
    const Scene::SceneObject* object = graph->FindObject(slot.attachTo);
    if (object == nullptr || !object->IsActiveInHierarchy()) {
        return slot.position;
    }
    return object->WorldMatrix().TransformPoint(slot.localOffset);
}

std::size_t VfxManager::AliveParticleTotal() const noexcept {
    std::size_t total = 0;
    for (const EffectSlot& slot : effects_) {
        if (slot.active && !slot.sequence) {
            total += slot.particles.AliveCount();
        }
    }
    return total;
}

void VfxManager::Update(double deltaSeconds, const Scene::SceneGraph* graph,
                        const VfxView& view) noexcept {
    if (!initialized_ || !std::isfinite(deltaSeconds) || deltaSeconds <= 0.0) {
        return;
    }
    const auto startTime = std::chrono::steady_clock::now();
    // ParticleSystem clamps to the same 50 ms ceiling. Keeping this value in
    // the frame prevents the Vulkan compute path from diverging from CPU age
    // integration on slow frames.
    const float delta = static_cast<float>(std::min(deltaSeconds, 0.05));
    lastDeltaSeconds_ = delta;
    lastView_ = view;
    timeSeconds_ += delta;

    for (ScheduledStep& scheduled : scheduledSteps_) {
        if (!scheduled.active) {
            continue;
        }
        EffectSlot* group = FindSlot(scheduled.groupId);
        if (group == nullptr || !group->sequence) {
            scheduled.active = false;
            continue;
        }
        if (group->paused) {
            // Freeze the whole timeline; no pending step timer advances.
            continue;
        }
        scheduled.remaining -= delta;
        if (scheduled.remaining > 0.0f) {
            continue;
        }
        scheduled.active = false;
        VfxSpawnDesc child{};
        child.type = scheduled.step.type;
        const Math::Vector3 localStepOffset =
            group->localRotation.Rotate(scheduled.step.offset);
        child.position = group->position + group->rotation.Rotate(scheduled.step.offset);
        child.rotation = group->rotation;
        child.attachTo = group->attachTo;
        child.localOffset = group->localOffset + localStepOffset;
        child.duration = scheduled.step.duration;
        child.loop = scheduled.step.loop;
        child.intensity = scheduled.step.intensity;
        child.scale = scheduled.step.scale;
        const VfxEffectId childId = SpawnInternal(child, scheduled.groupId);
        if (EffectSlot* spawned = FindSlot(childId); spawned != nullptr) {
            spawned->sequenceOffset = localStepOffset;
            if (group->attachTo != 0) {
                // The child's world rotation is resolved from the attachment;
                // storing it as local rotation would apply it twice.
                spawned->localRotation = group->localRotation;
            }
        }
    }

    std::size_t aliveBefore = 0;
    for (const EffectSlot& slot : effects_) {
        if (slot.active && !slot.sequence) {
            aliveBefore += slot.particles.AliveCount();
        }
    }
    const float budgetScale = aliveBefore > profile_.maxTotalParticles
        ? static_cast<float>(profile_.maxTotalParticles) /
              static_cast<float>(aliveBefore)
        : 1.0f;
    std::size_t remainingSpawnBudget = aliveBefore < profile_.maxTotalParticles
        ? profile_.maxTotalParticles - aliveBefore : 0u;
    std::size_t effectsSharingBudget = 0;
    for (const EffectSlot& slot : effects_) {
        if (slot.active && !slot.sequence && !slot.paused) {
            ++effectsSharingBudget;
        }
    }

    std::size_t activeEffects = 0;
    std::size_t activeSequences = 0;
    std::size_t activeParticles = 0;
    std::size_t cpuParticles = 0;
    std::size_t gpuParticles = 0;
    std::size_t culledEffects = 0;

    for (EffectSlot& slot : effects_) {
        if (!slot.active) {
            continue;
        }
        if (!slot.paused) {
            slot.age += delta;
        }
        if (slot.sequence) {
            ++activeSequences;
            if (slot.attachTo != 0 && graph != nullptr) {
                const Scene::SceneObject* object = graph->FindObject(slot.attachTo);
                if (object != nullptr && object->IsActiveInHierarchy()) {
                    slot.position = object->WorldMatrix().TransformPoint(slot.localOffset);
                    slot.rotation = object->GetTransform().Rotation() * slot.localRotation;
                }
            }
            if (slot.age >= slot.duration) {
                DeactivateSlot(slot);
            }
            continue;
        }
        ++activeEffects;

        if (slot.attachTo != 0 && graph != nullptr) {
            const Scene::SceneObject* object = graph->FindObject(slot.attachTo);
            if (object != nullptr && object->IsActiveInHierarchy()) {
                slot.position = object->WorldMatrix().TransformPoint(slot.localOffset);
                slot.rotation = object->GetTransform().Rotation() * slot.localRotation;
            }
        } else {
            slot.position = ResolveAttachedPosition(slot, graph);
        }
        slot.particles.SetTransform(slot.position, slot.rotation);

        const float distance = (slot.position - view.cameraPosition).Length();
        const float midDistance = slot.particles.Config().lodNearDistance +
            (slot.particles.Config().lodFarDistance -
             slot.particles.Config().lodNearDistance) * 0.5f;
        if (distance <= slot.particles.Config().lodNearDistance) {
            slot.lod = 0;
            slot.emissionScale = 1.0f;
        } else if (distance <= midDistance) {
            slot.lod = 1;
            slot.emissionScale = profile_.lodMediumScale;
        } else if (distance <= slot.particles.Config().lodFarDistance) {
            slot.lod = 2;
            slot.emissionScale = profile_.lodFarScale;
        } else {
            slot.lod = 3;
            slot.emissionScale = 0.0f;
            ++culledEffects;
        }
        slot.particles.SetEmissionScale(slot.emissionScale * budgetScale);

        if (!slot.paused) {
            if (slot.lod < 3) {
                const std::size_t fairShare = effectsSharingBudget > 0
                    ? (remainingSpawnBudget + effectsSharingBudget - 1u) /
                          effectsSharingBudget
                    : 0u;
                slot.particles.SetSpawnBudget(std::min(remainingSpawnBudget, fairShare));
                const std::uint64_t allocationsBefore =
                    slot.particles.Pool().AllocationCount();
                slot.particles.Update(delta);
                const std::uint64_t spawned = slot.particles.Pool().AllocationCount() -
                                              allocationsBefore;
                remainingSpawnBudget -= static_cast<std::size_t>(std::min<std::uint64_t>(
                    spawned, remainingSpawnBudget));
            }
            if (effectsSharingBudget > 0u) {
                --effectsSharingBudget;
            }
        }
        if (slot.particles.IsFinished() && slot.age > slot.particles.Config().startDelay) {
            DeactivateSlot(slot);
            continue;
        }
        activeParticles += slot.particles.AliveCount();
        if (slot.gpu) {
            gpuParticles += slot.particles.AliveCount();
        } else {
            cpuParticles += slot.particles.AliveCount();
        }
    }

    metrics_.activeEffects = activeEffects;
    metrics_.activeSequences = activeSequences;
    metrics_.activeParticles = activeParticles;
    metrics_.cpuParticles = cpuParticles;
    metrics_.gpuParticles = gpuParticles;
    metrics_.culledEffects = culledEffects;
    metrics_.spawnedEffects = spawnedEffects_;
    metrics_.reusedEffectSlots = reusedEffectSlots_;
    std::uint64_t allocations = 0;
    std::uint64_t recycled = 0;
    for (const EffectSlot& slot : effects_) {
        allocations += slot.particles.Pool().AllocationCount();
        recycled += slot.particles.Pool().RecycledCount();
    }
    metrics_.spawnedParticles = allocations;
    metrics_.recycledParticles = recycled;
    const auto endTime = std::chrono::steady_clock::now();
    metrics_.cpuUpdateMilliseconds =
        std::chrono::duration<double, std::milli>(endTime - startTime).count();
}

const VfxFrame& VfxManager::BuildFrame() {
    frame_.instances.clear();
    frame_.batches.clear();
    frame_.gpuSpawns.clear();
    frame_.gpuEffects.clear();
    frame_.lights.clear();
    frame_.timeSeconds = timeSeconds_;
    frame_.deltaSeconds = lastDeltaSeconds_;
    if (!initialized_) {
        return frame_;
    }

    for (EffectSlot& slot : effects_) {
        if (!slot.active || slot.sequence) {
            continue;
        }
        // Paused effects keep rendering their frozen particles. The GPU path
        // receives a zero simulation step below so it rebuilds the same
        // instances without advancing them.
        const bool visible = slot.lod < 3 && slot.particles.AliveCount() > 0;
        if (slot.gpu) {
            GpuParticleEffectFrame gpu{};
            gpu.effectId = slot.id;
            gpu.capacity = static_cast<std::uint32_t>(slot.particles.Config().capacity);
            gpu.simulation.gravityDrag = {slot.particles.Config().gravity.x,
                                          slot.particles.Config().gravity.y,
                                          slot.particles.Config().gravity.z,
                                          slot.particles.Config().drag};
            gpu.simulation.windTurbulence = {slot.particles.Config().wind.x,
                                             slot.particles.Config().wind.y,
                                             slot.particles.Config().wind.z,
                                             slot.particles.Config().turbulence};
            gpu.simulation.step = {slot.paused ? 0.0f : lastDeltaSeconds_,
                                   slot.particles.EffectTime(),
                                   static_cast<float>(gpu.capacity), 0.0f};
            gpu.blendMode = slot.particles.Config().blendMode;
            gpu.reset = slot.particles.ConsumeGpuReset();
            gpu.visible = visible;
            gpu.aliveCount = static_cast<std::uint32_t>(slot.particles.AliveCount());
            gpu.spawnOffset = frame_.gpuSpawns.size();
            const std::span<const ParticleSpawn> spawns = slot.particles.GpuSpawns();
            const std::size_t spawnCapacity = frame_.gpuSpawns.capacity() -
                                              frame_.gpuSpawns.size();
            const std::size_t spawnCount = std::min(spawns.size(), spawnCapacity);
            const std::span<const ParticleSpawn> boundedSpawns = spawns.first(spawnCount);
            frame_.gpuSpawns.insert(frame_.gpuSpawns.end(), boundedSpawns.begin(),
                                    boundedSpawns.end());
            gpu.spawnCount = spawnCount;
            slot.particles.ClearGpuSpawns();
            frame_.gpuEffects.push_back(gpu);
        } else if (visible) {
            const std::size_t first = frame_.instances.size();
            const std::size_t available = frame_.instances.capacity() - frame_.instances.size();
            frame_.instances.resize(first + std::min(available,
                                                     slot.particles.AliveCount()));
            const std::size_t written = slot.particles.AppendInstances(
                std::span<ParticleInstance>(frame_.instances.data() + first,
                                            frame_.instances.size() - first),
                lastView_.cameraRight, lastView_.cameraUp);
            frame_.instances.resize(first + written);
            if (written > 0) {
                frame_.batches.push_back({slot.id, slot.particles.Config().blendMode,
                                          static_cast<std::uint32_t>(first),
                                          static_cast<std::uint32_t>(written)});
            }
        }

        if (profile_.dynamicLights && slot.type == VfxEffectType::Flash &&
            visible && slot.age < slot.duration && frame_.lights.size() < 8u) {
            const float t = Saturate(slot.age / std::max(0.01f, slot.duration));
            VfxLight light{};
            light.position = slot.position;
            light.color = {1.0f, 0.72f, 0.36f};
            light.intensity = 85.0f * slot.intensity * (1.0f - t) * (1.0f - t);
            light.range = 12.0f * slot.scale;
            if (light.intensity > 0.01f) {
                frame_.lights.push_back(light);
            }
        }
    }
    return frame_;
}

std::size_t VfxManager::ActiveEffectCount() const noexcept {
    std::size_t count = 0;
    for (const EffectSlot& slot : effects_) {
        if (slot.active && !slot.sequence) {
            ++count;
        }
    }
    return count;
}

std::size_t VfxManager::ActiveSequenceCount() const noexcept {
    std::size_t count = 0;
    for (const EffectSlot& slot : effects_) {
        if (slot.active && slot.sequence) {
            ++count;
        }
    }
    return count;
}

bool VfxManager::IsPlaying(VfxEffectId id) const noexcept {
    const EffectSlot* slot = FindSlot(id);
    return slot != nullptr && !slot->paused &&
           (slot->sequence || slot->particles.IsPlaying());
}

bool VfxManager::IsActive(VfxEffectId id) const noexcept {
    return FindSlot(id) != nullptr;
}

VfxEffectType VfxManager::EffectType(VfxEffectId id) const noexcept {
    const EffectSlot* slot = FindSlot(id);
    return slot != nullptr ? slot->type : VfxEffectType::Count;
}

std::size_t VfxManager::EffectAliveCount(VfxEffectId id) const noexcept {
    const EffectSlot* slot = FindSlot(id);
    return slot != nullptr && !slot->sequence ? slot->particles.AliveCount() : 0u;
}

int VfxManager::EffectLod(VfxEffectId id) const noexcept {
    const EffectSlot* slot = FindSlot(id);
    return slot != nullptr ? slot->lod : -1;
}

Math::Vector3 VfxManager::EffectPosition(VfxEffectId id) const noexcept {
    const EffectSlot* slot = FindSlot(id);
    return slot != nullptr ? slot->position : Math::Vector3{};
}

Math::Quaternion VfxManager::EffectRotation(VfxEffectId id) const noexcept {
    const EffectSlot* slot = FindSlot(id);
    return slot != nullptr ? slot->rotation : Math::Quaternion::Identity();
}

std::size_t VfxManager::EffectCapacity(VfxEffectId id) const noexcept {
    const EffectSlot* slot = FindSlot(id);
    return slot != nullptr ? slot->particles.Capacity() : 0u;
}

const ParticleSystem* VfxManager::EffectParticles(VfxEffectId id) const noexcept {
    const EffectSlot* slot = FindSlot(id);
    return slot != nullptr && !slot->sequence ? &slot->particles : nullptr;
}

ParticleEmitterConfig VfxManager::PresetConfig(VfxEffectType type) const noexcept {
    return MakePreset(type);
}

}  // namespace EnginePreview::EngineCore::VFX