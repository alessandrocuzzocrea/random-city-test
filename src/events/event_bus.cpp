#include "event_bus.h"

void EventBus::subscribe(std::function<void(const Event&)> callback)
{
    subscribers.push_back(callback);
}

void EventBus::publish(const Event& event)
{
    for (const auto& callback : subscribers)
    {
        callback(event);
    }
}
