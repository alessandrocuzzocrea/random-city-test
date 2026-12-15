#include "time_controls.h"

#include <cstdio>

#include <imgui.h>

#include "game/simulation.h"

namespace
{
const char* const SPEED_LABELS[] = {
    "Minutes", "Hours", "Days", "Weeks", "Months", "Years"
};
}

void draw_game_menu(Simulation& simulation)
{
    if (!ImGui::BeginMainMenuBar()) {
        return;
    }

    if (ImGui::BeginMenu("Game")) {
        if (ImGui::BeginMenu("Speed")) {
            for (int index = 1; index < Simulation::SPEED_COUNT; ++index) {
                if (ImGui::MenuItem(
                        SPEED_LABELS[index - 1],
                        nullptr,
                        simulation.speed_index() == index)) {
                    simulation.set_speed(index);
                }
            }

            ImGui::EndMenu();
        }

        ImGui::EndMenu();
    }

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

    const float text_width = ImGui::CalcTextSize(time_text).x;
    ImGui::SameLine();
    ImGui::SetCursorPosX(
        ImGui::GetWindowWidth()
        - text_width
        - ImGui::GetStyle().WindowPadding.x);
    ImGui::TextUnformatted(time_text);

    ImGui::EndMainMenuBar();
}
