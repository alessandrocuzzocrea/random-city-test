#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec2 fragUV;

layout(set = 1, binding = 0) uniform Scene {
    mat4 view_projection;
    mat4 model;
} scene;

void main() {
    gl_Position = scene.view_projection * scene.model * vec4(inPosition, 1.0);
    fragUV = inUV;
}
