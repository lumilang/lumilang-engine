/* @req CI-32 @req CI-35 @req CI-33
 *
 * The doc, state, seq and patchperf targets' mutator (not TARGET-bytes'): a parsed input is changed as a LumiLang document
 * (nodes, values past the schema's ranges, lumiexpr expressions, components), its state and patches typed by how the
 * document reads each name (patchperf's one patch keeps one key), or its script's steps (inserted, dropped, swapped,
 * copied, retargeted, retimed), then written back.
 * A fifth of calls, and every input that does not parse, take libFuzzer's byte mutation. Deterministic per seed.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

size_t LLVMFuzzerMutate(uint8_t *data, size_t size, size_t max_size);   // namecheck: ok libFuzzer's API

#define BYTES_PERCENT  20   /* calls left to libFuzzer's own mutation: the parser's share */
#define PARSE_DEPTH    96
#define MAX_PARTS      66   /* fuzz_lumilang.c reads a document and 64 patches (state), or a state and 64 steps (seq) */
#define MAX_NAMES      64
#define ARENA_BLOCK    65536

/* ------------------------------------------------------------------ memory -- */

typedef struct arena_block {
    struct arena_block *next;
    size_t used, size;
    _Alignas(16) unsigned char bytes[];
} arena_block_t;

static arena_block_t *s_arena;

static void *arena_allocate(size_t size)
{
    size = (size + 15) & ~(size_t) 15;
    if (!s_arena || s_arena->used + size > s_arena->size) {
        size_t block_size = size > ARENA_BLOCK ? size : ARENA_BLOCK;
        arena_block_t *block = malloc(sizeof *block + block_size);
        if (!block) abort();
        *block = (arena_block_t) { .next = s_arena, .used = 0, .size = block_size };
        s_arena = block;
    }
    void *memory = s_arena->bytes + s_arena->used;
    s_arena->used += size;
    return memory;
}

static void arena_release(void)
{
    while (s_arena) {
        arena_block_t *next = s_arena->next;
        free(s_arena);
        s_arena = next;
    }
}

static char *arena_text(const char *text, size_t length)
{
    char *copy = arena_allocate(length + 1);
    memcpy(copy, text, length);
    copy[length] = 0;
    return copy;
}

/* ------------------------------------------------------------------ random -- */

static uint64_t s_random;

static uint64_t random_next(void)
{
    uint64_t mixed = (s_random += 0x9E3779B97F4A7C15ull);
    mixed = (mixed ^ (mixed >> 30)) * 0xBF58476D1CE4E5B9ull;
    mixed = (mixed ^ (mixed >> 27)) * 0x94D049BB133111EBull;
    return mixed ^ (mixed >> 31);
}

static size_t random_below(size_t bound) { return bound ? (size_t) (random_next() % bound) : 0; }
static bool random_percent(unsigned percent) { return random_below(100) < percent; }
#define PICK(array) (array)[random_below(sizeof(array) / sizeof((array)[0]))]

/* ------------------------------------------------------------------ values -- */

typedef enum {
    VALUE_NULL, VALUE_FALSE, VALUE_TRUE, VALUE_NUMBER, VALUE_STRING, VALUE_ARRAY, VALUE_OBJECT,
} value_kind_t;

typedef struct value value_t;
struct value {
    value_kind_t kind;
    const char *text;   /* a number's or string's characters as written, escapes kept */
    size_t length;
    value_t **items;    /* an array's items, an object's member values */
    const char **keys;  /* an object's member names, escapes kept */
    size_t count, capacity;
};

static value_t *value_new(value_kind_t kind)
{
    value_t *value = arena_allocate(sizeof *value);
    *value = (value_t) { .kind = kind };
    return value;
}

static value_t *value_text(value_kind_t kind, const char *text)
{
    value_t *value = value_new(kind);
    value->length = strlen(text);
    value->text = arena_text(text, value->length);
    return value;
}

static value_t *value_number(double number)
{
    char text[40];
    snprintf(text, sizeof text, "%.17g", number);
    return value_text(VALUE_NUMBER, text);
}

static void value_reserve(value_t *container, size_t want)
{
    if (want <= container->capacity) return;
    size_t capacity = container->capacity ? container->capacity * 2 : 4;
    while (capacity < want) capacity *= 2;
    value_t **items = arena_allocate(capacity * sizeof *items);
    const char **keys = arena_allocate(capacity * sizeof *keys);
    if (container->count) {
        memcpy(items, container->items, container->count * sizeof *items);
        memcpy(keys, container->keys, container->count * sizeof *keys);
    }
    container->items = items;
    container->keys = keys;
    container->capacity = capacity;
}

/* `key` is kept, not copied: a literal or arena text. */
static void value_insert(value_t *container, size_t index, const char *key, value_t *item)
{
    value_reserve(container, container->count + 1);
    if (index > container->count) index = container->count;
    memmove(container->items + index + 1, container->items + index, (container->count - index) * sizeof(value_t *));
    memmove(container->keys + index + 1, container->keys + index, (container->count - index) * sizeof(char *));
    container->items[index] = item;
    container->keys[index] = key;
    container->count++;
}

static void value_append(value_t *container, const char *key, value_t *item)
{
    value_insert(container, container->count, key, item);
}

static void value_remove(value_t *container, size_t index)
{
    container->count--;
    memmove(container->items + index, container->items + index + 1, (container->count - index) * sizeof(value_t *));
    memmove(container->keys + index, container->keys + index + 1, (container->count - index) * sizeof(char *));
}

static value_t *value_member(const value_t *object, const char *key)
{
    if (!object || object->kind != VALUE_OBJECT) return NULL;
    for (size_t index = 0; index < object->count; index++)
        if (!strcmp(object->keys[index], key)) return object->items[index];
    return NULL;
}

static void value_set(value_t *object, const char *key, value_t *item)
{
    for (size_t index = 0; index < object->count; index++)
        if (!strcmp(object->keys[index], key)) {
            object->items[index] = item;
            return;
        }
    value_append(object, key, item);
}

static value_t *value_copy(const value_t *value)
{
    value_t *copy = value_new(value->kind);
    copy->text = value->text;
    copy->length = value->length;
    value_reserve(copy, value->count);
    for (size_t index = 0; index < value->count; index++) {
        copy->items[index] = value_copy(value->items[index]);
        copy->keys[index] = value->keys[index];
    }
    copy->count = value->count;
    return copy;
}

/* ----------------------------------------------------------------- parsing -- */

typedef struct {
    const char *at, *end;
    int depth;
} parser_t;

static value_t *parse_value(parser_t *parser);

static void skip_space(parser_t *parser)
{
    while (parser->at < parser->end && strchr(" \t\r\n", *parser->at) && *parser->at) parser->at++;
}

static bool parse_literal(parser_t *parser, const char *word)
{
    size_t length = strlen(word);
    if ((size_t) (parser->end - parser->at) < length || memcmp(parser->at, word, length)) return false;
    parser->at += length;
    return true;
}

/* The characters between the quotes, escapes kept; NULL at an unterminated string. */
static const char *parse_string_text(parser_t *parser, size_t *length)
{
    const char *start = ++parser->at;
    while (parser->at < parser->end && *parser->at != '"') {
        if ((unsigned char) *parser->at < 0x20) return NULL;
        parser->at += *parser->at == '\\' ? 2 : 1;
    }
    if (parser->at >= parser->end) return NULL;
    *length = (size_t) (parser->at++ - start);
    return arena_text(start, *length);
}

static value_t *parse_number(parser_t *parser)
{
    const char *start = parser->at;
    bool digits = false;
    while (parser->at < parser->end && strchr("+-.eE0123456789", *parser->at) && *parser->at) {
        digits |= *parser->at >= '0' && *parser->at <= '9';
        parser->at++;
    }
    if (!digits) return NULL;
    value_t *value = value_new(VALUE_NUMBER);
    value->length = (size_t) (parser->at - start);
    value->text = arena_text(start, value->length);
    return value;
}

/* `"name":` with the name returned; NULL when the text is not that. */
static const char *parse_member_name(parser_t *parser)
{
    size_t length;
    skip_space(parser);
    if (parser->at >= parser->end || *parser->at != '"') return NULL;
    const char *name = parse_string_text(parser, &length);
    skip_space(parser);
    if (!name || parser->at >= parser->end || *parser->at++ != ':') return NULL;
    return name;
}

