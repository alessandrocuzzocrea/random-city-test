#pragma once

class Camera;
struct EngineState;
class EventBus;
class GameState;
class UiStateMachine;

struct UiContext {
    Camera& camera;
    GameState& game_state;
    EngineState& engine_state;
    EventBus& event_bus;
    float cell_size = 1.0f;
    UiStateMachine* fsm = nullptr;
};
