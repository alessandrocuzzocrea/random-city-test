#include "automation/automation_input.h"

#include <cctype>
#include <string>
#include <utility>

namespace
{
std::string lowercase(const std::string& text)
{
    std::string result = text;

    for (char& character : result) {
        character = static_cast<char>(
            std::tolower(static_cast<unsigned char>(character)));
    }

    return result;
}

std::uint32_t button_bit(AutomationMouseButton button)
{
    return button == AutomationMouseButton::Left ? 1u : 2u;
}
}

bool parse_automation_key(const std::string& name, AutomationKey& key)
{
    const std::string lowered = lowercase(name);

    if (lowered == "escape" || lowered == "esc") {
        key = AutomationKey::Escape;
        return true;
    }
    if (lowered == "enter" || lowered == "return") {
        key = AutomationKey::Enter;
        return true;
    }
    if (lowered == "space") {
        key = AutomationKey::Space;
        return true;
    }
    if (lowered == "backspace") {
        key = AutomationKey::Backspace;
        return true;
    }
    if (lowered == "tab") {
        key = AutomationKey::Tab;
        return true;
    }
    if (lowered == "grave") {
        key = AutomationKey::Grave;
        return true;
    }
    if (lowered == "up") {
        key = AutomationKey::Up;
        return true;
    }
    if (lowered == "down") {
        key = AutomationKey::Down;
        return true;
    }
    if (lowered == "left") {
        key = AutomationKey::Left;
        return true;
    }
    if (lowered == "right") {
        key = AutomationKey::Right;
        return true;
    }

    if (lowered.size() == 1) {
        switch (lowered[0]) {
        case 'w':
            key = AutomationKey::W;
            return true;
        case 'a':
            key = AutomationKey::A;
            return true;
        case 's':
            key = AutomationKey::S;
            return true;
        case 'd':
            key = AutomationKey::D;
            return true;
        case 'q':
            key = AutomationKey::Q;
            return true;
        case 'e':
            key = AutomationKey::E;
            return true;
        case 'c':
            key = AutomationKey::C;
            return true;
        case '0':
            key = AutomationKey::Digit0;
            return true;
        case '1':
            key = AutomationKey::Digit1;
            return true;
        case '2':
            key = AutomationKey::Digit2;
            return true;
        case '3':
            key = AutomationKey::Digit3;
            return true;
        case '4':
            key = AutomationKey::Digit4;
            return true;
        case '5':
            key = AutomationKey::Digit5;
            return true;
        case '6':
            key = AutomationKey::Digit6;
            return true;
        case '7':
            key = AutomationKey::Digit7;
            return true;
        case '8':
            key = AutomationKey::Digit8;
            return true;
        case '9':
            key = AutomationKey::Digit9;
            return true;
        default:
            return false;
        }
    }

    return false;
}

bool parse_automation_button(const std::string& name, AutomationMouseButton& button)
{
    if (name == "left") {
        button = AutomationMouseButton::Left;
        return true;
    }
    if (name == "right") {
        button = AutomationMouseButton::Right;
        return true;
    }

    return false;
}

void AutomationInputQueue::schedule(std::uint64_t frame, AutomationInputEvent event)
{
    event.frame = frame;
    pending.emplace(std::make_pair(frame, next_sequence), std::move(event));
    ++next_sequence;
}

void AutomationInputQueue::move_to(float x, float y, std::uint64_t frame)
{
    AutomationInputEvent event;
    event.kind = AutomationInputKind::MouseMove;
    event.x = x;
    event.y = y;
    schedule(frame, std::move(event));
}

void AutomationInputQueue::button_down(
    AutomationMouseButton button,
    std::uint64_t frame
)
{
    AutomationInputEvent event;
    event.kind = AutomationInputKind::MouseDown;
    event.mouse_button = button;
    schedule(frame, std::move(event));
}

void AutomationInputQueue::button_up(
    AutomationMouseButton button,
    std::uint64_t frame
)
{
    AutomationInputEvent event;
    event.kind = AutomationInputKind::MouseUp;
    event.mouse_button = button;
    schedule(frame, std::move(event));
}

void AutomationInputQueue::click(
    float x,
    float y,
    AutomationMouseButton button,
    std::uint64_t frame
)
{
    move_to(x, y, frame);
    button_down(button, frame + 1);
    button_up(button, frame + 2);
}

void AutomationInputQueue::key_down(AutomationKey key, std::uint64_t frame)
{
    AutomationInputEvent event;
    event.kind = AutomationInputKind::KeyDown;
    event.key = key;
    schedule(frame, std::move(event));
}

void AutomationInputQueue::key_up(AutomationKey key, std::uint64_t frame)
{
    AutomationInputEvent event;
    event.kind = AutomationInputKind::KeyUp;
    event.key = key;
    schedule(frame, std::move(event));
}

void AutomationInputQueue::key_tap(AutomationKey key, std::uint64_t frame)
{
    key_down(key, frame);
    key_up(key, frame + 1);
}

void AutomationInputQueue::type_text(const std::string& text, std::uint64_t frame)
{
    AutomationInputEvent event;
    event.kind = AutomationInputKind::Text;
    event.text = text;
    schedule(frame, std::move(event));
}

void AutomationInputQueue::emit_due(
    std::uint64_t frame,
    const std::function<void(const AutomationInputEvent&)>& emit
)
{
    while (!pending.empty() && pending.begin()->first.first <= frame) {
        AutomationInputEvent event = pending.begin()->second;
        pending.erase(pending.begin());

        if (event.kind == AutomationInputKind::MouseMove) {
            event.xrel = event.x - current_mouse_x;
            event.yrel = event.y - current_mouse_y;
            event.buttons = current_buttons;
            current_mouse_x = event.x;
            current_mouse_y = event.y;
        } else {
            event.x = current_mouse_x;
            event.y = current_mouse_y;

            if (event.kind == AutomationInputKind::MouseDown) {
                current_buttons |= button_bit(event.mouse_button);
            } else if (event.kind == AutomationInputKind::MouseUp) {
                current_buttons &= ~button_bit(event.mouse_button);
            }

            event.buttons = current_buttons;
        }

        emit(event);
    }
}

void AutomationInputQueue::clear()
{
    pending.clear();
    next_sequence = 0;
    current_mouse_x = 0.0f;
    current_mouse_y = 0.0f;
    current_buttons = 0;
}

float AutomationInputQueue::mouse_x() const
{
    return current_mouse_x;
}

float AutomationInputQueue::mouse_y() const
{
    return current_mouse_y;
}
