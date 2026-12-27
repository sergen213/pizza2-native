#version 450
// One axis-aligned quad per instance. Shared by both backends: Vulkan compiles it to SPIR-V at build time, OpenGL
// compiles the same text with "#version 330 core". See Instance in canvas_core.h.
#ifdef VULKAN
#define FLAT(n) layout(location = n) flat
#define VERTEX gl_VertexIndex
layout(push_constant) uniform Target { vec2 pixel_to_ndc; };
#else
#define FLAT(n) flat
#define VERTEX gl_VertexID
uniform vec2 pixel_to_ndc;
#endif

layout(location = 0) in vec4 a_rect;   // target pixels: x0, y0, x1, y1
layout(location = 1) in vec4 a_map;    // texel = a_map.xy + target pixel * a_map.zw
layout(location = 2) in vec4 a_bounds; // texels that may be read: x0, y0, x1, y1
layout(location = 3) in vec4 a_tint;
layout(location = 4) in uvec3 a_data;  // mode, then width/height (images) or word offset/words per row (streams)

FLAT(0) out vec4 v_map;
FLAT(1) out vec4 v_bounds;
FLAT(2) out vec4 v_tint;
FLAT(3) out uvec3 v_data;
FLAT(4) out float v_lod;
#ifndef VULKAN
// Instead of gl_FragCoord: Mesa since 22.3 turns that one upside down when a frame buffer is cleared right after it was bound.
noperspective out vec2 v_pixel;
#endif

void main() {
    vec2 corner = vec2(VERTEX & 1, VERTEX >> 1);
    gl_Position = vec4(mix(a_rect.xy, a_rect.zw, corner) * pixel_to_ndc - 1.0, 0.0, 1.0);
#ifndef VULKAN
    v_pixel = mix(a_rect.xy, a_rect.zw, corner);
#endif
    v_map = a_map;
    v_bounds = a_bounds;
    v_tint = a_tint;
    v_data = a_data;
    v_lod = 0.0;
    if (((a_data.x >> 4) & 7u) == 2u) { // linear: keep the filter footprint inside the source rectangle
        float last_level = float((a_data.x >> 12) & 15u);
        v_lod = clamp(log2(max(abs(a_map.z), abs(a_map.w))), 0.0, last_level);
        float inset = 0.5 * exp2(ceil(v_lod));
        vec2 size = vec2(a_data.yz);
        vec2 middle = 0.5 * (a_bounds.xy + a_bounds.zw);
        // The sampler already clamps at the edges of the texture itself.
        vec2 low = mix(a_bounds.xy + inset, vec2(0.0), lessThanEqual(a_bounds.xy, vec2(0.0)));
        vec2 high = mix(a_bounds.zw - inset, size, greaterThanEqual(a_bounds.zw, size));
        v_bounds = vec4(min(low, middle), max(high, middle));
    }
}
