// Random city test — SDL3 + bgfx port of the Bevy playground.
//
// Play it:                ./random_city
// Logic-only smoke test:  ./random_city --headless --wait-frames 60
// Headless screenshot:    ./random_city --headless --wait-frames 10 --output shot.png
//
// Layout: cli.h parses argv, camera.h does the orbit maths, the world pipeline
// (terrain/mesh/edit) is renderer-free, and render.h owns everything GPU-side.

#include <SDL3/SDL.h>
#include <bgfx/bgfx.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include <glm/vec2.hpp>

#include "camera.h"
#include "cli.h"
#include "edit.h"
#include "mesh.h"
#include "render.h"
#include "terrain.h"

namespace {

/// Everything bgfx needs to draw somewhere, plus the SDL window it came from.
///
/// `bgfx::Init` is kept around instead of being thrown away after startup because
/// it is also where the surface settings live: resizing means updating
/// `init.swapChain` and handing the same struct back to `bgfx::reset`. Keeping one
/// copy is what stops the two from disagreeing.
///
/// On macOS the handle is an `NSWindow*`, on Windows an `HWND`, on Linux a
/// `Display*` (in `ndt`) plus an X11 window id. bgfx has no SDL3 entry point, so
/// pulling these out of SDL's window properties is our job.
struct Surface {
    SDL_Window* window = nullptr;
    bgfx::Init init;
};

/// `hidden` creates the window without showing it: bgfx's Metal and GL backends
/// need a real drawable, so a headless run still needs a window — it is just never
/// presented. The Bevy build had the same constraint ("even headless needs a GPU").
bool open_window(int width, int height, bool hidden, Surface& out) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return false;
    }

    Uint32 flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (hidden) {
        flags |= SDL_WINDOW_HIDDEN;
    }
    out.window = SDL_CreateWindow("random city test", width, height, flags);
    if (out.window == nullptr) {
        std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        return false;
    }

    bgfx::SwapChain& swapChain = out.init.swapChain;
    const SDL_PropertiesID props = SDL_GetWindowProperties(out.window);
#if defined(__APPLE__)
    swapChain.nwh = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
#elif defined(_WIN32)
    swapChain.nwh = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#elif defined(__linux__)
    swapChain.ndt = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
    swapChain.nwh = reinterpret_cast<void*>(static_cast<uintptr_t>(
        SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0)));
#endif

    if (swapChain.nwh == nullptr) {
        std::fprintf(stderr, "SDL: no native window handle for this video driver\n");
        return false;
    }

    // Drawable size, not window size: on a Retina screen they differ by 2x.
    SDL_GetWindowSizeInPixels(out.window, &width, &height);
    swapChain.width = static_cast<uint32_t>(width);
    swapChain.height = static_cast<uint32_t>(height);

    // vsync while a human is watching, off when the frames only go into a file.
    out.init.reset = hidden ? BGFX_RESET_NONE : BGFX_RESET_VSYNC;
    out.init.type = bgfx::RendererType::Count; // automatic: Metal on macOS, D3D/Vulkan elsewhere
    return true;
}

/// bgfx reports problems through a callback instead of return codes, so without this
/// a failed handle just comes back invalid and says nothing. stderr, because these
/// are the messages worth reading when something is wrong.
struct LogCallback : bgfx::CallbackI {
    void fatal(const char* filePath, uint16_t line, bgfx::Fatal::Enum code,
               const char* message) override {
        std::fprintf(stderr, "bgfx fatal: %s:%u (code %d) %s\n", filePath, line,
                     static_cast<int>(code), message);
        std::abort();
    }
    void traceVargs(const char* filePath, uint16_t line, const char* format,
                    va_list argumentList) override {
        std::fprintf(stderr, "bgfx %s:%u: ", filePath, line);
        std::vfprintf(stderr, format, argumentList);
        std::fputc('\n', stderr);
    }
    void profilerBegin(const char*, uint32_t, const char*, uint16_t) override {}
    void profilerBeginLiteral(const char*, uint32_t, const char*, uint16_t) override {}
    void profilerEnd() override {}
    uint32_t cacheReadSize(uint64_t) override { return 0; }
    bool cacheRead(uint64_t, void*, uint32_t) override { return false; }
    void cacheWrite(uint64_t, const void*, uint32_t) override {}
    void screenShot(const char*, uint32_t, uint32_t, uint32_t, bgfx::TextureFormat::Enum,
                    const void*, uint32_t, bool) override {}
    void captureBegin(uint32_t, uint32_t, uint32_t, bgfx::TextureFormat::Enum, bool) override {}
    void captureEnd() override {}
    void captureFrame(const void*, uint32_t) override {}
};

bool init_bgfx(const Surface& surface) {
    static LogCallback callback;
    bgfx::Init init = surface.init;
    init.callback = &callback;

    if (!bgfx::init(init)) {
        std::fprintf(stderr, "bgfx::init failed (no usable graphics backend)\n");
        return false;
    }
    std::printf("renderer: %s\n", bgfx::getRendererName(bgfx::getRendererType()));
    return true;
}

/// Drawable size of the window in pixels.
glm::vec2 window_size(const Surface& surface) {
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(surface.window, &width, &height);
    return {static_cast<float>(width), static_cast<float>(height)};
}

} // namespace

