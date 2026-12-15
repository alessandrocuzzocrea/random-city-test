#pragma once

#include <SDL3/SDL_gpu.h>
#include <glm/glm.hpp>

#include "gfx/mesh.h"

class GFX;

class Axes {
public:
    Axes(
        GFX& gfx,
        SDL_GPUTextureFormat color_format,
        SDL_GPUTextureFormat depth_format
    );
    ~Axes();

    Axes(const Axes&) = delete;
    Axes& operator=(const Axes&) = delete;
    Axes(Axes&&) = delete;
    Axes& operator=(Axes&&) = delete;

    bool valid() const;

    void draw(SDL_GPURenderPass* pass) const;

    static glm::vec3 x_label_position();
    static glm::vec3 y_label_position();
    static glm::vec3 z_label_position();

private:
    static MeshData build_axis_mesh();

    SDL_GPUDevice* gpu = nullptr;
    Mesh mesh;
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
};
