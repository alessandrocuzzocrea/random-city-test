#pragma once

#include <cstdint>
#include <map>
#include <string>

class GameState {
public:
    bool createResource(const std::string& name, std::int64_t amount);

    std::int64_t resourceAmount(const std::string& name) const;

private:
    std::map<std::string, std::int64_t> resources;
};
