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
