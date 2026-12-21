#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "events/event_bus.h"
#include "events/events.h"
#include "game/building_definitions.h"
#include "game/game_state.h"
#include "game/grid.h"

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

    const bool placed = state.placeBuilding("house_1", 10, 10, -5, -5, 1024, bus);

    REQUIRE(placed);
    REQUIRE(state.buildingPlacements().size() == 1);
    CHECK(state.buildingPlacements()[0].id != kNoId);
    CHECK(state.buildingPlacements()[0].name == "house_1");
    CHECK(state.buildingPlacements()[0].cell_x == -5);
    CHECK(state.buildingPlacements()[0].cell_z == -5);
    CHECK(state.buildingPlacements()[0].current_occupancy == 0);

    REQUIRE(logs.size() == 1);
    CHECK(logs[0] == "placed house_1 at cell (-5, -5), occupying 10 x 10 cells");

    REQUIRE(state.placeBuilding("house_2", 10, 10, 7, 7, 1024, bus));

    REQUIRE(state.buildingPlacements().size() == 2);
    CHECK(state.buildingPlacements()[1].id != kNoId);
    CHECK(state.buildingPlacements()[1].id != state.buildingPlacements()[0].id);
}

TEST_CASE("rejects a building below the terrain", "[game_state]")
{
    EventBus bus;
    std::vector<std::string> logs;
    testHelperCollectLogs(bus, logs);

    GameState state;

    const bool placed = state.placeBuilding("house_1", 10, 10, -513, 0, 1024, bus);

    CHECK_FALSE(placed);
    CHECK(state.buildingPlacements().empty());

    REQUIRE(logs.size() == 1);
    CHECK(logs[0] == "placeBuilding: house_1 does not fit at cell (-513, 0)");
}

TEST_CASE("rejects a building that does not fit", "[game_state]")
{
    EventBus bus;
    std::vector<std::string> logs;
    testHelperCollectLogs(bus, logs);

    GameState state;

    const bool placed = state.placeBuilding("house_1", 10, 10, 503, 0, 1024, bus);

    CHECK_FALSE(placed);
    CHECK(state.buildingPlacements().empty());

    REQUIRE(logs.size() == 1);
    CHECK(logs[0] == "placeBuilding: house_1 does not fit at cell (503, 0)");
}

TEST_CASE("accepts the first and last fitting cells", "[game_state]")
{
    EventBus bus;

    GameState state;

    REQUIRE(state.placeBuilding("house_1", 10, 10, -512, 0, 1024, bus));
    REQUIRE(state.placeBuilding("house_2", 10, 10, 502, 0, 1024, bus));

    REQUIRE(state.buildingPlacements().size() == 2);
    CHECK(state.buildingPlacements()[0].cell_x == -512);
    CHECK(state.buildingPlacements()[1].cell_x == 502);
}

