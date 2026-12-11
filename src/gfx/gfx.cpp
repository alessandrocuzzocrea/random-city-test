#include "gfx/gfx.h"

#include <iostream>

#include <SDL3/SDL.h>

#include <assimp/scene.h>

SDL_GPUShader* GFX::load_shader(
    const char* path,
    SDL_GPUShaderStage stage,
    Uint32 num_uniform_buffers
) {
    size_t code_size = 0;
    void* code = SDL_LoadFile(path, &code_size);

    if (!code) {
        std::cerr << "Failed to load shader: "
                  << path << ": " << SDL_GetError() << '\n';
        return nullptr;
    }

    SDL_GPUShaderCreateInfo info{};
    info.code_size = code_size;
    info.code = static_cast<const Uint8*>(code);
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_uniform_buffers = num_uniform_buffers;

    SDL_GPUShader* shader = SDL_CreateGPUShader(gpu, &info);

    SDL_free(code);

    if (!shader) {
        std::cerr << "Failed to create shader: "
                  << SDL_GetError() << '\n';
    }

    return shader;
}

MeshData GFX::extractMesh(const aiMesh* mesh) {
    MeshData result;

    for (unsigned int i = 0; i < mesh->mNumVertices; i++) {
        const auto& p = mesh->mVertices[i];
        const auto& n = mesh->mNormals[i];
        const auto& uv = mesh->mTextureCoords[0][i];

        result.vertices.push_back({
            p.x, p.y, p.z,
            n.x, n.y, n.z,
            uv.x, uv.y
        });
    }

    for (unsigned int i = 0; i < mesh->mNumFaces; i++) {
        const aiFace& face = mesh->mFaces[i];

        for (unsigned int j = 0; j < face.mNumIndices; j++) {
            result.indices.push_back(face.mIndices[j]);
        }
    }

    return result;
}
