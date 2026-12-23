#version 300 es
// Every kind of the frame list in one program, so a frame is one draw in order. Output is premultiplied.
// Hazard: no `discard` in here. A fragment that draws nothing writes zero, which the premultiplied blend leaves alone; a
// discard keeps a tiled chip from its early tests.
precision highp float;
precision highp int;   // a fragment's int is mediump by default: the marks' hash and products need 32 bits
in vec4 shade; in vec2 place; in vec2 within; flat in vec4 form; flat in vec4 cut; flat in float sort; flat in vec3 mark_ink; flat in uvec2 recipe;
uniform float scale;      // output pixels a document pixel
uniform bool items;       // draw each item's number, not its colour
uniform bool tally;       // draw 1/255 a fragment: how many pixels the list shades
uniform bool solid;       // the CPU's frame has no alpha
uniform bool panel;       // LVGL's RGB565 blend into an RGB565 target holding 1 - colour (a page that shows a panel's own 16-bit colour); unset, 8 bits
uniform vec2 screen;
uniform vec2 piece_size;
uniform float glyph_size;
uniform sampler2D under;  // the CPU's own frame: B, G, R, A, straight
uniform sampler2D pieces; // pieces of it copied aside
uniform sampler2D glyphs; // coverage
uniform highp isampler2D hulls;   // one row a hull shadow: its fall, then three texels an edge (lumilang_frame_list.h FRAME_HULL_TEXELS)
out vec4 result;

float rounded(vec2 at, vec2 half_size, float radius) {
    vec2 beyond = abs(at) - (half_size - radius);
    return length(max(beyond, 0.0)) + min(max(beyond.x, beyond.y), 0.0) - radius;
}

// A box's pattern, lumilang_paint_math.h's integer arithmetic step for step, so its hash places every mark where the CPU does.
int mark, period, mark_width, offset_max, ink_alpha, streak_gain, blur_soft, seed;

uint hash_end(uint mixed) { mixed ^= mixed >> 15; mixed *= 0x2c1b3c6du; mixed ^= mixed >> 12; return mixed; }

uint paint_hash(int first, int second, int key) { return hash_end(uint(first) * 0x27d4eb2du ^ (uint(second) * 0x165667b1u ^ (uint(key) + 1u) * 0x9e3779b1u)); }

uint grain_hash(int key, int row) { return hash_end(uint(row) * 0x165667b1u ^ (uint(key) + 1u) * 0x9e3779b1u); }

// 0..31: the grain level of box column `column`, row `row` in a plane of 2^bits entries (paint_grain_shift(), paint_grain_slots()).
int grain_level(int column, int row, int key, int bits) {
    uint entry = (uint(column) + ((grain_hash(key, row) >> uint(32 - bits)) & ~3u)) & ((1u << uint(bits)) - 1u);
    uint odd_key = grain_hash(key, -1 - int(entry & 3u)), width = uint(bits - 2), mask = (1u << width) - 1u, position = entry >> 2;
    position ^= position >> 4; position = position * (odd_key | 1u) & mask;
    position ^= position >> 3; position = position * ((odd_key >> 11) | 1u) & mask;
    position ^= position >> 2; position = position * ((odd_key >> 21) | 1u) & mask;
    return int(position >> (width - 5u));
}

int toward_zero(int dividend, int divisor) { return dividend < 0 ? -(-dividend / divisor) : dividend / divisor; }   // C's division

int line_key(int index) {
    if (mark == 3) return int((paint_hash(index, 7, seed) >> 24) * uint(streak_gain) >> 8);
    if (offset_max == 0) return 0;
    return int((paint_hash(index, 3, seed) >> 16) * uint(offset_max + 1) >> 16);
}

int line_alpha(int key, int phase) {
    if (mark == 3) return key;
    phase -= key;
    if (phase < 0) phase += period;
    if (blur_soft == 0) return phase < mark_width ? ink_alpha : 0;
    bool inside = phase < mark_width;
    int distance = (inside ? 1 : -1) * min(inside ? phase : phase - mark_width, inside ? mark_width - phase : period - phase);
    return clamp(ink_alpha / 2 + toward_zero(distance * ink_alpha, 2 * blur_soft), 0, ink_alpha);
}

