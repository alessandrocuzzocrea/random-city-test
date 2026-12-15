#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <sol/sol.hpp>

class EventBus;

struct BuildingDefinition
{
    std::string name;
    std::string display_name;
    std::string model_path;
    int width_m = 0;
    int depth_m = 0;
    int construction_cost = 0;
    int total_no_occupancy = 0;
    int empty_upkeep = 0;
    double electricity_production = 0.0;
    double electricity_consumption = 0.0;
    double water_consumption = 0.0;
    double sewage_production = 0.0;
    double garbage_production = 0.0;
    double heating_consumption = 0.0;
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
