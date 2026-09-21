//! Random city test — a Bevy playground.
//!
//! Play it:                cargo run
//! Logic-only smoke test:  cargo run -- --headless --wait-frames 60
//! Headless screenshot:    cargo run -- --headless --wait-frames 10 --output shot.png

use std::path::PathBuf;
use std::time::Duration;

use bevy::app::{AppExit, ScheduleRunnerPlugin};
use bevy::camera::RenderTarget;
use bevy::prelude::*;
use bevy::render::render_resource::{TextureFormat, TextureUsages};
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
        .init_resource::<Capture>()
        .add_systems(Startup, setup)
        // Ordered: bump the counter / request the shot, then look for the result.
        .add_systems(Update, (capture_when_ready, finish).chain())
        .run()
}

fn setup(
    mut commands: Commands,
    cli: Res<Cli>,
    mut capture: ResMut<Capture>,
    mut meshes: ResMut<Assets<Mesh>>,
    mut materials: ResMut<Assets<StandardMaterial>>,
    mut images: ResMut<Assets<Image>>,
) {
    let mut camera = commands.spawn((
        Camera3d::default(),
        Transform::from_xyz(-4.0, 5.0, 9.0).looking_at(Vec3::ZERO, Vec3::Y),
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

    commands.spawn((
        PointLight {
            shadow_maps_enabled: true,
            ..default()
        },
        Transform::from_xyz(4.0, 8.08, 4.0),
    ));

    commands.spawn((
        Mesh3d(meshes.add(Cuboid::new(1.0, 1.0, 1.0))),
        MeshMaterial3d(materials.add(Color::srgb_u8(124, 144, 255))),
        Transform::from_xyz(0.0, 0.5, 0.0),
    ));

    commands.spawn((
        Mesh3d(meshes.add(Plane3d::default().mesh().size(8.0, 8.0))),
        MeshMaterial3d(materials.add(Color::srgb(0.3, 0.5, 0.3))),
    ));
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
