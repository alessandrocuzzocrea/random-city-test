#include "time_controls.h"

#include <imgui.h>

#include "game/simulation.h"

void draw_time_controls(Simulation& simulation)
{
    ImGui::Begin("Time");

    const GameClock clock = simulation.clock();
    ImGui::Text("Day %d  %02d:%02d", clock.day, clock.hour, clock.minute);

    if (ImGui::Button(simulation.paused() ? "Resume" : "Pause")) {
        simulation.toggle_pause();
    }

    static const char* const labels[] = {"1x", "2x", "4x", "8x"};
    for (int index = 1; index < Simulation::SPEED_COUNT; ++index) {
        ImGui::SameLine();
        if (ImGui::Selectable(labels[index - 1], simulation.speed_index() == index)) {
            simulation.set_speed(index);
        }
    }

    ImGui::End();
}