static value_t *parse_container(parser_t *parser, bool object)
{
    value_t *container = value_new(object ? VALUE_OBJECT : VALUE_ARRAY);
    char close = object ? '}' : ']';
    parser->at++;
    skip_space(parser);
    if (parser->at < parser->end && *parser->at == close) {
        parser->at++;
        return container;
    }
    for (;;) {
        const char *key = NULL;
        if (object && !(key = parse_member_name(parser))) return NULL;
        value_t *item = parse_value(parser);
        if (!item) return NULL;
        value_append(container, key, item);
        skip_space(parser);
        if (parser->at >= parser->end) return NULL;
        char separator = *parser->at++;
        if (separator == close) return container;
        if (separator != ',') return NULL;
    }
}

static value_t *parse_value(parser_t *parser)
{
    skip_space(parser);
    if (parser->at >= parser->end || ++parser->depth > PARSE_DEPTH) return NULL;
    value_t *value = NULL;
    char first = *parser->at;
    if (first == '{' || first == '[') {
        value = parse_container(parser, first == '{');
    } else if (first == '"') {
        size_t length;
        const char *text = parse_string_text(parser, &length);
        if (text) {
            value = value_new(VALUE_STRING);
            value->text = text;
            value->length = length;
        }
    } else if (parse_literal(parser, "true")) {
        value = value_new(VALUE_TRUE);
    } else if (parse_literal(parser, "false")) {
        value = value_new(VALUE_FALSE);
    } else if (parse_literal(parser, "null")) {
        value = value_new(VALUE_NULL);
    } else {
        value = parse_number(parser);
    }
    parser->depth--;
    return value;
}

/* The whole of `text` as one JSON value, or NULL. */
static value_t *parse_document(const char *text, size_t length)
{
    parser_t parser = { .at = text, .end = text + length };
    value_t *value = parse_value(&parser);
    skip_space(&parser);
    return value && parser.at == parser.end ? value : NULL;
}

/* ----------------------------------------------------------------- writing -- */

typedef struct {
    uint8_t *out;
    size_t length, capacity;
} writer_t;

static void write_bytes(writer_t *writer, const char *bytes, size_t length)
{
    if (writer->length + length <= writer->capacity) memcpy(writer->out + writer->length, bytes, length);
    writer->length += length;   /* past capacity: counted, so the caller sees it did not fit */
}

static void write_quoted(writer_t *writer, const char *text, size_t length)
{
    write_bytes(writer, "\"", 1);
    write_bytes(writer, text, length);
    write_bytes(writer, "\"", 1);
}

static void write_value(writer_t *writer, const value_t *value)
{
    static const char *const LITERALS[] = { "null", "false", "true" };
    if (value->kind <= VALUE_TRUE) {
        write_bytes(writer, LITERALS[value->kind], strlen(LITERALS[value->kind]));
    } else if (value->kind == VALUE_NUMBER) {
        write_bytes(writer, value->text, value->length);
    } else if (value->kind == VALUE_STRING) {
        write_quoted(writer, value->text, value->length);
    } else {
        bool object = value->kind == VALUE_OBJECT;
        write_bytes(writer, object ? "{" : "[", 1);
        for (size_t index = 0; index < value->count; index++) {
            if (index) write_bytes(writer, ",", 1);
            if (object) {
                write_quoted(writer, value->keys[index], strlen(value->keys[index]));
                write_bytes(writer, ":", 1);
            }
            write_value(writer, value->items[index]);
        }
        write_bytes(writer, object ? "}" : "]", 1);
    }
}

/* ------------------------------------------------------------------- walks -- */

typedef struct {
    value_t *container;
    size_t index;
} slot_t;

typedef struct {
    slot_t *slots;
    size_t count, capacity;
} slots_t;

/* How a document reads a state name: a number, text, a flag, a list (`each`), or not known. */
typedef enum { READ_ANY, READ_NUMBER, READ_TEXT, READ_FLAG, READ_LIST } read_kind_t;

/* What one walk of a document found: every value's place, the nodes', the child lists, the names it reads and how,
 * the node ids a script aims at. */
typedef struct {
    slots_t values, nodes, expressions;
    value_t **child_lists;
    size_t child_list_count, child_list_capacity;
    const char *names[MAX_NAMES];
    read_kind_t name_kinds[MAX_NAMES];
    size_t name_count;
    const char *ids[MAX_NAMES];
    size_t id_count;
    value_t *root;
} survey_t;

static void slots_add(slots_t *slots, value_t *container, size_t index)
{
    if (slots->count == slots->capacity) {
        size_t capacity = slots->capacity ? slots->capacity * 2 : 32;
        slot_t *grown = arena_allocate(capacity * sizeof *grown);
        if (slots->count) memcpy(grown, slots->slots, slots->count * sizeof *grown);
        slots->slots = grown;
        slots->capacity = capacity;
    }
    slots->slots[slots->count++] = (slot_t) { container, index };
}

static value_t *slot_value(slot_t slot) { return slot.container->items[slot.index]; }
static const char *slot_key(slot_t slot) { return slot.container->keys[slot.index]; }

static void names_add(survey_t *survey, const char *name, size_t length, read_kind_t kind)
{
    if (!length || length > 24 || survey->name_count == MAX_NAMES) return;
    for (size_t index = 0; index < survey->name_count; index++)
        if (strlen(survey->names[index]) == length && !memcmp(survey->names[index], name, length)) return;
    survey->name_kinds[survey->name_count] = kind;
    survey->names[survey->name_count++] = arena_text(name, length);
}

static bool is_name_start(char character)
{
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') || character == '_';
}

static bool is_name_part(char character)
{
    return is_name_start(character) || (character >= '0' && character <= '9') || character == '.';
}

/* The state names an expression reads: its words not followed by `(`. */
static void names_from_expression(survey_t *survey, const char *text, size_t length)
{
    size_t at = 0;
    while (at < length) {
        if (!is_name_start(text[at])) {
            at++;
            continue;
        }
        size_t start = at;
        while (at < length && is_name_part(text[at])) at++;
        if (at >= length || text[at] != '(') names_add(survey, text + start, at - start, READ_NUMBER);
    }
}

static void child_lists_add(survey_t *survey, value_t *list)
{
    if (survey->child_list_count == survey->child_list_capacity) {
        size_t capacity = survey->child_list_capacity ? survey->child_list_capacity * 2 : 16;
        value_t **grown = arena_allocate(capacity * sizeof *grown);
        if (survey->child_list_count) memcpy(grown, survey->child_lists, survey->child_list_count * sizeof *grown);
        survey->child_lists = grown;
        survey->child_list_capacity = capacity;
    }
    survey->child_lists[survey->child_list_count++] = list;
}

/* How a `{"$": name}` under `key` is read: as text, a flag or (any other property) a number. */
static read_kind_t read_kind_under(const char *key)
{
    static const char *const TEXTS[] = { "text", "alt", "placeholder", "src", "label", "verb", "emit" };
    static const char *const FLAGS[] = { "hidden", "disabled", "checked" };
    if (!key) return READ_ANY;
    for (size_t index = 0; index < sizeof TEXTS / sizeof TEXTS[0]; index++)
        if (!strcmp(key, TEXTS[index])) return READ_TEXT;
    for (size_t index = 0; index < sizeof FLAGS / sizeof FLAGS[0]; index++)
        if (!strcmp(key, FLAGS[index])) return READ_FLAG;
    return READ_NUMBER;
}

/* A string member: an expression's names, a binding's or list's name typed by how it is read, a node's id. */
static void survey_string(survey_t *survey, value_t *container, size_t index, const char *outer)
{
    value_t *item = container->items[index];
    const char *key = container->keys[index];
    if (!strcmp(key, "expr")) {
        slots_add(&survey->expressions, container, index);
        names_from_expression(survey, item->text, item->length);
    } else if (!strcmp(key, "$")) {
        names_add(survey, item->text, item->length, read_kind_under(outer));
    } else if (!strcmp(key, "set") || !strcmp(key, "each")) {
        names_add(survey, item->text, item->length, *key == 'e' ? READ_LIST : READ_NUMBER);
    } else if (!strcmp(key, "id") && value_member(container, "type") && survey->id_count < MAX_NAMES
               && item->length && item->length < 32 && !strpbrk(item->text, " \\\"")) {
        survey->ids[survey->id_count++] = item->text;
    }
}

/* `outer` is the key `container` sits under in its own parent: what a `$` binding in it is read as. */
static void survey_member(survey_t *survey, value_t *container, size_t index, const char *outer)
{
    value_t *item = container->items[index];
    const char *key = container->keys[index];
    slots_add(&survey->values, container, index);
    if (item->kind == VALUE_OBJECT && value_member(item, "type")) slots_add(&survey->nodes, container, index);
    if (!key) return;
    if (item->kind == VALUE_ARRAY && !strcmp(key, "children")) child_lists_add(survey, item);
    if (item->kind == VALUE_STRING) survey_string(survey, container, index, outer);
}

