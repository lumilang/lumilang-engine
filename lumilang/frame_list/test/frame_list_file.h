/* @req CAP-15 The frame list of each frame render_harness draws, as a file a test page or the OpenGL ES host reads (build.py --frame-list). */
#ifndef FRAME_LIST_FILE_INCLUDED
#define FRAME_LIST_FILE_INCLUDED

/* Starts the list on the default display: $FRAME_LIST_TAKE what it takes (all; 0: the CPU draws the frame), $FRAME_LIST_OUT the
 * directory, $FRAME_LIST_EVERY keeps every such frame beside last.list, $FRAME_LIST_GLYPH_ROWS a smaller glyph store. */
void frame_list_recorded(void);

#endif
