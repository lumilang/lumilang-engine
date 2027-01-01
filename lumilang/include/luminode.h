/*
 * luminode — a lumilang document as a flat array of 4-byte typed nodes over an
 * owned compact string pool, with every key and every closed-vocabulary value
 * already resolved to an integer.
 *
 * @req FMT-2
 * @req CAP-3
 * @req SEC-7
 * @req CAP-6
 *
 * THE SHAPE, IN ONE PARAGRAPH
 *
 *     JSON text --LwJSON stream--> events --generated mapping--> luminode array
 *
 * luminode.c checks what LwJSON does not (SEC-7) and builds the nodes in one
 * pass, in pieces as they arrive (CAP-6). The tree owns a deduplicated pool
 * of strings, unknown names and non-integer literals, so the caller may
 * release the input immediately.
 *
 * WHY THE KEYS AND VALUES ARE INTEGERS
 *
 * `panel/main/generated/` is written by `tools/lumilanggen.py` from
 * `lumilang-tools/packages/lumilangcheck/lumilang.schema.json`:
 *
 *   - **gperf** turns a key span into an id. It emits
 *     `memcmp(str + 1, s + 1, len - 1)`, which is span-safe as it stands — no
 *     NUL, no copy. A key the schema does not name is `LUMIK_UNKNOWN`, and the
 *     node keeps its span, which is exactly the `ignored_props` report
 *     SPEC.md section 10 promises.
 *   - the same table answers the value question: `"fill"`, `"col"`, `"accent"`
 *     and the other 70 closed words become `LUMIVV_*` at parse, and a word the
 *     schema does not admit under that key stays free text.
 *   - the two value syntaxes that are NOT words — a dimension and a hex
 *     colour — are a generated TABLE plus a fixed walker, in
 *     `generated/lumilang_value.c`. Together these resolve lumilang's untagged
 *     unions, `"w": 100 | "50%" | "fill" | "14mm"`, WITHOUT the document
 *     format changing, which is what FMT-2 requires and a tagged-union format
 *     cannot do.
 *
 * GENERATED DATA, NOT GENERATED CODE
 *
 * Everything above follows the gperf model: a table derived from the schema,
 * plus a small lookup that is the same for any schema. Nothing generates a
 * program. An earlier version compiled the schema's regexes into a DFA and
 * came to 114,065 bytes of committed C — 597 states, 4,158 case arms — which
 * is code-driven and so lands in `.text`, for a parse stage measured at 2.08%
 * of a build, and it spent most of that keeping `#aabbcc` separable from
 * `fill` at every state for a hex syntax no shipped document uses.
 *
 * The property that matters is not the size, though: it is that adding a unit
 * to `$defs/length` adds it to the firmware with no code written, and that
 * forgetting to re-run the generator turns a document using it red in the
 * identity test rather than silently reading it as free text.
 *
 * NO FLOATS ON THE READ PATH
 *
 * A number that is an integer in `int32_t` range is decoded at parse into
 * `v.num` and its type is `LUMIN_INT`. Anything else keeps its span and is
 * `LUMIN_NUMBER`; a reader that needs its value decodes the span itself, so no
 * float support is pulled into the firmware by this file.
 *
 * COMPACT STRING POOL
 *
 * A string is an offset into the owned pool, one C string per distinct span.
 * A word, a length in mm or %, and a `#rrggbb` colour are held in the node.
 * Escaped input is flagged and its raw span is not decoded.
 * Copy accessors decode strings and escaped unknown keys into caller output.
 *
 * A MEMBER NAME WITH AN ESCAPE IN IT IS ALWAYS UNKNOWN
 *
 * Keys are matched on raw input bytes, so an escaped spelling resolves as unknown
 * and retains its span for reporting.
 * That is safe rather than merely tolerable: matching on raw bytes can miss a
 * key, and it can never resolve one to the WRONG id, which is the failure
 * that would matter. The node is flagged `LUMINODE_F_KEY_ESC`; section 10 names
 * it by its raw span; a merge's name compare decodes it (`luminode_decode()`), as the tests do (`luminode_key_copy()`). No
 * document in this tree has an escaped key.
 *
 * LIMITS, all checked at parse and reported rather than assumed:
 *
 *   - the pool is at most LUMINODE_MAX_POOL bytes, so an offset is 16 bits; the
 *     text has no limit, because it is never held
 *   - a document is at most LUMINODE_MAX_NODES nodes, so a handle is 16 bits
 *   - nesting is at most LUMINODE_MAX_DEPTH, the parser's fixed stack
 *   - a number literal is at most LUMINODE_MAX_NUMBER characters
 *
 * Nothing is held per token; the parser and dedup table go at finish.
 */