static void survey_walk(survey_t *survey, value_t *value, const char *outer)
{
    if (value->kind != VALUE_ARRAY && value->kind != VALUE_OBJECT) return;
    for (size_t index = 0; index < value->count; index++) {
        survey_member(survey, value, index, outer);
        survey_walk(survey, value->items[index], value->keys[index]);
    }
}

static void survey_document(survey_t *survey, value_t *root)
{
    memset(survey, 0, sizeof *survey);
    survey->root = root;
    survey_walk(survey, root, NULL);
    static const char *const FALLBACK[] = { "level", "on", "value", "items", "name" };
    for (size_t index = 0; survey->name_count < 3 && index < 5; index++)
        names_add(survey, FALLBACK[index], strlen(FALLBACK[index]), READ_ANY);
}

/* -------------------------------------------------------------- generating -- */

typedef enum {
    CLASS_ANY, CLASS_SIZE, CLASS_LENGTH, CLASS_COUNT, CLASS_NUMBER, CLASS_COLOUR, CLASS_FLAG, CLASS_TEXT,
    CLASS_ENUM, CLASS_AT, CLASS_POINTS, CLASS_STYLE, CLASS_CHILDREN, CLASS_EXPRESSION, CLASS_TYPE, CLASS_VECTOR,
    CLASS_CAMERA, CLASS_DRAG, CLASS_ACTION,
} value_class_t;

static const struct {
    const char *key;
    value_class_t class;
} KEY_CLASSES[] = {
    { "width", CLASS_SIZE }, { "height", CLASS_SIZE }, { "min-width", CLASS_SIZE }, { "max-width", CLASS_SIZE },
    { "min-height", CLASS_SIZE }, { "max-height", CLASS_SIZE },
    { "gap", CLASS_LENGTH }, { "padding", CLASS_LENGTH }, { "radius", CLASS_LENGTH }, { "border-width", CLASS_LENGTH },
    { "border-radius", CLASS_LENGTH }, { "stroke-width", CLASS_LENGTH }, { "arc-width", CLASS_LENGTH },
    { "scale-width", CLASS_LENGTH }, { "scale-tick-length", CLASS_LENGTH }, { "route-gap", CLASS_LENGTH },
    { "count", CLASS_COUNT }, { "columns", CLASS_COUNT }, { "decimals", CLASS_COUNT }, { "from", CLASS_COUNT },
    { "to", CLASS_COUNT }, { "grow", CLASS_COUNT }, { "span", CLASS_COUNT }, { "max-length", CLASS_COUNT },
    { "max-lines", CLASS_COUNT }, { "min-length", CLASS_COUNT }, { "scale-ticks", CLASS_COUNT },
    { "scale-major-every", CLASS_COUNT }, { "limit", CLASS_COUNT }, { "lumilang", CLASS_COUNT },
    { "value", CLASS_NUMBER }, { "min", CLASS_NUMBER }, { "max", CLASS_NUMBER }, { "needle", CLASS_NUMBER },
    { "step", CLASS_NUMBER }, { "angle", CLASS_NUMBER }, { "pitch", CLASS_NUMBER }, { "opacity", CLASS_NUMBER },
    { "background-opacity", CLASS_NUMBER }, { "x", CLASS_NUMBER }, { "y", CLASS_NUMBER }, { "rotate", CLASS_NUMBER },
    { "background-color", CLASS_COLOUR }, { "color", CLASS_COLOUR }, { "border-color", CLASS_COLOUR },
    { "fill-color", CLASS_COLOUR }, { "stroke-color", CLASS_COLOUR }, { "track-color", CLASS_COLOUR },
    { "arc-color", CLASS_COLOUR }, { "scale-color", CLASS_COLOUR }, { "gradient-to", CLASS_COLOUR },
    { "tint", CLASS_COLOUR },
    { "hidden", CLASS_FLAG }, { "disabled", CLASS_FLAG }, { "checked", CLASS_FLAG }, { "wrap", CLASS_FLAG },
    { "cache", CLASS_FLAG }, { "clip", CLASS_FLAG }, { "scale-labels", CLASS_FLAG }, { "arc-knob", CLASS_FLAG },
    { "text", CLASS_TEXT }, { "alt", CLASS_TEXT }, { "placeholder", CLASS_TEXT }, { "id", CLASS_TEXT },
    { "src", CLASS_TEXT }, { "reserve", CLASS_TEXT },
    { "align", CLASS_ENUM }, { "justify", CLASS_ENUM }, { "fit", CLASS_ENUM }, { "kind", CLASS_ENUM },
    { "scroll", CLASS_ENUM }, { "text-align", CLASS_ENUM }, { "text-overflow", CLASS_ENUM }, { "font", CLASS_ENUM },
    { "scroll-snap", CLASS_ENUM }, { "touch-action", CLASS_ENUM }, { "arc-mode", CLASS_ENUM },
    { "at", CLASS_AT }, { "points", CLASS_POINTS }, { "style", CLASS_STYLE }, { "children", CLASS_CHILDREN },
    { "expr", CLASS_EXPRESSION }, { "type", CLASS_TYPE }, { "position", CLASS_VECTOR }, { "size", CLASS_VECTOR },
    { "camera", CLASS_CAMERA }, { "drag", CLASS_DRAG }, { "on", CLASS_ACTION },
};

static const char *const NODE_TYPES[] = {
    "box", "row", "col", "spacer", "input", "label", "button", "arc", "bar", "slider", "toggle", "scale", "line",
    "polygon", "image", "repeat", "shapes", "cuboid", "prism", "extrusion", "face", "polyline", "select",
    "does_not_exist", "",
};
static const char *const CONTAINER_TYPES[] = { "box", "row", "col", "repeat", "shapes", "button" };
static const char *const COLOUR_TOKENS[] = { "bg", "surface-1", "fg", "accent", "on-accent", "muted", "danger",
                                             "light", "shade", "#000000", "#ffffff", "#12345", "#gggggg", "red" };
static const char *const ENUM_WORDS[] = { "start", "center", "end", "space-between", "contain", "cover", "fill",
                                          "none", "text", "password", "pin", "number", "select", "segmented", "x",
                                          "y", "both", "ellipsis", "clip", "caption", "body", "title", "numeral",
                                          "display", "icon", "bogus" };
static const char *const FUNCTIONS[] = { "cos", "sin", "min", "max", "clamp", "floor", "ceil", "round", "abs",
                                         "pow", "rand", "atan2", "hypot", "sqrt", "sign", "wrap", "map", "log10",
                                         "tan", "asin", "acos", "fixed", "pad", "has" };
static const int FUNCTION_ARGUMENTS[] = { 1, 1, 2, 2, 3, 1, 1, 1, 1, 2, 1, 2, 2, 1, 1, 2, 5, 1, 1, 1, 1, 2, 2, 1 };
static const char *const OPERATORS[] = { "+", "-", "*", "/", "%", "==", "!=", "<", ">", "<=", ">=", "||", "&&" };
/* 16 and 17: pad()'s width at and past its bound (VALUE_PAD_MAX); 16777217: the first integer a float cannot hold */
static const char *const EDGE_NUMBERS[] = { "0", "-0", "1", "-1", "0.5", "2", "16", "17", "100", "360", "4095",
                                            "4096", "4097", "65535", "65536", "2147483647", "2147483648",
                                            "-2147483649", "16777217", "1e30", "-1e30", "3.5e38", "1e308", "1e-30",
                                            "0.0001", "1e400" };

static value_class_t class_of(const char *key)
{
    if (!key) return CLASS_ANY;
    for (size_t index = 0; index < sizeof KEY_CLASSES / sizeof KEY_CLASSES[0]; index++)
        if (!strcmp(KEY_CLASSES[index].key, key)) return KEY_CLASSES[index].class;
    return CLASS_ANY;
}

static value_t *generate_value(const survey_t *survey, value_class_t class, int depth);
static value_t *generate_node(const survey_t *survey, int depth);

static value_t *generate_edge_number(void) { return value_text(VALUE_NUMBER, PICK(EDGE_NUMBERS)); }

static value_t *generate_unit_text(const char *unit, double scale)
{
    char text[48];
    if (random_percent(70)) snprintf(text, sizeof text, "%g%s", (double) random_below(101) * scale / 100, unit);
    else snprintf(text, sizeof text, "%s%s", PICK(EDGE_NUMBERS), unit);
    return value_text(VALUE_STRING, text);
}

static const char *generate_name(const survey_t *survey)
{
    if (survey->name_count && random_percent(85)) return survey->names[random_below(survey->name_count)];
    static const char *const OTHERS[] = { "x", "absent", "/level", "g.uptime", "i", "total", "a.b.c" };
    return PICK(OTHERS);
}

