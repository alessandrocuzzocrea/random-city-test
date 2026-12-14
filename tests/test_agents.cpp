#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>
#include <vector>

#include "events/event_bus.h"
#include "events/events.h"
#include "game/game_state.h"
#include "game/navigation.h"

static void testHelperCollectLogs(EventBus& event_bus, std::vector<std::string>& logs)
{
    event_bus.subscribe([&logs](const Event& event) {
        const LogMessage* log_message = dynamic_cast<const LogMessage*>(&event);

        if (log_message != nullptr) {
            logs.push_back(log_message->message);
        }
    });
}

// Runs whole game seconds until the agent is in `wanted`.
static bool testHelperRunUntilState(GameState& state, AgentState wanted, int max_ticks)
{
    for (int tick = 0; tick < max_ticks; ++tick) {
        if (state.agents()[0].state == wanted) {
            return true;
        }

        state.updateAgents(1.0, 64);
    }

    return state.agents()[0].state == wanted;
}

TEST_CASE("agent kinds use lua facing names", "[agents]")
{
    AgentKind kind = AgentKind::Person;

    CHECK(agent_kind_from_name("person", kind));
    CHECK(kind == AgentKind::Person);
    CHECK_FALSE(agent_kind_from_name("car", kind));
    CHECK(std::string(agent_kind_name(AgentKind::Person)) == "person");
}

TEST_CASE("need names and priorities match the table", "[agents]")
{
    const std::string expected_names[kAgentNeedCount] = {
        "hunger",
        "energy",
        "bladder",
        "hygiene",
        "social",
        "fun",
        "comfort",
        "stress",
        "safety",
        "convenience",
    };

    for (std::size_t i = 0; i < kAgentNeedCount; ++i) {
        const AgentNeed need = static_cast<AgentNeed>(i);
        const NeedPriority expected_priority = i < 6
            ? NeedPriority::Essential
            : NeedPriority::High;

        CHECK(std::string(agent_need_name(need)) == expected_names[i]);
        CHECK(agent_need_priority(need) == expected_priority);
    }
}

TEST_CASE("need thresholds and state labels match the UI", "[agents]")
{
    CHECK(agent_need_threshold(NeedPriority::Essential) == 60.0f);
    CHECK(agent_need_threshold(NeedPriority::High) == 80.0f);

    CHECK(std::string(agent_state_name(AgentState::Idle)) == "Idle");
    CHECK(std::string(agent_state_name(AgentState::Wander)) == "Wandering");
    CHECK(std::string(agent_state_name(AgentState::Train)) == "Training");
    CHECK(std::string(agent_state_name(AgentState::SeekNeed))
        == "Seeking needs");
}

TEST_CASE("attribute names match the enum", "[agents]")
{
    const std::string expected[kAgentAttributeCount] = {
        "strength",
        "dexterity",
        "constitution",
        "intelligence",
        "wisdom",
        "charisma",
    };

    for (std::size_t i = 0; i < kAgentAttributeCount; ++i) {
        CHECK(std::string(agent_attribute_name(static_cast<AgentAttribute>(i)))
            == expected[i]);
    }
}

