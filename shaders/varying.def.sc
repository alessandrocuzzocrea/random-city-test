// The link between the mesh, the vertex shader and the fragment shader.
//
// Top block: the vertex attributes. `shaderc` needs these declared here, not just
// listed in `$input` — that is what tells it the semantics for every backend, and
// they must match `city::Vertex` and the `bgfx::VertexLayout` in render.cpp.
//
// Bottom block: the varyings the vertex shader hands to the fragment shader. The
// defaults are what a fragment shader sees for a varying the vertex shader never
// wrote, so they are deliberately loud (magenta) except for the normal.

vec3 a_position  : POSITION;
vec3 a_normal    : NORMAL;
vec2 a_texcoord0 : TEXCOORD0;
vec4 a_color0    : COLOR0;

vec3 v_normal : NORMAL    = vec3(0.0, 0.0, 1.0);
vec2 v_uv     : TEXCOORD0 = vec2(0.0, 0.0);
vec4 v_color  : COLOR0    = vec4(1.0, 0.0, 1.0, 1.0);
