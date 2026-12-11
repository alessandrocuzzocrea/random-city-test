#pragma once

#include <SDL3/SDL_gpu.h>

#include "gfx/gpu_model.h"
#include "gfx/mesh_data.h"

struct aiMesh;

class GFX {
public:
    explicit GFX(SDL_GPUDevice* gpu) : gpu(gpu) {}

    SDL_GPUShader* load_shader(
        const char* path,
        SDL_GPUShaderStage stage,
        Uint32 num_uniform_buffers
    );

    bool uploadMesh(const MeshData& mesh, GPUModel& model);

    static MeshData extractMesh(const aiMesh* mesh);

private:
    SDL_GPUDevice* gpu;
};