int line_at(int at) { return line_alpha(line_key(at / period), at % period); }

int turn_of(int dx, int dy) {
    int across = abs(dx), up = abs(dy);
    if (across == 0 && up == 0) return 0;
    bool near_vertical = across <= up;
    int ratio = ((near_vertical ? across : up) << 12) / (near_vertical ? up : across);
    int octant = (ratio + ((((ratio * (4096 - ratio)) >> 12) * 1425) >> 12)) >> 5;
    int angle = near_vertical ? octant : 256 - octant;
    if (dy > 0) angle = 512 - angle;
    return dx < 0 ? (1024 - angle) & 1023 : angle;
}

int root_of(int square) {   // fm_isqrt(): the float root is within one of it below 2^26; no loop, so no unbounded fragment
    square = clamp(square, 0, 1 << 26);
    int root = int(sqrt(float(square)));
    if (root * root > square) root--;
    if ((root + 1) * (root + 1) <= square) root++;
    return root;
}

// A radial (1) or conic (2) ramp's colour at box column `column`, row `row`: paint_radius_run()'s or paint_angle_run()'s parameter, then
// paint_ramp()'s segments: the near stop, the middle one at its place (with a middle), the far one.
vec3 round_ramp(int column, int row, int width, int height, vec3 near_stop) {
    int dx = 2 * column - (width - 1), dy = 2 * row - (height - 1), parameter;
    if ((recipe.x >> 29 & 3u) == 1u) {
        int reach = min(width, height) > 2 ? min(width, height) - 1 : 1;
        parameter = (min(root_of(dx * dx + dy * dy), reach) * ((4095 << 12) / reach)) >> 12;
    } else {
        parameter = turn_of(dx, dy) << 2;
    }
    bool middle = (recipe.x >> 31) != 0u;
    int place = middle ? int(recipe.y >> 24) * 4095 / 100 : 4095, far_segment = parameter > place ? 1 : 0;
    int from = far_segment == 1 ? place : 0, inverse = far_segment == 1 ? (4096 << 14) / (4095 - place) : (4096 << 14) / place;
    float mixed = float(clamp(((parameter - from) * inverse) >> 14, 0, 4096)) / 4096.0;
    vec3 middle_stop = middle ? vec3(uvec3(recipe.y >> 16, recipe.y >> 8, recipe.y) & 255u) / 255.0 : mark_ink;
    return far_segment == 1 ? mix(middle_stop, mark_ink, mixed) : mix(near_stop, middle_stop, mixed);
}

// A shadow, lumilang_shadow_math.h's integers step for step: shadow_alpha() at `distance` 1/8 px from the grown shape's edge.
int shadow_alpha(int distance, int band_half, int reach, int opacity) {   // `half` is reserved in GLSL
    int across = reach - distance;
    if (across <= 0) return 0;
    if (across >= 2 * band_half) return opacity;
    int ramp = (across * ((256 << 12) / (2 * band_half))) >> 12;
    return (((ramp * ramp * (768 - 2 * ramp)) >> 16) * opacity) >> 8;
}

int shadow_root(int across, int down, int square) {   // shadow_root_pair()
    int big = max(abs(across), abs(down)), small = min(abs(across), abs(down)), guess = (big * 31 + small * 13) >> 5;
    return guess != 0 ? (guess + square / guess) >> 1 : 0;
}

