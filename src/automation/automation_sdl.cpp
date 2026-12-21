#include "automation/automation_sdl.h"

#include <iostream>

namespace
{
SDL_Scancode scancode_for_key(AutomationKey key)
{
    switch (key) {
    case AutomationKey::Escape:
        return SDL_SCANCODE_ESCAPE;
    case AutomationKey::Enter:
        return SDL_SCANCODE_RETURN;
    case AutomationKey::Space:
        return SDL_SCANCODE_SPACE;
    case AutomationKey::Backspace:
        return SDL_SCANCODE_BACKSPACE;
    case AutomationKey::Tab:
        return SDL_SCANCODE_TAB;
    case AutomationKey::Grave:
        return SDL_SCANCODE_GRAVE;
    case AutomationKey::Up:
        return SDL_SCANCODE_UP;
    case AutomationKey::Down:
        return SDL_SCANCODE_DOWN;
    case AutomationKey::Left:
        return SDL_SCANCODE_LEFT;
    case AutomationKey::Right:
        return SDL_SCANCODE_RIGHT;
    case AutomationKey::W:
        return SDL_SCANCODE_W;
    case AutomationKey::A:
        return SDL_SCANCODE_A;
    case AutomationKey::S:
        return SDL_SCANCODE_S;
    case AutomationKey::D:
        return SDL_SCANCODE_D;
    case AutomationKey::Q:
        return SDL_SCANCODE_Q;
    case AutomationKey::E:
        return SDL_SCANCODE_E;
    case AutomationKey::C:
        return SDL_SCANCODE_C;
    case AutomationKey::Digit0:
        return SDL_SCANCODE_0;
    case AutomationKey::Digit1:
        return SDL_SCANCODE_1;
    case AutomationKey::Digit2:
        return SDL_SCANCODE_2;
    case AutomationKey::Digit3:
        return SDL_SCANCODE_3;
    case AutomationKey::Digit4:
        return SDL_SCANCODE_4;
    case AutomationKey::Digit5:
        return SDL_SCANCODE_5;
    case AutomationKey::Digit6:
        return SDL_SCANCODE_6;
    case AutomationKey::Digit7:
        return SDL_SCANCODE_7;
    case AutomationKey::Digit8:
        return SDL_SCANCODE_8;
    case AutomationKey::Digit9:
        return SDL_SCANCODE_9;
    default:
        return SDL_SCANCODE_UNKNOWN;
    }
}
}

void apply_automation_input_events(
    AutomationInputQueue& queue,
    SDL_WindowID window_id,
    std::uint64_t frame
)
{
    queue.emit_due(frame, [window_id](const AutomationInputEvent& event) {
        SDL_Event sdl_event;
        SDL_zero(sdl_event);

        switch (event.kind) {
        case AutomationInputKind::MouseMove:
            sdl_event.type = SDL_EVENT_MOUSE_MOTION;
            sdl_event.motion.windowID = window_id;
            sdl_event.motion.x = event.x;
            sdl_event.motion.y = event.y;
            sdl_event.motion.xrel = event.xrel;
            sdl_event.motion.yrel = event.yrel;
            sdl_event.motion.state =
                (event.buttons & 1u ? SDL_BUTTON_LMASK : 0u)
                | (event.buttons & 2u ? SDL_BUTTON_RMASK : 0u);
            break;

        case AutomationInputKind::MouseDown:
        case AutomationInputKind::MouseUp:
            sdl_event.type = event.kind == AutomationInputKind::MouseDown
                ? SDL_EVENT_MOUSE_BUTTON_DOWN
                : SDL_EVENT_MOUSE_BUTTON_UP;
            sdl_event.button.windowID = window_id;
            sdl_event.button.which = 0;
            sdl_event.button.button =
                event.mouse_button == AutomationMouseButton::Left
                    ? SDL_BUTTON_LEFT
                    : SDL_BUTTON_RIGHT;
            sdl_event.button.down =
                event.kind == AutomationInputKind::MouseDown;
            sdl_event.button.clicks = 1;
            sdl_event.button.x = event.x;
            sdl_event.button.y = event.y;
            break;

        case AutomationInputKind::KeyDown:
        case AutomationInputKind::KeyUp: {
            sdl_event.type = event.kind == AutomationInputKind::KeyDown
                ? SDL_EVENT_KEY_DOWN
                : SDL_EVENT_KEY_UP;
            sdl_event.key.windowID = window_id;
            sdl_event.key.which = 0;
            const SDL_Scancode scancode = scancode_for_key(event.key);
            sdl_event.key.scancode = scancode;
            sdl_event.key.key = SDL_GetKeyFromScancode(
                scancode,
                SDL_KMOD_NONE,
                true
            );
            sdl_event.key.mod = SDL_KMOD_NONE;
            sdl_event.key.down = event.kind == AutomationInputKind::KeyDown;
            sdl_event.key.repeat = false;
            break;
        }

        case AutomationInputKind::Text:
            sdl_event.type = SDL_EVENT_TEXT_INPUT;
            sdl_event.text.windowID = window_id;
            sdl_event.text.text = event.text.c_str();
            break;
        }

        if (!SDL_PushEvent(&sdl_event)) {
            std::cerr << "SDL_PushEvent failed: " << SDL_GetError() << '\n';
        }
    });
}
