#pragma once

#include <imgui.h>
#include <string>
#include <vector>

class EventBus;

class Console {
public:
    explicit Console(EventBus& eventBus);

    void draw();

private:
    EventBus& event_bus;
    std::vector<std::string> logs;
    char input[256] = {};

    void execute(const char* command);
};
