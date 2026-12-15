#pragma once

struct BuildingDefinition;
class BuildingDefinitions;

struct PaletteAction {
    const BuildingDefinition* select = nullptr;
    bool cancel = false;
    bool street = false;
    bool bulldoze = false;
};

PaletteAction draw_build_menu(
    const BuildingDefinitions& definitions,
    const BuildingDefinition* placing,
    bool street_placing,
    bool bulldozing
);
