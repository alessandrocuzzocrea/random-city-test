#include "building_palette.h"

#include <imgui.h>

#include "game/building_definitions.h"

void BuildingPalette::draw(const BuildingDefinitions& definitions)
{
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
            bool is_selected = selected_definition == &definition;

            if (ImGui::Selectable(definition.display_name.c_str(), is_selected)) {
                selected_definition = &definition;
                catalogue_open = false;
            }
        }
    }

    if (isPlacing()) {
        ImGui::Separator();
        ImGui::Text("Placing: %s", selected_definition->display_name.c_str());
        ImGui::TextUnformatted("Click the ground to place. Esc to cancel.");

        if (ImGui::Button("Cancel")) {
            clearSelection();
        }
    }

    ImGui::End();
}

bool BuildingPalette::isPlacing() const
{
    return selected_definition != nullptr;
}

const BuildingDefinition* BuildingPalette::selected() const
{
    return selected_definition;
}

void BuildingPalette::clearSelection()
{
    selected_definition = nullptr;
}
