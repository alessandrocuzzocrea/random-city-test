// Terrain fragment shader. Step 3 lights it with a fixed sun; once the renderer has
// uniforms this becomes the same directional light the Bevy build had.
$input v_normal, v_uv, v_color

#include <bgfx_shader.sh>

void main()
{
    vec3  normal  = normalize(v_normal);
    float diffuse = max(dot(normal, normalize(vec3(0.4, 0.8, 0.5) ) ), 0.0);

    gl_FragColor = vec4(v_color.rgb * (0.3 + diffuse), 1.0);
}
