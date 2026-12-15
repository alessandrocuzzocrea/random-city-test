#version 450

layout(location = 0) in vec3 fragNormal;
layout(location = 1) in vec3 fragColor;

layout(location = 0) out vec4 outColor;

void main() {
    // quick lambert I = max(0, N dot L)
    vec3 N = normalize(fragNormal);


    vec3 lightDir = normalize(vec3(0.5, 1.0, 0.3));

    float diffuse = max(dot(N, lightDir), 0.0);

    vec3 baseColor = fragColor;

    vec3 finalColor = baseColor * diffuse;

    outColor = vec4(finalColor, 1.0);
}
