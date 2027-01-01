/* @req WEB-140
 * What host_render.c and the view layer reach for that the web build has no runtime behind: the plugin runtime's view
 * buffers and the screen bundle of the panel (the same stubs the plugin simulator's build uses, whose
 * plugin-only half (the hp_* hooks) the driver leaves out under LUMILANG_WEB).
 *
 * A document render is the whole of this build: nothing keeps a view between calls and no bundle is carried. If a
 * run reaches one of these it has been given something this build cannot honour, and saying so beats a linker error
 * nobody can read or a silent empty screen.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "lumibundle.h"
#include "plug_doc_types.h"

/* No plugin runs here, so no view buffer and no kept view exist. */
const char plug_view_keep[] = "";
const char plug_view_doc[] = "";
const char plug_view_boot[] = "";
void plug_set_doc_ops(const plug_doc_ops_t *ops) { (void) ops; }
plug_doc_t *plug_view_take(void) { return NULL; }
const char plug_state_doc[] = "";
plug_doc_t *plug_state_take(void) { return NULL; }

/* A document sent as a bundle (FMT-34) would ask for its inflate; the panel's screen bundle is not in this build. */
const lumibundle_ops_t *lumibundle_port_ops(void)
{
    fprintf(stderr, "wasmsim: the panel's screen bundle is not in this build; a document render reads none of it\n");
    exit(3);
}

const lumibundle_ops_t *lumibundle_port_ops_in(void *(*take)(size_t), void (*give)(void *))
{
    (void) take, (void) give;
    return lumibundle_port_ops();
}
