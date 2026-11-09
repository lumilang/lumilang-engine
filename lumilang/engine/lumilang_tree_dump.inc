/* POC, not for merge. The record path, dump: a screen's records written after the screen's own row of a dump.
 * Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* --------------------------------------------------------------------------------------------------------- dump -- */

static const char *TREE_KIND_NAME[] = { "box", "row", "col", "spacer", "label", "button", "image", "slider", "shapes", "bar" };

/* Every record as one node of --dump's flat array, after the screen's own row (lumilang_dump.c's dump_node_json()): the
 * fields a layout or hit comparison reads; the rest of a widget's row is not kept by a record. */
/* @cost O(nodes x len) per dump; nodes <= TREE_MAX, len <= LUMILANG_TEXT_MAX, a record's text escaped */
static void tree_dump_json(FILE *out, int screen, int *count)
{
    if (!tree_active()) return;
    ctx_t c = tree_ctx();
    int base = *count;
    for (uint16_t i = 0; i < s_tree.count; i++) {
        const tree_node_t *r = &s_tree.n[i];
        lumiv_t node = lumiv_at_scope(s_doc_owned, r->node, r->scope);
        char name[64] = "", text[LUMILANG_TEXT_MAX] = "";
        lumiv_t id = P(&c, node, LUMIK_ID);
        if (lumiv_is_str(id)) lumilang_json_escape(name, sizeof name, lumiv_text(id, text, sizeof text));
        lumilang_json_escape(text, sizeof text, r->text ? r->text : "");
        int parent = r->parent == TREE_NONE ? screen : base + r->parent;
        fprintf(out, ",{\"parent\":%d,\"name\":\"%s\",\"type\":\"%s\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"cx\":%d,\"cy\":%d,"
                     "\"text\":\"%s\",\"hidden\":%s,\"clickable\":%s,\"enabled\":%s,\"scroll\":\"%s\",\"record\":true}",
                parent, name, TREE_KIND_NAME[r->kind], r->x, r->y, r->w, r->h, r->x + (r->w - 1) / 2, r->y + (r->h - 1) / 2, text,
                tree_shown(r) ? "false" : "true", tree_takes_press(r) ? "true" : "false", (r->state & TST_DISABLED) ? "false" : "true",
                (r->flags & TF_SCROLL_X) ? "x" : (r->flags & TF_SCROLL_Y) ? "y" : "");
        (*count)++;
    }
}
