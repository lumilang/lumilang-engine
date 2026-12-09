/* Text written as the JSON that LumiLang's parser takes (luminode.c): the one escape for text put into screen JSON. @req SEC-30 */
#pragma once
#include <stddef.h>

/* `text` into `output` as the body of a JSON string: `"`, `\` and control bytes escaped, a byte that starts no UTF-8
 * sequence written as `?`. Characters and escapes go whole into `room` bytes, the NUL included; returns the bytes of
 * `text` taken, so a caller with a longer text goes on from there. */
size_t lumilang_json_escape(char *output, size_t room, const char *text);
