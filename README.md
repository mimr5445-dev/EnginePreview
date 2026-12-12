# RM

**RM محرك العاب** — محرك C++20/Vulkan قابل للتوسع وتطبيقاته داخل المستودع تجارب منفصلة وليست جزءاً من النواة.

## نظام المستودع والذاكرة

- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md): المعمارية وقواعد الطبقات
  والإصدارات وسلم التحقق وخارطة الترحيل.
- [`docs/knowledge/README.md`](docs/knowledge/README.md): الذاكرة الحية
  للمهام والنتائج والفشل والملاحظات والأفكار والمهارات.
- [`docs/knowledge/COLLABORATION.md`](docs/knowledge/COLLABORATION.md):
  الاستلام الذاتي والعقود والتعاون بين الوكلاء.
- [`docs/PROGRESS.md`](docs/PROGRESS.md): لوحة **مولّدة** من
  `docs/knowledge/tasks/`؛ لا تُحرّر يدوياً.

قبل العمل:

```sh
python3 tools/kb.py onboard
python3 tools/kb.py task next --agent <معرّفك> --claim   # يستلم ويدفع فوراً
python3 tools/kb.py task start <ID> --agent <معرّفك>    # بعد ظهور الاستلام بعيداً
```

لا تبدأ التنفيذ إذا فشل دفع الاستلام. وبعد إكمال النتيجة والفحوص:

```bash
python3 tools/kb.py task complete <ID> --agent <معرّفك>
python3 tools/kb.py task board > docs/PROGRESS.md
python3 tools/kb.py check
python3 tools/ship.py --task <ID> --agent <معرّفك>       # PR ثم CI ثم دمج تلقائي
```

الدمج لا يحتاج سؤالاً لكل مهمة: `ship.py` ينتظر نجاح CI ويدمج، ويفشل دون
دمج إذا كانت النتيجة ناقصة أو أي فحص أحمر. المهام التالية تظهر تلقائياً
بحسب الاعتماديات ونتائج `ready`.

## تطبيق المحرك والتطبيقات

يفتح APK الآن على **الشاشة الرئيسية لتطبيق RM Engine**، لا على لعبة أو معاينة.
توفر الواجهة العربية/الإنجليزية إدارة مشاهد المحرك، وكتالوج التطبيقات،
والإعدادات المحفوظة، وشاشة التشخيص، وزر عودة من عارض Vulkan. تطبيق
**Frontline Command** تطبيق مستقل داخل `samples/` ويُبنى فوق المحرك؛ ليس
مرجعاً للبنية العامة ولا يُقدَّم كبديل عن تطبيق المحرك.

The Android launcher is a native Java application shell; the viewport remains
a **C++20 / Vulkan** `NativeActivity`. There is no Unity, Unreal, Java rendering
layer, TypeScript gameplay runtime, or runtime third-party dependency. The
shell handles navigation, bilingual UI, settings, and reports, while the native
engine owns scenes, cameras, simulation, rendering, and diagnostics.

The uploaded `rok-main.zip` reference inspired the military-scenario concept: a geographic battlefield, blue/red forces, land/air/naval units, movement and attack orders, scenario scripting concepts, artillery/missile strikes, and scenario objectives. This repository is **not a port** of the reference web application or its engine. Gameplay, presentation, input, progression, and tests are implemented from scratch in C++20 using our existing scene, vehicle, geometry, lighting, VFX, and Vulkan systems. Five engine scenes and the vehicle/VFX systems remain available from the engine scene catalog.

## Application shell and engine scenes

The Android launcher and activity label are **RM**, the native library is
`librm.so`, and the CI artifact is `rm-release-apk-<run number>`. The Gradle
namespace is `dev.mimr5445.rm`. The installed `applicationId` intentionally
remains `com.frontlinecommand.game` until D-002 is confirmed, because changing
it changes the upgrade identity of every existing install.

The APK opens the RM home screen. Engine scenes run in the Vulkan viewport,
and Frontline Command is launched from Applications. The sample includes a
six-mission campaign, an all-map skirmish mode, three difficulty levels,
mission briefings, guided first-mission controls, persistent
unlocks/settings/best scores, star ratings, sound effects, and a complete
victory/defeat/retry loop.

