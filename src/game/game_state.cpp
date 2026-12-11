#include "game/game_state.h"

bool GameState::createResource(const std::string& name, std::int64_t amount)
{
    if (name.empty()) {
        return false;
    }

    return resources.emplace(name, amount).second;
}

std::int64_t GameState::resourceAmount(const std::string& name) const
{
    const auto resource = resources.find(name);

    return resource == resources.end() ? 0 : resource->second;
}