TEST_CASE("spawns an agent inside the terrain", "[agents]")
{
    EventBus bus;
    std::vector<std::string> logs;
    testHelperCollectLogs(bus, logs);

    GameState state;

    const bool spawned = state.spawnAgent(AgentKind::Person, -8.0, -8.0, 1024, bus);

    REQUIRE(spawned);
    REQUIRE(state.agents().size() == 1);
    CHECK(state.agents()[0].kind == AgentKind::Person);
    CHECK(state.agents()[0].cell_x == -8.0f);
    CHECK(state.agents()[0].cell_z == -8.0f);
    CHECK(state.agents()[0].state == AgentState::Idle);
    CHECK(state.agents()[0].duration >= 30.0f);
    CHECK(state.agents()[0].duration <= 120.0f);

    for (std::size_t i = 0; i < kAgentNeedCount; ++i) {
        CHECK(state.agents()[0].needs[i] == 0.0f);
    }

    for (std::size_t i = 0; i < kAgentAttributeCount; ++i) {
        CHECK(state.agents()[0].attributes[i] == 0.0f);
    }

    REQUIRE(logs.size() == 1);
    CHECK(logs[0] == "spawned person at cell (-8, -8)");

    CHECK(state.agents()[0].id != kNoId);
    CHECK(state.agents()[0].group_id != kNoId);
    REQUIRE(state.groups().size() == 1);
    CHECK(state.groups()[0].id == state.agents()[0].group_id);
    REQUIRE(state.groups()[0].members.size() == 1);
    CHECK(state.groups()[0].members[0] == state.agents()[0].id);
    CHECK(group_housing_status(state.groups()[0])
        == HousingStatus::Homeless);

    REQUIRE(state.spawnAgent(AgentKind::Person, 12.0, 12.0, 1024, bus));

    REQUIRE(state.agents().size() == 2);
    REQUIRE(state.groups().size() == 2);
    CHECK(state.groups()[0].id != state.groups()[1].id);
    CHECK(state.groups()[0].id != kNoId);
    CHECK(state.groups()[1].id != kNoId);
    CHECK(state.groups()[0].id == state.agents()[0].group_id);
    CHECK(state.groups()[1].id == state.agents()[1].group_id);
    REQUIRE(state.groups()[0].members.size() == 1);
    CHECK(state.groups()[0].members[0] == state.agents()[0].id);
    REQUIRE(state.groups()[1].members.size() == 1);
    CHECK(state.groups()[1].members[0] == state.agents()[1].id);
    CHECK(state.agents()[0].id != state.agents()[1].id);
}

TEST_CASE("group housing status follows the home building link", "[agents]")
{
    Group group;
    CHECK(group_housing_status(group) == HousingStatus::Homeless);

    group.home_building_id = 7;
    CHECK(group_housing_status(group) == HousingStatus::Housed);
}

TEST_CASE("spawning into a group houses its members in the group's building", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.placeBuilding("house_1", 10, 10, -5, -5, 1024, bus));

    const BuildingId home_id = state.buildingPlacements()[0].id;
    REQUIRE(home_id != kNoId);
    CHECK(state.createGroup(999) == kNoId);

    const GroupId group_id = state.createGroup(home_id);
    REQUIRE(group_id != kNoId);

    for (int i = 0; i < 4; ++i) {
        REQUIRE(state.spawnAgentInGroup(
            AgentKind::Person, -3.0 + i * 2.0, -9.0, 1024, group_id, bus));
    }

    REQUIRE(state.agents().size() == 4);
    REQUIRE(state.groups().size() == 1);
    CHECK(state.groups()[0].id == group_id);
    CHECK(state.groups()[0].members.size() == 4);
    CHECK(state.groups()[0].home_building_id == home_id);
    CHECK(group_housing_status(state.groups()[0]) == HousingStatus::Housed);
    CHECK(state.buildingPlacements()[0].current_occupancy == 4);

    for (const Agent& agent : state.agents()) {
        CHECK(agent.group_id == group_id);
    }

    CHECK_FALSE(state.spawnAgentInGroup(
        AgentKind::Person, -3.0, -9.0, 1024, kNoId, bus));
    CHECK_FALSE(state.spawnAgentInGroup(
        AgentKind::Person, -3.0, -9.0, 1024, 999, bus));
    CHECK(state.agents().size() == 4);
    CHECK(state.groups()[0].members.size() == 4);
    CHECK(state.buildingPlacements()[0].current_occupancy == 4);
}

TEST_CASE("rejects an agent outside the terrain", "[agents]")
{
    EventBus bus;
    std::vector<std::string> logs;
    testHelperCollectLogs(bus, logs);

    GameState state;

    CHECK_FALSE(state.spawnAgent(AgentKind::Person, -513.0, 0.0, 1024, bus));
    CHECK(state.agents().empty());

    CHECK_FALSE(state.spawnAgent(AgentKind::Person, 513.0, 0.0, 1024, bus));
    CHECK(state.agents().empty());

    REQUIRE(logs.size() == 2);
    CHECK(logs[0] == "spawnAgent: position (-513, 0) is outside the terrain");
    CHECK(logs[1] == "spawnAgent: position (513, 0) is outside the terrain");
}

