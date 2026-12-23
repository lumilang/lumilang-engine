#version 300 es
// A vertex of the frame list (lumilang_frame_list.h), found by gl_VertexID: six a slot, the slot's word in `slots` its record's
// first texel in `records` << 1, | 1 for a quad. A quad (frame_quad_t) opens into corners top left, top right, bottom left twice,
// top right, bottom right; a triangle (frame_triangle_t) draws its three, and its last three fall on its third corner. `screen`
// is the document's size in its own pixels; every texture is `row` texels wide.
in vec4 item;
uniform vec2 screen; uniform bool items; uniform float flip; uniform int row;
uniform highp usampler2D records; uniform highp usampler2D slots; uniform highp isampler2D clips;
out vec4 shade; out vec2 place; out vec2 within; flat out vec4 form; flat out vec4 cut; flat out float sort; flat out vec3 mark_ink; flat out uvec2 recipe;
ivec2 texel_of(int at) { return ivec2(at % row, at / row); }
vec4 bytes(uint word) { return vec4(uvec4(word, word >> 8, word >> 16, word >> 24) & 255u) / 255.0; }
float half_word(uint word) { int low = int(word & 65535u); return float(low >= 32768 ? low - 65536 : low); }
void main() {
    int corner = gl_VertexID % 6;
    uint slot = texelFetch(slots, texel_of(gl_VertexID / 6), 0).r;
    int at = int(slot >> 1);
    uvec4 first = texelFetch(records, texel_of(at), 0), second = texelFetch(records, texel_of(at + 1), 0);
    if ((slot & 1u) != 0u) {
        corner = corner == 3 ? 2 : corner == 4 ? 1 : corner == 5 ? 3 : corner;
        bvec2 far_side = bvec2((corner & 1) != 0, corner > 1);
        uvec4 shape = texelFetch(records, texel_of(at + 2), 0), paint = texelFetch(records, texel_of(at + 3), 0), marks = texelFetch(records, texel_of(at + 4), 0);
        place = mix(uintBitsToFloat(first.xy), uintBitsToFloat(first.zw), far_side);
        within = mix(uintBitsToFloat(second.xy), uintBitsToFloat(second.zw), far_side);
        uint ramp = marks.x >> 16 & 255u;
        shade = (ramp == 1u && far_side.x) || (ramp == 2u && far_side.y) ? bytes(paint.y) : bytes(paint.x);
        form = uintBitsToFloat(shape);
        cut = vec4(half_word(paint.z), half_word(paint.z >> 16), half_word(paint.w), half_word(paint.w >> 16));
        sort = float(marks.x & 255u) + float(marks.x >> 8 & 255u) / 64.0;   // a box's grain rides in its kind's fraction (FRAME_GRAIN_STEPS)
        mark_ink = bytes(marks.y).rgb; recipe = marks.zw;
    } else {
        place = uintBitsToFloat(corner == 0 ? first.xy : corner == 1 ? first.zw : second.xy);
        shade = bytes(second.z); cut = vec4(texelFetch(clips, texel_of(int(second.w)), 0));
        within = vec2(0.0); form = vec4(0.0); sort = 0.0; mark_ink = vec3(0.0); recipe = uvec2(0u);
    }
    if (items) shade = item;
    gl_Position = vec4(place.x / screen.x * 2.0 - 1.0, (place.y / screen.y * 2.0 - 1.0) * flip, 0.0, 1.0);
}
