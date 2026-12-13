#pragma once

#include <string>
#include <vector>

class EventBus;

class Console {
public:
    explicit Console(EventBus& eventBus);

    void draw(bool open);

private:
    EventBus& event_bus;

    bool is_open = false;
    float animation = 0.0f;
    bool request_focus = false;

    std::vector<std::string> logs;
    char input[256] = {};

    void execute(const char* command);
};