/* An expression from the value language (SPEC section 6): its functions, operators, `!`, quoted texts, numbers with
 * units, state names. */
static void expression_text(const survey_t *survey, writer_t *writer, int depth)
{
    size_t choice = depth <= 0 ? random_below(3) : random_below(10);
    char number[48];
    switch (choice) {
    case 0: {
        static const char *const UNITS[] = { "mm", "%", "vw", "vh" };
        const char *unit = random_percent(15) ? PICK(UNITS) : "";
        snprintf(number, sizeof number, "%s%s%s", random_percent(20) ? "-" : "",
                 random_percent(60) ? PICK(EDGE_NUMBERS) : "7", unit);
        write_bytes(writer, number, strlen(number));
        return;
    }
    case 1:
    case 2: {
        const char *name = generate_name(survey);
        write_bytes(writer, name, strlen(name));
        return;
    }
    case 3:
    case 4: {
        size_t function = random_below(sizeof FUNCTIONS / sizeof FUNCTIONS[0]);
        write_bytes(writer, FUNCTIONS[function], strlen(FUNCTIONS[function]));
        write_bytes(writer, "(", 1);
        int arguments = random_percent(95) ? FUNCTION_ARGUMENTS[function] : (int) random_below(7);
        for (int argument = 0; argument < arguments; argument++) {
            if (argument) write_bytes(writer, ",", 1);
            expression_text(survey, writer, depth - 1);
        }
        write_bytes(writer, ")", 1);
        return;
    }
    case 5:
        expression_text(survey, writer, depth - 1);
        write_bytes(writer, " ? ", 3);
        expression_text(survey, writer, depth - 1);
        write_bytes(writer, " : ", 3);
        expression_text(survey, writer, depth - 1);
        return;
    case 6:
        write_bytes(writer, "(", 1);
        expression_text(survey, writer, depth - 1);
        write_bytes(writer, ")", 1);
        return;
    case 7:
        write_bytes(writer, "!", 1);
        expression_text(survey, writer, depth - 1);
        return;
    case 8: {
        static const char *const TEXTS[] = { "'on'", "'off'", "''", "'{x} mm'", "'a\\'b'" };
        const char *text = PICK(TEXTS);
        write_bytes(writer, text, strlen(text));
        return;
    }
    default: {
        const char *operator = PICK(OPERATORS);
        expression_text(survey, writer, depth - 1);
        write_bytes(writer, " ", 1);
        write_bytes(writer, operator, strlen(operator));
        write_bytes(writer, " ", 1);
        expression_text(survey, writer, depth - 1);
    }
    }
}

static value_t *generate_expression(const survey_t *survey, int depth)
{
    (void) depth;
    char text[1024];
    writer_t writer = { (uint8_t *) text, 0, sizeof text - 1 };
    bool braced = random_percent(80);   /* a value string; else a bare `expr` */
    const char *opening = random_percent(30) ? "at {" : "{";
    if (braced) write_bytes(&writer, opening, strlen(opening));
    expression_text(survey, &writer, random_percent(10) ? 10 : 1 + (int) random_below(4));
    if (braced) write_bytes(&writer, "}", 1);
    if (writer.length > writer.capacity) writer.length = 0;
    text[writer.length] = 0;
    return value_text(VALUE_STRING, text);
}

static value_t *generate_wrapped(const char *key, value_t *inner)
{
    value_t *object = value_new(VALUE_OBJECT);
    value_append(object, key, inner);
    return object;
}

/* A bound or computed value in place of a literal: `{"$": name}` or `{"expr": ...}`. */
static value_t *generate_bound(const survey_t *survey)
{
    if (random_percent(50)) return generate_wrapped("$", value_text(VALUE_STRING, generate_name(survey)));
    return generate_wrapped("expr", generate_expression(survey, 0));
}

static value_t *size_or_length(const survey_t *survey, bool percent)
{
    switch (random_below(8)) {
    case 0: return value_number((double) random_below(481));
    case 1: return generate_edge_number();
    case 2: return value_text(VALUE_STRING, PICK(((const char *const[]) { "fill", "hug", "content", "auto" })));
    case 3: return percent ? generate_unit_text("%", 200) : value_number((double) random_below(40));
    case 4: return generate_unit_text("mm", 120);
    case 5: return generate_bound(survey);
    case 6: return value_text(VALUE_STRING, PICK(((const char *const[]) { "-5%", "0%", "101%", "1e9mm", "%", "mm" })));
    default: return value_number((double) random_below(4097));
    }
}

static value_t *generate_text(const survey_t *survey, int depth)
{
    (void) depth;
    switch (random_below(5)) {
    case 0: {
        static const char *const SHORT[] = { "", "x", "Hello", "%s%n%d", "\\u00e9\\ud83d\\ude00" };
        return value_text(VALUE_STRING, PICK(SHORT));
    }
    case 1: return generate_wrapped("$", value_text(VALUE_STRING, generate_name(survey)));
    case 2: {
        size_t length = 1 + random_below(random_percent(20) ? 4000 : 80);
        char *text = arena_allocate(length + 1);
        for (size_t index = 0; index < length; index++) text[index] = (char) ('a' + random_below(26));
        text[length] = 0;
        value_t *value = value_new(VALUE_STRING);
        value->text = text;
        value->length = length;
        return value;
    }
    case 3: return value_text(VALUE_STRING, generate_name(survey));
    default: return value_text(VALUE_STRING, "mdi:lightbulb");
    }
}

static value_t *generate_vector(size_t count, bool edges)
{
    value_t *array = value_new(VALUE_ARRAY);
    for (size_t index = 0; index < count; index++)
        value_append(array, NULL, edges && random_percent(30) ? generate_edge_number()
                                                               : value_number((double) random_below(101)));
    return array;
}

static value_t *generate_at(const survey_t *survey, int depth)
{
    (void) depth;
    value_t *object = value_new(VALUE_OBJECT);
    switch (random_below(3)) {
    case 0: return generate_vector(2, true);
    case 1:
        value_append(object, "x",
                     random_percent(80) ? value_number((double) random_below(101)) : generate_bound(survey));
        value_append(object, "y", generate_edge_number());
        return object;
    default:
        value_append(object, "radius", value_number((double) random_below(60)));
        value_append(object, "angle",
                     random_percent(70) ? value_number((double) random_below(720)) : generate_bound(survey));
        return object;
    }
}

static value_t *generate_points(const survey_t *survey, int depth)
{
    (void) survey, (void) depth;
    value_t *points = value_new(VALUE_ARRAY);
    size_t count = random_percent(10) ? 300 + random_below(300) : random_below(12);
    for (size_t index = 0; index < count; index++) value_append(points, NULL, generate_vector(2, true));
    return points;
}

static value_t *generate_style(const survey_t *survey, int depth)
{
    static const char *const KEYS[] = { "background-color", "color", "border-width", "border-color", "border-radius",
                                        "font", "opacity", "padding", "gap", "width", "height", "clip", "tint" };
    value_t *style = value_new(VALUE_OBJECT);
    for (size_t count = 1 + random_below(4); count; count--) {
        const char *key = PICK(KEYS);
        value_append(style, key, generate_value(survey, class_of(key), depth - 1));
    }
    return style;
}

static value_t *generate_children(const survey_t *survey, int depth)
{
    value_t *children = value_new(VALUE_ARRAY);
    for (size_t count = random_below(4); count && depth > 0; count--)
        value_append(children, NULL, generate_node(survey, depth - 1));
    return children;
}

static value_t *generate_camera(const survey_t *survey, int depth)
{
    (void) depth;
    value_t *camera = value_new(VALUE_OBJECT);
    value_append(camera, "angle", random_percent(70) ? generate_edge_number() : generate_bound(survey));
    value_append(camera, "pitch", generate_edge_number());
    value_append(camera, "scale", generate_vector(2, true));
    value_append(camera, "at", generate_vector(2, true));
    return camera;
}

static value_t *generate_drag(const survey_t *survey, int depth)
{
    (void) depth;
    value_t *part = value_new(VALUE_OBJECT);
    value_append(part, "set", value_text(VALUE_STRING, generate_name(survey)));
    value_append(part, "min", generate_edge_number());
    value_append(part, "max", generate_edge_number());
    return generate_wrapped(random_percent(50) ? "x" : "y", part);
}

static value_t *generate_action(const survey_t *survey, int depth)
{
    (void) depth;
    value_t *set = generate_wrapped(generate_name(survey), generate_edge_number());
    value_t *action = random_percent(50) ? value_text(VALUE_STRING, "press.verb") : generate_wrapped("set", set);
    return generate_wrapped(PICK(((const char *const[]) { "press", "tap", "change", "hold", "drag-end" })), action);
}

