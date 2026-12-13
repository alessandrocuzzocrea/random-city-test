#pragma once

struct BuildingDefinition;
class BuildingDefinitions;

class BuildingPalette
{
public:
    void draw(const BuildingDefinitions& definitions);

    bool isPlacing() const;
    const BuildingDefinition* selected() const;
    void clearSelection();

private:
    bool catalogue_open = false;
    const BuildingDefinition* selected_definition = nullptr;
};
