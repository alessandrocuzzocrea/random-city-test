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
    CHECK(state.buildingPlacements()[0].id != kNoId);
    CHECK(state.buildingPlacements()[0].name == "house_1");
    CHECK(state.buildingPlacements()[0].cell_x == 8);
    CHECK(state.buildingPlacements()[0].cell_z == 8);
    CHECK(state.buildingPlacements()[0].current_occupancy == 0);

    REQUIRE(logs.size() == 1);
    CHECK(logs[0] == "placed house_1 at cell (8, 8), occupying 10 x 10 cells");

    REQUIRE(state.placeBuilding("house_2", 10, 10, 30, 30, 1024, bus));

    REQUIRE(state.buildingPlacements().size() == 2);
    CHECK(state.buildingPlacements()[1].id != kNoId);
    CHECK(state.buildingPlacements()[1].id != state.buildingPlacements()[0].id);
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

TEST_CASE("places street cells sparsely and validates bounds", "[game_state]")
{
    GameState state;

    REQUIRE(state.placeStreet(0, 0, 16));
    CHECK(state.hasStreet(0, 0));
    CHECK(state.streetCells().size() == 1);

    CHECK_FALSE(state.placeStreet(0, 0, 16));
    CHECK(state.streetCells().size() == 1);

    REQUIRE(state.placeStreet(15, 15, 16));
    CHECK(state.hasStreet(15, 15));
    CHECK(state.streetCells().size() == 2);

    CHECK_FALSE(state.placeStreet(-1, 0, 16));
    CHECK_FALSE(state.placeStreet(0, -1, 16));
    CHECK_FALSE(state.placeStreet(16, 0, 16));
    CHECK_FALSE(state.placeStreet(0, 16, 16));
    CHECK_FALSE(state.placeStreet(
        static_cast<std::int64_t>(1) << 40, 0, 16));
    CHECK(state.streetCells().size() == 2);

    CHECK_FALSE(state.hasStreet(-1, 0));
    CHECK_FALSE(state.hasStreet(0, -1));
    CHECK_FALSE(state.hasStreet(16, 0));
    CHECK_FALSE(state.hasStreet(0, 16));
    CHECK_FALSE(state.hasStreet(
        static_cast<std::int64_t>(1) << 40, 0));
}

TEST_CASE("streets are rejected on building footprints", "[game_state]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.placeBuilding("house_1", 4, 4, 2, 2, 16, bus));

    CHECK_FALSE(state.placeStreet(2, 2, 16));
    CHECK_FALSE(state.placeStreet(5, 2, 16));
    CHECK_FALSE(state.placeStreet(2, 5, 16));
    CHECK_FALSE(state.placeStreet(5, 5, 16));
    CHECK_FALSE(state.placeStreet(3, 4, 16));
    CHECK(state.streetCells().empty());

    REQUIRE(state.placeStreet(1, 2, 16));
    REQUIRE(state.placeStreet(6, 5, 16));
    CHECK(state.hasStreet(1, 2));
    CHECK(state.hasStreet(6, 5));
    CHECK(state.streetCells().size() == 2);

    CHECK(state.buildingPlacements().size() == 1);
    CHECK(state.buildingPlacements()[0].width_m == 4);
    CHECK(state.buildingPlacements()[0].depth_m == 4);
}

TEST_CASE("removes streets and buildings", "[game_state]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.placeStreet(3, 4, 16));
    CHECK(state.removeStreet(3, 4));
    CHECK_FALSE(state.hasStreet(3, 4));
    CHECK_FALSE(state.removeStreet(3, 4));
    CHECK_FALSE(state.removeStreet(-1, 0));
    CHECK_FALSE(state.removeStreet(0, -1));

    REQUIRE(state.placeBuilding("house_1", 4, 4, 2, 2, 16, bus));
    CHECK_FALSE(state.removeBuildingAt(1, 2));
    CHECK_FALSE(state.removeBuildingAt(-1, 2));
    CHECK(state.removeBuildingAt(5, 5));
    CHECK(state.buildingPlacements().empty());
    CHECK_FALSE(state.removeBuildingAt(5, 5));

    REQUIRE(state.placeStreet(5, 5, 16));
    CHECK(state.hasStreet(5, 5));
}

TEST_CASE("street auto-tiling picks frames from neighbors", "[game_state]")
{
    CHECK(static_cast<int>(StreetTile::Vertical) == 0);
    CHECK(static_cast<int>(StreetTile::Horizontal) == 1);
    CHECK(static_cast<int>(StreetTile::Intersection) == 2);

    CHECK(choose_street_tile(false, false, false, false) ==
          StreetTile::Vertical);
    CHECK(choose_street_tile(true, false, false, false) ==
          StreetTile::Vertical);
    CHECK(choose_street_tile(false, false, true, false) ==
          StreetTile::Vertical);
    CHECK(choose_street_tile(true, false, true, false) ==
          StreetTile::Vertical);

    CHECK(choose_street_tile(false, true, false, false) ==
          StreetTile::Horizontal);
    CHECK(choose_street_tile(false, false, false, true) ==
          StreetTile::Horizontal);
    CHECK(choose_street_tile(false, true, false, true) ==
          StreetTile::Horizontal);

    CHECK(choose_street_tile(true, true, false, false) ==
          StreetTile::Intersection);
    CHECK(choose_street_tile(true, false, false, true) ==
          StreetTile::Intersection);
    CHECK(choose_street_tile(false, true, true, false) ==
          StreetTile::Intersection);
    CHECK(choose_street_tile(false, false, true, true) ==
          StreetTile::Intersection);
    CHECK(choose_street_tile(true, true, true, false) ==
          StreetTile::Intersection);
    CHECK(choose_street_tile(true, true, false, true) ==
          StreetTile::Intersection);
    CHECK(choose_street_tile(true, false, true, true) ==
          StreetTile::Intersection);
    CHECK(choose_street_tile(false, true, true, true) ==
          StreetTile::Intersection);
    CHECK(choose_street_tile(true, true, true, true) ==
          StreetTile::Intersection);
}
