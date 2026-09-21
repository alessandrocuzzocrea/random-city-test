//! Random city test — a Bevy playground.
//!
//! Play it:                cargo run
//! Logic-only smoke test:  cargo run -- --headless --wait-frames 60
//! Headless screenshot:    cargo run -- --headless --wait-frames 10 --output shot.png

use std::path::PathBuf;
use std::time::Duration;

use bevy::app::{AppExit, ScheduleRunnerPlugin};
use bevy::asset::RenderAssetUsages;
use bevy::camera::RenderTarget;
use bevy::mesh::Indices;
use bevy::prelude::*;
use bevy::render::render_resource::{PrimitiveTopology, TextureFormat, TextureUsages};
use bevy::render::view::screenshot::{save_to_disk, Screenshot};
use bevy::render::RenderPlugin;
use bevy::window::ExitCondition;
use bevy::winit::WinitPlugin;
use clap::Parser;

/// Command line options. `Res<Cli>` gives any system access to these.
#[derive(Parser, Debug, Clone, Resource)]
struct Cli {
    /// Run without a window. Still needs a GPU to render to an offscreen image.
    #[arg(long)]
    headless: bool,

    /// Frames to run before taking the screenshot (and before a headless run exits).
    #[arg(long, default_value_t = 10)]
    wait_frames: u32,

    /// Where to write the screenshot. The run ends once the file is saved.
    #[arg(long)]
    output: Option<PathBuf>,

    /// Give up if the screenshot hasn't landed within this many frames.
    #[arg(long, default_value_t = 600)]
    capture_timeout: u32,

    /// Offscreen render size while running headless.
    #[arg(long, default_value_t = 1280)]
    width: u32,

    /// Offscreen render size while running headless.
    #[arg(long, default_value_t = 720)]
    height: u32,
}

/// Bookkeeping for the screenshot flow, so systems don't have to guess.
#[derive(Resource, Default)]
struct Capture {
    frames: u32,
    requested: bool,
    offscreen: Option<Handle<Image>>,
}

// ---------------------------------------------------------------- terrain ----

/// Cells per side.
const GRID: usize = 32;
/// World size of one cell.
const CELL: f32 = 1.0;
/// World height of one height step. Keep this out of the data: heights are
/// discrete levels, this is only how tall a level looks. `1.0` with `CELL = 1.0`
/// makes every ramp exactly 45 degrees — the same slope as the ramp wedge in the
/// old prototype. Raise it for more dramatic hills, lower it for gentler ones.
const LEVEL: f32 = 1.0;

/// The map. `-1`, `0`, `+1` per cell for now, stored flat: `heights[y * GRID + x]`.
#[derive(Resource)]
struct Terrain {
    heights: Vec<i8>,
}

/// Deterministic pseudo-random value in `0..1` for an integer lattice point.
///
/// A hash, not a random source: the same cell always gets the same number, so the
/// terrain is identical on every run without storing a seed anywhere.
fn hash01(x: i32, y: i32) -> f32 {
    let mut h = (x as u32).wrapping_mul(374_761_393) ^ (y as u32).wrapping_mul(668_265_263);
    h = (h ^ (h >> 13)).wrapping_mul(1_274_126_177);
    ((h ^ (h >> 16)) & 0x00ff_ffff) as f32 / 0x00ff_ffff as f32
}

/// Bilinear value noise: hashed lattice corners, faded with a smoothstep so the
/// hills come out rounded instead of blocky.
///
/// This is the cheapest thing that looks like landscape. It is not Perlin and it has
/// no octave machinery — when you want real control over terrain shape, swap this
/// for a noise crate and keep the rest of the file as is.
fn value_noise(x: f32, y: f32) -> f32 {
    let (xi, yi) = (x.floor(), y.floor());
    let (fx, fy) = (x - xi, y - yi);
    // Smoothstep: 0 at the lattice point, 1 at the next one, flat at both ends.
    let (sx, sy) = (fx * fx * (3.0 - 2.0 * fx), fy * fy * (3.0 - 2.0 * fy));
    let (x0, y0) = (xi as i32, yi as i32);

    let top = hash01(x0, y0) + (hash01(x0 + 1, y0) - hash01(x0, y0)) * sx;
    let bottom = hash01(x0, y0 + 1) + (hash01(x0 + 1, y0 + 1) - hash01(x0, y0 + 1)) * sx;
    top + (bottom - top) * sy
}

