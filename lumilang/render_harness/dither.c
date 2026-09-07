/* @req UI-27
 *
 * Three effects, on purpose kept as three separate passes rather than folded
 * into one clever loop, because they approximate three different physical
 * causes and the owner asked for them to stay legible as such:
 *
 *  1. CONTRAST LIFT - real e-paper's black state is a dark pigment, not an
 *     absence of light, and its usable contrast ratio is far below an
 *     LCD's. Mapping the darkest level to RGB (0,0,0) and the lightest to
 *     (255,255,255) would show a contrast this medium cannot produce. So
 *     the two endpoints are moved inward and warmed - BLACK below is a dark
 *     warm grey, WHITE a slightly warm off-white - before anything is
 *     quantised. Illustrative values: no panel this project owns is a
 *     colour reference, and none is claimed here (SPEC.md section 5 says
 *     the four display classes are illustrative, not a fidelity match).
 *  2. QUANTISE + DITHER - the level count a real panel can hold (2 for
 *     mono, 16 for 4-bit grey, a handful of fixed inks for palette).
 *     Floyd-Steinberg error diffusion, not ordered/Bayer: it was chosen
 *     because the designer's own dropped-in images (lumilang/render_harness's
 *     runtime asset loading) are as likely to be photographic as they are
 *     UI chrome, and error diffusion holds detail in continuous-tone source
 *     material better than a fixed ordered matrix does - the classic
 *     trade-off between the two, decided here by what this tool is for.
 *  3. GRAIN - real e-paper has a visible micro-texture from its own
 *     physical structure, independent of content. This is a fixed,
 *     deterministic per-pixel perturbation (see grain() below) added to
 *     the luminance/channel values *before* quantisation, so it rides
 *     along in the dithered result as texture rather than being painted on
 *     top of it afterwards - distinct from the dithering pattern itself
 *     (which approximates grey levels spatially), and it is why this file
 *     keeps a dedicated pass for it rather than merging it into the error
 *     term above.
 *
 * Determinism matters more here than usual: `render_harness --serve` must
 * answer the same document with the same bytes on every request (that is
 * how a caller can tell the server is not introducing nondeterminism), so
 * grain() is a pure function of pixel position - no time(), no rand(), no
 * per-process state - and Floyd-Steinberg's raster-order error diffusion is
 * itself already deterministic.
 *
 * Rendering only, not authoring: this runs after lumilang_render() has already
 * built and drawn the document through the one real renderer, at the one
 * compiled-in theme. Nothing here reads `when: {display: ...}` or picks a
 * different theme per display class - that branch-selection mechanism does
 * not exist, and this file is not where it would go if it did.
 */
#include "dither.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* The lifted endpoints. #2A2824 and #F6F2E9 - a dark warm grey and a warm
 * off-white - roughly what a matte black pigment and an uncoated paper
 * substrate read as under office light. Picked by eye against the same kind
 * of e-paper product photography this project has no board to check against;
 * the "warm" bias (R,G slightly ahead of B) is deliberate on both ends,
 * because a cold-toned pair would still read as a backlit screen rather
 * than a reflective one. */
static const int BLACK[3] = {0x2A, 0x28, 0x24};
static const int WHITE[3] = {0xF6, 0xF2, 0xE9};

/* Deterministic, position-only noise in roughly [-6, 6] - "subtle" relative
 * to the 0..255 range a channel spans, and never seeded from anything that
 * varies between two renders of the same document (the whole point of it
 * being reproducible). Integer hashing (Thomas Wang / MurmurHash-style mix)
 * rather than a PRNG: no state to carry between pixels, so the value at
 * (x, y) is the same however the image is walked. */
static int grain(int x, int y)
{
    uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (int) (h % 13u) - 6;                 /* -6..+6 */
}

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Grey and mono are one channel, quantised to `levels` steps and then
 * looked up through the lifted BLACK..WHITE gradient - so the *dithering
 * decision* is made in the document's real luminance (plus grain), and only
 * the *ink colour* it is painted with is warmed and contrast-reduced. */
