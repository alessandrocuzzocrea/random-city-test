#include "gfx/gfx.h"

#include <iostream>

#include <SDL3/SDL.h>

#include <assimp/scene.h>

SDL_GPUShader* GFX::load_shader(
    const char* path,
    SDL_GPUShaderStage stage,
    Uint32 num_uniform_buffers,
    Uint32 num_samplers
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
    info.num_samplers = num_samplers;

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

    const bool has_normals = mesh->HasNormals();
    const bool has_uvs = mesh->HasTextureCoords(0);
    const bool has_colors = mesh->HasVertexColors(0);

    for (unsigned int i = 0; i < mesh->mNumVertices; i++) {
        const auto& p = mesh->mVertices[i];

        aiVector3D normal(0.0f, 0.0f, 1.0f);
        aiVector3D uv(0.0f, 0.0f, 0.0f);

        if (has_normals) {
            normal = mesh->mNormals[i];
        }

        if (has_uvs) {
            uv = mesh->mTextureCoords[0][i];
        }

        Vertex vertex{
            p.x, p.y, p.z,
            normal.x, normal.y, normal.z,
            uv.x, uv.y
        };

        if (has_colors) {
            const aiColor4D& color = mesh->mColors[0][i];
            vertex.r = color.r;
            vertex.g = color.g;
            vertex.b = color.b;
        }

        result.vertices.push_back(vertex);
    }

    for (unsigned int i = 0; i < mesh->mNumFaces; i++) {
        const aiFace& face = mesh->mFaces[i];

        for (unsigned int j = 0; j < face.mNumIndices; j++) {
            result.indices.push_back(face.mIndices[j]);
        }
    }

    return result;
}
