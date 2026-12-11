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
#include <vector>
#include <cstdint>
#include <cstring>
#include <cstddef>
#include <cfloat>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>
#include "ui/console.h"
#include "events/event_bus.h"
#include "events/events.h"
#include "game/game_state.h"

struct Vertex {
    float x, y, z;
    float nx, ny, nz;
    float u, v;
};

static_assert(sizeof(Vertex) == 32);

struct TransformUniform {
    float time;
    float aspect;
    float padding[2];
};

static_assert(sizeof(TransformUniform) == 16);

struct GPUModel {
    SDL_GPUBuffer* vertex_buffer = nullptr;
    SDL_GPUBuffer* index_buffer = nullptr;
    Uint32 index_count = 0;
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

bool uploadMesh(
    SDL_GPUDevice* gpu,
    const MeshData& mesh,
    GPUModel& model
) {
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

MeshData extractMesh(const aiMesh* mesh) {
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

SDL_GPUShader* load_shader(
    SDL_GPUDevice* gpu,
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
    GameState& gameState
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
}

int initLua(sol::state& lua, EventBus& eventBus, GameState& gameState)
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

    registerGameApi(lua, eventBus, gameState);

    loadLuaDirectory(lua, eventBus, kScriptsRoot, ".lua", "lua scripts");
    loadLuaDirectory(lua, eventBus, kMapsRoot, ".map", "maps");

    return 0;
}


int initGame(sol::state& lua, EventBus& eventBus, GameState& gameState)
{
    initLua(lua, eventBus, gameState);

    return 0;
}

int main() {
    std::cout << "Hello, world!!!\n";

    sol::state lua;

    EventBus eventBus;
    eventBus.subscribe(print_log_message);

    Console console(eventBus);

    GameState gameState;

    initGame(lua, eventBus, gameState);

    // ASSimp test
    Assimp::Importer importer;

    const aiScene* scene = importer.ReadFile(
        "models/house.glb",
        aiProcess_Triangulate
    );

    if (!scene) {
        std::cerr << importer.GetErrorString() << '\n';
        return 1;
    }

    // std::cout << "Meshes: " << scene->mNumMeshes << '\n';
    // std::cout << "Materials: " << scene->mNumMaterials << '\n';
    // std::cout << "Root node: " << scene->mRootNode->mName.C_Str() << '\n';

    for (unsigned int i = 0; i < scene->mNumMeshes; i++) {
        const aiMesh* mesh = scene->mMeshes[i];

        std::cout << "\nMesh: " << mesh->mName.C_Str() << '\n';
        std::cout << "Vertices: " << mesh->mNumVertices << '\n';
        std::cout << "Faces: " << mesh->mNumFaces << '\n';
        std::cout << "Has normals: " << mesh->HasNormals() << '\n';
        std::cout << "Has UVs: " << mesh->HasTextureCoords(0) << '\n';
    }

    MeshData data = extractMesh(scene->mMeshes[0]);

    std::cout << "Extracted vertices: " << data.vertices.size() << '\n';
    std::cout << "Extracted indices: " << data.indices.size() << '\n';

    aiVector3D min, max;
    scene->mMeshes[0]->mAABB.mMin = min;
    scene->mMeshes[0]->mAABB.mMax = max;

    float minX =  FLT_MAX, minY =  FLT_MAX, minZ =  FLT_MAX;
    float maxX = -FLT_MAX, maxY = -FLT_MAX, maxZ = -FLT_MAX;

    for (const auto& v : data.vertices) {
        minX = std::min(minX, v.x);
        minY = std::min(minY, v.y);
        minZ = std::min(minZ, v.z);

        maxX = std::max(maxX, v.x);
        maxY = std::max(maxY, v.y);
        maxZ = std::max(maxZ, v.z);
    }

    std::cout << "Bounds:\n";
    std::cout << "X: " << minX << " -> " << maxX << '\n';
    std::cout << "Y: " << minY << " -> " << maxY << '\n';
    std::cout << "Z: " << minZ << " -> " << maxZ << '\n';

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

    GPUModel model;
    if (!uploadMesh(gpu, data, model)) {
        return 1;
    }
    std::cout << "Model uploaded to GPU!\n";

    SDL_GPUShader* vertex_shader = load_shader(
        gpu,
        "shaders/triangle.vert.spv",
        SDL_GPU_SHADERSTAGE_VERTEX,
        1
    );

    SDL_GPUShader* fragment_shader = load_shader(
        gpu,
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

    const Uint64 start_time = SDL_GetTicks();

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
                }
                continue;
            }

            if (event.type == SDL_EVENT_TEXT_INPUT &&
                std::strcmp(event.text.text, "`") == 0) {
                continue;
            }

            ImGui_ImplSDL3_ProcessEvent(&event);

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
            //imgui frame --------------------------------------------
            ImGui_ImplSDLGPU3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
            ImGui::Begin("Loller City");

            ImGui::Text("ui test");

            static float rot = 1.0f;

            ImGui::SliderFloat(
                "rot",
                &rot,
                0.0f,
                5.0f
            );

            ImGui::End();

            console.draw();

            ImGui::Render();

            ImDrawData* draw_data = ImGui::GetDrawData();


            SDL_GPUColorTargetInfo target{};
            target.texture = swapchain;
            target.clear_color = { 0.1725f, 0.2431f, 0.3137f, 1.f };
            target.load_op = SDL_GPU_LOADOP_CLEAR;
            target.store_op = SDL_GPU_STOREOP_STORE;

            SDL_GPURenderPass* pass =
                SDL_BeginGPURenderPass(cmd, &target, 1, nullptr);

            SDL_BindGPUGraphicsPipeline(pass, pipeline);

            SDL_GPUBufferBinding vertex_binding{};
            vertex_binding.buffer = model.vertex_buffer;
            vertex_binding.offset = 0;

            SDL_BindGPUVertexBuffers(
                pass,
                0,
                &vertex_binding,
                1
            );

            SDL_GPUBufferBinding index_binding{};
            index_binding.buffer = model.index_buffer;
            index_binding.offset = 0;

            SDL_BindGPUIndexBuffer(
                pass,
                &index_binding,
                SDL_GPU_INDEXELEMENTSIZE_32BIT
            );

            float time = (SDL_GetTicks() - start_time) / 1000.0f;

            int pixel_width = 0;
            int pixel_height = 0;
            SDL_GetWindowSizeInPixels(window, &pixel_width, &pixel_height);

            TransformUniform transform{};
            transform.time = rot;
            transform.aspect = pixel_height > 0
                ? static_cast<float>(pixel_width) / static_cast<float>(pixel_height)
                : 1.0f;

            SDL_PushGPUVertexUniformData(cmd, 0, &transform, sizeof(transform));

            // SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0); // 3 vertices, 1 instance

            SDL_DrawGPUIndexedPrimitives(
                pass,
                model.index_count,
                1,
                0,
                0,
                0
            );

            SDL_EndGPURenderPass(pass);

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
    SDL_ReleaseGPUBuffer(gpu, model.vertex_buffer);
    SDL_ReleaseGPUBuffer(gpu, model.index_buffer);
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
