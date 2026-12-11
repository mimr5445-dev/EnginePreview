# Engine Preview

Engine Preview is the first native Android shell for a future custom 3D engine. It uses **C++20**, the **Android NDK**, **CMake**, **Gradle**, and **Vulkan**. There is no Unity, Unreal, Java rendering layer, or runtime third-party dependency.

On a Vulkan-capable device, the app creates an Android Vulkan surface and swapchain and offers five in-app previews: the original PBR material sample, procedural Earth, heightmap terrain, a low-poly vehicle drive scene, and a visual effects (VFX) test range. The metallic-roughness PBR path combines GGX direct lighting, directional/point/spot lights, directional shadows, ambient irradiance, an equirectangular environment-map foundation, Reinhard tone mapping, and gamma correction. Earth uses generated land/ocean texture data and a view-dependent atmosphere rim; terrain uses generated height samples and camera-distance LOD. The vehicle scene demonstrates a modular chassis, steerable wheels or animated track treads, mass-sensitive acceleration, braking and drag, a follow/orbit camera, and virtual touch controls. Shared mesh/material resources and fixed-size component arrays keep per-frame vehicle updates allocation-free; wheel geometry switches between low/high detail by camera distance. On-screen controls select scenes and cameras, while the HUD reports FPS, engine/GPU frame timing, and estimated GPU resource memory. Vulkan is optional: presentation, depth, and shadow formats are checked at runtime. If Vulkan or a required capability is unavailable, a lightweight software status screen is shown and the detailed reason is written to logcat.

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
  Engine/Vehicle/
    Vehicle.h/.cpp                  Chassis/wheel/track components, lifecycle, dynamics, and model swaps
    VehicleFollowCamera.h/.cpp      Follow target that composes with orbit and pinch zoom
    VehicleTouchController.h/.cpp   Allocation-free steering/brake/throttle pointer mapping
  Engine/VFX/
    ParticleSystem.h/.cpp           Fixed-capacity particle pools, emitters, CPU/GPU state layout
    VfxManager.h/.cpp               Presets, sequences, attachment, LOD, pooling, metrics, and frames
    ParticleTexture.h/.cpp          Deterministic procedural fire/smoke/dust/spark/fog texture atlas
  Engine/Geometry/
    Mesh.h/.cpp                     Immutable indexed vertices, normals, UVs, bounds
    PrimitiveGenerator.h/.cpp       Cached cube, sphere, plane, and cylinder meshes
    PlanetSurface.h/.cpp            Latitude/longitude sphere meshes and procedural Earth albedo
    Terrain.h/.cpp                  Heightmaps, streamed terrain tiles, normals, and 3-level LOD
    Material.h                      Shared metallic-roughness PBR + atmosphere material flag
    Texture2D.h/.cpp                Immutable RGBA8 data with linear/sRGB metadata
  Engine/Lighting/
    SceneLighting.h/.cpp             Bounded directional, point, and spot light sets
    Pbr.h/.cpp                       CPU GGX reference and tone-map helpers for tests
  Core/
    Log.h, Log.cpp                  Existing app/Vulkan log adapter
    RenderSettings.h                Shared background-color setting
  Platform/Android/
    AndroidApp.h, AndroidApp.cpp    NativeActivity lifecycle/event/input bridge,
                                    five preview scenes, VFX controls, and perf logging
    FallbackScreen.h/.cpp           Software error/status screen
  Graphics/Vulkan/
    VulkanRenderer.h/.cpp           Swapchain, PBR/atmosphere meshes, timestamp queries,
                                    estimated GPU memory, shadow map, and overlay
    OverlayLayout.h                 Shared touch/display geometry for preview controls
    Shaders/
      triangle.vert/.frag           Triangle, status text, and touch-panel GLSL
      mesh.vert/.frag               GGX metallic-roughness PBR GLSL
      particle.vert/.frag           Camera-facing billboard particles, atlas, glow, and blending
      particle.comp                 Vulkan compute particle simulation and indirect draw build
      shadow.vert                   Directional depth-map GLSL
      *Shaders.h                    Embedded Vulkan SPIR-V 1.0 bytecode
  main.cpp                          NativeActivity entry point
