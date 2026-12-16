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
        if (!placements[i].active) {
            continue;
        }

        const BuildingDefinition* definition =
            definitions.find(placements[i].name);

        if (definition == nullptr) {
            continue;
        }

        const auto production = definition->outputs.find("electricity");

        if (production != definition->outputs.end()) {
            summary.production += production->second;
        }

        const auto consumption = definition->inputs.find("electricity");

        if (consumption != definition->inputs.end()) {
            summary.consumption += consumption->second;
        }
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
