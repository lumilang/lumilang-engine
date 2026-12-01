/*
 * luminode_merge - a document written back as JSON, two merged, and one's names
 * prefixed, for a state and a patch that arrive as trees. Only luminode.h's public API; linked where
 * plug_doc.c is, so the renderer alone carries none of it. A merge replays
 * members into the parser's builder: no JSON is written or tokenised.
 *
 * @req CAP-6
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "luminode.h"

/* JSON out through a small buffer to a sink, never whole. */
typedef struct {
    luminode_sink_fn sink;
    void *ctx;
    int ok;
    unsigned n;
    char buf[64];
} out_t;

static void out_flush(out_t *o)
{
    if (o->ok && o->n && !o->sink(o->ctx, o->buf, o->n)) o->ok = 0;
    o->n = 0;
}

static void out_put(out_t *o, const char *p, size_t n)
{
    if (n > sizeof o->buf - o->n) {
        out_flush(o);
        if (n > sizeof o->buf) {
            if (o->ok && !o->sink(o->ctx, p, n)) o->ok = 0;
            return;
        }
    }
    memcpy(o->buf + o->n, p, n);
    o->n += (unsigned) n;
}

static void out_str(out_t *o, const char *s) { out_put(o, s, strlen(s)); }

static void out_quoted(out_t *o, const char *p, unsigned n)
{
    out_put(o, "\"", 1);
    out_put(o, p, n);   /* a string's or a name's span as read: its escapes are still in it */
    out_put(o, "\"", 1);
}

static void write_value(out_t *o, const luminode_doc_t *d, uint16_t h);

static void write_member(out_t *o, const luminode_doc_t *d, uint16_t h)
{
    unsigned len = 0;
    const char *k = luminode_key_span(d, h, &len);
    out_quoted(o, k ? k : "", k ? len : 0u);
    out_put(o, ":", 1);
    write_value(o, d, h);
}

static void write_string(out_t *o, const luminode_doc_t *d, uint16_t h)
{
    char held[24];
    unsigned len = 0;
    const char *s = luminode_span(d, h, &len);
    if (luminode_is_value(d, h)) {
        int n = luminode_str_copy(d, h, held, sizeof held);
        s = held;
        len = n < 0 ? 0u : (unsigned) n;
    }
    out_quoted(o, s ? s : "", s ? len : 0u);
}

/* A value program as the JSON string it was read from: its decoded text escaped again, or its raw span as read. */
static void write_program(out_t *out, const luminode_doc_t *doc, uint16_t handle)
{
    const char *text = luminode_program(doc, handle);
    if (luminode_meta(doc, handle) & LUMINODE_F_ESCAPED) { out_quoted(out, text, (unsigned) strlen(text)); return; }
    out_put(out, "\"", 1);
    for (const char *run = text;; text++) {
        unsigned char character = (unsigned char) *text;
        if (character >= 0x20 && character != '"' && character != '\\') continue;
        out_put(out, run, (size_t) (text - run));
        if (!character) break;
        char escaped[8];
        out_put(out, escaped, (size_t) snprintf(escaped, sizeof escaped, character < 0x20 ? "\\u%04x" : "\\%c", character));
        run = text + 1;
    }
    out_put(out, "\"", 1);
}

/* A packed pair's coordinate: hundredths as `W` or `W.FF`. */
static void write_hundredths(out_t *o, unsigned v)
{
    char num[12];
    int n = v % 100u ? snprintf(num, sizeof num, "%u.%02u", v / 100u, v % 100u) : snprintf(num, sizeof num, "%u", v / 100u);
    out_put(o, num, (size_t) n);
}

static void write_packed(out_t *o, const luminode_doc_t *d, uint16_t h)
{
    out_put(o, "[", 1);
    for (unsigned k = 0; k < luminode_packed_len(d, h); k++) {
        uint16_t x, y;
        luminode_packed_pair(d, h, k, &x, &y);
        out_put(o, k ? ",[" : "[", k ? 2 : 1);
        write_hundredths(o, x);
        out_put(o, ",", 1);
        write_hundredths(o, y);
        out_put(o, "]", 1);
    }
    out_put(o, "]", 1);
}

static void write_container(out_t *o, const luminode_doc_t *d, uint16_t h, bool obj)
{
    if (!obj && luminode_packed(d, h)) { write_packed(o, d, h); return; }
    out_put(o, obj ? "{" : "[", 1);
    for (uint16_t k = luminode_first(d, h); k; k = luminode_next(d, k)) {
        if (k != luminode_first(d, h)) out_put(o, ",", 1);
        if (obj) write_member(o, d, k);
        else write_value(o, d, k);
    }
    out_put(o, obj ? "}" : "]", 1);
}

