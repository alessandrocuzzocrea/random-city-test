#include "building_palette.h"

#include <imgui.h>

#include <string>

#include "game/building_definitions.h"
#include "game/game_state.h"

PaletteAction draw_build_menu(
    const BuildingDefinitions& definitions,
    const GameState& game_state,
    const BuildingDefinition* placing,
    bool street_placing,
    bool bulldozing
)
{
    PaletteAction action;

    if (!ImGui::BeginMenu("Build")) {
        return action;
    }

    if (ImGui::BeginMenu("Buildings")) {
        if (definitions.definitions().empty()) {
            ImGui::MenuItem("No buildings available", nullptr, false, false);
        }

        for (const BuildingDefinition& definition : definitions.definitions()) {
            const bool is_selected = placing == &definition;
            const std::string label =
                definition.display_name + " ("
                + std::to_string(definition.construction_cost) + ")";
            const bool affordable =
                !game_state.hasResource(kCurrencyResource)
                || game_state.resourceAmount(kCurrencyResource)
                    >= definition.construction_cost;

            if (ImGui::MenuItem(
                    label.c_str(),
                    nullptr,
                    is_selected,
                    affordable)) {
                action.select = &definition;
            }
        }

        ImGui::EndMenu();
    }

    if (ImGui::MenuItem("Street tool", nullptr, street_placing)) {
        action.street = true;
    }

    if (ImGui::MenuItem("Bulldozer", nullptr, bulldozing)) {
        action.bulldoze = true;
    }

    if (street_placing || bulldozing || placing != nullptr) {
        ImGui::Separator();

        if (ImGui::MenuItem("Cancel")) {
            action.cancel = true;
        }
    }

    ImGui::EndMenu();

    return action;
}
