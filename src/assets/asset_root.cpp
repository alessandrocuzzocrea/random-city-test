#include "assets/asset_root.h"

#include <system_error>

namespace assets {

bool isRoot(const std::filesystem::path& dir)
{
    std::error_code error;

    return std::filesystem::is_directory(dir / "data", error)
        && std::filesystem::is_directory(dir / "shaders", error);
}

std::filesystem::path findRoot(const std::filesystem::path& start, int max_levels)
{
    std::filesystem::path dir = std::filesystem::absolute(start);

    for (int level = 0; level <= max_levels; ++level) {
        if (isRoot(dir)) {
            return dir;
        }

        const std::filesystem::path parent = dir.parent_path();

        if (parent.empty() || parent == dir) {
            break;
        }

        dir = parent;
    }

    return {};
}

}