TEST_CASE("needs rise with game time and stop at 100", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.spawnAgent(AgentKind::Person, 0.0, 0.0, 64, bus));

    state.updateAgents(100.0, 64);

    CHECK(state.agents()[0].needs[static_cast<std::size_t>(AgentNeed::Hunger)]
        == Catch::Approx(1.0f).epsilon(0.001));
    CHECK(state.agents()[0].needs[static_cast<std::size_t>(AgentNeed::Comfort)]
        == Catch::Approx(0.5f).epsilon(0.001));

    state.updateAgents(20000.0, 64);

    for (std::size_t i = 0; i < kAgentNeedCount; ++i) {
        CHECK(state.agents()[0].needs[i] == Catch::Approx(100.0f));
    }
}

TEST_CASE("agents walk towards their target", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.spawnAgent(AgentKind::Person, 0.0, 0.0, 64, bus));
    REQUIRE(testHelperRunUntilState(state, AgentState::Wander, 2000));

    const Agent before = state.agents()[0];
    const float distance_before =
        std::abs(before.target_cell_x - before.cell_x)
        + std::abs(before.target_cell_z - before.cell_z);

    state.updateAgents(1.0, 64);

    const Agent& after = state.agents()[0];
    const float distance_after =
        std::abs(after.target_cell_x - after.cell_x)
        + std::abs(after.target_cell_z - after.cell_z);

    CHECK((after.cell_x != before.cell_x || after.cell_z != before.cell_z));
    CHECK(distance_after <= distance_before + 0.0001f);
    CHECK(after.cell_x >= -32.0f);
    CHECK(after.cell_x <= 32.0f);
    CHECK(after.cell_z >= -32.0f);
    CHECK(after.cell_z <= 32.0f);
}

TEST_CASE("agents never enter building footprints", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.placeBuilding("house_1", 16, 16, -8, -8, 64, bus));

    REQUIRE(state.spawnAgent(AgentKind::Person, -12.0, 0.0, 64, bus));
    REQUIRE(state.spawnAgent(AgentKind::Person, 12.0, 0.0, 64, bus));
    REQUIRE(state.spawnAgent(AgentKind::Person, 0.0, -12.0, 64, bus));
    REQUIRE(state.spawnAgent(AgentKind::Person, 0.0, 12.0, 64, bus));

    for (int step = 0; step < 3000; ++step) {
        state.updateAgents(1.0, 64);

        for (const Agent& agent : state.agents()) {
            REQUIRE(agent.cell_x >= -32.0f);
            REQUIRE(agent.cell_x <= 32.0f);
            REQUIRE(agent.cell_z >= -32.0f);
            REQUIRE(agent.cell_z <= 32.0f);

            const int cell_x = static_cast<int>(std::floor(agent.cell_x));
            const int cell_z = static_cast<int>(std::floor(agent.cell_z));

            CHECK(cell_x >= -32);
            CHECK(cell_x < 32);
            CHECK(cell_z >= -32);
            CHECK(cell_z < 32);
            CHECK_FALSE(cell_in_building_footprint(
                state.buildingPlacements(), cell_x, cell_z));
        }
    }
}

TEST_CASE("a zero delta leaves agents where they are", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.spawnAgent(AgentKind::Person, 0.0, 0.0, 64, bus));

    const float cell_x = state.agents()[0].cell_x;
    const float cell_z = state.agents()[0].cell_z;
    const AgentState agent_state = state.agents()[0].state;
    const float state_seconds = state.agents()[0].state_seconds;

    state.updateAgents(0.0, 64);

    CHECK(state.agents()[0].cell_x == cell_x);
    CHECK(state.agents()[0].cell_z == cell_z);
    CHECK(state.agents()[0].state == agent_state);
    CHECK(state.agents()[0].state_seconds == state_seconds);
}

TEST_CASE("arriving at the target starts the idle timer", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.spawnAgent(AgentKind::Person, 0.0, 0.0, 64, bus));
    REQUIRE(testHelperRunUntilState(state, AgentState::Wander, 2000));

    const float target_x = state.agents()[0].target_cell_x;
    const float target_z = state.agents()[0].target_cell_z;

    // 1000 game seconds walks 25 cells: more than the 12 cell maximum hop.
    state.updateAgents(1000.0, 64);

    CHECK(state.agents()[0].state == AgentState::Idle);
    CHECK(state.agents()[0].cell_x == target_x);
    CHECK(state.agents()[0].cell_z == target_z);
    CHECK(state.agents()[0].state_seconds == 0.0f);
    CHECK(state.agents()[0].duration >= 30.0f);
    CHECK(state.agents()[0].duration <= 120.0f);
}

