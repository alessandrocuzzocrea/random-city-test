#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>

enum class AutomationInputKind {
    MouseMove,
    MouseDown,
    MouseUp,
    KeyDown,
    KeyUp,
    Text
};

enum class AutomationMouseButton {
    Left,
    Right
};

enum class AutomationKey {
    Escape,
    Enter,
    Space,
    Backspace,
    Tab,
    Grave,
    Up,
    Down,
    Left,
    Right,
    W,
    A,
    S,
    D,
    Q,
    E,
    C,
    Digit0,
    Digit1,
    Digit2,
    Digit3,
    Digit4,
    Digit5,
    Digit6,
    Digit7,
    Digit8,
    Digit9
};

struct AutomationInputEvent {
    std::uint64_t frame = 0;
    AutomationInputKind kind = AutomationInputKind::MouseMove;
    float x = 0.0f;
    float y = 0.0f;
    float xrel = 0.0f;
    float yrel = 0.0f;
    std::uint32_t buttons = 0;  // bit 0 = left, bit 1 = right, state before/at event
    AutomationMouseButton mouse_button = AutomationMouseButton::Left;
    AutomationKey key = AutomationKey::Escape;
    std::string text;
};

bool parse_automation_key(const std::string& name, AutomationKey& key);
bool parse_automation_button(const std::string& name, AutomationMouseButton& button);

class AutomationInputQueue {
public:
    void move_to(float x, float y, std::uint64_t frame);
    void button_down(AutomationMouseButton button, std::uint64_t frame);
    void button_up(AutomationMouseButton button, std::uint64_t frame);
    // Schedules move at frame, button down at frame + 1, button up at frame + 2.
    void click(float x, float y, AutomationMouseButton button, std::uint64_t frame);
    void key_down(AutomationKey key, std::uint64_t frame);
    void key_up(AutomationKey key, std::uint64_t frame);
    // Schedules key down at frame, key up at frame + 1.
    void key_tap(AutomationKey key, std::uint64_t frame);
    void type_text(const std::string& text, std::uint64_t frame);
    // Calls emit for every due event in (frame, insertion sequence) order and removes them.
    // Updates tracked mouse position and button bits as events are emitted; fills xrel/yrel/buttons.
    void emit_due(
        std::uint64_t frame,
        const std::function<void(const AutomationInputEvent&)>& emit
    );
    void clear();
    float mouse_x() const;   // last emitted mouse position; initial value 0.0f
    float mouse_y() const;

private:
    void schedule(std::uint64_t frame, AutomationInputEvent event);

    std::map<std::pair<std::uint64_t, std::uint64_t>, AutomationInputEvent> pending;
    std::uint64_t next_sequence = 0;
    float current_mouse_x = 0.0f;
    float current_mouse_y = 0.0f;
    std::uint32_t current_buttons = 0;
};
