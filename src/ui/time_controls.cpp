#include "time_controls.h"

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

    ImGui::EndMainMenuBar();
}

void draw_time_controls(Simulation& simulation)
{
    ImGui::Begin("Time");

    const GameClock clock = simulation.clock();
    ImGui::Text(
        "Year %d Month %d Day %d  %02d:%02d",
        clock.year,
        clock.month,
        clock.day,
        clock.hour,
        clock.minute);

    if (ImGui::Button(simulation.paused() ? "Resume" : "Pause")) {
        simulation.toggle_pause();
    }

    for (int index = 1; index < Simulation::SPEED_COUNT; ++index) {
        ImGui::SameLine(0.0f, 6.0f);

        const bool selected = simulation.speed_index() == index;

        if (selected) {
            ImGui::PushStyleColor(
                ImGuiCol_Button,
                ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
        }

        if (ImGui::Button(SPEED_LABELS[index - 1])) {
            simulation.set_speed(index);
        }

        if (selected) {
            ImGui::PopStyleColor();
        }
    }

    ImGui::End();
}
