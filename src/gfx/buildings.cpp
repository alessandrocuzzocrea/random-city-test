#include "gfx/buildings.h"

#include <string>
#include <utility>

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <glm/gtc/matrix_transform.hpp>

#include "events/event_bus.h"
#include "events/events.h"
#include "game/building_definitions.h"
#include "game/grid.h"
#include "gfx/gfx.h"
#include "gfx/render_pipeline.h"
#include "gfx/scene_uniform.h"

Buildings::Model::Model(
    Mesh&& new_mesh,
    const glm::vec3& min_corner,
    const glm::vec3& max_corner
)
    : mesh(std::move(new_mesh)),
      bounds_min(min_corner),
      bounds_max(max_corner)
{
}

Buildings::Buildings(
    GFX& gfx,
    SDL_GPUTextureFormat color_format,
    SDL_GPUTextureFormat depth_format
)
    : gfx(gfx)
{
    pipeline = createRenderPipeline(
        gfx,
        "shaders/mesh.vert.spv",
        "shaders/mesh.frag.spv",
        SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        SDL_GPU_CULLMODE_BACK,
        true,
        color_format,
        depth_format
    );

    preview_pipeline = createRenderPipeline(
        gfx,
        "shaders/mesh.vert.spv",
        "shaders/mesh_preview.frag.spv",
        SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        SDL_GPU_CULLMODE_BACK,
        false,
        color_format,
        depth_format,
        true
    );
}

Buildings::~Buildings()
{
    if (pipeline)
    {
        SDL_ReleaseGPUGraphicsPipeline(gfx.device(), pipeline);
        pipeline = nullptr;
    }

    if (preview_pipeline)
    {
        SDL_ReleaseGPUGraphicsPipeline(gfx.device(), preview_pipeline);
        preview_pipeline = nullptr;
    }
}

bool Buildings::valid() const
{
    return pipeline != nullptr && preview_pipeline != nullptr;
}

bool Buildings::load(
    EventBus& event_bus,
    const BuildingDefinitions& definitions
)
{
    for (const BuildingDefinition& definition : definitions.definitions())
    {
        Assimp::Importer importer;

        const aiScene* scene = importer.ReadFile(
            definition.model_path,
            aiProcess_Triangulate | aiProcess_PreTransformVertices
        );

        if (!scene)
        {
            event_bus.publish(LogMessage{
                "buildings: failed to load " + definition.model_path +
                ": " + importer.GetErrorString()
            });
            continue;
        }

        MeshData data;

        for (unsigned int i = 0; i < scene->mNumMeshes; i++)
        {
            MeshData part = GFX::extractMesh(scene->mMeshes[i]);

            const std::uint32_t vertex_offset =
                static_cast<std::uint32_t>(data.vertices.size());

            data.vertices.insert(
                data.vertices.end(),
                part.vertices.begin(),
                part.vertices.end()
            );

            for (std::uint32_t index : part.indices)
            {
                data.indices.push_back(vertex_offset + index);
            }
        }

        if (data.vertices.empty())
        {
            event_bus.publish(LogMessage{
                "buildings: no geometry in " + definition.model_path
            });
            continue;
        }

        glm::vec3 bounds_min(
            data.vertices[0].x,
            data.vertices[0].y,
            data.vertices[0].z
        );
        glm::vec3 bounds_max = bounds_min;

        for (const Vertex& vertex : data.vertices)
        {
            if (vertex.x < bounds_min.x)
            {
                bounds_min.x = vertex.x;
            }
            if (vertex.y < bounds_min.y)
            {
                bounds_min.y = vertex.y;
            }
            if (vertex.z < bounds_min.z)
            {
                bounds_min.z = vertex.z;
            }
            if (vertex.x > bounds_max.x)
            {
                bounds_max.x = vertex.x;
            }
            if (vertex.y > bounds_max.y)
            {
                bounds_max.y = vertex.y;
            }
            if (vertex.z > bounds_max.z)
            {
                bounds_max.z = vertex.z;
            }
        }

        Mesh mesh(gfx, data);

        if (!mesh.valid())
        {
            event_bus.publish(LogMessage{
                "buildings: failed to upload " + definition.model_path
            });
            continue;
        }

        by_name.emplace(definition.name, models.size());
        models.emplace_back(std::move(mesh), bounds_min, bounds_max);
    }

    event_bus.publish(LogMessage{
        "buildings: loaded " + std::to_string(models.size()) + " model(s)"
    });

    return !models.empty();
}

void Buildings::draw(
    SDL_GPUCommandBuffer* cmd,
    SDL_GPURenderPass* pass,
    const glm::mat4& view_projection,
    const std::vector<BuildingPlacement>& placements,
    std::uint32_t terrain_cells,
    const BuildingPlacement* preview
) const
{
    if (!pipeline || !preview_pipeline || models.empty())
    {
        return;
    }

    SDL_BindGPUGraphicsPipeline(pass, pipeline);

    for (const BuildingPlacement& placement : placements)
    {
        drawPlacement(cmd, pass, view_projection, placement, terrain_cells);
    }

    if (preview)
    {
        SDL_BindGPUGraphicsPipeline(pass, preview_pipeline);
        drawPlacement(cmd, pass, view_projection, *preview, terrain_cells);
    }
}

void Buildings::drawPlacement(
    SDL_GPUCommandBuffer* cmd,
    SDL_GPURenderPass* pass,
    const glm::mat4& view_projection,
    const BuildingPlacement& placement,
    std::uint32_t terrain_cells
) const
{
    const auto found = by_name.find(placement.name);

    if (found == by_name.end())
    {
        return;
    }

    const Model& model = models[found->second];

    const glm::vec3 world = cell_position_to_world(
        static_cast<float>(placement.cell_x),
        static_cast<float>(placement.cell_z),
        terrain_cells
    );

    const glm::vec3 model_center = (model.bounds_min + model.bounds_max) * 0.5f;
    const glm::vec3 footprint_center = glm::vec3(
        world.x + static_cast<float>(placement.width_m) * 0.5f,
        0.0f,
        world.z + static_cast<float>(placement.depth_m) * 0.5f
    );

    SceneUniform scene_uniform = {};
    scene_uniform.view_projection = view_projection;
    scene_uniform.model = glm::translate(
        glm::mat4(1.0f),
        glm::vec3(
            footprint_center.x - model_center.x,
            -model.bounds_min.y,
            footprint_center.z - model_center.z
        )
    );

    SDL_PushGPUVertexUniformData(
        cmd, 0, &scene_uniform, sizeof(scene_uniform)
    );

    bindMesh(pass, model.mesh);

    SDL_DrawGPUIndexedPrimitives(
        pass,
        model.mesh.indexCount(),
        1,
        0,
        0,
        0
    );
}
