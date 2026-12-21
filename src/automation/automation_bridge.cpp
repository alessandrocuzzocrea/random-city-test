#include "automation/automation_bridge.h"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "automation/automation_input.h"

namespace
{
nlohmann::json lua_value_to_json(
    lua_State* lua_state,
    const sol::object& value
);

std::string lua_value_to_string(
    lua_State* lua_state,
    const sol::object& value
)
{
    sol::stack::push(lua_state, value);

    std::size_t length = 0;
    const char* text = luaL_tolstring(lua_state, -1, &length);
    std::string result;

    if (text != nullptr) {
        result.assign(text, length);
    }

    lua_pop(lua_state, 2);
    return result;
}

bool lua_object_to_integer(
    lua_State* lua_state,
    const sol::object& value,
    lua_Integer& out
)
{
    if (value.get_type() != sol::type::number) {
        return false;
    }

    sol::stack::push(lua_state, value);
    int is_integer = 0;
    const lua_Integer converted =
        lua_tointegerx(lua_state, -1, &is_integer);
    lua_pop(lua_state, 1);

    if (!is_integer) {
        return false;
    }

    out = converted;
    return true;
}

nlohmann::json lua_value_to_json(
    lua_State* lua_state,
    const sol::object& value
)
{
    switch (value.get_type()) {
    case sol::type::lua_nil:
    case sol::type::none:
        return nullptr;
    case sol::type::boolean:
        return value.as<bool>();
    case sol::type::number:
        return value.as<double>();
    case sol::type::string:
        return value.as<std::string>();
    case sol::type::table: {
        sol::table table = value.as<sol::table>();
        std::vector<std::pair<sol::object, sol::object>> entries;

        for (const auto& entry : table) {
            entries.emplace_back(entry.first, entry.second);
        }

        if (entries.empty()) {
            return nlohmann::json::object();
        }

        bool all_string_keys = true;
        for (const auto& entry : entries) {
            if (entry.first.get_type() != sol::type::string) {
                all_string_keys = false;
                break;
            }
        }

        if (all_string_keys) {
            nlohmann::json result = nlohmann::json::object();
            for (const auto& entry : entries) {
                result[entry.first.as<std::string>()] =
                    lua_value_to_json(lua_state, entry.second);
            }
            return result;
        }

        bool contiguous_integers = true;
        std::vector<bool> seen(entries.size(), false);
        std::vector<nlohmann::json> values(entries.size());

        for (const auto& entry : entries) {
            lua_Integer index = 0;
            if (!lua_object_to_integer(
                    lua_state,
                    entry.first,
                    index)) {
                contiguous_integers = false;
                break;
            }

            if (index < 1
                || static_cast<std::size_t>(index) > entries.size()) {
                contiguous_integers = false;
                break;
            }

            const std::size_t position =
                static_cast<std::size_t>(index - 1);

            if (seen[position]) {
                contiguous_integers = false;
                break;
            }

            seen[position] = true;
            values[position] = lua_value_to_json(lua_state, entry.second);
        }

        if (contiguous_integers) {
            nlohmann::json result = nlohmann::json::array();
            for (nlohmann::json& item : values) {
                result.push_back(std::move(item));
            }
            return result;
        }

        return lua_value_to_string(lua_state, value);
    }
    default:
        return lua_value_to_string(lua_state, value);
    }
}

bool read_json_integer(const nlohmann::json& value, std::int64_t& out)
{
    if (value.is_number_unsigned()) {
        const std::uint64_t number = value.get<std::uint64_t>();
        if (number > static_cast<std::uint64_t>(
                std::numeric_limits<std::int64_t>::max())) {
            return false;
        }
        out = static_cast<std::int64_t>(number);
        return true;
    }

    if (value.is_number_integer()) {
        out = value.get<std::int64_t>();
        return true;
    }

    return false;
}

bool read_json_coordinate(const nlohmann::json& value, float& out)
{
    if (!value.is_number()) {
        return false;
    }

    const double number = value.get<double>();
    if (!std::isfinite(number)) {
        return false;
    }

    const float converted = static_cast<float>(number);
    if (!std::isfinite(converted)) {
        return false;
    }

    out = converted;
    return true;
}

bool read_button_option(
    const nlohmann::json& request,
    AutomationMouseButton& button
)
{
    std::string name = "left";

    if (request.contains("button")) {
        if (!request.at("button").is_string()) {
            return false;
        }
        name = request.at("button").get<std::string>();
    }

    return parse_automation_button(name, button);
}

nlohmann::json request_id(const nlohmann::json& request)
{
    if (!request.is_object() || !request.contains("id")) {
        return nullptr;
    }

    const nlohmann::json& id = request.at("id");

    if (id.is_string() || id.is_number() || id.is_boolean()
        || id.is_null()) {
        return id;
    }

    return nullptr;
}
}

