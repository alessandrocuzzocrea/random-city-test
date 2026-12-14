#pragma once

struct BuildingDefinition;
class BuildingDefinitions;

struct PaletteAction {
    const BuildingDefinition* select = nullptr;
    bool cancel = false;
    bool street = false;
    bool bulldoze = false;
};

class BuildingPalette
{
public:
    PaletteAction draw(
        const BuildingDefinitions& definitions,
        const BuildingDefinition* placing,
        bool street_placing,
        bool bulldozing
    );

private:
    bool catalogue_open = false;
};
