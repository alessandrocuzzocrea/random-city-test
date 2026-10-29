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
# BGFX_BUILD_TOOLS builds every bgfx authoring tool. Two of them are needed: shaderc
# (turns shaders/*.sc into the embedded blobs below) and bin2c (arms those blobs into
# C arrays). The rest — texturec/texturev, geometryc/geometryv — are never invoked
# here, and between them account for l-smash and four tool binaries: ~70 of the 1200
# objects in a cold build that nothing links.
set(BGFX_BUILD_TOOLS_GEOMETRY OFF CACHE BOOL "" FORCE)
set(BGFX_BUILD_TOOLS_TEXTURE  OFF CACHE BOOL "" FORCE)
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

# --------------------------------------------------------------------- stb ----
# stb_image_write is one header with no build system, so fetch the file itself and
# pin it by commit *and* content hash: the commit URL says where it came from, the
# hash says configure fails loudly if anything about it ever changes.
set(STB_DIR ${CMAKE_BINARY_DIR}/_stb)
set(STB_IMAGE_WRITE ${STB_DIR}/stb_image_write.h)
if(NOT EXISTS ${STB_IMAGE_WRITE})
    file(DOWNLOAD
        https://raw.githubusercontent.com/nothings/stb/003501f6d7a8668ce8b6d875e34dd97ad0d5d5b5/stb_image_write.h
        ${STB_IMAGE_WRITE}
        EXPECTED_HASH SHA256=cbd5f0ad7a9cf4468affb36354a1d2338034f2c12473cf1a8e32053cb6914a05
        TLS_VERIFY ON)
endif()

# ----------------------------------------------------------------- shaders ----
# `shaderc` (built with bgfx's tools) compiles shaders/*.sc into C headers holding
# the compiled bytes, so the executable carries its shaders instead of looking for
# an asset directory at runtime. The default profile list is per platform — metal on
# macOS, dxbc/dxil on Windows, spirv/glsl/essl elsewhere — and one header is emitted
# per profile, which is what lets `bgfx::createEmbeddedShader` pick at runtime.
include(${bgfx_cmake_SOURCE_DIR}/cmake/bgfxToolUtils.cmake)

# `bgfx_shader.sh` (the shader prelude: `mul`, `gl_FragColor`, ...) lives next to
# bgfx's own sources. bgfx.cmake only exports that path through its installed config
# file, so with FetchContent we recover it from the include directory the `bgfx`
# target already advertises: <checkout>/include/bgfx/bgfx.h -> <checkout>/src.
get_target_property(BGFX_INCLUDE_DIRS bgfx INTERFACE_INCLUDE_DIRECTORIES)
set(BGFX_SHADER_INCLUDE_PATH "")
foreach(include_dir ${BGFX_INCLUDE_DIRS})
    # The property carries generator expressions: $<BUILD_INTERFACE:/path/to/bgfx/include>
    string(REGEX REPLACE "^\\$<BUILD_INTERFACE:(.*)>$" "\\1" include_dir "${include_dir}")
    if(IS_ABSOLUTE "${include_dir}" AND EXISTS "${include_dir}/bgfx/bgfx.h")
        get_filename_component(BGFX_SHADER_INCLUDE_PATH "${include_dir}/../src" ABSOLUTE)
    endif()
endforeach()
if(NOT EXISTS "${BGFX_SHADER_INCLUDE_PATH}/bgfx_shader.sh")
    message(FATAL_ERROR "could not find bgfx_shader.sh; looked in '${BGFX_SHADER_INCLUDE_PATH}'")
endif()

set(SHADER_BIN_DIR ${CMAKE_BINARY_DIR}/shaders)
set(SHADER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/shaders)

# Same profiles bgfx.cmake would pick on its own, written down because two places need
# the list: the compile calls below, and the switch block at the end of this section.
# `metal` is only produced for an Apple target (shaderc keys the shader language off
# the `--platform` flag, and that flag follows the host), and `dxbc`/`dxil` only where
# fxc/dxc exist.
set(SHADER_PROFILES spirv 430 300_es)
if(APPLE)
    list(APPEND SHADER_PROFILES metal)
elseif(WIN32)
    list(APPEND SHADER_PROFILES s_5_0 s_6_0)
