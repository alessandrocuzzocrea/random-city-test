#include "ui/inspector.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include <imgui.h>

#include "engine_state.h"
#include "game/building_definitions.h"
#include "game/game_state.h"

namespace
{
const ImVec4 kLabelColor(0.62f, 0.68f, 0.76f, 1.0f);
const ImVec4 kAlertColor(0.93f, 0.35f, 0.30f, 1.0f);
const ImVec4 kAgentAccent(0.16f, 0.62f, 0.96f, 1.0f);
const ImVec4 kBuildingAccent(0.64f, 0.44f, 0.94f, 1.0f);
const ImVec4 kTerrainAccent(0.25f, 0.75f, 0.50f, 1.0f);
const ImVec4 kNoneAccent(0.45f, 0.50f, 0.58f, 1.0f);

std::string capitalized(const char* text)
{
    std::string result = text != nullptr ? text : "";

    if (!result.empty() && result[0] >= 'a' && result[0] <= 'z') {
        result[0] = static_cast<char>(result[0] - 'a' + 'A');
    }

    return result;
}

void draw_key_value(const char* label, const char* value)
{
    ImGui::TextColored(kLabelColor, "%s", label);
    ImGui::SameLine(ImGui::GetFontSize() * 10.0f);
    ImGui::TextUnformatted(value);
}

bool draw_link_row(const std::string& label)
{
    ImGui::PushStyleColor(ImGuiCol_Text, kAgentAccent);
    const bool clicked = ImGui::Selectable(label.c_str(), false);
    ImGui::PopStyleColor();
    return clicked;
}

void draw_section(const char* title, const ImVec4& accent)
{
    ImGui::Spacing();
    ImGui::TextColored(accent, "%s", title);
    ImGui::Separator();
}

void draw_recipe_section(
    const char* title,
    const std::map<std::string, double>& entries,
    const ImVec4& accent
)
{
    draw_section(title, accent);

    if (entries.empty()) {
        ImGui::TextColored(kLabelColor, "None");
        return;
    }

    for (const auto& entry : entries) {
        char buffer[64];

        if (is_flow_resource(entry.first)) {
            std::snprintf(
                buffer,
                sizeof(buffer),
                "%.2f / month",
                entry.second
            );
        } else {
            std::snprintf(
                buffer,
                sizeof(buffer),
                "%lld / month",
                static_cast<long long>(
                    static_cast<std::int64_t>(entry.second))
            );
        }

        draw_key_value(entry.first.c_str(), buffer);
    }
}

void draw_meter(
    const char* label,
    float value,
    float max_value,
    const ImVec4& color
)
{
    const float fraction = max_value > 0.0f
        ? std::clamp(value / max_value, 0.0f, 1.0f)
        : 0.0f;

    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    ImGui::Text("%.0f", static_cast<double>(fraction * 100.0f));

    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, color);
    ImGui::ProgressBar(
        fraction,
        ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 0.35f),
        ""
    );
    ImGui::PopStyleColor();
}

ImVec4 accent_color(SelectionKind kind)
{
    switch (kind) {
    case SelectionKind::Agent:
        return kAgentAccent;
    case SelectionKind::Building:
        return kBuildingAccent;
    case SelectionKind::Terrain:
        return kTerrainAccent;
    case SelectionKind::None:
        return kNoneAccent;
    }

    return kNoneAccent;
}

const char* category_name(SelectionKind kind)
{
    switch (kind) {
    case SelectionKind::Agent:
        return "AGENT";
    case SelectionKind::Building:
        return "BUILDING";
    case SelectionKind::Terrain:
        return "TERRAIN";
    case SelectionKind::None:
        return "";
    }

    return "";
}
}

void InspectorPanel::select(const Selection& next_selection)
{
    selection = next_selection;
    open = true;
}

void InspectorPanel::close()
{
    open = false;
}

bool InspectorPanel::is_open() const
{
    return open;
}

const Selection& InspectorPanel::current_selection() const
{
    return selection;
}

