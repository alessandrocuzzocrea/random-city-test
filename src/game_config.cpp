#include "game_config.h"

#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <string>
#include <system_error>

#include "game/simulation.h"

namespace {

std::string trim(const std::string& text)
{
    std::size_t begin = 0;
    while (begin < text.size() &&
           std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }

    std::size_t end = text.size();
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }

    return text.substr(begin, end - begin);
}

std::string lowercase(const std::string& text)
{
    std::string result = text;
    for (char& character : result) {
        character = static_cast<char>(
            std::tolower(static_cast<unsigned char>(character))
        );
    }
    return result;
}

std::string line_error(int line_number, const std::string& message)
{
    return "game.ini: line " + std::to_string(line_number) + ": " + message;
}

bool parse_fov(const std::string& value, float& fov)
{
    char* end = nullptr;
    const float parsed = std::strtof(value.c_str(), &end);

    if (end == value.c_str() || *end != '\0') {
        return false;
    }

    if (!std::isfinite(parsed)) {
        return false;
    }

    if (parsed <= 0.0f || parsed >= 180.0f) {
        return false;
    }

    fov = parsed;
    return true;
}

bool parse_default_speed(const std::string& value, int& default_speed)
{
    errno = 0;
    char* end = nullptr;
    const long parsed = std::strtol(value.c_str(), &end, 10);

    if (errno == ERANGE || end == value.c_str() || *end != '\0') {
        return false;
    }

    if (parsed < 0 || parsed >= Simulation::SPEED_COUNT) {
        return false;
    }

    default_speed = static_cast<int>(parsed);
    return true;
}

}

bool load_game_config(
    const std::filesystem::path& path,
    GameConfig& config,
    std::string& error
)
{
    std::error_code exists_error;
    const bool exists = std::filesystem::exists(path, exists_error);

    if (exists_error) {
        error = "game.ini: cannot access file";
        return false;
    }

    if (!exists) {
        error.clear();
        return true;
    }

    std::error_code file_error;
    if (!std::filesystem::is_regular_file(path, file_error) || file_error) {
        error = "game.ini: cannot read file";
        return false;
    }

    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = "game.ini: cannot read file";
        return false;
    }

    GameConfig parsed;
    bool has_section = false;
    bool graphics_section = false;
    bool seen_fov = false;
    bool seen_show_fps_counter = false;
    bool seen_agent_simulation = false;
    bool seen_default_speed = false;

    std::string line;
    int line_number = 0;
    bool first_line = true;

    while (std::getline(file, line)) {
        ++line_number;

        if (first_line) {
            first_line = false;
            if (line.size() >= 3 &&
                static_cast<unsigned char>(line[0]) == 0xEF &&
                static_cast<unsigned char>(line[1]) == 0xBB &&
                static_cast<unsigned char>(line[2]) == 0xBF) {
                line.erase(0, 3);
            }
        }

        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        const std::string trimmed = trim(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';') {
            continue;
        }

        if (trimmed[0] == '[') {
            if (trimmed.back() != ']') {
                error = line_error(line_number, "malformed section header");
                return false;
            }

            const std::string section =
                lowercase(trim(trimmed.substr(1, trimmed.size() - 2)));

            if (section == "graphics") {
                has_section = true;
                graphics_section = true;
            } else if (section == "simulation") {
                has_section = true;
                graphics_section = false;
            } else {
                error = line_error(
                    line_number,
                    "unknown section '" + section + "'"
                );
                return false;
            }
            continue;
        }

        const std::size_t equals = trimmed.find('=');
        if (equals == std::string::npos) {
            error = line_error(line_number, "expected key = value");
            return false;
        }

        const std::string key = lowercase(trim(trimmed.substr(0, equals)));
        const std::string value = trim(trimmed.substr(equals + 1));

        if (key.empty()) {
            error = line_error(line_number, "missing key");
            return false;
        }

        if (value.empty()) {
            error = line_error(
                line_number,
                "missing value for key '" + key + "'"
            );
            return false;
        }

        if (!has_section) {
            error = line_error(line_number, "key outside a section");
            return false;
        }

        if (graphics_section) {
            if (key == "fov") {
                if (seen_fov) {
                    error = line_error(line_number, "duplicate key 'fov'");
                    return false;
                }

                float fov = 0.0f;
                if (!parse_fov(value, fov)) {
                    error = line_error(
                        line_number, "invalid fov '" + value + "'");
                    return false;
                }

                parsed.fov = fov;
                seen_fov = true;
            } else if (key == "show_fps_counter") {
                if (seen_show_fps_counter) {
                    error = line_error(
                        line_number, "duplicate key 'show_fps_counter'");
                    return false;
                }

                const std::string lowered_value = lowercase(value);
                if (lowered_value == "true") {
                    parsed.show_fps_counter = true;
                } else if (lowered_value == "false") {
                    parsed.show_fps_counter = false;
                } else {
                    error = line_error(
                        line_number,
                        "invalid show_fps_counter '" + value + "'"
                    );
                    return false;
                }

                seen_show_fps_counter = true;
            } else {
                error = line_error(
                    line_number,
                    "unknown key '" + key + "' in [graphics]"
                );
                return false;
            }
        } else if (key == "agent_simulation") {
            if (seen_agent_simulation) {
                error = line_error(
                    line_number,
                    "duplicate key 'agent_simulation'"
                );
                return false;
            }

            const std::string lowered_value = lowercase(value);
            if (lowered_value == "true") {
                parsed.agent_simulation = true;
            } else if (lowered_value == "false") {
                parsed.agent_simulation = false;
            } else {
                error = line_error(
                    line_number,
                    "invalid agent_simulation '" + value + "'"
                );
                return false;
            }

            seen_agent_simulation = true;
        } else if (key == "default_speed") {
            if (seen_default_speed) {
                error = line_error(
                    line_number,
                    "duplicate key 'default_speed'"
                );
                return false;
            }

            int default_speed = 1;
            if (!parse_default_speed(value, default_speed)) {
                error = line_error(
                    line_number,
                    "invalid default_speed '" + value + "'"
                );
                return false;
            }

            parsed.default_speed = default_speed;
            seen_default_speed = true;
        } else {
            error = line_error(
                line_number,
                "unknown key '" + key + "' in [simulation]"
            );
            return false;
        }
    }

    if (file.bad()) {
        error = "game.ini: cannot read file";
        return false;
    }

    config = parsed;
    error.clear();
    return true;
}
