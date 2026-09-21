# random-city-test

A small [Bevy](https://bevy.org) (Rust) playground.

Right now it renders a 32 x 32 heightmap terrain (each cell `-1`, `0` or `+1`) as a single mesh,
and wraps it in a command line interface that can run the whole thing **headless** and dump a
**screenshot**. That combination is what makes it testable: a smoke test on a build server can
boot the game, simulate a few frames, save a PNG and exit with a pass/fail code.

---

## Requirements

| | |
|---|---|
| Rust | stable, ≥ 1.95 (Bevy 0.19.1's MSRV). Developed against **1.96.1** |
| Windows | MSVC C++ build tools — the "Desktop development with C++" workload in the VS 2022 installer. Rust can't link without them |
| GPU | Vulkan or DX12 drivers. **Even headless runs need one** — there's no window, but there is still rendering, into an offscreen texture |

## Quick start

```bash
cargo run
```

A window opens on a terraced 32 x 32 landscape: three height levels joined by 45° ramps, with a
tile grid drawn over it.

| input | effect |
|---|---|
| **A** / **D** | swing the camera around the map |
| **W** / **S** | tilt the camera up and down |
| **left click** | raise the tile under the cursor |
| **right click** | lower the tile under the cursor |

Close the window to quit.

**First build takes ~2.5 minutes** (551 crates with Bevy's default features). Every build after
that is seconds, because dependencies are cached.

### Why `Cargo.toml` has those `opt-level` lines

```toml
[profile.dev]
opt-level = 1              # your code: mild optimization, fast rebuilds
[profile.dev.package."*"]
opt-level = 3              # dependencies (bevy, wgpu, winit…): full optimization
```

A default debug build of Bevy is painfully slow at *runtime* — minutes to load a model, single
digit framerate. Optimizing only the dependencies fixes that, and since dependencies almost never
change they're compiled once and cached. You get quick recompiles *and* a playable framerate.
Developing in `--release` instead is worse: slow rebuilds, no debug asserts.

---

## The terrain

A 32 x 32 grid of cells, each holding a height of `-1`, `0` or `+1`. It renders as **one mesh**: a
flat-shaded quad per cell — 4,096 vertices, 2,048 triangles, one draw call.

```rust
const GRID: usize = 32;   // cells per side
const CELL: f32 = 1.0;    // world size of one cell
const LEVEL: f32 = 1.0;   // world height of one height step

struct Terrain { heights: Vec<i8> }   // heights[y * GRID + x]
```

### Ramps come from one rule

The mesh is a height field: *corners* get a height, and each cell is a quad between four of them.
A corner's height is the **lowest of the (up to four) cells touching it**:

- the middle of a plateau keeps its level (all four cells agree),
- a boundary cell slopes down to its lower neighbour — that *is* the ramp,
- a cell lower than everything around it keeps a flat floor.

Which means no ramp tile types, no per-neighbour case analysis, no vertical walls, and no gaps or
T-junctions: the surface is continuous by construction. Swap that `min` for an average and the
ramps spread over two cells and the terraces round off into rolling hills; `min` keeps exactly one
ramp per level change.

### Things to know before you touch it

- **Heights are levels, not units.** `-1/0/+1` are discrete steps; `LEVEL` is how tall a step
  looks. `LEVEL = 1.0` with `CELL = 1.0` makes every ramp exactly **45°** — the same slope as the
  ramp wedge in the old prototype. Gameplay code thinks in levels, rendering thinks in units.
- **`corner_world` is the mapping to keep honest.** Grid `x` → world `x`, grid `y` → world `z`,
  `- half` to centre the map on the origin — and it hands back **corners**, not cell centres: a
  cell sits between corners `(x, y)` and `(x + 1, y + 1)`.
- **Each quad lists its corners counter-clockwise seen from above**, which is what back-face
  culling expects. Get it backwards and the cell silently disappears rather than erroring. The
  rule for any face: `(v1 - v0) x (v2 - v0)` must point towards the viewer.
- **One normal per cell, not per triangle.** A tilted quad then shades as a single ramp face
  instead of two triangles with a crease down the diagonal.
- **Colour lives in the mesh, not the material.** `ground_color` writes a vertex colour per level
  (dirt → grass → dry sand), which is why the material is plain white. Bevy picks up
  `ATTRIBUTE_COLOR` automatically when the mesh has it.

### The landscape itself

`Terrain::generate` is the only function that decides what the map looks like: two octaves of
hashed value noise (`hash01` + `value_noise`, no dependencies) squeezed into three levels. The
histogram lands around a quarter low, half mid, a quarter high; those two constants (`0.68`,
`3.2`) and the octave divisors are the style dial. Nothing else in the file cares what generates
the heights — swap in a real noise crate whenever you want more control.

### The grid, and editing the map

`draw_tile_grid` draws the grid in immediate mode with `Gizmos`: the lines are rebuilt from the
height map every frame, so the grid cannot drift out of sync with the terrain, and each line runs
corner to corner so it climbs ramps *with* the mesh instead of floating over them. It sits 0.02
units above the surface — enough to stop the lines and the triangles z-fighting.

Clicks become cells with a ray. `terraform_on_click` takes the cursor position, asks the camera for
a ray (`viewport_to_world`), and `ray_to_cell` walks that ray until it drops below the ground, then
bisects to find where it crossed. Because the ground is a height field, "did the ray hit it" is
only a height comparison — no triangle intersection. `surface_height` splits each cell along the
same diagonal the mesh does, so what you click and what you see cannot disagree.

`rebuild_terrain_mesh` watches `Res<Terrain>` with `is_changed()` and rewrites the mesh in place,
which is why the terrain mesh keeps its main-world copy (`RenderAssetUsages::default()`) rather
than being `RENDER_WORLD`-only.

To look at it without a window:

```bash
cargo run -- --headless --wait-frames 10 --output terrain.png
```

---

## Command line

The binary takes these flags (also see `cargo run -- --help`):

| Flag | Default | Meaning |
|---|---|---|
| `--headless` | off | Don't create a window. Renders to an offscreen image instead |
| `--wait-frames <N>` | `10` | Frames to run before taking the screenshot. In a headless run without `--output`, the app exits after `N` frames |
| `--output <PATH>` | none | Where to save the screenshot. The run **ends** once the file is written |
| `--capture-timeout <N>` | `600` | Give up (and fail) if the screenshot hasn't landed within `N` frames of being requested |
| `--width <N>` | `1280` | Offscreen render width (headless only) |
| `--height <N>` | `720` | Offscreen render height (headless only) |

### Examples

```bash
# Play it (windowed, runs until you close it)
cargo run

# Logic-only smoke test: no window, 60 frames, then exit
cargo run -- --headless --wait-frames 60

# Headless screenshot: no window, 10 frames of warm-up, save a PNG, exit
cargo run -- --headless --wait-frames 10 --output shot.png

# A bigger offscreen frame
cargo run -- --headless --width 1920 --height 1080 --output wide.png

# Screenshot from a real window (handy for comparing against the offscreen render)
cargo run -- --wait-frames 20 --output windowed.png
```

### Exit codes

| Code | When |
|---|---|
| `0` | Normal quit (you closed the window), a headless run finished its frame budget, or the screenshot was written |
| `1` | The capture never landed within `--capture-timeout` frames (bad path, no GPU, capture bug) |

Non-zero on failure is what makes this usable in CI — a missing screenshot fails the job instead
of passing quietly.

### Using it in CI

```bash
# bevy resolves `assets/` relative to CARGO_MANIFEST_DIR when run through cargo,
# so run it this way, or export BEVY_ASSET_ROOT=$(pwd) when calling the exe directly
cargo build
cargo run -- --headless --wait-frames 10 --output artifacts/frame.png
```

Two things to keep in mind on a build server:

- **Assets.** Running the built `.exe` directly resolves `assets/` next to the *executable*
  (`target/debug/assets`), not the crate root: Bevy checks `BEVY_ASSET_ROOT`, then
  `CARGO_MANIFEST_DIR`, then falls back to the exe's directory. `cargo run` sets the middle one.
- **No GPU, no picture.** `--headless` still needs a graphics adapter. On a GPU-less runner you
  either need a software adapter, or a separate build for pure logic tests with Bevy's render
  features off (`default-features = false`) — that build can't take screenshots.

---

## How the CLI works

Four pieces, all in `src/main.rs`:

1. **`Cli`** is a `clap` struct that is *also* a Bevy `Resource`. Parse argv once in `main()`,
   then any system can ask for `Res<Cli>`.
2. **`main()` swaps plugins per run mode** instead of sprinkling `if headless` everywhere:
   - `--headless` → `WindowPlugin { primary_window: None, exit_condition: DontExit }`,
     `disable::<WinitPlugin>()`, and `ScheduleRunnerPlugin` in place of winit's runner.
   - any run with `--output` → `synchronous_pipeline_compilation: true`.
3. **`setup`** gives the camera somewhere to draw. Windowed, that's the window; headless, it
   inserts `RenderTarget::Image(handle)` with a `COPY_SRC` texture.
4. **Two chained systems** drive the capture: `capture_when_ready` counts frames and spawns a
   `Screenshot` entity, `finish` watches for the resulting file and exits.

### `--wait-frames` is a floor, not a countdown

Asking for a screenshot at frame 10 doesn't mean the file exists at frame 10. The capture is
asynchronous (the GPU copies the texture back to CPU memory over the next few frames), and it
lands whenever it lands — in practice, tens of frames later. That's why `finish` polls for the
file and why `--capture-timeout` exists. Wait for the *result*, never for a frame number.

### Why screenshots come out blank without `synchronous_pipeline_compilation`

Bevy compiles shaders in the background by default, so the first frames render nothing but the
clear colour. Measured on this machine: frame 81 was still blank, frame 300 was fine. With
synchronous pipeline compilation, **3 frames** is enough. That's why any run with `--output`
turns it on. (It has no effect on macOS/iOS/Wasm — there you'd need a bigger `--wait-frames`.)

---

## Testing

```bash
cargo test
```

One smoke test — `tests::world_builds_and_every_tile_is_clickable` — covers the world pipeline
end to end on the CPU:

- the generator only emits levels the renderer has colours for,
- the mesh comes out as one quad per cell (4 vertices, 2 triangles each),
- a ray straight down onto **all 1024** cell centres hits that cell (the click path),
- a ray that goes past the map misses instead of hitting its rim.

It runs in about 10ms and needs no window, no GPU and no assets, so it works anywhere `cargo test`
does. Both halves have been checked by planting a bug: transposing the cell mapping and letting the
generator emit a level with no colour each make it fail.

It is deliberately *not* a rendering test. Framing, the grid overlay and lighting only exist on
screen, so they get checked by looking:

```bash
cargo run -- --headless --wait-frames 10 --output terrain.png
```

Keep those out of `cargo test`: GitHub's runners have no GPU, so a screenshot test there would fail
for reasons that have nothing to do with your code. A GPU-less runner can't even reach that code
path — `--headless` still needs a Vulkan or DX12 adapter.

`.github/workflows/ci.yml` runs `cargo build --all-targets` and `cargo test` on `windows-latest`
(the image already has the MSVC toolchain Bevy needs) for every push to `main` and every pull
request. Bevy's dependency tree is large, so it caches `~/.cargo` and `target/`; the first run is
slow, later ones are not.

---

## Project layout

```
src/main.rs      the whole app: CLI, terrain + mesh, grid overlay, camera orbit, tile editing,
                 screenshot capture
Cargo.toml       bevy + clap, dev profile tweaks
target/          build output (gitignored)
resources/       legacy art from the earlier raylib prototype — not used yet (see below)
bin/             empty leftover from the earlier Visual Studio build
```

### About `resources/`

Those `.obj`/`.blend`/`.png` files are from an earlier C++/raylib version of this project.

- Bevy loads assets from `assets/` next to `Cargo.toml`, not `resources/`. Rename or move what
  you want to keep: `asset_server.load("cube.png")` → `assets/cube.png`.
- Bevy ships a **glTF** loader, not an OBJ one. Either export `.glb` from Blender, or add the
  community `bevy_obj` crate (currently `0.19.0`, same as our Bevy).
- Screenshots are runtime artifacts — if you save them into the repo, add `/*.png` to `.gitignore`.

---

## Notes on Bevy 0.19

Things that changed recently enough that older tutorials get them wrong:

- **Resources as components.** `AmbientLight` is a *component* now (put it on a camera); the
  global is the `GlobalAmbientLight` resource. Similar splits exist elsewhere.
- **No bundles.** `Camera3dBundle` is gone — you spawn tuples of components (`Camera3d::default()`,
  `Transform::…`), and components require other components.
- **`shadows_enabled` → `shadow_maps_enabled`** on `PointLight`, `DirectionalLight`, `SpotLight`.
- **Events are "messages".** `MessageWriter`/`MessageReader`, and writing one returns a
  `MessageId` (not `()`), which matters when the call is the body of a `match` arm.
- **BSN.** The new scene syntax (`bsn_list!`, `#Cube`) shows up in the official 0.19 examples.
  Tuple spawning still works and is easier to read while learning.
- **Custom meshes** are built with
  `Mesh::new(PrimitiveTopology::TriangleList, RenderAssetUsages::RENDER_WORLD)` and then
  `.with_inserted_attribute(Mesh::ATTRIBUTE_POSITION, …)` (plus `…_NORMAL`, `…_UV_0`) and
  `.with_inserted_indices(Indices::U32(…))`. `RENDER_WORLD` keeps vertex data off the CPU copy.
- `fn main() -> AppExit` — `App::run()` returns the exit status. Return it, or every failure
  exits `0`.

---

## Where this is going

A procedurally generated city, built one piece at a time. Terrain, ramps, the grid overlay and
click-to-terraform are in; what's next, roughly in order:

1. **Zoom and pan** — the orbit has a fixed radius today, so the closest you can get is whatever
   `W`/`S` allow. A mouse wheel on `radius` is a couple of lines; panning is an offset on the
   orbit target instead of `Vec3::ZERO`.
2. **More than three levels** — the mesh does not care (it is a height field); `ground_color` just
   needs a colour per level and `MIN_LEVEL`/`MAX_LEVEL` need widening. That is what turns this from
   a diorama into terrain, and the point to replace the hashed value noise with a real noise
   function.
3. **Tiles that mean something** — buildings, roads, zones on top of the height map. The grid and
   the raycast are already the two pieces those need.
4. Then the city generation itself.

The earlier raylib prototype in `resources/` (blocked-out cubes, ramps, heightmap-driven terrain)
is the visual reference for where the look should end up.
