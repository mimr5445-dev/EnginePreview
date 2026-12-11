# Engine Preview

Engine Preview is the first native Android shell for a future custom 3D engine. It uses **C++20**, the **Android NDK**, **CMake**, **Gradle**, and **Vulkan**. There is no Unity, Unreal, Java rendering layer, or runtime third-party dependency.

On a Vulkan-capable device, the app creates an Android Vulkan surface and swapchain, clears it to the configured background color, and draws a small interpolated-color triangle. Vulkan is an optional device feature: initialization and presentation capabilities are queried at runtime. If Vulkan or a required surface capability is unavailable, a lightweight software status screen is shown and the detailed reason is written to logcat.

## Requirements

- JDK 17
- Android SDK Platform 35 and Build Tools 35.0.0
- Android NDK 27.2.12479018
- CMake 3.22.1 (installed from the Android SDK)
- Android Gradle Plugin 8.7.3 / Gradle 8.9 (provided by the Gradle wrapper)

The Vulkan feature is declared optional in the manifest. The application can therefore be installed on devices without Vulkan and show the fallback screen instead of being rejected by the package installer.

## Build a debug APK

Install the SDK components above using Android Studio's SDK Manager, or with `sdkmanager`:

```sh
sdkmanager --licenses
sdkmanager \
  "platforms;android-35" \
  "build-tools;35.0.0" \
  "cmake;3.22.1" \
  "ndk;27.2.12479018"
```

Then build from the repository root:

```sh
./gradlew assembleDebug
```

The APK is created at:

```text
app/build/outputs/apk/debug/app-debug.apk
```

The debug APK packages `arm64-v8a`, `armeabi-v7a`, and `x86_64` native libraries. To install and launch on a connected Android device:

```sh
adb install -r app/build/outputs/apk/debug/app-debug.apk
adb shell am start -n com.enginepreview/android.app.NativeActivity
```

For initialization and rendering diagnostics:

```sh
adb logcat -s EnginePreview
```

## GitHub Actions

`.github/workflows/android.yml` runs the dependency-free C++20 Engine Core tests and builds `assembleDebug` on every push and pull request; it can also be run manually. A successful run uploads **`app-debug.apk`** as the `engine-preview-debug-apk-<run number>` artifact for 14 days. The workflow installs the pinned SDK, NDK, and CMake packages and emits test, Gradle, and CMake errors in the job log.

## Architecture

```text
app/src/main/AndroidManifest.xml
app/src/main/cpp/
  Engine/Core/
    Application/                    Platform-neutral lifecycle state machine
    Logger/                         Injectable logging sink and formatting
    Time/                           steady-clock delta/elapsed/frame counters
    Input/                          Platform-neutral primary-touch state
    Math/                           Vector2, Vector3, Matrix4, Quaternion
    Transform/                      Position, rotation, scale, local matrix
    Engine.h/.cpp                   Core initialization/update coordinator
  Core/
    Log.h, Log.cpp                  Existing app/Vulkan log adapter
    RenderSettings.h                Shared background-color setting
  Platform/Android/
    AndroidApp.h, AndroidApp.cpp    NativeActivity lifecycle/event/input bridge
    FallbackScreen.h/.cpp           Software error/status screen
  Graphics/Vulkan/
    VulkanRenderer.h/.cpp           Vulkan instance, device, surface,
                                    swapchain, triangle and stats overlay
    Shaders/
      triangle.vert, triangle.frag  GLSL sources
      TriangleShaders.h             Embedded Vulkan SPIR-V 1.0 bytecode
  main.cpp                          NativeActivity entry point
CMakeLists.txt                       NDK native target and native_app_glue
app/build.gradle                     Android application / ABI configuration
build.gradle, settings.gradle        Gradle project configuration
gradle/wrapper/                     Gradle 8.9 wrapper
.github/workflows/android.yml        Core tests and automated debug APK build
tests/EngineCoreTests.cpp            Host-side core/math/input/time tests
```

`Platform/Android` owns NativeActivity lifecycle events, translates Android touch input, and manages the native surface. It feeds those events into the independent `Engine/Core` modules. `Engine` coordinates lifecycle, time, and input; the math and transform systems remain standalone. `Graphics/Vulkan` owns Vulkan resources and frame submission, and draws the colored triangle plus a small 3x5 bitmap-text overlay containing engine state, FPS, delta time, frame count, and touch state. The renderer intentionally uses one frame in flight and a color-only render pass. GLSL sources are kept beside embedded SPIR-V so the Android build does not need a shader compiler.

The logger is platform-neutral and uses an injectable sink; the Android host routes it to logcat. The core tests compile and run on the GitHub-hosted Linux runner without Android or Vulkan dependencies. To change the clear color, edit `Core/RenderSettings.h`; that setting is used by both Vulkan rendering and the software fallback. No GPU model is hard-coded. The renderer selects a physical device at runtime based on graphics/presentation queues, Android surface formats/modes, and `VK_KHR_swapchain` support.

## Lifecycle and limitations

- NativeActivity start/resume/pause/stop/destroy, focus, window create/destroy, and low-memory events are forwarded into the engine lifecycle.
- Window-size/configuration changes trigger swapchain recreation; a newly created surface rebuilds the Vulkan renderer. The manifest allows normal orientation and screen-size changes.
- Android pointer events are translated to a reusable primary-touch input state. The Vulkan preview overlay shows Engine Core status, smoothed FPS, delta milliseconds, frame count, and touch state.
- Vulkan initialization and frame errors are logged with operation/result details. The fallback screen displays an error state and refreshed timing statistics when the native window supports a known Android pixel format.
- No physical-device installation or on-device rendering test is claimed by this repository setup. Validate the APK on target hardware (including the Galaxy Note 20 Ultra) after building it.
- This is an initial core, not a complete engine: Android input currently tracks one primary touch pointer; there is no asset pipeline, scene graph, audio, physics, terrain, vehicles, particles, or advanced renderer yet.
