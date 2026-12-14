#pragma once

class CameraController;
struct EngineState;
class EventBus;
class GameState;
class UiStateMachine;

struct UiContext {
    CameraController& cameras;
    GameState& game_state;
    EngineState& engine_state;
    EventBus& event_bus;
    float cell_size = 1.0f;
    UiStateMachine* fsm = nullptr;
};
