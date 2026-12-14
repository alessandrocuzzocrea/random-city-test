# Agents: people in the simulation

## Context

Add agents to the simulation. An agent is a moving city inhabitant; the type is not fixed — people now, vehicles later. This slice delivers the whole vertical path for **people only**: agent state + wander behaviour in `GameState`, a live 3D draw of the figures, a `game.spawnAgent(...)` Lua entry point (mods create them), and a demo population in `data/base/main.lua`. Agents only move while the game clock runs, so pause/speeds already work on them. Agent types are an enum (`AgentKind`); the renderer keeps one mesh per kind, so adding vehicles later is one enum member + one mesh + one name mapping, no new architecture.

## Approach

### Step 1 — Agent state and behaviour in `GameState`

File: `src/game/game_state.h` (keep the existing content; add before `class GameState` and inside it).

```cpp
#include <random>   // with the other includes

enum class AgentKind
{
    Person
};

// The Lua-facing name: "person".
const char* agent_kind_name(AgentKind kind);
// Fills `kind` from a Lua-facing name; false when the name is unknown.
bool agent_kind_from_name(const std::string& name, AgentKind& kind);

struct Agent
{
    AgentKind kind = AgentKind::Person;
    float cell_x = 0.0f;         // world position in terrain cells
    float cell_z = 0.0f;
    float target_cell_x = 0.0f;  // where it is walking to
    float target_cell_z = 0.0f;
    float idle_seconds = 0.0f;   // > 0 while standing still, in game seconds
};
```

