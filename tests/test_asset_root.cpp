#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

#include "assets/asset_root.h"

static std::filesystem::path assetRootTempDir(const std::string& name)
{
    const std::filesystem::path path =
        std::filesystem::temp_directory_path()
        / ("random_city_asset_root_" + name);

    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path);

    return path;
}

static void makeRoot(const std::filesystem::path& dir)
{
    std::filesystem::create_directories(dir / "data");
    std::filesystem::create_directories(dir / "shaders");
}

TEST_CASE("asset root is found from a nested build directory", "[asset_root]")
{
    const std::filesystem::path root = assetRootTempDir("nested");
    makeRoot(root);
    std::filesystem::create_directories(root / "build-mac");

    CHECK(assets::isRoot(root));
    CHECK_FALSE(assets::isRoot(root / "build-mac"));
    CHECK(assets::findRoot(root / "build-mac") == root);
}

TEST_CASE("asset root search requires both data and shaders", "[asset_root]")
{
    const std::filesystem::path root = assetRootTempDir("markers");
    makeRoot(root);
    std::filesystem::remove_all(root / "shaders");

    CHECK_FALSE(assets::isRoot(root));
    CHECK(assets::findRoot(root).empty());
}

TEST_CASE("asset root search prefers the closest root", "[asset_root]")
{
    const std::filesystem::path root = assetRootTempDir("closest");
    makeRoot(root);

    const std::filesystem::path inner = root / "build-mac";
    makeRoot(inner);

    CHECK(assets::findRoot(inner) == inner);
    CHECK(assets::findRoot(inner / "sub") == inner);
}

TEST_CASE("asset root search respects the ancestor limit", "[asset_root]")
{
    const std::filesystem::path root = assetRootTempDir("limit");
    makeRoot(root);

    const std::filesystem::path deep = root / "a" / "b" / "c";
    std::filesystem::create_directories(deep);

    CHECK(assets::findRoot(deep, 3) == root);
    CHECK(assets::findRoot(deep, 2).empty());
}
