#pragma once

#include <imgui.h>
#include <string>
#include <vector>

class Console {
public:
    void draw();

private:
    std::vector<std::string> logs;
    char input[256] = {};

    void execute(const char* command);
};
