#include <iostream>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>

#include <sol/sol.hpp>
#include <cassert>

int main() {
    std::cout << "Hello, world!!!\n";

    //  ___       ___  ___  ________
    // |\  \     |\  \|\  \|\   __  \
    // \ \  \    \ \  \\\  \ \  \|\  \
    //  \ \  \    \ \  \\\  \ \   __  \
    //   \ \  \____\ \  \\\  \ \  \ \  \
    //    \ \_______\ \_______\ \__\ \__\
    //     \|_______|\|_______|\|__|\|__|
    //  _________  _______   ________  _________
    // |\___   ___\\  ___ \ |\   ____\|\___   ___\
    // \|___ \  \_\ \   __/|\ \  \___|\|___ \  \_|
    //      \ \  \ \ \  \_|/_\ \_____  \   \ \  \
    //       \ \  \ \ \  \_|\ \|____|\  \   \ \  \
    //        \ \__\ \ \_______\____\_\  \   \ \__\
    //         \|__|  \|_______|\_________\   \|__|
    //                         \|_________|
    sol::state lua;
    lua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);

    int x = 0;
    lua.set_function("beep", [&x]{ ++x; });
    lua.script("beep()");
    assert(x == 1);

    lua.script(R"(
        print("hello from LUA!!")
    )");

    // ________  ________          _________  _______   ________  _________
    // |\_____  \|\   ___ \        |\___   ___\\  ___ \ |\   ____\|\___   ___\
    // \|____|\ /\ \  \_|\ \       \|___ \  \_\ \   __/|\ \  \___|\|___ \  \_|
    //     \|\  \ \  \ \\ \           \ \  \ \ \  \_|/_\ \_____  \   \ \  \
    //     __\_\  \ \  \_\\ \           \ \  \ \ \  \_|\ \|____|\  \   \ \  \
    //     |\_______\ \_______\           \ \__\ \ \_______\____\_\  \   \ \__\
    //     \|_______|\|_______|            \|__|  \|_______|\_________\   \|__|
    //                                                     \|_________|

    // Initialize SDL
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << '\n';
        return 1;
    }

     // Create window
    SDL_Window* window = SDL_CreateWindow(
        "Random City",
        1280,
        720,
        SDL_WINDOW_RESIZABLE
    );

    if (!window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << '\n';
        SDL_Quit();
        return 1;
    }

    std::cout << "Available SDL GPU drivers:\n";
    for (int i = 0; i < SDL_GetNumGPUDrivers(); ++i) {
        std::cout << " - " << SDL_GetGPUDriver(i) << '\n';
    }

    SDL_GPUDevice* gpu = SDL_CreateGPUDevice(
        SDL_GPU_SHADERFORMAT_DXIL,
        true,
        nullptr
    );

    if (!gpu) {
        std::cerr << "SDL_CreateGPUDevice failed: " << SDL_GetError() << '\n';
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    if (!SDL_ClaimWindowForGPUDevice(gpu, window)) {
        std::cerr << "SDL_ClaimWindowForGPUDevice failed: "
                  << SDL_GetError() << '\n';

        SDL_DestroyGPUDevice(gpu);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    bool running = true;
    SDL_Event event;

    while (running)
    {
        while (SDL_PollEvent(&event))
        {
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            }
        }

        SDL_GPUCommandBuffer* cmd =
            SDL_AcquireGPUCommandBuffer(gpu);

        if (!cmd) {
            std::cerr << SDL_GetError() << '\n';
            break;
        }

        SDL_GPUTexture* swapchain = nullptr;

        if (!SDL_WaitAndAcquireGPUSwapchainTexture(
            cmd, window, &swapchain, nullptr, nullptr
        )) {
            std::cerr << SDL_GetError() << '\n';
            SDL_CancelGPUCommandBuffer(cmd);
            break;
        }

        if (swapchain)
        {
            SDL_GPUColorTargetInfo target{};
            target.texture = swapchain;
            target.clear_color = { 1.f, 0.f, 0.f, 1.f };
            target.load_op = SDL_GPU_LOADOP_CLEAR;
            target.store_op = SDL_GPU_STOREOP_STORE;

            SDL_GPURenderPass* pass =
                SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);

            SDL_EndGPURenderPass(pass);
        }

        if (!SDL_SubmitGPUCommandBuffer(cmd)) {
            std::cerr << SDL_GetError() << '\n';
            break;
        }
    }

    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
