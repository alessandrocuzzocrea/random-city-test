#pragma once

#include <cstdint>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

#include <nlohmann/json.hpp>
#include <sol/sol.hpp>

#include "automation/automation_context.h"

struct SDL_Window;

class AutomationBridge {
public:
    AutomationBridge(
        FILE* protocol_output,
        SDL_Window* window,
        sol::state& lua,
        AutomationContext& ctx
    );
    ~AutomationBridge();
    AutomationBridge(const AutomationBridge&) = delete;
    AutomationBridge& operator=(const AutomationBridge&) = delete;

    void send_ready();
    // Called once per loop iteration at the top of the frame, before SDL_PollEvent.
    void begin_frame();
    // Called after each rendered frame is submitted (or capture failure is recorded).
    void end_frame();
    bool quit_requested() const;

private:
    struct Inbox {
        std::mutex mutex;
        std::deque<std::string> lines;
        bool eof = false;
    };

    enum class PendingKind { None, WaitFrames, Screenshot };

    void write_json(const nlohmann::json& value);
    void write_success(const nlohmann::json& id, const nlohmann::json& result);
    void write_error(const nlohmann::json& id, const std::string& message);
    void process_request(const nlohmann::json& request);

    FILE* protocol_output = nullptr;
    SDL_Window* window = nullptr;
    sol::state& lua;
    AutomationContext& ctx;
    std::shared_ptr<Inbox> inbox;
    PendingKind pending = PendingKind::None;
    std::uint64_t pending_target_frame = 0;
    std::string pending_path;
    nlohmann::json pending_id;
    bool quit_flag = false;
};
