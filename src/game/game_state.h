#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <random>
#include <string>
#include <vector>

class EventBus;

struct BuildingPlacement
{
    std::string name;
    std::uint32_t cell_x = 0;
    std::uint32_t cell_z = 0;
};

enum class AgentKind
{
    Person
};

// The Lua-facing name: "person".
const char* agent_kind_name(AgentKind kind);

// Fills `kind` from a Lua-facing name; false when the name is unknown.
bool agent_kind_from_name(const std::string& name, AgentKind& kind);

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

// Value at which a need of this priority starts demanding attention.
float agent_need_threshold(NeedPriority priority);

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

// UI label for what the agent is doing.
const char* agent_state_name(AgentState state);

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

class GameState {
public:
    bool createResource(const std::string& name, std::int64_t amount);

    std::int64_t resourceAmount(const std::string& name) const;

    bool placeBuilding(
        const std::string& name,
        int width_m,
        int depth_m,
        std::int64_t cell_x,
        std::int64_t cell_z,
        std::uint32_t terrain_cells,
        EventBus& event_bus
    );

    const std::vector<BuildingPlacement>& buildingPlacements() const;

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

private:
    std::map<std::string, std::int64_t> resources;

    std::vector<BuildingPlacement> placedBuildings;

    std::vector<Agent> agent_list;
    std::mt19937 agent_random{ 2024u };   // fixed seed: same city every run

    void pickAgentTarget(Agent& agent, std::uint32_t terrain_cells);
    void enterAgentIdle(Agent& agent);
    void chooseNextActivity(Agent& agent, std::uint32_t terrain_cells);
    void enterAgentTraining(Agent& agent);
};