// shadow_knock_span(): whether the pixel `at` (1/8 px from the shadow's centre) lies where the box the ink's offset names hides it.
bool shadow_hidden(ivec2 at, int half_x, int half_y, int radius) {
    ivec2 offset = ivec2(round(mark_ink.xy * 255.0));
    offset -= 256 * ivec2(greaterThan(offset, ivec2(127)));
    ivec2 cell = (at + offset * 8 + ivec2(half_x, half_y) - 4) >> 3;   // the box's column and row
    int width = half_x / 4, height = half_y / 4;
    if (cell.y <= 0 || cell.y >= height - 1) return false;
    int edge = min(cell.y, height - 1 - cell.y), inset = 0, up = 2 * (radius - edge) - 1;
    if (edge < radius) inset = radius - (root_of(4 * radius * radius - up * up) >> 1);   // box_round_inset()
    return cell.x >= inset + 1 && cell.x <= width - 2 - inset;
}

// shadow_round_row()'s alpha at the fragment, or -1 under its box.
int shadow_at() {
    ivec2 at = ivec2(floor(within + 0.5));   // 8 x + 4 less the centre at a pixel's centre
    int cosine = int(recipe.x & 65535u) - 32768, sine = int(recipe.x >> 16) - 32768;
    int reach = int(recipe.y & 65535u) - 32768, opacity = int(recipe.y >> 16 & 255u);
    int straight_x = int(form.x), straight_y = int(form.y), radius = int(form.z);
    if (mark_ink.z > 0.0 && shadow_hidden(at, straight_x + radius, straight_y + radius, radius / 8)) return -1;
    int along = at.x * cosine + at.y * sine, beside = at.y * cosine - at.x * sine;
    int past_x = abs(along >> 14) - straight_x, past_y = abs(beside >> 14) - straight_y, far = radius + reach;
    if (past_x <= 0 || past_y <= 0) return shadow_alpha(max(past_x, past_y) - radius, int(form.w), reach, opacity);
    uint square = uint(past_x) * uint(past_x) + uint(past_y) * uint(past_y);
    if (square >= uint(far > 0 ? far * far : 0)) return 0;
    return shadow_alpha(shadow_root(past_x, past_y, int(square)) - radius, int(form.w), reach, opacity);
}

// shadow_polygon_row()'s alpha at the fragment for the hull in row `row` of the table, its integers step for step; one pass over the
// edges gathers both the deepest edge line and shadow_polygon_outside()'s nearest foot or end, which only edges facing the pixel give.
int hull_at(int row) {
    ivec2 at = ivec2(floor(within + 0.5));   // 8 x + 4 at a pixel's centre, the layer's units
    ivec4 fall = texelFetch(hulls, ivec2(0, row), 0);   // count, half, reach, opacity
    int most = -2147483647 - 1, perpendicular = 2147483647, end_x = 0, end_y = 0;
    uint end_square = 0xFFFFFFFFu;
    for (int edge = 0; edge < 16; edge++) {
        if (edge >= fall.x) break;
        ivec4 line = texelFetch(hulls, ivec2(1 + 3 * edge, row), 0);   // normal x, y, offset, middle x
        int side = line.x * at.x + line.y * at.y - line.z;
        most = max(most, side);
        if (side <= 0) continue;
        ivec4 span = texelFetch(hulls, ivec2(2 + 3 * edge, row), 0);   // middle y, edge x, y, before
        int past = texelFetch(hulls, ivec2(3 + 3 * edge, row), 0).x;
        int from_x = at.x - line.w, from_y = at.y - span.x, along = from_x * span.y + from_y * span.z;
        if (along > span.w && along < past) { perpendicular = min(perpendicular, side >> 14); continue; }
        from_x += span.y >> 1;
        from_y += span.z >> 1;
        if (along >= past) { from_x -= span.y; from_y -= span.z; }
        uint square = uint(from_x) * uint(from_x) + uint(from_y) * uint(from_y);
        if (square < end_square) { end_square = square; end_x = from_x; end_y = from_y; }
    }
    int distance = most >> 14;
    if (most > 0) {
        if (distance >= fall.z) return 0;
        distance = end_square > 0x7FFFFFFFu ? perpendicular : min(shadow_root(end_x, end_y, int(end_square)), perpendicular);
    }
    return shadow_alpha(distance, fall.y, fall.z, fall.w);
}

