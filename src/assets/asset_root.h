#pragma once

#include <filesystem>

namespace assets {

bool isRoot(const std::filesystem::path& dir);

std::filesystem::path findRoot(const std::filesystem::path& start, int max_levels = 4);

}
