#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <sol/sol.hpp>

class EventBus;

bool is_flow_resource(const std::string& name);

struct BuildingFloorDefinition
{
    int level = 0;
    std::string type = "Empty";
    std::vector<std::string> allowed_types;
};

struct BuildingDefinition
{
    std::string name;
    std::string display_name;
    std::string model_path;
    int width_m = 0;
    int depth_m = 0;
    int construction_cost = 0;
    int total_no_occupancy = 0;
    int required_employees = 0;
    int empty_upkeep = 0;
    std::map<std::string, double> inputs;
    std::map<std::string, double> outputs;
    double noise_pollution = 0.0;
    double air_pollution = 0.0;
    double happiness = 0.0;
    double health = 0.0;
    double education = 0.0;
    double entertainment = 0.0;
    double safety = 0.0;
    double attractiveness = 0.0;
    double fire_risk = 0.0;
    double maintenance_level = 0.0;
    std::vector<BuildingFloorDefinition> floors;
};

std::vector<std::filesystem::path> collectMods(
    const std::filesystem::path& data_root
);

std::optional<std::vector<std::filesystem::path>> resolveModOrder(
    sol::state& lua,
    EventBus& event_bus,
    const std::filesystem::path& data_root
);

class BuildingDefinitions
{
public:
    bool load(
        sol::state& lua,
        EventBus& event_bus,
        const std::filesystem::path& data_root
    );

    bool load(
        sol::state& lua,
        EventBus& event_bus,
        const std::vector<std::filesystem::path>& mods
    );

    const BuildingDefinition* find(const std::string& name) const;
    const std::vector<BuildingDefinition>& definitions() const;

private:
    std::vector<BuildingDefinition> defs;
    std::unordered_map<std::string, std::size_t> by_name;
};
