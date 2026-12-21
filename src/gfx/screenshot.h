#pragma once

#include <string>

#include <SDL3/SDL_gpu.h>

struct ScreenshotTarget {
    SDL_GPUTexture* texture = nullptr;
    SDL_GPUTransferBuffer* transfer = nullptr;
    Uint32 width = 0;
    Uint32 height = 0;
};

bool create_screenshot_target(
    SDL_GPUDevice* gpu,
    SDL_GPUTextureFormat color_format,
    Uint32 width,
    Uint32 height,
    ScreenshotTarget& target,
    std::string& error
);
void record_screenshot_download(
    SDL_GPUCommandBuffer* cmd,
    const ScreenshotTarget& target
);
bool save_screenshot(
    SDL_GPUDevice* gpu,
    SDL_GPUTextureFormat color_format,
    ScreenshotTarget& target,
    const std::string& path,
    std::string& error
);