impl Terrain {
    fn generate() -> Self {
        let mut heights = vec![0i8; GRID * GRID];
        for y in 0..GRID {
            for x in 0..GRID {
                // Two octaves: one broad shape, one finer detail. The divisors scale
                // cell coordinates down, so a feature spans several cells.
                let broad = value_noise(x as f32 / 9.0, y as f32 / 9.0);
                let detail = value_noise(x as f32 / 3.5, y as f32 / 3.5);
                let n = broad + detail * 0.45;
                // Squeeze 0..1.45 into three levels. These two numbers are the
                // "style dial": they were picked by measuring the histogram, and
                // land on roughly a quarter low, half mid, a quarter high.
                let level = ((n - 0.68) * 3.2).round() as i8;
                heights[y * GRID + x] = level.clamp(-1, 1);
            }
        }
        Self { heights }
    }

    fn height(&self, x: usize, y: usize) -> i8 {
        self.heights[y * GRID + x]
    }
}

/// World X/Z of a grid *corner* (not a cell centre).
///
/// Cells sit between corners, so corner `(0, 0)` is the map's near-left edge and
/// corner `(GRID, GRID)` the far-right one.
fn corner_world(cx: usize, cy: usize) -> (f32, f32) {
    let half = GRID as f32 / 2.0;
    ((cx as f32 - half) * CELL, (cy as f32 - half) * CELL)
}

/// Height of a grid corner: the *lowest* of the (up to four) cells touching it.
///
/// This one rule is what turns steps into ramps — no ramp tile types, no
/// per-neighbour case analysis. Cells inside a plateau keep their level, boundary
/// cells slope down to the lower neighbour, and a cell lower than everything around
/// it keeps a flat floor. Swap `min` for an average and the ramps spread over two
/// cells and the terraces round off; `min` keeps exactly one ramp per level change.
fn corner_height(terrain: &Terrain, cx: usize, cy: usize) -> f32 {
    let mut lowest: Option<i8> = None;
    for (dx, dy) in [(-1, -1), (0, -1), (-1, 0), (0, 0)] {
        let x = cx as isize + dx;
        let y = cy as isize + dy;
        if (0..GRID as isize).contains(&x) && (0..GRID as isize).contains(&y) {
            let h = terrain.height(x as usize, y as usize);
            lowest = Some(lowest.map_or(h, |low: i8| low.min(h)));
        }
    }
    lowest.unwrap_or(0) as f32 * LEVEL
}

/// Ground colour by height level: dirt down low, grass in the middle, dry sand up
/// top. Deliberately cheap — a real terrain would blend by slope instead.
fn ground_color(level: i8) -> Color {
    match level {
        ..=-1 => Color::srgb(0.42, 0.44, 0.30),
        0 => Color::srgb(0.30, 0.45, 0.24),
        _ => Color::srgb(0.58, 0.58, 0.32),
    }
}