static value_t *generate_any(const survey_t *survey, int depth)
{
    switch (random_below(depth > 0 ? 7 : 5)) {
    case 0: return value_new(VALUE_NULL);
    case 1: return value_new(random_percent(50) ? VALUE_TRUE : VALUE_FALSE);
    case 2: return generate_edge_number();
    case 3: return generate_text(survey, 0);
    case 4: return generate_bound(survey);
    case 5: return generate_vector(random_below(6), true);
    default: return generate_style(survey, depth);
    }
}

static value_t *generate_count(const survey_t *survey, int depth)
{
    (void) survey, (void) depth;
    return random_percent(60) ? value_number((double) random_below(70)) : generate_edge_number();
}

static value_t *generate_number(const survey_t *survey, int depth)
{
    (void) depth;
    return random_percent(80) ? generate_edge_number() : generate_bound(survey);
}

static value_t *generate_flag(const survey_t *survey, int depth)
{
    (void) depth;
    return random_percent(60) ? value_new(random_percent(50) ? VALUE_TRUE : VALUE_FALSE) : generate_bound(survey);
}

static value_t *generate_word(const survey_t *survey, int depth)
{
    (void) survey, (void) depth;
    return value_text(VALUE_STRING, PICK(ENUM_WORDS));
}

static value_t *generate_colour(const survey_t *survey, int depth)
{
    (void) survey, (void) depth;
    return value_text(VALUE_STRING, PICK(COLOUR_TOKENS));
}

static value_t *generate_type(const survey_t *survey, int depth)
{
    (void) survey, (void) depth;
    return value_text(VALUE_STRING, PICK(NODE_TYPES));
}

static value_t *generate_size(const survey_t *survey, int depth)
{
    (void) depth;
    return size_or_length(survey, true);
}
static value_t *generate_length(const survey_t *survey, int depth)
{
    (void) depth;
    return size_or_length(survey, false);
}

static value_t *generate_vector_any(const survey_t *survey, int depth)
{
    (void) survey, (void) depth;
    return generate_vector(random_percent(90) ? 3 : random_below(6), true);
}

typedef value_t *(*generator_t)(const survey_t *survey, int depth);

static const generator_t GENERATORS[] = {
    [CLASS_ANY] = generate_any, [CLASS_SIZE] = generate_size, [CLASS_LENGTH] = generate_length,
    [CLASS_COUNT] = generate_count, [CLASS_NUMBER] = generate_number, [CLASS_COLOUR] = generate_colour,
    [CLASS_FLAG] = generate_flag, [CLASS_TEXT] = generate_text, [CLASS_ENUM] = generate_word,
    [CLASS_AT] = generate_at, [CLASS_POINTS] = generate_points, [CLASS_STYLE] = generate_style,
    [CLASS_CHILDREN] = generate_children, [CLASS_EXPRESSION] = generate_expression, [CLASS_TYPE] = generate_type,
    [CLASS_VECTOR] = generate_vector_any, [CLASS_CAMERA] = generate_camera, [CLASS_DRAG] = generate_drag,
    [CLASS_ACTION] = generate_action,
};

/* A value for a member of `class`: mostly of its kind, inside and past the schema's range, sometimes anything. */
static value_t *generate_value(const survey_t *survey, value_class_t class, int depth)
{
    return GENERATORS[random_percent(8) ? CLASS_ANY : class](survey, depth);
}

static const char *generate_key(void)
{
    return KEY_CLASSES[random_below(sizeof KEY_CLASSES / sizeof KEY_CLASSES[0])].key;
}

/* A node of a known type, a component of this document or neither, with a few properties and maybe children. */
static value_t *generate_node(const survey_t *survey, int depth)
{
    value_t *node = value_new(VALUE_OBJECT);
    value_t *components = value_member(survey->root, "components");
    const char *type = components && components->count && random_percent(20)
                           ? components->keys[random_below(components->count)]
                           : (depth > 0 && random_percent(40) ? PICK(CONTAINER_TYPES) : PICK(NODE_TYPES));
    value_append(node, "type", value_text(VALUE_STRING, type));
    for (size_t count = random_below(4); count; count--) {
        const char *key = generate_key();
        if (strcmp(key, "type") && strcmp(key, "children"))
            value_append(node, key, generate_value(survey, class_of(key), depth));
    }
    if (depth > 0 && random_percent(50)) value_append(node, "children", generate_children(survey, depth));
    return node;
}

/* ---------------------------------------------------------------- mutating -- */

typedef bool (*mutation_t)(survey_t *survey);

static bool pick_slot(const slots_t *slots, slot_t *slot)
{
    if (!slots->count) return false;
    *slot = slots->slots[random_below(slots->count)];
    return true;
}

/* A node's place inside a `children` array, which is where deleting, copying or moving it means something. */
static bool pick_child(const survey_t *survey, slot_t *slot)
{
    for (int attempt = 0; attempt < 8; attempt++) {
        if (!pick_slot(&survey->nodes, slot)) return false;
        if (slot->container->kind == VALUE_ARRAY) return true;
    }
    return false;
}

static bool mutate_value(survey_t *survey)
{
    slot_t slot;
    if (!pick_slot(&survey->values, &slot)) return false;
    slot.container->items[slot.index] = generate_value(survey, class_of(slot_key(slot)), 2);
    return true;
}

static bool mutate_add_member(survey_t *survey)
{
    slot_t slot;
    if (!pick_slot(&survey->nodes, &slot)) return false;
    const char *key = generate_key();
    value_set(slot_value(slot), key, generate_value(survey, class_of(key), 2));
    return true;
}

static bool mutate_remove_member(survey_t *survey)
{
    slot_t slot;
    if (!pick_slot(&survey->values, &slot) || slot.container->kind != VALUE_OBJECT) return false;
    value_remove(slot.container, slot.index);
    return true;
}

/* The same name twice in one object: the engine and lumilangcheck must refuse it alike (SEC-7, A-crafted F1). */
static bool mutate_duplicate_member(survey_t *survey)
{
    slot_t slot;
    if (!pick_slot(&survey->values, &slot) || slot.container->kind != VALUE_OBJECT) return false;
    value_insert(slot.container, slot.index + 1, slot_key(slot), generate_value(survey, class_of(slot_key(slot)), 1));
    return true;
}

static bool mutate_retype(survey_t *survey)
{
    slot_t slot;
    if (!pick_slot(&survey->nodes, &slot)) return false;
    value_set(slot_value(slot), "type", generate_value(survey, CLASS_TYPE, 0));
    return true;
}

static bool mutate_delete_node(survey_t *survey)
{
    slot_t slot;
    if (!pick_child(survey, &slot)) return false;
    value_remove(slot.container, slot.index);
    return true;
}

static bool mutate_copy_node(survey_t *survey)
{
    slot_t slot;
    if (!pick_child(survey, &slot)) return false;
    value_t *node = slot_value(slot);
    size_t copies = random_percent(15) ? 8 + random_below(120) : 1;
    for (size_t copy = 0; copy < copies; copy++)
        value_insert(slot.container, random_below(slot.container->count + 1), NULL, value_copy(node));
    return true;
}

/* Copies first: a node swapped with its own descendant would otherwise hold itself. */
static bool mutate_swap_nodes(survey_t *survey)
{
    slot_t first, second;
    if (!pick_slot(&survey->nodes, &first) || !pick_slot(&survey->nodes, &second)) return false;
    value_t *first_copy = value_copy(slot_value(first)), *second_copy = value_copy(slot_value(second));
    first.container->items[first.index] = second_copy;
    second.container->items[second.index] = first_copy;
    return true;
}

static bool mutate_nest_node(survey_t *survey)
{
    slot_t slot;
    if (!pick_slot(&survey->nodes, &slot)) return false;
    value_t *wrapper = value_new(VALUE_OBJECT);
    value_append(wrapper, "type", value_text(VALUE_STRING, PICK(CONTAINER_TYPES)));
    static const char *const SIZES[] = { "width", "height" };
    if (random_percent(40)) value_append(wrapper, PICK(SIZES), size_or_length(survey, true));
    value_t *children = value_new(VALUE_ARRAY);
    value_append(children, NULL, slot_value(slot));
    value_append(wrapper, "children", children);
    slot.container->items[slot.index] = wrapper;
    return true;
}

