# Engine Preview

Engine Preview is the first native Android shell for a future custom 3D engine. It uses **C++20**, the **Android NDK**, **CMake**, **Gradle**, and **Vulkan**. There is no Unity, Unreal, Java rendering layer, or runtime third-party dependency.

On a Vulkan-capable device, the app creates an Android Vulkan surface and swapchain, preserves the original interpolated-color triangle, and renders a rotating reflective metal cube beside a metallic gold sphere and a rough, normal-mapped stone sphere. The mobile metallic-roughness PBR path combines GGX direct lighting, directional/point/spot lights, a small directional shadow map, ambient irradiance, an equirectangular environment-map IBL foundation, Reinhard tone mapping, and gamma correction. Scene objects share editable materials and cached texture resources. A tap-ready on-screen panel edits the selected preview material's metallic and roughness values; drag-to-orbit and pinch-to-zoom remain available outside the panel. Vulkan is optional: presentation, depth formats, and shadow-map formats are checked at runtime. If Vulkan or a required capability is unavailable, a lightweight software status screen is shown and the detailed reason is written to logcat.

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
    Scene.h/.cpp                    Scene state, camera, lighting, and update hook
    SceneManager.h/.cpp             Scene ownership and activation
    SceneGraph.h/.cpp               Hierarchy, traversal, transform propagation
    SceneObject.h/.cpp              Stable IDs, transform, shared mesh/material refs
    Camera.h/.cpp                   Perspective/orthographic projections, view matrices, orbit/free-look
    CameraTouchController.h/.cpp    Smoothed orbit/free-fly/first-person touch navigation
  Engine/Geometry/
    Mesh.h/.cpp                     Immutable indexed vertices, normals, UVs, bounds
    PrimitiveGenerator.h/.cpp       Cached cube, sphere, plane, and cylinder meshes
    Material.h                      Shared metallic-roughness PBR material + texture maps
    Texture2D.h/.cpp                Immutable RGBA8 data with linear/sRGB metadata
  Engine/Lighting/
    SceneLighting.h/.cpp             Bounded directional, point, and spot light sets
    Pbr.h/.cpp                       CPU GGX reference and tone-map helpers for tests
  Core/
    Log.h, Log.cpp                  Existing app/Vulkan log adapter
    RenderSettings.h                Shared background-color setting
  Platform/Android/
    AndroidApp.h, AndroidApp.cpp    NativeActivity lifecycle/event/input bridge
    FallbackScreen.h/.cpp           Software error/status screen
  Graphics/Vulkan/
    VulkanRenderer.h/.cpp           Swapchain, indexed PBR meshes, lights,
                                    material/texture cache, shadow map, overlay
    OverlayLayout.h                 Shared touch/display geometry for preview controls
    Shaders/
      triangle.vert/.frag           Triangle, status text, and touch-panel GLSL
      mesh.vert/.frag               GGX metallic-roughness PBR GLSL
      shadow.vert                   Directional depth-map GLSL
      *Shaders.h                    Embedded Vulkan SPIR-V 1.0 bytecode
  main.cpp                          NativeActivity entry point
