#version 450
layout(set = 0, binding = 0) uniform sampler2D texels;
layout(location = 0) in vec2 uv;
layout(location = 1) flat in ivec4 texel_bounds;
layout(location = 2) flat in vec4 modulation;
layout(location = 0) out vec4 pixel;

void main() {
    ivec2 lo = texel_bounds.xy;
    ivec2 hi = texel_bounds.zw;
    // Sample only this cell, even if interpolation rounds to its edge.
    ivec2 coord = ivec2(floor(vec2(lo) + uv * vec2(hi - lo)));
    pixel = texelFetch(texels, clamp(coord, lo, hi - ivec2(1)), 0) * modulation;
}
