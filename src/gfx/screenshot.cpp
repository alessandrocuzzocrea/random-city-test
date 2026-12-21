#include "gfx/screenshot.h"

#include <cstdint>
#include <limits>

#include <SDL3/SDL.h>

namespace
{
bool supported_color_format(SDL_GPUTextureFormat format)
{
    switch (format) {
    case SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM:
    case SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB:
    case SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM:
    case SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB:
        return true;
    default:
        return false;
    }
}

void release_target(SDL_GPUDevice* gpu, ScreenshotTarget& target)
{
    if (target.texture != nullptr) {
        SDL_ReleaseGPUTexture(gpu, target.texture);
        target.texture = nullptr;
    }

    if (target.transfer != nullptr) {
        SDL_ReleaseGPUTransferBuffer(gpu, target.transfer);
        target.transfer = nullptr;
    }
}
}

bool create_screenshot_target(
    SDL_GPUDevice* gpu,
    SDL_GPUTextureFormat color_format,
    Uint32 width,
    Uint32 height,
    ScreenshotTarget& target,
    std::string& error
)
{
    target = ScreenshotTarget{};
    error.clear();

    if (!supported_color_format(color_format)) {
        error = "unsupported screenshot color format";
        return false;
    }

    if (width == 0 || height == 0) {
        error = "invalid screenshot size";
        return false;
    }

    const std::uint64_t byte_size =
        static_cast<std::uint64_t>(width)
        * static_cast<std::uint64_t>(height)
        * 4ull;

    if (byte_size > static_cast<std::uint64_t>(
            std::numeric_limits<Uint32>::max())) {
        error = "screenshot size too large";
        return false;
    }

    SDL_GPUTextureCreateInfo texture_info{};
    texture_info.type = SDL_GPU_TEXTURETYPE_2D;
    texture_info.format = color_format;
    texture_info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET
        | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    texture_info.width = width;
    texture_info.height = height;
    texture_info.layer_count_or_depth = 1;
    texture_info.num_levels = 1;
    texture_info.sample_count = SDL_GPU_SAMPLECOUNT_1;

    SDL_GPUTexture* texture = SDL_CreateGPUTexture(gpu, &texture_info);

    if (texture == nullptr) {
        error = SDL_GetError();
        if (error.empty()) {
            error = "failed to create screenshot texture";
        }
        return false;
    }

    SDL_GPUTransferBufferCreateInfo transfer_info{};
    transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    transfer_info.size = static_cast<Uint32>(byte_size);

    SDL_GPUTransferBuffer* transfer =
        SDL_CreateGPUTransferBuffer(gpu, &transfer_info);

    if (transfer == nullptr) {
        error = SDL_GetError();
        if (error.empty()) {
            error = "failed to create screenshot transfer buffer";
        }
        target.texture = texture;
        release_target(gpu, target);
        return false;
    }

    target.texture = texture;
    target.transfer = transfer;
    target.width = width;
    target.height = height;
    return true;
}

void record_screenshot_download(
    SDL_GPUCommandBuffer* cmd,
    const ScreenshotTarget& target
)
{
    SDL_GPUCopyPass* copy_pass = SDL_BeginGPUCopyPass(cmd);

    SDL_GPUTextureRegion region{};
    region.texture = target.texture;
    region.w = target.width;
    region.h = target.height;
    region.d = 1;

    SDL_GPUTextureTransferInfo transfer_info{};
    transfer_info.transfer_buffer = target.transfer;
    transfer_info.offset = 0;
    transfer_info.pixels_per_row = target.width;
    transfer_info.rows_per_layer = target.height;

    SDL_DownloadFromGPUTexture(copy_pass, &region, &transfer_info);

    SDL_EndGPUCopyPass(copy_pass);
}

bool save_screenshot(
    SDL_GPUDevice* gpu,
    SDL_GPUTextureFormat color_format,
    ScreenshotTarget& target,
    const std::string& path,
    std::string& error
)
{
    error.clear();

    if (!supported_color_format(color_format)) {
        error = "unsupported screenshot color format";
        release_target(gpu, target);
        return false;
    }

    if (target.texture == nullptr || target.transfer == nullptr
        || target.width == 0 || target.height == 0) {
        error = "invalid screenshot target";
        release_target(gpu, target);
        return false;
    }

    void* mapped =
        SDL_MapGPUTransferBuffer(gpu, target.transfer, false);

    if (mapped == nullptr) {
        error = SDL_GetError();
        if (error.empty()) {
            error = "failed to map screenshot transfer buffer";
        }
        release_target(gpu, target);
        return false;
    }

    const std::size_t pixel_count =
        static_cast<std::size_t>(target.width)
        * static_cast<std::size_t>(target.height);
    Uint8* pixels = static_cast<Uint8*>(mapped);

    for (std::size_t i = 0; i < pixel_count; ++i) {
        pixels[i * 4 + 3] = 255;
    }

    const SDL_PixelFormat surface_format =
        color_format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM
            || color_format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB
        ? SDL_PIXELFORMAT_BGRA32
        : SDL_PIXELFORMAT_RGBA32;

    SDL_Surface* surface = SDL_CreateSurfaceFrom(
        static_cast<int>(target.width),
        static_cast<int>(target.height),
        surface_format,
        mapped,
        static_cast<int>(target.width * 4)
    );

    bool ok = false;

    if (surface == nullptr) {
        error = SDL_GetError();
        if (error.empty()) {
            error = "failed to create screenshot surface";
        }
    } else {
        ok = SDL_SavePNG(surface, path.c_str());
        if (!ok) {
            error = SDL_GetError();
            if (error.empty()) {
                error = "failed to save PNG";
            }
        }
        SDL_DestroySurface(surface);
    }

    SDL_UnmapGPUTransferBuffer(gpu, target.transfer);
    release_target(gpu, target);
    return ok;
}
