cmake_minimum_required(VERSION 3.24)
project(random_city LANGUAGES C CXX)

option(RANDOM_CITY_ASAN "Build with MSVC AddressSanitizer" OFF)

if(RANDOM_CITY_ASAN)
    string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Lua REQUIRED)
find_package(sol2 CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(assimp CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(glm CONFIG REQUIRED)

add_executable(random_city
    src/main.cpp
    src/events/event_bus.cpp
    src/game/game_state.cpp
    src/gfx/gfx.cpp
    src/gfx/camera.cpp
    src/gfx/mesh.cpp
    src/ui/console.cpp
)

target_include_directories(random_city PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${LUA_INCLUDE_DIR}
)

target_link_libraries(random_city PRIVATE
    ${LUA_LIBRARIES}
    SDL3::SDL3
    sol2::sol2
    assimp::assimp
    imgui::imgui
    glm::glm
)

if(RANDOM_CITY_ASAN)
    if(MSVC)
        target_compile_options(random_city PRIVATE /fsanitize=address)
        # The compiler emits /INFERASANLIBS in .drectve; passing
        # /fsanitize=address to link.exe directly is rejected (LNK4044).
        target_link_options(random_city PRIVATE /INCREMENTAL:NO)
        # The runtime DLL lives next to cl.exe, which is not on PATH when
        # launched from VS Code. Copy it beside the exe.
        get_filename_component(msvc_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
        add_custom_command(TARGET random_city POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${msvc_bin_dir}/$<IF:$<CONFIG:Debug>,clang_rt.asan_dbg_dynamic-x86_64.dll,clang_rt.asan_dynamic-x86_64.dll>"
                "$<TARGET_FILE_DIR:random_city>"
            COMMENT "Copying AddressSanitizer runtime DLL")
    else()
        message(FATAL_ERROR "RANDOM_CITY_ASAN is currently only supported with MSVC")
    endif()
endif()
