## install packages

vcpkg install

## compile

cmake -S . -B build `
  -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake `
  -DVCPKG_INSTALLED_DIR="${PWD}/vcpkg_installed"

cmake --build build

## run

.\build\Debug\random_city.exe
