#include "ui/ui_overlay.h"

#include <optional>

#include <imgui.h>

#include "game/building_definitions.h"
#include "game/game_state.h"
#include "game/grid.h"

namespace {

constexpr float kBuildingStatusHeight = 5.0f;

bool project_to_screen(
    const glm::mat4& view_projection,
    const glm::vec3& world,
    ImVec2& screen
)
{
    const glm::vec4 clip =
        view_projection * glm::vec4(world, 1.0f);

    if (clip.w <= 0.0f) {
        return false;
    }

    const glm::vec3 ndc = glm::vec3(clip) / clip.w;

    if (ndc.z < 0.0f || ndc.z > 1.0f) {
        return false;
    }

    if (ndc.x < -1.0f || ndc.x > 1.0f ||
        ndc.y < -1.0f || ndc.y > 1.0f) {
        return false;
    }

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    screen.x = (ndc.x * 0.5f + 0.5f) * display.x;
    screen.y = (1.0f - (ndc.y * 0.5f + 0.5f)) * display.y;
    return true;
}

void draw_axis_label(
    ImDrawList* draw_list,
    const ImVec2& position,
    const char* text,
    ImU32 color
)
{
    const ImVec2 glyph(position.x + 6.0f, position.y - 6.0f);
    draw_list->AddText(
        ImVec2(glyph.x + 2.0f, glyph.y + 2.0f),
        IM_COL32(0, 0, 0, 255),
        text
    );
    draw_list->AddText(glyph, color, text);
}

void draw_badge_background(
    ImDrawList* draw_list,
    const ImVec2& center,
    float radius
)
{
    draw_list->AddCircleFilled(
        center, radius, IM_COL32(18, 24, 32, 220));
    draw_list->AddCircle(
        center,
        radius,
        IM_COL32(255, 255, 255, 90),
        0,
        radius * 0.12f
    );
}

void draw_energy_badge(
    ImDrawList* draw_list,
    const ImVec2& center,
    float radius
)
{
    draw_badge_background(draw_list, center, radius);

    const ImVec2 bolt[6] = {
        { center.x + radius * 0.08f, center.y - radius * 0.72f },
        { center.x - radius * 0.46f, center.y + radius * 0.06f },
        { center.x - radius * 0.06f, center.y + radius * 0.06f },
        { center.x - radius * 0.12f, center.y + radius * 0.72f },
        { center.x + radius * 0.46f, center.y - radius * 0.10f },
        { center.x + radius * 0.06f, center.y - radius * 0.10f },
    };

    draw_list->AddConcavePolyFilled(
        bolt, 6, IM_COL32(255, 205, 60, 255));
}

void draw_blocked_badge(
    ImDrawList* draw_list,
    const ImVec2& center,
    float radius
)
{
    draw_badge_background(draw_list, center, radius);

    const ImU32 red = IM_COL32(235, 78, 66, 255);
    const float ring = radius * 0.58f;
    const float slash = radius * 0.42f;

    draw_list->AddCircle(center, ring, red, 0, radius * 0.18f);
    draw_list->AddLine(
        ImVec2(center.x - slash, center.y - slash),
        ImVec2(center.x + slash, center.y + slash),
        red,
        radius * 0.18f
    );
}

} // namespace

void draw_axis_labels(
    const glm::mat4& view_projection,
    const glm::vec3& x_position,
    const glm::vec3& y_position,
    const glm::vec3& z_position
)
{
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();

    ImVec2 screen(0.0f, 0.0f);

    if (project_to_screen(view_projection, x_position, screen)) {
        draw_axis_label(
            draw_list, screen, "X", IM_COL32(242, 51, 51, 255));
    }

    if (project_to_screen(view_projection, y_position, screen)) {
        draw_axis_label(
            draw_list, screen, "Y", IM_COL32(51, 230, 77, 255));
    }

    if (project_to_screen(view_projection, z_position, screen)) {
        draw_axis_label(
            draw_list, screen, "Z", IM_COL32(64, 115, 255, 255));
    }
}

void draw_building_status_labels(
    const glm::mat4& view_projection,
    const GameState& game_state,
    const BuildingDefinitions& definitions,
    std::uint32_t terrain_cells
)
{
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    const float radius = ImGui::GetFontSize() * 0.6f;

    for (const BuildingPlacement& placement :
         game_state.buildingPlacements()) {
        const BuildingDefinition* definition =
            definitions.find(placement.name);

        if (definition == nullptr) {
            continue;
        }

        bool produces_electricity = false;
        const auto electricity =
            definition->outputs.find("electricity");

        if (electricity != definition->outputs.end()
            && electricity->second > 0.0) {
            produces_electricity = true;
        }

        if (placement.active && !produces_electricity) {
            continue;
        }

        const float center_x =
            static_cast<float>(placement.cell_x)
            + static_cast<float>(placement.width_m) * 0.5f;
        const float center_z =
            static_cast<float>(placement.cell_z)
            + static_cast<float>(placement.depth_m) * 0.5f;

        glm::vec3 world = cell_position_to_world(
            center_x, center_z, terrain_cells);
        world.y = kBuildingStatusHeight;

        ImVec2 screen(0.0f, 0.0f);

        if (!project_to_screen(view_projection, world, screen)) {
            continue;
        }

        if (placement.active) {
            draw_energy_badge(draw_list, screen, radius);
        } else {
            draw_blocked_badge(draw_list, screen, radius);
        }
    }
}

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
        std::size_t agent_index = 0;
        bool found_agent = false;

        for (std::size_t i = 0; i < game_state.agents().size(); ++i) {
            if (&game_state.agents()[i] == hovered_agent) {
                agent_index = i;
                found_agent = true;
                break;
            }
        }

        const std::string label = found_agent
            ? agent_display_name(*hovered_agent, agent_index)
            : agent_kind_name(hovered_agent->kind);
        ImGui::TextUnformatted(label.c_str());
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
