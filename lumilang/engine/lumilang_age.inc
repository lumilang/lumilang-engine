#pragma once
/* A linked picture's age, `<key>.secondsSinceUpdate`: whole seconds since the link the state key `<key>` holds last
 * brought a frame or an "unchanged" answer, -1 before the first. Kept for the keys the document reads, up to AGE_KEYS,
 * and read as a device key; the host only reports answers (lumilang_image_put(), lumilang_image_unchanged()). A part of
 * lumilang.c. @req PLG-95 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define AGE_SUFFIX ".secondsSinceUpdate"
#define AGE_SUFFIX_LENGTH (sizeof AGE_SUFFIX - 1)
#define AGE_KEYS 8
#define AGE_NAME 52            /* a key of 32 bytes, the suffix and the NUL */
#define AGE_CHECK_MS 5000u     /* a link no node fetches is asked for once its last answer is this old */
#define AGE_CHECK_BOX 16       /* the side of the frame a check asks for, and drops */
#define AGE_CHECK_SLOT 0x80000000u   /* a check's slot id, over its link's hash; a node's ids count up from 1 */
#define AGE_UNSHOWN (-2)

typedef struct {
    char name[AGE_NAME];   /* `<key>.secondsSinceUpdate` */
    uint32_t at;           /* lv_tick_get() at the last answer */
    int32_t shown;         /* what the device keys hold */
    bool seen, read;       /* answered once; read by the document up */
} age_t;
static age_t *s_ages;           /* AGE_KEYS of them, made at the first read */
static void (*s_age_wake)(void);   /* has lumilang.c's age_tick() run next: the publishing is above this part */

static bool age_is(const char *name, unsigned len)
{
    return len > AGE_SUFFIX_LENGTH && !memcmp(name + len - AGE_SUFFIX_LENGTH, AGE_SUFFIX, AGE_SUFFIX_LENGTH);
}

/* The document read `name`, which ends in the suffix and no device key holds yet: kept, and published at the next tick.
 * A ninth key, a long one or one JSON would have to escape has no age. */
/* @cost O(AGE_KEYS) per first read */
static void age_read(const char *name, unsigned len)
{
    if (!LUMILANG_IMAGE_PICTURES || !age_is(name, len) || len >= AGE_NAME || memchr(name, '"', len) || memchr(name, '\\', len)) return;
    if (!s_ages) {
        if (!(s_ages = lumilang_malloc(AGE_KEYS * sizeof *s_ages))) return;
        memset(s_ages, 0, AGE_KEYS * sizeof *s_ages);
    }
    age_t *age = NULL;
    for (age_t *at = s_ages; at < s_ages + AGE_KEYS; at++) {
        if (strlen(at->name) == len && !memcmp(at->name, name, len)) {
            age = at;
            break;
        }
        if (!age && !at->read) age = at;
    }
    if (!age) return;
    if (strlen(age->name) != len || memcmp(age->name, name, len)) {
        memcpy(age->name, name, len);
        age->name[len] = '\0';
        age->seen = false;
    } else if (age->read) return;
    age->read = true;
    age->shown = AGE_UNSHOWN;
    if (s_age_wake) s_age_wake();
}

/* A document going: none of its keys is read until the next one reads it; what each link last answered is kept. */
/* @cost O(AGE_KEYS) per document */
static void age_forget(void)
{
    for (age_t *age = s_ages; age && age < s_ages + AGE_KEYS; age++) age->read = false;
}

/* The published ages as members of the device keys' text at `out`, after `at` bytes of it; `out` NULL: their most bytes. */
/* @cost O(AGE_KEYS) per parse */
static size_t age_members(char *out, size_t room, size_t at)
{
    size_t start = at;
    for (const age_t *age = s_ages; age && age < s_ages + AGE_KEYS; age++) {
        if (!age->read || age->shown == AGE_UNSHOWN) continue;
        if (!out) at += AGE_NAME + 16;
        else at += (size_t) snprintf(out + at, room - at, "%s\"%s\":%d", at > 1 ? "," : "", age->name, (int) age->shown);
    }
    return at - start;
}
