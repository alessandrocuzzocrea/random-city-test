#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "game/power_grid.h"

class EventBus;
struct BuildingDefinition;
class BuildingDefinitions;

enum class StreetTile : std::uint8_t {
    Isolated = 0,
    North = 1,
    East = 2,
    South = 4,
    West = 8,
    NorthEast = 16,
    SouthEast = 32,
    SouthWest = 64,
    NorthWest = 128,
    Vertical = 5,
    Horizontal = 10,
    CornerNorthEast = 3,
    CornerSouthEast = 6,
    CornerSouthWest = 12,
    CornerNorthWest = 9,
    DiagonalNESW = 80,
    DiagonalNWSE = 160,
    Cross = 15
};

// Called only for an occupied cell. North = z-1, south = z+1.
// Diagonal bits are ordered north-east, south-east, south-west, north-west.
StreetTile choose_street_tile(
    bool north,
    bool east,
    bool south,
    bool west,
    bool north_east,
    bool south_east,
    bool south_west,
    bool north_west
);
using AgentId = std::uint64_t;
using GroupId = std::uint64_t;
using BuildingId = std::uint64_t;
constexpr std::uint64_t kNoId = 0;
inline constexpr const char* kCurrencyResource = "base:currency";

struct BuildingPlacement
{
    BuildingId id = kNoId;
    std::string name;
    std::int64_t cell_x = 0;
    std::int64_t cell_z = 0;
    int width_m = 0;
    int depth_m = 0;
    int current_occupancy = 0;
    int current_employees = 0;
    bool active = true;
};

enum class AgentKind
{
    Person
};

const char* agent_kind_name(AgentKind kind);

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
    Convenience
};

// One per AgentNeed entry above.
const std::size_t kAgentNeedCount = 10;

const char* agent_need_name(AgentNeed need);

NeedPriority agent_need_priority(AgentNeed need);

float agent_need_threshold(NeedPriority priority);

enum class AgentAttribute
{
    Strength,
    Dexterity,
    Constitution,
    Intelligence,
    Wisdom,
    Charisma
};

// One per AgentAttribute entry above.
const std::size_t kAgentAttributeCount = 6;

const char* agent_attribute_name(AgentAttribute attribute);

enum class AgentState
{
    Idle,
    Wander,
    Train,
    SeekNeed,
    Work
};

const char* agent_state_name(AgentState state);

struct Group
{
    GroupId id = kNoId;
    std::vector<AgentId> members;
    BuildingId home_building_id = kNoId;
};

enum class HousingStatus
{
    Housed,
    Homeless
};

HousingStatus group_housing_status(const Group& group);

struct AgentPathPoint
{
    float cell_x = 0.0f;
    float cell_z = 0.0f;
};

struct Agent
{
    AgentId id = kNoId;
    GroupId group_id = kNoId;
    BuildingId workplace_building_id = kNoId;
    AgentKind kind = AgentKind::Person;
    float cell_x = 0.0f;         // continuous centered cell coordinate
    float cell_z = 0.0f;
    float target_cell_x = 0.0f;  // where it is walking to
    float target_cell_z = 0.0f;
    std::vector<AgentPathPoint> path;  // waypoints in cell coords; last is the target
    std::size_t path_index = 0;
    AgentState state = AgentState::Idle;
    float state_seconds = 0.0f;  // time spent in `state`, in game seconds
    float duration = 0.0f;       // how long the current Idle or Train lasts
    float needs[kAgentNeedCount] = {};           // 0 satisfied ... 100
    float attributes[kAgentAttributeCount] = {}; // 0 untrained ... 1
    std::size_t training_attribute = 0;          // index grown while training
};

std::string agent_display_name(const Agent& agent, std::size_t index);

constexpr float kMaxTerrainPollution = 10.0f;
constexpr float kPollutionInfluenceRadius = 10.0f;

struct TerrainCellData
{
    float pollution = 0.0f;
    float noise = 0.0f;
    float radiation = 0.0f;
    float beauty = 0.0f;
    float crime = 0.0f;
    float traffic = 0.0f;
};

struct MonthlyMoneySource
{
    std::string name;
    std::int64_t amount = 0;
};

struct FlowResourceSummary
{
    double production = 0.0;
    double consumption = 0.0;
    double balance = 0.0;
    double used_percent = 0.0;
};

class GameState {
public:
    void setBuildingDefinitions(const BuildingDefinitions& new_definitions);

    bool createResource(
        const std::string& name,
        std::int64_t amount,
        bool flow = false
    );

    bool hasResource(const std::string& name) const;

    bool isFlowResource(const std::string& name) const;

    double flowResourceAmount(const std::string& name) const;

