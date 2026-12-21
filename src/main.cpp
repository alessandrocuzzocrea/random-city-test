#include <iostream>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>

#include <sol/sol.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <system_error>
#include <string>
#include <utility>
#include <vector>
#include <cstdint>
#include <cstring>
#include <cstddef>
#include <memory>
#include <optional>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>
#include "game_config.h"
#include "engine_state.h"
#include "assets/asset_root.h"
#include "automation/automation_bridge.h"
#include "automation/automation_context.h"
#include "automation/automation_input.h"
#include "automation/automation_lua.h"
#include "automation/automation_sdl.h"
#include "automation/ui_registry.h"
#include "automation/ui_registry_imgui.h"
#include "ui/building_palette.h"
#include "ui/console.h"
#include "ui/time_controls.h"
#include "ui/inspector.h"
#include "ui/ui_context.h"
#include "ui/ui_fsm.h"
#include "ui/ui_overlay.h"
#include "events/event_bus.h"
#include "events/events.h"
#include "game/building_definitions.h"
#include "game/game_state.h"
#include "game/grid.h"
#include "game/lua_game.h"
#include "game/simulation.h"
#include "gfx/camera_controller.h"
#include "gfx/agents.h"
#include "gfx/axes.h"
#include "gfx/buildings.h"
#include "gfx/gfx.h"
#include "gfx/screenshot.h"
#include "gfx/scene_uniform.h"
#include "gfx/streets.h"
#include "gfx/terrain.h"

void print_log_message(const Event& event)
{
    const auto* log_message = dynamic_cast<const LogMessage*>(&event);

    if (log_message)
    {
        std::cout << "Event caught: " << log_message->message << std::endl;
    }
}

void run_lua_command(sol::state& lua, EventBus& event_bus, const Event& event)
{
    const auto* console_command = dynamic_cast<const ConsoleCommand*>(&event);

    if (!console_command)
    {
        return;
    }

    sol::protected_function_result result =
        lua.safe_script("return " + console_command->command, sol::script_pass_on_error);

    if (!result.valid())
    {
        result = lua.safe_script(console_command->command, sol::script_pass_on_error);
    }

    if (!result.valid())
    {
        const sol::error error = result;

        event_bus.publish(LogMessage{ std::string(">> error: ") + error.what() });
        return;
    }

    if (result.return_count() == 0)
    {
        return;
    }

    lua_State* lua_state = lua.lua_state();
    std::string line = ">>";

    for (int i = 0; i < result.return_count(); ++i)
    {
        sol::stack::push(lua_state, result.get<sol::object>(i));

        std::size_t length = 0;
        const char* text = luaL_tolstring(lua_state, -1, &length);

        line += ' ';
        line.append(text, length);
        lua_pop(lua_state, 2);
    }

    event_bus.publish(LogMessage{ std::move(line) });
}


SDL_GPUTextureFormat chooseSceneDepthFormat(SDL_GPUDevice* gpu)
{
    const SDL_GPUTextureUsageFlags usage =
        SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET |
        SDL_GPU_TEXTUREUSAGE_SAMPLER;

    if (SDL_GPUTextureSupportsFormat(
            gpu,
            SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
            SDL_GPU_TEXTURETYPE_2D,
            usage)) {
        return SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    }

    std::cerr << "D32_FLOAT depth sampling unsupported; "
                 "falling back to D16_UNORM\n";

    return SDL_GPU_TEXTUREFORMAT_D16_UNORM;
}

SDL_GPUTexture* createDepthTexture(
    SDL_GPUDevice* gpu,
    Uint32 width,
    Uint32 height,
    SDL_GPUTextureFormat format
)
{
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET
               | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;

    SDL_GPUTexture* texture = SDL_CreateGPUTexture(gpu, &info);

    if (!texture) {
        std::cerr << "Depth texture creation failed: "
                  << SDL_GetError() << '\n';
    }

    return texture;
}

void enter_asset_root()
{
    if (assets::isRoot(".")) {
        return;
    }

    std::filesystem::path start = ".";

    if (const char* base = SDL_GetBasePath()) {
        start = base;
    }

    const std::filesystem::path root = assets::findRoot(start);

    if (root.empty()) {
        return;
    }

    std::error_code error;
    std::filesystem::current_path(root, error);

    if (!error) {
        std::cout << "Asset root: " << root.generic_string() << '\n';
    }
}

