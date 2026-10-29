// Random city test — SDL3 + bgfx port of the Bevy playground.
//
// Play it:                ./random_city
// Logic-only smoke test:  ./random_city --headless --wait-frames 60
// Headless screenshot:    ./random_city --headless --wait-frames 10 --output shot.png
//
// Step 1: window, bgfx device, and a frame loop that clears the screen.

#include <SDL3/SDL.h>
#include <bgfx/bgfx.h>

#include <cstdint>
#include <cstdio>

#include "cli.h"

namespace {

/// Background colour, packed 0xrrggbbaa — the order bgfx's clear call expects.
constexpr uint32_t CLEAR_COLOR = 0x232426ff;

/// bgfx draws in "views". One scene view is all this app needs: terrain first,
/// then the grid overlay, submitted into the same view in order.
constexpr bgfx::ViewId SCENE_VIEW = 0;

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

bool init_bgfx(const Surface& surface) {
    if (!bgfx::init(surface.init)) {
        std::fprintf(stderr, "bgfx::init failed (no usable graphics backend)\n");
        return false;
    }
    std::printf("renderer: %s\n", bgfx::getRendererName(bgfx::getRendererType()));
    return true;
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

    bool running = true;
    int frames = 0;
    const uint64_t start = SDL_GetTicksNS();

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
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
                int width = 0;
                int height = 0;
                SDL_GetWindowSizeInPixels(surface.window, &width, &height);
                surface.init.swapChain.width = static_cast<uint32_t>(width);
                surface.init.swapChain.height = static_cast<uint32_t>(height);
                // `reset` resizes the back-buffer; moving the window is SDL's job.
                bgfx::reset(surface.init.reset, &surface.init.swapChain);
                break;
            }
            default:
                break;
            }
        }

        const bgfx::SwapChain& swapChain = surface.init.swapChain;
        bgfx::setViewRect(SCENE_VIEW, 0, 0, static_cast<uint16_t>(swapChain.width),
                          static_cast<uint16_t>(swapChain.height));
        bgfx::setViewClear(SCENE_VIEW, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, CLEAR_COLOR, 1.0f, 0);
        bgfx::touch(SCENE_VIEW);
        bgfx::frame();

        ++frames;
        if (cli.headless && frames >= cli.waitFrames) {
            running = false;
        }
    }

    const double seconds = static_cast<double>(SDL_GetTicksNS() - start) / 1e9;
    std::printf("%d frames in %.3fs (%.1f fps)\n", frames, seconds, frames / seconds);

    bgfx::shutdown();
    SDL_DestroyWindow(surface.window);
    SDL_Quit();
    return 0;
}
