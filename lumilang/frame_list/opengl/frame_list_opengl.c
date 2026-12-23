/* @req CAP-15 The frame list drawn by OpenGL ES 3.0, one program, the list in draw order, FRAME_LIST_SAMPLES a pixel: into a
 * window at its own pixels (frame_list_window_*), or off screen (a pbuffer) for tests, steered by FRAME_LIST_OUT, _SCALE,
 * _ITEMS, _FILL and _PRINT. Hazard: EGL's context is current on the thread of the first frame only. */
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>   /* EXT_disjoint_timer_query's names */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "lumilang_frame_list.h"
#include "frame_list_shaders.h"   /* made from shaders/ by the build */

enum { TEXTURES = 8 + FRAME_WINDOW_LAYERS, ITEM_ATTRIBUTE = 0, TIMERS = 2 };

/* Samples a pixel of a window and of the off-screen target: 4, or 0 to build a host that draws without them. */
#ifndef FRAME_LIST_SAMPLES
#define FRAME_LIST_SAMPLES 4
#endif
enum { TEXTURE_FRAME, TEXTURE_PIECES, TEXTURE_GLYPHS, TEXTURE_HULLS, TEXTURE_RECORDS, TEXTURE_SLOTS, TEXTURE_CLIPS, TEXTURE_WORDS,
       TEXTURE_RESOLVED = TEXTURE_WORDS + FRAME_WINDOW_LAYERS };

enum { UNIFORM_PIECE_SIZE, UNIFORM_GLYPH_SIZE, UNIFORM_SCREEN, UNIFORM_SCALE, UNIFORM_SOLID, UNIFORM_FLIP, UNIFORMS };
static const char *const UNIFORM_NAMES[UNIFORMS] = { "piece_size", "glyph_size", "screen", "scale", "solid", "flip" };
enum { WORDS_UNIFORM_WORDS, WORDS_UNIFORM_BOX, WORDS_UNIFORM_WINDOW, WORDS_UNIFORMS };
static const char *const WORDS_UNIFORM_NAMES[WORDS_UNIFORMS] = { "words", "box", "window" };

typedef struct {
    bool tried, ready;
    EGLDisplay display;
    EGLContext context;
    EGLSurface surface;
    GLuint program, vertex_array, item_buffer, texture[TEXTURES];
    GLint uniforms[UNIFORMS];                /* the program's uniforms, found once it links (UNIFORM_NAMES) */
    int list_rows[3];                /* rows the records', slots' and clips' textures hold */
    GLuint sampled_frame, sampled_colour, plain_frame, plain_colour;
    int width, height;
    float scale;
    uint32_t glyph_stamp;   /* the atlas the texture holds */
    int under_width, under_height;   /* the CPU frame's texture, filled box by box */
    size_t under_bytes;              /* of the last frame */
    EGLConfig config;
    EGLSurface window;               /* a window host's, else none */
    int window_width, window_height, bar;
    int place[4];                    /* a placed window's frame box (left, top, right, bottom); right 0: under the bar */
    float place_scale;               /* a placed frame's pixels a document pixel, before it is laid over its box */
    bool resolves;                   /* the window has no four-sample config: drawn into sampled_frame, resolved, then laid on */
    GLuint resolved_frame;           /* a window's frame resolved into TEXTURE_RESOLVED, laid over the window's rows under the bar */
    bool aside_ready;                /* sampled_frame and resolved_frame were made at width x height */
    int told_aside;                  /* the way last said in the log: 1 aside, -1 straight, 0 not yet */
    GLuint words_program, words_array, words_buffer;
    GLint words_uniforms[WORDS_UNIFORMS];    /* the words program's uniforms (WORDS_UNIFORM_NAMES) */
    int words[FRAME_WINDOW_LAYERS][4];   /* each layer's left, top, width, height in window pixels; width 0: none */
    int words_size[FRAME_WINDOW_LAYERS][2];   /* each layer's texture's width and height, 0 before its first picture */
    GLuint timer[TIMERS];            /* a window's GPU timer queries, 0 where the driver has none */
    bool timing[TIMERS];             /* begun, its result not yet read */
    int timer_next, gpu_microseconds;
} drawing_t;

static drawing_t s_drawing;   /* the pbuffer host's, or the window's being drawn (struct frame_list_window) */

struct frame_list_window { drawing_t drawing; };

static double seconds_now(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double) now.tv_sec + (double) now.tv_nsec / 1e9;
}

static GLint uniform(const char *name) { return glGetUniformLocation(s_drawing.program, name); }

/* A shader of `type` attached to `program`; false, and why on stderr, when it does not compile. */
static bool compiled(GLuint program, GLenum type, const char *source)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    GLint good = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &good);
    if (!good) {
        char log[512] = "";
        glGetShaderInfoLog(shader, sizeof log, NULL, log);
        fprintf(stderr, "frame list: a shader did not compile: %s\n", log);
        return false;
    }
    glAttachShader(program, shader);
    return true;
}

