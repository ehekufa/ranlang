#version 450
layout(location = 0) in vec4 vertex_color;
layout(location = 1) in vec2 uv;
layout(set = 0, binding = 0) uniform sampler2D atlas;
layout(location = 0) out vec4 output_color;
void main() {
    output_color = vertex_color * texture(atlas, uv);
}
