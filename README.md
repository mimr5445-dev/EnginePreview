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

`.github/workflows/android.yml` builds `assembleDebug` on every push and pull request, and can also be run manually. A successful run uploads **`app-debug.apk`** as the `engine-preview-debug-apk-<run number>` artifact for 14 days. The workflow installs the pinned SDK, NDK, and CMake packages and emits Gradle/CMake errors in the job log.

## Architecture

```text
app/src/main/AndroidManifest.xml
app/src/main/cpp/
  Core/
    Log.h, Log.cpp                 Android logging boundary
    RenderSettings.h               Shared background-color setting
  Platform/Android/
    AndroidApp.h, AndroidApp.cpp   NativeActivity lifecycle/event loop
    FallbackScreen.h/.cpp          Visible software error/status screen
  Graphics/Vulkan/
    VulkanRenderer.h/.cpp          Vulkan instance, device, surface,
                                   swapchain, pipeline, synchronization
    Shaders/
      triangle.vert, triangle.frag GLSL shader sources
      TriangleShaders.h            Embedded Vulkan SPIR-V 1.0 bytecode
  main.cpp                         NativeActivity entry point
CMakeLists.txt                      NDK native target and native_app_glue
app/build.gradle                    Android application / ABI configuration
build.gradle, settings.gradle       Gradle project configuration
gradle/wrapper/                    Gradle 8.9 wrapper
.github/workflows/android.yml       Automated debug APK build
```

`Platform/Android` owns NativeActivity lifecycle events and surface lifetime. `Graphics/Vulkan` owns Vulkan resources and frame submission; it does not own Android lifecycle callbacks. The first renderer intentionally uses one frame in flight, a color-only render pass, and a vertex-index-generated triangle. GLSL sources are kept beside a generated SPIR-V header so the Android build does not need an external shader compiler.

To change the clear color, edit `Core/RenderSettings.h`; that setting is used by both Vulkan rendering and the software fallback. No GPU model is hard-coded. The renderer selects a physical device at runtime based on graphics/presentation queues, Android surface formats/modes, and `VK_KHR_swapchain` support.

## Lifecycle and limitations

- NativeActivity pause, focus, window create/destroy, and low-memory events are handled in the native event loop.
- Window-size/configuration changes trigger swapchain recreation; a newly created surface rebuilds the Vulkan renderer. The manifest allows normal orientation and screen-size changes.
- Vulkan initialization and frame errors are logged with operation/result details. The fallback screen displays an error state when the native window supports a known Android pixel format.
- No physical-device installation or on-device rendering test is claimed by this repository setup. Validate the APK on target hardware (including the Galaxy Note 20 Ultra) after building it.
- This is an initial rendering host, not a complete engine: there is no input system, asset pipeline, scene graph, audio, or advanced renderer yet.