/// Turns the height map into one continuous surface: a flat-shaded quad per cell,
/// sharing its corners with the neighbours.
///
/// Because the corners are shared, the surface has no walls, no gaps and no
/// T-junctions, and a level change comes out as a ramp without anyone asking for
/// one. 1024 cells become 4096 vertices and 2048 triangles.
fn build_terrain_mesh(terrain: &Terrain) -> Mesh {
    let n = GRID + 1;

    // 33 x 33 corner heights first. Each is shared by up to four cells, which is
    // exactly what keeps the surface watertight.
    let mut corner_h = vec![0.0f32; n * n];
    for cy in 0..n {
        for cx in 0..n {
            corner_h[cy * n + cx] = corner_height(terrain, cx, cy);
        }
    }

    let mut positions: Vec<[f32; 3]> = Vec::with_capacity(GRID * GRID * 4);
    let mut normals: Vec<[f32; 3]> = Vec::with_capacity(GRID * GRID * 4);
    let mut uvs: Vec<[f32; 2]> = Vec::with_capacity(GRID * GRID * 4);
    let mut colors: Vec<[f32; 4]> = Vec::with_capacity(GRID * GRID * 4);
    let mut indices: Vec<u32> = Vec::with_capacity(GRID * GRID * 6);

    for y in 0..GRID {
        for x in 0..GRID {
            let (wx0, wz0) = corner_world(x, y);
            let (wx1, wz1) = corner_world(x + 1, y + 1);
            let a = Vec3::new(wx0, corner_h[y * n + x], wz0);
            let b = Vec3::new(wx1, corner_h[y * n + x + 1], wz0);
            let c = Vec3::new(wx0, corner_h[(y + 1) * n + x], wz1);
            let d = Vec3::new(wx1, corner_h[(y + 1) * n + x + 1], wz1);

            // Counter-clockwise seen from above, so back-face culling keeps it.
            let quad = [c, d, b, a];
            // One normal for both triangles: a tilted quad then shades as a single
            // ramp face instead of two triangles with a crease down the diagonal.
            let normal = ((d - c).cross(b - c) + (b - c).cross(a - c))
                .normalize()
                .to_array();

            let color = ground_color(terrain.height(x, y)).to_srgba().to_f32_array();
            let base = positions.len() as u32;
            for (vertex, uv) in quad
                .iter()
                .zip([[0.0, 1.0], [1.0, 1.0], [1.0, 0.0], [0.0, 0.0]])
            {
                positions.push(vertex.to_array());
                normals.push(normal);
                uvs.push(uv);
                colors.push(color);
            }
            indices.extend_from_slice(&[base, base + 1, base + 2, base, base + 2, base + 3]);
        }
    }

    Mesh::new(
        PrimitiveTopology::TriangleList,
        RenderAssetUsages::RENDER_WORLD,
    )
    .with_inserted_attribute(Mesh::ATTRIBUTE_POSITION, positions)
    .with_inserted_attribute(Mesh::ATTRIBUTE_NORMAL, normals)
    .with_inserted_attribute(Mesh::ATTRIBUTE_UV_0, uvs)
    .with_inserted_attribute(Mesh::ATTRIBUTE_COLOR, colors)
    .with_inserted_indices(Indices::U32(indices))
}

fn main() -> AppExit {
    let cli = Cli::parse();

    // `DefaultPlugins` is a group description; `.set()` works on a builder.
    let mut plugins = DefaultPlugins.build();

    // Shaders otherwise compile in the background, which means the first frames
    // render nothing and screenshots come out blank. Pay for it up front instead.
    if cli.headless || cli.output.is_some() {
        plugins = plugins.set(RenderPlugin {
            synchronous_pipeline_compilation: true,
            ..default()
        });
    }

    if cli.headless {
        plugins = plugins
            .set(WindowPlugin {
                primary_window: None,
                // Without this, "no windows" would exit the app immediately.
                exit_condition: ExitCondition::DontExit,
                ..default()
            })
            // Winit panics where there is no display server.
            .disable::<WinitPlugin>();
    }

    let mut app = App::new();
    app.add_plugins(plugins);

    if cli.headless {
        // Winit was our runner; Bevy's fallback runner is run-once, which would
        // give us a single frame. Run as fast as the GPU allows instead.
        app.add_plugins(ScheduleRunnerPlugin::run_loop(Duration::ZERO));
    }

    app.insert_resource(cli)
        .insert_resource(Terrain::generate())
        .init_resource::<Capture>()
        .add_systems(Startup, setup)
        // Ordered: bump the counter / request the shot, then look for the result.
        .add_systems(Update, (capture_when_ready, finish).chain())
        .run()
}