| Shell area | Function |
|---|---|
| Engine scenes | PBR Material Studio, Earth Orbit, Terrain Explorer, Vehicle Dynamics, VFX Studio |
| Applications | Frontline Command and future independent samples |
| Settings | Arabic/English, VFX quality, camera sensitivity, sound, performance HUD, background |
| Diagnostics | Read, refresh, and share the native `rm-diagnostics.txt` report |
| Viewport | HOME and DIAG controls, camera panels, scene switching, lifecycle, Vulkan/fallback rendering |

| Mission | Battlefield | Objective |
|---|---|---|
| Valley — River Crossing | River, bridges, forests/highlands | Eliminate the eastern force |
| Strait — Naval Blockade | Central channel and coastal corridor | Break the naval blockade with ships, drones, and coastal units |
| Desert — Armored Storm | Open desert and mountain passes | Defeat the armored column; air strikes are decisive |
| Canyon — Siege Line | Highland corridor and river crossing | Survive the siege and its reinforcement waves |
| Harbor — Amphibious Assault | Defended coastline and mountain pass | Hold the capture zone for 10 seconds, or destroy the garrison |
| Citadel — Final Offensive | Fortified final battlefield | Win a multi-wave combined-arms battle and defeat the garrison |

Mission types are not just new labels: annihilation missions require destroying the enemy, survival missions use the mission clock as a countdown to relief, and the harbor mission has a visible capture zone with hold/regression progress. Canyon, Harbor, and Citadel also receive deterministic reinforcement waves; Canyon and Citadel include allied relief columns. Campaign victory unlocks the next mission and records a 1–3 star rating and score based on survival, time, kills, and difficulty. Skirmish makes every battlefield available immediately without changing campaign progression.

### Controls and game loop

- **Tap a blue unit** to select it. The HUD shows friendly/enemy counts, remaining time, command points, speed, selected unit health, kills, and the active objective.
- **Tap ground** to issue a terrain-aware movement order. **Tap an enemy** for an explicit attack order. Units also acquire nearby targets and fire automatically. The **HOLD** half of the unit button stops the selected unit and clears its target.
- **Right half of STRIKE** arms a 40-CP air strike; tap the battlefield to designate the impact point. The left half cancels it.
- **One-finger drag** pans the tactical camera and **pinch** zooms. Camera movement does not issue orders.
- Large touch-panel buttons provide pause/resume, next-unit selection, hold, speed, retry, menu, campaign pagination, difficulty, VFX quality, sound on/off, and save reset. Briefing, settings, help, victory, and defeat screens have their own controls.
- Every mission follows briefing/deployment, orders and combat, objective tracking, victory/defeat, score and progression, then retry or the next mission. The first mission starts with short contextual control prompts; the prompt sequence is saved as completed and can be restored by resetting the profile. Progress is saved in the app's private internal storage.
- Recorded CC0 sound effects cover unit selection, orders, gunfire, cannon and artillery fire, missiles, torpedoes, explosions, alerts, reinforcements, naval horns, aircraft, and mission results. Audio uses Android's SoundPool with a bounded stream count, per-effect throttling, volume control, a persistent sound toggle, and automatic suspension while the app is backgrounded. See `AUDIO_LICENSES.md`.

Terrain matters: land units cannot enter water or mountains, ships require water, aircraft fly over terrain, and A* pathfinding routes units around blocked cells. Infantry, armored vehicles, tanks, artillery, drones, warships, air-defense vehicles, and rocket launchers have distinct health, range, speed, damage, projectile, sight, and area-effect parameters. Three difficulty levels adjust health and damage rather than only changing a label.

The renderer uses metallic-roughness PBR, directional shadows, procedural low-poly unit models, scenario-specific terrain palettes and lighting, gently animated water, animated selection/target/objective/strike rings, floating health bars, and the existing pooled VFX system for sparks, impacts, explosions, and strike effects. Armored-car visuals instantiate the engine's `VehicleSystem::Vehicle` wheeled chassis, so the game and the engine vehicle scene share the same vehicle implementation. Global VFX quality can be changed in Settings. Vulkan is optional at install time: if initialization fails, the app shows the software diagnostic screen and writes the detailed reason to logcat.

## Requirements

- JDK 17
- Android SDK Platform 35 and Build Tools 35.0.0
- Android NDK 27.2.12479018
- CMake 3.22.1 (installed from the Android SDK)
- Android Gradle Plugin 8.7.3 / Gradle 8.9 (provided by the Gradle wrapper)

The Vulkan feature is declared optional in the manifest. The application can therefore be installed on devices without Vulkan and show the fallback screen instead of being rejected by the package installer.

## Build an APK

Install the SDK components above using Android Studio's SDK Manager, or with `sdkmanager`:

```sh
sdkmanager --licenses
sdkmanager \
  "platforms;android-35" \
  "build-tools;35.0.0" \
  "cmake;3.22.1" \
  "ndk;27.2.12479018"
```

Build an optimized release APK from the repository root:

```sh
./gradlew assembleRelease
```

The release APK is created at `app/build/outputs/apk/release/app-release.apk`; `assembleDebug` also remains available. APKs package `arm64-v8a`, `armeabi-v7a`, and `x86_64` native libraries. To install and launch on a connected Android device:

```sh
adb install -r app/build/outputs/apk/release/app-release.apk
adb shell am start -n com.frontlinecommand.game/dev.mimr5445.rm.HomeActivity
```

For initialization, gameplay, and rendering diagnostics:

```sh
adb logcat -s RM
```

Launch opens the RM home screen in a landscape sensor layout. Engine settings are stored in `internalDataPath/rm_engine_settings.txt`; Frontline Command progress, unlocks, best scores, stars, difficulty, VFX quality, sound preference, and tutorial completion are stored in `internalDataPath/frontline_progress.txt`. The shell and native viewport share the settings file, and changing sound inside the sample updates the shared sound preference. Uninstalling the app or clearing its data resets both files. No network permission or account is required.

Every scene has a **DIAG** button in the top-right corner. It switches to an
in-app diagnostics screen and writes `rm-diagnostics.txt` once per second while
open. The report records the actual Vulkan/fallback render path, GPU and driver
versions, FPS, frame time and its timing source, draw calls, estimated GPU
memory, scene, and frame count. The file is stored in the app-specific external
files directory (`Android/data/com.frontlinecommand.game/files/` on normal
installations, with an internal-data fallback) so it can be copied from the
device and attached as evidence; logcat also prints its full path. Device
screenshots and the report itself remain required before claiming L4/L5
verification; a host test or APK build is not a substitute.

## GitHub Actions

`.github/workflows/ci.yml` runs `tools/check_layers.py` and its tests, so a new
C/C++ include that crosses the documented engine/platform/sample boundaries
fails the build. It also runs `tools/compile_shaders.py --check`: every
checked-in `*Shaders.h` records its GLSL source hashes and SPIR-V body hashes,
and a stale or edited header fails CI. During the Android build, CMake uses the
NDK's `glslc` to compile the GLSL into fresh headers under the build directory;
the checked-in bytecode is never an input to the APK. The header check needs no
compiler, while the Android build fails if any GLSL source does not compile. `.github/workflows/android.yml` runs the dependency-free C++20
Engine Core tests and builds `assembleRelease` on every push and pull request;
it can also be run manually. A successful run uploads **`app-release.apk`** as
the `rm-release-apk-<run number>` artifact for 14 days. The
workflow installs the pinned SDK, NDK, and CMake packages and emits test,
Gradle, and CMake errors in the job log.

## Architecture