AutomationBridge::AutomationBridge(
    FILE* protocol_output,
    SDL_Window* window,
    sol::state& lua,
    AutomationContext& ctx
)
    : protocol_output(protocol_output),
      window(window),
      lua(lua),
      ctx(ctx),
      inbox(std::make_shared<Inbox>())
{
    std::shared_ptr<Inbox> shared_inbox = inbox;

    std::thread([shared_inbox]() {
        std::string line;

        while (std::getline(std::cin, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }

            bool blank = true;
            for (char character : line) {
                if (character != ' ' && character != '\t') {
                    blank = false;
                    break;
                }
            }

            if (blank) {
                continue;
            }

            std::lock_guard<std::mutex> lock(shared_inbox->mutex);
            shared_inbox->lines.push_back(std::move(line));
        }

        std::lock_guard<std::mutex> lock(shared_inbox->mutex);
        shared_inbox->eof = true;
    }).detach();
}

AutomationBridge::~AutomationBridge() = default;

void AutomationBridge::send_ready()
{
    write_json(nlohmann::json{{"event", "ready"}});
}

void AutomationBridge::write_json(const nlohmann::json& value)
{
    const std::string text = value.dump();
    std::fprintf(protocol_output, "%s\n", text.c_str());
    std::fflush(protocol_output);
}

void AutomationBridge::write_success(
    const nlohmann::json& id,
    const nlohmann::json& result
)
{
    nlohmann::json response;
    response["id"] = id;
    response["ok"] = true;
    response["result"] = result;
    write_json(response);
}

void AutomationBridge::write_error(
    const nlohmann::json& id,
    const std::string& message
)
{
    nlohmann::json response;
    response["id"] = id;
    response["ok"] = false;
    response["error"] = message;
    write_json(response);
}

bool AutomationBridge::quit_requested() const
{
    return quit_flag;
}

void AutomationBridge::begin_frame()
{
    if (pending != PendingKind::None) {
        return;
    }

    std::string line;
    bool has_line = false;
    bool at_eof = false;

    {
        std::lock_guard<std::mutex> lock(inbox->mutex);

        if (!inbox->lines.empty()) {
            line = std::move(inbox->lines.front());
            inbox->lines.pop_front();
            has_line = true;
        }

        at_eof = inbox->eof && inbox->lines.empty();
    }

    if (!has_line) {
        if (at_eof) {
            quit_flag = true;
        }
        return;
    }

    nlohmann::json request;

    try {
        request = nlohmann::json::parse(line);
    } catch (const std::exception& error) {
        write_error(nullptr, std::string("invalid json: ") + error.what());
        return;
    }

    process_request(request);
}

void AutomationBridge::end_frame()
{
    if (pending == PendingKind::WaitFrames) {
        if (ctx.frame >= pending_target_frame) {
            const nlohmann::json id = pending_id;
            pending = PendingKind::None;
            pending_id = nullptr;
            write_success(id, nullptr);
        }
        return;
    }

    if (pending == PendingKind::Screenshot) {
        if (!ctx.screenshot_finished) {
            return;
        }

        const nlohmann::json id = pending_id;
        const std::string path = pending_path;
        const bool ok = ctx.screenshot_ok;
        const std::uint32_t width = ctx.screenshot_width;
        const std::uint32_t height = ctx.screenshot_height;
        const std::string error = ctx.screenshot_error;

        ctx.screenshot_finished = false;
        pending = PendingKind::None;
        pending_id = nullptr;
        pending_path.clear();

        if (ok) {
            write_success(
                id,
                nlohmann::json{
                    {"path", path},
                    {"width", width},
                    {"height", height}
                }
            );
        } else {
            write_error(id, "screenshot failed: " + error);
        }
    }
}

