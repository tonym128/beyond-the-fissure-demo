#version 460
#extension GL_EXT_shader_8bit_storage : require
#extension GL_EXT_shader_explicit_arithmetic_types_int8 : require
layout(local_size_x = 8, local_size_y = 8) in;

struct Layer {
    ivec2 photoSize;
    int start;                 // in photo[]
    int slot;                  // in room[]
    int exact;                 // the photograph is of this very room, not of one like it
    int dy, top, bottom;       // rows of 200: moved down by, and seen from, to
    vec4 palette[16];          // the room's colours when it was painted, linear; the first one's alpha: how much of it shows
    vec4 change[3];            // what the game's colours have become since then, as a whole: a row for red, green and blue
};

// Kept the same as Params in renderer.cpp
layout(set = 0, binding = 0, std430) readonly buffer Params {
    vec4 palette[16];          // linear light
    ivec2 size;
    int smoothing;
    int neural;                // has the network run on this picture?
    float strength, texture_, relief, light;
    float grain, compare;
    uint seed;
    int osd;
    int layers;                // photographs on the screen: two while it slides from one place to the next
    float time;                // seconds of the game, for what moves in them
    float motion;
    int figures;               // are there any numbers in owners[]?
    float glow;
    float keep;                // how far the light and colours stay those of before the network
    float spare[2];
    Layer layer[2];
    uint8_t text[320 * 200];   // the menu: 0 nothing, 1 behind the letters, 2 a letter, 3 a lit letter
    uint8_t room[2 * 320 * 200];   // the rooms the photographs are of, in palette indices, by slot
};
layout(set = 0, binding = 1, std430) readonly buffer Pixels { uint8_t pixels[]; };
layout(set = 0, binding = 2) uniform sampler2D blurred;                 // flat, and all its smaller sizes
layout(set = 0, binding = 3, rgba16f) uniform image2D flat_;           // linear; alpha: how much of it is text
layout(set = 0, binding = 4, rgba16f) uniform image2D frame;           // as shown (sRGB curve); the network's picture
layout(set = 0, binding = 5, rgba16f) uniform image2D before;          // frame, as it was before the network
layout(set = 0, binding = 6, rgba8) uniform writeonly image2D result;
layout(set = 0, binding = 7, std430) readonly buffer PhotoPixels { uint photo[]; };

struct Drawn {                 // one figure at one place (sprites.h)
    vec2 corner, scale;        // on the 320x200 screen; its pixels to one of those
    int file;
    int spare[3];
};
struct File {
    int kind, start, width, height;
    vec4 change[3];            // as for a photograph
    int levels;
    float shown;               // how much of it shows
    int spare[2];
};
layout(set = 0, binding = 8, std430) readonly buffer Owners { uint owners[]; };       // two to a word, as pixels[]
layout(set = 0, binding = 9, std430) readonly buffer Places { Drawn places[65536]; };
layout(set = 0, binding = 10, std430) readonly buffer Files { File files[]; };
layout(set = 0, binding = 11, std430) readonly buffer Paint { uint paint[]; };

const uint PAINTED_ = 0u, LIGHT_ = 1u, SHADOW_ = 2u;
const uint TEXT = 0x10u, DRAWN = 0x20u, DARKER = 0x40u, LIGHTER = 0x80u;   // hd_raster.h

vec3 encode(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    return mix(12.92 * c, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}
vec3 decode(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
vec3 changed(vec4 m[3], vec3 c) { const vec4 v = vec4(c, 1); return max(vec3(dot(m[0], v), dot(m[1], v), dot(m[2], v)), 0.0); }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
uint hash(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return v.x ^ v.z;
}
float random(ivec2 p, uint s) { return float(hash(uvec3(p, s)) >> 8) / 16777215.0; }

// Which photograph this pixel (of the game's, several to one of ours) is scenery of; -1: none
int scenery(ivec2 p, uint c) {
    if ((c & (TEXT | DRAWN)) != 0u) return -1;
    const ivec2 q = p * ivec2(320, 200) / (size * smoothing);
    for (int n = 0; n < layers; ++n) {
        if (q.y < layer[n].top || q.y >= layer[n].bottom) continue;
        if (layer[n].exact != 0) return n;
        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) {
            const ivec2 r = clamp(q + ivec2(i, j - layer[n].dy), ivec2(0), ivec2(319, 199));
            if (uint(room[(layer[n].slot * 200 + r.y) * 320 + r.x]) == (c & 15u)) return n;
        }
    }
    return -1;
}

// The number of the figure a pixel of the game's belongs to, or 0
uint owner(ivec2 p) {
    if (figures == 0) return 0u;
    const int i = p.y * size.x * smoothing + p.x;
    return owners[i >> 1] >> ((i & 1) * 16) & 0xFFFFu;
}