TEST_CASE("rejects buildings that overlap another footprint", "[game_state]")
{
    EventBus bus;
    std::vector<std::string> logs;
    testHelperCollectLogs(bus, logs);

    GameState state;

    REQUIRE(state.placeBuilding("house_1", 10, 10, -5, -5, 1024, bus));

    CHECK_FALSE(state.placeBuilding("house_2", 10, 10, 4, 4, 1024, bus));
    CHECK(state.buildingPlacements().size() == 1);
    REQUIRE(logs.size() == 2);
    CHECK(logs.back()
        == "placeBuilding: house_2 overlaps building at cell (-5, -5)");

    // Shared edge without shared cells is allowed.
    CHECK(state.placeBuilding("house_2", 10, 10, 5, 5, 1024, bus));
    CHECK(state.buildingPlacements().size() == 2);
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

    REQUIRE(state.placeStreet(7, 7, 16));
    CHECK(state.hasStreet(7, 7));
    CHECK(state.streetCells().size() == 2);

    REQUIRE(state.placeStreet(-8, -8, 16));
    CHECK(state.hasStreet(-8, -8));
    CHECK(state.streetCells().size() == 3);

    CHECK_FALSE(state.placeStreet(-9, 0, 16));
    CHECK_FALSE(state.placeStreet(0, -9, 16));
    CHECK_FALSE(state.placeStreet(8, 0, 16));
    CHECK_FALSE(state.placeStreet(0, 8, 16));
    CHECK_FALSE(state.placeStreet(
        static_cast<std::int64_t>(1) << 40, 0, 16));
    CHECK(state.streetCells().size() == 3);

    CHECK_FALSE(state.hasStreet(-9, 0));
    CHECK_FALSE(state.hasStreet(0, -9));
    CHECK_FALSE(state.hasStreet(8, 0));
    CHECK_FALSE(state.hasStreet(0, 8));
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

TEST_CASE("diagonal street segments store and clear links", "[game_state]")
{
    GameState state;

    REQUIRE(state.placeStreetSegment(0, 0, 1, 1, 16));
    CHECK(state.hasStreetDiagonalConnection(0, 0, 1, 1));
    CHECK(state.hasStreetDiagonalConnection(1, 1, 0, 0));
    CHECK(state.streetTileAt(0, 0) == StreetTile::SouthEast);
    CHECK(state.streetTileAt(1, 1) == StreetTile::NorthWest);
    CHECK(static_cast<int>(state.streetTileAt(1, 0)) == 0);
    CHECK_FALSE(state.hasStreetDiagonalConnection(0, 0, 1, 0));

    REQUIRE(state.placeStreet(1, 0, 16));
    CHECK(static_cast<int>(state.streetTileAt(0, 0)) ==
          (static_cast<int>(StreetTile::East)
           | static_cast<int>(StreetTile::SouthEast)));
    REQUIRE(state.removeStreet(1, 0));

    REQUIRE(state.placeStreetSegment(1, 1, 2, 2, 16));
    CHECK(state.hasStreetDiagonalConnection(1, 1, 2, 2));
    CHECK(static_cast<int>(state.streetTileAt(1, 1)) ==
          (static_cast<int>(StreetTile::NorthWest)
           | static_cast<int>(StreetTile::SouthEast)));

    REQUIRE(state.removeStreet(1, 1));
    CHECK(state.hasStreet(0, 0));
    CHECK(state.hasStreet(2, 2));
    CHECK_FALSE(state.hasStreet(1, 1));
    CHECK_FALSE(state.hasStreetDiagonalConnection(0, 0, 1, 1));
    CHECK_FALSE(state.hasStreetDiagonalConnection(2, 2, 1, 1));
    CHECK(static_cast<int>(state.streetTileAt(0, 0)) == 0);
    CHECK(static_cast<int>(state.streetTileAt(2, 2)) == 0);
}

TEST_CASE("removes streets and buildings", "[game_state]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.placeStreet(-3, -4, 16));
    CHECK(state.removeStreet(-3, -4));
    CHECK_FALSE(state.hasStreet(-3, -4));
    CHECK_FALSE(state.removeStreet(-3, -4));
    CHECK_FALSE(state.removeStreet(-9, 0));
    CHECK_FALSE(state.removeStreet(0, -9));

    REQUIRE(state.placeBuilding("house_1", 4, 4, 2, 2, 16, bus));
    CHECK_FALSE(state.removeBuildingAt(1, 2));
    CHECK_FALSE(state.removeBuildingAt(-1, 2));
    CHECK(state.removeBuildingAt(5, 5));
    CHECK(state.buildingPlacements().empty());
    CHECK_FALSE(state.removeBuildingAt(5, 5));

    REQUIRE(state.placeStreet(-8, -8, 16));
    CHECK(state.hasStreet(-8, -8));
}

TEST_CASE("allocates terrain cell data per cell", "[game_state]")
{
    GameState state;

    CHECK(state.terrainCellData().empty());

    state.initializeTerrainCells(3);
    REQUIRE(state.terrainCellData().size() == 9);

    TerrainCellData& cell = state.terrainCellData()[4];
    cell.pollution = 1.5f;
    cell.noise = 2.5f;
    cell.radiation = 3.5f;
    cell.beauty = 4.5f;
    cell.crime = 5.5f;
    cell.traffic = 6.5f;

    const TerrainCellData& read_back = state.terrainCellData()[4];
    CHECK(read_back.pollution == 1.5f);
    CHECK(read_back.noise == 2.5f);
    CHECK(read_back.radiation == 3.5f);
    CHECK(read_back.beauty == 4.5f);
    CHECK(read_back.crime == 5.5f);
    CHECK(read_back.traffic == 6.5f);

    state.initializeTerrainCells(2);
    REQUIRE(state.terrainCellData().size() == 4);

    for (const TerrainCellData& entry : state.terrainCellData()) {
        CHECK(entry.pollution == 0.0f);
        CHECK(entry.noise == 0.0f);
        CHECK(entry.radiation == 0.0f);
        CHECK(entry.beauty == 0.0f);
        CHECK(entry.crime == 0.0f);
        CHECK(entry.traffic == 0.0f);
    }

    state.initializeTerrainCells(0);
    CHECK(state.terrainCellData().empty());
}

TEST_CASE("street auto-tiling builds the full connection mask", "[game_state]")
{
    CHECK(static_cast<int>(StreetTile::Isolated) == 0);
    CHECK(static_cast<int>(StreetTile::North) == 1);
    CHECK(static_cast<int>(StreetTile::East) == 2);
    CHECK(static_cast<int>(StreetTile::South) == 4);
    CHECK(static_cast<int>(StreetTile::West) == 8);
    CHECK(static_cast<int>(StreetTile::NorthEast) == 16);
    CHECK(static_cast<int>(StreetTile::SouthEast) == 32);
    CHECK(static_cast<int>(StreetTile::SouthWest) == 64);
    CHECK(static_cast<int>(StreetTile::NorthWest) == 128);
    CHECK(static_cast<int>(StreetTile::Vertical) == 5);
    CHECK(static_cast<int>(StreetTile::Horizontal) == 10);

    CHECK(static_cast<int>(choose_street_tile(
        false, false, false, false, false, false, false, false)) == 0);
    CHECK(static_cast<int>(choose_street_tile(
        true, false, true, false, false, false, false, false)) == 5);
    CHECK(static_cast<int>(choose_street_tile(
        false, true, false, true, false, false, false, false)) == 10);
    CHECK(static_cast<int>(choose_street_tile(
        false, false, false, false, true, false, true, false)) == 80);
    CHECK(static_cast<int>(choose_street_tile(
        false, true, false, false, false, true, false, false)) == 34);
    CHECK(static_cast<int>(choose_street_tile(
        true, true, false, false, false, false, false, false)) == 3);
    CHECK(static_cast<int>(choose_street_tile(
        true, true, true, false, false, false, false, false)) == 7);
    CHECK(static_cast<int>(choose_street_tile(
        true, true, true, true, false, false, false, false)) == 15);

    for (int bits = 0; bits < 256; ++bits) {
        const bool north = (bits & 1) != 0;
        const bool east = (bits & 2) != 0;
        const bool south = (bits & 4) != 0;
        const bool west = (bits & 8) != 0;
        const bool north_east = (bits & 16) != 0;
        const bool south_east = (bits & 32) != 0;
        const bool south_west = (bits & 64) != 0;
        const bool north_west = (bits & 128) != 0;

        CHECK(static_cast<int>(choose_street_tile(
            north,
            east,
            south,
            west,
            north_east,
            south_east,
            south_west,
            north_west)) == bits);
    }
}

static const TerrainCellData& cell_at(
    const std::vector<TerrainCellData>& cells,
    std::int64_t x,
    std::int64_t z
)
{
    const std::int64_t first = min_cell_index(32);
    const std::size_t index =
        static_cast<std::size_t>(x - first)
        + static_cast<std::size_t>(z - first) * 32;

    return cells[index];
}

TEST_CASE("building pollution falls off accumulates and clears", "[game_state]")
{
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path()
        / "random_city_test_game_state_pollution";
    const std::filesystem::path models = dir / "base" / "models";

    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(models);

    {
        std::ofstream file(models / "source.lua", std::ios::binary);
        file << "return { footprint = { width = 4, depth = 4 }, "
                "pollution = 8 }";
    }

    {
        std::ofstream file(models / "source.glb", std::ios::binary);
    }

    EventBus bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;
    REQUIRE(definitions.load(lua, bus, dir));
    REQUIRE(definitions.find("base:source") != nullptr);

    GameState state;
    state.setBuildingDefinitions(definitions);
    state.initializeTerrainCells(32);

    REQUIRE(state.placeBuilding("base:source", 4, 4, 0, 0, 32, bus));

    const std::vector<TerrainCellData>& cells = state.terrainCellData();

    CHECK(cell_at(cells, 0, 0).pollution == Catch::Approx(8.0f));
    CHECK(cell_at(cells, 4, 0).pollution == Catch::Approx(7.6f));
    CHECK(cell_at(cells, 13, 0).pollution == Catch::Approx(0.4f));
    CHECK(cell_at(cells, 14, 0).pollution == Catch::Approx(0.0f));
    CHECK(cell_at(cells, -10, 0).pollution == Catch::Approx(0.4f));
    CHECK(cell_at(cells, -11, 0).pollution == Catch::Approx(0.0f));

    REQUIRE(state.placeBuilding("base:source", 4, 4, 4, 0, 32, bus));

    CHECK(cell_at(cells, 4, 0).pollution == Catch::Approx(10.0f));
    CHECK(cell_at(cells, 0, 0).pollution == Catch::Approx(10.0f));

    REQUIRE(state.removeBuildingAt(0, 0));

    CHECK(cell_at(cells, 0, 0).pollution == Catch::Approx(5.2f));

    REQUIRE(state.removeBuildingAt(4, 0));

    CHECK(cell_at(cells, 0, 0).pollution == Catch::Approx(0.0f));
    CHECK(cell_at(cells, 4, 0).pollution == Catch::Approx(0.0f));
}

static const TerrainCellData& cell_at(
    const std::vector<TerrainCellData>& cells,
    std::int64_t x,
    std::int64_t z
)
{
    const std::int64_t first = min_cell_index(32);
    const std::size_t index =
        static_cast<std::size_t>(x - first)
        + static_cast<std::size_t>(z - first) * 32;

    return cells[index];
}

TEST_CASE("building pollution falls off accumulates and clears", "[game_state]")
{
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path()
        / "random_city_test_game_state_pollution";
    const std::filesystem::path models = dir / "base" / "models";

    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(models);

    {
        std::ofstream file(models / "source.lua", std::ios::binary);
        file << "return { footprint = { width = 4, depth = 4 }, "
                "pollution = 8 }";
    }

    {
        std::ofstream file(models / "source.glb", std::ios::binary);
    }

    EventBus bus;
    sol::state lua;
    lua.open_libraries(sol::lib::base);

    BuildingDefinitions definitions;
    REQUIRE(definitions.load(lua, bus, dir));
    REQUIRE(definitions.find("base:source") != nullptr);

    GameState state;
    state.setBuildingDefinitions(definitions);
    state.initializeTerrainCells(32);

    REQUIRE(state.placeBuilding("base:source", 4, 4, 0, 0, 32, bus));

    const std::vector<TerrainCellData>& cells = state.terrainCellData();

    CHECK(cell_at(cells, 0, 0).pollution == Catch::Approx(8.0f));
    CHECK(cell_at(cells, 4, 0).pollution == Catch::Approx(7.6f));
    CHECK(cell_at(cells, 13, 0).pollution == Catch::Approx(0.4f));
    CHECK(cell_at(cells, 14, 0).pollution == Catch::Approx(0.0f));
    CHECK(cell_at(cells, -10, 0).pollution == Catch::Approx(0.4f));
    CHECK(cell_at(cells, -11, 0).pollution == Catch::Approx(0.0f));

    REQUIRE(state.placeBuilding("base:source", 4, 4, 4, 0, 32, bus));

    CHECK(cell_at(cells, 4, 0).pollution == Catch::Approx(10.0f));
    CHECK(cell_at(cells, 0, 0).pollution == Catch::Approx(10.0f));

    REQUIRE(state.removeBuildingAt(0, 0));

    CHECK(cell_at(cells, 0, 0).pollution == Catch::Approx(5.2f));

    REQUIRE(state.removeBuildingAt(4, 0));

    CHECK(cell_at(cells, 0, 0).pollution == Catch::Approx(0.0f));
    CHECK(cell_at(cells, 4, 0).pollution == Catch::Approx(0.0f));
}
