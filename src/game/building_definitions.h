#pragma once

#include <filesystem>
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
};

class BuildingDefinitions
{
public:
    bool load(
        sol::state& lua,
        EventBus& event_bus,
        const std::filesystem::path& models_root
    );

    const BuildingDefinition* find(const std::string& name) const;
    const std::vector<BuildingDefinition>& definitions() const;

private:
    std::vector<BuildingDefinition> defs;
    std::unordered_map<std::string, std::size_t> by_name;
};
