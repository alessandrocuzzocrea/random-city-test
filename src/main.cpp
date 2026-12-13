#include <iostream>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>

#include <sol/sol.hpp>

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#include <algorithm>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>
#include <cstdint>
#include <cstring>
#include <cstddef>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>
#include "engine_state.h"
#include "ui/console.h"
#include "events/event_bus.h"
#include "events/events.h"
#include "game/building_definitions.h"
#include "game/game_state.h"
#include "gfx/camera.h"
#include "gfx/camera_uniform.h"
#include "gfx/gfx.h"
#include "gfx/mesh.h"
#include "gfx/terrain.h"
#include "gfx/mesh_data.h"
#include "gfx/vertex.h"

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

const char* kScriptsRoot = "resources/scripts";
const char* kMapsRoot = "resources/maps";
const char* kModelsRoot = "data/base/models";

std::vector<std::filesystem::path> collectLuaFiles(
    const std::filesystem::path& root,
    const char* extension
)
{
    std::vector<std::filesystem::path> files;

    std::error_code error;

    std::filesystem::recursive_directory_iterator entry(
        root,
        std::filesystem::directory_options::skip_permission_denied,
        error
    );

    if (error) {
        return files;
    }

    const std::filesystem::recursive_directory_iterator end;

    while (entry != end) {
        std::error_code file_error;

        if (entry->is_regular_file(file_error)
            && entry->path().extension() == extension) {
            files.push_back(entry->path());
        }

        entry.increment(error);

        if (error) {
            break;
        }
    }

    std::sort(files.begin(), files.end());

    return files;
}

bool runLuaFile(
    sol::state& lua,
    EventBus& eventBus,
    const std::filesystem::path& path
)
{
    sol::protected_function_result result =
        lua.safe_script_file(path.generic_string(), sol::script_pass_on_error);

    if (!result.valid()) {
        const sol::error error = result;

        eventBus.publish(LogMessage{
            std::string("lua error in ")
                + path.generic_string()
                + ": "
                + error.what()
        });

        return false;
    }

    return true;
}

void loadLuaDirectory(
    sol::state& lua,
    EventBus& eventBus,
    const std::filesystem::path& root,
    const char* extension,
    const char* kind
)
{
    const std::vector<std::filesystem::path> files = collectLuaFiles(root, extension);

    if (files.empty()) {
        eventBus.publish(LogMessage{
            std::string("no ") + kind + " found in " + root.generic_string()
        });

        return;
    }

    std::size_t loaded = 0;

    for (const std::filesystem::path& file : files) {
        if (runLuaFile(lua, eventBus, file)) {
            ++loaded;
        }
    }

    eventBus.publish(LogMessage{
        "loaded " + std::to_string(loaded)
            + "/" + std::to_string(files.size())
            + " " + kind + " from " + root.generic_string()
    });
}

