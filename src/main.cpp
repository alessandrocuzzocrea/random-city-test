#include <iostream>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>

#include <sol/sol.hpp>
#include <cassert>

SDL_GPUShader* load_shader(
    SDL_GPUDevice* gpu,
    const char* path,
    SDL_GPUShaderStage stage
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

    SDL_GPUShader* shader = SDL_CreateGPUShader(gpu, &info);

    SDL_free(code);

    if (!shader) {
        std::cerr << "Failed to create shader: "
                  << SDL_GetError() << '\n';
    }

    return shader;
}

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
        SDL_GPU_SHADERFORMAT_SPIRV,
        true,
        "vulkan"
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

    SDL_GPUShader* vertex_shader = load_shader(
        gpu,
        "shaders/triangle.vert.spv",
        SDL_GPU_SHADERSTAGE_VERTEX
    );

    SDL_GPUShader* fragment_shader = load_shader(
        gpu,
        "shaders/triangle.frag.spv",
        SDL_GPU_SHADERSTAGE_FRAGMENT
    );

    if (!vertex_shader || !fragment_shader) {
        return 1;
    }

    SDL_GPUColorTargetDescription color_target{};
    color_target.format = SDL_GetGPUSwapchainTextureFormat(gpu, window);

    SDL_GPUGraphicsPipelineCreateInfo pipeline_info{};

    pipeline_info.vertex_shader = vertex_shader;
    pipeline_info.fragment_shader = fragment_shader;

    pipeline_info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;

    pipeline_info.vertex_input_state = {};

    pipeline_info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipeline_info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipeline_info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;

    pipeline_info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;

    pipeline_info.target_info.color_target_descriptions = &color_target;
    pipeline_info.target_info.num_color_targets = 1;

    SDL_GPUGraphicsPipeline* pipeline =
        SDL_CreateGPUGraphicsPipeline(gpu, &pipeline_info);

    if (!pipeline) {
        std::cerr << "Pipeline creation failed: "
                << SDL_GetError() << '\n';
        return 1;
    }

    std::cout << "Graphics pipeline created!\n";

    SDL_ReleaseGPUShader(gpu, vertex_shader);
    SDL_ReleaseGPUShader(gpu, fragment_shader);

    //big loop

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
            target.clear_color = { 0.1725f, 0.2431f, 0.3137f, 1.f };
            target.load_op = SDL_GPU_LOADOP_CLEAR;
            target.store_op = SDL_GPU_STOREOP_STORE;

            SDL_GPURenderPass* pass =
                SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);

            SDL_BindGPUGraphicsPipeline(pass, pipeline);

            SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0); // 3 vertices, 1 instance

            SDL_EndGPURenderPass(pass);
        }

        if (!SDL_SubmitGPUCommandBuffer(cmd)) {
            std::cerr << SDL_GetError() << '\n';
            break;
        }
    }

    SDL_WaitForGPUIdle(gpu);
    SDL_ReleaseGPUGraphicsPipeline(gpu, pipeline);
    SDL_ReleaseWindowFromGPUDevice(gpu, window);
    SDL_DestroyGPUDevice(gpu);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
