#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "fsm/state_machine.h"

namespace {

class RecordingTestState : public State {
public:
    RecordingTestState(std::vector<std::string>& log, std::string label)
        : log(log), label(std::move(label))
    {
    }

    void on_enter() override { log.push_back(label + " enter"); }
    void on_exit() override { log.push_back(label + " exit"); }

private:
    std::vector<std::string>& log;
    std::string label;
};

}  // namespace

TEST_CASE("StateMachine starts empty", "[fsm]")
{
    StateMachine fsm;

    CHECK(fsm.empty());
    CHECK(fsm.size() == 0);
}

TEST_CASE("StateMachine push enters and pop exits then re-enters", "[fsm]")
{
    StateMachine fsm;
    std::vector<std::string> log;

    fsm.push(std::make_unique<RecordingTestState>(log, "a"));
    REQUIRE(fsm.size() == 1);

    fsm.push(std::make_unique<RecordingTestState>(log, "b"));
    REQUIRE(fsm.size() == 2);

    fsm.pop();
    CHECK(log == std::vector<std::string>{
        "a enter", "b enter", "b exit", "a enter"
    });
    REQUIRE(fsm.size() == 1);

    fsm.pop();
    CHECK(log == std::vector<std::string>{
        "a enter", "b enter", "b exit", "a enter", "a exit"
    });
    CHECK(fsm.empty());
}

TEST_CASE("StateMachine replace_top swaps only the top", "[fsm]")
{
    StateMachine fsm;
    std::vector<std::string> log;

    fsm.push(std::make_unique<RecordingTestState>(log, "a"));
    fsm.push(std::make_unique<RecordingTestState>(log, "b"));
    fsm.replace_top(std::make_unique<RecordingTestState>(log, "c"));

    CHECK(log == std::vector<std::string>{
        "a enter", "b enter", "b exit", "c enter"
    });
    REQUIRE(fsm.size() == 2);

    fsm.pop();
    CHECK(log.back() == "a enter");
    REQUIRE(fsm.size() == 1);
}

TEST_CASE("StateMachine pop on an empty stack does nothing", "[fsm]")
{
    StateMachine fsm;

    CHECK_NOTHROW(fsm.pop());
    CHECK(fsm.empty());
}
