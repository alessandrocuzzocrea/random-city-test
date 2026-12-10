#pragma once

#include <functional>
#include <vector>

#include "events.h"

class EventBus {
public:
    void subscribe(std::function<void(const Event&)> callback);
    void publish(const Event& event);

private:
    std::vector<std::function<void(const Event&)>> subscribers;
};
