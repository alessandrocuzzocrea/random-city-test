cmake_minimum_required(VERSION 3.24)
project(random_city LANGUAGES C CXX)

include(CTest)

option(RANDOM_CITY_WERROR "Treat compiler warnings as errors" ON)
option(RANDOM_CITY_MSVC_ANALYZE "Run MSVC code analysis (/analyze)" OFF)
option(RANDOM_CITY_MSVC_SPECTRE "Build with Spectre mitigation (/Qspectre)" OFF)
option(RANDOM_CITY_ASAN "Build with MSVC AddressSanitizer" OFF)

if(RANDOM_CITY_WERROR)
    set(CMAKE_COMPILE_WARNING_AS_ERROR ON)
endif()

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
find_package(nlohmann_json CONFIG REQUIRED)

function(random_city_apply_compiler_flags target)
    if(MSVC)
        target_compile_options(${target} PRIVATE
            /W4 /permissive- /sdl /utf-8
            /Zc:__cplusplus /Zc:preprocessor
            /GS /guard:cf)
        target_link_options(${target} PRIVATE
            /guard:cf /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA)

        if(RANDOM_CITY_MSVC_ANALYZE)
            target_compile_options(${target} PRIVATE /analyze /analyze:external-)
        else()
            target_compile_options(${target} PRIVATE /MP)
        endif()

        if(RANDOM_CITY_MSVC_SPECTRE)
            get_filename_component(msvc_toolset_dir "${CMAKE_CXX_COMPILER}/../../.." ABSOLUTE)
            if(NOT EXISTS "${msvc_toolset_dir}/lib/spectre/x64")
                message(FATAL_ERROR
                    "RANDOM_CITY_MSVC_SPECTRE=ON but the Spectre-mitigated "
                    "libraries are not installed for this toolset.")
            endif()
            target_compile_options(${target} PRIVATE /Qspectre)
        endif()

        if(RANDOM_CITY_ASAN)
            target_compile_options(${target} PRIVATE /fsanitize=address)
            target_link_options(${target} PRIVATE /INCREMENTAL:NO)
            get_filename_component(msvc_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
            add_custom_command(TARGET ${target} POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${msvc_bin_dir}/$<IF:$<CONFIG:Debug>,clang_rt.asan_dbg_dynamic-x86_64.dll,clang_rt.asan_dynamic-x86_64.dll>"
                    "$<TARGET_FILE_DIR:${target}>"
                COMMENT "Copying AddressSanitizer runtime DLL")
        endif()
    endif()
endfunction()

add_executable(random_city
    src/main.cpp
    src/assets/asset_root.cpp
    src/automation/automation_bridge.cpp
    src/automation/automation_input.cpp
    src/automation/automation_lua.cpp
    src/automation/automation_sdl.cpp
    src/automation/ui_registry.cpp
    src/game_config.cpp
    src/events/event_bus.cpp
    src/fsm/state_machine.cpp
    src/game/building_definitions.cpp
    src/game/game_state.cpp
    src/game/grid.cpp
    src/game/lua_game.cpp
    src/game/navigation.cpp
    src/game/power_grid.cpp
    src/game/simulation.cpp
    src/gfx/buildings.cpp
    src/gfx/agents.cpp
    src/gfx/axes.cpp
    src/gfx/gfx.cpp
    src/gfx/camera.cpp
    src/gfx/camera_controller.cpp
    src/gfx/mesh.cpp
    src/gfx/render_pipeline.cpp
    src/gfx/screenshot.cpp
    src/gfx/terrain.cpp
    src/gfx/streets.cpp
    src/ui/building_palette.cpp
    src/ui/console.cpp
    src/ui/inspector.cpp
    src/ui/inspector_state.cpp
    src/ui/time_controls.cpp
    src/ui/ui_fsm.cpp
    src/ui/ui_overlay.cpp
    src/ui/ui_state.cpp
    src/ui/states/bulldozing_state.cpp
    src/ui/states/console_state.cpp
    src/ui/states/explore_state.cpp
    src/ui/states/placing_state.cpp
    src/ui/states/street_placing_state.cpp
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
    nlohmann_json::nlohmann_json
)

random_city_apply_compiler_flags(random_city)

add_executable(lua_check
    tools/lua_check.cpp
    src/events/event_bus.cpp
    src/game/building_definitions.cpp
    src/game/game_state.cpp
    src/game/grid.cpp
    src/game/lua_game.cpp
    src/game/navigation.cpp
    src/game/power_grid.cpp
)

target_include_directories(lua_check PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${LUA_INCLUDE_DIR}
)

target_link_libraries(lua_check PRIVATE
    ${LUA_LIBRARIES}
    sol2::sol2
)

random_city_apply_compiler_flags(lua_check)

add_custom_target(check_lua ALL
    COMMAND lua_check
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    DEPENDS lua_check
    COMMENT "Checking data Lua scripts"
)

if(BUILD_TESTING)
    find_package(Catch2 3 CONFIG REQUIRED)

    add_executable(random_city_tests
        tests/test_main.cpp
        tests/test_asset_root.cpp
        tests/test_agents.cpp
        tests/test_building_definitions.cpp
        tests/test_camera.cpp
        tests/test_camera_controller.cpp
        tests/test_economy.cpp
        tests/test_game_config.cpp
        tests/test_fsm.cpp
        tests/test_game_state.cpp
        tests/test_grid.cpp
        tests/test_mod_order.cpp
        tests/test_navigation.cpp
        tests/test_power_grid.cpp
        tests/test_simulation.cpp
        tests/test_ui_state_machine.cpp
        src/assets/asset_root.cpp
        src/game_config.cpp
        src/events/event_bus.cpp
        src/fsm/state_machine.cpp
        src/game/building_definitions.cpp
        src/game/game_state.cpp
        src/game/grid.cpp
        src/game/navigation.cpp
        src/game/power_grid.cpp
        src/game/simulation.cpp
        src/gfx/camera.cpp
        src/gfx/camera_controller.cpp
        src/ui/ui_fsm.cpp
        src/ui/ui_state.cpp
        src/ui/states/bulldozing_state.cpp
        src/ui/states/console_state.cpp
        src/ui/states/explore_state.cpp
        src/ui/states/placing_state.cpp
        src/ui/states/street_placing_state.cpp
    )

    target_include_directories(random_city_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${LUA_INCLUDE_DIR}
    )

    target_link_libraries(random_city_tests PRIVATE
        Catch2::Catch2WithMain
        ${LUA_LIBRARIES}
        sol2::sol2
        glm::glm
    )

    random_city_apply_compiler_flags(random_city_tests)

    if(RANDOM_CITY_ASAN)
        target_compile_definitions(random_city_tests PRIVATE
            _DISABLE_STRING_ANNOTATION
            _DISABLE_VECTOR_ANNOTATION
        )
    endif()

    include(Catch)
    catch_discover_tests(random_city_tests)

    add_test(
        NAME "lua data scripts"
        COMMAND lua_check
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif()