endif()

bgfx_compile_shaders(
    TYPE VERTEX
    SHADERS ${SHADER_DIR}/vs_terrain.sc ${SHADER_DIR}/vs_grid.sc
    VARYING_DEF ${SHADER_DIR}/varying.def.sc
    OUTPUT_DIR ${SHADER_BIN_DIR}
    OUT_FILES_VAR VERTEX_SHADERS
    PROFILES ${SHADER_PROFILES}
    AS_HEADERS)

bgfx_compile_shaders(
    TYPE FRAGMENT
    SHADERS ${SHADER_DIR}/fs_terrain.sc ${SHADER_DIR}/fs_grid.sc
    VARYING_DEF ${SHADER_DIR}/varying.def.sc
    OUTPUT_DIR ${SHADER_BIN_DIR}
    OUT_FILES_VAR FRAGMENT_SHADERS
    PROFILES ${SHADER_PROFILES}
    AS_HEADERS)

# One header that includes whichever blobs this platform produced, so the C++ side
# needs no #ifdefs of its own. It also has to say which profiles are *missing*:
# `bgfx/embedded_shader.h` expands to one blob reference per profile the platform
# could run, and its platform table counts DXBC for Linux — a profile that needs fxc
# and so never gets generated here. Saying `0` for everything not built above is what
# keeps that reference from turning into an undeclared symbol.
set(SHADER_SWITCHES "")
foreach(profile ${SHADER_PROFILES})
    if(profile STREQUAL "300_es")
        list(APPEND BUILT_PROFILES ESSL)
    elseif(profile STREQUAL "430")
        list(APPEND BUILT_PROFILES GLSL)
    elseif(profile STREQUAL "s_5_0")
        list(APPEND BUILT_PROFILES DXBC)
    elseif(profile STREQUAL "s_6_0")
        list(APPEND BUILT_PROFILES DXIL)
    else()
        string(TOUPPER "${profile}" built_profile)
        list(APPEND BUILT_PROFILES ${built_profile})
    endif()
endforeach()
foreach(switch DXBC DXIL PSSL NVN ESSL GLSL METAL SPIRV WGSL)
    list(FIND BUILT_PROFILES ${switch} built_index)
    if(built_index EQUAL -1)
        string(APPEND SHADER_SWITCHES "#define BGFX_PLATFORM_SUPPORTS_${switch} 0\n")
    endif()
endforeach()

set(SHADER_INCLUDES "")
foreach(shader ${VERTEX_SHADERS} ${FRAGMENT_SHADERS})
    file(RELATIVE_PATH shader_relative ${SHADER_BIN_DIR} ${shader})
    string(APPEND SHADER_INCLUDES "#include \"${shader_relative}\"\n")
endforeach()
file(WRITE ${SHADER_BIN_DIR}/shaders_embedded.h "${SHADER_SWITCHES}${SHADER_INCLUDES}")

add_library(city_shaders INTERFACE)
target_include_directories(city_shaders INTERFACE ${SHADER_BIN_DIR})
target_sources(city_shaders INTERFACE ${VERTEX_SHADERS} ${FRAGMENT_SHADERS})

# ------------------------------------------------------------------- the app --
# The world pipeline (terrain, mesh, raycast) is a plain library with no window
# and no renderer in it, so the CPU test can link it on a machine without a GPU.
add_library(city_logic STATIC
    src/terrain.cpp
    src/mesh.cpp
    src/edit.cpp
    src/camera.cpp)
target_include_directories(city_logic PUBLIC src)
target_link_libraries(city_logic PUBLIC glm::glm)

add_executable(random_city
    src/main.cpp
    src/cli.cpp
    src/render.cpp)

target_include_directories(random_city PRIVATE ${STB_DIR})
# `bgfx` alone does not carry bx's headers, and `bgfx/embedded_shader.h` needs
# `bx/platform.h` to know which platforms can run which shader profile.
target_link_libraries(random_city PRIVATE SDL3::SDL3 bgfx bx city_logic city_shaders)

# ------------------------------------------------------------------ the tests --
enable_testing()

add_executable(world_test tests/world_test.cpp)
target_link_libraries(world_test PRIVATE city_logic)
add_test(NAME world COMMAND world_test)