void registerGameApi(
    sol::state& lua,
    EventBus& eventBus,
    GameState& gameState,
    EngineState& engineState,
    BuildingDefinitions& definitions
)
{
    sol::table game = lua.create_named_table("game");

    game.set_function(
        "createResource",
        [&gameState, &eventBus](
            const std::string& name,
            sol::optional<lua_Integer> amount
        ) {
            const lua_Integer initialAmount = amount.value_or(0);

            if (!gameState.createResource(
                    name,
                    static_cast<std::int64_t>(initialAmount))) {
                eventBus.publish(LogMessage{
                    "resource already exists: " + name
                });

                return false;
            }

            eventBus.publish(LogMessage{
                "created resource " + name + " = "
                    + std::to_string(initialAmount)
            });

            return true;
        }
    );

    game.set_function(
        "getResource",
        [&gameState](const std::string& name) {
            return static_cast<lua_Integer>(gameState.resourceAmount(name));
        }
    );

    game.set_function(
        "placeBuilding",
        [&gameState, &engineState, &definitions, &eventBus](
            const std::string& name,
            lua_Integer cell_x,
            lua_Integer cell_z
        ) {
            const BuildingDefinition* definition = definitions.find(name);

            if (definition == nullptr) {
                eventBus.publish(LogMessage{
                    "placeBuilding: unknown building '" + name + "'"
                });
                return false;
            }

            return gameState.placeBuilding(
                name,
                definition->width_m,
                definition->depth_m,
                static_cast<std::int64_t>(cell_x),
                static_cast<std::int64_t>(cell_z),
                engineState.terrain_cells,
                eventBus
            );
        }
    );

    game.set_function(
        "buildings",
        [&lua, &gameState]() {
            sol::table result = lua.create_table();
            const std::vector<BuildingPlacement>& placements =
                gameState.buildingPlacements();

            for (std::size_t i = 0; i < placements.size(); ++i) {
                sol::table entry = lua.create_table();
                entry["name"] = placements[i].name;
                entry["cell_x"] = placements[i].cell_x;
                entry["cell_z"] = placements[i].cell_z;
                result[i + 1] = entry;
            }

            return result;
        }
    );

    game.set_function(
        "setTerrainSize",
        [&engineState, &eventBus](lua_Integer cells) {
            if (cells <= 0) {
                eventBus.publish(LogMessage{
                    "setTerrainSize: terrain size must be greater than 0"
                });

                return false;
            }

            if (cells > static_cast<lua_Integer>(
                    std::numeric_limits<std::uint32_t>::max())) {
                eventBus.publish(LogMessage{
                    "setTerrainSize: terrain size is too large"
                });

                return false;
            }

            engineState.terrain_cells = static_cast<std::uint32_t>(cells);

            eventBus.publish(LogMessage{
                "terrain size set to " + std::to_string(cells) + " cells"
            });

            return true;
        }
    );

    sol::table engine = lua.create_named_table("engine");

    engine.set_function(
        "visualizeDepthBuffer",
        [&engineState, &eventBus](sol::optional<bool> enabled) {
            engineState.visualize_depth =
                enabled.value_or(!engineState.visualize_depth);

            eventBus.publish(LogMessage{
                engineState.visualize_depth
                    ? "depth buffer visualization: on"
                    : "depth buffer visualization: off"
            });

            return engineState.visualize_depth;
        }
    );
}

int initLua(sol::state& lua, EventBus& eventBus, GameState& gameState,
            EngineState& engineState, BuildingDefinitions& definitions)
{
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

    lua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);

    lua_State* lua_state = lua.lua_state();

    lua.set_function("print", [&eventBus, lua_state](sol::variadic_args args) {
        std::string line;

        for (auto arg : args) {
            if (!line.empty()) {
                line += ' ';
            }

            std::size_t length = 0;
            const char* text = luaL_tolstring(lua_state, arg.stack_index(), &length);

            line.append(text, length);
            lua_pop(lua_state, 1);
        }

        eventBus.publish(LogMessage{ std::move(line) });
    });

    eventBus.subscribe([&lua, &eventBus](const Event& event) {
        run_lua_command(lua, eventBus, event);
    });

    registerGameApi(lua, eventBus, gameState, engineState, definitions);

    definitions.load(lua, eventBus, kModelsRoot);

    loadLuaDirectory(lua, eventBus, kScriptsRoot, ".lua", "lua scripts");
    loadLuaDirectory(lua, eventBus, kMapsRoot, ".map", "maps");

    return 0;
}