int main(int argc, char** argv) {
    bool automation_mode = false;

    if (argc == 2) {
        if (std::strcmp(argv[1], "--automation") == 0) {
            automation_mode = true;
        } else {
            std::cerr << "usage: random_city [--automation]\n";
            return 1;
        }
    } else if (argc > 2) {
        std::cerr << "usage: random_city [--automation]\n";
        return 1;
    }

    if (automation_mode) {
        std::cout.rdbuf(std::cerr.rdbuf());
    }

    enter_asset_root();

    GameConfig config;
    std::string config_error;

    if (!load_game_config("game.ini", config, config_error)) {
        std::cerr << config_error << '\n';
        return 1;
    }

    std::cout << "Engine config: fov=" << config.fov
              << " agent_simulation="
              << (config.agent_simulation ? "true" : "false")
              << " default_speed=" << config.default_speed
              << " show_fps_counter="
              << (config.show_fps_counter ? "true" : "false")
              << '\n';

    std::cout << "Hello, world!!!\n";

    sol::state lua;

    EventBus eventBus;
    eventBus.subscribe(print_log_message);

    eventBus.subscribe([&lua, &eventBus](const Event& event) {
        run_lua_command(lua, eventBus, event);
    });

    Console console(eventBus);

    GameState gameState;
    Simulation simulation;
    simulation.set_speed(config.default_speed);
    EngineState engineState;
    BuildingDefinitions definitions;
    std::string scriptMod;

    if (!init_game_lua(
            lua,
            eventBus,
            gameState,
            engineState,
            definitions,
            scriptMod)) {
        return 1;
    }

    if (engineState.terrain_cells == 0) {
        std::cerr << "Terrain size not set. "
                     "Call game.setTerrainSize(...) in a mod main.lua\n";
        return 1;
    }

    const std::uint32_t kTerrainCells = engineState.terrain_cells;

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
        1920,
        1080,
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

    std::cout << "GPU driver: " << SDL_GetGPUDeviceDriver(gpu) << '\n';

    if (!SDL_ClaimWindowForGPUDevice(gpu, window)) {
        std::cerr << "SDL_ClaimWindowForGPUDevice failed: "
                  << SDL_GetError() << '\n';

        SDL_DestroyGPUDevice(gpu);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    const SDL_GPUTextureFormat swapchain_format =
        SDL_GetGPUSwapchainTextureFormat(gpu, window);

    const SDL_GPUTextureFormat scene_depth_format =
        chooseSceneDepthFormat(gpu);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGui::StyleColorsDark();

    float UI_SCALE = 2.0f;
    ImGuiStyle& style = ImGui::GetStyle();
    style.FontScaleMain = UI_SCALE;
    style.ScaleAllSizes(UI_SCALE);

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGui_ImplSDL3_InitForSDLGPU(window);

    ImGui_ImplSDLGPU3_InitInfo init_info{};
    init_info.Device = gpu;
    init_info.ColorTargetFormat =
        swapchain_format;
    init_info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;

    if (!ImGui_ImplSDLGPU3_Init(&init_info)) {
        // fail...
    }

    GFX gfx(gpu);

    SDL_GPUSamplerCreateInfo depth_sampler_info{};
    depth_sampler_info.min_filter = SDL_GPU_FILTER_NEAREST;
    depth_sampler_info.mag_filter = SDL_GPU_FILTER_NEAREST;
    depth_sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    depth_sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    depth_sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    depth_sampler_info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;

    SDL_GPUSampler* depth_sampler =
        SDL_CreateGPUSampler(gpu, &depth_sampler_info);

    if (!depth_sampler) {
        std::cerr << "Depth sampler creation failed: "
                  << SDL_GetError() << '\n';
        return 1;
    }

    SDL_GPUShader* depth_viz_vertex_shader = gfx.load_shader(
        "shaders/depth_visualize.vert.spv",
        SDL_GPU_SHADERSTAGE_VERTEX,
        0
    );

    SDL_GPUShader* depth_viz_fragment_shader = gfx.load_shader(
        "shaders/depth_visualize.frag.spv",
        SDL_GPU_SHADERSTAGE_FRAGMENT,
        0,
        1
    );

    if (!depth_viz_vertex_shader || !depth_viz_fragment_shader) {
        return 1;
    }

    SDL_GPUColorTargetDescription depth_viz_color_target{};
    depth_viz_color_target.format =
        swapchain_format;

    SDL_GPUGraphicsPipelineCreateInfo depth_viz_pipeline_info{};
    depth_viz_pipeline_info.vertex_shader = depth_viz_vertex_shader;
    depth_viz_pipeline_info.fragment_shader = depth_viz_fragment_shader;
    depth_viz_pipeline_info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    depth_viz_pipeline_info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    depth_viz_pipeline_info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    depth_viz_pipeline_info.multisample_state.sample_count =
        SDL_GPU_SAMPLECOUNT_1;
    depth_viz_pipeline_info.target_info.color_target_descriptions =
        &depth_viz_color_target;
    depth_viz_pipeline_info.target_info.num_color_targets = 1;
    depth_viz_pipeline_info.target_info.has_depth_stencil_target = false;

    SDL_GPUGraphicsPipeline* depth_viz_pipeline =
        SDL_CreateGPUGraphicsPipeline(gpu, &depth_viz_pipeline_info);

    SDL_ReleaseGPUShader(gpu, depth_viz_vertex_shader);
    SDL_ReleaseGPUShader(gpu, depth_viz_fragment_shader);

    if (!depth_viz_pipeline) {
        std::cerr << "Depth visualization pipeline creation failed: "
                  << SDL_GetError() << '\n';
        return 1;
    }

    //big loop

    // The 3D scene renders into this depth texture.
    // It must match the size of the swapchain image we draw into.
    SDL_GPUTexture* depth_texture = nullptr;
    Uint32 depth_width = 0;
    Uint32 depth_height = 0;

    auto ensure_depth_size = [&](Uint32 width, Uint32 height) -> bool {
        if (depth_texture != nullptr
            && width == depth_width
            && height == depth_height) {
            return true;
        }

        SDL_WaitForGPUIdle(gpu);

        if (depth_texture) {
            SDL_ReleaseGPUTexture(gpu, depth_texture);
            depth_texture = nullptr;
        }

        depth_texture = createDepthTexture(
            gpu,
            width,
            height,
            scene_depth_format
        );

        if (!depth_texture) {
            return false;
        }

        depth_width = width;
        depth_height = height;
        return true;
    };

    bool running = true;
    float smoothed_fps = 0.0f;
    SDL_Event event;

    CameraController camera(config.fov);

    eventBus.subscribe([&camera](const Event& event) {
        const auto* switch_camera = dynamic_cast<const SwitchCamera*>(&event);
        if (switch_camera != nullptr) {
            camera.switch_mode(switch_camera->mode);
        }
    });

    bool relative_mouse = false;

    UiContext ui_context{ camera, gameState, engineState, eventBus };
    UiStateMachine ui(ui_context);
    InspectorPanel inspector;
    UiAutomationRegistry ui_registry;
    AutomationInputQueue automation_input;
    AutomationContext automation_context{
        eventBus,
        gameState,
        definitions,
        engineState,
        simulation,
        camera,
        ui,
        inspector,
        automation_input,
        ui_registry
    };

    register_automation_lua(lua, automation_context);

    std::unique_ptr<AutomationBridge> automation_bridge;

    if (automation_mode) {
        automation_bridge = std::make_unique<AutomationBridge>(
            stdout,
            window,
            lua,
            automation_context
        );
    }

    auto sync_relative_mouse = [&]() {
        const bool want = camera.looking();
        if (want == relative_mouse) {
            return;
        }
        relative_mouse = want;
        SDL_SetWindowRelativeMouseMode(window, want);
    };

    Uint64 last_ticks = SDL_GetTicks();

    {
        Terrain terrain(
            gfx,
            kTerrainCells,
            swapchain_format,
            scene_depth_format
        );

        if (!terrain.valid()) {
            std::cerr << "Terrain creation failed\n";
            return 1;
        }

        std::cout << "Terrain ready!\n";

        Axes axes(
            gfx,
            swapchain_format,
            scene_depth_format
        );

        if (!axes.valid()) {
            std::cerr << "Axes creation failed\n";
            return 1;
        }

        Streets streets(
            gfx,
            swapchain_format,
            scene_depth_format
        );

        if (!streets.valid()) {
            std::cerr << "Streets creation failed\n";
            return 1;
        }

        Buildings buildings(
            gfx,
            swapchain_format,
            scene_depth_format
        );

        if (!buildings.valid()) {
            std::cerr << "Buildings pipeline creation failed\n";
            return 1;
        }

        buildings.load(eventBus, definitions);

        Agents agents(
            gfx,
            swapchain_format,
            scene_depth_format
        );

        if (!agents.valid()) {
            std::cerr << "Agents pipeline creation failed\n";
            return 1;
        }

        agents.load(eventBus);

        if (automation_bridge) {
            automation_bridge->send_ready();
        }

        while (running)
        {
        if (automation_bridge) {
            automation_bridge->begin_frame();
            if (automation_bridge->quit_requested()) {
                break;
            }
        }

        apply_automation_input_events(
            automation_input,
            SDL_GetWindowID(window),
            automation_context.frame
        );

        while (SDL_PollEvent(&event))
        {
            // Console toggle lives outside of ImGui so it works even when
            // ImGui is not capturing the keyboard. The grave key and its
            // text input are consumed so they never reach the game.
            if ((event.type == SDL_EVENT_KEY_DOWN ||
                 event.type == SDL_EVENT_KEY_UP) &&
                event.key.scancode == SDL_SCANCODE_GRAVE) {
                if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                    camera.mouse_look_end();
                    ui.toggle_console();
                }
                continue;
            }

            if (event.type == SDL_EVENT_TEXT_INPUT &&
                std::strcmp(event.text.text, "`") == 0) {
                continue;
            }

            ImGui_ImplSDL3_ProcessEvent(&event);

            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if (event.key.scancode == SDL_SCANCODE_ESCAPE) {
                    if (inspector.is_open() && ui.top_is(StateKind::Explore)) {
                        inspector.close();
                    } else {
                        ui.cancel();
                    }
                } else if (!ui.console_open()) {
                    if (event.key.scancode == SDL_SCANCODE_SPACE) {
                        simulation.toggle_pause();
                    } else if (event.key.scancode >= SDL_SCANCODE_1 &&
                               event.key.scancode <= SDL_SCANCODE_6) {
                        simulation.set_speed(
                            static_cast<int>(event.key.scancode - SDL_SCANCODE_1) + 1);
                    } else if (event.key.scancode == SDL_SCANCODE_C) {
                        const CameraMode next =
                            camera.mode() == CameraMode::Gameplay
                                ? CameraMode::Free
                                : CameraMode::Gameplay;
                        eventBus.publish(SwitchCamera{ next });
                    }
                }
            }

            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                event.button.button == SDL_BUTTON_RIGHT) {
                if (!ui.console_open()) {
                    camera.mouse_look_begin();
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                       event.button.button == SDL_BUTTON_RIGHT) {
                camera.mouse_look_end();
            } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
                camera.mouse_moved(event.motion.xrel, event.motion.yrel);
            } else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                camera.mouse_look_end();
            }

            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            }
        }

        sync_relative_mouse();

        Uint64 now = SDL_GetTicks();
        float dt = (now - last_ticks) / 1000.0f;
        last_ticks = now;

        if (dt > 0.1f) {
            dt = 0.1f;
        }

        if (automation_mode) {
            dt = 1.0f / 60.0f;
        }

        const std::int64_t game_minutes = simulation.advance(dt);
        gameState.updateEconomy(simulation.game_minutes());
        if (config.agent_simulation) {
            gameState.updateAgents(
                static_cast<double>(game_minutes) * 60.0,
                engineState.terrain_cells);
        }

        // Smooth the FPS with a time-based exponential moving average.
        if (dt > 0.0f) {
            const float instant_fps = 1.0f / dt;

            if (smoothed_fps <= 0.0f) {
                smoothed_fps = instant_fps;
            } else {
                const float alpha = 1.0f - std::exp(-dt);
                smoothed_fps += (instant_fps - smoothed_fps) * alpha;
            }
        }

        SDL_GPUCommandBuffer* cmd =
            SDL_AcquireGPUCommandBuffer(gpu);

        if (!cmd) {
            std::cerr << SDL_GetError() << '\n';
            break;
        }

        SDL_GPUTexture* swapchain = nullptr;
        Uint32 swapchain_width = 0;
        Uint32 swapchain_height = 0;
        SDL_GPUTexture* render_texture = nullptr;
        Uint32 render_width = 0;
        Uint32 render_height = 0;
        ScreenshotTarget screenshot_target;
        const bool capturing = automation_context.screenshot_requested;

        if (capturing) {
            int pixel_width = 0;
            int pixel_height = 0;
            const bool got_size = SDL_GetWindowSizeInPixels(
                window,
                &pixel_width,
                &pixel_height
            );

            if (!got_size || pixel_width <= 0 || pixel_height <= 0) {
                automation_context.screenshot_requested = false;
                automation_context.screenshot_finished = true;
                automation_context.screenshot_ok = false;
                automation_context.screenshot_width = 0;
                automation_context.screenshot_height = 0;
                automation_context.screenshot_error =
                    "window has zero size";
                SDL_CancelGPUCommandBuffer(cmd);
                if (automation_bridge) {
                    automation_bridge->end_frame();
                }
                continue;
            }

            render_width = static_cast<Uint32>(pixel_width);
            render_height = static_cast<Uint32>(pixel_height);

            std::string capture_error;
            if (!create_screenshot_target(
                    gpu,
                    swapchain_format,
                    render_width,
                    render_height,
                    screenshot_target,
                    capture_error)) {
                automation_context.screenshot_requested = false;
                automation_context.screenshot_finished = true;
                automation_context.screenshot_ok = false;
                automation_context.screenshot_width = 0;
                automation_context.screenshot_height = 0;
                automation_context.screenshot_error = capture_error;
                SDL_CancelGPUCommandBuffer(cmd);
                if (automation_bridge) {
                    automation_bridge->end_frame();
                }
                continue;
            }

            if (!ensure_depth_size(render_width, render_height)) {
                if (screenshot_target.texture) {
                    SDL_ReleaseGPUTexture(
                        gpu,
                        screenshot_target.texture
                    );
                    screenshot_target.texture = nullptr;
                }
                if (screenshot_target.transfer) {
                    SDL_ReleaseGPUTransferBuffer(
                        gpu,
                        screenshot_target.transfer
                    );
                    screenshot_target.transfer = nullptr;
                }
                automation_context.screenshot_requested = false;
                automation_context.screenshot_finished = true;
                automation_context.screenshot_ok = false;
                automation_context.screenshot_width = 0;
                automation_context.screenshot_height = 0;
                automation_context.screenshot_error =
                    "depth texture creation failed";
                SDL_CancelGPUCommandBuffer(cmd);
                if (automation_bridge) {
                    automation_bridge->end_frame();
                }
                continue;
            }

            render_texture = screenshot_target.texture;
        } else {
            if (!SDL_WaitAndAcquireGPUSwapchainTexture(
                cmd,
                window,
                &swapchain,
                &swapchain_width,
                &swapchain_height
            )) {
                std::cerr << SDL_GetError() << '\n';
                SDL_CancelGPUCommandBuffer(cmd);
                break;
            }

            if (swapchain)
            {
                // if minimized window
                if (swapchain_width == 0 || swapchain_height == 0) {
                    SDL_CancelGPUCommandBuffer(cmd);
                    continue;
                }

                if (!ensure_depth_size(
                        swapchain_width,
                        swapchain_height)) {
                    SDL_CancelGPUCommandBuffer(cmd);
                    break;
                }

                render_texture = swapchain;
                render_width = swapchain_width;
                render_height = swapchain_height;
            }
        }

        if (render_texture)
        {
            //imgui frame --------------------------------------------
            ImGui_ImplSDLGPU3_NewFrame();
            ImGui_ImplSDL3_NewFrame();

            if (automation_mode) {
                io.DeltaTime = 1.0f / 60.0f;
                io.AddMousePosEvent(
                    automation_input.mouse_x(),
                    automation_input.mouse_y()
                );
            }

            ImGui::NewFrame();

            automation_context.display_w = io.DisplaySize.x;
            automation_context.display_h = io.DisplaySize.y;
            ui_registry.clear();

            PaletteAction menu_action;
            if (ImGui::BeginMainMenuBar()) {
                if (draw_game_menu(simulation, engineState, ui_registry)) {
                    running = false;
                }
                menu_action = draw_build_menu(
                    definitions,
                    gameState,
                    ui.placing(),
                    ui.top_is(StateKind::StreetPlacing),
                    ui.top_is(StateKind::Bulldozing),
                    ui_registry);

                if (gameState.hasResource(kCurrencyResource)) {
                    ImGui::SameLine();
                    const std::int64_t balance =
                        gameState.resourceAmount(kCurrencyResource);
                    const std::string label =
                        "Currency: " + std::to_string(balance)
                        + "###CurrencyMenu";
                    const bool negative = balance < 0;
                    const ImVec4 normal_text =
                        ImGui::GetStyleColorVec4(ImGuiCol_Text);

                    if (negative) {
                        ImGui::PushStyleColor(
                            ImGuiCol_Text,
                            ImVec4(0.93f, 0.35f, 0.30f, 1.0f));
                    }

                    const bool currency_open =
                        ImGui::BeginMenu(label.c_str());

                    if (negative) {
                        ImGui::PopStyleColor();
                    }

                    if (currency_open) {
                        if (negative) {
                            ImGui::PushStyleColor(
                                ImGuiCol_Text, normal_text);
                        }

                        bool showed_stock = false;
                        bool has_flow = false;

                        for (const auto& entry : gameState.resources()) {
                            if (gameState.isFlowResource(entry.first)) {
                                has_flow = true;
                                continue;
                            }

                            ImGui::Text(
                                "%s: %lld",
                                entry.first.c_str(),
                                static_cast<long long>(entry.second));
                            showed_stock = true;
                        }

                        if (has_flow) {
                            if (showed_stock) {
                                ImGui::Separator();
                            }

                            for (const auto& entry : gameState.resources()) {
                                if (!gameState.isFlowResource(entry.first)) {
                                    continue;
                                }

                                const FlowResourceSummary flow =
                                    gameState.flowResourceSummary(entry.first);
                                ImGui::Text(
                                    "%s: %.2f (%.2f used / %.2f produced "
                                    "- used %.0f%%)",
                                    entry.first.c_str(),
                                    flow.balance,
                                    flow.consumption,
                                    flow.production,
                                    flow.used_percent
                                );
                            }
                        }

                        if (negative) {
                            ImGui::PopStyleColor();
                        }

                        ImGui::EndMenu();
                    }
                }

                const bool debug_open = ImGui::BeginMenu("Debug");
                record_menu_item(ui_registry, "Debug", false, true);

                if (debug_open) {
                    const bool add_people_clicked =
                        ImGui::MenuItem("Add Ppl");
                    record_menu_item(
                        ui_registry,
                        "Add Ppl",
                        false,
                        true
                    );

                    if (add_people_clicked) {
                        gameState.addPeopleForHousingAndJobs(
                            engineState.terrain_cells,
                            eventBus
                        );
                    }

                    ImGui::EndMenu();
                }

                draw_game_time(
                    simulation,
                    gameState,
                    smoothed_fps,
                    config.show_fps_counter
                );
                ImGui::EndMainMenuBar();
            }

            ScreenInput screen_input;
            const bool* keys = SDL_GetKeyboardState(nullptr);
            screen_input.move.forward =
                (keys[SDL_SCANCODE_W] ? 1.0f : 0.0f) -
                (keys[SDL_SCANCODE_S] ? 1.0f : 0.0f);
            screen_input.move.right =
                (keys[SDL_SCANCODE_D] ? 1.0f : 0.0f) -
                (keys[SDL_SCANCODE_A] ? 1.0f : 0.0f);
            screen_input.move.up =
                (keys[SDL_SCANCODE_E] ? 1.0f : 0.0f) -
                (keys[SDL_SCANCODE_Q] ? 1.0f : 0.0f);

            const ImGuiIO& io_now = ImGui::GetIO();
            screen_input.zoom = io_now.MouseWheel;
            screen_input.mouse_x = io_now.MousePos.x;
            screen_input.mouse_y = io_now.MousePos.y;
            screen_input.display_w = io_now.DisplaySize.x;
            screen_input.display_h = io_now.DisplaySize.y;
            screen_input.mouse_over_ui = io_now.WantCaptureMouse;
            screen_input.confirm_clicked =
                ImGui::IsMouseClicked(ImGuiMouseButton_Left);
            screen_input.confirm_released =
                ImGui::IsMouseReleased(ImGuiMouseButton_Left);
            screen_input.confirm_held =
                ImGui::IsMouseDown(ImGuiMouseButton_Left);

            if (!ui.console_open()) {
                camera.update(dt, screen_input);
            }
            ui.update(dt, screen_input);

            if (ui.top_is(StateKind::Explore) &&
                screen_input.confirm_clicked &&
                !screen_input.mouse_over_ui)
            {
                if (const std::optional<HoverCell> hover = ui.hover()) {
                    inspector.select(pick_selection(
                        gameState,
                        definitions,
                        camera.active(),
                        screen_input,
                        *hover,
                        engineState.terrain_cells
                    ));
                }
            }

            if (menu_action.street) {
                ui.begin_street_tool();
            }

            if (menu_action.bulldoze) {
                ui.begin_bulldozer_tool();
            }

            if (menu_action.select != nullptr) {
                ui.begin_placing(menu_action.select);
            }

            if (menu_action.cancel) {
                if (ui.top_is(StateKind::StreetPlacing)) {
                    ui.cancel_street_tool();
                } else if (ui.top_is(StateKind::Bulldozing)) {
                    ui.cancel_bulldozer_tool();
                } else {
                    ui.cancel_placing();
                }
            }

            inspector.draw(gameState, definitions, engineState);

            if (inspector.is_open())
            {
                const Selection& selection = inspector.current_selection();

                if (selection.kind == SelectionKind::Agent &&
                    selection.index < gameState.agents().size())
                {
                    const Agent& agent = gameState.agents()[selection.index];
                    camera.focus_on(cell_position_to_world(
                        agent.cell_x,
                        agent.cell_z,
                        engineState.terrain_cells
                    ));
                }
                else if (selection.kind == SelectionKind::Building &&
                         selection.index
                             < gameState.buildingPlacements().size())
                {
                    const BuildingPlacement& placement =
                        gameState.buildingPlacements()[selection.index];
                    const float center_x =
                        static_cast<float>(placement.cell_x)
                        + static_cast<float>(placement.width_m) * 0.5f;
                    const float center_z =
                        static_cast<float>(placement.cell_z)
                        + static_cast<float>(placement.depth_m) * 0.5f;
                    camera.focus_on(cell_position_to_world(
                        center_x,
                        center_z,
                        engineState.terrain_cells
                    ));
                }
            }

            console.draw(ui.console_open());

            if (const std::optional<HoverCell> hover = ui.hover()) {
                const Agent* hovered_agent = find_hovered_agent(
                    gameState.agents(),
                    *hover,
                    camera.active(),
                    screen_input,
                    engineState.terrain_cells
                );

                draw_hover_label(
                    *hover,
                    gameState,
                    definitions,
                    hovered_agent
                );
            }

            float aspect = 1.0f;
            if (render_height > 0) {
                aspect = static_cast<float>(render_width) /
                         static_cast<float>(render_height);
            }

            const glm::mat4 view_projection =
                camera.active().viewProjection(aspect);

            draw_axis_labels(
                view_projection,
                Axes::x_label_position(),
                Axes::y_label_position(),
                Axes::z_label_position()
            );

            draw_building_status_labels(
                view_projection,
                gameState,
                definitions,
                engineState.terrain_cells
            );

            draw_name_labels(
                view_projection,
                gameState,
                definitions,
                engineState.terrain_cells
            );

            draw_street_preview(
                view_projection,
                ui.street_preview(),
                engineState.terrain_cells
            );

            ImGui::Render();

            ImDrawData* draw_data = ImGui::GetDrawData();

            if (engineState.visualize_pollution) {
                terrain.updatePollutionOverlay(
                    cmd,
                    gameState.terrainCellData(),
                    gameState.terrainPollutionVersion()
                );
            }

            SDL_GPUColorTargetInfo target{};
            target.texture = render_texture;
            target.clear_color = { 0.1725f, 0.2431f, 0.3137f, 1.f };
            target.load_op = SDL_GPU_LOADOP_CLEAR;
            target.store_op = SDL_GPU_STOREOP_STORE;

            SDL_GPUDepthStencilTargetInfo depth_target{};
            depth_target.texture = depth_texture;
            depth_target.clear_depth = 1.0f;
            depth_target.load_op = SDL_GPU_LOADOP_CLEAR;
            depth_target.store_op = engineState.visualize_depth
                ? SDL_GPU_STOREOP_STORE
                : SDL_GPU_STOREOP_DONT_CARE;
            depth_target.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
            depth_target.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;

            SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(
                cmd, &target, 1, &depth_target
            );

            // draw into the render target
            SDL_GPUViewport viewport{};
            viewport.w = static_cast<float>(render_width);
            viewport.h = static_cast<float>(render_height);
            viewport.min_depth = 0.0f;
            viewport.max_depth = 1.0f;
            SDL_SetGPUViewport(pass, &viewport);

            // The axes also use the mesh shader. Give it an identity model
            // matrix so it stays where it is.
            SceneUniform scene_uniform = {};
            scene_uniform.view_projection = view_projection;
            scene_uniform.model = glm::mat4(1.0f);

            SDL_PushGPUVertexUniformData(
                cmd, 0, &scene_uniform, sizeof(scene_uniform)
            );

            const BuildingPlacement* preview = ui.preview();

            terrain.draw(
                cmd,
                pass,
                view_projection,
                gameState.buildingPlacements(),
                preview,
                engineState.terrain_cells,
                engineState.visualize_pollution
            );

            axes.draw(pass);

            streets.draw(
                cmd,
                pass,
                view_projection,
                gameState.streetCells(),
                engineState.terrain_cells
            );

            buildings.draw(
                cmd,
                pass,
                view_projection,
                gameState.buildingPlacements(),
                engineState.terrain_cells,
                preview
            );

            agents.draw(
                cmd,
                pass,
                view_projection,
                gameState.agents(),
                engineState.terrain_cells
            );

            SDL_EndGPURenderPass(pass);

            if (engineState.visualize_depth) {
                SDL_GPUColorTargetInfo viz_target{};
                viz_target.texture = render_texture;
                viz_target.load_op = SDL_GPU_LOADOP_LOAD;
                viz_target.store_op = SDL_GPU_STOREOP_STORE;

                SDL_GPURenderPass* viz_pass = SDL_BeginGPURenderPass(
                    cmd, &viz_target, 1, nullptr
                );

                SDL_BindGPUGraphicsPipeline(viz_pass, depth_viz_pipeline);

                SDL_GPUTextureSamplerBinding depth_binding{};
                depth_binding.texture = depth_texture;
                depth_binding.sampler = depth_sampler;

                SDL_BindGPUFragmentSamplers(viz_pass, 0, &depth_binding, 1);

                SDL_DrawGPUPrimitives(viz_pass, 3, 1, 0, 0);

                SDL_EndGPURenderPass(viz_pass);
            }

            ImGui_ImplSDLGPU3_PrepareDrawData(draw_data, cmd);

            SDL_GPUColorTargetInfo gui_target{};
            gui_target.texture = render_texture;
            gui_target.load_op = SDL_GPU_LOADOP_LOAD;
            gui_target.store_op = SDL_GPU_STOREOP_STORE;

            SDL_GPURenderPass* gui_pass =
                SDL_BeginGPURenderPass(cmd, &gui_target, 1, nullptr);

            ImGui_ImplSDLGPU3_RenderDrawData(
                draw_data,
                cmd,
                gui_pass
            );

            SDL_EndGPURenderPass(gui_pass);

            if (capturing) {
                record_screenshot_download(cmd, screenshot_target);
            }
        }

        if (!SDL_SubmitGPUCommandBuffer(cmd)) {
            std::cerr << SDL_GetError() << '\n';
            break;
        }

        if (capturing) {
            SDL_WaitForGPUIdle(gpu);

            std::string save_error;
            const bool saved = save_screenshot(
                gpu,
                swapchain_format,
                screenshot_target,
                automation_context.screenshot_path,
                save_error
            );

            automation_context.screenshot_requested = false;
            automation_context.screenshot_finished = true;
            automation_context.screenshot_ok = saved;
            automation_context.screenshot_width =
                saved ? screenshot_target.width : 0;
            automation_context.screenshot_height =
                saved ? screenshot_target.height : 0;
            automation_context.screenshot_error =
                saved ? std::string() : save_error;
        }

        ++automation_context.frame;

        if (automation_bridge) {
            automation_bridge->end_frame();
        }
    }

        SDL_WaitForGPUIdle(gpu);
    }

    if (depth_texture) {
        SDL_ReleaseGPUTexture(gpu, depth_texture);
        depth_texture = nullptr;
    }

    if (depth_sampler) {
        SDL_ReleaseGPUSampler(gpu, depth_sampler);
        depth_sampler = nullptr;
    }

    if (depth_viz_pipeline) {
        SDL_ReleaseGPUGraphicsPipeline(gpu, depth_viz_pipeline);
        depth_viz_pipeline = nullptr;
    }

    SDL_ReleaseWindowFromGPUDevice(gpu, window);

    ImGui_ImplSDLGPU3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    SDL_DestroyGPUDevice(gpu);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