/* The program and its vertex array, which reads nothing but in the items pass: a vertex finds its record by gl_VertexID. */
static bool program_made(void)
{
    static const char *const samplers[TEXTURE_WORDS] = { "under", "pieces", "glyphs", "hulls", "records", "slots", "clips" };
    s_drawing.program = glCreateProgram();
    if (!compiled(s_drawing.program, GL_VERTEX_SHADER, FRAME_LIST_VERTEX_SHADER) || !compiled(s_drawing.program, GL_FRAGMENT_SHADER, FRAME_LIST_FRAGMENT_SHADER)) return false;
    glBindAttribLocation(s_drawing.program, ITEM_ATTRIBUTE, "item");
    glLinkProgram(s_drawing.program);
    GLint linked = 0;
    glGetProgramiv(s_drawing.program, GL_LINK_STATUS, &linked);
    if (!linked) { fprintf(stderr, "frame list: the program did not link\n"); return false; }
    glUseProgram(s_drawing.program);
    for (int unit = 0; unit < TEXTURE_WORDS; unit++) glUniform1i(uniform(samplers[unit]), unit);
    glUniform1i(uniform("row"), FRAME_TEXTURE_ROW);
    for (int name = 0; name < UNIFORMS; name++) s_drawing.uniforms[name] = uniform(UNIFORM_NAMES[name]);
    glGenVertexArrays(1, &s_drawing.vertex_array);
    glBindVertexArray(s_drawing.vertex_array);
    glGenBuffers(1, &s_drawing.item_buffer);
    return true;
}

static bool target_made(GLuint *frame, GLuint *colour, GLsizei samples)
{
    glGenFramebuffers(1, frame);
    glGenRenderbuffers(1, colour);
    glBindFramebuffer(GL_FRAMEBUFFER, *frame);
    glBindRenderbuffer(GL_RENDERBUFFER, *colour);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, s_drawing.width, s_drawing.height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, *colour);   /* no depth or stencil: nothing tests them */
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

/* Where an off-screen frame is drawn (FRAME_LIST_SAMPLES a pixel) and where it is resolved. */
static bool targets_made(void)
{
    bool whole = target_made(&s_drawing.sampled_frame, &s_drawing.sampled_colour, FRAME_LIST_SAMPLES)
                 && target_made(&s_drawing.plain_frame, &s_drawing.plain_colour, 0);
    if (whole && glGetError() == GL_NO_ERROR) return true;
    fprintf(stderr, "frame list: no frame buffer of %dx%d with %d samples\n", s_drawing.width, s_drawing.height, FRAME_LIST_SAMPLES);
    return false;
}

