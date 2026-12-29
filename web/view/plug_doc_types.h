/* @req CAP-6 @req WEB-140
 * The document part of the plugin runtime's header (plug.h in the panel firmware), which the browser build's view layer
 * (plug_doc.c, plug_view.c) is written against: parsed documents as two opaque handles, their reader, writer and merge,
 * and the parser the core registers. Taken verbatim from plug.h lines 346-367 and 372-480 of lumilang-firmware f34e4dc (unchanged since 4543ee46);
 * the firmware's plug.h includes this file in place of its own copy once it takes the engine's (the move's second step),
 * so one text states them. Every declaration is repeatable: a second identical typedef, extern or define is legal C11. */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* view()'s answer when its document is unchanged and plug_view_on_glass()
 * says the renderer still holds it: the core patches the state instead. */
extern const char plug_view_keep[];
/* view()'s answer while the app has nothing to show yet: the panel's boot screen stays up. UI-210 */
extern const char plug_view_boot[];

/* What stays free of internal RAM for WiFi, TLS and LVGL whatever a document
 * or message asks for: mbedtls_ssl_setup()'s internal DRAM, measured at
 * 23,384 B (DEV-14; HW-18), the dip the
 * manifest watch's handshake takes every minute. luminode.h's
 * LUMINODE_HEAP_RESERVE is the same figure. @req CAP-6 */
#define PLUG_HEAP_RESERVE 23384u

/* A document read as it arrives, piece by piece, with no copy of its text
 * (CAP-6), so of any length: an MQTT message, a writer's buffer. The core
 * parses, within its node and pool budgets; the plugin
 * sees two opaque handles. A reader refuses as early as the bytes allow
 * (plug_doc_read() false); plug_doc_read_end() always frees the reader and
 * returns the document, or NULL with `err` saying why - "too_large",
 * "too_deep", "parse", "no_memory" - and at which 1-based line and byte
 * column (0 when not a place in the text). Safe on any one task at a time.
 * @req CAP-6 */
typedef struct plug_doc plug_doc_t;
typedef struct plug_doc_reader plug_doc_reader_t;
typedef bool (*plug_sink_fn)(void *ctx, const char *p, size_t n);
typedef struct { const char *why; unsigned line, col; } plug_doc_err_t;
plug_doc_reader_t *plug_doc_read_begin(void);
/* plug_doc_read_begin() for a view, a document a renderer shows: its inline values are read (FMT-29), and it may come
 * as a bundle of one deflated entry, inflated as it is read (FMT-34). State, a patch or a theme takes
 * plug_doc_read_begin(), so a value from state is never read as one. */
plug_doc_reader_t *plug_view_read_begin(void);
bool               plug_doc_read(plug_doc_reader_t *r, const char *p, size_t n);
plug_doc_t        *plug_doc_read_end(plug_doc_reader_t *r, plug_doc_err_t *err);
void               plug_doc_free(plug_doc_t *doc);
/* The document's top-level "id" member into `buf`; false when it has none. */
bool               plug_doc_name(const plug_doc_t *doc, char *buf, size_t n);
/* How many bytes of text it was read from. */
size_t             plug_doc_bytes(const plug_doc_t *doc);

/* A document a producer writes a piece at a time - printf's format through a
 * small stack buffer, straight into a reader - so its text never exists
 * whole. A comma just before a `]` or `}` is dropped, so a producer may end
 * every element with one. A piece longer than the stack buffer is formatted
 * through the heap for that one call. False once the document is refused;
 * plug_doc_write_end() says why. @req CAP-6 */
typedef struct plug_doc_writer plug_doc_writer_t;
plug_doc_writer_t *plug_doc_write_begin(void);
/* plug_doc_write_begin() for a view: its braces are expressions (plug_view_read_begin()); state, a patch or a theme takes the other. */
plug_doc_writer_t *plug_view_write_begin(void);
bool               plug_doc_writef(plug_doc_writer_t *w, const char *fmt, ...)
                   __attribute__((format(printf, 2, 3)));
bool               plug_doc_write(plug_doc_writer_t *w, const char *s);
/* Text from outside (a device's name, a store's title), between quotes the producer writes: it stays text. In a view the
 * rest of that string must hold no brace, since this text's braces are written as letters (FMT-29). @req SEC-30 */
bool               plug_doc_write_text(plug_doc_writer_t *writer, const char *text);
plug_doc_t        *plug_doc_write_end(plug_doc_writer_t *w, plug_doc_err_t *err);
/* view()'s ending for a written document: plug_view_parsed(), or NULL (and a
 * log line saying where it broke) when it was refused. */
