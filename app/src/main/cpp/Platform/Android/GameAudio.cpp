#include "Platform/Android/GameAudio.h"

#include <algorithm>

#ifdef __ANDROID__
#include <android/log.h>
#include <android_native_app_glue.h>
#include <jni.h>
#endif

namespace EnginePreview::Platform::Android {
namespace {

#ifdef __ANDROID__
struct CueAsset final {
    GameAudio::Cue cue;
    const char* resourceName;
    float volume;
    int minimumIntervalMs;
};

constexpr std::array<CueAsset, GameAudio::kCueCount> kCueAssets{{
    {GameAudio::Cue::Ui, "snd_ui", 0.55f, 55},
    {GameAudio::Cue::MoveOrder, "snd_move", 0.72f, 90},
    {GameAudio::Cue::AttackOrder, "snd_alert", 0.65f, 100},
    {GameAudio::Cue::Gunfire, "snd_gunfire", 0.58f, 70},
    {GameAudio::Cue::Cannon, "snd_cannon", 0.75f, 85},
    {GameAudio::Cue::Artillery, "snd_artillery", 0.78f, 100},
    {GameAudio::Cue::Missile, "snd_missile", 0.68f, 120},
    {GameAudio::Cue::Torpedo, "snd_torpedo", 0.74f, 140},
    {GameAudio::Cue::Explosion, "snd_explosion_01", 0.88f, 70},
    {GameAudio::Cue::Alert, "snd_alert", 0.68f, 160},
    {GameAudio::Cue::Radar, "snd_radar", 0.64f, 200},
    {GameAudio::Cue::Spawn, "snd_spawn", 0.48f, 60},
    {GameAudio::Cue::ShipHorn, "snd_ship_horn", 0.48f, 1000},
    {GameAudio::Cue::Jet, "snd_jet", 0.52f, 600},
    {GameAudio::Cue::Victory, "snd_victory", 0.82f, 1000},
    {GameAudio::Cue::Defeat, "snd_defeat", 0.76f, 1000},
}};

bool HasException(JNIEnv* env) noexcept {
    if (env == nullptr || !env->ExceptionCheck()) {
        return false;
    }
    env->ExceptionClear();
    __android_log_print(ANDROID_LOG_WARN, "FrontlineCommand",
                        "Audio JNI call failed; continuing without that sound.");
    return true;
}

JNIEnv* AttachEnv(JavaVM* vm, bool& attachedHere) noexcept {
    if (vm == nullptr) {
        return nullptr;
    }
    JNIEnv* env = nullptr;
    const jint getResult = vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (getResult == JNI_OK && env != nullptr) {
        return env;
    }
    if (vm->AttachCurrentThread(reinterpret_cast<void**>(&env), nullptr) != JNI_OK) {
        return nullptr;
    }
    attachedHere = true;
    return env;
}

jmethodID PlayMethod(JNIEnv* env, jobject soundPool) noexcept {
    jclass soundPoolClass = env->GetObjectClass(soundPool);
    if (soundPoolClass == nullptr) {
        return nullptr;
    }
    jmethodID method = env->GetMethodID(soundPoolClass, "play", "(IFFIIF)I");
    env->DeleteLocalRef(soundPoolClass);
    if (HasException(env)) {
        return nullptr;
    }
    return method;
}
#endif

}  // namespace

bool GameAudio::Initialize(android_app* app) noexcept {
#ifdef __ANDROID__
    if (app == nullptr || app->activity == nullptr || app->activity->vm == nullptr) {
        return false;
    }
    javaVm_ = app->activity->vm;
    auto* vm = static_cast<JavaVM*>(javaVm_);
    JNIEnv* env = AttachEnv(vm, attachedHere_);
    if (env == nullptr) {
        return false;
    }

    jclass soundPoolClass = env->FindClass("android/media/SoundPool");
    if (soundPoolClass == nullptr || HasException(env)) {
        return false;
    }
    jmethodID constructor = env->GetMethodID(soundPoolClass, "<init>", "(III)V");
    if (constructor == nullptr || HasException(env)) {
        env->DeleteLocalRef(soundPoolClass);
        return false;
    }
    jobject localPool = env->NewObject(soundPoolClass, constructor, 16, 3, 0);
    env->DeleteLocalRef(soundPoolClass);
    if (localPool == nullptr || HasException(env)) {
        return false;
    }
    soundPool_ = env->NewGlobalRef(localPool);
    env->DeleteLocalRef(localPool);
    if (soundPool_ == nullptr) {
        return false;
    }

    jobject activity = app->activity->clazz;
    jclass activityClass = env->GetObjectClass(activity);
    jmethodID getResources = env->GetMethodID(
        activityClass, "getResources", "()Landroid/content/res/Resources;");
    if (getResources == nullptr || HasException(env)) {
        env->DeleteLocalRef(activityClass);
        return false;
    }
    jobject resources = env->CallObjectMethod(activity, getResources);
    env->DeleteLocalRef(activityClass);
    if (resources == nullptr || HasException(env)) {
        return false;
    }
    jclass resourcesClass = env->GetObjectClass(resources);
    jmethodID getIdentifier = env->GetMethodID(
        resourcesClass, "getIdentifier",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)I");
    env->DeleteLocalRef(resourcesClass);
    if (getIdentifier == nullptr || HasException(env)) {
        env->DeleteLocalRef(resources);
        return false;
    }

    jclass soundPoolObjectClass = env->GetObjectClass(static_cast<jobject>(soundPool_));
    jmethodID load = env->GetMethodID(
        soundPoolObjectClass, "load", "(Landroid/content/res/Resources;II)I");
    env->DeleteLocalRef(soundPoolObjectClass);
    if (load == nullptr || HasException(env)) {
        env->DeleteLocalRef(resources);
        return false;
    }
    jstring package = env->NewStringUTF("com.frontlinecommand.game");
    jstring type = env->NewStringUTF("raw");
    for (const CueAsset& asset : kCueAssets) {
        jstring name = env->NewStringUTF(asset.resourceName);
        const jint resourceId = env->CallIntMethod(
            resources, getIdentifier, name, type, package);
        env->DeleteLocalRef(name);
        if (resourceId == 0 || HasException(env)) {
            __android_log_print(ANDROID_LOG_WARN, "FrontlineCommand",
                                "Missing audio resource: %s", asset.resourceName);
            continue;
        }
        const jint soundId = env->CallIntMethod(
            static_cast<jobject>(soundPool_), load, resources, resourceId, 1);
        if (HasException(env)) {
            continue;
        }
        soundIds_[static_cast<std::size_t>(asset.cue)] = static_cast<int>(soundId);
    }
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(package);
    env->DeleteLocalRef(resources);
    return true;
#else
    (void)app;
    return true;
#endif
}

void GameAudio::Shutdown() noexcept {
#ifdef __ANDROID__
    if (soundPool_ != nullptr && javaVm_ != nullptr) {
        bool attached = false;
        JNIEnv* env = AttachEnv(static_cast<JavaVM*>(javaVm_), attached);
        if (env != nullptr) {
            jobject soundPool = static_cast<jobject>(soundPool_);
            jclass soundPoolClass = env->GetObjectClass(soundPool);
            jmethodID release = env->GetMethodID(soundPoolClass, "release", "()V");
            if (release != nullptr && !HasException(env)) {
                env->CallVoidMethod(soundPool, release);
                HasException(env);
            }
            env->DeleteLocalRef(soundPoolClass);
            env->DeleteGlobalRef(soundPool);
        }
        if (attachedHere_ || attached) {
            static_cast<JavaVM*>(javaVm_)->DetachCurrentThread();
        }
        soundPool_ = nullptr;
        javaVm_ = nullptr;
    } else if (attachedHere_ && javaVm_ != nullptr) {
        static_cast<JavaVM*>(javaVm_)->DetachCurrentThread();
        javaVm_ = nullptr;
    }
    attachedHere_ = false;
#endif
}

void GameAudio::SetEnabled(bool enabled) noexcept {
    enabled_ = enabled;
}

void GameAudio::Play(Cue cue, float volume) noexcept {
#ifdef __ANDROID__
    if (!enabled_ || soundPool_ == nullptr || javaVm_ == nullptr) {
        return;
    }
    const std::size_t index = static_cast<std::size_t>(cue);
    if (index >= kCueCount || soundIds_[index] == 0) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now < nextPlay_[index]) {
        return;
    }
    nextPlay_[index] = now + std::chrono::milliseconds(
        kCueAssets[index].minimumIntervalMs);
    bool attached = false;
    JNIEnv* env = AttachEnv(static_cast<JavaVM*>(javaVm_), attached);
    if (env == nullptr) {
        return;
    }
    jmethodID play = PlayMethod(env, static_cast<jobject>(soundPool_));
    if (play == nullptr) {
        return;
    }
    const float safeVolume = std::clamp(volume, 0.0f, 1.0f) * kCueAssets[index].volume;
    env->CallIntMethod(static_cast<jobject>(soundPool_), play, soundIds_[index],
                       safeVolume, safeVolume, 1, 0, 1.0f);
    HasException(env);
#else
    (void)cue;
    (void)volume;
#endif
}

