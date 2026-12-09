#include <iostream>
#include <sol/sol.hpp>
#include <cassert>

int main() {
    std::cout << "Hello, world!!!\n";

    sol::state lua;
    lua.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);

    int x = 0;
    lua.set_function("beep", [&x]{ ++x; });
    lua.script("beep()");
    assert(x == 1);

    lua.script(R"(
        print("hello from LUA!!")
    )");

    return 0;
}
