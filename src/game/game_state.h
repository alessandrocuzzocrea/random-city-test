#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

class EventBus;

struct BuildingPlacement
{
    std::string name;
    std::uint32_t cell_x = 0;
    std::uint32_t cell_z = 0;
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

private:
    std::map<std::string, std::int64_t> resources;

    std::vector<BuildingPlacement> placedBuildings;
};
