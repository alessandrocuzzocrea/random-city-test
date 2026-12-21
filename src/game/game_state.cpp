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
float kMinWorkGameSeconds = 60.0f;
float kMaxWorkGameSeconds = 240.0f;
constexpr std::int64_t kMonthlyTaxPerResident = 2;

static std::vector<MonthlyMoneySource> top_money_sources(
    const std::map<std::string, std::int64_t>& amounts
)
{
    std::vector<MonthlyMoneySource> sources;

    for (const auto& entry : amounts) {
        if (entry.second > 0) {
            sources.push_back(MonthlyMoneySource{ entry.first, entry.second });
        }
    }

    std::sort(
        sources.begin(),
        sources.end(),
        [](const MonthlyMoneySource& a, const MonthlyMoneySource& b) {
            if (a.amount != b.amount) {
                return a.amount > b.amount;
            }

            return a.name < b.name;
        }
    );

    if (sources.size() > 5) {
        sources.resize(5);
    }

    return sources;
}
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

StreetTile choose_street_tile(
    bool north,
    bool east,
    bool south,
    bool west,
    bool north_east,
    bool south_east,
    bool south_west,
    bool north_west
)
{
    std::uint32_t mask = 0;

    if (north) {
        mask |= static_cast<std::uint32_t>(StreetTile::North);
    }
    if (east) {
        mask |= static_cast<std::uint32_t>(StreetTile::East);
    }
    if (south) {
        mask |= static_cast<std::uint32_t>(StreetTile::South);
    }
    if (west) {
        mask |= static_cast<std::uint32_t>(StreetTile::West);
    }
    if (north_east) {
        mask |= static_cast<std::uint32_t>(StreetTile::NorthEast);
    }
    if (south_east) {
        mask |= static_cast<std::uint32_t>(StreetTile::SouthEast);
    }
    if (south_west) {
        mask |= static_cast<std::uint32_t>(StreetTile::SouthWest);
    }
    if (north_west) {
        mask |= static_cast<std::uint32_t>(StreetTile::NorthWest);
    }

    return static_cast<StreetTile>(mask);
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
    case AgentState::Work:
        return "Working";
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
    refreshTerrainPollution();
    assignAvailableWorkers();
    refreshBuildingActivity();
}

void GameState::refreshTerrainPollution()
{
    ++terrain_pollution_version;

    for (TerrainCellData& cell : terrain_cell_data) {
        cell.pollution = 0.0f;
    }

    if (terrain_cell_side == 0 || definitions == nullptr
        || terrain_cell_data.empty()) {
        return;
    }

    const std::int64_t first = min_cell_index(terrain_cell_side);
    const std::int64_t end = end_cell_index(terrain_cell_side);
    const std::size_t side = static_cast<std::size_t>(terrain_cell_side);
    const std::int64_t radius_cells =
        static_cast<std::int64_t>(kPollutionInfluenceRadius);

    for (const BuildingPlacement& placement : placedBuildings) {
        const BuildingDefinition* definition =
            definitions->find(placement.name);

        if (definition == nullptr || definition->pollution <= 0.0) {
            continue;
        }

        const std::int64_t first_x =
            std::max(first, placement.cell_x - radius_cells);
        const std::int64_t end_x =
            std::min(end, placement.cell_x + placement.width_m + radius_cells);
        const std::int64_t first_z =
            std::max(first, placement.cell_z - radius_cells);
        const std::int64_t end_z =
            std::min(end, placement.cell_z + placement.depth_m + radius_cells);

        const float left = static_cast<float>(placement.cell_x);
        const float right =
            static_cast<float>(placement.cell_x + placement.width_m);
        const float top = static_cast<float>(placement.cell_z);
        const float bottom =
            static_cast<float>(placement.cell_z + placement.depth_m);
        const float emission = static_cast<float>(definition->pollution);

        for (std::int64_t cell_z = first_z; cell_z < end_z; ++cell_z) {
            const float center_z = static_cast<float>(cell_z) + 0.5f;

            float dz = 0.0f;
            if (center_z < top) {
                dz = top - center_z;
            } else if (center_z > bottom) {
                dz = center_z - bottom;
            }

            for (std::int64_t cell_x = first_x; cell_x < end_x; ++cell_x) {
                const float center_x = static_cast<float>(cell_x) + 0.5f;

                float dx = 0.0f;
                if (center_x < left) {
                    dx = left - center_x;
                } else if (center_x > right) {
                    dx = center_x - right;
                }

                const float distance = std::sqrt(dx * dx + dz * dz);
                if (distance >= kPollutionInfluenceRadius) {
                    continue;
                }

                const float contribution =
                    emission * (1.0f - distance / kPollutionInfluenceRadius);
                const std::size_t index =
                    static_cast<std::size_t>(cell_x - first)
                    + static_cast<std::size_t>(cell_z - first) * side;

                terrain_cell_data[index].pollution = std::min(
                    kMaxTerrainPollution,
                    terrain_cell_data[index].pollution + contribution);
            }
        }
    }
}

