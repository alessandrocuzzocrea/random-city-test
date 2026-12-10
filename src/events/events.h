#pragma once

#include <string>

struct Event {
    virtual ~Event() = default;
};

struct LogMessage : Event {
    explicit LogMessage(std::string text) : message(text) {}

    std::string message;
};
