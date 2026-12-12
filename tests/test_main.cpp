#include <catch2/catch_test_macros.hpp>

TEST_CASE("loller", "simple simple")
{
    bool lol = true;
    CHECK(lol);
    CHECK_FALSE(!lol);
}
