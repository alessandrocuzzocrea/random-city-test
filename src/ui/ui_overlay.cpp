#include "ui/ui_overlay.h"

#include <optional>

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
    const std::optional<std::size_t> hovered_index = find_building_at(
        game_state.buildingPlacements(), definitions, cell);

    const BuildingDefinition* hovered_building = nullptr;

    if (hovered_index.has_value()) {
        hovered_building = definitions.find(
            game_state.buildingPlacements()[*hovered_index].name);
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