/* The textures: the CPU's frame, its pieces copied aside, the glyph atlas, the hull table, a window's words and its resolved frame. */
static bool textures_made(void)
{
    glGenTextures(TEXTURES, s_drawing.texture);
    for (int unit = 0; unit < TEXTURES; unit++) {
        glActiveTexture(GL_TEXTURE0 + (GLenum) unit);
        glBindTexture(GL_TEXTURE_2D, s_drawing.texture[unit]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glActiveTexture(GL_TEXTURE0 + TEXTURE_GLYPHS);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, FRAME_GLYPH_ATLAS, FRAME_GLYPH_ATLAS, 0, GL_RED, GL_UNSIGNED_BYTE, NULL);
    glActiveTexture(GL_TEXTURE0 + TEXTURE_HULLS);   /* integers: read by texelFetch, never filtered */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    static const GLint empty[4] = { 0 };
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32I, 1, 1, 0, GL_RGBA_INTEGER, GL_INT, empty);   /* complete before the first hull */
    for (int unit = TEXTURE_RECORDS; unit <= TEXTURE_CLIPS; unit++) {   /* the list itself, read by texelFetch; a row each before the first frame */
        glActiveTexture(GL_TEXTURE0 + (GLenum) unit);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    memset(s_drawing.list_rows, 0, sizeof s_drawing.list_rows);
    s_drawing.under_width = s_drawing.under_height = 0;
    return glGetError() == GL_NO_ERROR;
}

/* EGL and a context of OpenGL ES 3.0: for a window (`window`, FRAME_LIST_SAMPLES in the window itself), else
 * with a small off-screen surface to make it current on. */
static bool context_made(EGLNativeWindowType window)
{
    const EGLint for_window[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
                                  EGL_SAMPLE_BUFFERS, FRAME_LIST_SAMPLES > 0, EGL_SAMPLES, FRAME_LIST_SAMPLES, EGL_NONE };
    const EGLint off_screen[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE };
    const EGLint version[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE }, small[] = { EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE };
    EGLint major, minor, found = 0;
    s_drawing.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (s_drawing.display == EGL_NO_DISPLAY || !eglInitialize(s_drawing.display, &major, &minor)) { fprintf(stderr, "frame list: no EGL display (0x%x)\n", eglGetError()); return false; }
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint plain_window[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
    bool chosen = eglChooseConfig(s_drawing.display, window ? for_window : off_screen, &s_drawing.config, 1, &found) && found;
    if (!chosen && window) {   /* a chip without a four-sample window: the frame is drawn into a buffer that has them */
        s_drawing.resolves = true;
        chosen = eglChooseConfig(s_drawing.display, plain_window, &s_drawing.config, 1, &found) && found;
    }
    if (!chosen) { fprintf(stderr, "frame list: no EGL config (0x%x)\n", eglGetError()); return false; }
    s_drawing.context = eglCreateContext(s_drawing.display, s_drawing.config, EGL_NO_CONTEXT, version);
    if (window) s_drawing.window = eglCreateWindowSurface(s_drawing.display, s_drawing.config, window, NULL);
    else s_drawing.surface = eglCreatePbufferSurface(s_drawing.display, s_drawing.config, small);
    EGLSurface current = window ? s_drawing.window : s_drawing.surface;
    if (s_drawing.context == EGL_NO_CONTEXT || current == EGL_NO_SURFACE || !eglMakeCurrent(s_drawing.display, current, current, s_drawing.context)) {
        fprintf(stderr, "frame list: no OpenGL ES 3.0 context (0x%x)\n", eglGetError());
        return false;
    }
    printf("@@GL %s | %s | %s | EGL %d.%d | picture %dx%d scale %.4f samples %d%s\n", glGetString(GL_VENDOR), glGetString(GL_RENDERER), glGetString(GL_VERSION), major, minor, s_drawing.width,
           s_drawing.height, (double) s_drawing.scale, FRAME_LIST_SAMPLES, window ? " | window" : "");
    return true;
}

static bool started(int width, int height)
{
    if (s_drawing.tried) return s_drawing.ready;
    s_drawing.tried = true;
    const char *scale = getenv("FRAME_LIST_SCALE");
    s_drawing.scale = scale ? (float) atof(scale) : 1.0f;
    s_drawing.width = (int) ((float) width * s_drawing.scale + 0.5f), s_drawing.height = (int) ((float) height * s_drawing.scale + 0.5f);
    s_drawing.ready = context_made(0) && program_made() && textures_made() && targets_made();
    return s_drawing.ready;
}

static void written(const char *what, uint32_t frame, const uint8_t *bytes, size_t count)
{
    const char *prefix = getenv("FRAME_LIST_OUT");
    if (!prefix) return;
    char path[512];
    snprintf(path, sizeof path, "%s-%s-%u.%s", prefix, what, frame, strcmp(what, "pieces") ? "rgba" : "raw");
    FILE *file = fopen(path, "wb");
    if (!file) return;
    fwrite(bytes, 1, count, file);
    fclose(file);
}

/* The quad in `slot`, NULL when it holds a triangle. */
static const frame_quad_t *quad_of(const frame_list_frame_t *frame, uint32_t slot)
{
    const uint32_t word = frame->slots[slot];
    return word & 1 ? (const frame_quad_t *) (frame->records + 4 * (size_t) (word >> 1)) : NULL;
}

/* -pieces-N.raw: a byte a document pixel, 255 where a picture piece lies (what the CPU drew), for list_compare.py. */
static void pieces_written(const frame_list_frame_t *frame)
{
    uint8_t *mask = calloc((size_t) frame->width, (size_t) frame->height);
    for (uint32_t slot = 0; mask && slot < frame->slot_count; slot++) {
        const frame_quad_t *quad = quad_of(frame, slot);
        if (!quad || quad->kind != FRAME_KIND_PICTURE) continue;
        const float *box = quad->box;
        const int left = (int) box[0] > 0 ? (int) box[0] : 0, right = (int) box[2] < frame->width ? (int) box[2] : frame->width;
        const int bottom = (int) box[3] < frame->height ? (int) box[3] : frame->height;
        for (int row = (int) box[1] > 0 ? (int) box[1] : 0; row < bottom && right > left; row++) memset(mask + (size_t) row * (size_t) frame->width + left, 255, (size_t) (right - left));
    }
    if (mask) written("pieces", frame->number, mask, (size_t) frame->width * (size_t) frame->height);
    free(mask);
}

/* The list in draw order, one call, six vertices a slot: every fill is plain triangles. Returns the draw calls. */
static uint32_t drawn_in_order(const frame_list_frame_t *frame)
{
    if (!frame->slot_count) return 0;
    glBindVertexArray(s_drawing.vertex_array);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei) (6 * frame->slot_count));
    return 1;
}

/* `count` texels of `texel_bytes` into `unit`, FRAME_TEXTURE_ROW a row: the full rows, then the last; the texture grows to `rows`. */
static void rows_uploaded(int unit, GLenum inner, GLenum format, GLenum type, const void *texels, uint32_t count, size_t texel_bytes, int *rows)
{
    const int needed = (int) ((count + FRAME_TEXTURE_ROW - 1) / FRAME_TEXTURE_ROW), full = (int) (count / FRAME_TEXTURE_ROW), last = (int) (count % FRAME_TEXTURE_ROW);
    glActiveTexture(GL_TEXTURE0 + (GLenum) unit);
    if (needed > *rows || !*rows) {
        *rows = needed > 1 ? needed : 1;
        glTexImage2D(GL_TEXTURE_2D, 0, inner, FRAME_TEXTURE_ROW, *rows, 0, format, type, NULL);
    }
    if (full) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, FRAME_TEXTURE_ROW, full, format, type, texels);
    if (last) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, full, last, 1, format, type, (const uint8_t *) texels + (size_t) full * FRAME_TEXTURE_ROW * texel_bytes);
}

/* The records, the slots and the clip table into their textures. */
static void list_uploaded(const frame_list_frame_t *frame)
{
    rows_uploaded(TEXTURE_RECORDS, GL_RGBA32UI, GL_RGBA_INTEGER, GL_UNSIGNED_INT, frame->records, frame->record_texels, 16, &s_drawing.list_rows[0]);
    rows_uploaded(TEXTURE_SLOTS, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, frame->slots, frame->slot_count, 4, &s_drawing.list_rows[1]);
    rows_uploaded(TEXTURE_CLIPS, GL_RGBA16I, GL_RGBA_INTEGER, GL_SHORT, frame->clips, frame->clip_count, 8, &s_drawing.list_rows[2]);
}