static void write_value(out_t *o, const luminode_doc_t *d, uint16_t h)
{
    static const char *const literal[] = { [LUMIN_NULL] = "null", [LUMIN_TRUE] = "true", [LUMIN_FALSE] = "false" };
    char num[16];
    unsigned len = 0;
    int type = luminode_type(d, h);
    if (type == LUMIN_STRING) write_string(o, d, h);
    else if (type == LUMIN_PROGRAM) write_program(o, d, h);
    else if (type == LUMIN_ARRAY || type == LUMIN_OBJECT) write_container(o, d, h, type == LUMIN_OBJECT);
    else if (type == LUMIN_NUMBER) {
        const char *s = luminode_span(d, h, &len);
        out_put(o, s, len);
    } else if (type == LUMIN_INT) {
        snprintf(num, sizeof num, "%ld", (long) luminode_int(d, h));
        out_str(o, num);
    } else if (type == LUMIN_NULL || type == LUMIN_TRUE || type == LUMIN_FALSE) out_str(o, literal[type]);
}

bool luminode_write(const luminode_doc_t *d, luminode_sink_fn sink, void *ctx)
{
    out_t o = { sink, ctx, 1, 0, { 0 } };
    if (!d || !luminode_root(d)) return false;
    write_value(&o, d, luminode_root(d));
    out_flush(&o);
    return o.ok;
}

#define NAME_ROOM 64u   /* an escaped name is compared as it decodes, in this many bytes with its NUL; luminode_merge() refuses a longer one */

/* `member`'s name as a merge compares it, an escape decoded into `room`; NULL when it does not fit. Its spelling would put `"ty\u0070e"` beside `"type"`. */
static const char *name_text(const luminode_doc_t *document, uint16_t member, char *room, unsigned *length)
{
    const char *span = luminode_key_span(document, member, length);
    if (!span || !(luminode_meta(document, member) & LUMINODE_F_KEY_ESC)) return span;
    int decoded = luminode_decode(span, *length, room, NAME_ROOM);
    *length = decoded < 0 ? 0u : (unsigned) decoded;
    return decoded < 0 ? NULL : room;
}

/* Member `h` of `a` and member `k` of `b` have the same name. */
static bool same_key(const luminode_doc_t *a, uint16_t h, const luminode_doc_t *b, uint16_t k)
{
    char first_room[NAME_ROOM], second_room[NAME_ROOM];
    unsigned first_length = 0, second_length = 0;
    const char *first = name_text(a, h, first_room, &first_length), *second = name_text(b, k, second_room, &second_length);
    return first_length == second_length && first && second && !memcmp(first, second, first_length);
}

/* Whether every escaped member name of `document`'s root decodes into NAME_ROOM bytes. */
static bool names_fit(const luminode_doc_t *document)
{
    char room[NAME_ROOM];
    unsigned length;
    for (uint16_t member = document ? luminode_first(document, luminode_root(document)) : 0; member; member = luminode_next(document, member))
        if (!name_text(document, member, room, &length)) return false;
    return true;
}

/* One object's members by name: open addressing over a power of two at least twice the members, the first member of
 * each name kept, and whether a base member took it. */
typedef struct { uint16_t member; bool taken; } name_slot_t;
typedef struct { const luminode_doc_t *doc; name_slot_t *slot; uint32_t mask; unsigned count; } member_names_t;

#define MERGE_STACK_SLOTS 16u   /* up to 8 members named on the stack, more in a table from luminode_mem() */

/* @cost O(length) per call; length = the name's bytes, decoded */
static uint32_t name_hash(const luminode_doc_t *document, uint16_t member)
{
    char room[NAME_ROOM];
    unsigned length = 0;
    const char *name = name_text(document, member, room, &length);
    uint32_t hash = 2166136261u;   /* FNV-1a */
    for (unsigned offset = 0; offset < length; offset++) hash = (hash ^ (uint8_t) name[offset]) * 16777619u;
    return hash;
}

/* The slot holding the name of `document`'s `member`, else the empty slot it would take. */
/* @cost O(1) per call; bounded: open addressing, the table at least twice the members it holds */
static name_slot_t *name_slot(const member_names_t *names, const luminode_doc_t *document, uint16_t member)
{
    for (uint32_t at = name_hash(document, member) & names->mask;; at = (at + 1u) & names->mask) {
        name_slot_t *slot = &names->slot[at];
        if (!slot->member || same_key(names->doc, slot->member, document, member)) return slot;
    }
}

static bool is_object(const luminode_doc_t *d)
{
    return !d || luminode_type(d, luminode_root(d)) == LUMIN_OBJECT;
}

static void merged_member(luminode_stream_t *stream, const luminode_doc_t *doc, uint16_t member, bool keep_nulls)
{
    if (keep_nulls || luminode_type(doc, member) != LUMIN_NULL) luminode_stream_member(stream, doc, member, NULL);
}

