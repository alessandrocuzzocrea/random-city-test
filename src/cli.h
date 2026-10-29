#pragma once

#include <optional>
#include <string>

namespace city {

/// Command line options, one-for-one with the Rust `clap` struct: same flag names,
/// same defaults, same meanings. `--capture-timeout` is still accepted so old
/// command lines keep working, but nothing in the C++ build needs it (see below).
struct Options {
    /// Run without a window. Still needs a GPU: it renders into an offscreen image.
    bool headless = false;

    /// Frames to run before taking the screenshot (and before a headless run exits).
    int waitFrames = 10;

    /// Where to write the screenshot. The run ends once the file is saved.
    std::optional<std::string> output;

    /// Accepted for CLI compatibility. The Rust version needed it because the
    /// screenshot was captured asynchronously; here the readback is a blocking call,
    /// so there is nothing to wait for.
    int captureTimeout = 600;

    /// Offscreen render size while running headless.
    int width = 1280;

    /// Offscreen render size while running headless.
    int height = 720;
};

enum class ParseStatus {
    Ok,
    /// `--help`/`-h`: the usage text is already printed, exit 0.
    ExitSuccess,
    /// Unknown flag or missing value: the error is already printed, exit non-zero.
    ExitFailure,
};

struct ParseResult {
    ParseStatus status = ParseStatus::Ok;
    Options options;
};

/// Parses argv, printing usage/errors itself so `main` stays a three-liner.
ParseResult parse_options(int argc, char** argv);

} // namespace city
