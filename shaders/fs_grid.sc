// Grid overlay fragment shader. The colour — including its 0.75 alpha — is already
// in the vertex, so this just hands it on and the blend state does the rest.
$input v_color

#include <bgfx_shader.sh>

void main()
{
    gl_FragColor = v_color;
}
