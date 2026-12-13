#include "game/building_definitions.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "events/event_bus.h"
#include "events/events.h"

static void publish_log(EventBus& event_bus, const std::string& text)
{
    event_bus.publish(LogMessage{ text });
}

static std::vector<std::filesystem::path> collect_model_files(
    const std::filesystem::path& models_root
)
{
    std::vector<std::filesystem::path> files;

    std::error_code error;

    std::filesystem::directory_iterator entry(
        models_root,
        std::filesystem::directory_options::skip_permission_denied,
        error
    );

    if (error) {
        return files;
    }

    const std::filesystem::directory_iterator end;

    while (entry != end) {
        std::error_code file_error;

        if (entry->is_regular_file(file_error)
            && entry->path().extension() == ".glb") {
            files.push_back(entry->path());
        }

        entry.increment(error);

        if (error) {
            break;
        }
    }

    std::sort(files.begin(), files.end());

    return files;
}

static bool read_footprint_integer(
    const sol::table& footprint,
    const char* key,
    int& value
)
{
    sol::object object = footprint[key];

    if (object.get_type() != sol::type::number) {
        return false;
    }

    double number = object.as<double>();

    if (!std::isfinite(number) || number <= 0.0) {
        return false;
    }

    if (std::floor(number) != number) {
        return false;
    }

    if (number > static_cast<double>(std::numeric_limits<int>::max())) {
        return false;
    }

    value = static_cast<int>(number);

    return true;
}

bool BuildingDefinitions::load(
    sol::state& lua,
    EventBus& event_bus,
    const std::filesystem::path& models_root
)
{
    std::vector<std::filesystem::path> model_paths =
        collect_model_files(models_root);

    for (std::size_t i = 0; i < model_paths.size(); ++i) {
        const std::filesystem::path& model_path = model_paths[i];

        std::string name = model_path.stem().string();

        std::filesystem::path lua_path = model_path;
        lua_path.replace_extension(".lua");

        if (!std::filesystem::exists(lua_path)) {
            continue;
        }

        std::string lua_path_text = lua_path.generic_string();

        sol::protected_function_result result =
            lua.safe_script_file(lua_path_text, sol::script_pass_on_error);

        if (!result.valid()) {
            const sol::error error = result;

            std::ostringstream stream;
            stream << "building " << name << ": lua error in " << lua_path_text
                   << ": " << error.what();
            publish_log(event_bus, stream.str());

            continue;
        }

        if (result.return_count() < 1) {
            std::ostringstream stream;
            stream << "building " << name << ": " << lua_path_text
                   << " must return a table";
            publish_log(event_bus, stream.str());

            continue;
        }

        sol::object value = result.get<sol::object>(0);

        if (value.get_type() != sol::type::table) {
            std::ostringstream stream;
            stream << "building " << name << ": " << lua_path_text
                   << " must return a table";
            publish_log(event_bus, stream.str());

            continue;
        }

        sol::table props = value.as<sol::table>();

        sol::object footprint_object = props["footprint"];

        if (footprint_object.get_type() != sol::type::table) {
            std::ostringstream stream;
            stream << "building " << name << ": footprint must be a table";
            publish_log(event_bus, stream.str());

            continue;
        }

        sol::table footprint = footprint_object.as<sol::table>();

        int width = 0;

        if (!read_footprint_integer(footprint, "width", width)) {
            std::ostringstream stream;
            stream << "building " << name
                   << ": footprint.width must be a positive integer";
            publish_log(event_bus, stream.str());

            continue;
        }

        int depth = 0;

        if (!read_footprint_integer(footprint, "depth", depth)) {
            std::ostringstream stream;
            stream << "building " << name
                   << ": footprint.depth must be a positive integer";
            publish_log(event_bus, stream.str());

            continue;
        }

        std::string display_name = name;

        sol::object display_name_object = props["display_name"];

        if (display_name_object.get_type() == sol::type::string) {
            std::string lua_name = display_name_object.as<std::string>();

            if (!lua_name.empty()) {
                display_name = lua_name;
            }
        }

        BuildingDefinition definition;
        definition.name = name;
        definition.display_name = display_name;
        definition.model_path = model_path.generic_string();
        definition.width_m = width;
        definition.depth_m = depth;

        std::size_t index = defs.size();

        defs.push_back(definition);
        by_name.emplace(name, index);

        std::ostringstream stream;
        stream << "loaded building " << name << " (\"" << display_name
               << "\", " << width << " x " << depth << " m)";
        publish_log(event_bus, stream.str());
    }

    std::ostringstream stream;
    stream << "building definitions: loaded " << defs.size()
           << " building(s) from " << models_root.generic_string();
    publish_log(event_bus, stream.str());

    return true;
}

const BuildingDefinition* BuildingDefinitions::find(const std::string& name) const
{
    const std::unordered_map<std::string, std::size_t>::const_iterator position =
        by_name.find(name);

    if (position == by_name.end()) {
        return nullptr;
    }

    return &defs[position->second];
}

const std::vector<BuildingDefinition>& BuildingDefinitions::definitions() const
{
    return defs;
}
