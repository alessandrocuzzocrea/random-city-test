#include "game/game_state.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include "events/event_bus.h"
#include "events/events.h"
#include "game/building_definitions.h"
#include "game/grid.h"
#include "game/navigation.h"
#include "game/simulation.h"

float kPersonWalkSpeedPerGameSecond = 0.025f;
float kMinTargetDistance = 3.0f;
float kMaxTargetDistance = 12.0f;
float kMinIdleGameSeconds = 30.0f;
float kMaxIdleGameSeconds = 120.0f;
float kMaxNeedValue = 100.0f;
float kMaxAttributeValue = 1.0f;
float kEssentialNeedThreshold = 60.0f;
float kHighNeedThreshold = 80.0f;
float kTrainAttributeGainPerGameSecond = 0.0001f;
float kTrainChance = 0.5f;

struct NeedInfo
{
    const char* name;
    NeedPriority priority;
    float rise_per_game_second;
};

// order here must match AgentNeed's order
NeedInfo kNeedInfo[kAgentNeedCount] = {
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

const char* kAttributeNames[kAgentAttributeCount] = {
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

bool agentNeedsAttention(const Agent& agent)
{
    for (std::size_t i = 0; i < kAgentNeedCount; ++i)
    {
        const float threshold =
            agent_need_threshold(kNeedInfo[i].priority);

        if (agent.needs[i] >= threshold)
        {
            return true;
        }
    }

    return false;
}

bool walkTowardsTarget(Agent& agent, float game_seconds)
{
    float remaining = kPersonWalkSpeedPerGameSecond * game_seconds;

    while (agent.path_index < agent.path.size())
    {
        const AgentPathPoint& waypoint = agent.path[agent.path_index];
        const float to_x = waypoint.cell_x - agent.cell_x;
        const float to_z = waypoint.cell_z - agent.cell_z;
        const float distance = std::sqrt(to_x * to_x + to_z * to_z);

        if (distance <= remaining)
        {
            agent.cell_x = waypoint.cell_x;
            agent.cell_z = waypoint.cell_z;
            remaining -= distance;
            ++agent.path_index;
            continue;
        }

        agent.cell_x += to_x / distance * remaining;
        agent.cell_z += to_z / distance * remaining;
        return false;
    }

    return true;
}

StreetTile choose_street_tile(bool north, bool east, bool south, bool west)
{
    if (east || west) {
        return (north || south)
            ? StreetTile::Intersection
            : StreetTile::Horizontal;
    }

    return StreetTile::Vertical;
}

const char* agent_kind_name(AgentKind kind)
{
    return kind == AgentKind::Person ? "person" : "unknown";
}

std::string agent_display_name(const Agent& agent, std::size_t index)
{
    std::string name = agent_kind_name(agent.kind);

    if (!name.empty() && name[0] >= 'a' && name[0] <= 'z') {
        name[0] = static_cast<char>(name[0] - 'a' + 'A');
    }

    return name + " #" + std::to_string(index + 1);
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

const char* agent_need_name(AgentNeed need)
{
    return needInfo(need).name;
}

NeedPriority agent_need_priority(AgentNeed need)
{
    return needInfo(need).priority;
}

float agent_need_threshold(NeedPriority priority)
{
    return priority == NeedPriority::Essential
        ? kEssentialNeedThreshold
        : kHighNeedThreshold;
}

const char* agent_state_name(AgentState state)
{
    switch (state)
    {
    case AgentState::Idle:
        return "Idle";
    case AgentState::Wander:
        return "Wandering";
    case AgentState::Train:
        return "Training";
    case AgentState::SeekNeed:
        return "Seeking needs";
    }

    return "Idle";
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

HousingStatus group_housing_status(const Group& group)
{
    return group.home_building_id == kNoId
        ? HousingStatus::Homeless
        : HousingStatus::Housed;
}

void GameState::setBuildingDefinitions(
    const BuildingDefinitions& new_definitions
)
{
    definitions = &new_definitions;
    refreshPowerGrid();
}

void GameState::refreshPowerGrid()
{
    if (definitions == nullptr) {
        power_grid = PowerGridSummary{};
        return;
    }

    power_grid = calculate_power_grid(placedBuildings, *definitions);
}

const PowerGridSummary& GameState::powerGrid() const
{
    return power_grid;
}

bool GameState::createResource(const std::string& name, std::int64_t amount)
{
    if (name.empty()) {
        return false;
    }

    return resource_amounts.emplace(name, amount).second;
}

bool GameState::hasResource(const std::string& name) const
{
    if (name.empty()) {
        return false;
    }

    return resource_amounts.find(name) != resource_amounts.end();
}

std::int64_t GameState::resourceAmount(const std::string& name) const
{
    const auto resource = resource_amounts.find(name);

    return resource == resource_amounts.end() ? 0 : resource->second;
}

const std::map<std::string, std::int64_t>& GameState::resources() const
{
    return resource_amounts;
}

bool GameState::canRunBuilding(const BuildingDefinition& definition) const
{
    for (const auto& entry : definition.inputs) {
        if (is_flow_resource(entry.first)) {
            continue;
        }

        const std::int64_t required =
            static_cast<std::int64_t>(entry.second);

        if (resourceAmount(entry.first) < required) {
            return false;
        }
    }

    return true;
}

void GameState::runBuildingRecipes()
{
    for (BuildingPlacement& placement : placedBuildings) {
        const BuildingDefinition* definition =
            definitions != nullptr
                ? definitions->find(placement.name)
                : nullptr;

        if (definition == nullptr) {
            placement.active = true;
            continue;
        }

        if (!canRunBuilding(*definition)) {
            placement.active = false;
            continue;
        }

        for (const auto& entry : definition->inputs) {
            if (is_flow_resource(entry.first)) {
                continue;
            }

            const std::int64_t amount =
                static_cast<std::int64_t>(entry.second);

            if (amount <= 0) {
                continue;
            }

            const auto resource = resource_amounts.find(entry.first);

            if (resource != resource_amounts.end()) {
                resource->second -= amount;
            }
        }

        for (const auto& entry : definition->outputs) {
            if (is_flow_resource(entry.first)) {
                continue;
            }

            const std::int64_t amount =
                static_cast<std::int64_t>(entry.second);

            if (amount <= 0) {
                continue;
            }

            resource_amounts[entry.first] += amount;
        }

        placement.active = true;
    }
}

void GameState::updateEconomy(std::int64_t total_game_minutes)
{
    if (total_game_minutes < 0) {
        return;
    }

    const std::int64_t completed_months =
        total_game_minutes / Simulation::MINUTES_PER_MONTH;

    if (completed_months <= charged_upkeep_months) {
        return;
    }

    const std::int64_t months = completed_months - charged_upkeep_months;
    charged_upkeep_months = completed_months;

    if (!hasResource(kCurrencyResource)) {
        return;
    }

    for (std::int64_t month = 0; month < months; ++month) {
        std::int64_t upkeep = 0;

        if (definitions != nullptr) {
            for (const BuildingPlacement& placement : placedBuildings) {
                const BuildingDefinition* definition =
                    definitions->find(placement.name);

                if (definition != nullptr) {
                    upkeep +=
                        static_cast<std::int64_t>(definition->empty_upkeep);
                }
            }
        }

        if (upkeep > 0) {
            const auto resource = resource_amounts.find(kCurrencyResource);

            if (resource != resource_amounts.end()) {
                resource->second -= upkeep;
            }
        }

        runBuildingRecipes();
    }

    refreshPowerGrid();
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
    const std::int64_t first_cell = min_cell_index(terrain_cells);
    const std::int64_t last_cell = end_cell_index(terrain_cells);

    if (cell_x < first_cell || cell_z < first_cell
        || cell_x > last_cell - width_m
        || cell_z > last_cell - depth_m)
    {
        std::ostringstream stream;
        stream << "placeBuilding: " << name << " does not fit at cell ("
               << cell_x << ", " << cell_z << ")";
        event_bus.publish(LogMessage{ stream.str() });
        return false;
    }

    const BuildingDefinition* definition =
        definitions != nullptr ? definitions->find(name) : nullptr;

    if (definition != nullptr && hasResource(kCurrencyResource)) {
        const std::int64_t cost =
            static_cast<std::int64_t>(definition->construction_cost);
        const std::int64_t balance = resourceAmount(kCurrencyResource);

        if (balance < cost) {
            event_bus.publish(LogMessage{
                "placeBuilding: not enough " + std::string(kCurrencyResource)
                + " for " + name + ": need " + std::to_string(cost)
                + ", have " + std::to_string(balance)
            });
            return false;
        }
    }

    BuildingPlacement placement;
    placement.id = next_building_id;
    ++next_building_id;
    placement.name = name;
    placement.cell_x = cell_x;
    placement.cell_z = cell_z;
    placement.width_m = width_m;
    placement.depth_m = depth_m;
    placedBuildings.push_back(placement);

    if (definition != nullptr && hasResource(kCurrencyResource)) {
        const auto resource = resource_amounts.find(kCurrencyResource);

        if (resource != resource_amounts.end()) {
            resource->second -=
                static_cast<std::int64_t>(definition->construction_cost);
        }
    }

    placedBuildings.back().active =
        definition == nullptr || canRunBuilding(*definition);
    refreshPowerGrid();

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

bool GameState::placeStreet(
    std::int64_t cell_x,
    std::int64_t cell_z,
    std::uint32_t terrain_cells
)
{
    const std::int64_t first_cell = min_cell_index(terrain_cells);
    const std::int64_t last_cell = end_cell_index(terrain_cells);

    if (cell_x < first_cell || cell_z < first_cell
        || cell_x >= last_cell || cell_z >= last_cell) {
        return false;
    }

    for (const BuildingPlacement& placement : placedBuildings) {
        if (cell_x >= placement.cell_x &&
            cell_x < placement.cell_x + placement.width_m &&
            cell_z >= placement.cell_z &&
            cell_z < placement.cell_z + placement.depth_m) {
            return false;
        }
    }

    return street_cells.emplace(cell_x, cell_z).second;
}

bool GameState::hasStreet(std::int64_t cell_x, std::int64_t cell_z) const
{
    return street_cells.count({ cell_x, cell_z }) != 0;
}

bool GameState::removeStreet(std::int64_t cell_x, std::int64_t cell_z)
{
    return street_cells.erase({ cell_x, cell_z }) != 0;
}

const std::set<std::pair<std::int64_t, std::int64_t>>&
GameState::streetCells() const
{
    return street_cells;
}

void GameState::initializeTerrainCells(std::uint32_t cells)
{
    const std::size_t count =
        static_cast<std::size_t>(cells) * static_cast<std::size_t>(cells);

    terrain_cell_data.assign(count, TerrainCellData{});
}

std::vector<TerrainCellData>& GameState::terrainCellData()
{
    return terrain_cell_data;
}

const std::vector<TerrainCellData>& GameState::terrainCellData() const
{
    return terrain_cell_data;
}

bool GameState::removeBuildingAt(std::int64_t cell_x, std::int64_t cell_z)
{
    for (std::size_t i = 0; i < placedBuildings.size(); ++i) {
        const BuildingPlacement& placement = placedBuildings[i];

        if (cell_x >= placement.cell_x &&
            cell_x < placement.cell_x + placement.width_m &&
            cell_z >= placement.cell_z &&
            cell_z < placement.cell_z + placement.depth_m) {
            placedBuildings.erase(placedBuildings.begin() + i);
            refreshPowerGrid();
            return true;
        }
    }

    return false;
}

GroupId GameState::createGroup(BuildingId home_building_id)
{
    if (home_building_id != kNoId) {
        bool found = false;

        for (const BuildingPlacement& placement : placedBuildings) {
            if (placement.id == home_building_id) {
                found = true;
                break;
            }
        }

        if (!found) {
            return kNoId;
        }
    }

    Group group;
    group.id = next_group_id;
    ++next_group_id;
    group.home_building_id = home_building_id;
    group_list.push_back(group);
    return group.id;
}

bool GameState::spawnAgent(
    AgentKind kind,
    double cell_x,
    double cell_z,
    std::uint32_t terrain_cells,
    EventBus& event_bus
)
{
    return spawnAgentWithGroup(
        kind, cell_x, cell_z, terrain_cells, kNoId, event_bus);
}

bool GameState::spawnAgentInGroup(
    AgentKind kind,
    double cell_x,
    double cell_z,
    std::uint32_t terrain_cells,
    GroupId group_id,
    EventBus& event_bus
)
{
    if (group_id == kNoId) {
        event_bus.publish(LogMessage{
            "spawnAgent: unknown group " + std::to_string(group_id)
        });
        return false;
    }

    return spawnAgentWithGroup(
        kind, cell_x, cell_z, terrain_cells, group_id, event_bus);
}

bool GameState::spawnAgentWithGroup(
    AgentKind kind,
    double cell_x,
    double cell_z,
    std::uint32_t terrain_cells,
    GroupId group_id,
    EventBus& event_bus
)
{
    const double first_cell =
        static_cast<double>(min_cell_index(terrain_cells));
    const double last_cell =
        static_cast<double>(end_cell_index(terrain_cells));

    if (!std::isfinite(cell_x) || !std::isfinite(cell_z)
        || cell_x < first_cell || cell_z < first_cell
        || cell_x > last_cell || cell_z > last_cell)
    {
        std::ostringstream stream;
        stream << "spawnAgent: position (" << cell_x << ", " << cell_z
               << ") is outside the terrain";
        event_bus.publish(LogMessage{ stream.str() });
        return false;
    }

    std::size_t existing_group = group_list.size();

    if (group_id != kNoId) {
        for (std::size_t i = 0; i < group_list.size(); ++i) {
            if (group_list[i].id == group_id) {
                existing_group = i;
                break;
            }
        }

        if (existing_group == group_list.size()) {
            event_bus.publish(LogMessage{
                "spawnAgent: unknown group " + std::to_string(group_id)
            });
            return false;
        }
    }

    Agent agent;
    agent.id = next_agent_id;
    ++next_agent_id;

    if (group_id == kNoId) {
        agent.group_id = next_group_id;
        ++next_group_id;
    } else {
        agent.group_id = group_id;
    }

    agent.kind = kind;
    agent.cell_x = static_cast<float>(cell_x);
    agent.cell_z = static_cast<float>(cell_z);

    enterAgentIdle(agent);
    if (!pickAgentTarget(agent, terrain_cells))
    {
        agent.target_cell_x = agent.cell_x;
        agent.target_cell_z = agent.cell_z;
        agent.path.clear();
        agent.path_index = 0;
    }
    agent_list.push_back(agent);

    if (group_id == kNoId) {
        Group group;
        group.id = agent.group_id;
        group.members.push_back(agent.id);
        group.home_building_id = kNoId;
        group_list.push_back(group);
    } else {
        Group& group = group_list[existing_group];
        group.members.push_back(agent.id);

        if (group.home_building_id != kNoId) {
            for (BuildingPlacement& placement : placedBuildings) {
                if (placement.id == group.home_building_id) {
                    ++placement.current_occupancy;
                    break;
                }
            }
        }
    }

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

const std::vector<Group>& GameState::groups() const
{
    return group_list;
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
        {
            bool path_ready = true;

            if (agent.path_index < agent.path.size())
            {
                const AgentPathPoint& waypoint = agent.path[agent.path_index];

                if (cell_in_building_footprint(
                        placedBuildings,
                        static_cast<int>(std::floor(waypoint.cell_x)),
                        static_cast<int>(std::floor(waypoint.cell_z))))
                {
                    path_ready = pickAgentTarget(agent, terrain_cells);

                    if (!path_ready)
                    {
                        enterAgentIdle(agent);
                    }
                }
            }

            if (path_ready && walkTowardsTarget(agent, dt))
            {
                enterAgentIdle(agent);
            }
            break;
        }
        }
    }
}

void GameState::enterAgentIdle(Agent& agent)
{
    std::uniform_real_distribution<float> duration_distribution(
        kMinIdleGameSeconds, kMaxIdleGameSeconds);

    agent.state = AgentState::Idle;
    agent.state_seconds = 0.0f;
    agent.duration = duration_distribution(agent_random);
    agent.path.clear();
    agent.path_index = 0;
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
    agent.path.clear();
    agent.path_index = 0;
}

void GameState::chooseNextActivity(Agent& agent, std::uint32_t terrain_cells)
{
    if (agentNeedsAttention(agent))
    {
        if (!pickAgentTarget(agent, terrain_cells))
        {
            enterAgentIdle(agent);
            return;
        }

        agent.state = AgentState::SeekNeed;
        agent.state_seconds = 0.0f;
        return;
    }

    std::uniform_real_distribution<float> chance_distribution(0.0f, 1.0f);

    if (chance_distribution(agent_random) < kTrainChance)
    {
        enterAgentTraining(agent);
        return;
    }

    if (!pickAgentTarget(agent, terrain_cells))
    {
        enterAgentIdle(agent);
        return;
    }

    agent.state = AgentState::Wander;
    agent.state_seconds = 0.0f;
}

bool GameState::pickAgentTarget(Agent& agent, std::uint32_t terrain_cells)
{
    if (terrain_cells == 0)
    {
        return false;
    }

    std::uniform_real_distribution<float> angle_distribution(
        0.0f, 2.0f * 3.14159265f);
    std::uniform_real_distribution<float> distance_distribution(
        kMinTargetDistance, kMaxTargetDistance);

    const std::int64_t first_cell = min_cell_index(terrain_cells);
    const std::int64_t last_cell = end_cell_index(terrain_cells) - 1;

    const int start_x = static_cast<int>(std::clamp(
        static_cast<std::int64_t>(std::floor(agent.cell_x)),
        first_cell,
        last_cell));
    const int start_z = static_cast<int>(std::clamp(
        static_cast<std::int64_t>(std::floor(agent.cell_z)),
        first_cell,
        last_cell));

    for (int attempt = 0; attempt < 32; ++attempt)
    {
        const float angle = angle_distribution(agent_random);
        const float distance = distance_distribution(agent_random);
        const int candidate_x = static_cast<int>(std::clamp(
            static_cast<std::int64_t>(std::floor(
                agent.cell_x + std::cos(angle) * distance)),
            first_cell,
            last_cell));
        const int candidate_z = static_cast<int>(std::clamp(
            static_cast<std::int64_t>(std::floor(
                agent.cell_z + std::sin(angle) * distance)),
            first_cell,
            last_cell));

        if (cell_in_building_footprint(
                placedBuildings, candidate_x, candidate_z))
        {
            continue;
        }

        std::vector<PathCell> path;
        if (!find_grid_path(
                start_x,
                start_z,
                candidate_x,
                candidate_z,
                terrain_cells,
                placedBuildings,
                street_cells,
                path))
        {
            continue;
        }

        agent.target_cell_x = static_cast<float>(candidate_x) + 0.5f;
        agent.target_cell_z = static_cast<float>(candidate_z) + 0.5f;

        agent.path.clear();
        for (std::size_t i = 1; i < path.size(); ++i)
        {
            agent.path.push_back(AgentPathPoint{
                static_cast<float>(path[i].x) + 0.5f,
                static_cast<float>(path[i].z) + 0.5f
            });
        }

        if (agent.path.empty())
        {
            agent.path.push_back(AgentPathPoint{
                agent.target_cell_x,
                agent.target_cell_z
            });
        }

        agent.path_index = 0;
        return true;
    }

    return false;
}