```text
app/src/main/AndroidManifest.xml
app/src/main/java/dev/mimr5445/rm/
  HomeActivity.java                 Arabic/English engine home and continue action
  CatalogActivity.java              Engine scene and application catalog
  SettingsActivity.java             Persistent language/quality/camera/audio controls
  DiagnosticsActivity.java          Report viewer and sharing
  EngineSettings.java               Shared settings schema and file persistence
  SceneCatalog.java                 Stable scene/application identifiers and copy
  DiagnosticsStore.java             Native report discovery and summaries
  Ui.java                           Dependency-free Android shell widgets
app/src/main/cpp/
  Engine/Application/
    AppModel.h/.cpp                 Platform-neutral settings, scene catalog, and
                                    C++20 host-tested persistence format
  Engine/Core/
    Application/                    Platform-neutral lifecycle state machine
    Logger/                         Injectable logging sink and formatting
    Time/                           steady-clock delta/elapsed/frame counters
    Input/                          Platform-neutral primary-touch state
    Math/                           Vector2, Vector3, Matrix4, Quaternion
    Transform/                      Position, rotation, scale, local/world matrices
    Engine.h/.cpp                   Core lifecycle, time, scene, and input coordinator
  Engine/Game/
    samples/frontline_command/TacticsGame.h/.cpp
                                   Deterministic RTS simulation: campaign/skirmish flow,
                                    six scenarios, mission objectives, terrain, A* paths,
                                    combat, strikes, reinforcement waves, AI, and win/loss state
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
    AndroidApp.h                    Public NativeActivity entry point
    native/
      AndroidInternal.h             Shared ActivityState and internal contracts
      AndroidApp.cpp                Lifecycle callbacks, main loop, and perf logging
      AndroidInput.cpp              Touch routing, game gestures, and control panels
      AndroidOverlay.cpp            HUD/action text and fallback statistics
      AndroidLaunch.cpp             Reads the Android shell scene selection
      AndroidSettings.cpp           Loads/applies/shares rm_engine_settings.txt
      AndroidDiagnostics.h/.cpp     Report formatting, bounded overlay, and file output
      AndroidDiagnosticsController.cpp
                                    Runtime metrics sampling and periodic save
      PreviewScenes.cpp             PBR, Earth, terrain, and vehicle scenes
      PreviewControls.cpp           Scene cameras, material controls, and LOD
      VfxScene.cpp                  VFX studio, loops, and GPU fallback
    GameAudio.h/.cpp                Android SoundPool bridge with host-safe no-op
                                    behavior, bounded streams, and throttled cues
    FallbackScreen.h/.cpp           Software error/status screen
  samples/frontline_command/
    TacticsGame.h/.cpp              Sample-owned tactical simulation
    android/WarGame.h/.cpp          Sample-owned playable scene/HUD/orders,
                                    tactical camera, procedural unit visuals,
                                    tutorial, persistence, and VFX/audio events
  Engine/Render/Vulkan/
    VulkanRenderer.h/.cpp           Device, initialization, metrics, and renderer lifetime
    VulkanFrame.cpp                 Scene uniforms, draw submission, present, and frame timing
    VulkanSwapchain.cpp             Swapchain, depth, framebuffer, and synchronization resources
    VulkanPipelines.cpp             Graphics, mesh, shadow, and particle pipelines
    VulkanResources.cpp             Lighting, texture, material, and mesh GPU resources
    VulkanParticleResources.cpp     GPU particle buffers, descriptors, and draw preparation
    VulkanInternal.h                Shared Vulkan helper types and constants
    OverlayLayout.h                 Shared touch/display geometry for viewport controls
    Shaders/
      triangle.vert/.frag           Triangle, status text, and large touch-panel GLSL
      mesh.vert/.frag               GGX metallic-roughness PBR GLSL
      particle.vert/.frag           Camera-facing billboard particles, atlas, glow, and blending
      particle.comp                 Vulkan compute particle simulation and indirect draw build
      shadow.vert                   Directional depth-map GLSL
      *Shaders.h                    Generated SPIR-V 1.0 evidence with source/body hashes
                                    (CMake recompiles GLSL into the build tree)
  main.cpp                          NativeActivity entry point
CMakeLists.txt                       NDK target and automatic GLSL -> SPIR-V generation
tools/compile_shaders.py             Shader generator, deterministic header checks
app/build.gradle                     Android application / ABI configuration
build.gradle, settings.gradle        Gradle project configuration
gradle/wrapper/                     Gradle 8.9 wrapper
.github/workflows/android.yml        Host tests and automated release APK build
tests/EngineCoreTests.cpp            Host core, terrain, lighting, vehicle, VFX, camera,
                                    and gameplay simulation tests
```

`Platform/Android` owns the NativeActivity lifecycle, Android touch input, and the native surface. The Java shell owns navigation, settings, and reports but never rendering. `SceneManager` owns the active sample scene or the five engine scenes—PBR materials, Earth, terrain, vehicle dynamics, and VFX—without creating another renderer. Each scene supports independently configured perspective/orthographic cameras. `WarGame` builds the mission menu and battlefield scenes, translates touch gestures into selection/orders/camera controls, formats the game HUD/action panels, presents procedural units and health bars, and maps deterministic combat events into VFX. The bottom-left panel cycles scenes in engine-scene mode, while the bottom-right panel edits material/scene settings. `Camera` supplies right-handed Vulkan-depth projections, FOV/clipping controls, orbit framing, focus, and free-look transforms. The touch controller supports smoothed one-finger orbit/look, two-finger pinch zoom/dolly and pan, Orbit/Free-Fly/First-Person modes, sensitivity, and movement speed. Vehicle drive input is a separate allocation-free multi-pointer controller so throttle, brake, and left/right steering can be held together with camera gestures.

