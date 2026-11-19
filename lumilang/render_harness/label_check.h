/* @req DES-4 */
/* The label check: texts judged on three redraws of one settled frame. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Redraws `frame` (width x height RGB888, the harness's live buffer) three times, writes a header line and one JSON line a text to PICTURE_PATH.labels.json, and leaves `frame` as drawn. False: no file or no memory. */
bool label_check_to_file(uint8_t *frame, int width, int height, const char *picture_path);

/* The harness's flush calls this before it copies a band: texts still queued for last are drawn into it. */
void label_check_late(void);

