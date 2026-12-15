#include "gfx/agents.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <utility>

#include <glm/gtc/matrix_transform.hpp>

#include "events/event_bus.h"
#include "events/events.h"
#include "game/grid.h"
#include "gfx/gfx.h"
#include "gfx/mesh_data.h"
#include "gfx/render_pipeline.h"
#include "gfx/scene_uniform.h"
#include "gfx/vertex.h"

namespace
{
void add_cylinder(
    MeshData& data,
    float radius,
    float base_y,
    float height,
    std::uint32_t segments
)
{
    const std::uint32_t bottom_start =
        static_cast<std::uint32_t>(data.vertices.size());

    for (std::uint32_t i = 0; i < segments; ++i)
    {
        const float angle = 2.0f * 3.14159265f
            * static_cast<float>(i) / static_cast<float>(segments);
        const float nx = std::cos(angle);
        const float nz = std::sin(angle);

        data.vertices.push_back(Vertex{
            radius * nx, base_y, radius * nz, nx, 0.0f, nz, 0.0f, 0.0f
        });
        data.vertices.push_back(Vertex{
            radius * nx, base_y + height, radius * nz,
            nx, 0.0f, nz, 0.0f, 0.0f
        });
    }

    for (std::uint32_t i = 0; i < segments; ++i)
    {
        const std::uint32_t next = (i + 1) % segments;
        const std::uint32_t bottom = bottom_start + i * 2;
        const std::uint32_t top = bottom + 1;
        const std::uint32_t next_bottom = bottom_start + next * 2;
        const std::uint32_t next_top = next_bottom + 1;

        data.indices.push_back(bottom);
        data.indices.push_back(next_bottom);
        data.indices.push_back(top);

        data.indices.push_back(top);
        data.indices.push_back(next_bottom);
        data.indices.push_back(next_top);
    }

    const std::uint32_t bottom_centre =
        static_cast<std::uint32_t>(data.vertices.size());
    data.vertices.push_back(Vertex{
        0.0f, base_y, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f
    });

    for (std::uint32_t i = 0; i < segments; ++i)
    {
        const std::uint32_t next = (i + 1) % segments;

        data.indices.push_back(bottom_centre);
        data.indices.push_back(bottom_start + next * 2);
        data.indices.push_back(bottom_start + i * 2);
    }

    const std::uint32_t top_centre =
        static_cast<std::uint32_t>(data.vertices.size());
    data.vertices.push_back(Vertex{
        0.0f, base_y + height, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f
    });

    for (std::uint32_t i = 0; i < segments; ++i)
    {
        const std::uint32_t next = (i + 1) % segments;

        data.indices.push_back(top_centre);
        data.indices.push_back(bottom_start + i * 2 + 1);
        data.indices.push_back(bottom_start + next * 2 + 1);
    }
}

MeshData build_person_mesh()
{
    MeshData data;

    add_cylinder(data, 0.22f, 0.0f, 1.45f, 8);   // body
    add_cylinder(data, 0.17f, 1.50f, 0.30f, 8);  // head

    return data;                                 // 1.8 m tall figure
}
}

Agents::Agents(
    GFX& gfx,
    SDL_GPUTextureFormat color_format,
    SDL_GPUTextureFormat depth_format
)
    : gfx(gfx)
{
    // Culling is off: the procedural cylinder has no consistent winding to
    // fight over, and the person is opaque.
    pipeline = createRenderPipeline(
        gfx,
        "shaders/mesh.vert.spv",
        "shaders/mesh.frag.spv",
        SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        SDL_GPU_CULLMODE_NONE,
        true,
        color_format,
        depth_format
    );
}

Agents::~Agents()
{
    if (pipeline)
    {
        SDL_ReleaseGPUGraphicsPipeline(gfx.device(), pipeline);
        pipeline = nullptr;
    }
}

bool Agents::valid() const
{
    return pipeline != nullptr;
}

bool Agents::load(EventBus& event_bus)
{
    MeshData data = build_person_mesh();

    Mesh mesh(gfx, data);

    if (!mesh.valid())
    {
        event_bus.publish(LogMessage{
            "agents: failed to upload person model"
        });
        return false;
    }

    models.emplace_back(std::move(mesh));

    event_bus.publish(LogMessage{
        "agents: loaded " + std::to_string(models.size()) + " model(s)"
    });

    return true;
}

void Agents::draw(
    SDL_GPUCommandBuffer* cmd,
    SDL_GPURenderPass* pass,
    const glm::mat4& view_projection,
    const std::vector<Agent>& agents,
    std::uint32_t terrain_cells
) const
{
    if (!valid())
    {
        return;
    }

    SDL_BindGPUGraphicsPipeline(pass, pipeline);

    for (const Agent& agent : agents)
    {
        drawAgent(cmd, pass, view_projection, agent, terrain_cells);
    }
}

void Agents::drawAgent(
    SDL_GPUCommandBuffer* cmd,
    SDL_GPURenderPass* pass,
    const glm::mat4& view_projection,
    const Agent& agent,
    std::uint32_t terrain_cells
) const
{
    const std::size_t index = static_cast<std::size_t>(agent.kind);

    if (index >= models.size())
    {
        return;
    }

    const Mesh& model = models[index];

    const glm::vec3 world = cell_position_to_world(
        agent.cell_x,
        agent.cell_z,
        terrain_cells
    );

    SceneUniform scene_uniform = {};
    scene_uniform.view_projection = view_projection;
    scene_uniform.model = glm::translate(
        glm::mat4(1.0f),
        glm::vec3(world.x, 0.0f, world.z)
    );

    SDL_PushGPUVertexUniformData(
        cmd, 0, &scene_uniform, sizeof(scene_uniform)
    );

    bindMesh(pass, model);

    SDL_DrawGPUIndexedPrimitives(
        pass,
        model.indexCount(),
        1,
        0,
        0,
        0
    );
}
