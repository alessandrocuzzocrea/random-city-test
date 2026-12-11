#pragma once

#include <string>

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