    FlowResourceSummary flowResourceSummary(const std::string& name) const;

    std::int64_t resourceAmount(const std::string& name) const;

    const std::map<std::string, std::int64_t>& resources() const;

    void updateEconomy(std::int64_t total_game_minutes);

    std::int64_t lastMonthRevenue() const;

    const std::vector<MonthlyMoneySource>& lastMonthRevenueSources() const;

    const std::vector<MonthlyMoneySource>& lastMonthLossSources() const;

    void addPeopleForHousingAndJobs(
        std::uint32_t terrain_cells,
        EventBus& event_bus
    );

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

    const PowerGridSummary& powerGrid() const;

    bool canPlaceStreet(
        std::int64_t cell_x,
        std::int64_t cell_z,
        std::uint32_t terrain_cells
    ) const;
    bool placeStreet(
        std::int64_t cell_x,
        std::int64_t cell_z,
        std::uint32_t terrain_cells
    );
    bool placeStreetSegment(
        std::int64_t from_x,
        std::int64_t from_z,
        std::int64_t to_x,
        std::int64_t to_z,
        std::uint32_t terrain_cells
    );
    bool hasStreet(std::int64_t cell_x, std::int64_t cell_z) const;
    bool hasStreetDiagonalConnection(
        std::int64_t from_x,
        std::int64_t from_z,
        std::int64_t to_x,
        std::int64_t to_z
    ) const;
    StreetTile streetTileAt(
        std::int64_t cell_x,
        std::int64_t cell_z
    ) const;
    bool removeStreet(std::int64_t cell_x, std::int64_t cell_z);
    const std::set<std::pair<std::int64_t, std::int64_t>>& streetCells() const;

    void initializeTerrainCells(std::uint32_t cells);

    std::vector<TerrainCellData>& terrainCellData();
    const std::vector<TerrainCellData>& terrainCellData() const;

    std::uint64_t terrainPollutionVersion() const;

    bool removeBuildingAt(std::int64_t cell_x, std::int64_t cell_z);

    GroupId createGroup(BuildingId home_building_id = kNoId);

    bool spawnAgent(
        AgentKind kind,
        double cell_x,
        double cell_z,
        std::uint32_t terrain_cells,
        EventBus& event_bus
    );

    bool spawnAgentInGroup(
        AgentKind kind,
        double cell_x,
        double cell_z,
        std::uint32_t terrain_cells,
        GroupId group_id,
        EventBus& event_bus
    );

    const std::vector<Agent>& agents() const;

    const std::vector<Group>& groups() const;

    void updateAgents(double game_seconds_delta, std::uint32_t terrain_cells);

private:
    std::map<std::string, std::int64_t> resource_amounts;
    std::set<std::string> flow_resources;
    std::int64_t charged_upkeep_months = 0;
    std::int64_t last_month_revenue = 0;
    std::vector<MonthlyMoneySource> last_month_revenue_sources;
    std::vector<MonthlyMoneySource> last_month_loss_sources;

    std::vector<BuildingPlacement> placedBuildings;

    const BuildingDefinitions* definitions = nullptr;
    PowerGridSummary power_grid;

    std::set<std::pair<std::int64_t, std::int64_t>> street_cells;
    std::map<
        std::pair<std::int64_t, std::int64_t>,
        std::uint8_t
    > street_diagonal_masks;

    std::vector<TerrainCellData> terrain_cell_data;
    std::uint32_t terrain_cell_side = 0;
    std::uint64_t terrain_pollution_version = 0;

    std::vector<Agent> agent_list;
    std::vector<Group> group_list;
    AgentId next_agent_id = 1;
    GroupId next_group_id = 1;
    BuildingId next_building_id = 1;
    std::mt19937 agent_random{ 2024u };

    void refreshPowerGrid();
    void refreshFlowResources();
    void refreshTerrainPollution();
    void refreshBuildingActivity();
    bool canRunBuilding(const BuildingDefinition& definition) const;
    void assignAvailableWorkers();
    void assignHomelessToHousing();
    void runBuildingRecipes();
    bool pickAgentTarget(Agent& agent, std::uint32_t terrain_cells);
    bool pickWorkplaceTarget(Agent& agent, std::uint32_t terrain_cells);
    void enterAgentWork(Agent& agent);
    bool spawnAgentWithGroup(
        AgentKind kind,
        double cell_x,
        double cell_z,
        std::uint32_t terrain_cells,
        GroupId group_id,
        EventBus& event_bus
    );
    void enterAgentIdle(Agent& agent);
    void chooseNextActivity(Agent& agent, std::uint32_t terrain_cells);
    void enterAgentTraining(Agent& agent);
};
