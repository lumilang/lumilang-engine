/*
 * luminode — a lumilang document as a flat array of 12-byte typed nodes over the
 * text it was parsed from, with every key and every closed-vocabulary value
 * already resolved to an integer.
 *
 * @req FMT-2
 * @req CAP-3
 *
 * WHAT THIS IS, AND WHAT IT IS NOT YET
 *
 * Nothing in this tree calls it. `panel/main/lumilang.c` is untouched and its
 * ~320 call sites are a separate change. This lands on its own because the
 * part that can be tested — "it parses what cJSON parses" — can be reviewed
 * without touching that file at all.
 *
 * THE SHAPE, IN ONE PARAGRAPH
 *
 *     JSON text --jsmn--> tokens --generated mapping--> luminode array
 *        |                (transient, freed)                |
 *        +----------- retained: text + luminode array ----------+
 *
 * jsmn tokenises and allocates nothing: a token is {type, start, end, size}
 * over the original text. The token array is scratch and is freed before
 * `luminode_parse()` returns. What is retained is the text and the node array,
 * and every string in the document is a span into the former rather than a
 * copy — which is the whole reason this is smaller than a DOM.
 *
 * WHY THE KEYS AND VALUES ARE INTEGERS
 *
 * `panel/main/generated/` is written by `tools/lumilanggen.py` from
 * `lumilang/lumilang.schema.json`:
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
 * `LUMIN_NUMBER`; nothing in the renderer reads one, and the only code that
 * turns it into a double is the identity test. So no float support is pulled
 * into the firmware by this file.
 *
 * NO STRING COPIES
 *
 * A string is `{off, len}` into the text. Where the text contains a JSON
 * escape the node is flagged `LUMINODE_F_ESCAPED` and the raw span is NOT the
 * value — `luminode_str_copy()` decodes into a caller's buffer, and it and
 * `luminode_key_copy()` are the only functions here that write a byte of string
 * anywhere.
 *
 * A MEMBER NAME WITH AN ESCAPE IN IT IS ALWAYS "UNKNOWN"
 *
 * Keys are matched on the document's raw bytes, so `"tex\u0074"` does not
 * resolve to `text` — it resolves to `LUMIK_UNKNOWN`, and its span is kept.
 * That is safe rather than merely tolerable: matching on raw bytes can miss a
 * key, and it can never resolve one to the WRONG id, which is the failure
 * that would matter. The node is flagged `LUMINODE_F_KEY_ESC`, and
 * `luminode_key_copy()` decodes the name so section 10 can print what the author
 * actually wrote. No document in this tree has an escaped key; the escape
 * cases in `panel/test/test_luminode.c` are the only place the path runs.
 *
 * LIMITS, all checked at parse and reported rather than assumed:
 *
 *   - text is at most LUMINODE_MAX_TEXT bytes, so an offset is 16 bits
 *   - a document is at most LUMINODE_MAX_NODES values, so a handle is 16 bits
 *   - nesting is at most LUMINODE_MAX_DEPTH, which bounds the recursion
 *
 * THE TOKEN ARRAY IS NOT ON THE STACK. 304 tokens for a 2,756-byte document
 * at 16 bytes each is 4,864 bytes, and issue #76 is an open stack-overflow
 * bug on this firmware. It is heap, and it is freed before this returns.
 */
#ifndef LUMINODE_H
#define LUMINODE_H

#include <stddef.h>
#include <stdint.h>
#include "generated/lumilang_ids.h"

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
} luminode_type_t;

#define LUMINODE_F_ESCAPED  0x01u   /* the value span contains a JSON escape */
#define LUMINODE_F_KEY_ESC  0x02u   /* the MEMBER NAME contains a JSON escape */

#define LUMINODE_MAX_TEXT   65535u
#define LUMINODE_MAX_NODES  65534u
#define LUMINODE_MAX_DEPTH  32

/* 12 bytes. `key` and `vocab` are one byte each, which the generated header
 * asserts is enough for the schema as it stands. */
