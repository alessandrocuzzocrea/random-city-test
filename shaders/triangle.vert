#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(set = 1, binding = 0) uniform Transform {
    float time;
} transform;

void main() {
    float angle = transform.time;

    mat4 rotation = mat4(
        cos(angle), 0.0, -sin(angle), 0.0,
        0.0,        1.0,  0.0,        0.0,
        sin(angle), 0.0,  cos(angle), 0.0,
        0.0,        0.0,  0.0,        1.0
    );

    gl_Position = rotation * vec4(
        inPosition * 0.5,
        1.0
    );
}