#ifndef LUMINODE_H
#define LUMINODE_H

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include "lumilang_ids.h"   /* lumilang/engine/generated: the format's key and value ids */

typedef enum {
    LUMIN_NONE = 0,   /* the index-0 sentinel; never a real value */
    LUMIN_NULL,
    LUMIN_FALSE,
    LUMIN_TRUE,
    LUMIN_INT,        /* v.num is the value */
    LUMIN_NUMBER,     /* v.span is the literal; not an integer, or out of range */
    LUMIN_STRING,     /* v.span is the contents, between the quotes */
    LUMIN_ARRAY,
    LUMIN_OBJECT,
    LUMIN_PROGRAM,    /* a document's value string, "{...}": its decoded text in the pool (FMT-29), read by luminode_program() */
} luminode_type_t;

#define LUMINODE_TYPE_MASK  0x0fu
#define LUMINODE_F_ESCAPED  0x10u   /* on an LUMIN_STRING; on an LUMIN_PROGRAM its text is the raw span, too long to decode */
#define LUMINODE_F_PACKED   0x10u   /* on an LUMIN_ARRAY: [x, y] pairs held one a node after it */
#define LUMINODE_F_KEY_ESC  0x20u
#define LUMINODE_F_LAST     0x40u   /* the last of its siblings (and a top-level value): luminode_next() is 0 */
#define LUMINODE_F_WIDE     0x80u   /* a value past 16 bits: the next node's payload is its high half */
#define LUMINODE_STRING_WORD 12u   /* the string kinds last, so luminode_type() keeps one compare; 10 and 11 are free */
#define LUMINODE_STRING_MM   13u
#define LUMINODE_STRING_PCT  14u
#define LUMINODE_STRING_HEX  15u
_Static_assert(LUMILANG_N_SYNTAXES == 4 && LUMIVV_PX + 3 == LUMIVV_HEX,
               "compact luminode string subtypes track generated syntax ids");

#define LUMINODE_MAX_POOL   65535u
#define LUMINODE_MAX_NODES  65534u
#define LUMINODE_MAX_DEPTH  32
#define LUMINODE_MAX_NUMBER 128u   /* LwJSON buffers a number whole */

/* Four bytes, two-byte aligned, nodes in preorder (index 0 the sentinel, the root 1), by `meta & LUMINODE_TYPE_MASK`:
 *
 *   LUMIN_NULL/FALSE/TRUE    payload 0
 *   LUMIN_INT                payload = int16; LUMINODE_F_WIDE: the low half, the next node's payload the high
 *   LUMIN_NUMBER, LUMIN_STRING  payload = pool offset of the raw span; LUMINODE_F_ESCAPED if a string has a `\`
 *   LUMIN_PROGRAM            payload = pool offset of its decoded text, the compile's key; LUMINODE_F_ESCAPED: raw, 256 B+
 *   LUMINODE_STRING_WORD     payload = LUMIVV_* id
 *   LUMINODE_STRING_MM       payload = thousandths of a mm, rounded, wide past 65535
 *   LUMINODE_STRING_PCT      payload = hundredths, 1..10000
 *   LUMINODE_STRING_HEX      payload = 0xRRGGBB, wide past 0xFFFF
 *   LUMIN_ARRAY/LUMIN_OBJECT    payload = subtree size: the first child is the next node, the next sibling of any
 *                         node is `size` nodes on (1 for a leaf, 2 for a wide one), LUMINODE_F_LAST marks the last;
 *                         a packed array's pairs follow it, one a node, x in `km` and y in the payload
 *
 * `key` the member's LUMIK_* id, LUMIK_NONE for an array element, LUMIK_UNKNOWN with a `unknown[]` entry (sorted
 * by node) naming it; LUMINODE_F_KEY_ESC when the member name has a `\`. A value is classified under its member's key,
 * an element under its array's. 16-bit fields: no unaligned access. */
