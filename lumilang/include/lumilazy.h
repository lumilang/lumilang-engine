/* lumilazy - a split bundle (`lumilangpack pack --screens`) built a screen at a time: the head, then each screen's piece
 * when a build reaches its node, joined into the head's text and adopted keeping the local state; the least recently
 * reached dropped past a budget. A piece that fails is counted, logged and left out. Off joins everything.
 * research/lumilang-bundles-2026-10/DESIGN.md section E. UI task only. @req FMT-15 */
#ifndef LUMILAZY_H
#define LUMILAZY_H

#include <stdbool.h>
#include <stdint.h>

#include "lumilang.h"
#include "lumibundle.h"

typedef struct {
    bool lazy;          /* false: every screen at once, as the unsplit document */
    uint32_t budget;    /* bytes of screen text kept besides the head and the screens up; 0 keeps every one read */
} lumilazy_config_t;

typedef struct {
    uint32_t joins;       /* documents adopted: the first and every one grown or shrunk since */
    uint32_t pieces;      /* screen pieces read from the bundle */
    uint32_t failed;      /* pieces refused (read, decode or parse); each logged once, never retried */
    uint32_t evicted;     /* screens dropped under the budget */
    uint32_t text_bytes;  /* the text the last join parsed */
    uint32_t resident;    /* screens in the document up */
} lumilazy_stats_t;

/* `b` (opened by the caller, outliving the screen) built as configured. LUMILANG_ERR_NOT_SUPPORTED when the bundle
 * holds no split document; otherwise lumilang_load()'s result for the first join. */
lumilang_err_t lumilazy_load(const lumibundle_t *b, const char *state_json, const lumilazy_config_t *config,
                       lumilang_report_t *report);
/* What the split document up has done; zeros when none is. */
void lumilazy_stats(lumilazy_stats_t *out);
/* Forget the bundle: a later build reaches no screen of it. The screen up stays. */
void lumilazy_close(void);

#endif
