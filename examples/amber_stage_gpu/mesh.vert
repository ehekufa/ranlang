#version 450
layout(location = 0) in vec4 position;
layout(location = 1) in vec4 color;
layout(location = 2) in vec4 packed_uv;
layout(location = 1) out vec2 uv;
layout(location = 0) out vec4 vertex_color;
void main() {
    gl_Position = vec4(position.xy, 0, 1);
    vertex_color = color;
    uv = packed_uv.zw;
}