int main(int argc, char** argv) {
    const city::ParseResult parsed = city::parse_options(argc, argv);
    switch (parsed.status) {
    case city::ParseStatus::ExitSuccess:
        return 0;
    case city::ParseStatus::ExitFailure:
        return 2;
    case city::ParseStatus::Ok:
        break;
    }
    const city::Options& cli = parsed.options;

    Surface surface;
    if (!open_window(cli.width, cli.height, cli.headless, surface)) {
        return 1;
    }
    if (!init_bgfx(surface)) {
        return 1;
    }

    // A headless run draws into an offscreen target — that is the whole point of it —
    // and a windowed run needs one only to save a screenshot.
    const bool capture = cli.headless || cli.output.has_value();
    const glm::vec2 drawable = window_size(surface);

    city::RendererConfig config;
    if (!cli.headless) {
        config.windowWidth = static_cast<uint32_t>(drawable.x);
        config.windowHeight = static_cast<uint32_t>(drawable.y);
    }
    if (capture) {
        config.captureWidth = static_cast<uint32_t>(cli.width);
        config.captureHeight = static_cast<uint32_t>(cli.height);
    }

    city::Renderer renderer;
    if (!renderer.init(config)) {
        bgfx::shutdown();
        return 1;
    }

    city::Terrain terrain = city::Terrain::generate();
    renderer.set_terrain(city::build_terrain_mesh(terrain));
    renderer.set_grid(city::build_grid_lines(terrain));

    city::CameraOrbit orbit;
    bool running = true;
    int frames = 0;
    uint64_t lastTick = SDL_GetTicksNS();
    const uint64_t start = lastTick;

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_QUIT:
                running = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                if (event.key.key == SDLK_ESCAPE) {
                    running = false;
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN: {
                const int delta = event.button.button == SDL_BUTTON_LEFT    ? 1
                                  : event.button.button == SDL_BUTTON_RIGHT ? -1
                                                                            : 0;
                if (delta == 0 || cli.headless) {
                    break;
                }
                // SDL reports the cursor in window points; the render target is in
                // pixels. On a Retina screen those differ by 2x, and skipping the
                // scale puts every click in the wrong cell near the edge.
                float mouseX = 0.0f;
                float mouseY = 0.0f;
                SDL_GetMouseState(&mouseX, &mouseY);
                int windowWidth = 0;
                int windowHeight = 0;
                SDL_GetWindowSize(surface.window, &windowWidth, &windowHeight);
                const glm::vec2 pixel(mouseX * drawable.x / static_cast<float>(windowWidth),
                                      mouseY * drawable.y / static_cast<float>(windowHeight));

                const city::Ray ray = city::screen_ray(orbit, pixel, window_size(surface));
                if (city::terraform_at_ray(terrain, ray, delta).has_value()) {
                    // Same frame as the click, so a click never shows a stale tile.
                    renderer.set_terrain(city::build_terrain_mesh(terrain));
                    renderer.set_grid(city::build_grid_lines(terrain));
                }
                break;
            }
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
                const glm::vec2 size = window_size(surface);
                surface.init.swapChain.width = static_cast<uint32_t>(size.x);
                surface.init.swapChain.height = static_cast<uint32_t>(size.y);
                // `reset` resizes the back-buffer; moving the window is SDL's job.
                bgfx::reset(surface.init.reset, &surface.init.swapChain);
                renderer.set_window_size(static_cast<uint32_t>(size.x),
                                         static_cast<uint32_t>(size.y));
                break;
            }
            default:
                break;
            }
        }

        // Held keys, not events: WASD is a "while down" input, and the platform
        // key-repeat rate has no business deciding camera speed.
        const uint64_t now = SDL_GetTicksNS();
        const float dt = static_cast<float>(now - lastTick) / 1e9f;
        lastTick = now;
        const bool* keys = SDL_GetKeyboardState(nullptr);
        const float yawAxis =
            (keys[SDL_SCANCODE_D] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_A] ? 1.0f : 0.0f);
        const float pitchAxis =
            (keys[SDL_SCANCODE_S] ? 1.0f : 0.0f) - (keys[SDL_SCANCODE_W] ? 1.0f : 0.0f);
        city::advance_orbit(orbit, yawAxis, pitchAxis, dt);

        renderer.draw(orbit);
        bgfx::frame();

        ++frames;
        if (cli.headless && frames >= cli.waitFrames) {
            running = false;
        }
    }

    const double seconds = static_cast<double>(SDL_GetTicksNS() - start) / 1e9;
    std::printf("%d frames in %.3fs (%.1f fps)\n", frames, seconds, frames / seconds);

    int exitCode = 0;
    if (cli.output.has_value()) {
        // The readback is blocking, so by the time this returns the file is on disk —
        // no observer, no polling for the file.
        if (!renderer.write_screenshot(cli.output->c_str())) {
            exitCode = 1;
        } else {
            std::printf("capture written to %s\n", cli.output->c_str());
        }
    }

    renderer.shutdown();
    bgfx::shutdown();
    SDL_DestroyWindow(surface.window);
    SDL_Quit();
    return exitCode;
}
