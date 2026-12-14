#pragma once

#include <SDL3/SDL_gpu.h>

#include "gfx/mesh.h"

class GFX;

SDL_GPUGraphicsPipeline* createRenderPipeline(
    GFX& gfx,
    const char* vertex_path,
    const char* fragment_path,
    SDL_GPUPrimitiveType primitive_type,
    SDL_GPUCullMode cull_mode,
    bool depth_write,
    SDL_GPUTextureFormat color_format,
    SDL_GPUTextureFormat depth_format,
    bool alpha_blend = false,
    Uint32 fragment_samplers = 0
);

void bindMesh(SDL_GPURenderPass* pass, const Mesh& mesh);
