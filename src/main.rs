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
/// discrete levels, this is only how tall a level looks.
const LEVEL: f32 = 0.5;

/// The map. `-1`, `0`, `+1` per cell for now, stored flat: `heights[y * GRID + x]`.
#[derive(Resource)]
struct Terrain {
    heights: Vec<i8>,
}

impl Terrain {
    fn generate() -> Self {
        let mut heights = vec![0i8; GRID * GRID];
        for y in 0..GRID {
            for x in 0..GRID {
                // Placeholder landscape: plateaus about 5 cells wide.
                // Swap this for real noise once the rendering works.
                let plateau = ((x / 5) as i8 + (y / 5) as i8) % 3 - 1;
                heights[y * GRID + x] = plateau;
            }
        }
        Self { heights }
    }

    fn height(&self, x: usize, y: usize) -> i8 {
        self.heights[y * GRID + x]
    }
}

/// Centre of a cell in world space. Grid `y` maps to world `z`, grid `x` to world
/// `x`, and the whole map is centred on the origin so the camera can just look at zero.
fn cell_center(x: usize, y: usize) -> (f32, f32) {
    let half = GRID as f32 / 2.0;
    ((x as f32 + 0.5 - half) * CELL, (y as f32 + 0.5 - half) * CELL)
}

/// Turns the height map into one mesh: a box per cell, baked into world coordinates
/// (so the entity sits at the origin with an identity transform).
///
/// One box per cell is the dumb version and that is on purpose: no neighbour checks,
/// no T-junctions, and it still looks right from any angle. Culling the faces that
/// touch a neighbour is a later optimisation.
fn build_terrain_mesh(terrain: &Terrain) -> Mesh {
    let mut positions: Vec<[f32; 3]> = Vec::new();
    let mut normals: Vec<[f32; 3]> = Vec::new();
    let mut uvs: Vec<[f32; 2]> = Vec::new();
    let mut indices: Vec<u32> = Vec::new();

    // Build every column down to just under the lowest top in the map. Deriving
    // this from the data (instead of a fixed base) means a deep cell can never
    // end up with its bottom above its top, and neighbours never leave a gap.
    let floor_y = terrain
        .heights
        .iter()
        .map(|h| *h as f32 * LEVEL)
        .fold(f32::INFINITY, f32::min)
        - LEVEL;

    for y in 0..GRID {
        for x in 0..GRID {
            let (cx, cz) = cell_center(x, y);
            let top = terrain.height(x, y) as f32 * LEVEL;
            push_box(
                &mut positions,
                &mut normals,
                &mut uvs,
                &mut indices,
                floor_y,
                cx,
                cz,
                top,
            );
        }
    }

    Mesh::new(
        PrimitiveTopology::TriangleList,
        RenderAssetUsages::RENDER_WORLD,
    )
    .with_inserted_attribute(Mesh::ATTRIBUTE_POSITION, positions)
    .with_inserted_attribute(Mesh::ATTRIBUTE_NORMAL, normals)
    .with_inserted_attribute(Mesh::ATTRIBUTE_UV_0, uvs)
    .with_inserted_indices(Indices::U32(indices))
}

/// One axis-aligned box: footprint `CELL x CELL` centred on `(cx, cz)`, from
/// `floor_y` up to `top`. Five faces — nobody ever sees the bottom one.
///
/// Corner order matters: each face is listed counter-clockwise seen from *outside*,
/// which is what Bevy's back-face culling expects.
#[allow(clippy::too_many_arguments)]
fn push_box(
    positions: &mut Vec<[f32; 3]>,
    normals: &mut Vec<[f32; 3]>,
    uvs: &mut Vec<[f32; 2]>,
    indices: &mut Vec<u32>,
    floor_y: f32,
    cx: f32,
    cz: f32,
    top: f32,
) {
    let r = CELL / 2.0;
    let (x0, x1) = (cx - r, cx + r);
    let (z0, z1) = (cz - r, cz + r);
    let (y0, y1) = (floor_y, top);

    let faces: [([f32; 3], [[f32; 3]; 4]); 5] = [
        (
            [0.0, 1.0, 0.0],
            [[x0, y1, z1], [x1, y1, z1], [x1, y1, z0], [x0, y1, z0]],
        ),
        (
            [0.0, 0.0, -1.0],
            [[x1, y0, z0], [x0, y0, z0], [x0, y1, z0], [x1, y1, z0]],
        ),
        (
            [0.0, 0.0, 1.0],
            [[x0, y0, z1], [x1, y0, z1], [x1, y1, z1], [x0, y1, z1]],
        ),
        (
            [-1.0, 0.0, 0.0],
            [[x0, y0, z0], [x0, y0, z1], [x0, y1, z1], [x0, y1, z0]],
        ),
        (
            [1.0, 0.0, 0.0],
            [[x1, y0, z1], [x1, y0, z0], [x1, y1, z0], [x1, y1, z1]],
        ),
    ];

    for (normal, corners) in faces {
        let base = positions.len() as u32;
        for corner in corners {
            positions.push(corner);
            normals.push(normal);
        }
        // One quad = two triangles. A plain unit square per face is fine while
        // there is no texture.
        uvs.extend_from_slice(&[[0.0, 1.0], [1.0, 1.0], [1.0, 0.0], [0.0, 0.0]]);
        indices.extend_from_slice(&[base, base + 1, base + 2, base, base + 2, base + 3]);
    }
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

    commands.spawn((
        Mesh3d(meshes.add(build_terrain_mesh(&terrain))),
        MeshMaterial3d(materials.add(Color::srgb(0.45, 0.52, 0.34))),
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
