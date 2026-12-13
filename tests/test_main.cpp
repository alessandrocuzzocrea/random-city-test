#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "events/event_bus.h"
#include "events/events.h"

#include "game/game_state.h"

TEST_CASE("loller", "simple simple")
{
    bool lol = true;
    CHECK(lol);
    CHECK_FALSE(!lol);
}

TEST_CASE("EventBus delivers events in order", "[event_bus]")
{
    EventBus bus;
    std::vector<int> order;

    bus.subscribe([&order](const Event&) { order.push_back(1); });
    bus.subscribe([&order](const Event&) { order.push_back(2); });
    bus.publish(LogMessage{ "hello" });

    REQUIRE(order.size() == 2);
    CHECK(order[0] == 1);
    CHECK(order[1] == 2);
}

TEST_CASE("EventBus dispatch with dynamic type", "[event_bus]")
{
    EventBus bus;
    std::vector<std::string> seen;

    bus.subscribe([&seen](const Event& event) {
        if (const auto* command = dynamic_cast<const ConsoleCommand*>(&event)) {
            seen.push_back(command->command);
        }
    });

    bus.publish(ConsoleCommand{ "quit" });
    bus.publish(LogMessage{ "ignored" });

    REQUIRE(seen.size() == 1);
    CHECK(seen[0] == "quit");
}

TEST_CASE("EventBus publish without subscribers and doens't blow up", "[event_bus]")
{
    EventBus bus;
    CHECK_NOTHROW(bus.publish(LogMessage{ "nobody" }));
}

TEST_CASE("GameState creates a resource once", "[game_state]")
{
    GameState state;

    CHECK(state.createResource("wood", 5));
    CHECK(state.resourceAmount("wood") == 5);

    CHECK_FALSE(state.createResource("wood", 9));
    CHECK(state.resourceAmount("wood") == 5);
}

TEST_CASE("GameState rejects empty names and missing lookups", "[game_state]")
{
    GameState state;

    CHECK_FALSE(state.createResource("", 1));
    CHECK(state.resourceAmount("") == 0);
    CHECK(state.resourceAmount("missing") == 0);
}
