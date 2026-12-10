#include "console.h"

#include "events/event_bus.h"
#include "events/events.h"

Console::Console(EventBus& eventBus)
    : event_bus(eventBus)
{
    event_bus.subscribe([this](const Event& event) {
        if (const auto* message = dynamic_cast<const LogMessage*>(&event)) {
            logs.push_back(message->message);
        }
    });
}

void Console::draw()
{
    ImGui::SetNextWindowSize(
        ImVec2(700, 400),
        ImGuiCond_FirstUseEver
    );

    ImGui::Begin("Console");

    // Log output
    ImGui::BeginChild(
        "Log",
        ImVec2(0, -ImGui::GetFrameHeightWithSpacing()),
        true
    );

    for (const auto& line : logs) {
        ImGui::TextUnformatted(line.c_str());
    }

    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
        ImGui::SetScrollHereY(1.0f);
    }

    ImGui::EndChild();

    // Command input
    if (ImGui::InputText(
        "##Command",
        input,
        sizeof(input),
        ImGuiInputTextFlags_EnterReturnsTrue
    )) {
        execute(input);
        input[0] = '\0';

        ImGui::SetKeyboardFocusHere(-1);
    }

    ImGui::End();
}

void Console::execute(const char* command)
{
    logs.emplace_back(command);
    event_bus.publish(ConsoleCommand(command));
}
