#include "building_palette.h"

#include <imgui.h>

#include <string>

#include "automation/ui_registry.h"
#include "automation/ui_registry_imgui.h"
#include "game/building_definitions.h"
#include "game/game_state.h"

PaletteAction draw_build_menu(
    const BuildingDefinitions& definitions,
    const GameState& game_state,
    const BuildingDefinition* placing,
    bool street_placing,
    bool bulldozing,
    UiAutomationRegistry& ui_registry
)
{
    PaletteAction action;

    const bool build_open = ImGui::BeginMenu("Build");
    record_menu_item(ui_registry, "Build", false, true);

    if (!build_open) {
        return action;
    }

    const bool buildings_open = ImGui::BeginMenu("Buildings");
    record_menu_item(ui_registry, "Buildings", false, true);

    if (buildings_open) {
        if (definitions.definitions().empty()) {
            ImGui::MenuItem(
                "No buildings available",
                nullptr,
                false,
                false
            );
            record_menu_item(
                ui_registry,
                "No buildings available",
                false,
                false
            );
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

            const bool clicked = ImGui::MenuItem(
                label.c_str(),
                nullptr,
                is_selected,
                affordable
            );
            record_menu_item(
                ui_registry,
                label.c_str(),
                is_selected,
                affordable
            );

            if (clicked) {
                action.select = &definition;
            }
        }

        ImGui::EndMenu();
    }

    const bool street_clicked = ImGui::MenuItem(
        "Street tool",
        nullptr,
        street_placing
    );
    record_menu_item(ui_registry, "Street tool", street_placing, true);

    if (street_clicked) {
        action.street = true;
    }

    const bool bulldoze_clicked = ImGui::MenuItem(
        "Bulldozer",
        nullptr,
        bulldozing
    );
    record_menu_item(ui_registry, "Bulldozer", bulldozing, true);

    if (bulldoze_clicked) {
        action.bulldoze = true;
    }

    if (street_placing || bulldozing || placing != nullptr) {
        ImGui::Separator();

        const bool cancel_clicked = ImGui::MenuItem("Cancel");
        record_menu_item(ui_registry, "Cancel", false, true);

        if (cancel_clicked) {
            action.cancel = true;
        }
    }

    ImGui::EndMenu();

    return action;
}
