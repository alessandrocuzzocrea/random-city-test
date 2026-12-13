#include "game/game_state.h"

#include <sstream>

#include "events/event_bus.h"
#include "events/events.h"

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