void GameState::refreshPowerGrid()
{
    if (definitions == nullptr) {
        power_grid = PowerGridSummary{};
        refreshFlowResources();
        return;
    }

    power_grid = calculate_power_grid(placedBuildings, *definitions);
    refreshFlowResources();
}

void GameState::refreshFlowResources()
{
    for (const std::string& name : flow_resources) {
        const auto resource = resource_amounts.find(name);

        if (resource == resource_amounts.end()) {
            continue;
        }

        resource->second = static_cast<std::int64_t>(
            std::llround(flowResourceAmount(name)));
    }
}

void GameState::refreshBuildingActivity()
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

        const bool staffed =
            placement.current_employees >= definition->required_employees;
        placement.active = staffed && canRunBuilding(*definition);
    }

    refreshPowerGrid();
}

const PowerGridSummary& GameState::powerGrid() const
{
    return power_grid;
}

bool GameState::createResource(
    const std::string& name,
    std::int64_t amount,
    bool flow
)
{
    if (name.empty()) {
        return false;
    }

    if (!resource_amounts.emplace(name, flow ? 0 : amount).second) {
        return false;
    }

    if (flow) {
        flow_resources.insert(name);
        refreshFlowResources();
    }

    return true;
}

bool GameState::hasResource(const std::string& name) const
{
    if (name.empty()) {
        return false;
    }

    return resource_amounts.find(name) != resource_amounts.end();
}

bool GameState::isFlowResource(const std::string& name) const
{
    return flow_resources.find(name) != flow_resources.end();
}

FlowResourceSummary GameState::flowResourceSummary(
    const std::string& name
) const
{
    FlowResourceSummary summary;

    if (definitions == nullptr) {
        return summary;
    }

    for (const BuildingPlacement& placement : placedBuildings) {
        if (!placement.active) {
            continue;
        }

        const BuildingDefinition* definition =
            definitions->find(placement.name);

        if (definition == nullptr) {
            continue;
        }

        const auto output = definition->outputs.find(name);

        if (output != definition->outputs.end()) {
            summary.production += output->second;
        }

        const auto input = definition->inputs.find(name);

        if (input != definition->inputs.end()) {
            summary.consumption += input->second;
        }
    }

    summary.balance = summary.production - summary.consumption;

    if (summary.production > 0.0) {
        summary.used_percent =
            summary.consumption / summary.production * 100.0;
    } else if (summary.consumption > 0.0) {
        summary.used_percent = 100.0;
    }

    return summary;
}

double GameState::flowResourceAmount(const std::string& name) const
{
    return flowResourceSummary(name).balance;
}

