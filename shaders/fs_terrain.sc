// Terrain fragment shader.
//
// Lighting: one directional light plus a flat ambient term — the Bevy build lit this
// with a single `DirectionalLight` and `GlobalAmbientLight`, so anything fancier
// would be a different picture, not a better port.
//
// Colour: the per-cell colours are authored in sRGB (the same numbers `ground_color`
// returns), and a GPU blends and lights in linear light. So decode on the way in,
// shade, encode on the way out. Skipping that is the classic "why does it look muddy
// next to the other renderer" bug.
$input v_normal, v_uv, v_color

#include <bgfx_shader.sh>

uniform vec4 u_lightDir; // xyz: direction *towards* the light, normalized
uniform vec4 u_ambient;  // rgb: flat ambient, in linear light

void main()
{
    vec3  albedo    = pow(v_color.rgb, vec3_splat(2.2) );
    vec3  lightDir  = normalize(u_lightDir.xyz);
    float diffuse   = max(dot(normalize(v_normal), lightDir), 0.0);
    vec3  lit       = albedo * (u_ambient.rgb + diffuse);

    gl_FragColor = vec4(pow(lit, vec3_splat(1.0 / 2.2) ), 1.0);
}