typedef struct {
    uint16_t km;       /* key, then type plus LUMINODE_F_* in the high byte */
    uint16_t pl;       /* payload: int16, pool offset, LUMIVV_*, or subtree size */
} luminode_t;
_Static_assert(sizeof(luminode_t) == 4, "luminode_t must stay compact");
/* For the accessors -Os outlines though a call costs more than their loads. @req UI-163 */
#define LUMINODE_INLINE static inline __attribute__((always_inline))
static inline unsigned luminode_mt(const luminode_t *n) { return n->km >> 8; }
static inline unsigned luminode_ky(const luminode_t *n) { return n->km & 0xFFu; }
static inline void luminode_set_mt(luminode_t *n, unsigned m) { n->km = (uint16_t) ((n->km & 0xFFu) | m << 8); }
static inline void luminode_set_ky(luminode_t *n, unsigned k) { n->km = (uint16_t) ((n->km & 0xFF00u) | k); }


/* Set by the renderer: whether a `points` array of [x, y] pairs, each 0-100 with at most two decimals, is kept as
 * one node plus two pairs per data node, in hundredths, instead of three nodes a pair. The array then reads as
 * empty to luminode_first(); luminode_packed_pair() and luminode_write() are how it is read. */
extern bool luminode_pack_points;

/* An object member whose name the schema does not know. Kept so section 10's
 * `ignored_props` can NAME it; most documents hold some, a property the panel does not read. */
typedef struct {
    uint16_t node;     /* the member's value node */
    uint16_t off, len; /* the member's NAME, as a span into the pool */
} luminode_unknown_t;

typedef struct luminode_doc luminode_doc_t;

/* Nodes and pool live in fixed chunks that are never moved or copied, so a
 * streamed document is never held twice. A pool string never crosses a chunk:
 * a pointer into the pool is a NUL-terminated C string. */
#ifndef LUMINODE_NODE_SHIFT
#define LUMINODE_NODE_SHIFT 5                        /* 32 nodes, 128 B: measured against 64 and 128, it has the lowest parse peak */
#endif
#ifndef LUMINODE_POOL_SHIFT
#define LUMINODE_POOL_SHIFT 8                        /* 256 pool bytes */
#endif
#define LUMINODE_NODE_CHUNK (1u << LUMINODE_NODE_SHIFT)
#define LUMINODE_POOL_CHUNK (1u << LUMINODE_POOL_SHIFT)

#define LUMINODE_SEEN_TRANSITION 1u   /* a `transition-property` member stands somewhere in the document */
#define LUMINODE_SEEN_COLOR_VALUE 2u  /* a value stands under a key that takes `#rrggbb`: a class's paint may follow the state */
struct luminode_doc {
    luminode_t        **node;       /* handle h: node[h >> SHIFT][h & (CHUNK-1)] */
    char           **pool;       /* offset o: pool[o >> SHIFT] + (o & (CHUNK-1)); bit 0 marks an allocation's first chunk */
    luminode_unknown_t *unknown;
    uint16_t         text_len;   /* pool bytes, padding included */
    uint16_t         n;          /* nodes used, including the index-0 sentinel */
    uint16_t         n_unknown;
    uint16_t         node_chunks, pool_chunks;
    uint16_t         keys_seen;  /* LUMINODE_SEEN_*: members the renderer asks about before it walks, noted as the parser links them */
    uint32_t         serial;     /* one per parse and per luminode_drop(): a cache keyed on it knows its handles hold */
};

/* What one state may hold, as text or as its parsed tree: the renderer refuses more whole. @req SEC-22 */
#ifndef LUMILANG_STATE_MAX_BYTES
#define LUMILANG_STATE_MAX_BYTES 32768u
#endif
static inline size_t luminode_tree_bytes(const luminode_doc_t *document)
{
    return document ? (size_t) document->node_chunks * LUMINODE_NODE_CHUNK * sizeof(luminode_t)
                          + (size_t) document->pool_chunks * LUMINODE_POOL_CHUNK
                    : 0;
}

