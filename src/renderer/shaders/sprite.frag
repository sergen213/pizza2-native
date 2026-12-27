#version 450
// Every draw goes through this shader and one dual-source blend state (dst.rgb = out_color + dst.rgb * out_keep), so
// neither blend mode, clip nor filter ends a batch; a plain alpha blend state was measured to be no faster.
// Destination alpha is left alone: targets are opaque. Images hold premultiplied, display-referred values.
#ifdef VULKAN
#define FLAT(n) layout(location = n) flat
#define PIXEL gl_FragCoord.xy
layout(set = 0, binding = 0) uniform sampler2D images[15];
layout(std430, set = 0, binding = 1) readonly buffer Pixels { uint pixels[]; };
uint word(uint i) { return pixels[i]; }
#else
#define FLAT(n) flat
noperspective in vec2 v_pixel; // see sprite.vert
#define PIXEL (floor(v_pixel) + 0.5)
uniform sampler2D images[15];
uniform usamplerBuffer pixels;
uint word(uint i) { return texelFetch(pixels, int(i)).r; }
#endif

FLAT(0) in vec4 v_map;
FLAT(1) in vec4 v_bounds;
FLAT(2) in vec4 v_tint;
FLAT(3) in uvec3 v_data;
FLAT(4) in float v_lod;

layout(location = 0, index = 0) out vec4 out_color;
layout(location = 0, index = 1) out vec4 out_keep;

const uint SOLID = 0u, NEAREST = 1u, LINEAR = 2u, AREA = 3u, STREAM = 4u; // 5 = smooth stream
const uint OPAQUE = 0u, ALPHA = 1u, ADDITIVE = 2u;                        // 3 = multiply

vec2 position;
uint kind;

ivec2 nearest_texel() {
    // The bias sends exact ties the same way everywhere instead of leaving them to rounding noise.
    return ivec2(clamp(floor(position + 1.0 / 256.0), v_bounds.xy, v_bounds.zw - 1.0));
}

vec4 sample_image(sampler2D image) {
    if (kind == NEAREST) return texelFetch(image, nearest_texel(), 0);
    if (kind == LINEAR) return textureLod(image, clamp(position, v_bounds.xy, v_bounds.zw) / vec2(v_data.yz), v_lod);
    // Area: exact coverage of the target pixel over the texels. Enlarging, this is sharp bilinear (uniform pixels with
    // one blended pixel between them); reducing, it is a box filter that skips nothing.
    vec2 reach = 0.5 * abs(v_map.zw);
    vec2 a = position - reach, b = position + reach;
    ivec2 first = ivec2(floor(a)), last = ivec2(ceil(b)) - 1;
    ivec2 low = ivec2(v_bounds.xy), high = ivec2(v_bounds.zw) - 1;
    vec4 sum = vec4(0.0);
    for (int y = first.y; y <= last.y; ++y) {
        float wy = min(b.y, float(y + 1)) - max(a.y, float(y));
        for (int x = first.x; x <= last.x; ++x) {
            float wx = min(b.x, float(x + 1)) - max(a.x, float(x));
            sum += wx * wy * texelFetch(image, clamp(ivec2(x, y), low, high), 0);
        }
    }
    return sum / (4.0 * reach.x * reach.y);
}

vec4 image_color() {
    switch (int(v_data.x & 15u)) {
#define SLOT(n) case n: return sample_image(images[n]);
    SLOT(0) SLOT(1) SLOT(2) SLOT(3) SLOT(4) SLOT(5) SLOT(6) SLOT(7)
    SLOT(8) SLOT(9) SLOT(10) SLOT(11) SLOT(12) SLOT(13) SLOT(14)
    }
    return vec4(0.0);
}

vec3 stream_pixel(ivec2 at) {
    uint format = (v_data.x >> 9) & 3u; // PixelFormat
    uint x = uint(at.x), row = v_data.y + uint(at.y) * v_data.z;
    if (format < 2u) {
        // Widened to 8 bits here: blend units round k/31 inconsistently when it lies near the middle of two steps.
        uint v = (word(row + (x >> 1)) >> ((x & 1u) * 16u)) & 0xffffu;
        uvec3 five = uvec3(format == 0u ? v >> 11 : (v >> 10) & 31u, (v >> 5) & 31u, v & 31u);
        uvec3 wide = (five * 527u + 23u) >> 6;
        if (format == 0u) wide.g = (((v >> 5) & 63u) * 259u + 33u) >> 6;
        return vec3(wide) / 255.0;
    }
    uint v = word(row + x);
    vec3 c = vec3(v & 255u, (v >> 8) & 255u, (v >> 16) & 255u) / 255.0;
    return format == 2u ? c.bgr : c;
}

vec4 cubic(float t) { // Catmull-Rom
    float t2 = t * t, t3 = t2 * t;
    return 0.5 * vec4(-t3 + 2.0 * t2 - t, 3.0 * t3 - 5.0 * t2 + 2.0, -3.0 * t3 + 4.0 * t2 + t, t3 - t2);
}

vec3 stream_smooth() { // bicubic, limited to the range of the four nearest pixels so edges do not ring
    vec2 q = position - 0.5;
    ivec2 base = ivec2(floor(q)), high = ivec2(v_bounds.zw) - 1;
    vec4 wx = cubic(q.x - float(base.x)), wy = cubic(q.y - float(base.y));
    vec3 sum = vec3(0.0), least = vec3(1.0), most = vec3(0.0);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            vec3 c = stream_pixel(clamp(base + ivec2(x - 1, y - 1), ivec2(0), high));
            sum += wx[x] * wy[y] * c;
            if ((x == 1 || x == 2) && (y == 1 || y == 2)) { least = min(least, c); most = max(most, c); }
        }
    return clamp(sum, least, most);
}

void main() {
    position = v_map.xy + PIXEL * v_map.zw;
    kind = (v_data.x >> 4) & 7u;
    uint blend = (v_data.x >> 7) & 3u;
    vec4 c = kind == SOLID    ? vec4(1.0)
             : kind < STREAM  ? image_color()
             : kind == STREAM ? vec4(stream_pixel(nearest_texel()), 1.0)
                              : vec4(stream_smooth(), 1.0);
    if (blend != OPAQUE) c *= vec4(v_tint.rgb * v_tint.a, v_tint.a);
    if (blend == OPAQUE) {
        out_color = vec4(c.rgb * v_tint.rgb, 1.0);
        out_keep = vec4(0.0);
    } else if (blend == ALPHA) {
        out_color = c;
        out_keep = vec4(1.0 - c.a);
    } else if (blend == ADDITIVE) {
        out_color = vec4(c.rgb, 0.0);
        out_keep = vec4(1.0);
    } else {
        out_color = vec4(0.0);
        out_keep = vec4(1.0 - c.a + c.rgb, 1.0);
    }
}