New public members on `GameState` (names follow the file's camelCase methods):

```cpp
bool spawnAgent(
    AgentKind kind,
    double cell_x,
    double cell_z,
    std::uint32_t terrain_cells,
    EventBus& event_bus
);

const std::vector<Agent>& agents() const;

// game_seconds_delta is game time (60x real time at 1x), so a paused
// simulation passes 0.0 and nothing moves.
void updateAgents(double game_seconds_delta, std::uint32_t terrain_cells);
```

New private members:

```cpp
std::vector<Agent> agent_list;
std::mt19937 agent_random{ 2024u };   // fixed seed: same city every run

void pickAgentTarget(Agent& agent, std::uint32_t terrain_cells);
```

File: `src/game/game_state.cpp` — add `#include <algorithm>`, `#include <cmath>`. Tuning constants in an anonymous namespace at the top of the file:

```cpp
namespace
{
// Game time runs 60 game seconds per real second at 1x, so 0.025 m per game
// second walks 1.5 m per real second on screen.
constexpr float kPersonWalkSpeedPerGameSecond = 0.025f;
constexpr float kMinTargetDistance = 3.0f;
constexpr float kMaxTargetDistance = 12.0f;
constexpr float kMinIdleGameSeconds = 30.0f;
constexpr float kMaxIdleGameSeconds = 120.0f;
constexpr std::uint32_t kCylinderSegments = 8;
}
```

Behaviour, exactly:

- `agent_kind_name(AgentKind::Person)` returns `"person"`; no other kinds yet. `agent_kind_from_name` accepts exactly `"person"`.
- `pickAgentTarget`: `std::uniform_real_distribution<float>` for the angle `[0, 2π)` and for the distance `[kMinTargetDistance, kMaxTargetDistance]`; target = current position + (cos, sin) * distance, each axis clamped with `std::clamp(value, 0.0f, static_cast<float>(terrain_cells))`.
- `spawnAgent`: reject with `event_bus.publish(LogMessage{ "spawnAgent: position (" + x + ", " + z + ") is outside the terrain" })` and `return false` when either coordinate is not finite (`std::isfinite`) or outside `[0, terrain_cells]`; the formatted numbers are the raw `double` arguments. On success push an `Agent` (kind set, position set, `idle_seconds = 0`), call `pickAgentTarget` for it, publish exactly `spawned person at cell (<cell_x>, <cell_z>)` using `agent_kind_name(kind)` in place of `person` and the `double` arguments, and `return true`.
- `updateAgents` returns immediately when `game_seconds_delta <= 0.0`, `agent_list` is empty or `terrain_cells == 0`. Otherwise `const float dt = static_cast<float>(game_seconds_delta);` and for each agent:
  - `idle_seconds > 0`: subtract `dt`; when the result is `<= 0` set it to `0` and call `pickAgentTarget`; `continue`.
  - else compute `to_x = target_cell_x - cell_x`, `to_z = target_cell_z - cell_z`, `distance = std::sqrt(to_x * to_x + to_z * to_z)`; `const float step = kPersonWalkSpeedPerGameSecond * dt;`. If `distance <= step` (also covers `distance == 0`) set position to the target and `idle_seconds` to a uniform random value in `[kMinIdleGameSeconds, kMaxIdleGameSeconds]`; otherwise `cell_x += to_x / distance * step; cell_z += to_z / distance * step;`.

Agents do not avoid buildings or each other in this slice — no collision, no pathfinding.

### Step 2 — `Simulation::advance` reports the game-seconds delta

File: `src/game/simulation.h`: change the declaration to `double advance(double real_seconds);` and document it returns the game seconds advanced by this call.

File: `src/game/simulation.cpp`: the paused/zero branch returns `0.0`; otherwise compute `const double game_seconds = real_seconds * GAME_SECONDS_PER_REAL_SECOND * speed_multiplier();`, add `game_seconds` to `pending_game_seconds`, keep the existing whole-second bookkeeping unchanged, and `return game_seconds;`.

`src/main.cpp` is the only caller (`tests/test_simulation.cpp` discards the result).

### Step 3 — Agent renderer

New files `src/gfx/agents.h` and `src/gfx/agents.cpp`, modelled line-for-line on `src/gfx/buildings.h/.cpp` (`Buildings` is the pattern: pipeline + models + `by_name`; here the model list is indexed by `AgentKind`, so no name map).

`src/gfx/agents.h`:

```cpp
#pragma once

#include <cstddef>
#include <vector>

#include <glm/glm.hpp>
#include <SDL3/SDL_gpu.h>

#include "game/game_state.h"
#include "gfx/mesh.h"

class EventBus;
class GFX;

class Agents {
public:
    Agents(GFX& gfx, SDL_GPUTextureFormat color_format,
           SDL_GPUTextureFormat depth_format);
    ~Agents();

    Agents(const Agents&) = delete;
    Agents& operator=(const Agents&) = delete;
    Agents(Agents&&) = delete;
    Agents& operator=(Agents&&) = delete;

    bool valid() const;

    bool load(EventBus& event_bus);

    void draw(
        SDL_GPUCommandBuffer* cmd,
        SDL_GPURenderPass* pass,
        const glm::mat4& view_projection,
        const std::vector<Agent>& agents
    ) const;

private:
    void drawAgent(
        SDL_GPUCommandBuffer* cmd,
        SDL_GPURenderPass* pass,
        const glm::mat4& view_projection,
        const Agent& agent
    ) const;

    GFX& gfx;
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
    std::vector<Mesh> models;   // indexed by static_cast<std::size_t>(AgentKind)
};
```

`src/gfx/agents.cpp`:

- Constructor: `pipeline = createRenderPipeline(gfx, "shaders/mesh.vert.spv", "shaders/mesh.frag.spv", SDL_GPU_PRIMITIVETYPE_TRIANGLELIST, SDL_GPU_CULLMODE_NONE, true, color_format, depth_format);`. Cull mode `NONE` is deliberate: the procedural cylinder has no consistent winding to fight over, and the person is opaque. No shader changes — no new `.spv` (there is no shader compiler on this machine; `mesh.frag.spv`'s fixed terracotta colour is reused, so people are the same colour as houses and are told apart by shape).
- Destructor: release `pipeline` via `gfx.device()`, mirroring `Buildings::~Buildings`. `valid()` = `pipeline != nullptr && !models.empty()`.
- `load`: build the person `MeshData` with a file-local helper and log exactly `agents: loaded 1 model(s)`; `return true`. Emplace the `Mesh` into `models`; if `!mesh.valid()` log `agents: failed to upload person model` and `return false`.
- `draw`: return when `!valid()`; bind `pipeline` once, then `drawAgent` per agent.
- `drawAgent`: `const std::size_t index = static_cast<std::size_t>(agent.kind);` return when `index >= models.size()`; build `SceneUniform` with `model = glm::translate(glm::mat4(1.0f), glm::vec3(agent.cell_x * Terrain::kCellSize, 0.0f, agent.cell_z * Terrain::kCellSize))`, `SDL_PushGPUVertexUniformData(cmd, 0, &scene_uniform, sizeof(scene_uniform))`, `bindMesh(pass, models[index])`, `SDL_DrawGPUIndexedPrimitives(pass, model.indexCount(), 1, 0, 0, 0)` — identical shape to `Buildings::drawPlacement`, but the mesh is authored with its feet at `y = 0`, so no `bounds_min` correction.
- Person mesh helper (file-local, `static MeshData build_person_mesh()`), appended cylinder by cylinder:

```cpp
static void add_cylinder(MeshData& data, float radius, float base_y,
                         float height, std::uint32_t segments)
```
  For `i` in `[0, segments)`: `angle = 2.0f * 3.14159265f * static_cast<float>(i) / static_cast<float>(segments)`, `nx = std::cos(angle)`, `nz = std::sin(angle)`. Per side quad append 4 vertices — bottom `(radius*nx, base_y, radius*nz)`, top `(radius*nx, base_y + height, radius*nz)` for segment `i` and segment `i+1` (angle computed with `i + 1`) — each with `Vertex{x, y, z, nx, 0.0f, nz, 0.0f, 0.0f}`, and 2 triangles (`base+i, base+i+1, base+i+2` / `base+i+2, base+i+1, base+i+3`). Then a bottom cap: one centre vertex `(0, base_y, 0)` normal `(0, -1, 0)` and one top cap: centre `(0, base_y + height, 0)` normal `(0, 1, 0)`, each as a fan of `segments` triangles over the ring vertices already emitted.

```cpp
static MeshData build_person_mesh()
{
    MeshData data;
    add_cylinder(data, 0.22f, 0.0f, 1.45f, 8);   // body
    add_cylinder(data, 0.17f, 1.50f, 0.30f, 8);  // head
    return data;                                  // 1.8 m tall figure
}
```

### Step 4 — Build wiring

File: `CMakeLists.txt`:
- `random_city` source list: add `src/gfx/agents.cpp` after `src/gfx/buildings.cpp`.
- `random_city_tests` source list: add `tests/test_agents.cpp` after `tests/test_asset_root.cpp`. (`src/gfx/agents.cpp` is not testable headless — it needs SDL — so it stays out of the test target, like `gfx/buildings.cpp`.)

No `.glb`/model asset, no new shader, no `data/` model metadata: the person mesh is generated in code.

### Step 5 — `main.cpp` wiring

All edits in `src/main.cpp`:

1. `#include "gfx/agents.h"` (next to `#include "gfx/buildings.h"`).
2. In `registerGameApi`, after the `buildings` binding and before `setTerrainSize`:

```cpp
game.set_function(
    "spawnAgent",
    [&gameState, &engineState, &eventBus](
        const std::string& kind_name,
        double cell_x,
        double cell_z
    ) {
        AgentKind kind = AgentKind::Person;

        if (!agent_kind_from_name(kind_name, kind)) {
            eventBus.publish(LogMessage{
                "spawnAgent: unknown agent kind '" + kind_name + "'"
            });

            return false;
        }

        return gameState.spawnAgent(
            kind, cell_x, cell_z, engineState.terrain_cells, eventBus);
    }
);

game.set_function(
    "agents",
    [&lua, &gameState]() {
        sol::table result = lua.create_table();
        const std::vector<Agent>& list = gameState.agents();

        for (std::size_t i = 0; i < list.size(); ++i) {
            sol::table entry = lua.create_table();
            entry["kind"] = agent_kind_name(list[i].kind);
            entry["cell_x"] = list[i].cell_x;
            entry["cell_z"] = list[i].cell_z;
            result[i + 1] = entry;
        }

        return result;
    }
);
```

   `spawnAgent` and `agents` are not mod-qualified: agent kinds are C++ enum members, not per-mod data (unlike `buildings`).
3. In `main`, next to `Buildings buildings(...)`: construct `Agents agents(gfx, SDL_GetGPUSwapchainTextureFormat(gpu, window), scene_depth_format);`, fail with `std::cerr << "Agents pipeline creation failed\n";` + `return 1;` when `!agents.valid()`, then `agents.load(eventBus);`.
4. Line ~884: `const double game_seconds = simulation.advance(dt);` followed by `gameState.updateAgents(game_seconds, engine_state.terrain_cells());` — use `engineState.terrain_cells` (the member that already exists).
5. After `buildings.draw(...)`, still inside the render pass: `agents.draw(cmd, pass, view_projection, gameState.agents());`.

### Step 6 — Demo population

File: `data/base/main.lua`, after the existing `game.placeBuilding` calls:

```lua
-- a few people wandering in front of house_1
for i = 0, 5 do
    game.spawnAgent("person", 10 + i * 2, 4)
end
```

### Step 7 — Tests

New file `tests/test_agents.cpp` (`[agents]` tags), headless — it includes only `events/event_bus.h`, `events/events.h`, `game/game_state.h`, `game/simulation.h`. Reuse the log-collecting helper pattern from `tests/test_game_state.cpp`. Cases:

1. Kind names: `agent_kind_from_name("person", kind)` is true and `kind == AgentKind::Person`; `agent_kind_from_name("car", kind)` is false; `agent_kind_name(AgentKind::Person)` returns `"person"` (compare with `std::string`).
2. Spawn inside the terrain: `spawnAgent(AgentKind::Person, 8.0, 8.0, 1024, bus)` is true, `agents().size() == 1`, `kind == AgentKind::Person`, position `(8.0f, 8.0f)`, and the single log is exactly `spawned person at cell (8, 8)`.
3. Spawn outside the terrain: `sandbox` at `(-1.0, 0.0)` and at `(1025.0, 0.0)` both return false, `agents()` stays empty, log is exactly `spawnAgent: position (-1, 0) is outside the terrain` / `spawnAgent: position (1025, 0) is outside the terrain`.
4. Movement: spawn at `(32.0, 32.0)` with `terrain_cells = 64`; record `target_cell_x/z` and the distance to the target; call `updateAgents(100.0, 64)`; the distance to the same target shrank and the agent is still inside `[0, 64]`.
5. Zero delta: `updateAgents(0.0, 64)` leaves the position bit-identical.
6. Arrival starts the idle timer: `updateAgents(100000.0, 64)` snaps the agent onto its target (`CHECK(agent.cell_x == target_before);`) and `idle_seconds > 0.0f`.
7. Bounds hold over a long run: after 2000 calls to `updateAgents(1.0, 64)` every agent stays within `[0.0f, 64.0f]` on both axes.

Append to `tests/test_simulation.cpp`:

8. Delta reporting: `Simulation simulation;` → `CHECK(simulation.advance(0.5) == 30.0);`; after `simulation.set_speed(2);` `CHECK(simulation.advance(0.5) == 60.0);`; after `simulation.toggle_pause();` `CHECK(simulation.advance(1.0) == 0.0);`.

## Critical files & anchors

| File | Anchor | Why |
|---|---|---|
| `src/game/game_state.cpp` | whole file (74 lines) | every existing method shows the style/log-string conventions the new agent code must match |
| `src/gfx/buildings.cpp` | `Buildings::drawPlacement` (198–244) | exact uniform-push + indexed-draw sequence to copy for `drawAgent` |
| `src/main.cpp` | `registerGameApi` 248–409; `simulation.advance` 884; `buildings.draw` 1061 | all five wiring points |
| `src/gfx/render_pipeline.cpp` | `createRenderPipeline` signature, `bindMesh` | pipeline args; `CULLMODE_NONE`, `depth_write = true` |
| `CMakeLists.txt` | both explicit source lists (35–57, 78–94) | no globbing; both lists must be edited |

## Verification

All commands from the repo root.

1. Build: `cmake --build --preset mac-debug` → succeeds with warnings-as-errors (ninja re-runs CMake after the `CMakeLists.txt` edit).
2. Tests: `ctest --test-dir build-mac --output-on-failure` → all pass, including the new `[agents]` cases and the new delta case. Sanity-check the agent output explicitly with `./build-mac/random_city_tests "[agents]"`.
3. Run: `SDL_VULKAN_LIBRARY=/opt/homebrew/lib/libMoltenVK.dylib ./build-mac/random_city` from the repo root. Expected stdout, in order: `loaded building base:house_1 ...`, `building definitions: loaded 2 building(s) from 1 mod(s)`, six lines `spawned person at cell (10, 4)` … `(20, 4)`, then `agents: loaded 1 model(s)`.
4. Visual, in the running window: six slim terracotta figures stand in front of the house at cells x 10–20, z 4 and walk in short straight hops, pausing between hops. `Space` freezes them, `2`/`3`/`4` make them move proportionally faster, `1` returns to 1x.
5. Console: press `` ` ``, enter `game.agents()` → six entries printed through the `>>` log path, plus `#game.agents()` → `6`. Enter `game.spawnAgent("car", 5, 5)` → log `spawnAgent: unknown agent kind 'car'`.

## Assumptions & contingencies

- People wander and never path to buildings, avoid buildings or avoid each other; that is the intended first slice. If the wander target must be walkable, that is a later change.
- People share the buildings' flat terracotta colour because there is no GLSL compiler here (`glslangValidator` is absent) and `.spv` files are committed artifacts. If a distinct colour is required, that is a separate change: new `shaders/person.frag` + committed `.spv` generated on a machine with `glslangValidator`.
- The constant `kPersonWalkSpeedPerGameSecond = 0.025f` targets 1.5 m per real second at 1x. If the figures look too fast or too slow on screen, change that one constant (and the walk-speed comment) — nothing else depends on it.
- Test 4/6/7 rely on the fixed `std::mt19937{ 2024u }` seed only for target positions; the assertions (distance shrank, snapped-to-target, in-bounds) hold for any seed, so do not pin sampled numbers.