typedef uint16_t luminode_t_handle;

typedef enum {
    LUMINODE_OK = 0,
    LUMINODE_E_SYNTAX,      /* not JSON, or text SEC-7 refuses */
    LUMINODE_E_TOO_BIG,     /* over a documented limit */
    LUMINODE_E_TOO_DEEP,
    LUMINODE_E_NOMEM,
    LUMINODE_E_DUPLICATE,   /* a member name twice in one object: readers would disagree on which one counts (SEC-7) */
    LUMINODE_E_OLD_FORM,    /* a document's old read form, a value string now (FMT-29) */
} luminode_err_t;

/* Documents refused for a repeated member name since boot, each also a parse refusal its caller logs. @req SEC-7 */
extern unsigned luminode_duplicates_refused;

/* A document read in pieces, as they arrive - an MQTT message, a writer's
 * buffer - with no copy of the text held, so its length is not limited. Its
 * tree is bounded by the format (LUMINODE_MAX_NODES, LUMINODE_MAX_POOL) and by
 * memory: a chunk luminode_mem() has no room for is refused (LUMINODE_E_NOMEM), and
 * a refusal frees everything built. @req CAP-6 */
typedef struct luminode_stream luminode_stream_t;

/* What stays free for WiFi, TLS and LVGL: mbedtls_ssl_setup()'s internal
 * DRAM, measured at 23,384 B (DEV-14; research/mbedtls-psram-flag-and-dynbuf.md),
 * the dip the manifest watch's handshake takes every minute. plug.h's
 * PLUG_HEAP_RESERVE is the same figure (plug_doc.c holds them equal). PSRAM
 * keeps the same figure free for TLS records and images. */
#define LUMINODE_HEAP_RESERVE 23384u
/* Internal RAM free now; a test may point it elsewhere. */
extern size_t (*luminode_heap_free)(void);
/* Bytes freed toward `need` when a check comes up short, asked once before it
 * refuses; NULL frees nothing. The renderer points it at its icon store. */
extern size_t (*luminode_heap_reclaim)(size_t need);
/* A document's memory - its tree and what the renderer builds from it - as
 * realloc(p, n): in PSRAM where the board has it, LUMINODE_HEAP_RESERVE kept
 * free there, and never internal RAM; else internal RAM, where `checked`
 * keeps LUMINODE_HEAP_RESERVE free and unchecked is plain realloc. Short of the
 * reserve, luminode_heap_reclaim is asked once. NULL, `p` untouched: no room.
 * Freed with free(). @req CAP-6 */
void *luminode_mem(void *p, size_t n, bool checked);
/* luminode_mem(NULL, k * n, checked), zeroed; NULL on overflow too. */
void *luminode_mem_zero(size_t k, size_t n, bool checked);
/* Bytes free where luminode_mem() allocates. */
size_t luminode_mem_free(void);

luminode_stream_t *luminode_stream_new(void);   /* NULL: no memory */
/* False once the document is refused; later pieces are ignored. */
bool            luminode_stream_feed(luminode_stream_t *s, const char *p, size_t n);
/* The text broke off: the document is refused for `why`, unless it already was for another reason. */
void            luminode_stream_fail(luminode_stream_t *s, luminode_err_t why);
/* The document, or NULL with *err set. Frees the stream either way. */
luminode_doc_t    *luminode_stream_finish(luminode_stream_t *s, luminode_err_t *err);
/* The stream reads a document, not state: a string holding a brace is a value program (FMT-29). */
void            luminode_stream_document(luminode_stream_t *s);
/* Where a refusal was found: 1-based line and byte column, and byte offset;
 * the end of the input for one that ran out. All 0 when accepted. */
typedef struct { unsigned line, col; size_t offset; } luminode_pos_t;
luminode_doc_t    *luminode_stream_finish_at(luminode_stream_t *s, luminode_err_t *err, luminode_pos_t *at);
/* Member `member` of `doc` (its name and value) into the object `stream` has open at the top, as a parse of its written
 * text adds it, with no text: between a "{" and its "}" fed as text. `renamed` is the name it takes instead, as written
 * between quotes; NULL keeps its own. False once the document is refused. @req CAP-6 */
