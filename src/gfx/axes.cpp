#include "gfx/axes.h"

#include "gfx/gfx.h"
#include "gfx/render_pipeline.h"
#include "gfx/vertex.h"

namespace {

const float kArrowLength = 4.0f;
const float kArrowheadLength = 0.5f;
const float kShaftLength = kArrowLength - kArrowheadLength;
const float kShaftHalfWidth = 0.05f;
const float kArrowheadHalfWidth = 0.18f;
const float kLabelOffset = 0.35f;

const float kAxisX = 0.0f;
const float kAxisY = 1.0f;
const float kAxisZ = 2.0f;

void add_vertex(
    MeshData& data,
    const glm::vec3& position,
    float axis
)
{
    data.vertices.push_back(Vertex{
        position.x, position.y, position.z,
        0.0f, 0.0f, 0.0f,
        axis, 0.0f
    });
}

void append_box(
    MeshData& data,
    const glm::vec3& min,
    const glm::vec3& max,
    float axis
)
{
    const glm::vec3 corners[8] = {
        { min.x, min.y, min.z },
        { max.x, min.y, min.z },
        { max.x, max.y, min.z },
        { min.x, max.y, min.z },
        { min.x, min.y, max.z },
        { max.x, min.y, max.z },
        { max.x, max.y, max.z },
        { min.x, max.y, max.z },
    };

    const std::uint32_t first =
        static_cast<std::uint32_t>(data.vertices.size());

    for (const glm::vec3& corner : corners) {
        add_vertex(data, corner, axis);
    }

    const std::uint32_t faces[6][4] = {
        { 4, 5, 6, 7 },
        { 1, 0, 3, 2 },
        { 5, 1, 2, 6 },
        { 0, 4, 7, 3 },
        { 7, 6, 2, 3 },
        { 0, 1, 5, 4 },
    };

    for (const auto& face : faces) {
        data.indices.push_back(first + face[0]);
        data.indices.push_back(first + face[1]);
        data.indices.push_back(first + face[2]);
        data.indices.push_back(first + face[0]);
        data.indices.push_back(first + face[2]);
        data.indices.push_back(first + face[3]);
    }
}

void append_pyramid(
    MeshData& data,
    const glm::vec3& center,
    const glm::vec3& half_u,
    const glm::vec3& half_v,
    const glm::vec3& apex,
    float axis
)
{
    const glm::vec3 corners[4] = {
        center - half_u - half_v,
        center + half_u - half_v,
        center + half_u + half_v,
        center - half_u + half_v,
    };

    const std::uint32_t first =
        static_cast<std::uint32_t>(data.vertices.size());

    for (const glm::vec3& corner : corners) {
        add_vertex(data, corner, axis);
    }

    const std::uint32_t apex_index = first + 4;
    add_vertex(data, apex, axis);

    for (std::uint32_t i = 0; i < 4; ++i) {
        const std::uint32_t a = first + i;
        const std::uint32_t b = first + (i + 1) % 4;
        data.indices.push_back(a);
        data.indices.push_back(b);
        data.indices.push_back(apex_index);
    }

    data.indices.push_back(first);
    data.indices.push_back(first + 1);
    data.indices.push_back(first + 2);
    data.indices.push_back(first);
    data.indices.push_back(first + 2);
    data.indices.push_back(first + 3);
}

} // namespace

MeshData Axes::build_axis_mesh()
{
    MeshData result;

    const float shaft = kShaftLength;
    const float half_shaft = kShaftHalfWidth;
    const float half_head = kArrowheadHalfWidth;

    // X axis
    append_box(
        result,
        glm::vec3(0.0f, -half_shaft, -half_shaft),
        glm::vec3(shaft, half_shaft, half_shaft),
        kAxisX
    );
    append_pyramid(
        result,
        glm::vec3(shaft, 0.0f, 0.0f),
        glm::vec3(0.0f, half_head, 0.0f),
        glm::vec3(0.0f, 0.0f, half_head),
        glm::vec3(kArrowLength, 0.0f, 0.0f),
        kAxisX
    );

    // Y axis
    append_box(
        result,
        glm::vec3(-half_shaft, 0.0f, -half_shaft),
        glm::vec3(half_shaft, shaft, half_shaft),
        kAxisY
    );
    append_pyramid(
        result,
        glm::vec3(0.0f, shaft, 0.0f),
        glm::vec3(half_head, 0.0f, 0.0f),
        glm::vec3(0.0f, 0.0f, half_head),
        glm::vec3(0.0f, kArrowLength, 0.0f),
        kAxisY
    );

    // Z axis
    append_box(
        result,
        glm::vec3(-half_shaft, -half_shaft, 0.0f),
        glm::vec3(half_shaft, half_shaft, shaft),
        kAxisZ
    );
    append_pyramid(
        result,
        glm::vec3(0.0f, 0.0f, shaft),
        glm::vec3(half_head, 0.0f, 0.0f),
        glm::vec3(0.0f, half_head, 0.0f),
        glm::vec3(0.0f, 0.0f, kArrowLength),
        kAxisZ
    );

    return result;
}

Axes::Axes(
    GFX& gfx,
    SDL_GPUTextureFormat color_format,
    SDL_GPUTextureFormat depth_format
)
    : gpu(gfx.device()),
      mesh(gfx, build_axis_mesh())
{
    if (!gpu || !mesh.valid()) {
        return;
    }

    pipeline = createRenderPipeline(
        gfx,
        "shaders/axes.vert.spv",
        "shaders/axes.frag.spv",
        SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        SDL_GPU_CULLMODE_NONE,
        true,
        color_format,
        depth_format
    );
}

Axes::~Axes()
{
    if (pipeline) {
        SDL_ReleaseGPUGraphicsPipeline(gpu, pipeline);
        pipeline = nullptr;
    }
}

bool Axes::valid() const
{
    return gpu && mesh.valid() && pipeline;
}

void Axes::draw(SDL_GPURenderPass* pass) const
{
    if (!valid()) {
        return;
    }

    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    bindMesh(pass, mesh);
    SDL_DrawGPUIndexedPrimitives(
        pass,
        mesh.indexCount(),
        1,
        0,
        0,
        0
    );
}

glm::vec3 Axes::x_label_position()
{
    return glm::vec3(kArrowLength + kLabelOffset, 0.0f, 0.0f);
}

glm::vec3 Axes::y_label_position()
{
    return glm::vec3(0.0f, kArrowLength + kLabelOffset, 0.0f);
}

glm::vec3 Axes::z_label_position()
{
    return glm::vec3(0.0f, 0.0f, kArrowLength + kLabelOffset);
}
