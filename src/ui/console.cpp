#include "console.h"

#include <cmath>

#include <imgui.h>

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

void Console::draw(bool open)
{
    if (open && !is_open) {
        request_focus = true;
    }
    is_open = open;

    const float dt = ImGui::GetIO().DeltaTime;

    const float target = is_open ? 1.0f : 0.0f;

    animation += (target - animation)
        * (1.0f - std::exp(-12.0f * dt));

    if (animation < 0.001f)
        return;

    const float screen_width = ImGui::GetIO().DisplaySize.x;
    const float screen_height = ImGui::GetIO().DisplaySize.y;

    const float console_height = screen_height * 0.45f;

    const float y = -console_height
        + console_height * animation;

    ImGui::SetNextWindowPos(ImVec2(0, y));
    ImGui::SetNextWindowSize(
        ImVec2(screen_width, console_height)
    );

    ImGui::SetNextWindowBgAlpha(0.92f);

    ImGui::Begin(
        "Console",
        nullptr,
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings
    );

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
    if (request_focus) {
        ImGui::SetKeyboardFocusHere();
        request_focus = false;
    }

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
