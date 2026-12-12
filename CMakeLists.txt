cmake_minimum_required(VERSION 3.24)
project(random_city LANGUAGES C CXX)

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
    src/gfx/terrain.cpp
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