bool            luminode_stream_member(luminode_stream_t *stream, const luminode_doc_t *doc, uint16_t member, const char *renamed);

/* The object members whose value node `h` has bit h of `drop` set (byte h / 8; never the root, never an array item),
 * removed with their subtrees and the nodes after them moved down in place: call it before anything keeps a handle.
 * How many nodes went. */
unsigned luminode_drop(luminode_doc_t *d, const uint8_t *drop);

/* Two parses that built the same document. */
bool luminode_same(const luminode_doc_t *a, const luminode_doc_t *b);
/* Value `first_root` of `first` and `second_root` of `second` the same JSON: types, member names, order and text alike. */
bool luminode_same_value(const luminode_doc_t *first, uint16_t first_root, const luminode_doc_t *second, uint16_t second_root);
/* `moved` gets each root member of `now` whose value differs from `was`'s or that only one holds; false (some said) on a reorder or a non-object root. */
bool luminode_members_moved(const luminode_doc_t *was, const luminode_doc_t *now,
                         void (*moved)(void *context, const char *name, unsigned length), void *context);

/* Parse caller-owned `text` into a self-contained document. The input is read
 * only during this call and is never modified, retained or freed here. Returns
 * NULL on failure and sets *err. The caller frees the result with luminode_free(). */
luminode_doc_t *luminode_parse(const char *text, size_t len, luminode_err_t *err);
/* luminode_parse_at() of a document (luminode_stream_document()). @req FMT-29 */
luminode_doc_t *luminode_parse_document_at(const char *text, size_t len, luminode_err_t *err, luminode_pos_t *at);
luminode_doc_t *luminode_parse_at(const char *text, size_t len, luminode_err_t *err, luminode_pos_t *at);
void         luminode_free(luminode_doc_t *d);

/* The document as compact JSON, through a small buffer to `sink` a piece at
 * a time; false when the sink refused one. Strings keep their escapes. */
typedef bool (*luminode_sink_fn)(void *ctx, const char *p, size_t n);
bool luminode_write(const luminode_doc_t *d, luminode_sink_fn sink, void *ctx);

/* `base` with `over`'s top-level members over it, as a new document: a key
 * in both takes `over`'s value where `base` had it, a new one is appended,
 * and a `null` removes the key unless `keep_nulls` (merging two patches).
 * NULL for either is `{}`. The tree is the one a parse of the merged text
 * builds, made from the members with no text (luminode_stream_member()).
 * Refused (NULL, `err`) when either is not an object, or as that parse
 * would be. @req CAP-6 */
luminode_doc_t *luminode_merge(const luminode_doc_t *base, const luminode_doc_t *over, bool keep_nulls,
                         luminode_err_t *err);

/* `document`'s top-level members as `name.member`, as a new document: how a named state source is read (SPEC.md "Named
 * sources"). Refused (NULL, `error`) when it is not an object, when a name with its prefix is 64 bytes or more, or as a
 * parse would be. @req PLG-151 */
luminode_doc_t *luminode_prefixed(const luminode_doc_t *document, const char *name, luminode_err_t *error);

const char  *luminode_strerror(luminode_err_t e);

/* The root value. 0 for an empty document. */
static inline uint16_t luminode_root(const luminode_doc_t *d) { return d->n > 1 ? 1u : 0u; }

LUMINODE_INLINE luminode_t *luminode_nd(const luminode_doc_t *d, uint16_t h)
{ return &d->node[h >> LUMINODE_NODE_SHIFT][h & (LUMINODE_NODE_CHUNK - 1u)]; }
static inline const char *luminode_pool_at(const luminode_doc_t *d, uint16_t off)
{ return (const char *) ((uintptr_t) d->pool[off >> LUMINODE_POOL_SHIFT] & ~(uintptr_t) 1)
         + (off & (LUMINODE_POOL_CHUNK - 1u)); }
static inline const luminode_t *luminode_at(const luminode_doc_t *d, uint16_t h)
{ return luminode_nd(d, h); }
LUMINODE_INLINE unsigned luminode_meta(const luminode_doc_t *d, uint16_t h) { return luminode_mt(luminode_at(d, h)); }
static inline int luminode_type(const luminode_doc_t *d, uint16_t h)
{ unsigned type = luminode_meta(d, h) & LUMINODE_TYPE_MASK;
  return type >= LUMINODE_STRING_WORD ? LUMIN_STRING : (int) type; }