TEST_CASE("training raises one attribute from zero", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.spawnAgent(AgentKind::Person, 0.0, 0.0, 64, bus));
    REQUIRE(testHelperRunUntilState(state, AgentState::Train, 4000));

    const std::size_t trained = state.agents()[0].training_attribute;

    REQUIRE(trained < kAgentAttributeCount);
    CHECK(state.agents()[0].attributes[trained] == 0.0f);

    state.updateAgents(1.0, 64);

    CHECK(state.agents()[0].attributes[trained]
        == Catch::Approx(0.0001f).epsilon(0.001));

    for (std::size_t i = 0; i < kAgentAttributeCount; ++i) {
        if (i != trained) {
            CHECK(state.agents()[0].attributes[i] == 0.0f);
        }
    }
}

TEST_CASE("a training session ends when its duration runs out", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.spawnAgent(AgentKind::Person, 0.0, 0.0, 64, bus));
    REQUIRE(testHelperRunUntilState(state, AgentState::Train, 4000));

    const std::size_t trained = state.agents()[0].training_attribute;
    const int expected_ticks = static_cast<int>(
        std::ceil(state.agents()[0].duration));

    int train_ticks = 0;

    while (train_ticks < 1000 && state.agents()[0].state == AgentState::Train) {
        ++train_ticks;
        state.updateAgents(1.0, 64);
    }

    // needs stay below every threshold for a whole session this early, so the
    // session ends on its own timer: duration seconds, rounded up.
    CHECK(train_ticks == expected_ticks);
    CHECK(state.agents()[0].state == AgentState::Idle);
    CHECK(state.agents()[0].state_seconds == 0.0f);
    CHECK(state.agents()[0].attributes[trained]
        == Catch::Approx(0.0001f * static_cast<float>(train_ticks))
            .epsilon(0.001));
}

TEST_CASE("a long tick clamps a trained attribute at 1", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.spawnAgent(AgentKind::Person, 0.0, 0.0, 64, bus));
    REQUIRE(testHelperRunUntilState(state, AgentState::Train, 4000));

    const std::size_t trained = state.agents()[0].training_attribute;

    // 20000 game seconds of training at 0.0001 per game second: 2, clamped.
    state.updateAgents(20000.0, 64);

    CHECK(state.agents()[0].attributes[trained] == 1.0f);
    CHECK(state.agents()[0].state == AgentState::Idle);
}

TEST_CASE("essential needs demand attention before high needs do", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.spawnAgent(AgentKind::Person, 0.0, 0.0, 64, bus));

    int tick = 0;

    while (tick < 10000 && state.agents()[0].state != AgentState::SeekNeed) {
        ++tick;
        state.updateAgents(1.0, 64);
    }

    // Hunger crosses 60 at 6000 game seconds; the seek waits for the next
    // idle expiry, so allow one activity cycle of slack.
    REQUIRE(state.agents()[0].state == AgentState::SeekNeed);
    CHECK(tick >= 5900);
    CHECK(tick < 7000);
    CHECK(state.agents()[0].needs[static_cast<std::size_t>(AgentNeed::Hunger)]
        >= 60.0f);
    CHECK(state.agents()[0].needs[static_cast<std::size_t>(AgentNeed::Comfort)]
        < 80.0f);
}

TEST_CASE("agents stay inside the terrain over a long run", "[agents]")
{
    EventBus bus;
    GameState state;

    REQUIRE(state.spawnAgent(AgentKind::Person, 0.0, 0.0, 64, bus));

    for (int step = 0; step < 2000; ++step) {
        state.updateAgents(1.0, 64);
    }

    for (const Agent& agent : state.agents()) {
        CHECK(agent.cell_x >= -32.0f);
        CHECK(agent.cell_x <= 32.0f);
        CHECK(agent.cell_z >= -32.0f);
        CHECK(agent.cell_z <= 32.0f);

        for (std::size_t i = 0; i < kAgentNeedCount; ++i) {
            CHECK(agent.needs[i] >= 0.0f);
            CHECK(agent.needs[i] <= 100.0f);
        }

        for (std::size_t i = 0; i < kAgentAttributeCount; ++i) {
            CHECK(agent.attributes[i] >= 0.0f);
            CHECK(agent.attributes[i] <= 1.0f);
        }
    }
}