// PAINT_BAYER[(row & 3) * 4 + (column & 3)] in bits: a file-scope array shifts the Android emulator's uniforms (scale read 0).
int bayer(int column, int row) {
    int across = (column ^ row) & 3;
    return (across & 1) << 3 | (row & 1) << 2 | (across & 2) | (row >> 1 & 1);
}

// rast_mix_spread(): 5-6-5, (a + 4) >> 3 of 32, floored after `threshold` / 32 of a level; the target's rounding of 1 - colour is that floor.
vec4 panel_blend(vec3 colour, float alpha, int threshold) {
    uvec3 cut = uvec3(floor(colour * 255.0 + 0.5)) >> uvec3(3u, 2u, 3u);
    float mix5 = float((uint(floor(alpha * 255.0 + 0.5)) + 4u) >> 3);
    if (mix5 < 0.5) return vec4(0.0);
    vec3 lattice = vec3(cut) / vec3(31.0, 63.0, 31.0);
    if (mix5 > 31.5) return vec4(1.0 - lattice, 1.0);
    float weight = mix5 / 32.0;
    return vec4((1.0 - lattice) * weight + (0.49 - float(threshold) / 32.0) / vec3(31.0, 63.0, 31.0), weight);
}

// 0..255: paint_mark_chunk() at box column `column`, row `row` of a box `width` x `height`.
int mark_alpha(int column, int row, int width, int height) {
    mark = int(recipe.x & 7u);
    int angle_step = int(recipe.x >> 3 & 3u), level = int(recipe.x >> 13 & 127u), pitch = int(recipe.x >> 20 & 127u);
    int jitter = int(recipe.y & 127u), alpha = int(recipe.y >> 7 & 127u), count = int(recipe.y >> 14 & 255u), blur = int(recipe.y >> 22 & 127u);
    seed = int(recipe.x >> 5 & 255u);
    period = mark == 5 ? 1024 : pitch;
    mark_width = max(period * level / 100, 1);
    offset_max = period * jitter / 100;
    ink_alpha = (clamp(alpha, 0, 100) * 255 + 50) / 100;
    streak_gain = level * alpha * 256 / 10000;
    blur_soft = blur > 0 ? max(period * blur / 200, 1) : 0;
    int dx = 2 * column - (width - 1), dy = 2 * row - (height - 1);
    if (mark <= 3) {   // lines, grid, streaks: a grid's second family 90 degrees on, the brighter wins
        int strongest = 0;
        for (int family = 0; family < (mark == 2 ? 2 : 1); family++) {
            int way = (angle_step + family * 2) & 3;
            int at = way == 0 ? row : way == 1 ? column + row : way == 2 ? column : column - row + period * 4096;
            strongest = max(strongest, line_at(at));
        }
        return strongest;
    }
    if (mark == 4) return line_at(root_of(dx * dx + dy * dy) >> 1);
    if (mark == 5) { int at = turn_of(dx, dy) * count; return line_alpha(line_key(at >> 10), at & 1023); }
    if (mark == 6) {
        int down = 2 * (row % pitch) + 1 - pitch, side = 2 * (column % pitch) + 1 - pitch;
        return side * side + down * down <= (pitch * pitch * level * 834) >> 16 ? ink_alpha : 0;
    }
    return bayer(column, row) < (level * 16 + 50) / 100 ? ink_alpha : 0;   // dither
}

