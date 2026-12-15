#pragma once

#include <vector>

struct BuildingPlacement;
class BuildingDefinitions;

struct PowerGridSummary
{
    double production = 0.0;
    double consumption = 0.0;
    double satisfaction = 1.0; // 0..1; 1 when consumption is 0
    bool powered = true;       // production >= consumption
};

PowerGridSummary calculate_power_grid(
    const std::vector<BuildingPlacement>& placements,
    const BuildingDefinitions& definitions
);
