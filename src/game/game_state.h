#pragma once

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

struct Agent
{
    AgentKind kind = AgentKind::Person;
    float cell_x = 0.0f;         // world position in terrain cells
    float cell_z = 0.0f;
    float target_cell_x = 0.0f;  // where it is walking to
    float target_cell_z = 0.0f;
    float idle_seconds = 0.0f;   // > 0 while standing still, in game seconds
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
};
