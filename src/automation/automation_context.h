#pragma once

#include <cstdint>
#include <string>

class AutomationInputQueue;
class BuildingDefinitions;
class CameraController;
class EventBus;
class GameState;
class InspectorPanel;
class Simulation;
class UiAutomationRegistry;
class UiStateMachine;
struct EngineState;

struct AutomationContext {
    EventBus& event_bus;
    GameState& game_state;
    BuildingDefinitions& definitions;
    EngineState& engine_state;
    Simulation& simulation;
    CameraController& camera;
    UiStateMachine& ui;
    InspectorPanel& inspector;
    AutomationInputQueue& input;
    UiAutomationRegistry& ui_registry;
    std::uint64_t frame = 0;          // completed rendered frames
    float display_w = 0.0f;           // ImGui DisplaySize
    float display_h = 0.0f;
    bool screenshot_requested = false;
    std::string screenshot_path;
    bool screenshot_finished = false;
    bool screenshot_ok = false;
    std::uint32_t screenshot_width = 0;
    std::uint32_t screenshot_height = 0;
    std::string screenshot_error;
};
