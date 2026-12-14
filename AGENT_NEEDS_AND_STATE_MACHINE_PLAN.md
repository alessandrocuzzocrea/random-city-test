# Agents: needs, attributes and an internal state machine

## Context

People currently carry only position, a walk target and an idle timer. This plan adds the data and the decision loop an agent needs:

- **Ten needs** — Hunger, Energy, Bladder, Hygiene, Social, Fun (Essential), Comfort, Stress, Safety, Convenience (High) — that start at 0 and drift up over game time.
- **Six attributes** — Strength, Dexterity, Constitution, Intelligence, Wisdom, Charisma — that start at 0 and improve only by training.
- **A stubbed internal state machine** (`AgentState`) ticked by a plain `switch` inside `GameState`: idling people either wander, train an attribute, or (once a need passes its priority threshold) seek that need without a destination.

`fsm/state_machine.h` is not used: it allocates a `State` per node and has no per-frame tick. The only external surface is `game.agents()`, whose entries gain `needs` and `attributes` tables and no state field. Nothing new is drawn; attributes have no effect on needs yet.

## Approach

### Step 1 — data model, need drift, training and the state machine (`src/game/game_state.h`, `src/game/game_state.cpp`, `tests/test_agents.cpp`)

One commit: the header/implementation cutover and the test rework must land together or the test target stops compiling.

**`src/game/game_state.h`** — add `#include <cstddef>` with the other includes, and insert after the `AgentKind` block (before `struct Agent`):

```cpp
enum class NeedPriority
{
    Essential,
    High
};

enum class AgentNeed
{
    Hunger,
    Energy,
    Bladder,
    Hygiene,
    Social,
    Fun,
    Comfort,
    Stress,
    Safety,
    Convenience,
    Count   // not a need: the number of needs
};

constexpr std::size_t kAgentNeedCount =
    static_cast<std::size_t>(AgentNeed::Count);

// The Lua-facing name: "hunger".
const char* agent_need_name(AgentNeed need);

// Essential needs demand attention long before high ones do.
NeedPriority agent_need_priority(AgentNeed need);

enum class AgentAttribute
{
    Strength,
    Dexterity,
    Constitution,
    Intelligence,
    Wisdom,
    Charisma,
    Count   // not an attribute: the number of attributes
};

constexpr std::size_t kAgentAttributeCount =
    static_cast<std::size_t>(AgentAttribute::Count);

// The Lua-facing name: "strength".
const char* agent_attribute_name(AgentAttribute attribute);

// What the person is doing right now.
enum class AgentState
{
    Idle,
    Wander,
    Train,
    SeekNeed
};
```

Replace `struct Agent` with (delete `idle_seconds` — the state machine owns timing now):

```cpp
struct Agent
{
    AgentKind kind = AgentKind::Person;
    float cell_x = 0.0f;         // world position in terrain cells
    float cell_z = 0.0f;
    float target_cell_x = 0.0f;  // where it is walking to
    float target_cell_z = 0.0f;
    AgentState state = AgentState::Idle;
    float state_seconds = 0.0f;  // time spent in `state`, in game seconds
    float duration = 0.0f;       // how long the current Idle or Train lasts
    float needs[kAgentNeedCount] = {};           // 0 satisfied ... 100
    float attributes[kAgentAttributeCount] = {}; // 0 untrained ... 100
    std::size_t training_attribute = 0;          // index grown while training
};
```

Add three private member declarations next to `pickAgentTarget`:

```cpp
    void enterAgentIdle(Agent& agent);
    void chooseNextActivity(Agent& agent, std::uint32_t terrain_cells);
    void enterAgentTraining(Agent& agent);
```

`walkTowardsTarget` and `agentNeedsAttention` are file-local helpers (below). The need being sought is deliberately not stored: nothing consumes it yet, so a `seeking` field would be dead data.

**`src/game/game_state.cpp`** — extend the existing anonymous namespace (keep the five walk/idle constants as they are) with:

```cpp
constexpr float kMaxNeedValue = 100.0f;
constexpr float kMaxAttributeValue = 100.0f;
constexpr float kEssentialNeedThreshold = 60.0f;
constexpr float kHighNeedThreshold = 80.0f;
constexpr float kTrainAttributeGainPerGameSecond = 0.01f;
constexpr float kTrainChance = 0.5f;   // of the idle expiries that train

struct NeedInfo
{
    const char* name;
    NeedPriority priority;
    float rise_per_game_second;
};

// The order here must match AgentNeed's order.
constexpr NeedInfo kNeedInfo[kAgentNeedCount] = {
    { "hunger", NeedPriority::Essential, 0.01f },
    { "energy", NeedPriority::Essential, 0.01f },
    { "bladder", NeedPriority::Essential, 0.01f },
    { "hygiene", NeedPriority::Essential, 0.01f },
    { "social", NeedPriority::Essential, 0.01f },
    { "fun", NeedPriority::Essential, 0.01f },
    { "comfort", NeedPriority::High, 0.005f },
    { "stress", NeedPriority::High, 0.005f },
    { "safety", NeedPriority::High, 0.005f },
    { "convenience", NeedPriority::High, 0.005f },
};

// The order here must match AgentAttribute's order.
constexpr const char* kAttributeNames[kAgentAttributeCount] = {
    "strength",
    "dexterity",
    "constitution",
    "intelligence",
    "wisdom",
    "charisma",
};

const NeedInfo& needInfo(AgentNeed need)
{
    const std::size_t index = static_cast<std::size_t>(need);

    if (index >= kAgentNeedCount)
    {
        return kNeedInfo[0];
    }

    return kNeedInfo[index];
}

// Priority decides when a need starts demanding attention: 60 for an
// essential need, 80 for a high one.
bool agentNeedsAttention(const Agent& agent)
{
    for (std::size_t i = 0; i < kAgentNeedCount; ++i)
    {
        const float threshold = kNeedInfo[i].priority == NeedPriority::Essential
            ? kEssentialNeedThreshold
            : kHighNeedThreshold;

        if (agent.needs[i] >= threshold)
        {
            return true;
        }
    }

    return false;
}

// Returns true when the agent reached its target.
bool walkTowardsTarget(Agent& agent, float game_seconds)
{
    const float to_x = agent.target_cell_x - agent.cell_x;
    const float to_z = agent.target_cell_z - agent.cell_z;
    const float distance = std::sqrt(to_x * to_x + to_z * to_z);
    const float step = kPersonWalkSpeedPerGameSecond * game_seconds;

    if (distance <= step)
    {
        agent.cell_x = agent.target_cell_x;
        agent.cell_z = agent.target_cell_z;
        return true;
    }

    agent.cell_x += to_x / distance * step;
    agent.cell_z += to_z / distance * step;
    return false;
}
```

Add the three free functions after the namespace (next to `agent_kind_name`):

```cpp
const char* agent_need_name(AgentNeed need)
{
    return needInfo(need).name;
}

NeedPriority agent_need_priority(AgentNeed need)
{
    return needInfo(need).priority;
}

const char* agent_attribute_name(AgentAttribute attribute)
{
    const std::size_t index = static_cast<std::size_t>(attribute);

    if (index >= kAgentAttributeCount)
    {
        return "unknown";
    }

    return kAttributeNames[index];
}
```

Add the members:

```cpp
void GameState::enterAgentIdle(Agent& agent)
{
    std::uniform_real_distribution<float> duration_distribution(
        kMinIdleGameSeconds, kMaxIdleGameSeconds);

    agent.state = AgentState::Idle;
    agent.state_seconds = 0.0f;
    agent.duration = duration_distribution(agent_random);
}

void GameState::enterAgentTraining(Agent& agent)
{
    std::uniform_real_distribution<float> duration_distribution(
        kMinIdleGameSeconds, kMaxIdleGameSeconds);
    std::uniform_int_distribution<std::size_t> attribute_distribution(
        0, kAgentAttributeCount - 1);

    agent.state = AgentState::Train;
    agent.state_seconds = 0.0f;
    agent.duration = duration_distribution(agent_random);
    agent.training_attribute = attribute_distribution(agent_random);
}

void GameState::chooseNextActivity(Agent& agent, std::uint32_t terrain_cells)
{
    if (agentNeedsAttention(agent))
    {
        // Seeking has no destination yet, so it walks like a wanderer.
        agent.state = AgentState::SeekNeed;
        agent.state_seconds = 0.0f;
        pickAgentTarget(agent, terrain_cells);
        return;
    }

    std::uniform_real_distribution<float> chance_distribution(0.0f, 1.0f);

    if (chance_distribution(agent_random) < kTrainChance)
    {
        enterAgentTraining(agent);
        return;
    }

    agent.state = AgentState::Wander;
    agent.state_seconds = 0.0f;
    pickAgentTarget(agent, terrain_cells);
}
```

In `spawnAgent`, replace the `agent.idle_seconds = 0.0f;` line with `enterAgentIdle(agent);` (needs and attributes start at zero from the aggregate init); keep the existing `pickAgentTarget` call and the log string `spawned <kind> at cell (<x>, <z>)` unchanged.

Replace the whole `updateAgents` body with:

