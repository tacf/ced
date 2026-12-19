#ifndef FUI_WIDGETS_H
#define FUI_WIDGETS_H

#include "ui.h"

/* Standard widgets. All are heap allocated and freed with fui_destroy. */

/* One line of text. Unset color and size use the theme. */
FuiWidget *fui_label(const char *text); /* copies text */
/* Text is read from the callback every measure and draw */
FuiWidget *fui_label_dynamic(const char *(*text)(void *user), void *user);
/* Setters return the widget for chaining */
FuiWidget *fui_label_color(FuiWidget *label, FuiColor c);
FuiWidget *fui_label_size(FuiWidget *label, float size);
void fui_label_set_text(FuiWidget *label, const char *text);

/* Clickable box with a caption, fires on left release inside */
typedef void (*FuiButtonFn)(FuiWidget *button, void *user);
FuiWidget *fui_button(const char *text, FuiButtonFn on_click, void *user);
FuiWidget *fui_button_min_size(FuiWidget *button, float w, float h);
void fui_button_set_text(FuiWidget *button, const char *text);

/* Fixed size rounded rectangle. Unset colors use the theme. */
FuiWidget *fui_rect(float w, float h, float radius);
FuiWidget *fui_circle(float diameter);
FuiWidget *fui_shape_fill(FuiWidget *shape, FuiColor c);
FuiWidget *fui_shape_border(FuiWidget *shape, float width, FuiColor c);

/* Empty block */
FuiWidget *fui_spacer(float w, float h);

/* Custom drawing clipped to bounds. w or h 0 fills the available space. */
typedef void (*FuiCanvasFn)(FuiContext *c, WorkspaceRect bounds, void *user);
FuiWidget *fui_canvas(float w, float h, FuiCanvasFn draw, void *user);

/* Cross axis placement of stack children */
typedef enum { FUI_ALIGN_START, FUI_ALIGN_CENTER, FUI_ALIGN_END, FUI_ALIGN_STRETCH } FuiAlign;

/* Column or row of children, owns them */
FuiWidget *fui_vstack(float spacing);
FuiWidget *fui_hstack(float spacing);
/* Returns stack, ignores NULL child */
FuiWidget *fui_stack_add(FuiWidget *stack, FuiWidget *child);
FuiWidget *fui_stack_padding(FuiWidget *stack, float p);
FuiWidget *fui_stack_align(FuiWidget *stack, FuiAlign a);

#endif
