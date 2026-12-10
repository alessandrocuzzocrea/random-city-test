## install packages

vcpkg install

## shaders

glslangValidator -V shaders/triangle.vert -o shaders/triangle.vert.spv
glslangValidator -V shaders/triangle.frag -o shaders/triangle.frag.spv

## compile

cmake -S . -B build `
  -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake `
  -DVCPKG_INSTALLED_DIR="${PWD}/vcpkg_installed"

cmake --build build

## run

.\build\Debug\random_city.exe
