#include "gfx/mesh.h"

#include <cstring>
#include <iostream>

#include "gfx/gfx.h"

Mesh::Mesh(GFX& gfx, const MeshData& data)
    : gpu(gfx.device())
{
    if (!gpu) {
        std::cerr << "Mesh: no GPU device\n";
        return;
    }

    const Uint32 vertex_size =
        static_cast<Uint32>(data.vertices.size() * sizeof(Vertex));

    const Uint32 index_size =
        static_cast<Uint32>(data.indices.size() * sizeof(uint32_t));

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
        release();
        return;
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

    auto release_transfers = [&] {
        if (vertex_transfer) {
            SDL_ReleaseGPUTransferBuffer(gpu, vertex_transfer);
            vertex_transfer = nullptr;
        }

        if (index_transfer) {
            SDL_ReleaseGPUTransferBuffer(gpu, index_transfer);
            index_transfer = nullptr;
        }
    };

    if (!vertex_transfer || !index_transfer) {
        std::cerr << "Transfer buffer creation failed: "
                  << SDL_GetError() << '\n';
        release_transfers();
        release();
        return;
    }

    // Copy CPU data into staging buffers
    void* vertex_memory =
        SDL_MapGPUTransferBuffer(gpu, vertex_transfer, false);

    void* index_memory =
        SDL_MapGPUTransferBuffer(gpu, index_transfer, false);

    if (!vertex_memory || !index_memory) {
        if (vertex_memory) {
            SDL_UnmapGPUTransferBuffer(gpu, vertex_transfer);
        }

        if (index_memory) {
            SDL_UnmapGPUTransferBuffer(gpu, index_transfer);
        }

        std::cerr << "Transfer buffer mapping failed: "
                  << SDL_GetError() << '\n';
        release_transfers();
        release();
        return;
    }

    std::memcpy(vertex_memory, data.vertices.data(), vertex_size);
    std::memcpy(index_memory, data.indices.data(), index_size);

    SDL_UnmapGPUTransferBuffer(gpu, vertex_transfer);
    SDL_UnmapGPUTransferBuffer(gpu, index_transfer);

    // Upload to GPU
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(gpu);

    if (!cmd) {
        std::cerr << SDL_GetError() << '\n';
        release_transfers();
        release();
        return;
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
        release_transfers();
        release();
        return;
    }

    // Staging buffers are no longer needed after the upload completes.
    SDL_WaitForGPUIdle(gpu);

    release_transfers();

    model.index_count = static_cast<Uint32>(data.indices.size());
}

Mesh::~Mesh()
{
    release();
}

Mesh::Mesh(Mesh&& other) noexcept
    : gpu(other.gpu),
      model(other.model)
{
    other.gpu = nullptr;
    other.model = {};
}

Mesh& Mesh::operator=(Mesh&& other) noexcept
{
    if (this != &other) {
        release();

        gpu = other.gpu;
        model = other.model;

        other.gpu = nullptr;
        other.model = {};
    }

    return *this;
}

bool Mesh::valid() const
{
    return gpu && model.vertex_buffer && model.index_buffer;
}

Uint32 Mesh::indexCount() const
{
    return model.index_count;
}

SDL_GPUBuffer* Mesh::vertexBuffer() const
{
    return model.vertex_buffer;
}

SDL_GPUBuffer* Mesh::indexBuffer() const
{
    return model.index_buffer;
}

void Mesh::release()
{
    if (gpu) {
        if (model.vertex_buffer) {
            SDL_ReleaseGPUBuffer(gpu, model.vertex_buffer);
        }

        if (model.index_buffer) {
            SDL_ReleaseGPUBuffer(gpu, model.index_buffer);
        }
    }

    model = {};
    gpu = nullptr;
}
