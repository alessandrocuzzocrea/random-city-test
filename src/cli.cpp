#include "cli.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace city {
namespace {

constexpr const char* kUsage =
    "Usage: random_city [OPTIONS]\n"
    "\n"
    "Options:\n"
    "      --headless              Run without a window. Still needs a GPU to render\n"
    "                              to an offscreen image.\n"
    "      --wait-frames <N>       Frames to run before taking the screenshot (and\n"
    "                              before a headless run exits) [default: 10]\n"
    "      --output <PATH>         Where to write the screenshot. The run ends once\n"
    "                              the file is saved.\n"
    "      --capture-timeout <N>   Accepted for compatibility, unused [default: 600]\n"
    "      --width <N>             Offscreen render width while headless [default: 1280]\n"
    "      --height <N>            Offscreen render height while headless [default: 720]\n"
    "  -h, --help                  Print help\n";

/// Pulls the value for `--name value` or `--name=value`.
///
/// `i` points at the current argument. On success it is advanced past the value,
/// on failure `error` is set.
bool take_value(int argc, char** argv, int& i, const char* name, const char*& value,
                const char*& error) {
    const size_t len = std::strlen(name);
    const char* arg = argv[i];

    if (arg[len] == '=') {
        value = arg + len + 1;
        return true;
    }
    if (arg[len] != '\0') {
        return false; // some other flag that happens to start the same way
    }
    if (i + 1 >= argc) {
        error = name;
        return false;
    }
    value = argv[++i];
    return true;
}

bool to_int(const char* text, int& out) {
    if (text == nullptr || *text == '\0') {
        return false;
    }
    char* end = nullptr;
    errno = 0;
    const long parsed = std::strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || parsed < 0 || parsed > 100000) {
        return false;
    }
    out = static_cast<int>(parsed);
    return true;
}

/// True when `arg` is `name`, `name=...`, and not some longer flag.
bool is_flag(const char* arg, const char* name) {
    const size_t len = std::strlen(name);
    return std::strncmp(arg, name, len) == 0 && (arg[len] == '\0' || arg[len] == '=');
}

} // namespace

ParseResult parse_options(int argc, char** argv) {
    ParseResult result;
    Options& options = result.options;

    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];

        if (std::strcmp(arg, "-h") == 0 || std::strcmp(arg, "--help") == 0) {
            std::fputs(kUsage, stdout);
            result.status = ParseStatus::ExitSuccess;
            return result;
        }

        if (std::strcmp(arg, "--headless") == 0) {
            options.headless = true;
            continue;
        }

        struct IntFlag {
            const char* name;
            int* target;
        };
        const IntFlag intFlags[] = {
            {"--wait-frames", &options.waitFrames},
            {"--capture-timeout", &options.captureTimeout},
            {"--width", &options.width},
            {"--height", &options.height},
        };

        bool matched = false;
        for (const IntFlag& flag : intFlags) {
            if (!is_flag(arg, flag.name)) {
                continue;
            }
            const char* value = nullptr;
            const char* missing = nullptr;
            if (!take_value(argc, argv, i, flag.name, value, missing) || !to_int(value, *flag.target)) {
                std::fprintf(stderr, "error: %s needs a non-negative integer\n", flag.name);
                result.status = ParseStatus::ExitFailure;
                return result;
            }
            matched = true;
            break;
        }
        if (matched) {
            continue;
        }

        if (is_flag(arg, "--output")) {
            const char* value = nullptr;
            const char* missing = nullptr;
            if (!take_value(argc, argv, i, "--output", value, missing) || *value == '\0') {
                std::fprintf(stderr, "error: --output needs a path\n");
                result.status = ParseStatus::ExitFailure;
                return result;
            }
            options.output = std::string(value);
            continue;
        }

        std::fprintf(stderr, "error: unexpected argument '%s'\n\n%s", arg, kUsage);
        result.status = ParseStatus::ExitFailure;
        return result;
    }

    if (options.width <= 0 || options.height <= 0) {
        std::fprintf(stderr, "error: --width and --height must be positive\n");
        result.status = ParseStatus::ExitFailure;
    }
    return result;
}

} // namespace city
