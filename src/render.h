#pragma once

#include <cstdint>
#include <vector>

#include <bgfx/bgfx.h>

#include "camera.h"
#include "mesh.h"

namespace city {

/// What the renderer draws into. Either size may be zero: without a window there is
/// nothing on screen, and without a capture target there is nothing to save.
///
/// A windowed run asked to save a screenshot has both, and draws the scene twice —
/// once for the window, once for the offscreen target — which is what the Bevy build
/// meant by "screenshot from a real window (handy for comparing against the
/// offscreen render)".
struct RendererConfig {
    uint32_t windowWidth = 0;
    uint32_t windowHeight = 0;
    uint32_t captureWidth = 0;
    uint32_t captureHeight = 0;
};

/// Owns every GPU-side object: programs, buffers, uniforms, and the offscreen colour
/// target a screenshot is read back from.
class Renderer {
public:
    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool init(const RendererConfig& config);
    void shutdown();

    /// New drawable size for the window. The caller is responsible for asking bgfx to
    /// resize its back-buffer; this only keeps the view rect in step.
    void set_window_size(uint32_t width, uint32_t height);

    /// Creates (first call) or rewrites (later calls) the terrain buffers. The mesh
    /// is rebuilt in place on every click, and its size never changes.
    void set_terrain(const MeshData& mesh);

    /// Creates (first call) or rewrites (later calls) the tile grid line list.
    void set_grid(const std::vector<GridVertex>& lines);

    /// Clears and draws the terrain and grid into every configured target.
    void draw(const CameraOrbit& orbit);

    /// Copies the offscreen target back to CPU memory and writes a PNG.
    ///
    /// bgfx will not let a render target be read directly, and the copy lands a frame
    /// or two later, so this blits into a read-back texture and pumps frames until the
    /// data is there. Blocking from the caller's point of view: when this returns, the
    /// file is on disk.
    bool write_screenshot(const char* path);

private:
    void shutdown_video();
    void draw_scene(bgfx::ViewId view, const glm::mat4& viewMatrix,
                    const glm::mat4& projection) const;

    RendererConfig config_;

    bgfx::ProgramHandle terrainProgram_ = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout terrainLayout_;
    bgfx::UniformHandle lightDirectionUniform_ = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle ambientUniform_ = BGFX_INVALID_HANDLE;

    bgfx::DynamicVertexBufferHandle terrainVertices_ = BGFX_INVALID_HANDLE;
    bgfx::DynamicIndexBufferHandle terrainIndices_ = BGFX_INVALID_HANDLE;
    uint32_t terrainIndexCount_ = 0;

    bgfx::ProgramHandle gridProgram_ = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout gridLayout_;
    bgfx::DynamicVertexBufferHandle gridVertices_ = BGFX_INVALID_HANDLE;
    uint32_t gridVertexCount_ = 0;

    bgfx::FrameBufferHandle captureFrameBuffer_ = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle captureColor_ = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle captureDepth_ = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle captureReadback_ = BGFX_INVALID_HANDLE;
};

} // namespace city
