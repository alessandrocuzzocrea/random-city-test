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

A window opens on a terraced 32 x 32 landscape: three height levels joined by vertical
walls, with a tile grid drawn over it.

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

### Terraces, not ramps

The mesh is not a height field with shared corners any more. Each cell is a **flat slab
at its own level**, and every step between two cells is a **vertical wall quad**:

- a cell's four top corners are all at `level * LEVEL` — nothing interpolated, nothing
  rounded, so the geometry always agrees with the height map,
- the **taller** of the two cells builds the wall and the shorter one does not, so each
  step is built exactly once and no two walls land on the same plane,
- the wall's winding is chosen so it faces the shorter ground; get it backwards and
  the wall is silently culled and reads as a hole.

This is the scheme that makes cliffs. The earlier version shared corner heights between
neighbouring cells and took the lowest of the up-to-four cells touching each corner,
which turned every step into a one-cell ramp. That was cheap — no case analysis, no gaps,
no T-junctions — but it could never produce a vertical face, and because one number had
to stand for up to four cells it could not be neutral either: peaks were flattened while
pits kept their depth. Giving each cell its own top removes the compromise entirely.

The wall loop is the case analysis that was being avoided, and it is four cases long:
north, east, south and west, each with the shared edge it starts from. The cost is that
the vertex count is no longer fixed — raising a cell adds up to four walls — which is why
the terrain buffers are dynamic and created with `BGFX_BUFFER_ALLOW_RESIZE`.

The map edge stays open: no skirt, so from outside you can still see that the ground is
one slab thick. That is a separate job.

### Things to know before you touch it

- **Heights are levels, not units.** `-1/0/+1` are discrete steps; `LEVEL` is how tall a
  step looks — and, since a step is vertical, it is also how tall every wall is.
  Gameplay code thinks in levels, rendering thinks in units.
- **`corner_world` is the mapping to keep honest.** Grid `x` → world `x`, grid `y` →
  world `z`, `- half` to centre the map on the origin — and it hands back **corners**,
  not cell centres: a cell sits between corners `(x, y)` and `(x + 1, y + 1)`.
- **Each quad walks its corners as one cycle.** For a top that is the far row left to
  right, then the near row right to left; list them in a "Z" and the quad becomes a
  bowtie — one triangle up, one down — so half of every cell silently disappears.
- **The cull flag is `BGFX_STATE_CULL_CW`, and it is measured.** Walked as above the
  tops are counter-clockwise seen from above, and `CULL_CCW` throws away *every* top
  face, leaving only the walls. `CULL_CW` and `CULL_NONE` render the same picture from
  any camera the orbit allows, so nothing is hidden behind a wound-backwards face.
- **One normal per quad, not per triangle.** Both triangles then shade as the same plane
  instead of creasing down the diagonal.
- **The index buffer is 32-bit and says so.** `mesh.indices` is `uint32_t`, so the buffer
  is created with `BGFX_BUFFER_INDEX32` and the draw passes the count explicitly. Leave
  the flag off and bgfx reads the same bytes as 16-bit pairs, draws twice as many
  indices as exist and stitches triangles between unrelated cells — which looks like a
  warped, spiky terrain rather than an error. It is worth knowing that this hid for a
  long time: the garbage was half culled, and the surviving half was convincing enough
  to be mistaken for real terrain.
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
endpoint `GRID_LIFT` (0.02) above a flat top — and a *second* segment on the same edge
wherever the two cells differ in height, one on the rim and one on the floor below it.
Drawing each edge once per distinct level matters: two identical stacked segments go
through the alpha blend twice and come out darker than their neighbours. It is rebuilt
only when the terrain changes; the Bevy version rebuilt it every frame because `Gizmos`
is immediate mode.

Clicks become cells with a ray. `screen_ray` turns a pixel back into a world ray (the
inverse of the view-projection at both depth ends, which is what Bevy's
`viewport_to_world` did), and `ray_to_cell` walks that ray until it drops below the
ground, then bisects to find where it crossed. Because the ground is a height field,
"did the ray hit it" is only a height comparison — no triangle intersection.
`surface_height` is now just the top of the cell the point falls in, because the ground
is flat per cell, so what you click and what you see are the same number.

The renderer then rewrites the terrain buffers in place (`bgfx::update` on dynamic
buffers), in the same frame as the click, so you never see a stale tile. The quad count
changes with the terrain, and `BGFX_BUFFER_ALLOW_RESIZE` lets `update` grow the buffer
instead of overflowing it.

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
- the mesh comes out as one top quad per cell plus one wall per step, counted
  independently by scanning the height map (a missing or doubled wall shows up here),
- every triangle winds the way its normal points (catches a flipped cross product, which
  would otherwise just make the terrain silently disappear),
- every wall faces the shorter ground it steps down to, and spans exactly from that
  cell's top to its own — a wall built by the wrong cell faces the wrong way,
- every cell's four top corners exist at exactly its own level, so nothing is rounded,
- the grid has one segment per cell edge and two wherever the two cells differ in
  height, each endpoint exactly `GRID_LIFT` above a cell it touches,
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

---

## Project layout

```
CMakeLists.txt          dependencies, shader compilation, targets
src/main.cpp            window, bgfx device, frame loop, input, run modes
src/cli.{h,cpp}         argv parsing (no dependency)
src/terrain.{h,cpp}     hashes, noise, height map, cell tops, colours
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
