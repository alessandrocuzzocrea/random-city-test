#include "game/game_state.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "events/event_bus.h"
#include "events/events.h"

namespace
{
// Game time runs 60 game seconds per real second at 1x, so 0.025 m per game
// second walks 1.5 m per real second on screen.
constexpr float kPersonWalkSpeedPerGameSecond = 0.025f;
constexpr float kMinTargetDistance = 3.0f;
constexpr float kMaxTargetDistance = 12.0f;
constexpr float kMinIdleGameSeconds = 30.0f;
constexpr float kMaxIdleGameSeconds = 120.0f;
}

const char* agent_kind_name(AgentKind kind)
{
    return kind == AgentKind::Person ? "person" : "unknown";
}

bool agent_kind_from_name(const std::string& name, AgentKind& kind)
{
    if (name == "person")
    {
        kind = AgentKind::Person;
        return true;
    }

    return false;
}

bool GameState::createResource(const std::string& name, std::int64_t amount)
{
    if (name.empty()) {
        return false;
    }

    return resources.emplace(name, amount).second;
}

std::int64_t GameState::resourceAmount(const std::string& name) const
{
    const auto resource = resources.find(name);

    return resource == resources.end() ? 0 : resource->second;
}

bool GameState::placeBuilding(
    const std::string& name,
    int width_m,
    int depth_m,
    std::int64_t cell_x,
    std::int64_t cell_z,
    std::uint32_t terrain_cells,
    EventBus& event_bus
)
{
    if (cell_x < 0 || cell_z < 0)
    {
        std::ostringstream stream;
        stream << "placeBuilding: negative cell coordinates ("
               << cell_x << ", " << cell_z << ")";
        event_bus.publish(LogMessage{ stream.str() });
        return false;
    }

    const std::uint64_t end_x = static_cast<std::uint64_t>(cell_x)
        + static_cast<std::uint64_t>(width_m);
    const std::uint64_t end_z = static_cast<std::uint64_t>(cell_z)
        + static_cast<std::uint64_t>(depth_m);

    if (end_x > static_cast<std::uint64_t>(terrain_cells)
        || end_z > static_cast<std::uint64_t>(terrain_cells))
    {
        std::ostringstream stream;
        stream << "placeBuilding: " << name << " does not fit at cell ("
               << cell_x << ", " << cell_z << ")";
        event_bus.publish(LogMessage{ stream.str() });
        return false;
    }

    BuildingPlacement placement;
    placement.name = name;
    placement.cell_x = static_cast<std::uint32_t>(cell_x);
    placement.cell_z = static_cast<std::uint32_t>(cell_z);
    placedBuildings.push_back(placement);

    std::ostringstream stream;
    stream << "placed " << name << " at cell (" << cell_x << ", " << cell_z
           << "), occupying " << width_m << " x " << depth_m << " cells";
    event_bus.publish(LogMessage{ stream.str() });
    return true;
}

const std::vector<BuildingPlacement>& GameState::buildingPlacements() const
{
    return placedBuildings;
}

bool GameState::spawnAgent(
    AgentKind kind,
    double cell_x,
    double cell_z,
    std::uint32_t terrain_cells,
    EventBus& event_bus
)
{
    if (!std::isfinite(cell_x) || !std::isfinite(cell_z)
        || cell_x < 0.0 || cell_z < 0.0
        || cell_x > static_cast<double>(terrain_cells)
        || cell_z > static_cast<double>(terrain_cells))
    {
        std::ostringstream stream;
        stream << "spawnAgent: position (" << cell_x << ", " << cell_z
               << ") is outside the terrain";
        event_bus.publish(LogMessage{ stream.str() });
        return false;
    }

    Agent agent;
    agent.kind = kind;
    agent.cell_x = static_cast<float>(cell_x);
    agent.cell_z = static_cast<float>(cell_z);
    agent.idle_seconds = 0.0f;

    pickAgentTarget(agent, terrain_cells);
    agent_list.push_back(agent);

    std::ostringstream stream;
    stream << "spawned " << agent_kind_name(kind) << " at cell ("
           << cell_x << ", " << cell_z << ")";
    event_bus.publish(LogMessage{ stream.str() });
    return true;
}

const std::vector<Agent>& GameState::agents() const
{
    return agent_list;
}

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
        if (agent.idle_seconds > 0.0f)
        {
            agent.idle_seconds -= dt;

            if (agent.idle_seconds <= 0.0f)
            {
                agent.idle_seconds = 0.0f;
                pickAgentTarget(agent, terrain_cells);
            }

            continue;
        }

        const float to_x = agent.target_cell_x - agent.cell_x;
        const float to_z = agent.target_cell_z - agent.cell_z;
        const float distance = std::sqrt(to_x * to_x + to_z * to_z);
        const float step = kPersonWalkSpeedPerGameSecond * dt;

        if (distance <= step)
        {
            agent.cell_x = agent.target_cell_x;
            agent.cell_z = agent.target_cell_z;

            std::uniform_real_distribution<float> idle_distribution(
                kMinIdleGameSeconds, kMaxIdleGameSeconds);
            agent.idle_seconds = idle_distribution(agent_random);
        }
        else
        {
            agent.cell_x += to_x / distance * step;
            agent.cell_z += to_z / distance * step;
        }
    }
}

void GameState::pickAgentTarget(Agent& agent, std::uint32_t terrain_cells)
{
    std::uniform_real_distribution<float> angle_distribution(
        0.0f, 2.0f * 3.14159265f);
    std::uniform_real_distribution<float> distance_distribution(
        kMinTargetDistance, kMaxTargetDistance);

    const float angle = angle_distribution(agent_random);
    const float distance = distance_distribution(agent_random);
    const float limit = static_cast<float>(terrain_cells);

    agent.target_cell_x = std::clamp(
        agent.cell_x + std::cos(angle) * distance, 0.0f, limit);
    agent.target_cell_z = std::clamp(
        agent.cell_z + std::sin(angle) * distance, 0.0f, limit);
}