CMakeLists.txt                       NDK native target and native_app_glue
app/build.gradle                     Android application / ABI configuration
build.gradle, settings.gradle        Gradle project configuration
gradle/wrapper/                     Gradle 8.9 wrapper
.github/workflows/android.yml        Host tests and automated debug APK build
tests/EngineCoreTests.cpp            Host core, geometry, PBR, lighting, and touch tests
```

`Platform/Android` owns NativeActivity lifecycle events, translates Android touch input, and manages the native surface. It feeds those events into the independent `Engine/Core` and `Engine/Scene` systems. `SceneManager` owns scenes and switches the active scene; `SceneGraph` owns stable scene-object nodes, traverses parent-child relationships, and propagates cached world transforms without per-frame heap allocation. Each scene supports several independently configured cameras and an active-camera index. `Camera` supplies right-handed Vulkan-depth perspective and orthographic projections, field-of-view and clipping controls, view/projection matrices, orbit framing, focus, and free-look transforms. The touch controller supports orbit, free-fly, and first-person modes, smoothed one-finger look/orbit, two-finger pinch zoom/dolly, two-finger pan, adjustable sensitivity, and movement speed. The preview includes one perspective and one orthographic camera.

Scene objects reference reusable indexed meshes and shared editable `Material` resources; materials carry linear base color, metallic/roughness/occlusion factors, and optional sRGB base-color, tangent-space normal, metallic-roughness, and occlusion textures. `Texture2D` stores immutable RGBA8 pixels with explicit color-space metadata. The preview builds three procedural sample objects and a shadow-receiving floor, plus a low-resolution lat-long environment map so no external asset bundle is required. The bottom UI uses two compact touch panels: one edits material selection/roughness/metalness, while the other selects navigation mode and camera, zooms, adjusts sensitivity/speed, focuses the material-selected object, or resets the view. The top status overlay shows the active mode, projection, zoom/FOV, sensitivity/speed, material values, FPS, and touch state.

`Graphics/Vulkan` keeps the original triangle, depth-tested indexed meshes, and the bitmap overlay. Its fragment shader uses a compact GGX/Schlick metallic-roughness BRDF, a bounded four-per-type loop for directional/point/spot lights, four-tap PCF for one 512-square directional depth map, ambient diffuse, and a sampled equirectangular environment for an initial specular-IBL approximation. Reinhard tone mapping and display gamma conversion are applied before output. Each unique mesh and texture is uploaded once and cached; descriptor sets are cached by shared material resource and refreshed if its texture references change. Per-frame camera/light data lives in one mapped uniform buffer, with one frame in flight. GLSL sources are kept beside embedded SPIR-V so Android does not need a shader compiler.

The logger is platform-neutral and uses an injectable sink; Android routes it to logcat. Host C++20 tests cover core lifecycle/timing, hierarchy propagation, scene activation, all primitive generators, mesh indices/normals/UVs/bounds, texture validation/color space, shared material editing, light position/intensity, the CPU GGX shading reference, tone mapping, perspective/orthographic matrices, clipping/FOV, multiple-camera switching, focus/reset state, smooth orbit/free-fly/first-person rotation, pinch zoom/dolly, two-finger pan, and sensitivity/speed limits without Android or Vulkan dependencies. These tests validate the CPU reference and data paths, not rendered output on a GPU. To change the clear color, edit `Core/RenderSettings.h`; it is shared by Vulkan and the software fallback. No GPU model is hard-coded: graphics/presentation queues, swapchain formats/modes, and compatible main/shadow depth formats are selected or queried at runtime.

## Lifecycle and limitations

- NativeActivity start/resume/pause/stop/destroy, focus, window create/destroy, and low-memory events are forwarded into the engine lifecycle.
- Window-size/configuration changes trigger swapchain recreation; a newly created surface rebuilds the Vulkan renderer. The manifest allows normal orientation and screen-size changes.
- Android pointer events feed the reusable primary-touch input state and camera gesture controller. One-finger drags orbit or look, two-finger pinches zoom/dolly, and two-finger drags pan; movement eases in smoothly. Bottom controls switch Orbit/Free-Fly/First-Person, switch perspective/orthographic cameras, zoom, adjust sensitivity/speed, focus the selected preview object, reset the view, and edit material selection/roughness/metalness.
- Vulkan initialization and frame errors are logged with operation/result details. The fallback screen displays an error state and refreshed timing statistics when the native window supports a known Android pixel format.
- No physical-device installation or on-device rendering/touch test is claimed by this repository setup. Validate camera gestures, camera switching, zoom/pan, and the preview controls on target hardware after the APK is built.
- This is an initial engine foundation, not a complete engine: host tests exercise the CPU PBR reference and light/material data but do not execute Vulkan shaders. Image-based lighting currently uses an unfiltered lat-long environment sample (no HDR prefilter/convolution), and directional shadows are the only shadow type. The general Engine Core input state tracks one primary pointer while the camera controller consumes two pointers for pinch gestures; there is no asset-file importer, audio, physics, terrain, vehicles, or explosions.