```cpp
void GameState::updateAgents(
    double game_seconds_delta,
    std::uint32_t terrain_cells
)
{
    if (game_seconds_delta <= 0.0 || agent_list.empty() || terrain_cells == 0)
    {
        return;
    }

    const float dt = static_cast<float>(game_seconds_delta);

    for (Agent& agent : agent_list)
    {
        for (std::size_t i = 0; i < kAgentNeedCount; ++i)
        {
            const float rise = kNeedInfo[i].rise_per_game_second * dt;
            agent.needs[i] = std::min(agent.needs[i] + rise, kMaxNeedValue);
        }

        agent.state_seconds += dt;

        switch (agent.state)
        {
        case AgentState::Idle:
            if (agent.state_seconds >= agent.duration)
            {
                chooseNextActivity(agent, terrain_cells);
            }
            break;

        case AgentState::Train:
            agent.attributes[agent.training_attribute] = std::min(
                agent.attributes[agent.training_attribute]
                    + kTrainAttributeGainPerGameSecond * dt,
                kMaxAttributeValue);

            if (agent.state_seconds >= agent.duration
                || agentNeedsAttention(agent))
            {
                enterAgentIdle(agent);
            }
            break;

        case AgentState::Wander:
        case AgentState::SeekNeed:
            if (walkTowardsTarget(agent, dt))
            {
                enterAgentIdle(agent);
            }
            break;
        }
    }
}
```

`pickAgentTarget` is unchanged. No new log messages — per-tick transitions would flood the console, and `game.agents()` already exposes the values behind them.

**`tests/test_agents.cpp`** — rewrite the file with these twelve cases (`#include <catch2/catch_approx.hpp>` is new):

1. `"agent kinds use lua facing names"` — unchanged.
2. `"need names and priorities match the table"` (new): loop `i` over `0 .. kAgentNeedCount - 1`; expected order `hunger`, `energy`, `bladder`, `hygiene`, `social`, `fun` with `NeedPriority::Essential`, then `comfort`, `stress`, `safety`, `convenience` with `NeedPriority::High`; `CHECK(std::string(agent_need_name(...)) == expected_name)` and `CHECK(agent_need_priority(...) == expected_priority)`.
3. `"attribute names match the enum"` (new): expected order `strength`, `dexterity`, `constitution`, `intelligence`, `wisdom`, `charisma`; loop `CHECK(std::string(agent_attribute_name(static_cast<AgentAttribute>(i))) == expected)`.
4. `"spawns an agent inside the terrain"` — keep the existing assertions and add `CHECK(state.agents()[0].state == AgentState::Idle);`, `CHECK(state.agents()[0].duration >= 30.0f);`, `CHECK(state.agents()[0].duration <= 120.0f);`, and two loops asserting every `needs` entry is `0.0f` and every `attributes` entry is `0.0f`.
5. `"rejects an agent outside the terrain"` — unchanged.
6. `"needs rise with game time and stop at 100"` (new): spawn at `(32.0, 32.0)` with `64`; `state.updateAgents(100.0, 64);` then hunger `== Catch::Approx(1.0f).epsilon(0.001)` and comfort `== Catch::Approx(0.5f).epsilon(0.001)`; then `state.updateAgents(20000.0, 64);` and every need `== Catch::Approx(100.0f)`.
7. `"agents walk towards their target"` — loop up to 2000 calls of `state.updateAgents(1.0, 64)` while `state.agents()[0].state != AgentState::Wander`; `REQUIRE(state.agents()[0].state == AgentState::Wander);` (needs reach at most 20 after 2000 game seconds, below every threshold); then record the target, call `state.updateAgents(1.0, 64)`, and keep the existing distance-shrank and `[0, 64]` bounds checks.
8. `"a zero delta leaves agents where they are"` — record `cell_x`, `cell_z`, `state`, `state_seconds` before `state.updateAgents(0.0, 64)` and `CHECK` all four unchanged.
9. `"arriving at the target starts the idle timer"` — reach `AgentState::Wander` with the same loop as case 7 and record `target_cell_x/z`; `state.updateAgents(1000.0, 64);` (`step = 25` cells, above the 12-cell maximum target distance, so the agent arrives in that one call); then `CHECK(state == AgentState::Idle)`, positions `==` the recorded target, `CHECK(state_seconds == 0.0f)`, `duration` within `[30, 120]`.
10. `"training raises one attribute from zero"` (new): spawn one agent; loop up to 4000 calls of `state.updateAgents(1.0, 64)` while `state.agents()[0].state != AgentState::Train`; `REQUIRE(state.agents()[0].state == AgentState::Train);`; record `training_attribute` and `attributes[training_attribute]` (must be `0.0f`); `state.updateAgents(1.0, 64);`; `CHECK(attributes[training_attribute] == Catch::Approx(0.01f).epsilon(0.001));` and every other attribute `CHECK(... == 0.0f)`.
11. `"essential needs demand attention before high needs do"` (new): spawn one agent at `(32.0, 32.0)`, `64`; loop `tick` from `1` while `tick <= 10000` calling `state.updateAgents(1.0, 64)`, stopping at the first tick where `state.agents()[0].state == AgentState::SeekNeed`; `REQUIRE(tick <= 10000);`, `CHECK(tick >= 5900);` (hunger crosses 60 at 6000 game seconds; float accumulation plus one wander/idle/train cycle of slack), `CHECK(tick < 7000);`, and at that moment `CHECK(agent.needs[hunger] >= 60.0f);` `CHECK(agent.needs[comfort] < 80.0f);`.
12. `"agents stay inside the terrain over a long run"` — keep the 2000 × `updateAgents(1.0, 64)` loop and the position bounds; add for every need `CHECK(value >= 0.0f); CHECK(value <= 100.0f);` and the same for every attribute.