/* Removed before the copy goes in, so a target inside the moved node is simply gone with it. */
static bool mutate_move_node(survey_t *survey)
{
    slot_t slot;
    if (!pick_child(survey, &slot) || !survey->child_list_count) return false;
    value_t *node = value_copy(slot_value(slot));
    value_remove(slot.container, slot.index);
    value_t *target = survey->child_lists[random_below(survey->child_list_count)];
    value_insert(target, random_below(target->count + 1), NULL, node);
    return true;
}

static bool mutate_add_child(survey_t *survey)
{
    if (survey->child_list_count && random_percent(70)) {
        value_t *target = survey->child_lists[random_below(survey->child_list_count)];
        value_insert(target, random_below(target->count + 1), NULL, generate_node(survey, 2));
        return true;
    }
    slot_t slot;
    if (!pick_slot(&survey->nodes, &slot)) return false;
    value_set(slot_value(slot), "children", generate_children(survey, 2));
    return true;
}

static bool mutate_expression(survey_t *survey)
{
    slot_t slot;
    if (survey->expressions.count && random_percent(60)) {
        pick_slot(&survey->expressions, &slot);
        slot.container->items[slot.index] = generate_expression(survey, 0);
        return true;
    }
    if (!pick_slot(&survey->nodes, &slot)) return false;
    static const char *const KEYS[] = { "width", "height", "value", "hidden", "disabled", "min", "max", "text" };
    value_set(slot_value(slot), PICK(KEYS), generate_wrapped("expr", generate_expression(survey, 0)));
    return true;
}

/* A node made a component of the document and replaced by an instance of it, or another instance added. */
static bool mutate_component(survey_t *survey)
{
    slot_t slot;
    if (!pick_slot(&survey->nodes, &slot) || survey->root->kind != VALUE_OBJECT) return false;
    value_t *components = value_member(survey->root, "components");
    if (!components || components->kind != VALUE_OBJECT) {
        components = value_new(VALUE_OBJECT);
        value_set(survey->root, "components", components);
    }
    char name[24];
    snprintf(name, sizeof name, "part%u", (unsigned) random_below(1000));
    value_t *definition = generate_wrapped("root", value_copy(slot_value(slot)));
    if (random_percent(40))
        value_set(definition, "params", generate_wrapped(generate_name(survey), generate_edge_number()));
    value_set(components, arena_text(name, strlen(name)), definition);
    value_t *instance = generate_wrapped("type", value_text(VALUE_STRING, name));
    value_append(instance, "id", value_text(VALUE_STRING, random_percent(90) ? "c1" : "a_very_long_instance_id"));
    slot.container->items[slot.index] = instance;
    return true;
}

/* A string's bytes through libFuzzer's own mutation, escaped back into a JSON string. */
static bool mutate_string_bytes(survey_t *survey)
{
    slot_t slot;
    if (!pick_slot(&survey->values, &slot) || slot_value(slot)->kind != VALUE_STRING) return false;
    value_t *string = slot_value(slot);
    size_t capacity = string->length * 2 + 32;
    uint8_t *raw = arena_allocate(capacity);
    memcpy(raw, string->text, string->length);
    size_t length = LLVMFuzzerMutate(raw, string->length, capacity);
    char *escaped = arena_allocate(length * 6 + 1);
    size_t out = 0;
    for (size_t index = 0; index < length; index++) {
        uint8_t byte = raw[index];
        bool kept_escape = byte == '\\' && index + 1 < length && raw[index + 1]
                           && strchr("\"\\/bfnrtu", raw[index + 1]);
        if (kept_escape) {
            escaped[out++] = (char) byte;
            escaped[out++] = (char) raw[++index];
        } else if (byte < 0x20) {
            out += (size_t) sprintf(escaped + out, "\\u%04x", byte);
        } else {
            if (byte == '"' || byte == '\\') escaped[out++] = '\\';
            escaped[out++] = (char) byte;
        }
    }
    escaped[out] = 0;
    value_t *mutated = value_new(VALUE_STRING);
    mutated->text = escaped;
    mutated->length = out;
    slot.container->items[slot.index] = mutated;
    return true;
}

static const mutation_t DOCUMENT_MUTATIONS[] = {
    mutate_value, mutate_value, mutate_value, mutate_add_member, mutate_add_member, mutate_remove_member,
    mutate_duplicate_member, mutate_retype, mutate_delete_node, mutate_copy_node, mutate_swap_nodes,
    mutate_nest_node, mutate_move_node, mutate_add_child, mutate_expression, mutate_expression, mutate_component,
    mutate_string_bytes,
};

static void mutate_document(value_t *root)
{
    survey_t survey;
    for (size_t count = 1 + random_below(3); count; count--) {
        survey_document(&survey, root);
        for (int attempt = 0; attempt < 8 && !PICK(DOCUMENT_MUTATIONS)(&survey); attempt++) {
        }
    }
}

/* ------------------------------------------------------------------- state -- */

typedef struct {
    const char *text[MAX_PARTS + 1];
    size_t length[MAX_PARTS + 1];
    size_t count;
} parts_t;

static void parts_split(parts_t *parts, const uint8_t *data, size_t size)
{
    parts->count = 0;
    size_t start = 0;
    for (size_t index = 0; index <= size && parts->count <= MAX_PARTS; index++)
        if (index == size || !data[index]) {
            parts->text[parts->count] = (const char *) data + start;
            parts->length[parts->count++] = index - start;
            start = index + 1;
        }
}

static size_t parts_join(const parts_t *parts, uint8_t *out, size_t capacity)
{
    writer_t writer = { out, 0, capacity };
    for (size_t index = 0; index < parts->count; index++) {
        if (index) write_bytes(&writer, "\0", 1);
        write_bytes(&writer, parts->text[index], parts->length[index]);
    }
    return writer.length <= capacity ? writer.length : 0;
}

static const char *value_render(const value_t *value, size_t *length)
{
    writer_t writer = { NULL, 0, 0 };
    write_value(&writer, value);   /* measured, then written */
    writer.out = arena_allocate(writer.length + 1);
    writer.capacity = writer.length;
    writer.length = 0;
    write_value(&writer, value);
    *length = writer.length;
    return (const char *) writer.out;
}

/* A state value of any shape a patch may carry: numbers at their edges, text, flags, lists, objects, null. */
static value_t *generate_state_value(const survey_t *survey)
{
    switch (random_below(7)) {
    case 0: return value_new(VALUE_NULL);
    case 1: return value_new(random_percent(50) ? VALUE_TRUE : VALUE_FALSE);
    case 2: return generate_text(survey, 0);
    case 3: {
        value_t *list = generate_vector(random_percent(10) ? 70 + random_below(200) : random_below(8), true);
        if (random_percent(30) && list->count) list->items[0] = generate_wrapped("label", generate_text(survey, 0));
        return list;
    }
    case 4: return generate_wrapped(generate_name(survey), generate_edge_number());
    default: return random_percent(70) ? value_number((double) random_below(201) - 50) : generate_edge_number();
    }
}

/* A list an `each` walks: items with the fields templates read, empty, short, or past a virtual list's window. */
static value_t *generate_state_list(const survey_t *survey)
{
    value_t *list = value_new(VALUE_ARRAY);
    size_t count = PICK(((const size_t[]) { 0, 1, 2, 3, 5, 8, 12, 40, 120, 300 }));
    for (size_t index = 0; index < count; index++) {
        value_t *item = value_new(VALUE_OBJECT);
        char name[24];
        snprintf(name, sizeof name, "item %zu", index);
        value_append(item, "name", value_text(VALUE_STRING, name));
        value_append(item, "label", value_text(VALUE_STRING, name));
        value_append(item, "value", value_number((double) random_below(101)));
        if (random_percent(30)) value_append(item, generate_name(survey), generate_state_value(survey));
        value_append(list, NULL, item);
    }
    return list;
}

/* A value for `name` of the kind the document reads it as, mostly; any shape otherwise. */
static value_t *generate_state_for(const survey_t *survey, const char *name)
{
    read_kind_t kind = READ_ANY;
    for (size_t index = 0; index < survey->name_count; index++)
        if (!strcmp(survey->names[index], name)) kind = survey->name_kinds[index];
    if (random_percent(20)) kind = READ_ANY;
    switch (kind) {
    case READ_NUMBER:
        return random_percent(70) ? value_number((double) random_below(201) - 50) : generate_edge_number();
    case READ_TEXT: return generate_text(survey, 0);
    case READ_FLAG: return value_new(random_percent(50) ? VALUE_TRUE : VALUE_FALSE);
    case READ_LIST: return generate_state_list(survey);
    default: return generate_state_value(survey);
    }
}

static value_t *generate_patch(const survey_t *survey)
{
    value_t *patch = value_new(VALUE_OBJECT);
    for (size_t count = 1 + random_below(4); count; count--) {
        const char *name = generate_name(survey);
        if (*name == '/') name++;
        value_set(patch, name, generate_state_for(survey, name));
    }
    return patch;
}

