/* POC, not for merge. The record path, what the cover asks before a tree is chosen so that a layout outside the
 * records still finds its elements: the ends of a document's routes. Included by lumilang_tree.inc ahead of the cover. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------- a route's ends -- */

/* Whether an end of `route` names the element `name`: the end less its port ends with the name. A component's scope
 * puts its prefix before both, so a longer name with this ending counts too: the safe side. */
static bool tree_route_names(lumiv_t route, const char *name, unsigned length)
{
    static const unsigned char ENDS[] = { LUMIK_FROM, LUMIK_TO };
    for (unsigned end = 0; end < sizeof ENDS; end++) {
        lumiv_t value = lumiv_get(route, ENDS[end]);
        unsigned end_length = 0;
        const char *text = lumiv_is_str(value) ? lumiv_span(value, &end_length) : NULL;
        if (!text) continue;
        route_end_side(text, &end_length);
        if (end_length >= length && !memcmp(text + end_length - length, name, length)) return true;
    }
    return false;
}

/* Whether a route of the document ends at an element with this id. route_anchor() finds an end among the objects, so
 * such an element keeps its object; doc_routes() answers first for the documents that draw none. */
/* @cost O(nodes) per id asked in a document that draws a route; nodes <= 65535, one key read each; bounded: luminode_step walks the document once */
static bool tree_route_ends_at(const luminode_doc_t *doc, lumiv_t id)
{
    unsigned length = 0;
    const char *name = lumiv_is_str(id) ? lumiv_span(id, &length) : NULL;
    if (!name || !length || !doc_routes(doc)) return false;
    for (uint16_t handle = 1; handle < doc->n; handle = luminode_step(doc, handle))
        if (luminode_key(doc, handle) == LUMIK_ROUTE && tree_route_names(lumiv_of(doc, handle), name, length)) return true;
    return false;
}
