#version 450
layout(location = 0) in vec4 area;
layout(location = 1) in ivec4 source;
layout(location = 2) in vec4 tint;
layout(location = 0) out vec2 uv;
layout(location = 1) flat out ivec4 texel_bounds;
layout(location = 2) flat out vec4 modulation;

void main() {
    const vec2 vertices[6] = vec2[6](vec2(0, 0), vec2(1, 0), vec2(0, 1),
                                     vec2(0, 1), vec2(1, 0), vec2(1, 1));
    uv = vertices[gl_VertexIndex];
    texel_bounds = source;
    modulation = tint;
    gl_Position = vec4(2.0 * mix(area.xy, area.zw, uv) - 1.0, 0.0, 1.0);
}
