#ifndef FUI_RENDERER_H
#define FUI_RENDERER_H

#include "colors.h"
#include "workspace.h"

#include <stddef.h>

typedef struct Renderer Renderer;

/* Call once the sokol_app window exists (from the init callback). */
Renderer *renderer_create(const char *font_path);
void renderer_destroy(Renderer *g);
/* logical_w/h in logical pixels. dpi_scale maps them to framebuffer pixels. */
bool renderer_begin(Renderer *g, float logical_w, float logical_h, float dpi_scale, FuiColor clear_color);
bool renderer_end(Renderer *g);
/* Text raster scale: 0 follows dpi_scale, N > 0 uses N device pixels per logical pixel. */
void renderer_set_font_scale(Renderer *g, int n);

/* All coordinates and sizes below are in logical pixels. */
void renderer_rect(Renderer *g, WorkspaceRect r, float radius, float border, FuiColor fill, FuiColor stroke);
void renderer_circle(Renderer *g, WorkspaceRect r, float border, FuiColor fill, FuiColor stroke);
/* Anti aliased segment with round caps */
void renderer_line(Renderer *g, float x0, float y0, float x1, float y1, float width, FuiColor color);

/* Draws with the top-left of the line box at (x, y). size is the em size. */
void renderer_text(Renderer *g, float x, float y, const char *text, float size, FuiColor color);
/* Width and line height of a single line */
void renderer_measure(Renderer *g, const char *text, float size, float *w, float *h);
/* Writes text, or its longest prefix plus "..." fitting width, or "". Returns the length written. */
size_t renderer_ellipsize(Renderer *g, const char *text, float size, float width, char *out, size_t cap);

/* Clip stack. push intersects with the current clip, pop restores it. */
void renderer_push_clip(Renderer *g, WorkspaceRect r);
void renderer_pop_clip(Renderer *g);
/* Replace the current top of the clip stack */
void renderer_clip(Renderer *g, WorkspaceRect r);
/* Top of the clip stack in logical pixels */
WorkspaceRect renderer_current_clip(Renderer *g);

#endif
