# random-city-test

A small 3D playground in **C++ + SDL3 + bgfx**, built with CMake. It used to be a Bevy
(Rust) app; this is the port, keeping the same terrain, the same controls and the same
trick of being able to run **headless** and dump a **screenshot**, which is what makes
it testable.

Right now it renders a 32 x 32 heightmap terrain (each cell `-1`, `0` or `+1`) as one
mesh with a tile grid drawn over it, you can click to raise and lower tiles, and orbit
the camera around it.

---

## Requirements

| | |
|---|---|
| CMake | >= 3.24 |
| Build tool | Ninja recommended (`brew install ninja`), any generator works |
| Compiler | C++20: Apple clang, clang, or MSVC |
| GPU | Metal, D3D11/12 or Vulkan. **Even headless runs need one** — there's no window on screen, but there is still rendering, into an offscreen texture |
| Network | **First configure downloads things** — see [Dependencies](#dependencies) |

Developed and verified on macOS 14 (arm64, Metal). The Windows and Linux window-handle
paths are written but untested.

## Quick start

```bash
cmake -S . -B build -G Ninja
cmake --build build
./build/random_city
```

A window opens on a terraced 32 x 32 landscape: three height levels joined by ramps, with
a tile grid drawn over it.

| input | effect |
|---|---|
| **A** / **D** | swing the camera around the map |
| **W** / **S** | tilt the camera up and down |
| **left click** | raise the tile under the cursor |
| **right click** | lower the tile under the cursor |
| **Esc** | quit (closing the window works too) |

**First build takes about four and a half minutes** on an M3 Pro — 100 s of it is
configure (cloning bgfx, bx, bimg, SDL3 and glm), 170 s of it is compiling them. Every
build after that is seconds, because CMake keeps the checkouts in `build/_deps` and
Ninja only rebuilds what changed.

### Dependencies

All of them are fetched at configure time, so the repo stays source-only:

| | |
|---|---|
| [bgfx](https://github.com/bkaradzic/bgfx) (+ bx, bimg, shaderc) | via [bgfx.cmake](https://github.com/bkaradzic/bgfx.cmake), pinned to a tag |
| [SDL3](https://github.com/libsdl-org/SDL) | window, input, clock |
| [glm](https://github.com/g-truc/glm) | vectors, matrices, quaternions |
| [stb_image_write](https://github.com/nothings/stb) | PNG output — single header, pinned by commit *and* content hash |

`shaderc` is built too: it is what turns `shaders/*.sc` into the compiled blobs the
renderer loads.

### Debug vs release

```cmake
if(NOT CMAKE_BUILD_TYPE ...)
    set(CMAKE_BUILD_TYPE RelWithDebInfo ...)
endif()
```

`RelWithDebInfo` is the same compromise the Rust side made with `opt-level = 1` for your
code and `3` for dependencies: fast enough to play, still debuggable. A default debug
build spends seconds per frame in the dependency code.

---

## The terrain

A 32 x 32 grid of cells, each holding a height of `-1`, `0` or `+1`. It renders as **one
mesh**: a flat-shaded quad per cell — 4,096 vertices, 2,048 triangles, one draw call.

```cpp
constexpr int   GRID  = 32;   // cells per side
constexpr float CELL  = 1.0f; // world size of one cell
constexpr float LEVEL = 1.0f; // world height of one height step

class Terrain { std::vector<int8_t> heights_; };  // heights_[y * GRID + x]
```

### Ramps come from one rule

The mesh is a height field: *corners* get a height, and each cell is a quad between four
of them. A corner's height is the **midpoint between the lowest and the highest of the
(up to four) cells touching it**:

- the middle of a plateau keeps its level (all four cells agree),
- a boundary cell slopes toward its neighbour — that *is* the ramp,
- a cell lower than everything around it keeps a flat floor at half depth.

Which means no ramp tile types, no per-neighbour case analysis, no vertical walls, and
no gaps or T-junctions: the surface is continuous by construction. One number has to
represent up to four cells, so the rule that picks it has to be symmetric — otherwise
rising ground and sinking ground render differently than each other. Taking the
`min` kept every pit at full depth but flattened every isolated peak flush with its
neighbours, so a cell you raised on its own showed no height at all while still being
painted as high ground. The midpoint gives each side half a level, which is why a level
change now ramps over two cells instead of one: `45%` of cells come out flat instead of
`72%` — softer, but honest. Full-height cliffs are not reachable with shared corners at
all; that needs a flat top per cell plus wall quads at the boundaries.
of them. A corner's height is the **lowest of the (up to four) cells touching it**:

- the middle of a plateau keeps its level (all four cells agree),
- a cell next to higher ground slopes up to it — that *is* the ramp,
- a cell lower than everything around it keeps a flat floor.

Which means no ramp tile types, no per-neighbour case analysis, no vertical walls, and
no gaps or T-junctions: the surface is continuous by construction. One number has to
represent up to four cells, so whichever side it takes the surface lands half a level
away from the stored heights — and that side *is* the look. The lowest puts the ramp on
the high side, so a level change renders as one crisp 45 degree face with flat ground on
both sides. The symmetric midpoint rule spreads every ramp over two cells; it was tried,
and the map stops reading as terraces and turns into undifferentiated rolling hills.
That is why `min` is here even though it is not neutral.

Two consequences, both deliberate. Flat cells are `72%` of the map rather than `45%` —
that ratio is what makes it read as terraces, and a test pins it. And a lone cell one
level above its four neighbours has all four corners clamped down to them, so it renders
flush with the ground and raising a single cell in the editor is invisible; a test bounds
how many cells that can affect. Full-height cliffs are not reachable with shared corners
at all; that needs a flat top per cell plus wall quads at the boundaries.

### Things to know before you touch it

- **Heights are levels, not units.** `-1/0/+1` are discrete steps; `LEVEL` is how tall a
  step looks. `LEVEL = 1.0` with `CELL = 1.0` makes a full-level ramp **45°**; a corner
  that sits half a level above its neighbour's ramps at **26.6°**.
  step looks. `LEVEL = 1.0` with `CELL = 1.0` makes every ramp **45°**, because a corner
  always lands exactly on a level.
  Gameplay code thinks in levels, rendering thinks in units.
- **`corner_world` is the mapping to keep honest.** Grid `x` → world `x`, grid `y` →
  world `z`, `- half` to centre the map on the origin — and it hands back **corners**,
  not cell centres: a cell sits between corners `(x, y)` and `(x + 1, y + 1)`.
- **Each quad lists its corners counter-clockwise seen from above.** Get it backwards
  and the cell silently disappears rather than erroring. The flag that matches this
  winding is `BGFX_STATE_CULL_CW`; `CULL_CCW` throws away every top face and leaves only
  the walls. That is *measured*, and an earlier version of this note said the opposite.
- **One normal per cell, not per triangle.** A tilted quad then shades as a single ramp
  face instead of two triangles with a crease down the diagonal.
- **The index buffer is 32-bit and says so.** `mesh.indices` is `uint32_t`, so the buffer
  is created with `BGFX_BUFFER_INDEX32` and the draw passes the count explicitly. Leave
  the flag off and bgfx reads the same bytes as 16-bit pairs, draws twice as many
  indices as exist and stitches triangles between unrelated cells — which looks like a
  warped, spiky terrain rather than an error. Worth knowing how long that hid: the
  garbage was half culled, and the surviving half was convincing enough to pass for a
  real landscape through three rounds of geometry changes.
- **Colour lives in the vertices, not the shader.** `ground_color` writes a colour per
  level (dirt → grass → dry sand), packed as normalized **ABGR** bytes because that is
  what bgfx's `a_color0` means. Four floats would also work; the packed byte is what
  `bgfx::VertexLayout` wants by default.

### The landscape itself

`Terrain::generate` is the only function that decides what the map looks like: two
octaves of hashed value noise (`hash01` + `value_noise`, no dependencies) squeezed into
three levels. Those two constants (`0.68`, `3.2`) and the octave divisors are the style
dial. Nothing else cares what generates the heights — swap in a real noise library
whenever you want more control.

---

## Rendering

bgfx is a thin layer over Metal/D3D/Vulkan/GL, not an engine: it has no scene graph, no
materials, no asset pipeline. Everything the Bevy build got for free is written here.

**Shaders are compiled at build time into the executable.** `shaderc` turns
`shaders/*.sc` into C headers of raw bytes, one per backend profile (Metal on macOS,
DXBC/DXIL on Windows, SPIR-V/GLSL/ESSL elsewhere), and `bgfx::createEmbeddedShader`
picks the one matching the device that came up. No shader files at runtime, no
asset-root resolution to get wrong.

**Draw order within a frame** is by view id: view 0 is the window, view 1 is the offscreen
capture target (only when a screenshot is wanted), view 2 is where the screenshot blit
runs. Within a view, submits run in order: terrain first, then the grid on top.

**Lighting** is one directional light plus flat ambient, as uniforms — the same setup the
Rust scene spawned as a `DirectionalLight` entity. **There are no shadows**: that light
had `shadow_maps_enabled: true`, and this does not. A shadow map is a second pass, a
depth texture and a light-space matrix; it is the obvious next thing to add.

**Colour is sRGB-decoded, lit, then re-encoded** in the fragment shader. The per-cell
colours are authored in sRGB, and multiplying sRGB numbers by light is what makes ports
of a Bevy scene look muddy next to the original. There is no tonemapping step, so do not
expect pixel-identical output against the Bevy build.

**Line width is one pixel**, always. That happens to be what the Rust side asked for.

---

## The grid, and editing the map

`build_grid_lines` emits a line list: one segment per cell edge, corner to corner, each
endpoint `GRID_LIFT` (0.02) above the corner heights — so the lines climb ramps *with*
the mesh instead of floating over them, and that lift is the only thing stopping the
lines and triangles z-fighting. It is rebuilt only when the terrain changes; the Bevy
version rebuilt it every frame because `Gizmos` is immediate mode.

Clicks become cells with a ray. `screen_ray` turns a pixel back into a world ray (the
inverse of the view-projection at both depth ends, which is what Bevy's
`viewport_to_world` did), and `ray_to_cell` walks that ray until it drops below the
ground, then bisects to find where it crossed. Because the ground is a height field,
"did the ray hit it" is only a height comparison — no triangle intersection. `surface_height`
splits each cell along the same diagonal the mesh does, so what you click and what you
see cannot disagree.

The renderer then rewrites the terrain buffers in place (`bgfx::update` on dynamic
buffers), in the same frame as the click, so you never see a stale tile.

> Watch out: SDL reports the cursor in window *points*, while the render target is in
> *pixels*. On a Retina screen those differ by 2x, and skipping the scale puts every
> click in the wrong cell.

To look at it without a window:

```bash
./build/random_city --headless --wait-frames 10 --output terrain.png
```

---

## Command line

| Flag | Default | Meaning |
|---|---|---|
| `--headless` | off | Don't show a window. Renders to an offscreen image instead |
| `--wait-frames <N>` | `10` | Frames to run before taking the screenshot. In a headless run without `--output`, the app exits after `N` frames |
| `--output <PATH>` | none | Where to save the screenshot. The run **ends** once the file is written |
| `--width <N>` | `1280` | Offscreen render width |
| `--height <N>` | `720` | Offscreen render height |

`--headless` still creates a **hidden** window: bgfx's Metal and GL backends need a real
drawable, so on this stack "no window at all" is not a thing (the Bevy build had the same
constraint, it just hid it better).

### Examples

```bash
# Play it (windowed, runs until you close it)
./build/random_city

# Logic-only smoke test: no visible window, 60 frames, then exit
./build/random_city --headless --wait-frames 60

# Headless screenshot: no visible window, 10 frames of warm-up, save a PNG, exit
./build/random_city --headless --wait-frames 10 --output shot.png

# A bigger offscreen frame
./build/random_city --headless --width 1920 --height 1080 --output wide.png

# Screenshot from a real window (handy for comparing against the offscreen render)
./build/random_city --wait-frames 20 --output windowed.png
```

A windowed run with `--output` draws the scene twice — once to the window, once to the
offscreen target that gets saved.

### Exit codes

| Code | When |
|---|---|
| `0` | Normal quit (you closed the window), a headless run finished its frame budget, or the screenshot was written |
| `1` | Rendering could not start (no usable GPU backend, shader failed, capture target failed) or the PNG could not be written |
| `2` | Bad command line (unknown flag, missing value, `--width 0`) |

Non-zero on failure is what makes this usable in CI — a missing screenshot fails the job
instead of passing quietly.

### How capture works, and why there is no `--capture-timeout`

The Rust version had to poll for the screenshot file: the capture was asynchronous and
landed "whenever it landed". Here it is one blocking call. Under the hood bgfx will not
let a **render target** be read directly, and `bgfx::read` returns the frame number the
copy completes at rather than waiting, so `write_screenshot` blits the colour target into
a `BGFX_TEXTURE_READ_BACK` texture and pumps frames until that number is reached. The
caller cannot tell: when it returns, the file is on disk.

---

## Testing

```bash
ctest --test-dir build --output-on-failure
```

One test binary, `world_test`, covers the world pipeline end to end on the CPU — no
window, no GPU, no shaders, so it runs anywhere CMake does:

- the generator only emits levels the renderer has colours for,
- inverting the terrain mirrors every corner height (the rule that picks a corner must
  not favour rising over sinking ground), and every cell renders on the side of the
  ground its level claims — a raised cell you cannot see is a bug,
- every ramp is one cell wide and one level tall, and more than 60% of the map is flat —
  the two numbers that make it read as terraces rather than rolling hills (a switch back
  to the symmetric midpoint rule fails here), and only a bounded handful of cells are
  clamped off their own level by the `min` rule,
- the mesh comes out as one quad per cell (4 vertices, 2 triangles each), and every
  normal points up (catches a flipped cross product, which would otherwise just make the
  terrain disappear),
- the grid has two endpoints per cell edge, each exactly `GRID_LIFT` above its corner,
- a ray straight down onto **all 1024** cell centres hits that cell (the click path), and
  a ray that goes past the map misses instead of hitting its rim,
- clicking raises, lowers, and clamps at both levels; a click beside the map changes
  nothing,
- project a point to a pixel, unproject it back, and the ray passes through the original
  point — the piece with the most ways to be subtly wrong,
- the projection maps the near plane to depth 0 and the far plane to 1 (plain
  `glm::perspective` is -1..1 and would look almost right),
- one second of held yaw turns by `ORBIT_SPEED`, and pitch clamps at both ends.

Several of these have been checked by planting the bug they are meant to catch: a
transposed cell mapping, a flipped cross product, a missing grid lift, and a -1..1 depth
range each make the test fail.

It is deliberately *not* a rendering test. Framing, the grid overlay and lighting only
exist on screen, so they get checked by looking at a PNG:

```bash
./build/random_city --headless --wait-frames 10 --output terrain.png
```

Keep those out of `ctest`: GitHub's runners have no GPU, so a screenshot test there would
fail for reasons that have nothing to do with your code.

`.github/workflows/ci.yml` runs configure, build and `ctest` on `macos-14` for every push
to `main` and every pull request. It is macOS-only because those are the commands that
have actually been run; the comment in the workflow lists what a Linux or Windows job
would additionally need.
`.github/workflows/ci.yml` runs configure, build and `ctest` on `ubuntu-latest` for every
push to `main` and every pull request. Linux rather than macOS on purpose: this machine
is a Mac, so a Mac job would only re-check what is checked all day, while X11 headers,
GLX and SDL's Linux backends are never touched by hand. It is also the faster runner —
four cores, no queue.

Two caches keep the cold build from being paid on every push. The pinned checkouts under
`build/_deps` are keyed on `CMakeLists.txt`, which is where the pins live, so touching
`src/` or `shaders/` still hits them and changing a pin can never restore a stale tree.
ccache is keyed on the workflow file, since its correctness depends on the compiler flags
passed there, and it skips most of the ~1100 dependency objects on a warm run.

Windows is still untested. `src/main.cpp` has the `_WIN32` branch for the native window
handle, but no one has run the MSVC build.

---

## Project layout

```
CMakeLists.txt          dependencies, shader compilation, targets
src/main.cpp            window, bgfx device, frame loop, input, run modes
src/cli.{h,cpp}         argv parsing (no dependency)
src/terrain.{h,cpp}     hashes, noise, height map, corner heights, colours
src/mesh.{h,cpp}        terrain quads and grid lines → vertex/index arrays
src/edit.{h,cpp}        surface_height, cell_at, ray_to_cell, terraform
src/camera.{h,cpp}      orbit state, view/projection, screen_ray
src/render.{h,cpp}      bgfx resources, views, offscreen target, PNG capture
tests/world_test.cpp    CPU-only checks for everything above except render.cpp
shaders/*.sc            bgfx shader sources + the varying/attribute declarations
resources/              legacy art from the earlier raylib prototype, unused
build/                  build output and dependency checkouts (gitignored)
```

`terrain`, `mesh`, `edit` and `camera` know nothing about SDL or bgfx. That is what lets
the test binary link and run without a GPU, and it is the boundary to keep when adding
code.

### About `resources/`

Those `.obj`/`.blend`/`.png` files are from an earlier C++/raylib version of this
project, and nothing here loads them. bgfx has no model or image loader, so bringing them
back means adding an OBJ parser or authoring glTF — a project of its own.

---

## Notes on porting this from Bevy

The interesting part of this repo is what a 551-crate engine was doing for free:

| Bevy | here |
|---|---|
| ECS, schedules, `.chain()` ordering | a handful of function calls in `main`, in order |
| `Transform`, `looking_at`, `Ray3d` | glm |
| `camera.viewport_to_world` | `screen_ray`: inverse view-projection, two depth ends |
| `StandardMaterial` + light + shadow maps | two uniforms and a 12-line fragment shader (no shadows) |
| `Gizmos::line` | a line-list buffer and a 6-line shader |
| `GltfPlugin` / asset server | nothing: shaders are compiled into the binary |
| screenshots via an observer | `bgfx::read` after a blit (see above) |
| `clap` | ~140 lines of argv parsing |

Things that surprised the port, in case they surprise you too:

- **bgfx 1.167 moved the window into `Init::swapChain`.** `Init::resolution` is gone, and
  `bgfx::reset(flags, &swapChain)` replaces `reset(width, height, flags)`.
- **A frame buffer texture cannot also be a read-back texture.** The flag combination is
  rejected outright; the copy has to go through a second texture.
- **`bgfx::read` does not block.** It returns the frame number the copy completes at.
- **`varying.def.sc` must declare the vertex attributes**, not just the varyings —
  otherwise the HLSL/Metal path fails with `'a_position' : unknown variable`.
- **`embedded_shader.h` wants a blob for every profile the platform could run**, so a
  shader you only compile for one backend still needs the others switched off with
  `#define BGFX_PLATFORM_SUPPORTS_WGSL 0` or similar.

The `README` of the Rust version mentioned an end-of-project look it was aiming at; the
same terrain, palette and camera framing are used here, minus shadows and tonemapping.