void GameAudio::Consume(const EngineCore::Game::TacticsGame& game) noexcept {
    using EngineCore::Game::GameEvent;
    using EngineCore::Game::UnitType;
    for (const GameEvent& event : game.Events()) {
        switch (event.type) {
            case GameEvent::Type::Shot:
                switch (event.sourceType) {
                    case UnitType::Infantry:
                    case UnitType::Armored:
                    case UnitType::Drone:
                        Play(Cue::Gunfire, event.faction ==
                            EngineCore::Game::Faction::Blue ? 0.75f : 0.52f);
                        break;
                    case UnitType::Tank:
                        Play(Cue::Cannon);
                        break;
                    case UnitType::Artillery:
                        Play(Cue::Artillery);
                        break;
                    case UnitType::Rocket:
                    case UnitType::Sam:
                        Play(Cue::Missile);
                        break;
                    case UnitType::Warship:
                        Play(Cue::Torpedo);
                        break;
                }
                break;
            case GameEvent::Type::Explosion:
                Play(Cue::Explosion);
                break;
            case GameEvent::Type::OrderRejected:
                Play(Cue::Alert);
                break;
            case GameEvent::Type::StrikeOrdered:
                Play(Cue::Radar);
                break;
            case GameEvent::Type::Victory:
                Play(Cue::Victory);
                break;
            case GameEvent::Type::Defeat:
                Play(Cue::Defeat);
                break;
            case GameEvent::Type::WaveIncoming:
                Play(Cue::Alert);
                Play(Cue::Radar);
                break;
            case GameEvent::Type::Impact:
                break;
        }
    }
}

}  // namespace EnginePreview::Platform::Android