const char        *plug_view_written(plug_doc_writer_t *w);
/* The same for a document read from somewhere else, fed through plug_doc_sink() with the reader as ctx. */
const char        *plug_view_read(plug_doc_reader_t *r);
bool               plug_doc_sink(void *reader, const char *p, size_t n);

/* `base` with `over`'s top-level members over it, as a new document: a key
 * in both takes `over`'s value, a new one is appended, a `null` removes the
 * key unless `keep_nulls` (two patches merged into one). NULL for either is
 * `{}`. Built within the same budgets and reserve as a read, freeing all it
 * took when refused; neither input is changed. @req CAP-6 */
plug_doc_t        *plug_doc_merge(const plug_doc_t *base, const plug_doc_t *over, bool keep_nulls,
                                  plug_doc_err_t *err);
/* `doc`'s top-level members as `name.member`, as a new document within the same budgets: a named state source's values.
 * NULL, saying why, when `doc` is no object or a name grows to 64 bytes; `doc` is not changed. @req PLG-151 */
plug_doc_t        *plug_doc_prefixed(const plug_doc_t *doc, const char *name, plug_doc_err_t *error);
/* Whether a render takes `doc` as its state: a larger parsed tree is refused whole. True for NULL. @req SEC-22 */
bool               plug_doc_state_fits(const plug_doc_t *doc);

/* plug_refresh() and plug_patch() with a parsed state: the core takes
 * `state` (NULL: none) and frees it, read or not. The render hook sees
 * `plug_state_doc` as its state_json and takes the document with
 * plug_state_take(). @req CAP-6 */
void plug_refresh_doc(plug_doc_t *state);
void plug_patch_doc(plug_doc_t *state);
extern const char plug_state_doc[];
plug_doc_t *plug_state_take(void);
/* The state being rendered, still the core's; NULL when none or taken. */
const plug_doc_t *plug_state_peek(void);
/* A document as compact JSON, through `sink` a piece at a time. */
bool plug_doc_json(const plug_doc_t *doc, plug_sink_fn sink, void *ctx);

/* view()'s answer for a parsed document: the core takes `doc` and frees it,
 * rendered or refused. */
extern const char plug_view_doc[];
const char *plug_view_parsed(plug_doc_t *doc);
/* The core's side: the document plug_view_parsed() was handed, now the
 * caller's; NULL if none. */
/* The tree plug_view_parsed() handed over, still there (NULL when none waits): plug_view_take() takes it. @req SEC-22 */
const plug_doc_t *plug_view_waiting(void);
plug_doc_t *plug_view_take(void);

/* What the core parses with, registered once at boot like plug_set_render(). */
typedef struct {
    plug_doc_reader_t *(*begin)(bool document);
    bool               (*feed)(plug_doc_reader_t *r, const char *p, size_t n);
    plug_doc_t        *(*end)(plug_doc_reader_t *r, plug_doc_err_t *err);
    void               (*free_doc)(plug_doc_t *doc);
    bool               (*name)(const plug_doc_t *doc, char *buf, size_t n);
    size_t             (*bytes)(const plug_doc_t *doc);
    plug_doc_t        *(*merge)(const plug_doc_t *base, const plug_doc_t *over, bool keep_nulls,
                                plug_doc_err_t *err);
    bool               (*json)(const plug_doc_t *doc, plug_sink_fn sink, void *ctx);
    bool               (*admit)(const plug_doc_t *msg);                  /* NULL: everything is applied */
    unsigned           (*stamp_emit)(const char *from, char *origin);    /* NULL: nothing is stamped */
    plug_doc_t        *(*prefixed)(const plug_doc_t *doc, const char *name, plug_doc_err_t *error);
    bool               (*state_fits)(const plug_doc_t *doc);
    size_t             (*escape)(char *output, size_t room, const char *text);   /* lumilang_json_escape() */
} plug_doc_ops_t;
/* PRO-7, the stamp rule for a document's `shared` keys. Whether a received state or patch is to be applied (false: it
 * names a shared key older than this panel holds; drop it); and the counter and origin an emit reporting `from`
 * carries, 0 when `from` is no shared key. */
bool     plug_doc_admit(const plug_doc_t *msg);
unsigned plug_stamp_emit(const char *from, char *origin);
void plug_set_doc_ops(const plug_doc_ops_t *ops);