static inline bool luminode_packed(const luminode_doc_t *d, uint16_t h)
{ return (luminode_meta(d, h) & (LUMINODE_TYPE_MASK | LUMINODE_F_PACKED)) == (LUMIN_ARRAY | LUMINODE_F_PACKED); }
static inline bool luminode_container(unsigned meta) { unsigned t = meta & LUMINODE_TYPE_MASK; return t == LUMIN_ARRAY || t == LUMIN_OBJECT; }
/* A packed array's pair count: the nodes after it, one a pair. */
static inline unsigned luminode_packed_len(const luminode_doc_t *d, uint16_t h) { return luminode_at(d, h)->pl - 1u; }
/* The node after `h` in preorder, past a packed array's pairs and a wide value's high half, which are not nodes. */
static inline uint16_t luminode_step(const luminode_doc_t *d, uint16_t h)
{ return (uint16_t) (h + (luminode_packed(d, h) ? luminode_at(d, h)->pl : luminode_meta(d, h) & LUMINODE_F_WIDE ? 2u : 1u)); }
/* The handle just past `handle`'s subtree: a container's payload is its size. */
static inline uint16_t luminode_end(const luminode_doc_t *doc, uint16_t handle)
{
    return luminode_container(luminode_meta(doc, handle)) ? (uint16_t) (handle + luminode_at(doc, handle)->pl) : luminode_step(doc, handle);
}
/* Pair `k` of a packed array, in hundredths. */
static inline void luminode_packed_pair(const luminode_doc_t *d, uint16_t h, unsigned k, uint16_t *x, uint16_t *y)
{
    const luminode_t *n = luminode_at(d, (uint16_t) (h + 1u + k));
    *x = n->km;
    *y = n->pl;
}
/* The first child of a container, 0 for none or for a packed array; the next sibling, 0 after the last. Out of line:
 * they run at every step of every walk, and inlined they were a third of the change in lumilang.c's size. */
uint16_t luminode_first(const luminode_doc_t *d, uint16_t h);
uint16_t luminode_next(const luminode_doc_t *d, uint16_t h);
static inline int luminode_key(const luminode_doc_t *d, uint16_t h)
{ return (int) luminode_ky(luminode_at(d, h)); }
static inline int luminode_vocab(const luminode_doc_t *d, uint16_t h)
{ unsigned type = luminode_meta(d, h) & LUMINODE_TYPE_MASK;
  if (type == LUMINODE_STRING_WORD) return (int) luminode_at(d, h)->pl;
  if (type == LUMINODE_STRING_MM) return LUMIVV_MM;
  if (type == LUMINODE_STRING_PCT) return LUMIVV_PCT;
  if (type == LUMINODE_STRING_HEX) return LUMIVV_HEX;
  return LUMIVV_FREE; }
/* A length, percentage or colour held in the node rather than the pool:
 * luminode_int() is thousandths of a millimetre, hundredths of a percent, or 0xRRGGBB. */
static inline bool luminode_is_value(const luminode_doc_t *d, uint16_t h)
{ unsigned type = luminode_meta(d, h) & LUMINODE_TYPE_MASK;
  return type == LUMINODE_STRING_MM || type == LUMINODE_STRING_PCT || type == LUMINODE_STRING_HEX; }
static inline unsigned luminode_flags(const luminode_doc_t *d, uint16_t h)
{ unsigned m = luminode_meta(d, h);
  return m & ((m & LUMINODE_TYPE_MASK) == LUMIN_STRING ? LUMINODE_F_ESCAPED | LUMINODE_F_KEY_ESC : LUMINODE_F_KEY_ESC); }
/* A value program's text, NUL-terminated; NULL for any other node, so no string reader draws the braces. Out of line: inlined,
 * each unit that reads documents kept a copy. */
const char *luminode_program(const luminode_doc_t *doc, uint16_t handle);
/* An LUMIN_INT, or a value luminode_is_value() says is held in the node. */
int32_t luminode_int(const luminode_doc_t *d, uint16_t h);

