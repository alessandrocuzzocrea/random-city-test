#include "game/power_grid.h"

#include <algorithm>

#include "game/building_definitions.h"
#include "game/game_state.h"

PowerGridSummary calculate_power_grid(
    const std::vector<BuildingPlacement>& placements,
    const BuildingDefinitions& definitions
)
{
    PowerGridSummary summary;

    for (std::size_t i = 0; i < placements.size(); ++i) {
        const BuildingDefinition* definition =
            definitions.find(placements[i].name);

        if (definition == nullptr) {
            continue;
        }

        summary.production += definition->electricity_production;
        summary.consumption += definition->electricity_consumption;
    }

    if (summary.consumption <= 0.0) {
        summary.satisfaction = 1.0;
    } else {
        summary.satisfaction =
            std::clamp(summary.production / summary.consumption, 0.0, 1.0);
    }

    summary.powered = summary.production >= summary.consumption;

    return summary;
}
