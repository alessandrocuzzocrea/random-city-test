#version 450

layout(location = 0) in vec3 fragNormal;

layout(location = 0) out vec4 outColor;

void main() {
    // Same lighting as a normal building, but brighter and see-through.
    vec3 N = normalize(fragNormal);

    vec3 lightDir = normalize(vec3(0.5, 1.0, 0.3));

    float diffuse = max(dot(N, lightDir), 0.0);

    // Keep some ambient light so back faces do not turn black.
    float light = 0.45 + 0.55 * diffuse;

    vec3 baseColor = vec3(1.0, 0.45, 0.3);

    vec3 finalColor = baseColor * light;

    outColor = vec4(finalColor, 0.7);
}
