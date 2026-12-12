#version 450

layout(set = 2, binding = 0) uniform sampler2D depth_texture;

layout(location = 0) out vec4 outColor;

void main() {
    vec2 uv = gl_FragCoord.xy / vec2(textureSize(depth_texture, 0));
    float depth = texture(depth_texture, uv).r;
    outColor = vec4(vec3(depth), 1.0);
}
