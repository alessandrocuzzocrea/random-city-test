#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec3 inColor;

layout(location = 0) out vec3 fragNormal;
layout(location = 1) out vec3 fragColor;

layout(set = 1, binding = 0) uniform Scene {
    mat4 view_projection;
    mat4 model;
} scene;

void main() {
    gl_Position = scene.view_projection * scene.model * vec4(inPosition, 1.0);

    // pass the normals (rotated by the model matrix so lighting still works)
    fragNormal = mat3(scene.model) * inNormal;
    fragColor = inColor;
}
