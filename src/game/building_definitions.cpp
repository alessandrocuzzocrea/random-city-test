#include "game/building_definitions.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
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

static std::vector<std::filesystem::path> collect_lua_files(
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
            && entry->path().extension() == ".lua") {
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

static std::filesystem::path default_model_path(
    const std::vector<std::filesystem::path>& mods
)
{
    std::filesystem::path base_mod;

    for (const std::filesystem::path& mod : mods) {
        if (mod.filename() == "base") {
            base_mod = mod;
            break;
        }
    }

    if (base_mod.empty() && !mods.empty()) {
        base_mod = mods[0];
    }

    if (base_mod.empty()) {
        return {};
    }

    return base_mod / "models" / "no_mesh.glb";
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

static bool read_non_negative_integer(
    const sol::table& props,
    const char* key,
    int& value
)
{
    sol::object object = props[key];

    if (object.get_type() == sol::type::lua_nil) {
        return true;
    }

    if (object.get_type() != sol::type::number) {
        return false;
    }

    double number = object.as<double>();

    if (!std::isfinite(number) || number < 0.0) {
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

static bool read_non_negative_number(
    const sol::table& props,
    const char* key,
    double& value
)
{
    sol::object object = props[key];

    if (object.get_type() == sol::type::lua_nil) {
        return true;
    }

    if (object.get_type() != sol::type::number) {
        return false;
    }

    double number = object.as<double>();

    if (!std::isfinite(number) || number < 0.0) {
        return false;
    }

    value = number;

    return true;
}

bool is_flow_resource(const std::string& name)
{
    return name == "electricity"
        || name == "water"
        || name == "sewage"
        || name == "garbage";
}

static std::string resolve_recipe_name(
    const std::string& mod_name,
    const std::string& field
)
{
    if (is_flow_resource(field)
        || field.find(':') != std::string::npos
        || mod_name.empty()) {
        return field;
    }

    return mod_name + ":" + field;
}

static bool read_recipe(
    const sol::table& props,
    const char* table_key,
    const std::string& mod_name,
    const std::string& building_name,
    EventBus& event_bus,
    std::map<std::string, double>& result
)
{
    sol::object object = props[table_key];

    if (object.get_type() == sol::type::lua_nil) {
        return true;
    }

    if (object.get_type() != sol::type::table) {
        publish_log(event_bus,
            "building " + building_name + ": " + table_key
                + " must be a table");
        return false;
    }

    sol::table entries = object.as<sol::table>();

    for (const auto& pair : entries) {
        sol::object key_object = pair.first;
        sol::object value_object = pair.second;

        if (key_object.get_type() != sol::type::string) {
            publish_log(event_bus,
                "building " + building_name + ": " + table_key
                    + " keys must be strings");
            return false;
        }

        const std::string field = key_object.as<std::string>();

        if (field.empty()) {
            publish_log(event_bus,
                "building " + building_name + ": " + table_key
                    + " has an empty name");
            return false;
        }

        const bool flow = is_flow_resource(field);
        const char* kind = flow ? "number" : "integer";

        if (value_object.get_type() != sol::type::number) {
            publish_log(event_bus,
                "building " + building_name + ": " + table_key + "."
                    + field + " must be a non-negative " + kind);
            return false;
        }

        const double number = value_object.as<double>();

        if (!std::isfinite(number) || number < 0.0) {
            publish_log(event_bus,
                "building " + building_name + ": " + table_key + "."
                    + field + " must be a non-negative " + kind);
            return false;
        }

        if (!flow) {
            if (std::floor(number) != number
                || number >= static_cast<double>(
                    std::numeric_limits<std::int64_t>::max())) {
                publish_log(event_bus,
                    "building " + building_name + ": " + table_key + "."
                        + field + " must be a non-negative integer");
                return false;
            }
        }

        const std::string resolved =
            resolve_recipe_name(mod_name, field);

        result[resolved] += number;
    }

    return true;
}

std::vector<std::filesystem::path> collectMods(
    const std::filesystem::path& data_root
)
{
    std::vector<std::filesystem::path> mods;

    std::error_code error;

    std::filesystem::directory_iterator entry(
        data_root,
        std::filesystem::directory_options::skip_permission_denied,
        error
    );

    if (error) {
        return mods;
    }

    const std::filesystem::directory_iterator end;

    while (entry != end) {
        std::error_code directory_error;

        if (entry->is_directory(directory_error)) {
            mods.push_back(entry->path());
        }

        entry.increment(error);

        if (error) {
            break;
        }
    }

    std::sort(mods.begin(), mods.end());

    return mods;
}

static bool read_floors(
    const sol::table& props,
    const std::string& building_name,
    EventBus& event_bus,
    std::vector<BuildingFloorDefinition>& floors
)
{
    sol::object floors_object = props["floors"];

    if (floors_object.get_type() == sol::type::lua_nil) {
        return true;
    }

    if (floors_object.get_type() != sol::type::table) {
        publish_log(event_bus,
            "building " + building_name + ": floors must be a table");
        return false;
    }

    sol::table floors_table = floors_object.as<sol::table>();
    const std::size_t count = floors_table.size();

    for (std::size_t i = 1; i <= count; ++i) {
        sol::object entry_object = floors_table[i];

        if (entry_object.get_type() != sol::type::table) {
            publish_log(event_bus,
                "building " + building_name + ": floors["
                    + std::to_string(i) + "] must be a table");
            return false;
        }

        sol::table entry = entry_object.as<sol::table>();
        BuildingFloorDefinition floor;

        sol::object level_object = entry["level"];

        if (level_object.get_type() == sol::type::lua_nil) {
            floor.level = static_cast<int>(i);
        } else if (level_object.get_type() == sol::type::number) {
            const double level = level_object.as<double>();

            if (!std::isfinite(level) || level <= 0.0
                || std::floor(level) != level
                || level > static_cast<double>(
                    std::numeric_limits<int>::max())) {
                publish_log(event_bus,
                    "building " + building_name + ": floors["
                        + std::to_string(i)
                        + "].level must be a positive integer");
                return false;
            }

            floor.level = static_cast<int>(level);
        } else {
            publish_log(event_bus,
                "building " + building_name + ": floors["
                    + std::to_string(i) + "].level must be a positive integer");
            return false;
        }

        sol::object type_object = entry["type"];

        if (type_object.get_type() == sol::type::lua_nil) {
            floor.type = "Empty";
        } else if (type_object.get_type() == sol::type::string) {
            floor.type = type_object.as<std::string>();

            if (floor.type.empty()) {
                floor.type = "Empty";
            }
        } else {
            publish_log(event_bus,
                "building " + building_name + ": floors["
                    + std::to_string(i) + "].type must be a string");
            return false;
        }

        sol::object allowed_object = entry["allowed_types"];

        if (allowed_object.get_type() != sol::type::lua_nil) {
            if (allowed_object.get_type() != sol::type::table) {
                publish_log(event_bus,
                    "building " + building_name + ": floors["
                        + std::to_string(i)
                        + "].allowed_types must be a table");
                return false;
            }

            sol::table allowed_table = allowed_object.as<sol::table>();
            const std::size_t allowed_count = allowed_table.size();

            for (std::size_t j = 1; j <= allowed_count; ++j) {
                sol::object allowed = allowed_table[j];

                if (allowed.get_type() != sol::type::string) {
                    publish_log(event_bus,
                        "building " + building_name + ": floors["
                            + std::to_string(i)
                            + "].allowed_types must contain strings");
                    return false;
                }

                floor.allowed_types.push_back(allowed.as<std::string>());
            }
        }

        floors.push_back(floor);
    }

    return true;
}

static bool read_definition(
    sol::state& lua,
    EventBus& event_bus,
    const std::filesystem::path& lua_path,
    const std::filesystem::path& model_path,
    const std::string& mod_name,
    BuildingDefinition& definition
)
{
    const std::string stem = lua_path.stem().string();
    const std::string name = mod_name + ":" + stem;

    const std::string lua_path_text = lua_path.generic_string();

    sol::protected_function_result result =
        lua.safe_script_file(lua_path_text, sol::script_pass_on_error);

    if (!result.valid()) {
        const sol::error error = result;

        std::ostringstream stream;
        stream << "building " << name << ": lua error in " << lua_path_text
               << ": " << error.what();
        publish_log(event_bus, stream.str());

        return false;
    }

    if (result.return_count() < 1) {
        std::ostringstream stream;
        stream << "building " << name << ": " << lua_path_text
               << " must return a table";
        publish_log(event_bus, stream.str());

        return false;
    }

    sol::object value = result.get<sol::object>(0);

    if (value.get_type() != sol::type::table) {
        std::ostringstream stream;
        stream << "building " << name << ": " << lua_path_text
               << " must return a table";
        publish_log(event_bus, stream.str());

        return false;
    }

    sol::table props = value.as<sol::table>();

    sol::object footprint_object = props["footprint"];

    if (footprint_object.get_type() != sol::type::table) {
        std::ostringstream stream;
        stream << "building " << name << ": footprint must be a table";
        publish_log(event_bus, stream.str());

        return false;
    }

    sol::table footprint = footprint_object.as<sol::table>();

    int width = 0;

    if (!read_footprint_integer(footprint, "width", width)) {
        std::ostringstream stream;
        stream << "building " << name
               << ": footprint.width must be a positive integer";
        publish_log(event_bus, stream.str());

        return false;
    }

    int depth = 0;

    if (!read_footprint_integer(footprint, "depth", depth)) {
        std::ostringstream stream;
        stream << "building " << name
               << ": footprint.depth must be a positive integer";
        publish_log(event_bus, stream.str());

        return false;
    }

    std::string display_name = stem;

    sol::object display_name_object = props["display_name"];

    if (display_name_object.get_type() == sol::type::string) {
        std::string lua_name = display_name_object.as<std::string>();

        if (!lua_name.empty()) {
            display_name = lua_name;
        }
    }

    if (!read_non_negative_integer(
            props, "construction_cost", definition.construction_cost)) {
        publish_log(event_bus,
            "building " + name
                + ": construction_cost must be a non-negative integer");
        return false;
    }

    if (!read_non_negative_integer(
            props, "total_no_occupancy", definition.total_no_occupancy)) {
        publish_log(event_bus,
            "building " + name
                + ": total_no_occupancy must be a non-negative integer");
        return false;
    }

    if (!read_non_negative_integer(
            props, "required_employees", definition.required_employees)) {
        publish_log(event_bus,
            "building " + name
                + ": required_employees must be a non-negative integer");
        return false;
    }

    if (!read_non_negative_integer(
            props, "empty_upkeep", definition.empty_upkeep)) {
        publish_log(event_bus,
            "building " + name
                + ": empty_upkeep must be a non-negative integer");
        return false;
    }

    if (!read_recipe(
            props, "inputs", mod_name, name, event_bus, definition.inputs)) {
        return false;
    }

    if (!read_recipe(
            props, "outputs", mod_name, name, event_bus, definition.outputs)) {
        return false;
    }

    if (!read_non_negative_number(
            props, "noise_pollution", definition.noise_pollution)) {
        publish_log(event_bus,
            "building " + name
                + ": noise_pollution must be a non-negative number");
        return false;
    }

    if (!read_non_negative_number(
            props, "air_pollution", definition.air_pollution)) {
        publish_log(event_bus,
            "building " + name
                + ": air_pollution must be a non-negative number");
        return false;
    }

    if (!read_non_negative_number(
            props, "happiness", definition.happiness)) {
        publish_log(event_bus,
            "building " + name
                + ": happiness must be a non-negative number");
        return false;
    }

    if (!read_non_negative_number(
            props, "health", definition.health)) {
        publish_log(event_bus,
            "building " + name
                + ": health must be a non-negative number");
        return false;
    }

    if (!read_non_negative_number(
            props, "education", definition.education)) {
        publish_log(event_bus,
            "building " + name
                + ": education must be a non-negative number");
        return false;
    }

    if (!read_non_negative_number(
            props, "entertainment", definition.entertainment)) {
        publish_log(event_bus,
            "building " + name
                + ": entertainment must be a non-negative number");
        return false;
    }

    if (!read_non_negative_number(
            props, "safety", definition.safety)) {
        publish_log(event_bus,
            "building " + name
                + ": safety must be a non-negative number");
        return false;
    }

    if (!read_non_negative_number(
            props, "attractiveness", definition.attractiveness)) {
        publish_log(event_bus,
            "building " + name
                + ": attractiveness must be a non-negative number");
        return false;
    }

    if (!read_non_negative_number(
            props, "fire_risk", definition.fire_risk)) {
        publish_log(event_bus,
            "building " + name
                + ": fire_risk must be a non-negative number");
        return false;
    }

    if (!read_non_negative_number(
            props, "maintenance_level", definition.maintenance_level)) {
        publish_log(event_bus,
            "building " + name
                + ": maintenance_level must be a non-negative number");
        return false;
    }

    if (!read_floors(props, name, event_bus, definition.floors)) {
        return false;
    }

    definition.name = name;
    definition.display_name = display_name;
    definition.model_path = model_path.generic_string();
    definition.width_m = width;
    definition.depth_m = depth;

    return true;
}

struct ModDependency
{
    std::filesystem::path path;
    std::string name;
    std::vector<std::string> dependencies;
    bool valid = true;
};

static bool read_mod_requirements(
    sol::state& lua,
    EventBus& event_bus,
    const std::filesystem::path& mod_path,
    std::vector<std::string>& dependencies
)
{
    const std::string mod_name = mod_path.filename().string();
    const std::filesystem::path require_path = mod_path / "require.lua";

    std::error_code error;

    if (!std::filesystem::exists(require_path, error)) {
        return true;
    }

    const std::string require_path_text = require_path.generic_string();

    sol::protected_function_result result =
        lua.safe_script_file(require_path_text, sol::script_pass_on_error);

    if (!result.valid()) {
        const sol::error lua_error = result;

        event_bus.publish(LogMessage{
            "mod " + mod_name + ": lua error in " + require_path_text
                + ": " + lua_error.what()
        });

        return false;
    }

    if (result.return_count() < 1) {
        event_bus.publish(LogMessage{
            "mod " + mod_name + ": " + require_path_text
                + " must return an array of mod names"
        });

        return false;
    }

    sol::object value = result.get<sol::object>(0);

    if (value.get_type() != sol::type::table) {
        event_bus.publish(LogMessage{
            "mod " + mod_name + ": " + require_path_text
                + " must return an array of mod names"
        });

        return false;
    }

    sol::table table = value.as<sol::table>();
    const std::size_t count = table.size();

    for (std::size_t i = 1; i <= count; ++i) {
        sol::object entry = table[i];

        if (entry.get_type() != sol::type::string) {
            event_bus.publish(LogMessage{
                "mod " + mod_name + ": " + require_path_text
                    + " entries must be mod names"
            });

            return false;
        }

        dependencies.push_back(entry.as<std::string>());
    }

    return true;
}

std::optional<std::vector<std::filesystem::path>> resolveModOrder(
    sol::state& lua,
    EventBus& event_bus,
    const std::filesystem::path& data_root
)
{
    const std::vector<std::filesystem::path> mod_paths =
        collectMods(data_root);

    std::vector<ModDependency> mods;

    for (std::size_t i = 0; i < mod_paths.size(); ++i) {
        ModDependency mod;
        mod.path = mod_paths[i];
        mod.name = mod_paths[i].filename().string();
        mods.push_back(mod);
    }

    std::unordered_map<std::string, std::size_t> by_name;

    for (std::size_t i = 0; i < mods.size(); ++i) {
        by_name.emplace(mods[i].name, i);
    }

    for (std::size_t i = 0; i < mods.size(); ++i) {
        if (mods[i].name == "base") {
            // Hardcoded first; base must not depend on other mods.
            continue;
        }

        if (!read_mod_requirements(
                lua,
                event_bus,
                mods[i].path,
                mods[i].dependencies)) {
            mods[i].valid = false;
        }
    }

    bool changed = true;

    while (changed) {
        changed = false;

        for (std::size_t i = 0; i < mods.size(); ++i) {
            if (!mods[i].valid) {
                continue;
            }

            for (std::size_t j = 0; j < mods[i].dependencies.size(); ++j) {
                const std::string& dependency = mods[i].dependencies[j];
                const std::unordered_map<std::string, std::size_t>::const_iterator
                    position = by_name.find(dependency);

                if (position == by_name.end()) {
                    event_bus.publish(LogMessage{
                        "mod " + mods[i].name + ": requires unknown mod '"
                            + dependency + "'"
                    });

                    mods[i].valid = false;
                    changed = true;
                    break;
                }

                if (!mods[position->second].valid) {
                    event_bus.publish(LogMessage{
                        "mod " + mods[i].name + ": requires mod '"
                            + dependency + "' which failed to load"
                    });

                    mods[i].valid = false;
                    changed = true;
                    break;
                }
            }
        }
    }

    std::vector<bool> loaded(mods.size(), false);
    std::vector<std::filesystem::path> order;

    while (true) {
        std::size_t pick = mods.size();

        for (std::size_t i = 0; i < mods.size(); ++i) {
            if (!mods[i].valid || loaded[i]) {
                continue;
            }

            bool ready = true;

            for (std::size_t j = 0; j < mods[i].dependencies.size(); ++j) {
                const std::unordered_map<std::string, std::size_t>::
                    const_iterator position =
                        by_name.find(mods[i].dependencies[j]);

                if (position == by_name.end()
                    || !loaded[position->second]) {
                    ready = false;
                    break;
                }
            }

            if (!ready) {
                continue;
            }

            if (mods[i].name == "base") {
                pick = i;
                break;
            }

            if (pick == mods.size()) {
                pick = i;
            }
        }

        if (pick == mods.size()) {
            break;
        }

        loaded[pick] = true;
        order.push_back(mods[pick].path);
    }

    std::string unresolved;

    for (std::size_t i = 0; i < mods.size(); ++i) {
        if (!mods[i].valid || loaded[i]) {
            continue;
        }

        if (!unresolved.empty()) {
            unresolved += ", ";
        }

        unresolved += mods[i].name;
    }

    if (!unresolved.empty()) {
        event_bus.publish(LogMessage{
            "circular dependency between mods: " + unresolved
        });

        return std::nullopt;
    }

    return order;
}

bool BuildingDefinitions::load(
    sol::state& lua,
    EventBus& event_bus,
    const std::filesystem::path& data_root
)
{
    const std::optional<std::vector<std::filesystem::path>> mods =
        resolveModOrder(lua, event_bus, data_root);

    if (!mods) {
        return false;
    }

    return load(lua, event_bus, *mods);
}

bool BuildingDefinitions::load(
    sol::state& lua,
    EventBus& event_bus,
    const std::vector<std::filesystem::path>& mods
)
{
    std::size_t mod_count = 0;
    const std::filesystem::path fallback_model = default_model_path(mods);

    for (std::size_t i = 0; i < mods.size(); ++i) {
        const std::filesystem::path& mod = mods[i];
        const std::filesystem::path models_root = mod / "models";

        std::error_code error;

        if (!std::filesystem::is_directory(models_root, error)) {
            continue;
        }

        ++mod_count;

        const std::string mod_name = mod.filename().string();
        const std::vector<std::filesystem::path> lua_paths =
            collect_lua_files(models_root);

        for (std::size_t j = 0; j < lua_paths.size(); ++j) {
            std::filesystem::path model_path = lua_paths[j];
            model_path.replace_extension(".glb");

            std::error_code mesh_error;

            if (!std::filesystem::is_regular_file(model_path, mesh_error)) {
                model_path = fallback_model;
            }

            BuildingDefinition definition;

            if (!read_definition(
                    lua,
                    event_bus,
                    lua_paths[j],
                    model_path,
                    mod_name,
                    definition)) {
                continue;
            }

            const std::size_t index = defs.size();

            defs.push_back(definition);
            by_name.emplace(definition.name, index);

            std::ostringstream stream;
            stream << "loaded building " << definition.name << " (\""
                   << definition.display_name << "\", "
                   << definition.width_m << " x " << definition.depth_m
                   << " m)";
            publish_log(event_bus, stream.str());
        }
    }

    std::ostringstream stream;
    stream << "building definitions: loaded " << defs.size()
           << " building(s) from " << mod_count << " mod(s)";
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