CMakeLists.txt                       NDK native target and native_app_glue
app/build.gradle                     Android application / ABI configuration
build.gradle, settings.gradle        Gradle project configuration
gradle/wrapper/                     Gradle 8.9 wrapper
.github/workflows/android.yml        Host tests and automated debug APK build
tests/EngineCoreTests.cpp            Host core, terrain, lighting, vehicle, VFX, and camera tests
```

`Platform/Android` owns NativeActivity lifecycle events, Android touch input, and the native surface. `SceneManager` switches between five in-app previews—PBR materials, Earth, a terrain tile, vehicle driving, and the VFX test range—without creating another application or renderer. Each scene supports independently configured perspective/orthographic cameras. The vehicle scene is the default; the bottom-left panel cycles scenes, while the bottom-right panel edits material/scene settings. `Camera` supplies right-handed Vulkan-depth projections, FOV/clipping controls, orbit framing, focus, and free-look transforms. The touch controller supports smoothed one-finger orbit/look, two-finger pinch zoom/dolly and pan, Orbit/Free-Fly/First-Person modes, sensitivity, and movement speed. Vehicle drive input is a separate allocation-free multi-pointer controller so throttle, brake, and left/right steering can be held together with camera gestures.

`PlanetSurfaceGenerator` maps latitude/longitude to a unit direction and generates radius-based indexed spheres with equirectangular UVs. Earth is a 48-by-24 tessellated globe with a deterministic 256-by-128 RGBA8 sRGB land/ocean texture, an animated axial rotation, and a slightly larger shell whose Vulkan fragment path adds a view-angle rim tint. The camera panel switches scenes and cameras, zooms, changes navigation mode/sensitivity/speed, focuses the subject, and resets the view. The vehicle scene is the default; the existing PBR material preview remains available from the same panel.

`TerrainHeightmap` stores normalized single-channel samples and provides bilinear sampling. `TerrainMeshGenerator` creates one selected tile at a time, computes height-gradient normals and repeated UVs, and builds three pre-sized mesh levels. The sample terrain uses a procedural 128-by-128 height field, requests one of 16 tiles, and switches 48/24/12-cell meshes at camera-distance thresholds. Only the active level is submitted initially; Vulkan caches a level only after it is selected. Earth, height, terrain-color, and prior PBR textures are generated in code. **No third-party Earth, heightmap, or terrain image assets are included**, so there are no external texture-license or attribution obligations for these previews.

`VehicleSystem::Vehicle` owns a fixed-capacity set of components for the chassis, cabin, axles, wheels, track treads, and accent meshes. Both procedural vehicle models are generated from existing primitive/mesh data, with material colors supplied by the app. Wheeled mode applies steering and throttle to front/rear wheels, animates wheel spin, and models braking, rolling drag, and mass-dependent acceleration; tracked mode converts throttle and steer input into left/right track speed for skid steering and advances repeating tread pads. Lifecycle operations are Start/Stop/Pause/Resume/Reset, while Update clamps extreme frame deltas and writes all component transforms through `SceneGraph`. Wheel meshes have separate low/high-detail models selected by camera distance; the terrain-friendly vehicle root has no physics or collision dependency. `VehicleFollowCamera` samples the root world transform, keeps a configurable offset/look height, and damps position and zoom without discarding the user's orbit and pinch controls.

`VfxManager` owns a bounded effect-slot pool and reusable fixed-capacity particle pools. Presets cover fire, dense and light smoke, dust, sparks, fog, flash, shockwaves, and a staged cinematic explosion. `ParticleEmitterConfig` controls capacity, emission shape/rate, size, color/alpha, lifetime, speed, spread, gravity, wind, drag, turbulence, rotation, texture, blend mode, and CPU/GPU simulation; `VfxSpawnDesc` adds looping, duration, delay, intensity, scale, and scene-object attachment. Sequential steps use the same clock for synchronized flash/shockwave/fire/spark/smoke timing; stopping a sequence stops all of its children. `VfxFrame` is renderer-neutral and carries CPU instances, GPU spawn/state data, per-effect simulation parameters, render batches, and dynamic flash lights. Vulkan compute particles use storage buffers plus an indirect draw, with a CPU-simulation fallback when compute is unavailable. The VFX scene provides fire, both smoke densities, dust, sparks, and a synchronized virtual explosion, with touch controls for stop/replay and individual loop toggles. Distance LOD lowers emission, far effects are culled, and quality profiles bound total particles and active effects.

`Graphics/Vulkan` keeps the triangle, indexed PBR meshes, lights, shadows, billboard particles, and overlay. The particle shaders use a procedural 8-tile atlas for soft circles, smoke, flames, dust, spark streaks, fog, flash, and shockwave rings; alpha or additive blending, per-particle rotation/size/color, velocity stretching, and glow provide mobile-friendly transparency and lighting cues. The fragment shader uses a compact GGX/Schlick BRDF, bounded directional/point/spot light loops, PCF shadows, an equirectangular environment sample, and a low-cost atmosphere rim branch. Textures use broadly supported RGBA8 UNORM/sRGB formats instead of device-specific compressed formats. The globe texture is 128 KiB; each 48-by-24 sphere buffer is about 65 KiB; the 128-by-128 float heightmap is 64 KiB; and the three terrain tile vertex/index payloads together are about 171 KiB before driver allocation alignment. `VulkanRenderer` estimates mesh, texture, particle-buffer, depth, shadow, and swapchain memory and uses core Vulkan timestamp queries for GPU frame duration when the graphics queue exposes timestamp bits; otherwise the HUD/log reports engine frame delta. The VFX HUD/log adds active/culled effects, live CPU/GPU particle counts, and VFX CPU update time. The memory value is an estimate, not a Vulkan heap-budget measurement. Adreno/Mali hardware performance still needs device testing.

The logger is platform-neutral and Android routes it to logcat. Host C++20 tests cover sphere radius/winding/UVs, latitude-longitude round trips, deterministic land/ocean maps, heightmap sampling, terrain relief/normals/UVs, LOD mesh sizes and threshold transitions, vehicle chassis construction/model replacement, wheeled and tracked motion, braking/coasting/reset lifecycle behavior, mass-dependent acceleration, multi-pointer drive input, follow-camera targeting/zoom, particle-pool reuse, emitter motion/interpolation, procedural atlas data, effect attachment, one-shot and looping lifetimes, stop/pause behavior, synchronized explosion stages, GPU-frame parameters, LOD/culling, effect-slot reuse, dynamic lights, overlay geometry, plus existing lifecycle, hierarchy, material, lighting, and camera tests. A 20-effect/thousands-of-particles host stress case checks bounded updates and reports timing. They validate CPU data generation and motion, not rendered Vulkan output. No GPU model is hard-coded: graphics/presentation queues, swapchain formats/modes, and compatible main/shadow depth formats are queried at runtime.

## Lifecycle and limitations

- NativeActivity start/resume/pause/stop/destroy, focus, window create/destroy, and low-memory events are forwarded into the engine lifecycle.
- Window-size/configuration changes trigger swapchain recreation; a newly created surface rebuilds the Vulkan renderer. The manifest allows normal orientation and screen-size changes.
- Android pointer events feed the reusable primary-touch input state, camera controller, and vehicle touch controller. Bottom panels switch PBR/Earth/Terrain/Vehicle/VFX scenes, camera modes and projections, zoom, sensitivity, movement speed, focus/reset, material values, and terrain/vehicle LOD overrides. In the vehicle scene, the left/right screen edges steer and the bottom split controls brake/throttle; vehicle actions provide drive mode, start/pause/resume, reset, follow camera, and wheel LOD controls. In the VFX scene, the action panel triggers/stops the cinematic explosion and toggles fire, both smoke densities, dust, and sparks; scene reset restarts the timed effect showcase.
- Vulkan reports estimated resource memory and GPU frame time when timestamp queries are supported; otherwise it reports engine frame delta. Vulkan initialization/frame errors go to logcat, and the fallback screen displays refreshed timing statistics.
- No Android emulator or physical-device rendering/touch run is available in this repository environment. Earth/terrain/particle shader output, Adreno/Mali frame time, memory behavior, and visual quality still require target-device verification; capture screenshots on-device after installing the APK. Host VFX stress timings are CPU-only and are not GPU frame-time or device-performance measurements.
- This remains an engine foundation: CPU tests validate data and mesh generation but do not execute Vulkan shaders. GPU particle simulation is available only when the selected graphics queue family supports compute and the required workgroup limits; the renderer reports and falls back to CPU simulation. Image-based lighting uses an unfiltered lat-long sample and directional shadows are the only shadow type. The core input state tracks one primary pointer while the camera and vehicle controllers consume multi-pointer gesture state. Vehicle motion is kinematic and intentionally has no collision, suspension, terrain-height, drivetrain, or rigid-body simulation; there is no asset importer, audio, rigid-body physics, or gameplay damage. The virtual explosion is a visual/audio-free cinematic effect, not a physics simulation.