void main() {
    result = vec4(0.0);
    if (place.x < cut.x || place.y < cut.y || place.x >= cut.z + 1.0 || place.y >= cut.w + 1.0) return;
    float cover = 1.0;
    if (sort > 0.5 && sort < 1.5) {          // a light: paint_glow_row()'s (1 - q)^2 of the squared distance in the box's ellipse from its focus
        float across = (2.0 * within.x - form.x) / form.x;
        float down = 2.0 * within.y - form.z;
        float reach = down < 0.0 ? form.z : 2.0 * form.y - form.z;
        float distance = across * across + down * down / (reach * reach);
        float soft = distance < 1.0 ? (1.0 - distance) * (1.0 - distance) : 0.0;
        cover = 1.0 - (1.0 - soft) * form.w / 100.0;
    } else if (sort > 1.5 && sort < 3.5 && form.z >= 0.0) {   // a rounded box, or its ring; a negative radius is the quad alone
        cover = clamp(0.5 - rounded(within, form.xy, form.z) * scale, 0.0, 1.0);
        if (sort > 2.5) cover *= clamp(0.5 + rounded(within, form.xy - form.w, max(form.z - form.w, 0.0)) * scale, 0.0, 1.0);
    } else if (sort > 4.5 && sort < 5.5) {   // a glyph
        cover = texture(glyphs, within / glyph_size).r;
    } else if (sort > 6.5) {                 // a hull's shadow
        cover = float(hull_at(int(recipe.x))) / 255.0;
    } else if (sort > 5.5) {                 // a shadow
        int level = shadow_at();
        if (level < 0) return;
        cover = float(level) / 255.0;
    }
    if (sort > 3.5 && sort < 4.5) {          // a piece of the CPU's picture
        vec4 texel = form.x > 0.5 ? texture(pieces, within / piece_size) : texture(under, place / screen);
        if (solid) texel.a = 1.0;
        if (tally) { result = vec4(1.0 / 255.0); return; }
        if (items) { if (texel.a > 0.01) result = vec4(shade.rgb, 1.0); return; }
        result = panel ? panel_blend(texel.bgr, texel.a, 0) : vec4(texel.bgr * texel.a, texel.a);
        return;
    }
    vec3 tone = shade.rgb;
    if (sort > 1.5 && sort < 2.5 && (recipe.x >> 29 & 3u) != 0u && !items) {
        ivec2 at = ivec2(floor(within + form.xy)), size = ivec2(form.xy * 2.0 + 0.5);
        tone = round_ramp(at.x, at.y, size.x, size.y, tone);
    }
    if (sort > 2.0 && sort < 2.5 && !items) {   // a box's grain: the CPU's level at its pixel of the paint's box, the kernel's amplitude (paint_noise)
        ivec2 at = ivec2(floor(within + form.xy)) + ((recipe.x & (7u | 3u << 29)) == 0u ? ivec2(recipe.y & 4095u, recipe.y >> 12 & 4095u) : ivec2(0));
        int shift = (grain_level(at.x, at.y, int(recipe.x >> 5 & 255u), 9 + int(recipe.x >> 27 & 3u)) - 16) * int(floor((sort - 2.0) * 64.0 + 0.5)) * 11 >> 2;
        tone = clamp(tone + vec3(shift, 2 * shift, shift) / vec3(256.0 * 31.0, 256.0 * 63.0, 256.0 * 31.0), 0.0, 1.0);   // 5-6-5 levels, eight fraction bits
    }
    if (sort > 1.5 && sort < 2.5 && (recipe.x & 7u) != 0u && !items) {   // the mark's ink over the box's colour, paint_ink_over()'s weight
        ivec2 at = ivec2(floor(within + form.xy)), size = ivec2(form.xy * 2.0 + 0.5);
        tone = mix(tone, mark_ink, float((mark_alpha(at.x, at.y, size.x, size.y) + 4) >> 3) / 32.0);
    }
    float opacity = shade.a;
    if (panel && sort < 0.5 && opacity < 252.5 / 255.0) opacity = floor(floor(opacity * 255.0 + 0.5) * 255.0 / 256.0) / 255.0;   // rast_span()'s LV_OPA_MIX2(255, opacity)
    float alpha = opacity * cover;
    if ((items || tally) && alpha <= 0.01) return;   // items: the item's own alpha rides in shade.a
    if (tally) { result = vec4(1.0 / 255.0); return; }
    if (items) { result = vec4(shade.rgb, 1.0); return; }
    ivec2 pixel = ivec2(floor(place));
    result = panel ? panel_blend(tone, alpha, sort > 0.5 && sort < 1.5 ? bayer(pixel.x, pixel.y) * 2 + 1 : 0) : vec4(tone * alpha, alpha);
}
