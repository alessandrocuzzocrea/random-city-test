#pragma once

#include <SDL3/SDL_gpu.h>

struct GPUModel {
    SDL_GPUBuffer* vertex_buffer = nullptr;
    SDL_GPUBuffer* index_buffer = nullptr;
    Uint32 index_count = 0;
};
