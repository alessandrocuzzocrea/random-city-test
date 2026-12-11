#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec3 fragNormal;

layout(set = 1, binding = 0) uniform Camera {
    mat4 view_projection;
} camera;

void main() {
    gl_Position = camera.view_projection * vec4(inPosition, 1.0);

    // pass the normals
    fragNormal = inNormal;
}
