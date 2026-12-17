#include "ui/ui_overlay.h"

#include <optional>
#include <string>

#include <imgui.h>

#include "game/building_definitions.h"
#include "game/game_state.h"
#include "game/grid.h"

namespace {

constexpr float kBuildingStatusHeight = 5.0f;
constexpr float kAgentLabelHeight = 2.2f;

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

void draw_world_label(
    ImDrawList* draw_list,
    const ImVec2& anchor,
    const std::string& text,
    ImU32 color
)
{
    const char* text_ptr = text.c_str();
    const ImVec2 size = ImGui::CalcTextSize(text_ptr);
    const ImVec2 position(anchor.x - size.x * 0.5f, anchor.y - size.y);

    draw_list->AddText(
        ImVec2(position.x + 1.5f, position.y + 1.5f),
        IM_COL32(0, 0, 0, 220),
        text_ptr
    );
    draw_list->AddText(position, color, text_ptr);
}

std::string resource_display_name(const std::string& key)
{
    const std::size_t separator = key.find(':');
    return separator == std::string::npos
        ? key
        : key.substr(separator + 1);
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
    const float status_offset = ImGui::GetFontSize() + 2.0f;
    const PowerGridSummary& power_grid = game_state.powerGrid();

    for (const BuildingPlacement& placement :
         game_state.buildingPlacements()) {
        const BuildingDefinition* definition =
            definitions.find(placement.name);

        if (definition == nullptr) {
            continue;
        }

        std::string status;
        ImU32 color = IM_COL32(255, 255, 255, 255);

        const bool staffed =
            placement.current_employees >= definition->required_employees;

        if (definition->required_employees > 0 && !staffed) {
            status = "Not enough employees";
            color = IM_COL32(255, 120, 110, 255);
        }

        if (status.empty()) {
            const auto electricity =
                definition->inputs.find("electricity");

            if (electricity != definition->inputs.end()
                && electricity->second > 0.0) {
                if (power_grid.satisfaction <= 0.0) {
                    status = "No electricity";
                    color = IM_COL32(255, 120, 110, 255);
                } else if (power_grid.satisfaction < 1.0) {
                    status = "Not enough electricity";
                    color = IM_COL32(255, 205, 90, 255);
                }
            }
        }

        if (status.empty()) {
            for (const auto& entry : definition->inputs) {
                if (is_flow_resource(entry.first)) {
                    continue;
                }

                const std::int64_t required =
                    static_cast<std::int64_t>(entry.second);
                const std::int64_t have =
                    game_state.resourceAmount(entry.first);

                if (have >= required) {
                    continue;
                }

                if (have <= 0) {
                    status = "No " + resource_display_name(entry.first);
                } else {
                    status =
                        "Not enough " + resource_display_name(entry.first);
                }

                color = IM_COL32(255, 205, 90, 255);
                break;
            }
        }

        if (status.empty() && placement.active) {
            const auto electricity =
                definition->outputs.find("electricity");

            if (electricity != definition->outputs.end()
                && electricity->second > 0.0) {
                status = "Producing electricity";
                color = IM_COL32(255, 220, 110, 255);
            }
        }

        if (status.empty() && !placement.active) {
            status = "Inactive";
            color = IM_COL32(255, 120, 110, 255);
        }

        if (status.empty()) {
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

        draw_world_label(
            draw_list,
            ImVec2(screen.x, screen.y + status_offset),
            status,
            color
        );
    }
}

void draw_name_labels(
    const glm::mat4& view_projection,
    const GameState& game_state,
    const BuildingDefinitions& definitions,
    std::uint32_t terrain_cells
)
{
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();

    for (const BuildingPlacement& placement :
         game_state.buildingPlacements()) {
        const BuildingDefinition* definition =
            definitions.find(placement.name);

        if (definition == nullptr || definition->display_name.empty()) {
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

        draw_world_label(
            draw_list,
            screen,
            definition->display_name,
            IM_COL32(255, 255, 255, 255)
        );
    }

    const std::vector<Agent>& agents = game_state.agents();

    for (std::size_t i = 0; i < agents.size(); ++i) {
        const Agent& agent = agents[i];

        glm::vec3 world = cell_position_to_world(
            agent.cell_x, agent.cell_z, terrain_cells);
        world.y = kAgentLabelHeight;

        ImVec2 screen(0.0f, 0.0f);

        if (!project_to_screen(view_projection, world, screen)) {
            continue;
        }

        draw_world_label(
            draw_list,
            screen,
            agent_display_name(agent, i),
            IM_COL32(235, 240, 245, 255)
        );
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
