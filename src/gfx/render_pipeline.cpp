#include "gfx/render_pipeline.h"

#include <cstddef>

#include "gfx/gfx.h"
#include "gfx/vertex.h"

void bindMesh(SDL_GPURenderPass* pass, const Mesh& mesh)
{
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
}

SDL_GPUGraphicsPipeline* createRenderPipeline(
    GFX& gfx,
    const char* vertex_path,
    const char* fragment_path,
    SDL_GPUPrimitiveType primitive_type,
    SDL_GPUCullMode cull_mode,
    bool depth_write,
    SDL_GPUTextureFormat color_format,
    SDL_GPUTextureFormat depth_format,
    bool alpha_blend,
    Uint32 fragment_samplers
)
{
    SDL_GPUShader* vertex_shader = gfx.load_shader(
        vertex_path,
        SDL_GPU_SHADERSTAGE_VERTEX,
        1
    );

    SDL_GPUShader* fragment_shader = gfx.load_shader(
        fragment_path,
        SDL_GPU_SHADERSTAGE_FRAGMENT,
        0,
        fragment_samplers
    );

    if (!vertex_shader || !fragment_shader) {
        if (vertex_shader) {
            SDL_ReleaseGPUShader(gfx.device(), vertex_shader);
        }
        if (fragment_shader) {
            SDL_ReleaseGPUShader(gfx.device(), fragment_shader);
        }
        return nullptr;
    }

    SDL_GPUColorTargetDescription color_target{};
    color_target.format = color_format;

    if (alpha_blend) {
        color_target.blend_state.src_color_blendfactor =
            SDL_GPU_BLENDFACTOR_SRC_ALPHA;
        color_target.blend_state.dst_color_blendfactor =
            SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        color_target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        color_target.blend_state.src_alpha_blendfactor =
            SDL_GPU_BLENDFACTOR_ONE;
        color_target.blend_state.dst_alpha_blendfactor =
            SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        color_target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        color_target.blend_state.enable_blend = true;
    }

    SDL_GPUVertexBufferDescription vertex_buffer_description{};
    vertex_buffer_description.slot = 0;
    vertex_buffer_description.pitch = sizeof(Vertex);
    vertex_buffer_description.input_rate =
        SDL_GPU_VERTEXINPUTRATE_VERTEX;

    SDL_GPUVertexAttribute attributes[4]{};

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

    // Color
    attributes[3].location = 3;
    attributes[3].buffer_slot = 0;
    attributes[3].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attributes[3].offset = offsetof(Vertex, r);

    SDL_GPUGraphicsPipelineCreateInfo info{};

    info.vertex_shader = vertex_shader;
    info.fragment_shader = fragment_shader;

    info.primitive_type = primitive_type;

    info.vertex_input_state.vertex_buffer_descriptions =
        &vertex_buffer_description;
    info.vertex_input_state.num_vertex_buffers = 1;
    info.vertex_input_state.vertex_attributes = attributes;
    info.vertex_input_state.num_vertex_attributes = 4;

    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = cull_mode;
    info.rasterizer_state.front_face =
        SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;

    info.multisample_state.sample_count = SDL_GPU_SAMPLECOUNT_1;

    info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    info.depth_stencil_state.enable_depth_test = true;
    info.depth_stencil_state.enable_depth_write = depth_write;

    info.target_info.color_target_descriptions = &color_target;
    info.target_info.num_color_targets = 1;
    info.target_info.depth_stencil_format = depth_format;
    info.target_info.has_depth_stencil_target = true;

    SDL_GPUGraphicsPipeline* pipeline =
        SDL_CreateGPUGraphicsPipeline(gfx.device(), &info);

    SDL_ReleaseGPUShader(gfx.device(), vertex_shader);
    SDL_ReleaseGPUShader(gfx.device(), fragment_shader);

    return pipeline;
}
