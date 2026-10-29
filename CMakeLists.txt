cmake_minimum_required(VERSION 3.24)
project(random_city LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Debug builds are painful to play in for a 3D app, but release builds are slow to
# rebuild. RelWithDebInfo is the same compromise the Rust side made with
# `opt-level = 1` + optimized dependencies: fast enough to play, debuggable.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "build type" FORCE)
endif()

include(FetchContent)

# ---------------------------------------------------------------------- bgfx --
# bgfx.cmake vendors bgfx, bx and bimg as submodules at its tag, so one pin gives
# you all four pieces. `BGFX_BUILD_TOOLS` also builds `shaderc`, which is what
# turns shaders/*.sc into the .bin blobs the renderer loads.
set(BGFX_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_TOOLS    ON  CACHE BOOL "" FORCE)
FetchContent_Declare(bgfx_cmake
    GIT_REPOSITORY https://github.com/bkaradzic/bgfx.cmake
    GIT_TAG        v1.167.9603-604
    GIT_SHALLOW    FALSE)
FetchContent_MakeAvailable(bgfx_cmake)

# ---------------------------------------------------------------------- SDL3 --
# Static, no tests: SDL is only here for the window, input and timing.
set(SDL_SHARED   OFF CACHE BOOL "" FORCE)
set(SDL_STATIC   ON  CACHE BOOL "" FORCE)
set(SDL_TESTS    OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL  OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL
    GIT_TAG        release-3.4.18
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(SDL3)

# ----------------------------------------------------------------------- glm --
# Header-only matrix/vector math. Bevy's `Vec3`, `Quat` and `Transform::looking_at`
# come from here.
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm
    GIT_TAG        1.0.3
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(glm)

# ------------------------------------------------------------------- the app --
# The world pipeline (terrain, mesh, raycast) is a plain library with no window
# and no renderer in it, so the CPU test can link it on a machine without a GPU.
add_library(city_logic STATIC
    src/terrain.cpp
    src/mesh.cpp
    src/edit.cpp)
target_include_directories(city_logic PUBLIC src)
target_link_libraries(city_logic PUBLIC glm::glm)

add_executable(random_city
    src/main.cpp
    src/cli.cpp)

target_link_libraries(random_city PRIVATE SDL3::SDL3 bgfx city_logic)

# ------------------------------------------------------------------ the tests --
enable_testing()

add_executable(world_test tests/world_test.cpp)
target_link_libraries(world_test PRIVATE city_logic)
add_test(NAME world COMMAND world_test)
