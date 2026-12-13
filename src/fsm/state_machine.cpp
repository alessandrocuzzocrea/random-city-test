#include "fsm/state_machine.h"

StateMachine::~StateMachine() = default;

void StateMachine::push(std::unique_ptr<State> state)
{
    stack.push_back(std::move(state));
    stack.back()->on_enter();
}

void StateMachine::pop()
{
    if (stack.empty()) {
        return;
    }

    stack.back()->on_exit();
    stack.pop_back();

    if (!stack.empty()) {
        stack.back()->on_enter();
    }
}

void StateMachine::replace_top(std::unique_ptr<State> state)
{
    if (stack.empty()) {
        push(std::move(state));
        return;
    }

    stack.back()->on_exit();
    stack.back() = std::move(state);
    stack.back()->on_enter();
}

State& StateMachine::top()
{
    return *stack.back();
}

const State& StateMachine::top() const
{
    return *stack.back();
}

bool StateMachine::empty() const
{
    return stack.empty();
}

std::size_t StateMachine::size() const
{
    return stack.size();
}
