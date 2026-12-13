#include "building_palette.h"

#include <imgui.h>

#include "game/building_definitions.h"

PaletteAction BuildingPalette::draw(
    const BuildingDefinitions& definitions,
    const BuildingDefinition* placing
)
{
    PaletteAction action;

    ImGui::Begin("Build Menu");

    if (ImGui::Button("Buildings")) {
        catalogue_open = !catalogue_open;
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