void AutomationBridge::process_request(const nlohmann::json& request)
{
    const nlohmann::json id = request_id(request);

    if (!request.is_object()
        || !request.contains("cmd")
        || !request.at("cmd").is_string()) {
        write_error(id, "missing command");
        return;
    }

    const std::string cmd = request.at("cmd").get<std::string>();

    if (cmd == "state") {
        sol::protected_function_result result = lua.safe_script(
            "return automation.state()",
            sol::script_pass_on_error
        );

        if (!result.valid()) {
            const sol::error error = result;
            write_error(id, std::string("lua error: ") + error.what());
            return;
        }

        if (result.return_count() == 0) {
            write_success(id, nullptr);
            return;
        }

        sol::object state_value = result.get<sol::object>(0);
        write_success(
            id,
            lua_value_to_json(lua.lua_state(), state_value)
        );
        return;
    }

    if (cmd == "lua") {
        if (!request.contains("script")
            || !request.at("script").is_string()) {
            write_error(id, "missing script");
            return;
        }

        const std::string script =
            request.at("script").get<std::string>();

        sol::protected_function_result result = lua.safe_script(
            script,
            sol::script_pass_on_error
        );

        if (!result.valid()) {
            const sol::error error = result;
            write_error(id, std::string("lua error: ") + error.what());
            return;
        }

        const int return_count = result.return_count();

        if (return_count == 0) {
            write_success(id, nullptr);
            return;
        }

        if (return_count == 1) {
            sol::object value = result.get<sol::object>(0);
            write_success(
                id,
                lua_value_to_json(lua.lua_state(), value)
            );
            return;
        }

        nlohmann::json array = nlohmann::json::array();
        for (int i = 0; i < return_count; ++i) {
            array.push_back(lua_value_to_json(
                lua.lua_state(),
                result.get<sol::object>(i)
            ));
        }
        write_success(id, array);
        return;
    }

    if (cmd == "wait_frames") {
        std::int64_t count = 0;

        if (!request.contains("count")
            || !read_json_integer(request.at("count"), count)
            || count < 0) {
            write_error(id, "invalid count");
            return;
        }

        if (count == 0) {
            write_success(id, nullptr);
            return;
        }

        pending = PendingKind::WaitFrames;
        pending_target_frame =
            ctx.frame + static_cast<std::uint64_t>(count);
        pending_id = id;
        return;
    }

    if (cmd == "screenshot") {
        if (!request.contains("path")
            || !request.at("path").is_string()) {
            write_error(id, "missing screenshot path");
            return;
        }

        const std::string path =
            request.at("path").get<std::string>();

        if (path.empty()) {
            write_error(id, "missing screenshot path");
            return;
        }

        if (ctx.screenshot_requested) {
            write_error(id, "screenshot already pending");
            return;
        }

        ctx.screenshot_requested = true;
        ctx.screenshot_path = path;
        ctx.screenshot_finished = false;
        ctx.screenshot_ok = false;
        ctx.screenshot_width = 0;
        ctx.screenshot_height = 0;
        ctx.screenshot_error.clear();

        pending = PendingKind::Screenshot;
        pending_path = path;
        pending_id = id;
        return;
    }

    if (cmd == "window_size") {
        std::int64_t width = 0;
        std::int64_t height = 0;

        if (!request.contains("width")
            || !request.contains("height")
            || !read_json_integer(request.at("width"), width)
            || !read_json_integer(request.at("height"), height)
            || width < 1 || width > 16384
            || height < 1 || height > 16384) {
            write_error(
                id,
                "window_size width and height must be integers in 1..16384"
            );
            return;
        }

        if (!SDL_SetWindowSize(
                window,
                static_cast<int>(width),
                static_cast<int>(height))) {
            write_error(id, SDL_GetError());
            return;
        }

        write_success(
            id,
            nlohmann::json{
                {"width", width},
                {"height", height}
            }
        );
        return;
    }

    if (cmd == "mouse_move") {
        float x = 0.0f;
        float y = 0.0f;

        if (!request.contains("x")
            || !request.contains("y")
            || !read_json_coordinate(request.at("x"), x)
            || !read_json_coordinate(request.at("y"), y)) {
            write_error(id, "invalid coordinates");
            return;
        }

        ctx.input.move_to(x, y, ctx.frame);
        write_success(id, nullptr);
        return;
    }

    if (cmd == "mouse_down" || cmd == "mouse_up") {
        AutomationMouseButton button = AutomationMouseButton::Left;

        if (!read_button_option(request, button)) {
            write_error(id, "invalid button");
            return;
        }

        if (cmd == "mouse_down") {
            ctx.input.button_down(button, ctx.frame);
        } else {
            ctx.input.button_up(button, ctx.frame);
        }

        write_success(id, nullptr);
        return;
    }

    if (cmd == "click") {
        float x = 0.0f;
        float y = 0.0f;
        AutomationMouseButton button = AutomationMouseButton::Left;

        if (!request.contains("x")
            || !request.contains("y")
            || !read_json_coordinate(request.at("x"), x)
            || !read_json_coordinate(request.at("y"), y)) {
            write_error(id, "invalid coordinates");
            return;
        }

        if (!read_button_option(request, button)) {
            write_error(id, "invalid button");
            return;
        }

        ctx.input.click(x, y, button, ctx.frame);
        write_success(id, nullptr);
        return;
    }

    if (cmd == "key" || cmd == "key_down" || cmd == "key_up") {
        if (!request.contains("key")
            || !request.at("key").is_string()) {
            write_error(id, "missing key");
            return;
        }

        const std::string key_name =
            request.at("key").get<std::string>();
        AutomationKey key = AutomationKey::Escape;

        if (!parse_automation_key(key_name, key)) {
            write_error(id, "unknown key: " + key_name);
            return;
        }

        if (cmd == "key") {
            ctx.input.key_tap(key, ctx.frame);
        } else if (cmd == "key_down") {
            ctx.input.key_down(key, ctx.frame);
        } else {
            ctx.input.key_up(key, ctx.frame);
        }

        write_success(id, nullptr);
        return;
    }

    if (cmd == "type") {
        if (!request.contains("text")
            || !request.at("text").is_string()) {
            write_error(id, "missing text");
            return;
        }

        ctx.input.type_text(
            request.at("text").get<std::string>(),
            ctx.frame
        );
        write_success(id, nullptr);
        return;
    }

    if (cmd == "quit") {
        write_success(id, nullptr);
        quit_flag = true;
        return;
    }

    write_error(id, "unknown command: " + cmd);
}