typedef struct {
    uint16_t kid;      /* first child, 0 = none */
    uint16_t sib;      /* next sibling, 0 = none */
    union {
        struct { uint16_t off, len; } span;
        int32_t num;
    } v;
    uint8_t key;       /* LUMIK_* when this value is an object member */
    uint8_t type;      /* luminode_type_t */
    uint8_t vocab;     /* LUMIVV_* when the value is in a closed vocabulary */
    uint8_t flags;     /* LUMINODE_F_* */
} luminode_t;

/* An object member whose name the schema does not know. Kept so section 10's
 * `ignored_props` can NAME it; a well-formed document produces none. */
typedef struct {
    uint16_t node;     /* the member's value node */
    uint16_t off, len; /* the member's NAME, as a span into the text */
} luminode_unknown_t;

typedef struct luminode_doc luminode_doc_t;

struct luminode_doc {
    const char      *text;
    uint16_t         text_len;
    uint16_t         n;          /* nodes used, including the index-0 sentinel */
    uint16_t         n_unknown;
    uint16_t         _pad;
    luminode_t         *node;
    luminode_unknown_t *unknown;
};

typedef uint16_t luminode_t_handle;

typedef enum {
    LUMINODE_OK = 0,
    LUMINODE_E_SYNTAX,      /* jsmn refused it */
    LUMINODE_E_TOO_BIG,     /* over a documented limit */
    LUMINODE_E_TOO_DEEP,
    LUMINODE_E_NOMEM,
} luminode_err_t;

/* Parse `text`, which must remain alive and unchanged for the life of the
 * document and is NOT owned, modified or freed here. Returns NULL on failure
 * and sets *err. The caller frees the result with luminode_free(). */
luminode_doc_t *luminode_parse(const char *text, size_t len, luminode_err_t *err);
void         luminode_free(luminode_doc_t *d);

const char  *luminode_strerror(luminode_err_t e);

/* The root value. 0 for an empty document. */
static inline uint16_t luminode_root(const luminode_doc_t *d) { return d->n > 1 ? 1u : 0u; }

static inline const luminode_t *luminode_at(const luminode_doc_t *d, uint16_t h)
{ return &d->node[h]; }
static inline int luminode_type(const luminode_doc_t *d, uint16_t h)
{ return d->node[h].type; }
static inline uint16_t luminode_first(const luminode_doc_t *d, uint16_t h)
{ return d->node[h].kid; }
static inline uint16_t luminode_next(const luminode_doc_t *d, uint16_t h)
{ return d->node[h].sib; }
static inline int luminode_key(const luminode_doc_t *d, uint16_t h)
{ return d->node[h].key; }
static inline int luminode_vocab(const luminode_doc_t *d, uint16_t h)
{ return d->node[h].vocab; }

/* The raw span. For a string this is the text between the quotes, undecoded:
 * check LUMINODE_F_ESCAPED, or use luminode_str_copy(), before treating it as the
 * value. Returns NULL for a node that has no span. */
const char *luminode_span(const luminode_doc_t *d, uint16_t h, unsigned *len);

/* Find a member of an object by key id. 0 if absent. This is the operation
 * the representation exists for: an integer compare per member, no strcmp. */
uint16_t luminode_get(const luminode_doc_t *d, uint16_t obj, int key);

/* Number of children of an object or array. */
unsigned luminode_len(const luminode_doc_t *d, uint16_t h);

/* Decode a string node into `buf`, resolving JSON escapes, and NUL-terminate.
 * Returns the number of bytes written excluding the NUL, or -1 if it does not
 * fit or the node is not a string. The ONLY function here that copies. */
int luminode_str_copy(const luminode_doc_t *d, uint16_t h, char *buf, size_t cap);

/* The name of a member, as the DOCUMENT spelled it. For a known key that is
 * the schema's spelling; for LUMIK_UNKNOWN it is the span the document used,
 * which is what section 10 has to print. */
const char *luminode_key_span(const luminode_doc_t *d, uint16_t h, unsigned *len);

/* The member's name, DECODED, into a caller's buffer. Same contract as
 * luminode_str_copy(). Needed only when LUMINODE_F_KEY_ESC is set; without it the
 * span is already the name. */
int luminode_key_copy(const luminode_doc_t *d, uint16_t h, char *buf, size_t cap);

#endif /* LUMINODE_H */
