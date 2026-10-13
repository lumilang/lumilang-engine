#pragma once
/* LumiLang's parsed-document group: a document or state parsed as it arrived (luminode.h's stream parser), loaded without
 * its text, and the PRO-7 stamps on shared keys. Optional beside lumilang.h. @req FMT-12 @req CAP-6 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "lumilang.h"
#include "luminode.h"

/* As lumilang_load(), for a tree parsed as it arrived - `fp` and `len` are its text's fingerprint and length, standing
 * in for the text. `doc` is taken: kept while it is on the glass, freed when refused or already up. */
lumilang_err_t lumilang_load_parsed(struct luminode_doc *doc, uint64_t fp, size_t len,
                              const char *state_json, lumilang_report_t *report);
/* As lumilang_load_into(), for a tree parsed as it arrived; `doc` is taken. */
lumilang_err_t lumilang_load_parsed_into(lv_obj_t *parent, struct luminode_doc *doc, uint64_t fp, size_t len,
                                   const char *state_json, lumilang_report_t *report);
/* As lumilang_load_into_local(), for a tree parsed as it arrived; `doc` is taken. @req SEC-20 */
lumilang_err_t lumilang_load_parsed_into_local(lv_obj_t *parent, struct luminode_doc *doc, uint64_t doc_fingerprint, size_t length,
                                          const char *state_json, lumilang_report_t *report);
/* The document up replaced by `doc`, a version of it grown or shrunk by lumilazy.h: its identity and local state kept,
 * `state_json` (lumilang_state_tree after giving a copy of lumilang_state_up()) not news to the local keys.
 * LUMILANG_ERR_INVALID_STATE when no document is up. `doc` is taken. @req FMT-15 */
lumilang_err_t lumilang_load_grown(struct luminode_doc *doc, size_t len, const char *state_json, lumilang_report_t *report);
/* The server state the document up was built with; NULL when none. Read only. */
const struct luminode_doc *lumilang_state_up(void);
/* While set, `reached` is told the id of every node in document scope a build builds (one not hidden); when it answers
 * true, `after` runs once that build is done, before the next frame. NULL clears both. */
void lumilang_reach_hook(bool (*reached)(const char *id, unsigned len), void (*after)(void));
/* A state parsed already: given here, then taken by the next entry point whose `state_json` is lumilang_state_tree, in
 * place of parsing text. A new one replaces (and frees) one not yet taken; NULL drops it. */
extern const char lumilang_state_tree[];
void lumilang_state_give(struct luminode_doc *state);
/* PRO-7, the stamp rule for the keys a document lists in `shared`. Whether a dn/ state or patch (a parsed object)
 * is to be applied: false for one naming a shared key older than this panel holds. Network task. */
bool lumilang_stamp_admit(const struct luminode_doc *msg);
/* The counter and origin ('p') an emit reporting `from` carries; 0 when `from` is no shared key. UI task. */
unsigned lumilang_stamp_emit(const char *from, char *origin);
