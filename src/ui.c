#include "ui.h"

#include <stdlib.h>

FuiSize fui_measure(FuiWidget *w, FuiContext *c, FuiSize max) {
    if (!w || !w->cls || !w->cls->measure) {
        return (FuiSize) { 0, 0 };
    }
    return w->cls->measure(w, c, max);
}

void fui_layout(FuiWidget *w, FuiContext *c, WorkspaceRect bounds) {
    if (!w) {
        return;
    }
    if (w->cls && w->cls->layout) {
        w->cls->layout(w, c, bounds);
    } else {
        w->bounds = bounds;
    }
}

void fui_draw(FuiWidget *w, FuiContext *c) {
    if (w && w->cls && w->cls->draw) {
        w->cls->draw(w, c);
    }
}

bool fui_handle(FuiWidget *w, FuiContext *c, const FuiEvent *e) {
    if (!w || !w->cls || !w->cls->handle) {
        return false;
    }
    return w->cls->handle(w, c, e);
}

void fui_destroy(FuiWidget *w) {
    if (!w) {
        return;
    }
    if (w->cls && w->cls->destroy) {
        w->cls->destroy(w);
    } else {
        free(w);
    }
}

void fui_capture(FuiContext *c, FuiWidget *w) {
    c->captured = w;
}

void fui_release(FuiContext *c) {
    c->captured = NULL;
}

void fui_set_focus(FuiContext *c, FuiWidget *w) {
    c->focused = w;
}

bool fui_hovered(const FuiContext *c, const FuiWidget *w) {
    if (!w || c->blocked || (c->captured && c->captured != w)) {
        return false;
    }
    if (!workspace_contains(w->bounds, c->mouse_x, c->mouse_y)) {
        return false;
    }
    return !c->renderer || workspace_contains(renderer_current_clip(c->renderer), c->mouse_x, c->mouse_y);
}

FuiSize fui_measure_text(FuiContext *c, const char *s, float size) {
    FuiSize r = { 0, 0 };
    renderer_measure(c->renderer, s ? s : "", size, &r.w, &r.h);
    return r;
}

bool fui_is_pointer(const FuiEvent *e) {
    return e->type == FUI_EVENT_MOUSE_DOWN || e->type == FUI_EVENT_MOUSE_UP || e->type == FUI_EVENT_WHEEL;
}

bool fui_dispatch_pointer(FuiContext *c, const FuiEvent *e, FuiWidget **children, int count) {
    if (!fui_is_pointer(e)) {
        return false;
    }
    for (int i = count - 1; i >= 0; i--) {
        FuiWidget *ch = children[i];
        if (ch && workspace_contains(ch->bounds, e->x, e->y) && fui_handle(ch, c, e)) {
            return true;
        }
    }
    return false;
}
