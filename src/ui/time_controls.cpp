#include "time_controls.h"

#include <cstdio>
#include <vector>

#include <imgui.h>

#include "automation/ui_registry.h"
#include "automation/ui_registry_imgui.h"
#include "engine_state.h"
#include "game/game_state.h"
#include "game/simulation.h"

namespace
{
const char* const SPEED_LABELS[] = {
    "Minutes", "Hours", "Days", "Weeks", "Months", "Years"
};

void draw_money_source_section(
    const char* title,
    const std::vector<MonthlyMoneySource>& sources,
    bool revenue
)
{
    ImGui::TextUnformatted(title);
    ImGui::Separator();

    if (sources.empty()) {
        ImGui::TextDisabled("None");
        return;
    }

    for (const MonthlyMoneySource& source : sources) {
        if (revenue) {
            ImGui::Text(
                "%s  +%lld",
                source.name.c_str(),
                static_cast<long long>(source.amount));
        } else {
            ImGui::Text(
                "%s  -%lld",
                source.name.c_str(),
                static_cast<long long>(source.amount));
        }
    }
}
}

bool draw_game_menu(
    Simulation& simulation,
    EngineState& engine_state,
    UiAutomationRegistry& ui_registry
)
{
    bool quit = false;

    const bool game_open = ImGui::BeginMenu("Game");
    record_menu_item(ui_registry, "Game", false, true);

    if (game_open) {
        const bool speed_open = ImGui::BeginMenu("Speed");
        record_menu_item(ui_registry, "Speed", false, true);

        if (speed_open) {
            for (int index = 1; index < Simulation::SPEED_COUNT; ++index) {
                const bool selected = simulation.speed_index() == index;
                const bool clicked = ImGui::MenuItem(
                    SPEED_LABELS[index - 1],
                    nullptr,
                    selected
                );
                record_menu_item(
                    ui_registry,
                    SPEED_LABELS[index - 1],
                    selected,
                    true
                );

                if (clicked) {
                    simulation.set_speed(index);
                }
            }

            ImGui::EndMenu();
        }

        const bool visualizations_open =
            ImGui::BeginMenu("Visualizations");
        record_menu_item(ui_registry, "Visualizations", false, true);

        if (visualizations_open) {
            const bool pollution_checked =
                engine_state.visualize_pollution;
            const bool pollution_clicked = ImGui::MenuItem(
                "Pollution",
                nullptr,
                pollution_checked
            );
            record_menu_item(
                ui_registry,
                "Pollution",
                pollution_checked,
                true
            );

            if (pollution_clicked) {
                engine_state.visualize_pollution =
                    !engine_state.visualize_pollution;
            }

            ImGui::EndMenu();
        }

        const bool quit_clicked = ImGui::MenuItem("Quit");
        record_menu_item(ui_registry, "Quit", false, true);

        if (quit_clicked) {
            quit = true;
        }

        ImGui::EndMenu();
    }

    return quit;
}

void draw_game_time(
    Simulation& simulation,
    const GameState& game_state,
    double fps,
    bool show_fps_counter
)
{
    const GameClock clock = simulation.clock();
    char time_text[64];
    std::snprintf(
        time_text,
        sizeof(time_text),
        "Year %d Month %d Day %d  %02d:%02d",
        clock.year,
        clock.month,
        clock.day,
        clock.hour,
        clock.minute);

    const std::int64_t last_month_revenue = game_state.lastMonthRevenue();
    char revenue_text[64];

    if (last_month_revenue >= 0) {
        std::snprintf(
            revenue_text,
            sizeof(revenue_text),
            "last month: +%lld",
            static_cast<long long>(last_month_revenue));
    } else {
        std::snprintf(
            revenue_text,
            sizeof(revenue_text),
            "last month: %lld",
            static_cast<long long>(last_month_revenue));
    }

    char population_text[64];
    std::snprintf(
        population_text,
        sizeof(population_text),
        "pop: %zu",
        game_state.agents().size());

    char fps_text[64];
    if (show_fps_counter) {
        std::snprintf(fps_text, sizeof(fps_text), "FPS: %.1f", fps);
    }

    const float text_width = ImGui::CalcTextSize(time_text).x;
    const float revenue_width = ImGui::CalcTextSize(revenue_text).x;
    const float population_width = ImGui::CalcTextSize(population_text).x;
    const float fps_width = show_fps_counter
        ? ImGui::CalcTextSize(fps_text).x
        : 0.0f;
    const float separator_width = ImGui::CalcTextSize("|").x;
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float separator_count = show_fps_counter ? 4.0f : 3.0f;
    const float spacing_count = show_fps_counter ? 7.0f : 5.0f;

    ImGui::SameLine();
    ImGui::SetCursorPosX(
        ImGui::GetWindowWidth()
        - text_width
        - revenue_width
        - population_width
        - fps_width
        - separator_width * separator_count
        - spacing * spacing_count
        - ImGui::GetStyle().WindowPadding.x);
    ImGui::TextUnformatted("|");
    ImGui::SameLine();
    ImGui::TextUnformatted(revenue_text);
    const ImVec2 revenue_min = ImGui::GetItemRectMin();
    const ImVec2 revenue_max = ImGui::GetItemRectMax();
    ImGui::SameLine();
    ImGui::TextUnformatted("|");
    ImGui::SameLine();
    ImGui::TextUnformatted(population_text);
    ImGui::SameLine();
    ImGui::TextUnformatted("|");
    ImGui::SameLine();
    ImGui::TextUnformatted(time_text);

    if (show_fps_counter) {
        ImGui::SameLine();
        ImGui::TextUnformatted("|");
        ImGui::SameLine();
        ImGui::TextUnformatted(fps_text);
    }

    if (ImGui::IsMouseHoveringRect(revenue_min, revenue_max)) {
        ImGui::GetWindowDrawList()->AddLine(
            ImVec2(revenue_min.x, revenue_max.y),
            ImVec2(revenue_max.x, revenue_max.y),
            IM_COL32(255, 255, 255, 180),
            1.0f);

        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            ImGui::OpenPopup("##LastMonthRevenue");
        }
    }

    ImGui::SetNextWindowPos(
        ImVec2(revenue_min.x, revenue_max.y + 4.0f),
        ImGuiCond_Always);

    if (ImGui::BeginPopup("##LastMonthRevenue")) {
        draw_money_source_section(
            "Top revenue sources",
            game_state.lastMonthRevenueSources(),
            true
        );

        ImGui::Spacing();

        draw_money_source_section(
            "Top losses",
            game_state.lastMonthLossSources(),
            false
        );

        ImGui::EndPopup();
    }
}