static void dither_levels(uint8_t *rgb, int w, int h, int levels)
{
    float *lum = malloc(sizeof(float) * (size_t) w * (size_t) h);
    if (!lum) return;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const uint8_t *p = rgb + ((size_t) y * w + x) * 3;
            float l = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
            lum[(size_t) y * w + x] = l + (float) grain(x, y);
        }
    }
    int steps = levels - 1;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            size_t idx = (size_t) y * w + x;
            float v = lum[idx];
            if (v < 0) v = 0; else if (v > 255) v = 255;
            int q = (int) (v / 255.0f * steps + 0.5f);
            float qv = (float) q / (float) steps * 255.0f;
            float err = v - qv;
            /* Floyd-Steinberg: 7/16 right, 3/16 below-left, 5/16 below,
             * 1/16 below-right - the classic weights, raster order. */
            if (x + 1 < w)             lum[idx + 1]     += err * (7.0f / 16);
            if (y + 1 < h && x > 0)    lum[idx + w - 1] += err * (3.0f / 16);
            if (y + 1 < h)             lum[idx + w]     += err * (5.0f / 16);
            if (y + 1 < h && x + 1 < w) lum[idx + w + 1] += err * (1.0f / 16);

            float t = (float) q / (float) steps;
            uint8_t *o = rgb + idx * 3;
            o[0] = (uint8_t) (BLACK[0] + t * (WHITE[0] - BLACK[0]) + 0.5f);
            o[1] = (uint8_t) (BLACK[1] + t * (WHITE[1] - BLACK[1]) + 0.5f);
            o[2] = (uint8_t) (BLACK[2] + t * (WHITE[2] - BLACK[2]) + 0.5f);
        }
    }
    free(lum);
}

/* A typical small consumer colour-e-paper ink set: black, white and four
 * saturated-but-not-vivid inks (red, yellow, blue, green). Illustrative in
 * the same sense as BLACK/WHITE above - this project owns no such panel -
 * chosen to be plausibly what a six-colour e-paper's own limited pigments
 * look like rather than a designer's sRGB primaries. */
static const int PALETTE[6][3] = {
    {0x2A, 0x28, 0x24},     /* black  (shared with BLACK) */
    {0xF6, 0xF2, 0xE9},     /* white  (shared with WHITE) */
    {0xB3, 0x3A, 0x3A},     /* red */
    {0xD9, 0xC2, 0x4E},     /* yellow */
    {0x3A, 0x5A, 0x8C},     /* blue */
    {0x4F, 0x7A, 0x4F},     /* green */
};
#define N_PALETTE ((int) (sizeof(PALETTE) / sizeof(PALETTE[0])))

static void dither_palette(uint8_t *rgb, int w, int h)
{
    float *buf = malloc(sizeof(float) * (size_t) w * (size_t) h * 3);
    if (!buf) return;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const uint8_t *p = rgb + ((size_t) y * w + x) * 3;
            float g = (float) grain(x, y);
            size_t idx = ((size_t) y * w + x) * 3;
            for (int c = 0; c < 3; c++) {
                float lifted = BLACK[c] + (WHITE[c] - BLACK[c]) * (p[c] / 255.0f);
                buf[idx + (size_t) c] = lifted + g;
            }
        }
    }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            size_t idx = ((size_t) y * w + x) * 3;
            float r = clampi((int) buf[idx + 0], 0, 255);
            float gg = clampi((int) buf[idx + 1], 0, 255);
            float b = clampi((int) buf[idx + 2], 0, 255);

            int best = 0;
            float best_d = 1e18f;
            for (int i = 0; i < N_PALETTE; i++) {
                float dr = r - PALETTE[i][0], dg = gg - PALETTE[i][1], db = b - PALETTE[i][2];
                float d = dr * dr + dg * dg + db * db;
                if (d < best_d) { best_d = d; best = i; }
            }
            float er = r - PALETTE[best][0], eg = gg - PALETTE[best][1], eb = b - PALETTE[best][2];
            uint8_t *o = rgb + idx;
            o[0] = (uint8_t) PALETTE[best][0];
            o[1] = (uint8_t) PALETTE[best][1];
            o[2] = (uint8_t) PALETTE[best][2];

            #define DIFFUSE(dx, dy, wgt) do {                               \
                int nx = x + (dx), ny = y + (dy);                          \
                if (nx >= 0 && nx < w && ny >= 0 && ny < h) {              \
                    size_t nidx = ((size_t) ny * w + nx) * 3;              \
                    buf[nidx + 0] += er * (wgt);                          \
                    buf[nidx + 1] += eg * (wgt);                          \
                    buf[nidx + 2] += eb * (wgt);                          \
                }                                                          \
            } while (0)
            DIFFUSE(1, 0, 7.0f / 16);
            DIFFUSE(-1, 1, 3.0f / 16);
            DIFFUSE(0, 1, 5.0f / 16);
            DIFFUSE(1, 1, 1.0f / 16);
            #undef DIFFUSE
        }
    }
    free(buf);
}

void dither_apply(uint8_t *rgb, int w, int h, const char *display)
{
    if (!display || !strcmp(display, "colour")) return;
    if (!strcmp(display, "grey"))        dither_levels(rgb, w, h, 16);   /* 4-bit */
    else if (!strcmp(display, "mono"))   dither_levels(rgb, w, h, 2);    /* 1-bit */
    else if (!strcmp(display, "palette")) dither_palette(rgb, w, h);
    /* An unrecognised name is left as the colour render it already is,
     * rather than guessed at - the same refusal-over-a-silent-guess stance
     * SPEC.md takes for a floor no representable colour can reach. */
}