std::int64_t GameState::resourceAmount(const std::string& name) const
{
    if (isFlowResource(name)) {
        return static_cast<std::int64_t>(
            std::llround(flowResourceAmount(name)));
    }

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
        if (is_flow_resource(entry.first) || isFlowResource(entry.first)) {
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

void GameState::assignAvailableWorkers()
{
    if (definitions == nullptr) {
        return;
    }

    for (BuildingPlacement& placement : placedBuildings) {
        const BuildingDefinition* definition =
            definitions->find(placement.name);

        if (definition == nullptr || definition->required_employees <= 0) {
            continue;
        }

        while (placement.current_employees < definition->required_employees) {
            bool assigned = false;

            for (Agent& agent : agent_list) {
                if (agent.workplace_building_id != kNoId) {
                    continue;
                }

                agent.workplace_building_id = placement.id;
                ++placement.current_employees;
                assigned = true;
                break;
            }

            if (!assigned) {
                break;
            }
        }
    }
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

        if (placement.current_employees < definition->required_employees) {
            placement.active = false;
            continue;
        }

        if (!canRunBuilding(*definition)) {
            placement.active = false;
            continue;
        }

        for (const auto& entry : definition->inputs) {
            if (is_flow_resource(entry.first) || isFlowResource(entry.first)) {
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
            if (is_flow_resource(entry.first) || isFlowResource(entry.first)) {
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
        runBuildingRecipes();

        std::int64_t upkeep = 0;
        std::int64_t tax_revenue = 0;
        std::map<std::string, std::int64_t> revenue_by_source;
        std::map<std::string, std::int64_t> loss_by_source;

        if (definitions != nullptr) {
            for (const BuildingPlacement& placement : placedBuildings) {
                const BuildingDefinition* definition =
                    definitions->find(placement.name);

                if (definition == nullptr) {
                    continue;
                }

                const std::string source_name =
                    definition->display_name.empty()
                        ? placement.name
                        : definition->display_name;

                upkeep +=
                    static_cast<std::int64_t>(definition->empty_upkeep);

                if (definition->empty_upkeep > 0) {
                    loss_by_source[source_name] +=
                        static_cast<std::int64_t>(definition->empty_upkeep);
                }

                if (placement.active
                    && definition->total_no_occupancy > 0
                    && placement.current_occupancy > 0) {
                    const std::int64_t tax =
                        static_cast<std::int64_t>(placement.current_occupancy)
                        * kMonthlyTaxPerResident;
                    tax_revenue += tax;
                    revenue_by_source[source_name] += tax;
                }
            }
        }

        const std::int64_t net = tax_revenue - upkeep;
        last_month_revenue = net;
        last_month_revenue_sources = top_money_sources(revenue_by_source);
        last_month_loss_sources = top_money_sources(loss_by_source);

        if (net != 0) {
            const auto resource = resource_amounts.find(kCurrencyResource);

            if (resource != resource_amounts.end()) {
                resource->second += net;
            }
        }
    }

    refreshPowerGrid();
}

std::int64_t GameState::lastMonthRevenue() const
{
    return last_month_revenue;
}

const std::vector<MonthlyMoneySource>&
GameState::lastMonthRevenueSources() const
{
    return last_month_revenue_sources;
}

const std::vector<MonthlyMoneySource>&
GameState::lastMonthLossSources() const
{
    return last_month_loss_sources;
}

void GameState::assignHomelessToHousing()
{
    if (definitions == nullptr) {
        return;
    }

    for (BuildingPlacement& placement : placedBuildings) {
        const BuildingDefinition* definition =
            definitions->find(placement.name);

        if (definition == nullptr || definition->total_no_occupancy <= 0) {
            continue;
        }

        while (placement.current_occupancy < definition->total_no_occupancy) {
            bool assigned = false;

            for (Agent& agent : agent_list) {
                std::size_t group_index = group_list.size();

                for (std::size_t i = 0; i < group_list.size(); ++i) {
                    if (group_list[i].id == agent.group_id) {
                        group_index = i;
                        break;
                    }
                }

                if (group_index == group_list.size()
                    || group_list[group_index].home_building_id != kNoId) {
                    continue;
                }

                if (group_list[group_index].members.size() == 1) {
                    group_list[group_index].home_building_id = placement.id;
                } else {
                    {
                        std::vector<AgentId>& members =
                            group_list[group_index].members;
                        members.erase(
                            std::remove(
                                members.begin(), members.end(), agent.id),
                            members.end()
                        );
                    }

                    Group new_group;
                    new_group.id = next_group_id;
                    ++next_group_id;
                    new_group.members.push_back(agent.id);
                    new_group.home_building_id = placement.id;
                    group_list.push_back(new_group);
                    agent.group_id = new_group.id;
                }

                ++placement.current_occupancy;
                assigned = true;
                break;
            }

            if (!assigned) {
                break;
            }
        }
    }
}

void GameState::addPeopleForHousingAndJobs(
    std::uint32_t terrain_cells,
    EventBus& event_bus
)
{
    if (terrain_cells == 0 || definitions == nullptr) {
        return;
    }

    assignAvailableWorkers();
    assignHomelessToHousing();
    assignAvailableWorkers();

    std::int64_t housing_vacancy = 0;
    std::int64_t job_vacancy = 0;

    for (const BuildingPlacement& placement : placedBuildings) {
        const BuildingDefinition* definition =
            definitions->find(placement.name);

        if (definition == nullptr) {
            continue;
        }

        if (definition->total_no_occupancy > placement.current_occupancy) {
            housing_vacancy +=
                static_cast<std::int64_t>(
                    definition->total_no_occupancy
                    - placement.current_occupancy);
        }

        if (definition->required_employees > placement.current_employees) {
            job_vacancy +=
                static_cast<std::int64_t>(
                    definition->required_employees
                    - placement.current_employees);
        }
    }

    const std::int64_t needed =
        std::max(housing_vacancy, job_vacancy);

    if (needed <= 0) {
        return;
    }

    bool found_spawn_cell = false;
    double spawn_x = 0.0;
    double spawn_z = 0.0;

    const std::int64_t first_cell = min_cell_index(terrain_cells);
    const std::int64_t end_cell = end_cell_index(terrain_cells);

    for (std::int64_t z = first_cell; z < end_cell && !found_spawn_cell; ++z) {
        for (std::int64_t x = first_cell; x < end_cell; ++x) {
            if (cell_in_building_footprint(
                    placedBuildings,
                    static_cast<int>(x),
                    static_cast<int>(z))) {
                continue;
            }

            spawn_x = static_cast<double>(x) + 0.5;
            spawn_z = static_cast<double>(z) + 0.5;
            found_spawn_cell = true;
            break;
        }
    }

    if (!found_spawn_cell) {
        return;
    }

    for (std::int64_t i = 0; i < needed; ++i) {
        BuildingPlacement* housing = nullptr;

        for (BuildingPlacement& placement : placedBuildings) {
            const BuildingDefinition* definition =
                definitions->find(placement.name);

            if (definition != nullptr
                && placement.current_occupancy < definition->total_no_occupancy) {
                housing = &placement;
                break;
            }
        }

        bool spawned = false;

        if (housing != nullptr) {
            GroupId group_id = kNoId;

            for (const Group& group : group_list) {
                if (group.home_building_id == housing->id) {
                    group_id = group.id;
                    break;
                }
            }

            if (group_id == kNoId) {
                group_id = createGroup(housing->id);
            }

            if (group_id != kNoId) {
                spawned = spawnAgentInGroup(
                    AgentKind::Person,
                    spawn_x,
                    spawn_z,
                    terrain_cells,
                    group_id,
                    event_bus
                );
            }
        } else {
            spawned = spawnAgent(
                AgentKind::Person,
                spawn_x,
                spawn_z,
                terrain_cells,
                event_bus
            );
        }

        if (!spawned) {
            break;
        }
    }

    assignAvailableWorkers();
    refreshBuildingActivity();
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

    for (const BuildingPlacement& existing : placedBuildings) {
        if (cell_x < existing.cell_x + existing.width_m
            && existing.cell_x < cell_x + width_m
            && cell_z < existing.cell_z + existing.depth_m
            && existing.cell_z < cell_z + depth_m) {
            std::ostringstream stream;
            stream << "placeBuilding: " << name
                   << " overlaps building at cell (" << existing.cell_x
                   << ", " << existing.cell_z << ")";
            event_bus.publish(LogMessage{ stream.str() });
            return false;
        }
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
    refreshTerrainPollution();

    if (definition != nullptr && hasResource(kCurrencyResource)) {
        const auto resource = resource_amounts.find(kCurrencyResource);

        if (resource != resource_amounts.end()) {
            resource->second -=
                static_cast<std::int64_t>(definition->construction_cost);
        }
    }

    assignAvailableWorkers();
    refreshBuildingActivity();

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

bool GameState::canPlaceStreet(
    std::int64_t cell_x,
    std::int64_t cell_z,
    std::uint32_t terrain_cells
) const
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

    return true;
}

bool GameState::placeStreet(
    std::int64_t cell_x,
    std::int64_t cell_z,
    std::uint32_t terrain_cells
)
{
    if (!canPlaceStreet(cell_x, cell_z, terrain_cells)) {
        return false;
    }

    return street_cells.emplace(cell_x, cell_z).second;
}

bool GameState::placeStreetSegment(
    std::int64_t from_x,
    std::int64_t from_z,
    std::int64_t to_x,
    std::int64_t to_z,
    std::uint32_t terrain_cells
)
{
    const std::int64_t dx = to_x - from_x;
    const std::int64_t dz = to_z - from_z;
    const std::int64_t abs_dx = dx < 0 ? -dx : dx;
    const std::int64_t abs_dz = dz < 0 ? -dz : dz;

    if ((abs_dx == 0 && abs_dz == 0) || abs_dx > 1 || abs_dz > 1) {
        return false;
    }

    if (!canPlaceStreet(from_x, from_z, terrain_cells) ||
        !canPlaceStreet(to_x, to_z, terrain_cells)) {
        return false;
    }

    street_cells.emplace(from_x, from_z);
    street_cells.emplace(to_x, to_z);

    if (abs_dx == 1 && abs_dz == 1) {
        StreetTile from_bit = StreetTile::Isolated;
        StreetTile to_bit = StreetTile::Isolated;

        if (dx == 1 && dz == -1) {
            from_bit = StreetTile::NorthEast;
            to_bit = StreetTile::SouthWest;
        } else if (dx == 1 && dz == 1) {
            from_bit = StreetTile::SouthEast;
            to_bit = StreetTile::NorthWest;
        } else if (dx == -1 && dz == 1) {
            from_bit = StreetTile::SouthWest;
            to_bit = StreetTile::NorthEast;
        } else {
            from_bit = StreetTile::NorthWest;
            to_bit = StreetTile::SouthEast;
        }

        std::uint8_t& from_mask =
            street_diagonal_masks[{ from_x, from_z }];
        from_mask = static_cast<std::uint8_t>(
            from_mask | static_cast<std::uint8_t>(from_bit));

        std::uint8_t& to_mask =
            street_diagonal_masks[{ to_x, to_z }];
        to_mask = static_cast<std::uint8_t>(
            to_mask | static_cast<std::uint8_t>(to_bit));
    }

    return true;
}

bool GameState::hasStreet(std::int64_t cell_x, std::int64_t cell_z) const
{
    return street_cells.count({ cell_x, cell_z }) != 0;
}

bool GameState::hasStreetDiagonalConnection(
    std::int64_t from_x,
    std::int64_t from_z,
    std::int64_t to_x,
    std::int64_t to_z
) const
{
    if (!hasStreet(from_x, from_z) || !hasStreet(to_x, to_z)) {
        return false;
    }

    const auto found = street_diagonal_masks.find({ from_x, from_z });
    if (found == street_diagonal_masks.end()) {
        return false;
    }

    const std::int64_t dx = to_x - from_x;
    const std::int64_t dz = to_z - from_z;
    std::uint8_t bit = 0;

    if (dx == 1 && dz == -1) {
        bit = static_cast<std::uint8_t>(StreetTile::NorthEast);
    } else if (dx == 1 && dz == 1) {
        bit = static_cast<std::uint8_t>(StreetTile::SouthEast);
    } else if (dx == -1 && dz == 1) {
        bit = static_cast<std::uint8_t>(StreetTile::SouthWest);
    } else if (dx == -1 && dz == -1) {
        bit = static_cast<std::uint8_t>(StreetTile::NorthWest);
    }

    return bit != 0 && (found->second & bit) != 0;
}

StreetTile GameState::streetTileAt(
    std::int64_t cell_x,
    std::int64_t cell_z
) const
{
    if (!hasStreet(cell_x, cell_z)) {
        return StreetTile::Isolated;
    }

    std::uint8_t diagonal = 0;
    const auto found = street_diagonal_masks.find({ cell_x, cell_z });
    if (found != street_diagonal_masks.end()) {
        diagonal = found->second;
    }

    return choose_street_tile(
        hasStreet(cell_x, cell_z - 1),
        hasStreet(cell_x + 1, cell_z),
        hasStreet(cell_x, cell_z + 1),
        hasStreet(cell_x - 1, cell_z),
        (diagonal & static_cast<std::uint8_t>(StreetTile::NorthEast)) != 0,
        (diagonal & static_cast<std::uint8_t>(StreetTile::SouthEast)) != 0,
        (diagonal & static_cast<std::uint8_t>(StreetTile::SouthWest)) != 0,
        (diagonal & static_cast<std::uint8_t>(StreetTile::NorthWest)) != 0
    );
}

bool GameState::removeStreet(std::int64_t cell_x, std::int64_t cell_z)
{
    if (street_cells.erase({ cell_x, cell_z }) == 0) {
        return false;
    }

    street_diagonal_masks.erase({ cell_x, cell_z });

    const auto clear_back_link = [this](std::int64_t back_x,
                                        std::int64_t back_z,
                                        StreetTile bit) {
        const auto found =
            street_diagonal_masks.find({ back_x, back_z });
        if (found == street_diagonal_masks.end()) {
            return;
        }

        const std::uint8_t remaining = static_cast<std::uint8_t>(
            found->second & ~static_cast<std::uint8_t>(bit));

        if (remaining == 0) {
            street_diagonal_masks.erase(found);
        } else {
            found->second = remaining;
        }
    };

    clear_back_link(cell_x - 1, cell_z - 1, StreetTile::SouthEast);
    clear_back_link(cell_x + 1, cell_z - 1, StreetTile::SouthWest);
    clear_back_link(cell_x + 1, cell_z + 1, StreetTile::NorthWest);
    clear_back_link(cell_x - 1, cell_z + 1, StreetTile::NorthEast);

    return true;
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

    terrain_cell_side = cells;
    terrain_cell_data.assign(count, TerrainCellData{});
    refreshTerrainPollution();
}

std::vector<TerrainCellData>& GameState::terrainCellData()
{
    return terrain_cell_data;
}

const std::vector<TerrainCellData>& GameState::terrainCellData() const
{
    return terrain_cell_data;
}

std::uint64_t GameState::terrainPollutionVersion() const
{
    return terrain_pollution_version;
}

bool GameState::removeBuildingAt(std::int64_t cell_x, std::int64_t cell_z)
{
    for (std::size_t i = 0; i < placedBuildings.size(); ++i) {
        const BuildingPlacement& placement = placedBuildings[i];

        if (cell_x >= placement.cell_x &&
            cell_x < placement.cell_x + placement.width_m &&
            cell_z >= placement.cell_z &&
            cell_z < placement.cell_z + placement.depth_m) {
            const BuildingId removed_id = placement.id;

            for (Agent& agent : agent_list) {
                if (agent.workplace_building_id != removed_id) {
                    continue;
                }

                agent.workplace_building_id = kNoId;
                if (agent.state == AgentState::Work) {
                    enterAgentIdle(agent);
                }
            }

            placedBuildings.erase(placedBuildings.begin() + i);
            refreshTerrainPollution();
            assignAvailableWorkers();
            refreshBuildingActivity();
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

    assignAvailableWorkers();
    refreshBuildingActivity();

    Agent& spawned_agent = agent_list.back();
    if (spawned_agent.workplace_building_id != kNoId) {
        chooseNextActivity(spawned_agent, terrain_cells);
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

        case AgentState::Work:
        {
            if (agent.workplace_building_id == kNoId)
            {
                enterAgentIdle(agent);
                break;
            }

            if (!agent.path.empty())
            {
                if (agent.path_index < agent.path.size())
                {
                    const AgentPathPoint& waypoint =
                        agent.path[agent.path_index];

                    if (cell_in_building_footprint(
                            placedBuildings,
                            static_cast<int>(std::floor(waypoint.cell_x)),
                            static_cast<int>(std::floor(waypoint.cell_z))))
                    {
                        if (!pickWorkplaceTarget(agent, terrain_cells))
                        {
                            enterAgentIdle(agent);
                            break;
                        }
                    }
                }

                if (walkTowardsTarget(agent, dt))
                {
                    agent.path.clear();
                    agent.path_index = 0;
                    agent.state_seconds = 0.0f;

                    std::uniform_real_distribution<float>
                        duration_distribution(
                            kMinWorkGameSeconds, kMaxWorkGameSeconds);
                    agent.duration = duration_distribution(agent_random);
                }
            }
            else if (agent.state_seconds >= agent.duration
                || agentNeedsAttention(agent))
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

void GameState::enterAgentWork(Agent& agent)
{
    std::uniform_real_distribution<float> duration_distribution(
        kMinWorkGameSeconds, kMaxWorkGameSeconds);

    agent.state = AgentState::Work;
    agent.state_seconds = 0.0f;
    agent.duration = duration_distribution(agent_random);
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

    if (agent.workplace_building_id != kNoId)
    {
        if (pickWorkplaceTarget(agent, terrain_cells))
        {
            enterAgentWork(agent);
            return;
        }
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
                this,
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

bool GameState::pickWorkplaceTarget(
    Agent& agent,
    std::uint32_t terrain_cells
)
{
    if (terrain_cells == 0) {
        return false;
    }

    const BuildingPlacement* workplace = nullptr;

    for (const BuildingPlacement& placement : placedBuildings) {
        if (placement.id == agent.workplace_building_id) {
            workplace = &placement;
            break;
        }
    }

    if (workplace == nullptr) {
        return false;
    }

    const std::int64_t first_cell = min_cell_index(terrain_cells);
    const std::int64_t end_cell = end_cell_index(terrain_cells);
    const std::int64_t last_cell = end_cell - 1;

    const int start_x = static_cast<int>(std::clamp(
        static_cast<std::int64_t>(std::floor(agent.cell_x)),
        first_cell,
        last_cell));
    const int start_z = static_cast<int>(std::clamp(
        static_cast<std::int64_t>(std::floor(agent.cell_z)),
        first_cell,
        last_cell));

    std::vector<std::pair<int, int>> candidates;

    for (std::int64_t x = workplace->cell_x;
         x < workplace->cell_x + workplace->width_m;
         ++x) {
        candidates.push_back({
            static_cast<int>(x),
            static_cast<int>(workplace->cell_z - 1)
        });
        candidates.push_back({
            static_cast<int>(x),
            static_cast<int>(workplace->cell_z + workplace->depth_m)
        });
    }

    for (std::int64_t z = workplace->cell_z;
         z < workplace->cell_z + workplace->depth_m;
         ++z) {
        candidates.push_back({
            static_cast<int>(workplace->cell_x - 1),
            static_cast<int>(z)
        });
        candidates.push_back({
            static_cast<int>(workplace->cell_x + workplace->width_m),
            static_cast<int>(z)
        });
    }

    std::sort(
        candidates.begin(),
        candidates.end(),
        [start_x, start_z](const std::pair<int, int>& a,
                           const std::pair<int, int>& b) {
            const int adx = a.first > start_x
                ? a.first - start_x : start_x - a.first;
            const int adz = a.second > start_z
                ? a.second - start_z : start_z - a.second;
            const int bdx = b.first > start_x
                ? b.first - start_x : start_x - b.first;
            const int bdz = b.second > start_z
                ? b.second - start_z : start_z - b.second;
            return adx + adz < bdx + bdz;
        }
    );

    for (const std::pair<int, int>& candidate : candidates) {
        const int candidate_x = candidate.first;
        const int candidate_z = candidate.second;

        if (candidate_x < first_cell || candidate_z < first_cell
            || candidate_x >= end_cell || candidate_z >= end_cell) {
            continue;
        }

        if (cell_in_building_footprint(
                placedBuildings, candidate_x, candidate_z)) {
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
                this,
                path)) {
            continue;
        }

        agent.target_cell_x = static_cast<float>(candidate_x) + 0.5f;
        agent.target_cell_z = static_cast<float>(candidate_z) + 0.5f;

        agent.path.clear();
        for (std::size_t i = 1; i < path.size(); ++i) {
            agent.path.push_back(AgentPathPoint{
                static_cast<float>(path[i].x) + 0.5f,
                static_cast<float>(path[i].z) + 0.5f
            });
        }

        if (agent.path.empty()) {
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
