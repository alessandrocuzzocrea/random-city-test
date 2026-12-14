#include "building_palette.h"

#include <imgui.h>

#include "game/building_definitions.h"

PaletteAction BuildingPalette::draw(
    const BuildingDefinitions& definitions,
    const BuildingDefinition* placing,
    bool street_placing,
    bool bulldozing
)
{
    PaletteAction action;

    ImGui::Begin("Build Menu");

    if (ImGui::Button("Buildings")) {
        catalogue_open = !catalogue_open;
    }

    if (ImGui::Selectable("Street tool", street_placing)) {
        action.street = true;
    }

    if (ImGui::Selectable("Bulldozer", bulldozing)) {
        action.bulldoze = true;
    }

    if (catalogue_open) {
        ImGui::Separator();

        if (definitions.definitions().empty()) {
            ImGui::TextUnformatted("No buildings available");
        }

        for (const BuildingDefinition& definition : definitions.definitions()) {
            const bool is_selected = placing == &definition;

            if (ImGui::Selectable(definition.display_name.c_str(), is_selected)) {
                action.select = &definition;
                catalogue_open = false;
            }
        }
    }

    if (street_placing) {
        ImGui::Separator();
        ImGui::TextUnformatted("Street tool: click or drag the ground. Esc to cancel.");

        if (ImGui::Button("Cancel")) {
            action.cancel = true;
        }
    }

    if (bulldozing) {
        ImGui::Separator();
        ImGui::TextUnformatted("Bulldozer: click or drag to demolish. Esc to cancel.");

        if (ImGui::Button("Cancel")) {
            action.cancel = true;
        }
    }

    if (placing != nullptr) {
        ImGui::Separator();
        ImGui::Text("Placing: %s", placing->display_name.c_str());
        ImGui::TextUnformatted("Click the ground to place. Esc to cancel.");

        if (ImGui::Button("Cancel")) {
            action.cancel = true;
        }
    }

    ImGui::End();

    return action;
}
