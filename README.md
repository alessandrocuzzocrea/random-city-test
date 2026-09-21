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

A window opens showing a stepped 32 x 32 terrain: three height levels, lit by a sun, with the
whole map visible. There are no controls yet — close the window to quit.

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

A 32 x 32 grid of cells, each holding a height of `-1`, `0` or `+1`. It renders as **one mesh** —
a box per cell. 1,024 cells → 20,480 vertices, one draw call, and the whole thing is baked into
world coordinates so the entity sits at the origin with an identity transform.

```rust
const GRID: usize = 32;   // cells per side
const CELL: f32 = 1.0;    // world size of one cell
const LEVEL: f32 = 0.5;   // world height of one height step

struct Terrain { heights: Vec<i8> }   // heights[y * GRID + x]
```

Three things to know before you touch it:

- **Heights are levels, not units.** `-1/0/+1` are discrete steps; `LEVEL` is how tall a step
  looks. Gameplay code thinks in levels, rendering thinks in units — retune `LEVEL` and only the
  visuals change, never the data.
- **`cell_center` is the mapping to keep honest.** Grid `x` → world `x`, grid `y` → world `z`,
  `+ 0.5` to hit a cell's centre rather than its corner, `- half` to centre the map on the origin.
  Everything else assumes this is right.
- **Each face lists its corners counter-clockwise *seen from outside*.** That is what back-face
  culling expects. Get it backwards and the face silently disappears instead of erroring. The
  rule for adding a face: `(v1 - v0) x (v2 - v0)` must point outward.

Two deliberate choices for now:

- **One box per cell, no neighbour checks.** No T-junctions, no special cases, obviously correct.
  At 1,024 cells it costs nothing. Emitting only the walls that face a lower neighbour is the
  next optimisation, and it starts to matter as soon as the map grows past this size.
- **The floor is derived from the data** (`lowest top - LEVEL`), not a fixed constant. A fixed
  base breaks on deep cells: with base `-1` and a cell at `-2`, the box's bottom ends up *above*
  its top, which flips the winding and makes the entire column invisible.

To look at it without a window:

```bash
cargo run -- --headless --wait-frames 10 --output terrain.png
```

`Terrain::generate` is the only function that decides what the landscape looks like — swap the
placeholder plateaus for real noise there whenever you want.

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

## Project layout

```
src/main.rs      the whole app: CLI, plugin setup, terrain generation + mesh, capture systems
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

A procedurally generated city, built one piece at a time. Terrain is done; what's next, roughly
in order:

1. **Rebuild the mesh when the data changes** — a system with `Res<Terrain>` and
   `if terrain.is_changed()`, swapping the mesh through `meshes.get_mut(handle)`. Everything else
   hangs off that hook.
2. **Click a cell to raise or lower it** — `viewport_to_world` from the cursor, then a ray march
   over the axis-aligned grid. That's the first real interaction.
3. **Face culling** — skip the walls that touch a neighbour of equal or greater height, so bigger
   maps stay cheap.
4. Tiles and ramps, then the generation itself.

The earlier raylib prototype in `resources/` (blocked-out cubes, ramps, heightmap-driven terrain)
is the visual reference for where the look should end up.
