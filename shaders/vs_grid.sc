// Grid overlay vertex shader: the only difference from the terrain shader is that
// lines carry no normal and no uv.
$input a_position, a_color0
$output v_color

#include <bgfx_shader.sh>

void main()
{
    gl_Position = mul(u_modelViewProj, vec4(a_position, 1.0) );
    v_color     = a_color0;
}
