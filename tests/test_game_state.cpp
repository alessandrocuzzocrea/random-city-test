#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "events/event_bus.h"
#include "events/events.h"
#include "game/game_state.h"

static void testHelperCollectLogs(EventBus& event_bus, std::vector<std::string>& logs)
{
    event_bus.subscribe([&logs](const Event& event) {
        const LogMessage* log_message = dynamic_cast<const LogMessage*>(&event);

        if (log_message != nullptr) {
            logs.push_back(log_message->message);
        }
    });
}

TEST_CASE("places a building inside the terrain", "[game_state]")
{
    EventBus bus;
    std::vector<std::string> logs;
    testHelperCollectLogs(bus, logs);

    GameState state;

    const bool placed = state.placeBuilding("house_1", 10, 10, 8, 8, 1024, bus);

    REQUIRE(placed);
    REQUIRE(state.buildingPlacements().size() == 1);
    CHECK(state.buildingPlacements()[0].name == "house_1");
    CHECK(state.buildingPlacements()[0].cell_x == 8);
    CHECK(state.buildingPlacements()[0].cell_z == 8);
    CHECK(state.buildingPlacements()[0].current_occupancy == 0);

    REQUIRE(logs.size() == 1);
    CHECK(logs[0] == "placed house_1 at cell (8, 8), occupying 10 x 10 cells");
}

TEST_CASE("rejects negative cells", "[game_state]")
{
    EventBus bus;
    std::vector<std::string> logs;
    testHelperCollectLogs(bus, logs);

    GameState state;

    const bool placed = state.placeBuilding("house_1", 10, 10, -1, 0, 1024, bus);

    CHECK_FALSE(placed);
    CHECK(state.buildingPlacements().empty());

    REQUIRE(logs.size() == 1);
    CHECK(logs[0] == "placeBuilding: negative cell coordinates (-1, 0)");
}

TEST_CASE("rejects a building that does not fit", "[game_state]")
{
    EventBus bus;
    std::vector<std::string> logs;
    testHelperCollectLogs(bus, logs);

    GameState state;

    const bool placed = state.placeBuilding("house_1", 10, 10, 1020, 0, 1024, bus);

    CHECK_FALSE(placed);
    CHECK(state.buildingPlacements().empty());

    REQUIRE(logs.size() == 1);
    CHECK(logs[0] == "placeBuilding: house_1 does not fit at cell (1020, 0)");
}

TEST_CASE("accepts the last fitting cell", "[game_state]")
{
    EventBus bus;

    GameState state;

    const bool placed = state.placeBuilding("house_1", 10, 10, 1014, 0, 1024, bus);

    REQUIRE(placed);
    REQUIRE(state.buildingPlacements().size() == 1);
    CHECK(state.buildingPlacements()[0].cell_x == 1014);
}

TEST_CASE("starts empty", "[game_state]")
{
    GameState state;

    CHECK(state.buildingPlacements().empty());
}
