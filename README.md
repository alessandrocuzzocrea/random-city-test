## install packages

vcpkg install

## shaders

glslangValidator -V shaders/triangle.vert -o shaders/triangle.vert.spv
glslangValidator -V shaders/triangle.frag -o shaders/triangle.frag.spv

## compile

cmake --preset dev
cmake --build --preset debug

## run

.\build\Debug\random_city.exe