void InspectorPanel::draw(
    const GameState& game_state,
    const BuildingDefinitions& definitions,
    const EngineState& engine_state
)
{
    if (selection.kind == SelectionKind::Agent &&
        selection.index >= game_state.agents().size())
    {
        open = false;
        selection.kind = SelectionKind::None;
    }
    else if (selection.kind == SelectionKind::Building &&
             selection.index >= game_state.buildingPlacements().size())
    {
        open = false;
        selection.kind = SelectionKind::None;
    }

    const float target = open ? 1.0f : 0.0f;
    animation += (target - animation)
        * (1.0f - std::exp(-12.0f * ImGui::GetIO().DeltaTime));

    if (animation < 0.001f) {
        return;
    }

    const float display_w = ImGui::GetIO().DisplaySize.x;
    const float display_h = ImGui::GetIO().DisplaySize.y;
    const float panel_width =
        std::min(std::clamp(display_w * 0.32f, 480.0f, 720.0f), display_w);

    const ImVec4 accent = accent_color(selection.kind);

    ImGui::SetNextWindowPos(
        ImVec2(display_w - panel_width * animation, 0.0f),
        ImGuiCond_Always
    );
    ImGui::SetNextWindowSize(ImVec2(panel_width, display_h), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.96f);

    ImGui::PushStyleColor(
        ImGuiCol_WindowBg, ImVec4(0.055f, 0.075f, 0.105f, 0.96f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

    ImGui::Begin(
        "Inspector",
        nullptr,
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoCollapse
    );

    const ImVec2 window_pos = ImGui::GetWindowPos();
    ImGui::GetWindowDrawList()->AddRectFilled(
        window_pos,
        ImVec2(
            window_pos.x + ImGui::GetFontSize() * 0.25f,
            window_pos.y + display_h
        ),
        ImGui::ColorConvertFloat4ToU32(accent)
    );

    Selection requested;

    if (selection.kind != SelectionKind::None)
    {
        ImGui::TextColored(accent, "%s", category_name(selection.kind));

        const float close_size = ImGui::GetFrameHeight();
        const float close_x = ImGui::GetWindowWidth()
            - ImGui::GetStyle().WindowPadding.x - close_size;
        ImGui::SameLine(close_x);

        if (ImGui::Button("X", ImVec2(close_size, close_size))) {
            open = false;
        }

        std::string title;

        if (selection.kind == SelectionKind::Agent) {
            const Agent& agent = game_state.agents()[selection.index];
            title = agent_display_name(agent, selection.index);
        } else if (selection.kind == SelectionKind::Building) {
            const BuildingPlacement& placement =
                game_state.buildingPlacements()[selection.index];
            const BuildingDefinition* definition =
                definitions.find(placement.name);
            title = definition != nullptr
                ? definition->display_name
                : placement.name;
        } else {
            char buffer[64];
            std::snprintf(
                buffer,
                sizeof(buffer),
                "Cell (%lld, %lld)",
                static_cast<long long>(selection.cell_x),
                static_cast<long long>(selection.cell_z)
            );
            title = buffer;
        }

        ImGui::TextUnformatted(title.c_str());
        ImGui::Separator();

        ImGui::BeginChild("##InspectorContent", ImVec2(0.0f, 0.0f), false);

        if (selection.kind == SelectionKind::Agent)
        {
            const Agent& agent = game_state.agents()[selection.index];

            draw_key_value("State", agent_state_name(agent.state));

            char position[64];
            std::snprintf(
                position,
                sizeof(position),
                "%.1f, %.1f",
                static_cast<double>(agent.cell_x),
                static_cast<double>(agent.cell_z)
            );
            draw_key_value("Position", position);

            const Group* group = nullptr;

            for (const Group& candidate : game_state.groups()) {
                if (candidate.id == agent.group_id) {
                    group = &candidate;
                    break;
                }
            }

            if (group != nullptr) {
                char family[64];
                std::snprintf(
                    family,
                    sizeof(family),
                    "#%llu (%s)",
                    static_cast<unsigned long long>(group->id),
                    group_housing_status(*group) == HousingStatus::Housed
                        ? "Housed"
                        : "Homeless"
                );
                draw_key_value("Family", family);
            } else {
                draw_key_value("Family", "None");
            }

            std::size_t home_index = 0;
            bool has_home = false;

            if (group != nullptr && group->home_building_id != kNoId) {
                for (std::size_t i = 0;
                     i < game_state.buildingPlacements().size();
                     ++i)
                {
                    if (game_state.buildingPlacements()[i].id ==
                        group->home_building_id)
                    {
                        home_index = i;
                        has_home = true;
                        break;
                    }
                }
            }

            if (has_home) {
                const BuildingPlacement& placement =
                    game_state.buildingPlacements()[home_index];
                const BuildingDefinition* definition =
                    definitions.find(placement.name);
                const std::string house_name = definition != nullptr
                    ? definition->display_name
                    : placement.name;

                ImGui::TextColored(kLabelColor, "%s", "House");
                ImGui::SameLine(ImGui::GetFontSize() * 10.0f);

                if (draw_link_row(house_name)) {
                    requested = Selection{
                        SelectionKind::Building, home_index, 0, 0
                    };
                }
            } else {
                draw_key_value("House", "None");
            }

            std::size_t workplace_index = 0;
            bool has_workplace = false;

            if (agent.workplace_building_id != kNoId) {
                for (std::size_t i = 0;
                     i < game_state.buildingPlacements().size();
                     ++i)
                {
                    if (game_state.buildingPlacements()[i].id ==
                        agent.workplace_building_id)
                    {
                        workplace_index = i;
                        has_workplace = true;
                        break;
                    }
                }
            }

            if (has_workplace) {
                const BuildingPlacement& placement =
                    game_state.buildingPlacements()[workplace_index];
                const BuildingDefinition* definition =
                    definitions.find(placement.name);
                const std::string workplace_name = definition != nullptr
                    ? definition->display_name
                    : placement.name;

                ImGui::TextColored(kLabelColor, "%s", "Workplace");
                ImGui::SameLine(ImGui::GetFontSize() * 10.0f);

                if (draw_link_row(workplace_name)) {
                    requested = Selection{
                        SelectionKind::Building, workplace_index, 0, 0
                    };
                }
            } else {
                draw_key_value("Workplace", "None");
            }

            if (agent.state == AgentState::Train &&
                agent.training_attribute < kAgentAttributeCount)
            {
                const AgentAttribute attribute =
                    static_cast<AgentAttribute>(agent.training_attribute);
                const std::string attribute_label =
                    capitalized(agent_attribute_name(attribute));
                draw_key_value("Training", attribute_label.c_str());
            }

            draw_section("NEEDS", accent);

            for (std::size_t i = 0; i < kAgentNeedCount; ++i) {
                const AgentNeed need = static_cast<AgentNeed>(i);
                const std::string label = capitalized(agent_need_name(need));
                const bool alert = agent.needs[i] >= agent_need_threshold(
                    agent_need_priority(need));
                draw_meter(
                    label.c_str(),
                    agent.needs[i],
                    100.0f,
                    alert ? kAlertColor : accent
                );
            }

            draw_section("ATTRIBUTES", accent);

            for (std::size_t i = 0; i < kAgentAttributeCount; ++i) {
                const AgentAttribute attribute =
                    static_cast<AgentAttribute>(i);
                const std::string label =
                    capitalized(agent_attribute_name(attribute));
                draw_meter(
                    label.c_str(),
                    agent.attributes[i],
                    1.0f,
                    accent
                );
            }
        }
        else if (selection.kind == SelectionKind::Building)
        {
            const BuildingPlacement& placement =
                game_state.buildingPlacements()[selection.index];
            const BuildingDefinition* definition =
                definitions.find(placement.name);

            char position[64];
            std::snprintf(
                position,
                sizeof(position),
                "(%lld, %lld)",
                static_cast<long long>(placement.cell_x),
                static_cast<long long>(placement.cell_z)
            );
            draw_key_value("Position", position);

            if (definition != nullptr) {
                char footprint[64];
                std::snprintf(
                    footprint,
                    sizeof(footprint),
                    "%d x %d cells",
                    definition->width_m,
                    definition->depth_m
                );
                draw_key_value("Footprint", footprint);

                draw_section("INHABITANTS", accent);

                bool has_inhabitants = false;

                for (const Group& group : game_state.groups()) {
                    if (group.home_building_id != placement.id) {
                        continue;
                    }

                    for (AgentId member_id : group.members) {
                        for (std::size_t i = 0; i < game_state.agents().size(); ++i) {
                            const Agent& agent = game_state.agents()[i];

                            if (agent.id != member_id) {
                                continue;
                            }

                            const std::string label =
                                agent_display_name(agent, i);
                            if (draw_link_row(label)) {
                                requested = Selection{
                                    SelectionKind::Agent, i, 0, 0
                                };
                            }
                            has_inhabitants = true;
                            break;
                        }
                    }
                }

                if (!has_inhabitants) {
                    ImGui::TextColored(kLabelColor, "None");
                }

                draw_section("EMPLOYEES", accent);

                bool has_employees = false;

                for (std::size_t i = 0;
                     i < game_state.agents().size();
                     ++i)
                {
                    const Agent& agent = game_state.agents()[i];

                    if (agent.workplace_building_id != placement.id) {
                        continue;
                    }

                    const std::string label =
                        agent_display_name(agent, i);
                    if (draw_link_row(label)) {
                        requested = Selection{
                            SelectionKind::Agent, i, 0, 0
                        };
                    }
                    has_employees = true;
                }

                if (!has_employees) {
                    ImGui::TextColored(kLabelColor, "None");
                }

                if (!definition->floors.empty()) {
                    draw_section("FLOORS", accent);

                    for (const BuildingFloorDefinition& floor :
                         definition->floors) {
                        char label[64];
                        std::snprintf(
                            label,
                            sizeof(label),
                            "Floor %d",
                            floor.level
                        );
                        draw_key_value(label, floor.type.c_str());
                    }
                }

                draw_section("STATS", accent);

                char buffer[64];

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%d",
                    definition->construction_cost
                );
                draw_key_value("Construction cost", buffer);

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%d / %d",
                    placement.current_occupancy,
                    definition->total_no_occupancy
                );
                draw_key_value("Occupancy", buffer);

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%d / %d",
                    placement.current_employees,
                    definition->required_employees
                );
                draw_key_value("Employees", buffer);

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%d / month",
                    definition->empty_upkeep
                );
                draw_key_value("Upkeep", buffer);

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%.2f",
                    definition->noise_pollution
                );
                draw_key_value("Noise", buffer);

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%.2f",
                    definition->air_pollution
                );
                draw_key_value("Air pollution", buffer);

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%.2f",
                    definition->happiness
                );
                draw_key_value("Happiness", buffer);

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%.2f",
                    definition->health
                );
                draw_key_value("Health", buffer);

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%.2f",
                    definition->education
                );
                draw_key_value("Education", buffer);

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%.2f",
                    definition->entertainment
                );
                draw_key_value("Entertainment", buffer);

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%.2f",
                    definition->safety
                );
                draw_key_value("Safety", buffer);

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%.2f",
                    definition->attractiveness
                );
                draw_key_value("Attractiveness", buffer);

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%.2f",
                    definition->fire_risk
                );
                draw_key_value("Fire risk", buffer);

                std::snprintf(
                    buffer,
                    sizeof(buffer),
                    "%.2f",
                    definition->maintenance_level
                );
                draw_key_value("Maintenance level", buffer);

                draw_recipe_section("INPUTS", definition->inputs, accent);
                draw_recipe_section("OUTPUTS", definition->outputs, accent);
            }
        }
        else
        {
            char cell[64];
            std::snprintf(
                cell,
                sizeof(cell),
                "(%lld, %lld)",
                static_cast<long long>(selection.cell_x),
                static_cast<long long>(selection.cell_z)
            );
            draw_key_value("Cell", cell);

            draw_key_value(
                "Surface",
                game_state.hasStreet(selection.cell_x, selection.cell_z)
                    ? "Road"
                    : "Terrain"
            );

            char map_size[64];
            std::snprintf(
                map_size,
                sizeof(map_size),
                "%u x %u cells",
                static_cast<unsigned int>(engine_state.terrain_cells),
                static_cast<unsigned int>(engine_state.terrain_cells)
            );
            draw_key_value("Map size", map_size);
        }

        ImGui::EndChild();
    }

    ImGui::End();

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    if (requested.kind != SelectionKind::None) {
        selection = requested;
        open = true;
    }
}
