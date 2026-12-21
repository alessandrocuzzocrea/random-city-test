#pragma once

struct BuildingDefinition;
class BuildingDefinitions;
class GameState;
class UiAutomationRegistry;

struct PaletteAction {
    const BuildingDefinition* select = nullptr;
    bool cancel = false;
    bool street = false;
    bool bulldoze = false;
};

PaletteAction draw_build_menu(
    const BuildingDefinitions& definitions,
    const GameState& game_state,
    const BuildingDefinition* placing,
    bool street_placing,
    bool bulldozing,
    UiAutomationRegistry& ui_registry
);