/* One state part changed: a member retyped, added or dropped, or the part's bytes mutated as libFuzzer would. */
static void mutate_state_part(parts_t *parts, const survey_t *survey, size_t part)
{
    value_t *patch = parse_document(parts->text[part], parts->length[part]);
    if (!patch || patch->kind != VALUE_OBJECT || random_percent(15)) {
        patch = random_percent(80) ? generate_patch(survey) : generate_state_value(survey);
    } else if (patch->count && random_percent(25)) {
        value_remove(patch, random_below(patch->count));
    } else if (patch->count && random_percent(60)) {
        size_t member = random_below(patch->count);
        patch->items[member] = generate_state_for(survey, patch->keys[member]);
    } else {
        const char *name = generate_name(survey);
        value_set(patch, name, generate_state_for(survey, name));
    }
    parts->text[part] = value_render(patch, &parts->length[part]);
}

#if defined(FUZZ_TARGET_STATE) || defined(FUZZ_TARGET_SEQ)
/* A part inserted at `at`, the rest moved up; false when the parts are full. */
static bool parts_insert(parts_t *parts, size_t at, const char *text, size_t length)
{
    if (parts->count >= MAX_PARTS) return false;
    memmove(parts->text + at + 1, parts->text + at, (parts->count - at) * sizeof parts->text[0]);
    memmove(parts->length + at + 1, parts->length + at, (parts->count - at) * sizeof parts->length[0]);
    parts->count++;
    parts->text[at] = text;
    parts->length[at] = length;
    return true;
}

static void parts_remove(parts_t *parts, size_t at)
{
    memmove(parts->text + at, parts->text + at + 1, (parts->count - at - 1) * sizeof parts->text[0]);
    memmove(parts->length + at, parts->length + at + 1, (parts->count - at - 1) * sizeof parts->length[0]);
    parts->count--;
}

#endif

#if defined(FUZZ_TARGET_STATE)
static void mutate_parts(parts_t *parts, const survey_t *survey)
{
    size_t choice = random_below(6);
    if (choice <= 1 && parts->count < MAX_PARTS) {   /* a new patch, anywhere after the document */
        size_t length;
        const char *text = value_render(generate_patch(survey), &length);
        parts_insert(parts, 1 + random_below(parts->count), text, length);
    } else if (choice == 2 && parts->count > 1) {   /* one dropped */
        parts_remove(parts, 1 + random_below(parts->count - 1));
    } else if (parts->count > 1) {
        mutate_state_part(parts, survey, 1 + random_below(parts->count - 1));
    } else {
        parts->text[1] = value_render(generate_patch(survey), &parts->length[1]);
        parts->count = 2;
    }
}
#endif

/* ------------------------------------------------------------------ script -- */

#if defined(FUZZ_TARGET_SEQ)
#define SCRIPT_FIRST 2   /* parts 0 and 1: the document and its state */

static const char *const KEY_ROLES[] = { "NEXT", "PREV", "JUMP_NEXT", "JUMP_PREV", "ACT", "BACK", "HOME", "UP",
                                         "DOWN", "LEFT", "RIGHT" };

/* A gesture's target: a node id of this document, the n-th touchable widget, or a point in thousandths. */
static void write_target(const survey_t *survey, writer_t *writer)
{
    char text[40];
    size_t choice = random_below(100);
    if (survey->id_count && choice < 55) {
        const char *id = survey->ids[random_below(survey->id_count)];
        write_bytes(writer, id, strlen(id));
        return;
    }
    if (choice < 85) snprintf(text, sizeof text, "#%u", (unsigned) random_below(random_percent(80) ? 12 : 300));
    else snprintf(text, sizeof text, "@%u,%u", (unsigned) random_below(1000), (unsigned) random_below(1000));
    write_bytes(writer, text, strlen(text));
}

static unsigned generate_ms(void)
{
    return (unsigned) PICK(((const unsigned[]) { 16, 50, 120, 250, 400, 600, 1000, 2000, 3500, 6000, 10000 }));
}

/* A stamped message: the patch with `~o`, `~n` and sometimes a key's own stamp in `~s`, counters at their wrap. */
static void write_shared(const survey_t *survey, writer_t *writer)
{
    value_t *message = generate_patch(survey);
    char origin[2] = { PICK(((const char[]) { 'h', 'p', 'm', 'e', 'x' })), 0 };
    static const double COUNTERS[] = { 0, 1, 2, 7, 100, 32767, 32768, 65534, 65535, 65536, -1 };
    double counter = random_percent(60) ? COUNTERS[random_below(sizeof COUNTERS / sizeof COUNTERS[0])]
                                        : (double) random_below(70000);
    if (random_percent(90)) value_set(message, "~o", value_text(VALUE_STRING, origin));
    if (random_percent(90)) value_set(message, "~n", value_number(counter));
    if (random_percent(30) && message->count) {
        char stamp[16];
        snprintf(stamp, sizeof stamp, "%c%u", origin[0], (unsigned) random_below(70000));
        value_set(message, "~s", generate_wrapped(message->keys[0], value_text(VALUE_STRING, stamp)));
    }
    size_t length;
    const char *text = value_render(message, &length);
    write_bytes(writer, "shared ", 7);
    write_bytes(writer, text, length);
}

static void write_step(const survey_t *survey, writer_t *writer)
{
    char text[80];
    size_t length;
    size_t choice = random_below(100);
    if (choice < 20) {
        const char *patch = value_render(generate_patch(survey), &length);
        write_bytes(writer, patch, length);
    } else if (choice < 38) {
        write_bytes(writer, "tap ", 4);
        write_target(survey, writer);
    } else if (choice < 44) {
        write_bytes(writer, "hold ", 5);
        write_target(survey, writer);
        snprintf(text, sizeof text, " %u", random_percent(30) ? 11000 : generate_ms());
        write_bytes(writer, text, strlen(text));
    } else if (choice < 52) {
        write_bytes(writer, "drag ", 5);
        write_target(survey, writer);
        snprintf(text, sizeof text, " %d %d %u", (int) random_below(481) - 240, (int) random_below(481) - 240,
                 1 + (unsigned) random_below(12));
        write_bytes(writer, text, strlen(text));
    } else if (choice < 62) {
        snprintf(text, sizeof text, "key %s", PICK(KEY_ROLES));
        write_bytes(writer, text, strlen(text));
    } else if (choice < 65) {
        snprintf(text, sizeof text, "turn %d", (int) random_below(13) - 6);
        write_bytes(writer, text, strlen(text));
    } else if (choice < 70) {
        snprintf(text, sizeof text, "type %s", PICK(((const char *const[]) { "a", "ab1", "Hello", "0", "-12.5", "\n",
                                                                               "zzzzzzzzzzzzzzzzzzzz", "a@b.c" })));
        write_bytes(writer, text, strlen(text));
    } else if (choice < 80) {
        snprintf(text, sizeof text, "time %u", generate_ms());
        write_bytes(writer, text, strlen(text));
    } else if (choice < 83) {
        const char *patch = value_render(generate_patch(survey), &length);
        write_bytes(writer, "values ", 7);
        write_bytes(writer, patch, length);
    } else if (choice < 88) {
        write_shared(survey, writer);
    } else {
        const char *word = PICK(((const char *const[]) { "echo", "echo", "swipe left", "swipe right", "swipe up",
                                                         "back", "keyback", "reload", "reload", "unload" }));
        write_bytes(writer, word, strlen(word));
    }
}

static const char *generate_step(const survey_t *survey, size_t *length)
{
    writer_t writer = { NULL, 0, 0 };
    uint64_t saved = s_random;
    write_step(survey, &writer);   /* measured, then written from the same draws */
    s_random = saved;
    writer.out = arena_allocate(writer.length + 1);
    writer.capacity = writer.length;
    writer.length = 0;
    write_step(survey, &writer);
    *length = writer.length;
    return (const char *) writer.out;
}

/* A gesture step aimed elsewhere, or its times and distances drawn again: the same kind of step either way. */
static bool step_varied(parts_t *parts, const survey_t *survey, size_t at)
{
    static const char *const AIMED[] = { "tap ", "hold ", "drag " };
    const char *text = parts->text[at];
    for (size_t kind = 0; kind < sizeof AIMED / sizeof AIMED[0]; kind++) {
        size_t word = strlen(AIMED[kind]);
        if (parts->length[at] < word || memcmp(text, AIMED[kind], word)) continue;
        for (int attempt = 0; attempt < 16; attempt++) {
            size_t length;
            const char *made = generate_step(survey, &length);
            if (length < word || memcmp(made, AIMED[kind], word)) continue;
            parts->text[at] = made;
            parts->length[at] = length;
            return true;
        }
    }
    if (parts->length[at] && text[0] == '{') {
        mutate_state_part(parts, survey, at);
        return true;
    }
    return false;
}

