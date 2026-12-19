#ifndef FUI_UI_H
#define FUI_UI_H

#include "renderer.h"
#include "theme.h"
#include "workspace.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float w, h;
} FuiSize;

typedef enum { FUI_EVENT_MOUSE_DOWN, FUI_EVENT_MOUSE_UP, FUI_EVENT_WHEEL, FUI_EVENT_KEY, FUI_EVENT_CHAR } FuiEventType;

typedef struct {
    FuiEventType type;
    float x, y; /* pointer position, logical pixels */
    int button; /* sapp_mousebutton */
    int clicks; /* consecutive click count for mouse down */
    float wheel_x, wheel_y;
    int key; /* sapp_keycode */
    bool repeat;
    uint32_t mods;      /* SAPP_MODIFIER_* bits */
    uint32_t codepoint; /* FUI_EVENT_CHAR */
} FuiEvent;

typedef struct FuiWidget FuiWidget;
typedef struct FuiContext FuiContext;

typedef struct {
    FuiSize (*measure)(FuiWidget *w, FuiContext *c, FuiSize max);      /* NULL returns {0,0} */
    void (*layout)(FuiWidget *w, FuiContext *c, WorkspaceRect bounds); /* NULL stores bounds */
    void (*draw)(FuiWidget *w, FuiContext *c);                         /* NULL draws nothing */
    bool (*handle)(FuiWidget *w, FuiContext *c, const FuiEvent *e);    /* NULL returns false */
    void (*destroy)(FuiWidget *w);                                     /* frees w and children, NULL means free(w) */
} FuiWidgetClass;

struct FuiWidget {
    const FuiWidgetClass *cls;
    WorkspaceRect bounds;
};

struct FuiContext {
    Renderer *renderer;
    const FuiTheme *theme;
    float mouse_x, mouse_y;
    double time;
    FuiWidget *captured, *focused;
    bool blocked; /* host interaction in progress, hover is off */
};

FuiSize fui_measure(FuiWidget *w, FuiContext *c, FuiSize max);
/* Sets w->bounds if the class has no layout */
void fui_layout(FuiWidget *w, FuiContext *c, WorkspaceRect bounds);
void fui_draw(FuiWidget *w, FuiContext *c);
bool fui_handle(FuiWidget *w, FuiContext *c, const FuiEvent *e);
/* NULL safe */
void fui_destroy(FuiWidget *w);

/* Next mouse up goes to w */
void fui_capture(FuiContext *c, FuiWidget *w);
void fui_release(FuiContext *c);
/* Key and char events go to w */
void fui_set_focus(FuiContext *c, FuiWidget *w);
/* Mouse over the visible part of w, false while blocked or another widget holds capture */
bool fui_hovered(const FuiContext *c, const FuiWidget *w);

/* Single line text size, s may be NULL */
FuiSize fui_measure_text(FuiContext *c, const char *s, float size);

bool fui_is_pointer(const FuiEvent *e);
/* Sends e to the topmost (last) child containing the point that handles it */
bool fui_dispatch_pointer(FuiContext *c, const FuiEvent *e, FuiWidget **children, int count);

#endif
