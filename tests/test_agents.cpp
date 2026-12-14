#include <catch2/catch_test_macros.hpp>

#include <cmath>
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

TEST_CASE("agent kinds use lua facing names", "[agents]")
{
    AgentKind kind = AgentKind::Person;

    CHECK(agent_kind_from_name("person", kind));
    CHECK(kind == AgentKind::Person);
    CHECK_FALSE(agent_kind_from_name("car", kind));
    CHECK(std::string(agent_kind_name(AgentKind::Person)) == "person");
}

TEST_CASE("spawns an agent inside the terrain", "[agents]")
{
    EventBus bus;
    std::vector<std::string> logs;
    testHelperCollectLogs(bus, logs);

    GameState state;

    const bool spawned = state.spawnAgent(AgentKind::Person, 8.0, 8.0, 1024, bus);

    REQUIRE(spawned);
    REQUIRE(state.agents().size() == 1);
    CHECK(state.agents()[0].kind == AgentKind::Person);
    CHECK(state.agents()[0].cell_x == 8.0f);
    CHECK(state.agents()[0].cell_z == 8.0f);

    REQUIRE(logs.size() == 1);
    CHECK(logs[0] == "spawned person at cell (8, 8)");
}

TEST_CASE("rejects an agent outside the terrain", "[agents]")
{
    EventBus bus;
    std::vector<std::string> logs;
    testHelperCollectLogs(bus, logs);

    GameState state;

    CHECK_FALSE(state.spawnAgent(AgentKind::Person, -1.0, 0.0, 1024, bus));
    CHECK(state.agents().empty());

    CHECK_FALSE(state.spawnAgent(AgentKind::Person, 1025.0, 0.0, 1024, bus));
    CHECK(state.agents().empty());

    REQUIRE(logs.size() == 2);
    CHECK(logs[0] == "spawnAgent: position (-1, 0) is outside the terrain");
    CHECK(logs[1] == "spawnAgent: position (1025, 0) is outside the terrain");
}

TEST_CASE("agents walk towards their target", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.spawnAgent(AgentKind::Person, 32.0, 32.0, 64, bus));

    const Agent before = state.agents()[0];
    const float to_x = before.target_cell_x - before.cell_x;
    const float to_z = before.target_cell_z - before.cell_z;
    const float distance_before = std::sqrt(to_x * to_x + to_z * to_z);

    state.updateAgents(100.0, 64);

    const Agent& after = state.agents()[0];
    const float moved_x = after.target_cell_x - after.cell_x;
    const float moved_z = after.target_cell_z - after.cell_z;
    const float distance_after = std::sqrt(moved_x * moved_x + moved_z * moved_z);

    CHECK(distance_after < distance_before);
    CHECK(after.cell_x >= 0.0f);
    CHECK(after.cell_x <= 64.0f);
    CHECK(after.cell_z >= 0.0f);
    CHECK(after.cell_z <= 64.0f);
}

TEST_CASE("a zero delta leaves agents where they are", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.spawnAgent(AgentKind::Person, 32.0, 32.0, 64, bus));

    const float cell_x = state.agents()[0].cell_x;
    const float cell_z = state.agents()[0].cell_z;

    state.updateAgents(0.0, 64);

    CHECK(state.agents()[0].cell_x == cell_x);
    CHECK(state.agents()[0].cell_z == cell_z);
}

TEST_CASE("arriving at the target starts the idle timer", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.spawnAgent(AgentKind::Person, 32.0, 32.0, 64, bus));

    const float target_x = state.agents()[0].target_cell_x;
    const float target_z = state.agents()[0].target_cell_z;

    state.updateAgents(100000.0, 64);

    CHECK(state.agents()[0].cell_x == target_x);
    CHECK(state.agents()[0].cell_z == target_z);
    CHECK(state.agents()[0].idle_seconds > 0.0f);
}

TEST_CASE("agents stay inside the terrain over a long run", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.spawnAgent(AgentKind::Person, 32.0, 32.0, 64, bus));

    for (int step = 0; step < 2000; ++step) {
        state.updateAgents(1.0, 64);
    }

    for (const Agent& agent : state.agents()) {
        CHECK(agent.cell_x >= 0.0f);
        CHECK(agent.cell_x <= 64.0f);
        CHECK(agent.cell_z >= 0.0f);
        CHECK(agent.cell_z <= 64.0f);
    }
}
