#pragma once

#include <SDL3/SDL_gpu.h>

#include "gfx/gpu_model.h"
#include "gfx/mesh_data.h"

class GFX;

class Mesh {
public:
    Mesh(GFX& gfx, const MeshData& data);
    ~Mesh();

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;

    bool valid() const;
    Uint32 indexCount() const;
    SDL_GPUBuffer* vertexBuffer() const;
    SDL_GPUBuffer* indexBuffer() const;

private:
    void release();

    SDL_GPUDevice* gpu = nullptr;
    GPUModel model{};
};
