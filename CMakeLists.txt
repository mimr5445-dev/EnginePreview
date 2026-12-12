cmake_minimum_required(VERSION 3.22.1)
project(RM LANGUAGES C CXX)

if(NOT ANDROID)
    message(FATAL_ERROR "Engine Preview's native target must be configured with the Android NDK toolchain.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CPP_ROOT "${CMAKE_CURRENT_LIST_DIR}/app/src/main/cpp")
if(CMAKE_ANDROID_NDK)
    set(ANDROID_NDK_ROOT "${CMAKE_ANDROID_NDK}")
elseif(ANDROID_NDK)
    set(ANDROID_NDK_ROOT "${ANDROID_NDK}")
else()
    message(FATAL_ERROR "The Android NDK root was not supplied by the Android CMake toolchain.")
endif()
set(NATIVE_APP_GLUE_DIR "${ANDROID_NDK_ROOT}/sources/android/native_app_glue")
if(NOT EXISTS "${NATIVE_APP_GLUE_DIR}/android_native_app_glue.c")
    message(FATAL_ERROR "Android native_app_glue was not found under ${NATIVE_APP_GLUE_DIR}. Check the configured Android NDK.")
endif()

add_library(engine_preview SHARED
    "${NATIVE_APP_GLUE_DIR}/android_native_app_glue.c"
    "${CPP_ROOT}/main.cpp"
    "${CPP_ROOT}/Core/Log.cpp"
    "${CPP_ROOT}/Engine/Core/Application/Application.cpp"
    "${CPP_ROOT}/Engine/Core/Logger/Logger.cpp"
    "${CPP_ROOT}/Engine/Core/Time/Time.cpp"
    "${CPP_ROOT}/Engine/Core/Input/Input.cpp"
    "${CPP_ROOT}/Engine/Core/Engine.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/samples/frontline_command/TacticsGame.cpp"
    "${CPP_ROOT}/Engine/Scene/Camera.cpp"
    "${CPP_ROOT}/Engine/Scene/CameraTouchController.cpp"
    "${CPP_ROOT}/Engine/Scene/Scene.cpp"
    "${CPP_ROOT}/Engine/Scene/SceneGraph.cpp"
    "${CPP_ROOT}/Engine/Scene/SceneManager.cpp"
    "${CPP_ROOT}/Engine/Scene/SceneObject.cpp"
    "${CPP_ROOT}/Engine/Vehicle/Vehicle.cpp"
    "${CPP_ROOT}/Engine/Vehicle/VehicleFollowCamera.cpp"
    "${CPP_ROOT}/Engine/Vehicle/VehicleTouchController.cpp"
    "${CPP_ROOT}/Engine/VFX/ParticleSystem.cpp"
    "${CPP_ROOT}/Engine/VFX/ParticleTexture.cpp"
    "${CPP_ROOT}/Engine/VFX/VfxManager.cpp"
    "${CPP_ROOT}/Engine/Geometry/Mesh.cpp"
    "${CPP_ROOT}/Engine/Geometry/PrimitiveGenerator.cpp"
    "${CPP_ROOT}/Engine/Geometry/PlanetSurface.cpp"
    "${CPP_ROOT}/Engine/Geometry/Terrain.cpp"
    "${CPP_ROOT}/Engine/Geometry/Texture2D.cpp"
    "${CPP_ROOT}/Engine/Lighting/Pbr.cpp"
    "${CPP_ROOT}/Engine/Lighting/SceneLighting.cpp"
    "${CPP_ROOT}/Platform/Android/native/AndroidApp.cpp"
    "${CPP_ROOT}/Platform/Android/native/AndroidDiagnostics.cpp"
    "${CPP_ROOT}/Platform/Android/native/AndroidDiagnosticsController.cpp"
    "${CPP_ROOT}/Platform/Android/native/AndroidInput.cpp"
    "${CPP_ROOT}/Platform/Android/native/AndroidOverlay.cpp"
    "${CPP_ROOT}/Platform/Android/native/PreviewScenes.cpp"
    "${CPP_ROOT}/Platform/Android/native/PreviewControls.cpp"
    "${CPP_ROOT}/Platform/Android/native/VfxScene.cpp"
    "${CPP_ROOT}/Platform/Android/FallbackScreen.cpp"
    "${CPP_ROOT}/Platform/Android/GameAudio.cpp"
    "${CMAKE_CURRENT_LIST_DIR}/samples/frontline_command/android/WarGame.cpp"
    "${CPP_ROOT}/Engine/Render/Vulkan/VulkanRenderer.cpp"
    "${CPP_ROOT}/Engine/Render/Vulkan/VulkanFrame.cpp"
    "${CPP_ROOT}/Engine/Render/Vulkan/VulkanParticleResources.cpp"
    "${CPP_ROOT}/Engine/Render/Vulkan/VulkanPipelines.cpp"
    "${CPP_ROOT}/Engine/Render/Vulkan/VulkanResources.cpp"
    "${CPP_ROOT}/Engine/Render/Vulkan/VulkanSwapchain.cpp"
)

target_include_directories(engine_preview PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CPP_ROOT}"
    "${NATIVE_APP_GLUE_DIR}"
)
target_compile_definitions(engine_preview PRIVATE VK_USE_PLATFORM_ANDROID_KHR)
target_compile_options(engine_preview PRIVATE -Wall -Wextra -Wpedantic)

find_library(ANDROID_LIBRARY android REQUIRED)
find_library(LOG_LIBRARY log REQUIRED)
find_library(VULKAN_LIBRARY vulkan REQUIRED)

target_link_libraries(engine_preview PRIVATE
    "${ANDROID_LIBRARY}"
    "${LOG_LIBRARY}"
    "${VULKAN_LIBRARY}"
)

set_target_properties(engine_preview PROPERTIES OUTPUT_NAME "frontline_command")
