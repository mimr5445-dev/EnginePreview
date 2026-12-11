# Engine Preview

Engine Preview is the first native Android shell for a future custom 3D engine. It uses **C++20**, the **Android NDK**, **CMake**, **Gradle**, and **Vulkan**. There is no Unity, Unreal, Java rendering layer, or runtime third-party dependency.

On a Vulkan-capable device, the app creates an Android Vulkan surface and swapchain, keeps the original interpolated-color triangle, and draws a perspective-projected, rotating colored cube from the active scene. Dragging on the preview orbits its camera. Vulkan is an optional device feature: presentation and depth-format capabilities are queried at runtime. If Vulkan or a required surface capability is unavailable, a lightweight software status screen is shown and the detailed reason is written to logcat.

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
    Transform/                      Position, rotation, scale, local/world matrices
    Engine.h/.cpp                   Core lifecycle, time, scene, and input coordinator
  Engine/Scene/
    Scene.h/.cpp                    Scene state, camera, and update hook
    SceneManager.h/.cpp             Scene ownership and activation
    SceneGraph.h/.cpp               Hierarchy, traversal, transform propagation
    SceneObject.h/.cpp              Stable IDs, names, activity, primitive, transform
    Camera.h/.cpp                   Vulkan-depth perspective and orbit view
  Core/
    Log.h, Log.cpp                  Existing app/Vulkan log adapter
    RenderSettings.h                Shared background-color setting
  Platform/Android/
    AndroidApp.h, AndroidApp.cpp    NativeActivity lifecycle/event/input bridge
    FallbackScreen.h/.cpp           Software error/status screen
  Graphics/Vulkan/
    VulkanRenderer.h/.cpp           Vulkan swapchain, depth buffer, triangle,
                                    scene cube, and stats overlay
    Shaders/
      triangle.vert/.frag           Triangle and overlay GLSL
      cube.vert/.frag               Scene mesh GLSL
      *Shaders.h                    Embedded Vulkan SPIR-V 1.0 bytecode
  main.cpp                          NativeActivity entry point
CMakeLists.txt                       NDK native target and native_app_glue
app/build.gradle                     Android application / ABI configuration
build.gradle, settings.gradle        Gradle project configuration
gradle/wrapper/                     Gradle 8.9 wrapper
.github/workflows/android.yml        Core tests and automated debug APK build
tests/EngineCoreTests.cpp            Host-side core/math/input/time tests
```

`Platform/Android` owns NativeActivity lifecycle events, translates Android touch input, and manages the native surface. It feeds those events into the independent `Engine/Core` and `Engine/Scene` systems. `SceneManager` owns scenes and switches the active scene; `SceneGraph` owns stable scene-object nodes, traverses parent-child relationships, and propagates cached world transforms without per-frame heap allocation. A scene includes a perspective camera and a small update callback; the preview callback rotates its cube while touch drags orbit the camera. `Graphics/Vulkan` renders the original triangle, active cube primitives with depth testing, and a 3x5 bitmap-text overlay containing engine state and frame statistics. The renderer uses one frame in flight and checks depth formats at runtime. GLSL sources are kept beside embedded SPIR-V so Android does not need a shader compiler.

The logger is platform-neutral and uses an injectable sink; Android routes it to logcat. Host C++20 tests cover core lifecycle/timing, hierarchy propagation, scene activation, and camera clipping/projection without Android or Vulkan dependencies. To change the clear color, edit `Core/RenderSettings.h`; it is shared by Vulkan and the software fallback. No GPU model is hard-coded: graphics/presentation queues, swapchain formats/modes, and compatible depth formats are selected or queried at runtime.

## Lifecycle and limitations

- NativeActivity start/resume/pause/stop/destroy, focus, window create/destroy, and low-memory events are forwarded into the engine lifecycle.
- Window-size/configuration changes trigger swapchain recreation; a newly created surface rebuilds the Vulkan renderer. The manifest allows normal orientation and screen-size changes.
- Android pointer events are translated to a reusable primary-touch input state; dragging orbits the scene camera. The Vulkan overlay shows Engine Core status, smoothed FPS, delta milliseconds, frame count, and touch state.
- Vulkan initialization and frame errors are logged with operation/result details. The fallback screen displays an error state and refreshed timing statistics when the native window supports a known Android pixel format.
- No physical-device installation or on-device rendering test is claimed by this repository setup. Validate the APK on target hardware (including the Galaxy Note 20 Ultra) after building it.
- This is an initial engine foundation, not a complete engine: Android input tracks one primary touch pointer; there is no asset pipeline, audio, physics, terrain, vehicles, particles, or advanced renderer yet.
