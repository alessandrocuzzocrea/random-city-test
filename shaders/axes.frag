#version 450

layout(location = 0) flat in int frag_axis;

layout(location = 0) out vec4 outColor;

void main() {
    vec3 color = vec3(0.95, 0.20, 0.20);
    if (frag_axis == 1) {
        color = vec3(0.20, 0.90, 0.30);
    } else if (frag_axis == 2) {
        color = vec3(0.25, 0.45, 1.00);
    }
    outColor = vec4(color, 1.0);
}
