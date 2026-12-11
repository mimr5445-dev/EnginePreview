# Engine Preview

Engine Preview is the first native Android shell for a future custom 3D engine. It uses **C++20**, the **Android NDK**, **CMake**, **Gradle**, and **Vulkan**. There is no Unity, Unreal, Java rendering layer, or runtime third-party dependency.

On a Vulkan-capable device, the app creates an Android Vulkan surface and swapchain, keeps the original interpolated-color triangle, and draws a perspective-projected rotating cube beside a blue sphere from the active scene. Each object references a reusable indexed mesh resource and has its own flat material color. A one-finger drag orbits the camera; a two-finger pinch zooms. Vulkan is an optional device feature: presentation and depth-format capabilities are queried at runtime. If Vulkan or a required surface capability is unavailable, a lightweight software status screen is shown and the detailed reason is written to logcat.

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
    SceneObject.h/.cpp              Stable IDs, transform, shared mesh/material refs
    Camera.h/.cpp                   Vulkan-depth perspective and orbit view
    CameraTouchController.h/.cpp    One-finger orbit and two-finger pinch controls
  Engine/Geometry/
    Mesh.h/.cpp                     Immutable indexed vertices, normals, UVs, bounds
    PrimitiveGenerator.h/.cpp       Cached cube, sphere, plane, and cylinder meshes
    Material.h                      Backend-neutral per-object base color/opacity
  Core/
    Log.h, Log.cpp                  Existing app/Vulkan log adapter
    RenderSettings.h                Shared background-color setting
  Platform/Android/
    AndroidApp.h, AndroidApp.cpp    NativeActivity lifecycle/event/input bridge
    FallbackScreen.h/.cpp           Software error/status screen
  Graphics/Vulkan/
    VulkanRenderer.h/.cpp           Vulkan swapchain, depth buffer, triangle,
                                    indexed material meshes, and stats overlay
    Shaders/
      triangle.vert/.frag           Triangle and overlay GLSL
      mesh.vert/.frag               Indexed scene mesh GLSL
      *Shaders.h                    Embedded Vulkan SPIR-V 1.0 bytecode
  main.cpp                          NativeActivity entry point
CMakeLists.txt                       NDK native target and native_app_glue
app/build.gradle                     Android application / ABI configuration
build.gradle, settings.gradle        Gradle project configuration
gradle/wrapper/                     Gradle 8.9 wrapper
.github/workflows/android.yml        Host tests and automated debug APK build
tests/EngineCoreTests.cpp            Host-side core, scene, geometry, and touch tests
```

`Platform/Android` owns NativeActivity lifecycle events, translates Android touch input, and manages the native surface. It feeds those events into the independent `Engine/Core` and `Engine/Scene` systems. `SceneManager` owns scenes and switches the active scene; `SceneGraph` owns stable scene-object nodes, traverses parent-child relationships, and propagates cached world transforms without per-frame heap allocation. Scene objects hold shared, immutable geometry and independent material values. The preview rotates its cube, displays a sphere in a contrasting color, and uses `CameraTouchController` to map one-finger drags to orbit and two-finger pinches to zoom. `Graphics/Vulkan` renders the original triangle, indexed scene meshes with depth testing and basic normal-based lighting, and a 3x5 bitmap-text overlay containing engine state and frame statistics. A renderer cache uploads each mesh once into one combined host-visible vertex/index buffer allocation and reuses it for every referencing object; swapchain recreation keeps the mesh cache intact. The renderer uses one frame in flight and checks depth formats at runtime. GLSL sources are kept beside embedded SPIR-V so Android does not need a shader compiler.

The logger is platform-neutral and uses an injectable sink; Android routes it to logcat. Host C++20 tests cover core lifecycle/timing, hierarchy propagation, scene activation, all primitive generators, mesh indices/normals/UVs/bounds, camera clipping/projection, and orbit/pinch controls without Android or Vulkan dependencies. To change the clear color, edit `Core/RenderSettings.h`; it is shared by Vulkan and the software fallback. No GPU model is hard-coded: graphics/presentation queues, swapchain formats/modes, and compatible depth formats are selected or queried at runtime.

## Lifecycle and limitations

- NativeActivity start/resume/pause/stop/destroy, focus, window create/destroy, and low-memory events are forwarded into the engine lifecycle.
- Window-size/configuration changes trigger swapchain recreation; a newly created surface rebuilds the Vulkan renderer. The manifest allows normal orientation and screen-size changes.
- Android pointer events feed the reusable primary-touch input state and camera gesture controller; one-finger dragging orbits and two-finger pinching zooms. The Vulkan overlay shows Engine Core status, smoothed FPS, delta milliseconds, frame count, and primary-touch state.
- Vulkan initialization and frame errors are logged with operation/result details. The fallback screen displays an error state and refreshed timing statistics when the native window supports a known Android pixel format.
- No physical-device installation or on-device rendering test is claimed by this repository setup. Validate the APK on target hardware (including the Galaxy Note 20 Ultra) after building it.
- This is an initial engine foundation, not a complete engine: the general Engine Core input state tracks one primary pointer while the camera controller consumes two pointers for pinch gestures; there is no asset pipeline, audio, physics, terrain, vehicles, particles, or advanced renderer yet.