`PlanetSurfaceGenerator` maps latitude/longitude to a unit direction and generates radius-based indexed spheres with equirectangular UVs. Earth is a 48-by-24 tessellated globe with a deterministic 256-by-128 RGBA8 sRGB land/ocean texture, an animated axial rotation, and a slightly larger shell whose Vulkan fragment path adds a view-angle rim tint. In engine-scene mode, the camera panel switches scenes and cameras, zooms, changes navigation mode/sensitivity/speed, focuses the subject, and resets the view. The game uses a separate orthographic tactical camera and gesture path so camera drags are never mistaken for unit orders. The PBR material studio remains available from the engine scene catalog and the in-viewport scene control.

`TerrainHeightmap` stores normalized single-channel samples and provides bilinear sampling. `TerrainMeshGenerator` creates one selected tile at a time, computes height-gradient normals and repeated UVs, and builds three pre-sized mesh levels. The sample terrain uses a procedural 128-by-128 height field, requests one of 16 tiles, and switches 48/24/12-cell meshes at camera-distance thresholds. Only the active level is submitted initially; Vulkan caches a level only after it is selected. Earth, height, terrain-color, and prior PBR textures are generated in code. **No third-party Earth, heightmap, or terrain image assets are included**, so there are no external texture-license or attribution obligations for these procedural scenes.

`VehicleSystem::Vehicle` owns a fixed-capacity set of components for the chassis, cabin, axles, wheels, track treads, and accent meshes. Both procedural vehicle models are generated from existing primitive/mesh data, with material colors supplied by the app. Wheeled mode applies steering and throttle to front/rear wheels, animates wheel spin, and models braking, rolling drag, and mass-dependent acceleration; tracked mode converts throttle and steer input into left/right track speed for skid steering and advances repeating tread pads. Lifecycle operations are Start/Stop/Pause/Resume/Reset, while Update clamps extreme frame deltas and writes all component transforms through `SceneGraph`. Wheel meshes have separate low/high-detail models selected by camera distance; the terrain-friendly vehicle root has no physics or collision dependency. `VehicleFollowCamera` samples the root world transform, keeps a configurable offset/look height, and damps position and zoom without discarding the user's orbit and pinch controls.

`TacticsGame` now lives under `samples/frontline_command/` as sample-owned gameplay, outside the reusable engine core. `WarGame` keeps the military presentation in the game layer while reusing engine systems: armored cars are `VehicleSystem::Vehicle` instances, and combat events spawn `VfxManager` effects. `TacticsGame` is independent of Android and Vulkan. It owns terrain cells, unit state, deterministic RNG, fixed-step updates, terrain/domain-aware A* pathfinding, target acquisition, projectile/area damage, AI, command points, timed air strikes, campaign unlocks, annihilation/survival/capture objectives, reinforcement schedules, scoring, and victory/defeat transitions. `WarGame` is a presentation/input adapter over that simulation rather than a second gameplay implementation.

`VfxManager` owns a bounded effect-slot pool and reusable fixed-capacity particle pools. Presets cover fire, dense and light smoke, dust, sparks, fog, flash, shockwaves, and a staged cinematic explosion. `ParticleEmitterConfig` controls capacity, emission shape/rate, size, color/alpha, lifetime, speed, spread, gravity, wind, drag, turbulence, rotation, texture, blend mode, and CPU/GPU simulation; `VfxSpawnDesc` adds looping, duration, delay, intensity, scale, and scene-object attachment. Sequential steps use the same clock for synchronized flash/shockwave/fire/spark/smoke timing; stopping a sequence stops all of its children. `VfxFrame` is renderer-neutral and carries CPU instances, GPU spawn/state data, per-effect simulation parameters, render batches, and dynamic flash lights. Vulkan compute particles use storage buffers plus an indirect draw, with a CPU-simulation fallback when compute is unavailable. The VFX scene provides fire, both smoke densities, dust, sparks, and a synchronized virtual explosion, with touch controls for stop/replay and individual loop toggles. Distance LOD lowers emission, far effects are culled, and quality profiles bound total particles and active effects.