/* Bytes a frame sends of its list: records, slots and clips. */
static size_t list_bytes(const frame_list_frame_t *frame) { return 16 * (size_t) frame->record_texels + 4 * (size_t) frame->slot_count + 8 * (size_t) frame->clip_count; }

/* The CPU's frame into its texture, only in the boxes of this frame's pieces that read it, each grown by the texel that
 * linear filtering at a scale other than 1 reads past its edge. */
static void under_filled(const frame_list_frame_t *frame)
{
    s_drawing.under_bytes = 0;
    if (!frame->pixels) return;
    if (frame->width != s_drawing.under_width || frame->height != s_drawing.under_height) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, frame->width, frame->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        s_drawing.under_width = frame->width, s_drawing.under_height = frame->height;
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, frame->width);
    for (uint32_t slot = 0; slot < frame->slot_count; slot++) {
        const frame_quad_t *piece = quad_of(frame, slot);
        if (!piece || piece->kind != FRAME_KIND_PICTURE || piece->shape[0] > 0.5f) continue;   /* sealed: it reads its copy aside */
        const int left = piece->box[0] > 1 ? (int) piece->box[0] - 1 : 0, top = piece->box[1] > 1 ? (int) piece->box[1] - 1 : 0;
        const int right = (int) piece->box[2] + 1 < frame->width ? (int) piece->box[2] + 1 : frame->width;
        const int bottom = (int) piece->box[3] + 1 < frame->height ? (int) piece->box[3] + 1 : frame->height;
        if (right <= left || bottom <= top) continue;
        glPixelStorei(GL_UNPACK_SKIP_PIXELS, left);
        glPixelStorei(GL_UNPACK_SKIP_ROWS, top);
        glTexSubImage2D(GL_TEXTURE_2D, 0, left, top, right - left, bottom - top, GL_RGBA, GL_UNSIGNED_BYTE, frame->pixels);
        s_drawing.under_bytes += (size_t) (right - left) * (size_t) (bottom - top) * 4;
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
    glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
}

static void textures_filled(const frame_list_frame_t *frame)
{
    glActiveTexture(GL_TEXTURE0 + TEXTURE_FRAME);
    under_filled(frame);
    glActiveTexture(GL_TEXTURE0 + TEXTURE_PIECES);
    if (frame->piece_rows) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, frame->width, frame->piece_rows, 0, GL_RGBA, GL_UNSIGNED_BYTE, frame->pieces);
    glActiveTexture(GL_TEXTURE0 + TEXTURE_GLYPHS);
    if (frame->glyph_stamp != s_drawing.glyph_stamp) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, FRAME_GLYPH_ATLAS, frame->glyph_rows, GL_RED, GL_UNSIGNED_BYTE, frame->glyphs);
    s_drawing.glyph_stamp = frame->glyph_stamp;
    glActiveTexture(GL_TEXTURE0 + TEXTURE_HULLS);
    if (frame->hull_rows) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32I, FRAME_HULL_TEXELS, frame->hull_rows, 0, GL_RGBA_INTEGER, GL_INT, frame->hulls);
    glUniform2f(s_drawing.uniforms[UNIFORM_PIECE_SIZE], (float) frame->width, (float) (frame->piece_rows > 0 ? frame->piece_rows : 1));
    glUniform1f(s_drawing.uniforms[UNIFORM_GLYPH_SIZE], (float) FRAME_GLYPH_ATLAS);
}

/* A pass over the resolved frame for a count or a map: `mode` is the uniform that picks it. */
static void pass_read(const frame_list_frame_t *frame, const char *mode, uint8_t *out)
{
    glBindFramebuffer(GL_FRAMEBUFFER, s_drawing.plain_frame);
    glClear(GL_COLOR_BUFFER_BIT);
    glUniform1i(uniform(mode), 1);
    drawn_in_order(frame);
    glUniform1i(uniform(mode), 0);
    glReadPixels(0, 0, s_drawing.width, s_drawing.height, GL_RGBA, GL_UNSIGNED_BYTE, out);
}

/* How many pixels the list shades: each fragment adds one, up to 255 a pixel. */
static void fill_counted(const frame_list_frame_t *frame, uint8_t *out)
{
    uint64_t shaded = 0;
    glBlendFunc(GL_ONE, GL_ONE);
    pass_read(frame, "tally", out);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    for (size_t pixel = 0; pixel < (size_t) s_drawing.width * (size_t) s_drawing.height; pixel++) shaded += out[4 * pixel];
    printf("@@GLFILL %u shaded %llu screens %.2f\n", frame->number, (unsigned long long) shaded, (double) shaded / ((double) s_drawing.width * s_drawing.height));
}

