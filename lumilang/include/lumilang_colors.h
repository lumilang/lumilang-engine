#pragma once
/* LumiLang's colour group: the theme's tokens for what the core draws outside a document, and a retheme. The token model itself is lumilang_theme.h. Optional beside lumilang.h. @req FMT-12 */
#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"
#include "lumilang_theme.h"

/* A theme colour by name (or a `#rrggbb` literal), so the core's own screens follow the palette; an unknown name
 * resolves to `fg`. @req UI-3 @req UI-11 */
lv_color_t lumilang_token(const char *name);
/* Every colour a widget took from token i's `from[i]` becomes `to[i]`, in place; a screen where that is not exact is
 * built again from the retained document; true when it was. @req UI-61 */
bool lumilang_retheme(const uint32_t *from, const uint32_t *to, int n);