`Engine/Render/Vulkan` keeps the triangle, indexed PBR meshes, lights, shadows, billboard particles, and overlay. The particle shaders use a procedural 8-tile atlas for soft circles, smoke, flames, dust, spark streaks, fog, flash, and shockwave rings; alpha or additive blending, per-particle rotation/size/color, velocity stretching, and glow provide mobile-friendly transparency and lighting cues. The fragment shader uses a compact GGX/Schlick BRDF, bounded directional/point/spot light loops, PCF shadows, an equirectangular environment sample, and a low-cost atmosphere rim branch. Textures use broadly supported RGBA8 UNORM/sRGB formats instead of device-specific compressed formats. The globe texture is 128 KiB; each 48-by-24 sphere buffer is about 65 KiB; the 128-by-128 float heightmap is 64 KiB; and the three terrain tile vertex/index payloads together are about 171 KiB before driver allocation alignment. `VulkanRenderer` estimates mesh, texture, particle-buffer, depth, shadow, and swapchain memory and uses core Vulkan timestamp queries for GPU frame duration when the graphics queue exposes timestamp bits; otherwise the HUD/log reports engine frame delta. The VFX HUD/log adds active/culled effects, live CPU/GPU particle counts, and VFX CPU update time. The memory value is an estimate, not a Vulkan heap-budget measurement. Adreno/Mali hardware performance still needs device testing.

The logger is platform-neutral and Android routes it to logcat. Gameplay tests exercise all six mission win paths, survival and capture objectives, reinforcement arrival and rendering, difficulty scaling, deterministic simulation, campaign/skirmish/menu transitions, HUD content, and save/load of profile settings. Engine host tests cover sphere radius/winding/UVs, latitude-longitude round trips, deterministic land/ocean maps, heightmap sampling, terrain relief/normals/UVs, LOD mesh sizes and threshold transitions, vehicle chassis construction/model replacement, wheeled and tracked motion, braking/coasting/reset lifecycle behavior, mass-dependent acceleration, multi-pointer drive input, follow-camera targeting/zoom, particle-pool reuse, emitter motion/interpolation, procedural atlas data, effect attachment, one-shot and looping lifetimes, stop/pause behavior, synchronized explosion stages, GPU-frame parameters, LOD/culling, effect-slot reuse, dynamic lights, overlay geometry, plus existing lifecycle, hierarchy, material, lighting, and camera tests. A 20-effect/thousands-of-particles host stress case checks bounded updates and reports timing. They validate CPU data generation and motion, not rendered Vulkan output. No GPU model is hard-coded: graphics/presentation queues, swapchain formats/modes, and compatible main/shadow depth formats are queried at runtime.

## Lifecycle and limitations

- NativeActivity start/resume/pause/stop/destroy, focus, window create/destroy, and low-memory events are forwarded into the engine lifecycle.
- Window-size/configuration changes trigger swapchain recreation; a newly created surface rebuilds the Vulkan renderer. The manifest allows normal orientation and screen-size changes.
- Android pointer events feed the reusable primary-touch input state, game order/camera gestures, camera controller, and vehicle touch controller. Game touch handling separates tap, drag, pinch, and action-panel gestures so camera movement does not issue accidental orders. In engine-scene mode, bottom panels switch PBR/Earth/Terrain/Vehicle/VFX scenes, camera modes and projections, zoom, sensitivity, movement speed, focus/reset, material values, and terrain/vehicle LOD overrides. In the vehicle scene, the left/right screen edges steer and the bottom split controls brake/throttle; vehicle actions provide drive mode, start/pause/resume, reset, follow camera, and wheel LOD controls. In the VFX scene, the action panel triggers/stops the cinematic explosion and toggles fire, both smoke densities, dust, and sparks; scene reset restarts the timed effect showcase.
- Vulkan reports estimated resource memory and GPU frame time when timestamp queries are supported; otherwise it reports engine frame delta. Vulkan initialization/frame errors go to logcat, and the fallback screen displays refreshed timing statistics.
- No Android emulator or physical-device rendering/touch run is available in this repository environment. Earth/terrain/game/particle shader output, touch ergonomics, Adreno/Mali frame time, memory behavior, and visual quality still require target-device verification; capture screenshots and profiling data on-device after installing the APK. Host VFX stress timings are CPU-only and are not GPU frame-time or device-performance measurements.
- This is a gameplay-first first release, not a claim of production-grade rendering or simulation. CPU tests validate gameplay state and data/mesh generation but do not execute Vulkan shaders. GPU particle simulation is available only when the selected graphics queue family supports compute and the required workgroup limits; the renderer reports and falls back to CPU simulation. Image-based lighting uses an unfiltered lat-long sample and directional shadows are the only shadow type. The core input state tracks one primary pointer while the game, camera, and vehicle controllers consume multi-pointer gesture state. Combat, movement, and explosions are deterministic gameplay approximations, not rigid-body physics. Vehicle motion is kinematic and intentionally has no collision, suspension, terrain-height, drivetrain, or rigid-body simulation; there is no asset importer, streaming music system, or physics-based destruction. Sound effects are short preloaded recordings rather than positional 3D audio.