/* Which item drew each pixel last: its number as a colour. */
static void items_mapped(const frame_list_frame_t *frame, uint8_t *out)
{
    /* each slot's number six times over, and its colour's alpha: a slot's vertices are gl_VertexID 6 x its index on */
    uint8_t *numbers = malloc((size_t) frame->slot_count * 24);
    for (uint32_t slot = 0; numbers && slot < frame->slot_count; slot++) {
        const uint32_t item = frame->slot_items[slot] + 1, word = frame->slots[slot];
        const uint8_t *record = (const uint8_t *) (frame->records + 4 * (size_t) (word >> 1));
        const uint8_t number[4] = { (uint8_t) item, (uint8_t) (item >> 8), (uint8_t) (item >> 16), record[word & 1 ? offsetof(frame_quad_t, colour) + 3 : offsetof(frame_triangle_t, colour) + 3] };
        for (int corner = 0; corner < 6; corner++) memcpy(numbers + 24 * (size_t) slot + 4 * corner, number, 4);
    }
    if (numbers) {
        glBindVertexArray(s_drawing.vertex_array);
        glBindBuffer(GL_ARRAY_BUFFER, s_drawing.item_buffer);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) frame->slot_count * 24, numbers, GL_STREAM_DRAW);
        glVertexAttribPointer(ITEM_ATTRIBUTE, 4, GL_UNSIGNED_BYTE, GL_TRUE, 4, NULL);
        glEnableVertexAttribArray(ITEM_ATTRIBUTE);   /* only for this pass: an enabled array must cover every vertex drawn */
        pass_read(frame, "items", out);   /* blended: the shader writes zero where an item draws nothing */
        glDisableVertexAttribArray(ITEM_ATTRIBUTE);
        written("items", frame->number, out, (size_t) s_drawing.width * (size_t) s_drawing.height * 4);
    }
    free(numbers);
}

static void counts_printed(uint32_t frame)
{
    const frame_list_counts_t *counts = frame_list_counts();
    printf("@@LIST frame %u triangles %u quads %u polygons %u (cpu %u) kernel %u (cpu %u) tasks %u (cpu %u) fills %u glyphs %u (dropped %u) pieces %u (sealed %u, px %llu) overflows %u cpu task types:", frame,
           counts->triangles, counts->quads, counts->items[0], counts->kept_on_cpu[0], counts->items[1], counts->kept_on_cpu[1], counts->items[2], counts->kept_on_cpu[2], counts->fills, counts->glyphs,
           counts->glyphs_dropped, counts->pieces, counts->pieces_sealed, (unsigned long long) counts->left_area, counts->overflows);
    for (int type = 0; type < 16; type++) if (counts->cpu_tasks[type]) printf(" %d:%u", type, counts->cpu_tasks[type]);
    printf("\n");
}

void frame_list_present(const frame_list_frame_t *frame)
{
    if (!started(frame->width, frame->height)) return;
    uint8_t *out = malloc((size_t) s_drawing.width * (size_t) s_drawing.height * 4);
    const double began = seconds_now();
    glViewport(0, 0, s_drawing.width, s_drawing.height);
    glBindFramebuffer(GL_FRAMEBUFFER, s_drawing.sampled_frame);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUniform2f(s_drawing.uniforms[UNIFORM_SCREEN], (float) frame->width, (float) frame->height);
    glUniform1f(s_drawing.uniforms[UNIFORM_SCALE], s_drawing.scale);
    glUniform1i(s_drawing.uniforms[UNIFORM_SOLID], frame->solid);
    glUniform1f(s_drawing.uniforms[UNIFORM_FLIP], 1.0f);   /* row 0 first in the read-back */
    list_uploaded(frame);
    textures_filled(frame);
    const double uploaded = seconds_now();
    const uint32_t calls = drawn_in_order(frame);
    glFinish();
    const double listed = seconds_now();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, s_drawing.sampled_frame);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_drawing.plain_frame);
    glBlitFramebuffer(0, 0, s_drawing.width, s_drawing.height, 0, 0, s_drawing.width, s_drawing.height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, s_drawing.plain_frame);
    glFinish();
    const double drawn = seconds_now();
    printf("@@GLFRAME %u slots %u texels %u calls %u bytes %zu under_bytes %zu upload_ms %.3f draw_ms %.3f resolve_ms %.3f error 0x%x\n", frame->number, frame->slot_count, frame->record_texels, calls,
           list_bytes(frame), s_drawing.under_bytes, (uploaded - began) * 1e3, (listed - uploaded) * 1e3, (drawn - listed) * 1e3, glGetError());
    if (getenv("FRAME_LIST_PRINT")) counts_printed(frame->number);
    if (out && getenv("FRAME_LIST_OUT")) {   /* a timing run reads nothing back */
        glReadPixels(0, 0, s_drawing.width, s_drawing.height, GL_RGBA, GL_UNSIGNED_BYTE, out);
        written("gl", frame->number, out, (size_t) s_drawing.width * (size_t) s_drawing.height * 4);
        pieces_written(frame);
    }
    if (out && getenv("FRAME_LIST_FILL")) fill_counted(frame, out);
    if (out && getenv("FRAME_LIST_ITEMS")) items_mapped(frame, out);
    free(out);
}

/* ---- a window: the Android app's wallpaper and screen saver ---- */

static const char WORDS_VERTEX[] = "#version 300 es\n"
    "in vec2 corner; uniform vec4 box; uniform vec2 window; out vec2 at;\n"
    "void main() { at = corner; vec2 place = box.xy + corner * box.zw; gl_Position = vec4(place.x / window.x * 2.0 - 1.0, 1.0 - place.y / window.y * 2.0, 0.0, 1.0); }\n";
static const char WORDS_FRAGMENT[] = "#version 300 es\n"
    "precision mediump float; in vec2 at; uniform sampler2D words; out vec4 result;\n"
    "void main() { result = texture(words, at); }\n";