/* The raw span. NULL for a value held in the node (luminode_is_value()). For a
 * string this is the input between the quotes, undecoded, stored once in the
 * document-owned pool:
 * check LUMINODE_F_ESCAPED, or use luminode_str_copy(), before treating it as the
 * value. Returns NULL for a node that has no span. */
const char *luminode_span(const luminode_doc_t *d, uint16_t h, unsigned *len);

/* Find a member of an object by key id. 0 if absent. This is the operation
 * the representation exists for: an integer compare per member, no strcmp. */
uint16_t luminode_get(const luminode_doc_t *d, uint16_t obj, int key);
/* luminode_get(), also setting in `keys` (LUMINODE_KEY_WORDS words, one bit a key) the bit of every key `obj` states. */
#define LUMINODE_KEY_WORDS 8u   /* a member's key is 8 bits */
uint16_t luminode_get_keys(const luminode_doc_t *d, uint16_t obj, int key, uint32_t *keys);
static inline bool luminode_keys_hold(const uint32_t *keys, int key)
{ return (unsigned) key < LUMINODE_KEY_WORDS * 32u && (keys[(unsigned) key >> 5] >> ((unsigned) key & 31u) & 1u); }
/* Member `name` (`len` bytes) of object `obj`, 0 if absent: by `key` when it is the format's word spelled exactly
 * (a word's members carry its id), else LUMIK_UNKNOWN and the members the document names compared as text. */
uint16_t luminode_get_named(const luminode_doc_t *d, uint16_t obj, int key, const char *name, unsigned len);
/* The first entry of the sorted `unknown[]` table at or after node `node`. */
const luminode_unknown_t *luminode_unknown_from(const luminode_doc_t *doc, uint16_t node);

/* Number of children of an object or array; 0 for a packed one, which has none to walk. */
unsigned luminode_len(const luminode_doc_t *d, uint16_t h);

/* Decode a string node into `buf`, resolving JSON escapes, and NUL-terminate.
 * Returns the number of bytes written excluding the NUL, or -1 if it does not
 * fit or the node is not a string. The ONLY function here that copies. */
int luminode_str_copy(const luminode_doc_t *d, uint16_t h, char *buf, size_t cap);

/* A number span `W`, `W.F` or `W.FF` at most 100, in hundredths; else -1: a `points` or `at` coordinate, a percent. */
int luminode_decimal_hundredths(const char *p, unsigned len);

/* The name of a member, as the DOCUMENT spelled it. For a known key that is
 * the schema's spelling; for LUMIK_UNKNOWN it is the span the document used,
 * which is what section 10 has to print. */
const char *luminode_key_span(const luminode_doc_t *d, uint16_t h, unsigned *len);
#define LUMINODE_NAMES_MIN 16u   /* a root with fewer members is walked: its index would cost more than it saves */
/* Member `pre` then `name` of object `obj`, the first a walk would find, 0 when none: a root of 16 or more members
 * through a name hash built at its first lookup and kept for the last such root read until luminode_names_release(), so a state read costs the
 * name, not the state's size (UI-84). Not thread-safe: the LVGL task's reads only. */
uint16_t luminode_find_name(const luminode_doc_t *d, uint16_t obj, const char *pre, unsigned plen, const char *name, unsigned len);
/* The name index given back; the next lookup of a big root builds it again. */
void luminode_names_release(void);

/* The pool offset of an LUMIK_UNKNOWN member's name, the span luminode_key_span() returns; false for any other. */
bool luminode_key_off(const luminode_doc_t *d, uint16_t h, uint16_t *off);

/* The `length` bytes of `span`, a string or member name as the input spells it, decoded into `buffer` of `room` bytes with
 * the NUL; its length, or -1 when it does not fit or an escape is invalid. */
int luminode_decode(const char *span, unsigned length, char *buffer, size_t room);

/* The member's name, DECODED, into a caller's buffer. Same contract as
 * luminode_str_copy(). Needed only when LUMINODE_F_KEY_ESC is set; without it the
 * span is already the name. */
int luminode_key_copy(const luminode_doc_t *d, uint16_t h, char *buf, size_t cap);

#endif /* LUMINODE_H */
