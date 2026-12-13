#pragma once

struct BuildingDefinition;
class BuildingDefinitions;

struct PaletteAction {
    const BuildingDefinition* select = nullptr;
    bool cancel = false;
};

class BuildingPalette
{
public:
    PaletteAction draw(
        const BuildingDefinitions& definitions,
        const BuildingDefinition* placing
    );

private:
    bool catalogue_open = false;
};