static void mutate_script(parts_t *parts, const survey_t *survey)
{
    size_t steps = parts->count - SCRIPT_FIRST, length;
    size_t at = SCRIPT_FIRST + random_below(steps), other = SCRIPT_FIRST + random_below(steps);
    switch (steps ? random_below(6) : 0) {
    case 0: {
        const char *text = generate_step(survey, &length);
        parts_insert(parts, SCRIPT_FIRST + random_below(steps + 1), text, length);
        return;
    }
    case 1: parts_remove(parts, at); return;
    case 2: {   /* two swapped */
        const char *text = parts->text[at];
        length = parts->length[at];
        parts->text[at] = parts->text[other];
        parts->length[at] = parts->length[other];
        parts->text[other] = text;
        parts->length[other] = length;
        return;
    }
    case 3: parts_insert(parts, other, parts->text[at], parts->length[at]); return;
    default:
        if (!step_varied(parts, survey, at)) parts->text[at] = generate_step(survey, &parts->length[at]);
    }
}
#endif

/* ------------------------------------------------------------------ entry -- */

/* The document part rewritten; false when it does not parse or no longer fits `capacity`. */
static bool rewrite_document(parts_t *parts, size_t capacity, value_t *(*change)(value_t *))
{
    value_t *root = parse_document(parts->text[0], parts->length[0]);
    if (!root) return false;
    root = change(root);
    size_t length;
    const char *text = value_render(root, &length);
    if (length > capacity) return false;
    parts->text[0] = text;
    parts->length[0] = length;
    return true;
}

static value_t *document_mutated(value_t *root)
{
    mutate_document(root);
    return root;
}

#if defined(FUZZ_TARGET_DOC)
#define DOCUMENT_PERCENT 85   /* else the state it loads with */
#define OWN_PARTS 1           /* parts a crossing keeps of its own: the rest may come from the other input */
#elif defined(FUZZ_TARGET_STATE)
#define DOCUMENT_PERCENT 40
#define OWN_PARTS 1
#elif defined(FUZZ_TARGET_PATCHPERF)
#define DOCUMENT_PERCENT 30
#define OWN_PARTS 2           /* the document and its state; a crossing takes the other's patch */
#else
#define DOCUMENT_PERCENT 35   /* else the state, or the script */
#define OWN_PARTS 2
#endif

#if defined(FUZZ_TARGET_PATCHPERF)
/* patchperf's patch, part 2: its one key given another value of the kind the document reads, or another key. */
static void mutate_one_key_patch(parts_t *parts, const survey_t *survey)
{
    value_t *patch = parse_document(parts->text[2], parts->length[2]);
    const char *name = patch && patch->kind == VALUE_OBJECT && patch->count == 1 && random_percent(60)
                       ? patch->keys[0] : generate_name(survey);
    if (*name == '/') name++;
    value_t *fresh = value_new(VALUE_OBJECT);
    value_set(fresh, name, generate_state_for(survey, name));
    parts->text[2] = value_render(fresh, &parts->length[2]);
}
#endif

/* What follows the document changed: the state it loads with (doc), its patches (state), its state or script (seq). */
static void mutate_after_document(parts_t *parts, const survey_t *survey)
{
#if defined(FUZZ_TARGET_STATE)
    mutate_parts(parts, survey);
#elif defined(FUZZ_TARGET_PATCHPERF)
    if (random_percent(25)) mutate_state_part(parts, survey, 1);
    else mutate_one_key_patch(parts, survey);
#else
#if defined(FUZZ_TARGET_SEQ)
    if (random_percent(75)) {
        for (size_t count = 1 + random_below(3); count; count--) mutate_script(parts, survey);
        return;
    }
#endif
    if (parts->count < 2) {
        parts->text[1] = value_render(generate_patch(survey), &parts->length[1]);
        parts->count = 2;
    } else {
        mutate_state_part(parts, survey, 1);
    }
#endif
}

static size_t mutate_structured(uint8_t *data, size_t size, size_t max_size)
{
    parts_t parts;
    parts_split(&parts, data, size);
#if defined(FUZZ_TARGET_DOC)
    if (parts.count > 2) parts.count = 2;   /* the doc target reads a document and the state it loads with */
#elif defined(FUZZ_TARGET_SEQ)
    if (parts.count < 2) {
        parts.text[1] = "";
        parts.length[1] = 0;
        parts.count = 2;
    }
#elif defined(FUZZ_TARGET_PATCHPERF)
    for (; parts.count < 3; parts.count++) {   /* a state and a patch, empty until mutated */
        parts.text[parts.count] = "{}";
        parts.length[parts.count] = 2;
    }
    parts.count = 3;
#endif
    bool document = random_percent(DOCUMENT_PERCENT);
    if (document && !rewrite_document(&parts, max_size, document_mutated)) return 0;
    if (!document || random_percent(30)) {
        value_t *root = parse_document(parts.text[0], parts.length[0]);
        if (!root) return 0;
        survey_t survey;
        survey_document(&survey, root);
        mutate_after_document(&parts, &survey);
    }
    uint8_t *joined = arena_allocate(max_size);
    size_t length = parts_join(&parts, joined, max_size);
    if (length) memcpy(data, joined, length);
    return length;
}

/* @req CI-32 */
size_t LLVMFuzzerCustomMutator(uint8_t *data, size_t size, size_t max_size, unsigned int seed)   // namecheck: ok libFuzzer's hook
{
    s_random = seed;
    if (random_percent(BYTES_PERCENT)) return LLVMFuzzerMutate(data, size, max_size);
    size_t length = mutate_structured(data, size, max_size);
    arena_release();
    return length ? length : LLVMFuzzerMutate(data, size, max_size);
}

/* ------------------------------------------------------------- crossing -- */

static const value_t *s_donor;

/* A node, the components or a top-level member of the other document, carried into this one. */
static value_t *document_crossed(value_t *root)
{
    survey_t own, donor;
    survey_document(&own, root);
    survey_document(&donor, (value_t *) s_donor);
    slot_t slot;
    size_t choice = random_below(4);
    if (choice == 0 && own.child_list_count && pick_slot(&donor.nodes, &slot)) {
        value_t *target = own.child_lists[random_below(own.child_list_count)];
        value_insert(target, random_below(target->count + 1), NULL, value_copy(slot_value(slot)));
    } else if (choice == 1 && pick_slot(&own.nodes, &slot) && donor.nodes.count) {
        slot.container->items[slot.index] = value_copy(slot_value(donor.nodes.slots[random_below(donor.nodes.count)]));
    } else if (s_donor->kind == VALUE_OBJECT && s_donor->count && root->kind == VALUE_OBJECT) {
        static const char *const SHARED[] = { "components", "use", "classes", "globals", "shared", "layers", "on" };
        const char *key = PICK(SHARED);
        value_t *member = value_member(s_donor, key);
        size_t at = random_below(s_donor->count);
        if (member) value_set(root, key, value_copy(member));
        else value_set(root, s_donor->keys[at], value_copy(s_donor->items[at]));
    }
    return root;
}

/* @req CI-32 */
size_t LLVMFuzzerCustomCrossOver(const uint8_t *first, size_t first_size, const uint8_t *second, size_t second_size,   // namecheck: ok libFuzzer's hook
                                 uint8_t *out, size_t max_out_size, unsigned int seed)
{
    s_random = seed;
    parts_t own, other;
    parts_split(&own, first, first_size);
    parts_split(&other, second, second_size);
    bool crossed = false;
#if defined(FUZZ_TARGET_DOC)
    if (own.count > 2) own.count = 2;
#else
    if (own.count >= OWN_PARTS && other.count > OWN_PARTS && random_percent(30)) {   /* the other's patches or script */
        memcpy(own.text + OWN_PARTS, other.text + OWN_PARTS, (other.count - OWN_PARTS) * sizeof own.text[0]);
        memcpy(own.length + OWN_PARTS, other.length + OWN_PARTS, (other.count - OWN_PARTS) * sizeof own.length[0]);
        own.count = other.count;
        crossed = true;
    }
#endif
    s_donor = crossed ? NULL : parse_document(other.text[0], other.length[0]);
    if (s_donor) crossed = rewrite_document(&own, max_out_size, document_crossed);
    size_t length = crossed ? parts_join(&own, out, max_out_size) : 0;
    arena_release();
    return length;
}