### Step 2 — expose needs and attributes to Lua (`src/main.cpp`)

In the `game.set_function("agents", ...)` body (~line 386), inside the existing `for (std::size_t i = 0; i < list.size(); ++i)` loop, after `entry["cell_z"]`, add:

```cpp
                sol::table needs = lua.create_table();

                for (std::size_t n = 0; n < kAgentNeedCount; ++n) {
                    needs[agent_need_name(static_cast<AgentNeed>(n))] =
                        list[i].needs[n];
                }

                entry["needs"] = needs;

                sol::table attributes = lua.create_table();

                for (std::size_t n = 0; n < kAgentAttributeCount; ++n) {
                    attributes[
                        agent_attribute_name(static_cast<AgentAttribute>(n))
                    ] = list[i].attributes[n];
                }

                entry["attributes"] = attributes;
```

No state field, no priority field, no training-attribute field: `AgentState` stays C++-internal, priorities are compile-time table data, and attribute values already show the effect of training. `src/gfx/agents.cpp` is untouched — the renderer reads only `kind`, `cell_x`, `cell_z`.

## Critical files & anchors

| File | Anchor | Why |
|---|---|---|
| `src/game/game_state.h` | `struct Agent` (29–37), `AgentKind` block (18–27), private `pickAgentTarget` (79) | every field the renderer and tests read lives here; `idle_seconds` is deleted and `duration` takes over |
| `src/game/game_state.cpp` | anonymous namespace (10–16), `spawnAgent` (105–143), `updateAgents` (146–190) | drift, training and the `switch` tick replace the idle-timer body |
| `tests/test_agents.cpp` | cases 71–128 (`agents walk`, `zero delta`, `arriving`) | the three cases that assert on `idle_seconds` today must be re-expressed with `state`/`duration` |
| `src/main.cpp` | `game.set_function("agents"` (386–400) | the only consumer outside `GameState` |

## Verification

All commands from the repo root; `build-mac` already exists.

1. `cmake --build --preset mac-debug` → succeeds (warnings are errors).
2. `./build-mac/random_city_tests "[agents]"` → 12 test cases pass, including `training raises one attribute from zero` and `essential needs demand attention before high needs do`.
3. `ctest --test-dir build-mac -C Debug --output-on-failure` → 100% pass.
4. Lua surface, end to end: create a throwaway mod `data/probe/main.lua` containing
   ```lua
   for i, a in ipairs(game.agents()) do
       print(a.kind .. " " .. i .. " hunger=" .. tostring(a.needs.hunger)
           .. " strength=" .. tostring(a.attributes.strength)
           .. " charisma=" .. tostring(a.attributes.charisma))
   end
   ```
   then run `SDL_VULKAN_LIBRARY=/opt/homebrew/lib/libMoltenVK.dylib ./build-mac/random_city`, wait ~6 s, kill it. Expect six `Event caught: person <n> hunger=0 strength=0 charisma=0` lines after the existing `spawned person at cell (...)` lines and before `agents: loaded 1 model(s)`, and no Lua error lines. Delete `data/probe/` afterwards (temporary scaffold).
5. Visual: the six figures still stand in front of the house, walk in short hops and sometimes stand still while training — unchanged by this slice apart from that pause; `Space` still freezes everything (`updateAgents` receives `0.0` from `Simulation::advance`).

## Assumptions & contingencies

- Needs drift up only and attributes rise only: nothing lowers a need, so after ~1.7 game hours every agent stays in `SeekNeed` (walk a random target, idle, seek again). Dropping a need on arrival would be a gameplay decision this slice does not make.
- Training is chosen on half of the idle expiries that no need interrupts, and trains one randomly chosen attribute for the session at `0.01` per game second (100 in 10 000 game seconds ≈ 2.8 game hours). These three numbers are the only places the tuning appears; retuning them cannot break code, but tests 10 and 11 assert on them (`0.01` gain, seek-tick window) and must be retuned together.
- Attributes have no effect on needs, speed or anything else in this slice; the values only accumulate and are readable from Lua.
