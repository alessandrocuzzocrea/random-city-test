#pragma once

#include <memory>
#include <vector>

class State {
public:
    virtual ~State() = default;

    virtual void on_enter() {}
    virtual void on_exit() {}
};

class StateMachine {
public:
    StateMachine() = default;
    ~StateMachine();

    StateMachine(const StateMachine&) = delete;
    StateMachine& operator=(const StateMachine&) = delete;

    void push(std::unique_ptr<State> state);
    void pop();
    void replace_top(std::unique_ptr<State> state);

    State& top();
    const State& top() const;
    bool empty() const;
    std::size_t size() const;

private:
    std::vector<std::unique_ptr<State>> stack;
};