/* The words' own small program: one textured box, premultiplied, over the frame. */
static bool words_made(void)
{
    static const float corners[8] = { 0, 0, 1, 0, 0, 1, 1, 1 };
    s_drawing.words_program = glCreateProgram();
    if (!compiled(s_drawing.words_program, GL_VERTEX_SHADER, WORDS_VERTEX) || !compiled(s_drawing.words_program, GL_FRAGMENT_SHADER, WORDS_FRAGMENT)) return false;
    glBindAttribLocation(s_drawing.words_program, 0, "corner");
    glLinkProgram(s_drawing.words_program);
    GLint linked = 0;
    glGetProgramiv(s_drawing.words_program, GL_LINK_STATUS, &linked);
    if (!linked) return false;
    glUseProgram(s_drawing.words_program);
    for (int name = 0; name < WORDS_UNIFORMS; name++) s_drawing.words_uniforms[name] = glGetUniformLocation(s_drawing.words_program, WORDS_UNIFORM_NAMES[name]);
    glUniform1i(s_drawing.words_uniforms[WORDS_UNIFORM_WORDS], TEXTURE_WORDS);
    glGenVertexArrays(1, &s_drawing.words_array);
    glBindVertexArray(s_drawing.words_array);
    glGenBuffers(1, &s_drawing.words_buffer);
    glBindBuffer(GL_ARRAY_BUFFER, s_drawing.words_buffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof corners, corners, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, NULL);
    glEnableVertexAttribArray(0);
    glBindVertexArray(s_drawing.vertex_array);
    glUseProgram(s_drawing.program);
    return glGetError() == GL_NO_ERROR;
}

/* The window's size, which Android may change. */
static void window_measured(void)
{
    eglQuerySurface(s_drawing.display, s_drawing.window, EGL_WIDTH, &s_drawing.window_width);
    eglQuerySurface(s_drawing.display, s_drawing.window, EGL_HEIGHT, &s_drawing.window_height);
}

/* Where a window's frame of `width` x `height` is drawn off the window (FRAME_LIST_SAMPLES) and resolved into
 * a texture; made again when the size changes, and given back at 0 x 0. */
static bool window_targets_fit(int width, int height)
{
    if (s_drawing.sampled_frame && width == s_drawing.width && height == s_drawing.height) return s_drawing.aside_ready;
    if (s_drawing.sampled_frame) {
        const GLuint frames[2] = { s_drawing.sampled_frame, s_drawing.resolved_frame };
        glDeleteFramebuffers(2, frames);
        glDeleteRenderbuffers(1, &s_drawing.sampled_colour);
    }
    s_drawing.width = width, s_drawing.height = height;
    if (!width) {   /* let go: the frame is drawn straight */
        if (s_drawing.sampled_frame) {
            glActiveTexture(GL_TEXTURE0 + TEXTURE_RESOLVED);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        }
        s_drawing.sampled_frame = s_drawing.resolved_frame = 0;
        return false;
    }
    bool made = target_made(&s_drawing.sampled_frame, &s_drawing.sampled_colour, FRAME_LIST_SAMPLES);
    glActiveTexture(GL_TEXTURE0 + TEXTURE_RESOLVED);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(1, &s_drawing.resolved_frame);
    glBindFramebuffer(GL_FRAMEBUFFER, s_drawing.resolved_frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_drawing.texture[TEXTURE_RESOLVED], 0);
    made = made && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (!made) fprintf(stderr, "frame list: no frame buffer of %dx%d for the window\n", width, height);
    s_drawing.aside_ready = made;
    return made;
}

/* EXT_disjoint_timer_query's queries, where the driver offers it; a window without them says -1 for GPU time. */
static void timers_made(void)
{
    s_drawing.gpu_microseconds = -1;
    const char *extensions = (const char *) glGetString(GL_EXTENSIONS);
    if (!extensions || !strstr(extensions, "GL_EXT_disjoint_timer_query") || !eglGetProcAddress("glGetQueryObjectui64vEXT")) {
        printf("@@GL no GPU timer: the driver has no EXT_disjoint_timer_query\n");
        return;
    }
    glGenQueries(TIMERS, s_drawing.timer);
}

/* The newest finished query's time, never waiting for one; a disjoint run (the chip's clock changed) is dropped. */
static void timers_read(void)
{
    static PFNGLGETQUERYOBJECTUI64VEXTPROC result_of;
    if (!result_of) result_of = (PFNGLGETQUERYOBJECTUI64VEXTPROC) eglGetProcAddress("glGetQueryObjectui64vEXT");
    GLint disjoint = 0;
    glGetIntegerv(GL_GPU_DISJOINT_EXT, &disjoint);
    for (int timer = 0; timer < TIMERS; timer++) {
        GLuint available = 0;
        if (!s_drawing.timing[timer]) continue;
        glGetQueryObjectuiv(s_drawing.timer[timer], GL_QUERY_RESULT_AVAILABLE, &available);
        if (!available) continue;
        GLuint64 nanoseconds = 0;
        result_of(s_drawing.timer[timer], GL_QUERY_RESULT, &nanoseconds);
        s_drawing.timing[timer] = false;
        if (!disjoint) s_drawing.gpu_microseconds = (int) (nanoseconds / 1000);
    }
}

/* `window`'s state is the one drawn with until left(). */
static void entered(frame_list_window_t *window) { s_drawing = window->drawing; }
static void left(frame_list_window_t *window) { window->drawing = s_drawing, s_drawing = (drawing_t) { 0 }; }

