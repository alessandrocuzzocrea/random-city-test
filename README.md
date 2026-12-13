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

## License

The source code is licensed under the [MIT License](LICENSE).

Game assets, including models, textures, audio, animations and other original content, are proprietary and are not included in this repository. They are distributed separately with the commercial game.

The MIT License does not grant permission to use, reproduce or redistribute proprietary game assets.