fn setup(
    mut commands: Commands,
    cli: Res<Cli>,
    terrain: Res<Terrain>,
    mut capture: ResMut<Capture>,
    mut meshes: ResMut<Assets<Mesh>>,
    mut materials: ResMut<Assets<StandardMaterial>>,
    mut images: ResMut<Assets<Image>>,
) {
    let mut camera = commands.spawn((
        Camera3d::default(),
        // High, off one corner: shows the height steps and the whole 32 x 32 map.
        Transform::from_xyz(-28.0, 22.0, 28.0).looking_at(Vec3::new(-3.0, 0.0, 3.0), Vec3::Y),
    ));

    if cli.headless {
        // No window to draw into, so render into an image we own.
        let mut target =
            Image::new_target_texture(cli.width, cli.height, TextureFormat::Rgba8UnormSrgb, None);
        // Taking a screenshot copies *out* of this texture, so it has to allow that.
        target.texture_descriptor.usage |= TextureUsages::COPY_SRC;
        let handle = images.add(target);
        camera.insert(RenderTarget::Image(handle.clone().into()));
        capture.offscreen = Some(handle);
    }

    // Sun. A point light near the ground wouldn't light a 32 x 32 map evenly.
    commands.spawn((
        DirectionalLight {
            shadow_maps_enabled: true,
            ..default()
        },
        Transform::from_xyz(30.0, 45.0, 20.0).looking_at(Vec3::ZERO, Vec3::Y),
    ));

    // White base colour so the per-cell vertex colours come through untouched, and
    // matte because bare ground is not shiny.
    commands.spawn((
        Mesh3d(meshes.add(build_terrain_mesh(&terrain))),
        MeshMaterial3d(materials.add(StandardMaterial {
            base_color: Color::WHITE,
            perceptual_roughness: 1.0,
            ..default()
        })),
    ));

    // Lift the shadowed sides a bit so the terrain reads clearly.
    commands.insert_resource(GlobalAmbientLight {
        brightness: 200.0,
        ..default()
    });
}

/// Asks for a screenshot once the frame budget is used up. Frames = "when the
/// request goes out", not "when the file lands": capture is asynchronous.
fn capture_when_ready(mut commands: Commands, cli: Res<Cli>, mut capture: ResMut<Capture>) {
    capture.frames += 1;
    if capture.requested || capture.frames < cli.wait_frames {
        return;
    }
    let Some(output) = cli.output.clone() else {
        return;
    };
    capture.requested = true;

    // A leftover file from an earlier run must not read as "done".
    let _ = std::fs::remove_file(&output);

    let screenshot = match &capture.offscreen {
        Some(handle) => Screenshot::image(handle.clone()),
        None => Screenshot::primary_window(),
    };
    commands.spawn(screenshot).observe(save_to_disk(output));
}

/// Ends the run once the screenshot exists, or complains if it never showed up.
fn finish(cli: Res<Cli>, capture: Res<Capture>, mut exit: MessageWriter<AppExit>) {
    if capture.frames < cli.wait_frames {
        return;
    }

    match &cli.output {
        Some(path) if path.exists() => {
            info!("capture written to {}", path.display());
            exit.write(AppExit::Success);
        }
        Some(_) if capture.frames > cli.wait_frames + cli.capture_timeout => {
            error!("capture did not finish within {} frames", cli.capture_timeout);
            // Non-zero exit code, so CI actually fails.
            exit.write(AppExit::error());
        }
        Some(_) => {}
        // Headless without --output: a logic-only smoke test, stop after the budget.
        None if cli.headless => {
            exit.write(AppExit::Success);
        }
        // Normal windowed run with no output: keep playing.
        None => {}
    }
}