static void released(void)
{
    if (!s_drawing.display) return;
    eglMakeCurrent(s_drawing.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (s_drawing.window) eglDestroySurface(s_drawing.display, s_drawing.window);
    if (s_drawing.context) eglDestroyContext(s_drawing.display, s_drawing.context);   /* its program and textures go with it */
    s_drawing = (drawing_t) { 0 };
}

void frame_list_window_detach(frame_list_window_t *window)
{
    if (!window) return;
    entered(window);
    released();
    free(window);
}

frame_list_window_t *frame_list_window_attach(void *native, int bar)
{
    frame_list_window_t *window = calloc(1, sizeof *window);
    if (!window) return NULL;
    s_drawing = (drawing_t) { .scale = 1.0f, .bar = bar };   /* the list is laid out at the window's own pixels */
    if (!context_made((EGLNativeWindowType) native) || !program_made() || !textures_made() || !words_made()) {
        released();   /* nothing of the window stays held: Canvas can lock it */
        free(window);
        return NULL;
    }
    eglSwapInterval(s_drawing.display, 1);
    timers_made();
    s_drawing.tried = s_drawing.ready = true;
    left(window);
    return window;
}

void frame_list_window_words(frame_list_window_t *window, int layer, const uint8_t *pixels, int width, int height, int left_at, int top)
{
    if (layer < 0 || layer >= FRAME_WINDOW_LAYERS) return;
    entered(window);
    int *words = s_drawing.words[layer];
    words[2] = 0;
    if (pixels && width > 0 && height > 0 && eglMakeCurrent(s_drawing.display, s_drawing.window, s_drawing.window, s_drawing.context)) {
        glActiveTexture(GL_TEXTURE0 + TEXTURE_WORDS + layer);
        int *size = s_drawing.words_size[layer];
        if (size[0] == width && size[1] == height) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        else glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        size[0] = width, size[1] = height;
        words[0] = left_at, words[1] = top, words[2] = width, words[3] = height;
    }
    left(window);
}

/* The list into the window's pixels `box` (left, top, right, bottom; it may reach past the window, which cuts it), the
 * document's top row at the top, so the faces turn; or with `box` NULL aside, into sampled_frame at its size
 * (window_targets_fit()), row 0 first as a texture reads it. */
static void window_frame_drawn(const frame_list_frame_t *frame, const int *box)
{
    const bool aside = !box;
    const int width = aside ? s_drawing.width : box[2] - box[0];
    if (aside) glViewport(0, 0, s_drawing.width, s_drawing.height);
    else glViewport(box[0], s_drawing.window_height - box[3], width, box[3] - box[1]);
    glUseProgram(s_drawing.program);
    glBindVertexArray(s_drawing.vertex_array);
    glUniform2f(s_drawing.uniforms[UNIFORM_SCREEN], (float) frame->width, (float) frame->height);
    glUniform1f(s_drawing.uniforms[UNIFORM_SCALE], (float) width / (float) frame->width);
    glUniform1i(s_drawing.uniforms[UNIFORM_SOLID], frame->solid);
    glUniform1f(s_drawing.uniforms[UNIFORM_FLIP], aside ? 1.0f : -1.0f);
    list_uploaded(frame);
    textures_filled(frame);
    drawn_in_order(frame);
}

/* A texture's picture over window pixels `left`, `top`, `width` x `height`, through the words' program. */
static void box_drawn(int unit, int left, int top, int width, int height)
{
    if (width <= 0 || height <= 0) return;
    glViewport(0, 0, s_drawing.window_width, s_drawing.window_height);
    glUseProgram(s_drawing.words_program);
    glBindVertexArray(s_drawing.words_array);
    glUniform1i(s_drawing.words_uniforms[WORDS_UNIFORM_WORDS], unit);
    glUniform4f(s_drawing.words_uniforms[WORDS_UNIFORM_BOX], (float) left, (float) top, (float) width, (float) height);
    glUniform2f(s_drawing.words_uniforms[WORDS_UNIFORM_WINDOW], (float) s_drawing.window_width, (float) s_drawing.window_height);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

/* The resolved frame over the placed box, which covers the window: what overflows is cut (Screen.cover()). */
static void placed_drawn(void)
{
    const int *box = s_drawing.place;
    box_drawn(TEXTURE_RESOLVED, box[0], box[1], box[2] - box[0], box[3] - box[1]);
}

/* A frame off the window's own pixels (a 1x or 2x panel, a placed one) or on a window without four samples: drawn aside,
 * resolved and laid over the rows under the bar or over its place, scaled with linear filtering. */
static bool frame_laid_on(const frame_list_frame_t *frame)
{
    const float scale = s_drawing.place[2] ? s_drawing.place_scale : 1.0f;
    const int width = (int) ((float) frame->width * scale + 0.5f), height = (int) ((float) frame->height * scale + 0.5f);
    if (width < 1 || height < 1 || !window_targets_fit(width, height)) return false;
    glBindFramebuffer(GL_FRAMEBUFFER, s_drawing.sampled_frame);
    glViewport(0, 0, width, height);
    glClear(GL_COLOR_BUFFER_BIT);
    window_frame_drawn(frame, NULL);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, s_drawing.sampled_frame);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_drawing.resolved_frame);
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    static const GLenum resolved[1] = { GL_COLOR_ATTACHMENT0 };
    glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 1, resolved);   /* a tile-based chip then never writes the samples out */
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    if (s_drawing.place[2]) placed_drawn();
    else box_drawn(TEXTURE_RESOLVED, 0, s_drawing.bar, s_drawing.window_width, s_drawing.window_height - s_drawing.bar);
    return true;
}

