cmake_minimum_required(VERSION 3.12)
project(lastletter LANGUAGES C)

if(NOT ANDROID OR NOT DEFINED LAST_LETTER_GENERATED_C OR NOT DEFINED LAST_LETTER_RUNTIME)
    message(FATAL_ERROR "Use tools/package-last-letter-android.sh to build the Android game")
endif()

set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(PLATFORM Android CACHE STRING "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../../third_party/raylib" raylib)

add_library(lastletter SHARED "${LAST_LETTER_GENERATED_C}" "${LAST_LETTER_RUNTIME}/ran_runtime.c"
    "${CMAKE_CURRENT_LIST_DIR}/../../../addons/raylib/raylib.c")
target_include_directories(lastletter PRIVATE "${LAST_LETTER_RUNTIME}")
set_target_properties(lastletter PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
target_link_options(lastletter PRIVATE -Wl,--undefined=ANativeActivity_onCreate -Wl,-z,max-page-size=16384 -Wl,--no-undefined -Wl,--strip-debug)
target_link_libraries(lastletter PRIVATE raylib dl)
