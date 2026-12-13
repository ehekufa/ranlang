cmake_minimum_required(VERSION 3.12)
project(cloudline LANGUAGES C)

if(NOT ANDROID OR NOT DEFINED CLOUDLINE_GENERATED_C OR NOT DEFINED CLOUDLINE_RUNTIME)
    message(FATAL_ERROR "Use tools/package-cloudline-android.sh to build the Android game")
endif()

set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(PLATFORM Android CACHE STRING "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../../third_party/raylib" raylib)

add_library(cloudline SHARED "${CLOUDLINE_GENERATED_C}" "${CLOUDLINE_RUNTIME}/ran_runtime.c" ../presentation.c)
target_include_directories(cloudline PRIVATE "${CLOUDLINE_RUNTIME}")
set_target_properties(cloudline PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_compile_options(cloudline PRIVATE -ffp-contract=off)
# Pull the NativeActivity entry point (and its android_main) from static Raylib.
# 16 KiB mapping support is required on newer Android devices.
target_link_options(cloudline PRIVATE -Wl,--undefined=ANativeActivity_onCreate -Wl,-z,max-page-size=16384 -Wl,--no-undefined -Wl,--strip-debug)
target_link_libraries(cloudline PRIVATE raylib dl)
