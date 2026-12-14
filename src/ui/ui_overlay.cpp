#include "ui/ui_overlay.h"

#include <cstdint>

#include <imgui.h>

#include "game/building_definitions.h"
#include "game/game_state.h"

void draw_hover_label(
    const HoverCell& cell,
    const GameState& game_state,
    const BuildingDefinitions& definitions,
    const Agent* hovered_agent
)
{
    const BuildingDefinition* hovered_building = nullptr;

    for (const BuildingPlacement& placement : game_state.buildingPlacements())
    {
        const BuildingDefinition* definition =
            definitions.find(placement.name);

        if (!definition) {
            continue;
        }

        const std::int64_t building_x =
            static_cast<std::int64_t>(placement.cell_x);
        const std::int64_t building_z =
            static_cast<std::int64_t>(placement.cell_z);

        if (cell.x >= building_x &&
            cell.x < building_x + definition->width_m &&
            cell.z >= building_z &&
            cell.z < building_z + definition->depth_m)
        {
            hovered_building = definition;
            break;
        }
    }

    ImGui::SetNextWindowPos(
        ImVec2(12.0f, ImGui::GetIO().DisplaySize.y - 12.0f),
        ImGuiCond_Always,
        ImVec2(0.0f, 1.0f)
    );
    ImGui::SetNextWindowBgAlpha(0.75f);

    ImGui::Begin(
        "##HoverLabel",
        nullptr,
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoNav |
        ImGuiWindowFlags_NoInputs
    );

    if (hovered_agent) {
        ImGui::TextUnformatted(agent_kind_name(hovered_agent->kind));
    } else if (hovered_building) {
        ImGui::TextUnformatted(hovered_building->display_name.c_str());
    } else {
        ImGui::Text(
            "terrain(%lld, %lld)",
            static_cast<long long>(cell.x),
            static_cast<long long>(cell.z)
        );
    }

    ImGui::End();
}
