#pragma once

#include <string>

#include "gfx/camera_mode.h"

struct Event {
    virtual ~Event() = default;
};

struct LogMessage : Event {
    explicit LogMessage(std::string text) : message(text) {}

    std::string message;
};

struct ConsoleCommand : Event {
    explicit ConsoleCommand(std::string text) : command(text) {}

    std::string command;
};

struct SwitchCamera : Event {
    explicit SwitchCamera(CameraMode mode) : mode(mode) {}

    CameraMode mode;
};
