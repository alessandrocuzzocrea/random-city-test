#include "gfx/gfx.h"

#include <cstring>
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

bool GFX::uploadMesh(const MeshData& mesh, GPUModel& model)
{
    const Uint32 vertex_size =
        static_cast<Uint32>(mesh.vertices.size() * sizeof(Vertex));

    const Uint32 index_size =
        static_cast<Uint32>(mesh.indices.size() * sizeof(uint32_t));

    // Create GPU vertex buffer
    SDL_GPUBufferCreateInfo vertex_info{};
    vertex_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    vertex_info.size = vertex_size;

    model.vertex_buffer = SDL_CreateGPUBuffer(gpu, &vertex_info);

    // Create GPU index buffer
    SDL_GPUBufferCreateInfo index_info{};
    index_info.usage = SDL_GPU_BUFFERUSAGE_INDEX;
    index_info.size = index_size;

    model.index_buffer = SDL_CreateGPUBuffer(gpu, &index_info);

    if (!model.vertex_buffer || !model.index_buffer) {
        std::cerr << "GPU buffer creation failed: "
                  << SDL_GetError() << '\n';
        return false;
    }

    // Create staging buffers
    SDL_GPUTransferBufferCreateInfo vertex_transfer_info{};
    vertex_transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    vertex_transfer_info.size = vertex_size;

    SDL_GPUTransferBuffer* vertex_transfer =
        SDL_CreateGPUTransferBuffer(gpu, &vertex_transfer_info);

    SDL_GPUTransferBufferCreateInfo index_transfer_info{};
    index_transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    index_transfer_info.size = index_size;

    SDL_GPUTransferBuffer* index_transfer =
        SDL_CreateGPUTransferBuffer(gpu, &index_transfer_info);

    if (!vertex_transfer || !index_transfer) {
        std::cerr << "Transfer buffer creation failed: "
                  << SDL_GetError() << '\n';
        return false;
    }

    // Copy CPU data into staging buffers
    void* vertex_memory =
        SDL_MapGPUTransferBuffer(gpu, vertex_transfer, false);

    void* index_memory =
        SDL_MapGPUTransferBuffer(gpu, index_transfer, false);

    if (!vertex_memory || !index_memory) {
        std::cerr << "Transfer buffer mapping failed: "
                  << SDL_GetError() << '\n';
        return false;
    }

    std::memcpy(vertex_memory, mesh.vertices.data(), vertex_size);
    std::memcpy(index_memory, mesh.indices.data(), index_size);

    SDL_UnmapGPUTransferBuffer(gpu, vertex_transfer);
    SDL_UnmapGPUTransferBuffer(gpu, index_transfer);

    // Upload to GPU
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(gpu);

    if (!cmd) {
        std::cerr << SDL_GetError() << '\n';
        return false;
    }

    SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(cmd);

    SDL_GPUTransferBufferLocation vertex_source{};
    vertex_source.transfer_buffer = vertex_transfer;

    SDL_GPUBufferRegion vertex_destination{};
    vertex_destination.buffer = model.vertex_buffer;
    vertex_destination.size = vertex_size;

    SDL_UploadToGPUBuffer(
        copy_pass,
        &vertex_source,
        &vertex_destination,
        false
    );

    SDL_GPUTransferBufferLocation index_source{};
    index_source.transfer_buffer = index_transfer;

    SDL_GPUBufferRegion index_destination{};
    index_destination.buffer = model.index_buffer;
    index_destination.size = index_size;

    SDL_UploadToGPUBuffer(
        copy_pass,
        &index_source,
        &index_destination,
        false
    );

    SDL_EndGPUCopyPass(copy_pass);

    if (!SDL_SubmitGPUCommandBuffer(cmd)) {
        std::cerr << SDL_GetError() << '\n';
        return false;
    }

    // Staging buffers are no longer needed after the upload completes.
    SDL_WaitForGPUIdle(gpu);

    SDL_ReleaseGPUTransferBuffer(gpu, vertex_transfer);
    SDL_ReleaseGPUTransferBuffer(gpu, index_transfer);

    model.index_count = static_cast<Uint32>(mesh.indices.size());

    return true;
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
