cmake_minimum_required(VERSION 3.22.1)
project(RM LANGUAGES C CXX)

if(NOT ANDROID)
    message(FATAL_ERROR "RM's native target must be configured with the Android NDK toolchain.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CPP_ROOT "${CMAKE_CURRENT_LIST_DIR}/app/src/main/cpp")

# GLSL is the source of truth.  SPIR-V headers are generated into the build
# tree, never copied from a manually maintained bytecode blob.
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(SHADER_SOURCE_DIR "${CPP_ROOT}/Engine/Render/Vulkan/Shaders")
set(SHADER_GENERATED_ROOT "${CMAKE_CURRENT_BINARY_DIR}/generated/shaders")
set(SHADER_GENERATED_INCLUDE "${SHADER_GENERATED_ROOT}/GeneratedShaders")
set(SHADER_GENERATOR "${CMAKE_CURRENT_LIST_DIR}/tools/compile_shaders.py")

if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    set(ANDROID_SHADER_HOST_TAG "linux-x86_64")
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    set(ANDROID_SHADER_HOST_TAG "darwin-x86_64")
elseif(CMAKE_HOST_SYSTEM_NAME STREQUAL "Windows")
    set(ANDROID_SHADER_HOST_TAG "windows-x86_64")
else()
    set(ANDROID_SHADER_HOST_TAG "")
endif()

find_program(GLSLC_EXECUTABLE
    NAMES glslc
    HINTS
        "${CMAKE_ANDROID_NDK}/shader-tools/${ANDROID_SHADER_HOST_TAG}"
        "${ANDROID_NDK}/shader-tools/${ANDROID_SHADER_HOST_TAG}"
        "$ENV{ANDROID_NDK_ROOT}/shader-tools/${ANDROID_SHADER_HOST_TAG}"
        "$ENV{VULKAN_SDK}/bin"
)
find_program(GLSLANG_VALIDATOR_EXECUTABLE NAMES glslangValidator)
if(GLSLC_EXECUTABLE)
    set(RM_SHADER_COMPILER "${GLSLC_EXECUTABLE}")
    set(RM_SHADER_COMPILER_KIND "glslc")
elseif(GLSLANG_VALIDATOR_EXECUTABLE)
    set(RM_SHADER_COMPILER "${GLSLANG_VALIDATOR_EXECUTABLE}")
    set(RM_SHADER_COMPILER_KIND "glslangValidator")
else()
    message(FATAL_ERROR
        "No GLSL compiler found. The Android NDK supplies glslc under "
        "shader-tools/${ANDROID_SHADER_HOST_TAG}; alternatively install "
        "glslc or glslangValidator and put it on PATH.")
endif()

set(RM_SHADER_HEADERS
    "${SHADER_GENERATED_INCLUDE}/MeshShaders.h"
    "${SHADER_GENERATED_INCLUDE}/ParticleShaders.h"
    "${SHADER_GENERATED_INCLUDE}/ShadowShaders.h"
    "${SHADER_GENERATED_INCLUDE}/TriangleShaders.h"
)
set(RM_SHADER_SOURCES
    "${SHADER_SOURCE_DIR}/mesh.vert"
    "${SHADER_SOURCE_DIR}/mesh.frag"
    "${SHADER_SOURCE_DIR}/particle.vert"
    "${SHADER_SOURCE_DIR}/particle.frag"
    "${SHADER_SOURCE_DIR}/particle.comp"
    "${SHADER_SOURCE_DIR}/shadow.vert"
    "${SHADER_SOURCE_DIR}/triangle.vert"
    "${SHADER_SOURCE_DIR}/triangle.frag"
)
add_custom_command(
    OUTPUT ${RM_SHADER_HEADERS}
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${SHADER_GENERATED_INCLUDE}"
    COMMAND "${Python3_EXECUTABLE}" "${SHADER_GENERATOR}"
        --source-dir "${SHADER_SOURCE_DIR}"
        --output-dir "${SHADER_GENERATED_INCLUDE}"
        --compiler "${RM_SHADER_COMPILER}"
        --compiler-kind "${RM_SHADER_COMPILER_KIND}"
    DEPENDS ${RM_SHADER_SOURCES} "${SHADER_GENERATOR}"
    COMMENT "Compiling GLSL shaders to SPIR-V headers"
    VERBATIM
)
add_custom_target(engine_shaders DEPENDS ${RM_SHADER_HEADERS})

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
    "${CPP_ROOT}/Engine/Application/AppModel.cpp"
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
    "${CPP_ROOT}/Platform/Android/native/AndroidLaunch.cpp"
    "${CPP_ROOT}/Platform/Android/native/AndroidSettings.cpp"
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
    "${SHADER_GENERATED_ROOT}"
    "${CMAKE_CURRENT_LIST_DIR}"
    "${CPP_ROOT}"
    "${NATIVE_APP_GLUE_DIR}"
)
add_dependencies(engine_preview engine_shaders)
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

set_target_properties(engine_preview PROPERTIES OUTPUT_NAME "rm")