int initGame(sol::state& lua, EventBus& eventBus, GameState& gameState,
             EngineState& engineState, BuildingDefinitions& definitions)
{
    initLua(lua, eventBus, gameState, engineState, definitions);

    return 0;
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

int main() {
    std::cout << "Hello, world!!!\n";

    sol::state lua;

    EventBus eventBus;
    eventBus.subscribe(print_log_message);

    Console console(eventBus);

    GameState gameState;
    EngineState engineState;
    BuildingDefinitions definitions;

    initGame(lua, eventBus, gameState, engineState, definitions);

    if (engineState.terrain_cells == 0) {
        std::cerr << "Terrain size not set. "
                     "Call game.setTerrainSize(...) in main.lua\n";
        return 1;
    }

    const std::uint32_t kTerrainCells = engineState.terrain_cells;

    // ASSimp test
    const char* kModelPaths[] = {
        // "data/base/models/torus.glb",
        "data/base/models/sphere.glb",
        // "data/base/models/house_1.glb",
    };

    Assimp::Importer importer;
    std::vector<MeshData> meshAssets;

    for (const char* path : kModelPaths) {
        const aiScene* scene = importer.ReadFile(
            path,
            aiProcess_Triangulate
        );

        if (!scene) {
            std::cerr << path << ": "
                      << importer.GetErrorString() << '\n';
            return 1;
        }

        std::cout << "\nModel: " << path << '\n';

        for (unsigned int i = 0; i < scene->mNumMeshes; i++) {
            const aiMesh* mesh = scene->mMeshes[i];

            std::cout << "Mesh: " << mesh->mName.C_Str() << '\n';
            std::cout << "Vertices: " << mesh->mNumVertices << '\n';
            std::cout << "Faces: " << mesh->mNumFaces << '\n';
            std::cout << "Has normals: " << mesh->HasNormals() << '\n';
            std::cout << "Has UVs: " << mesh->HasTextureCoords(0) << '\n';

            MeshData data = GFX::extractMesh(mesh);

            std::cout << "Extracted vertices: "
                      << data.vertices.size() << '\n';
            std::cout << "Extracted indices: "
                      << data.indices.size() << '\n';

            meshAssets.push_back(std::move(data));
        }
    }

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
        SDL_GetGPUSwapchainTextureFormat(gpu, window);
    init_info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;

    if (!ImGui_ImplSDLGPU3_Init(&init_info)) {
        // fail...
    }

    GFX gfx(gpu);

    std::vector<Mesh> meshes;
    meshes.reserve(meshAssets.size());

    for (const MeshData& data : meshAssets) {
        meshes.emplace_back(gfx, data);
    }

    meshAssets.clear();

    if (meshes.empty()) {
        std::cerr << "No meshes loaded\n";
        return 1;
    }

    for (const Mesh& mesh : meshes) {
        if (!mesh.valid()) {
            return 1;
        }
    }

    std::cout << "Uploaded " << meshes.size()
              << " mesh(es) to GPU!\n";

    SDL_GPUShader* vertex_shader = gfx.load_shader(
        "shaders/triangle.vert.spv",
        SDL_GPU_SHADERSTAGE_VERTEX,
        1
    );

    SDL_GPUShader* fragment_shader = gfx.load_shader(
        "shaders/triangle.frag.spv",
        SDL_GPU_SHADERSTAGE_FRAGMENT,
        0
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

    SDL_GPUVertexBufferDescription vertex_buffer_description{};
    vertex_buffer_description.slot = 0;
    vertex_buffer_description.pitch = sizeof(Vertex);
    vertex_buffer_description.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

    SDL_GPUVertexAttribute attributes[3]{};

    // Position
    attributes[0].location = 0;
    attributes[0].buffer_slot = 0;
    attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attributes[0].offset = offsetof(Vertex, x);

    // Normal
    attributes[1].location = 1;
    attributes[1].buffer_slot = 0;
    attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attributes[1].offset = offsetof(Vertex, nx);

    // UV
    attributes[2].location = 2;
    attributes[2].buffer_slot = 0;
    attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    attributes[2].offset = offsetof(Vertex, u);

    pipeline_info.vertex_input_state.vertex_buffer_descriptions =
        &vertex_buffer_description;

    pipeline_info.vertex_input_state.num_vertex_buffers = 1;

    pipeline_info.vertex_input_state.vertex_attributes = attributes;
    pipeline_info.vertex_input_state.num_vertex_attributes = 3;

    pipeline_info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipeline_info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
    pipeline_info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;

    pipeline_info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;

    pipeline_info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    pipeline_info.depth_stencil_state.enable_depth_test = true;
    pipeline_info.depth_stencil_state.enable_depth_write = true;

    pipeline_info.target_info.color_target_descriptions = &color_target;
    pipeline_info.target_info.num_color_targets = 1;

    pipeline_info.target_info.depth_stencil_format = scene_depth_format;
    pipeline_info.target_info.has_depth_stencil_target = true; //depth stencil?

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
        SDL_GetGPUSwapchainTextureFormat(gpu, window);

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

    bool running = true;
    SDL_Event event;

    Camera camera(glm::vec3(20.0f, 14.0f, 20.0f), glm::vec3(8.0f, 0.0f, 8.0f));

    // only while the right mouse button is pressed
    bool looking = false;
    Uint64 last_ticks = SDL_GetTicks();

    {
        Terrain terrain(
            gfx,
            kTerrainCells,
            SDL_GetGPUSwapchainTextureFormat(gpu, window),
            scene_depth_format
        );

        if (!terrain.valid()) {
            std::cerr << "Terrain creation failed\n";
            return 1;
        }

        std::cout << "Terrain ready!\n";

        while (running)
        {
        while (SDL_PollEvent(&event))
        {
            // Console toggle lives outside of ImGui so it works even when
            // ImGui is not capturing the keyboard. The grave key and its
            // text input are consumed so they never reach the game.
            if ((event.type == SDL_EVENT_KEY_DOWN ||
                 event.type == SDL_EVENT_KEY_UP) &&
                event.key.scancode == SDL_SCANCODE_GRAVE) {
                if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                    console.toggle();

                    if (console.isOpen() && looking) {
                        looking = false;
                        SDL_SetWindowRelativeMouseMode(window, false);
                    }
                }
                continue;
            }

            if (event.type == SDL_EVENT_TEXT_INPUT &&
                std::strcmp(event.text.text, "`") == 0) {
                continue;
            }

            ImGui_ImplSDL3_ProcessEvent(&event);

            if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                event.button.button == SDL_BUTTON_RIGHT &&
                !console.isOpen()) {
                looking = true;
                SDL_SetWindowRelativeMouseMode(window, true);
            }
            else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                     event.button.button == SDL_BUTTON_RIGHT) {
                looking = false;
                SDL_SetWindowRelativeMouseMode(window, false);
            }
            else if (event.type == SDL_EVENT_MOUSE_MOTION && looking) {
                float sensitivity = 0.1f;
                camera.look(
                    -event.motion.xrel * sensitivity,
                    -event.motion.yrel * sensitivity
                );
            }
            else if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && looking) {
                looking = false;
                SDL_SetWindowRelativeMouseMode(window, false);
            }

            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            }
            else if (event.type == SDL_EVENT_KEY_DOWN &&
                     event.key.scancode == SDL_SCANCODE_SPACE &&
                     !event.key.repeat &&
                     !console.isOpen()) {
                eventBus.publish(LogMessage{ "test event from spacebar" });
            }
        }

        Uint64 now = SDL_GetTicks();
        float dt = (now - last_ticks) / 1000.0f;
        last_ticks = now;

        if (dt > 0.1f) {
            dt = 0.1f;
        }

        // quick and dirty fps counter
        float fps = 0.0f;
        if (dt > 0.0f) {
            fps = 1.0f / dt;
        }

        if (!console.isOpen()) {
            const bool* keys = SDL_GetKeyboardState(nullptr);
            float move_speed = 3.0f;

            if (keys[SDL_SCANCODE_W]) {
                camera.moveForward(move_speed * dt);
            }
            if (keys[SDL_SCANCODE_S]) {
                camera.moveForward(-move_speed * dt);
            }
            if (keys[SDL_SCANCODE_A]) {
                camera.moveRight(-move_speed * dt);
            }
            if (keys[SDL_SCANCODE_D]) {
                camera.moveRight(move_speed * dt);
            }
            if (keys[SDL_SCANCODE_Q]) {
                camera.moveUp(-move_speed * dt);
            }
            if (keys[SDL_SCANCODE_E]) {
                camera.moveUp(move_speed * dt);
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

        if (!SDL_WaitAndAcquireGPUSwapchainTexture(
            cmd, window, &swapchain, &swapchain_width, &swapchain_height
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

            // if resized window
            if (swapchain_width != depth_width ||
                swapchain_height != depth_height) {

                // wait for gpu
                SDL_WaitForGPUIdle(gpu);

                if (depth_texture) {
                    SDL_ReleaseGPUTexture(gpu, depth_texture);
                    depth_texture = nullptr;
                }

                depth_texture = createDepthTexture(
                    gpu,
                    swapchain_width,
                    swapchain_height,
                    scene_depth_format
                );

                if (!depth_texture) {
                    SDL_CancelGPUCommandBuffer(cmd);
                    break;
                }

                depth_width = swapchain_width;
                depth_height = swapchain_height;
            }

            //imgui frame --------------------------------------------
            ImGui_ImplSDLGPU3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
            ImGui::Begin("Loller City");

            ImGui::Text("FPS: %.1f", fps);

            ImGui::End();

            console.draw();

            ImGui::Render();

            ImDrawData* draw_data = ImGui::GetDrawData();


            SDL_GPUColorTargetInfo target{};
            target.texture = swapchain;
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

            // draw on the swapchain
            SDL_GPUViewport viewport{};
            viewport.w = static_cast<float>(swapchain_width);
            viewport.h = static_cast<float>(swapchain_height);
            viewport.min_depth = 0.0f;
            viewport.max_depth = 1.0f;
            SDL_SetGPUViewport(pass, &viewport);

            SDL_BindGPUGraphicsPipeline(pass, pipeline);

            int pixel_width = 0;
            int pixel_height = 0;
            SDL_GetWindowSizeInPixels(window, &pixel_width, &pixel_height);

            float aspect = 1.0f;
            if (pixel_height > 0) {
                aspect = static_cast<float>(pixel_width) /
                         static_cast<float>(pixel_height);
            }

            CameraUniform camera_uniform = {};
            camera_uniform.view_projection = camera.viewProjection(aspect);
            camera_uniform.model = glm::mat4(1.0f);

            SDL_PushGPUVertexUniformData(
                cmd, 0, &camera_uniform, sizeof(camera_uniform)
            );

            for (const Mesh& mesh : meshes) {
                SDL_GPUBufferBinding vertex_binding{};
                vertex_binding.buffer = mesh.vertexBuffer();
                vertex_binding.offset = 0;

                SDL_BindGPUVertexBuffers(
                    pass,
                    0,
                    &vertex_binding,
                    1
                );

                SDL_GPUBufferBinding index_binding{};
                index_binding.buffer = mesh.indexBuffer();
                index_binding.offset = 0;

                SDL_BindGPUIndexBuffer(
                    pass,
                    &index_binding,
                    SDL_GPU_INDEXELEMENTSIZE_32BIT
                );

                SDL_DrawGPUIndexedPrimitives(
                    pass,
                    mesh.indexCount(),
                    1,
                    0,
                    0,
                    0
                );
            }

            terrain.draw(pass);

            SDL_EndGPURenderPass(pass);

            if (engineState.visualize_depth) {
                SDL_GPUColorTargetInfo viz_target{};
                viz_target.texture = swapchain;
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
            gui_target.texture = swapchain;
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
        }

        if (!SDL_SubmitGPUCommandBuffer(cmd)) {
            std::cerr << SDL_GetError() << '\n';
            break;
        }
    }

        SDL_WaitForGPUIdle(gpu);
    }

    meshes.clear();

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
    SDL_ReleaseGPUGraphicsPipeline(gpu, pipeline);
    SDL_ReleaseWindowFromGPUDevice(gpu, window);

    ImGui_ImplSDLGPU3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    SDL_DestroyGPUDevice(gpu);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
