#pragma once

#include <cstdint>
#include <vector>

#include <bgfx/bgfx.h>
#include <glm/mat4x4.hpp>

#include "mesh.h"

namespace city {

/// Owns every GPU-side object: the terrain buffers, the terrain program, and — when
/// running headless — an offscreen colour target the frame can be read back from.
///
/// One instance, created after `bgfx::init` and destroyed before `bgfx::shutdown`.
class Renderer {
public:
    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    /// `width`/`height` are the drawable size. `offscreen` renders into a texture
    /// instead of the window, which is what lets a run produce a PNG without
    /// showing anything.
    ///
    /// The Bevy build got its light from a `DirectionalLight` entity; this is the
    /// same light expressed as two uniforms. Direction is the normalized position
    /// it was spawned at, pointing back at the map centre — i.e. towards the light.
    bool init(uint32_t width, uint32_t height, bool offscreen);
    void shutdown();

    /// Creates (first call) or rewrites (later calls) the terrain buffers. The mesh
    /// is rebuilt in place on every click, and its size never changes.
    void set_terrain(const MeshData& mesh);

    /// Creates (first call) or rewrites (later calls) the tile grid line list.
    void set_grid(const std::vector<GridVertex>& lines);

    /// Clears the view, sets up the camera and submits the terrain.
    void draw(const glm::mat4& view, const glm::mat4& projection);

    /// Copies the offscreen target back to CPU memory and writes a PNG.
    ///
    /// bgfx will not let a render target be read directly, and the copy lands a
    /// frame or two later, so this blits into a read-back texture and pumps frames
    /// until the data is there. Blocking from the caller's point of view: when this
    /// returns, the file is on disk.
    bool write_screenshot(const char* path);

private:
    void destroy_offscreen();

    bgfx::ProgramHandle program_ = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout layout_;

    bgfx::DynamicVertexBufferHandle vertexBuffer_ = BGFX_INVALID_HANDLE;
    bgfx::DynamicIndexBufferHandle indexBuffer_ = BGFX_INVALID_HANDLE;
    uint32_t indexCount_ = 0;

    bgfx::UniformHandle lightDirectionUniform_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle ambientUniform_ = BGFX_INVALID_HANDLE;

    bgfx::ProgramHandle gridProgram_ = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout gridLayout_;
    bgfx::DynamicVertexBufferHandle gridBuffer_ = BGFX_INVALID_HANDLE;
    uint32_t gridVertexCount_ = 0;

    bgfx::FrameBufferHandle frameBuffer_ = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle colorTexture_ = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle depthTexture_ = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle readbackTexture_ = BGFX_INVALID_HANDLE;

    uint32_t width_ = 0;
    uint32_t height_ = 0;
    bool offscreen_ = false;
};

} // namespace city
