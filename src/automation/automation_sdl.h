#pragma once

#include <cstdint>

#include <SDL3/SDL.h>

#include "automation/automation_input.h"

void apply_automation_input_events(
    AutomationInputQueue& queue,
    SDL_WindowID window_id,
    std::uint64_t frame
);