/* Whether `frame` is drawn at the window's own pixels, and then `box`, the window pixels it covers: the rows under the bar,
 * or its place when the frame's pixels at the placed scale are the place's (within one, the two being rounded apart). Then
 * the list is drawn straight into the window's own samples: no buffer aside, no resolve, no second pass over the window. */
static bool frame_box_own(const frame_list_frame_t *frame, int box[4])
{
    if (s_drawing.resolves) return false;
    if (!s_drawing.place[2]) {
        box[0] = 0, box[1] = s_drawing.bar, box[2] = s_drawing.window_width, box[3] = s_drawing.window_height;
        return frame->width == box[2] && frame->height == box[3] - box[1];
    }
    const int across = (int) ((float) frame->width * s_drawing.place_scale + 0.5f) - (s_drawing.place[2] - s_drawing.place[0]);
    const int down = (int) ((float) frame->height * s_drawing.place_scale + 0.5f) - (s_drawing.place[3] - s_drawing.place[1]);
    memcpy(box, s_drawing.place, sizeof s_drawing.place);
    return across >= -1 && across <= 1 && down >= -1 && down <= 1;
}

/* `frame` (NULL: none) on the window: straight onto its pixels, or aside and laid on; black where none could be. */
static void frame_put_on(const frame_list_frame_t *frame)
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, s_drawing.window_width, s_drawing.window_height);
    glClearColor(0, 0, 0, 1);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    int box[4];
    const bool aside = frame && !frame_box_own(frame, box);
    if (frame && s_drawing.told_aside != (aside ? 1 : -1)) {   /* once a change: which way costs what is asked on a phone */
        s_drawing.told_aside = aside ? 1 : -1;
        printf("frame list: a %dx%d frame is drawn %s\n", frame->width, frame->height, aside ? "aside, resolved and laid on the window" : "straight into the window");
    }
    if (aside && frame_laid_on(frame)) return;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    if (frame && !aside) {
        window_targets_fit(0, 0);   /* the samples and the resolved picture of an earlier scale are given back */
        window_frame_drawn(frame, box);
    }
}

#ifdef FRAME_LIST_LOSE_FILE
/* A test build's (FRAME_LIST_LOSE_FILE): when the file appears, the next frame's context is destroyed, as a
 * driver loses one; a number in the file loses that many frames in a row, the file counting down and then removed. */
static void context_lost_by_test(void)
{
    FILE *file = fopen(FRAME_LIST_LOSE_FILE, "r");
    if (!file) return;
    int losses = 1;
    if (fscanf(file, "%d", &losses) != 1 || losses < 1) losses = 1;
    fclose(file);
    file = losses > 1 ? fopen(FRAME_LIST_LOSE_FILE, "w") : NULL;
    if (file) {
        fprintf(file, "%d\n", losses - 1);
        fclose(file);
    } else if (unlink(FRAME_LIST_LOSE_FILE) != 0) {
        return;
    }
    eglMakeCurrent(s_drawing.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(s_drawing.display, s_drawing.context);
    s_drawing.context = EGL_NO_CONTEXT;
    fprintf(stderr, "frame list: the context was destroyed (%s)\n", FRAME_LIST_LOSE_FILE);
}
#endif

/* The window's frame and words; false when nothing could be drawn. */
static bool window_drawn(const frame_list_frame_t *frame)
{
#ifdef FRAME_LIST_LOSE_FILE
    context_lost_by_test();
#endif
    if (!s_drawing.window || !eglMakeCurrent(s_drawing.display, s_drawing.window, s_drawing.window, s_drawing.context)) return false;
    window_measured();
    const GLuint timer = s_drawing.timer[s_drawing.timer_next];
    if (timer) timers_read();
    const bool timed = timer && !s_drawing.timing[s_drawing.timer_next];   /* a query still running is not begun again */
    if (timed) glBeginQuery(GL_TIME_ELAPSED_EXT, timer);
    frame_put_on(frame && frame->slot_count ? frame : NULL);
    for (int layer = 0; layer < FRAME_WINDOW_LAYERS; layer++) {
        const int *words = s_drawing.words[layer];
        if (words[2]) box_drawn(TEXTURE_WORDS + layer, words[0], words[1], words[2], words[3]);
    }
    if (timed) {
        glEndQuery(GL_TIME_ELAPSED_EXT);
        s_drawing.timing[s_drawing.timer_next] = true;
        s_drawing.timer_next = (s_drawing.timer_next + 1) % TIMERS;
    }
    return eglSwapBuffers(s_drawing.display, s_drawing.window) == EGL_TRUE;
}

bool frame_list_window_show(frame_list_window_t *window, const frame_list_frame_t *frame)
{
    entered(window);
    const bool shown = window_drawn(frame);
    left(window);
    return shown;
}

int frame_list_window_gpu_microseconds(const frame_list_window_t *window) { return window->drawing.gpu_microseconds; }

void frame_list_window_place(frame_list_window_t *window, const int place[4], float scale)
{
    for (int side = 0; side < 4; side++) window->drawing.place[side] = place && place[2] > place[0] && place[3] > place[1] ? place[side] : 0;
    window->drawing.place_scale = scale > 0 ? scale : 1.0f;
}