/* `over`'s members by name, on the zeroed `stack_slots` when they fit; false when a larger table finds no room. */
/* @cost O(over) per call; as name_slot */
static bool names_of(member_names_t *names, const luminode_doc_t *over, name_slot_t *stack_slots)
{
    unsigned slots = MERGE_STACK_SLOTS;
    names->doc = over;
    names->count = over ? luminode_len(over, luminode_root(over)) : 0u;
    while (slots < 2u * names->count) slots *= 2u;
    names->mask = slots - 1u;
    names->slot = slots > MERGE_STACK_SLOTS ? luminode_mem_zero(slots, sizeof *names->slot, true) : stack_slots;
    if (!names->slot) return false;
    for (uint16_t member = names->count ? luminode_first(over, luminode_root(over)) : 0; member;
         member = luminode_next(over, member)) {
        name_slot_t *slot = name_slot(names, over, member);
        if (!slot->member) slot->member = member;   /* a repeated name keeps its first member */
    }
    return true;
}

/* `base`'s members, one the patch names taking the patch's value, then the patch's members `base` lacks. */
/* @cost O(base + over) per call; as name_slot */
static void merged_members(luminode_stream_t *stream, const luminode_doc_t *base, const member_names_t *names,
                           bool keep_nulls)
{
    const luminode_doc_t *over = names->doc;
    for (uint16_t member = base ? luminode_first(base, luminode_root(base)) : 0; member; member = luminode_next(base, member)) {
        name_slot_t *slot = names->count ? name_slot(names, base, member) : NULL;
        if (slot && slot->member) {
            slot->taken = true;
            merged_member(stream, over, slot->member, keep_nulls);
        } else {
            merged_member(stream, base, member, true);
        }
    }
    for (uint16_t member = names->count ? luminode_first(over, luminode_root(over)) : 0; member;
         member = luminode_next(over, member)) {
        const name_slot_t *slot = name_slot(names, over, member);
        if (slot->member == member && !slot->taken) merged_member(stream, over, member, keep_nulls);
    }
}

/* Built by the parser's builder, so a merge meets every limit and the reserve a
 * parse does, and a refusal frees all it built. @req CAP-6 */
/* @cost O(base + over + nodes + text) per merge; names found by hash, nodes and text the merged tree's, copied once
 * without a parse */
luminode_doc_t *luminode_merge(const luminode_doc_t *base, const luminode_doc_t *over, bool keep_nulls,
                         luminode_err_t *err)
{
    luminode_err_t dummy;
    if (!err) err = &dummy;
    if (!is_object(base) || !is_object(over)) { *err = LUMINODE_E_SYNTAX; return NULL; }
    if (!names_fit(base) || !names_fit(over)) { *err = LUMINODE_E_TOO_BIG; return NULL; }
    name_slot_t stack_slots[MERGE_STACK_SLOTS] = { { 0, false } };
    member_names_t names;
    luminode_stream_t *stream = names_of(&names, over, stack_slots) ? luminode_stream_new() : NULL;
    if (stream) {
        luminode_stream_feed(stream, "{", 1);
        merged_members(stream, base, &names, keep_nulls);
        luminode_stream_feed(stream, "}", 1);
    }
    if (names.slot != stack_slots) free(names.slot);
    if (!stream) { *err = LUMINODE_E_NOMEM; return NULL; }
    return luminode_stream_finish(stream, err);
}

/* @cost O(members + nodes + text) per message */
luminode_doc_t *luminode_prefixed(const luminode_doc_t *document, const char *name, luminode_err_t *error)
{
    if (luminode_type(document, luminode_root(document)) != LUMIN_OBJECT) { *error = LUMINODE_E_SYNTAX; return NULL; }
    luminode_stream_t *stream = luminode_stream_new();
    if (!stream) { *error = LUMINODE_E_NOMEM; return NULL; }
    luminode_stream_feed(stream, "{", 1);
    bool fits = true;
    for (uint16_t member = luminode_first(document, luminode_root(document)); member && fits; member = luminode_next(document, member)) {
        char renamed[NAME_ROOM];
        unsigned length = 0;
        const char *own = luminode_key_span(document, member, &length);
        fits = (unsigned) snprintf(renamed, sizeof renamed, "%s.%.*s", name, (int) length, own) < sizeof renamed;
        if (fits) luminode_stream_member(stream, document, member, renamed);
    }
    luminode_stream_feed(stream, "}", 1);
    luminode_doc_t *prefixed = luminode_stream_finish(stream, error);
    if (fits) return prefixed;
    luminode_free(prefixed);
    *error = LUMINODE_E_TOO_BIG;
    return NULL;
}
