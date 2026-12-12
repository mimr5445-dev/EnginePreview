#include "Platform/Android/native/AndroidLaunch.h"

#include <android_native_app_glue.h>
#include <jni.h>

#include <string>

namespace EnginePreview::Platform::Android {

std::string ReadLaunchSceneId(android_app* app) {
    if (app == nullptr || app->activity == nullptr ||
        app->activity->env == nullptr || app->activity->clazz == nullptr) {
        return {};
    }
    JNIEnv* const env = app->activity->env;
    jclass activityClass = env->GetObjectClass(app->activity->clazz);
    if (activityClass == nullptr) {
        return {};
    }
    jmethodID getIntent = env->GetMethodID(activityClass, "getIntent",
                                           "()Landroid/content/Intent;");
    env->DeleteLocalRef(activityClass);
    if (getIntent == nullptr) {
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        return {};
    }
    jobject intent = env->CallObjectMethod(app->activity->clazz, getIntent);
    if (intent == nullptr || env->ExceptionCheck()) {
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        return {};
    }
    jclass intentClass = env->GetObjectClass(intent);
    jmethodID getStringExtra = intentClass != nullptr
        ? env->GetMethodID(intentClass, "getStringExtra",
                           "(Ljava/lang/String;)Ljava/lang/String;")
        : nullptr;
    if (intentClass != nullptr) {
        env->DeleteLocalRef(intentClass);
    }
    if (getStringExtra == nullptr) {
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        env->DeleteLocalRef(intent);
        return {};
    }
    jstring key = env->NewStringUTF(kLaunchSceneExtra);
    jstring value = key != nullptr
        ? static_cast<jstring>(env->CallObjectMethod(intent, getStringExtra, key))
        : nullptr;
    if (key != nullptr) {
        env->DeleteLocalRef(key);
    }
    env->DeleteLocalRef(intent);
    if (value == nullptr || env->ExceptionCheck()) {
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
        }
        return {};
    }
    const char* utf = env->GetStringUTFChars(value, nullptr);
    std::string result = utf != nullptr ? std::string(utf) : std::string();
    if (utf != nullptr) {
        env->ReleaseStringUTFChars(value, utf);
    }
    env->DeleteLocalRef(value);
    return result;
}

}  // namespace EnginePreview::Platform::Android