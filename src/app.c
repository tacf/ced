#include "app.h"
#include "renderer.h"
#include "sysfont.h"

#include "sokol_log.h"
#include "sokol_time.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define DRAG_HANDLE_SIZE 32
#define TAB_GAP 2
#define CLOSE_GAP 4 /* space between a tab title and its close button */
#define DOUBLE_CLICK_SECONDS .4
#define DOUBLE_CLICK_DISTANCE 4
#define DEFAULT_TITLE "Fractal"
#define DEFAULT_WIDTH 1200
#define DEFAULT_HEIGHT 780
#define SCROLL_SHOW_TIME .8  /* seconds the bar stays after a wheel scroll */
#define SCROLL_FADE_TIME .15 /* seconds to fade the bar in or out */

/* Per view vertical scroll position */
typedef struct {
    float offset;     /* pixels scrolled from the top */
    float content;    /* measured content height including padding */
    float view;       /* visible body height */
    double last_used; /* time of the last wheel scroll */
    float alpha;      /* scrollbar fade, 0 hidden to 1 shown */
} ScrollState;

struct FuiApp {
    Workspace workspace;
    Renderer *renderer;
    FuiTheme theme;
    FuiContext ctx; /* holds the mouse position in logical pixels */
    WorkspaceId drag_node, resize_node;
    int drag_tab; /* -1 drags the whole panel */
    /* Pending close from a close button press or a middle click */
    WorkspaceId close_node;
    int close_tab, close_button;
    bool drag_moved;
    float drag_start_x, drag_start_y;
    float resize_offset;
    float width, height, dpi;
    /* sokol_app has no click count, track double clicks here */
    uint64_t last_click;
    float last_click_x, last_click_y;
    int clicks;
    ScrollState scroll[WORKSPACE_MAX_VIEWS]; /* indexed by view id */
    WorkspaceId thumb_node;                  /* panel whose scrollbar thumb is dragged */
    float thumb_offset;                      /* grab point from the thumb top */
    double last_frame;
};

static void box(FuiApp *a, WorkspaceRect r, float radius, FuiColor color) {
    renderer_rect(a->renderer, r, radius, 0, color, color);
}

static void text(FuiApp *a, float x, float y, const char *s, FuiColor color) {
    renderer_text(a->renderer, x, y, s, a->theme.font_size, color);
}

/* Content draw area rectangle */
static WorkspaceRect canvas(FuiApp *a) {
    float m = a->theme.margin;
    return (WorkspaceRect) { m, m, fmaxf(0, a->width - (m * 2)), fmaxf(0, a->height - (m * 2)) };
}

static float close_size(const FuiApp *a, float h) {
    return fmaxf(0, fminf(a->theme.tab_close_size, h - 4));
}

/* Space right of a tab title for tabs of height h */
static float tab_trailing(const FuiApp *a, const WorkspaceNode *n, float h) {
    if (!n->closable) {
        return a->theme.tab_text_inset;
    }
    float s = close_size(a, h);
    return CLOSE_GAP + s + (h - s) / 2;
}

/* Tabs sized to their titles, clamped to the theme widths, shrunk evenly on overflow */
static int tab_rects(FuiApp *a, const WorkspaceNode *n, WorkspaceRect *out) {
    const FuiTheme *t = &a->theme;
    int count = n->count < WORKSPACE_MAX_VIEWS ? n->count : WORKSPACE_MAX_VIEWS;
    float h = fmaxf(0, n->header.h - 6), total = 0;
    for (int i = 0; i < count; i++) {
        float tw = 0;
        renderer_measure(a->renderer, a->workspace.views[n->tabs[i]].title, t->font_size, &tw, NULL);
        float w = t->tab_text_inset + tw + tab_trailing(a, n, h);
        out[i].w = fmaxf(t->tab_min_width, fminf(w, t->tab_max_width));
        total += out[i].w + TAB_GAP;
    }
    float avail = fmaxf(0, n->header.w - 8);
    if (total > avail && count > 0) {
        float share = avail / (float) count - TAB_GAP;
        for (int i = 0; i < count; i++) {
            out[i].w = fmaxf(t->tab_min_width, fminf(out[i].w, share));
        }
    }
    float x = n->header.x + 4;
    for (int i = 0; i < count; i++) {
        out[i] = (WorkspaceRect) { x, n->header.y + 3, out[i].w, h };
        x += out[i].w + TAB_GAP;
    }
    return count;
}

/* Close button at the right end of tab rect r */
static WorkspaceRect close_rect(const FuiApp *a, WorkspaceRect r) {
    float s = close_size(a, r.h), inset = (r.h - s) / 2;
    return (WorkspaceRect) { r.x + r.w - s - inset, r.y + inset, s, s };
}

static int tab_at(FuiApp *a, const WorkspaceNode *n, WorkspaceRect *rects, float x, float y) {
    int count = tab_rects(a, n, rects);
    for (int i = 0; i < count; i++) {
        if (workspace_contains(rects[i], x, y)) {
            return i;
        }
    }
    return -1;
}

/* Starts a close on a close button press or a middle click */
static bool tab_down(FuiApp *a, WorkspaceId id, int button) {
    static WorkspaceRect rects[WORKSPACE_MAX_VIEWS];
    const WorkspaceNode *n = &a->workspace.nodes[id];
    float mx = a->ctx.mouse_x, my = a->ctx.mouse_y;
    int i = tab_at(a, n, rects, mx, my);
    if (i < 0 || !n->closable) {
        return false;
    }
    if (button == SAPP_MOUSEBUTTON_MIDDLE
      || (button == SAPP_MOUSEBUTTON_LEFT && workspace_contains(close_rect(a, rects[i]), mx, my))) {
        a->close_node = id;
        a->close_tab = i;
        a->close_button = button;
        return true;
    }
    return false;
}

/* Closes the tab when released over the same target it was pressed on */
static bool tab_up(FuiApp *a, int button) {
    static WorkspaceRect rects[WORKSPACE_MAX_VIEWS];
    if (a->close_node == WORKSPACE_NONE || a->close_button != button) {
        return false;
    }
    WorkspaceId id = a->close_node;
    int tab = a->close_tab;
    a->close_node = WORKSPACE_NONE;
    const WorkspaceNode *n = &a->workspace.nodes[id];
    if (n->kind != WORKSPACE_PANEL || tab >= n->count) {
        return true;
    }
    tab_rects(a, n, rects);
    WorkspaceRect target = button == SAPP_MOUSEBUTTON_LEFT ? close_rect(a, rects[tab]) : rects[tab];
    if (workspace_contains(target, a->ctx.mouse_x, a->ctx.mouse_y)) {
        workspace_close_tab(&a->workspace, id, tab);
    }
    return true;
}

/* Panel body inset by the content padding */
static WorkspaceRect content_rect(const FuiApp *a, const WorkspaceNode *n) {
    float p = a->theme.content_padding;
    WorkspaceRect b = n->body;
    return (WorkspaceRect) { b.x + p, b.y + p, fmaxf(0, b.w - p * 2), fmaxf(0, b.h - p * 2) };
}

/* Active view widget of a panel, NULL if none */
static FuiWidget *content(FuiApp *a, const WorkspaceNode *n) {
    if (n->kind != WORKSPACE_PANEL || n->count <= 0 || n->active < 0 || n->active >= n->count) {
        return NULL;
    }
    return a->workspace.views[n->tabs[n->active]].user;
}

static float scroll_max(const ScrollState *s) {
    return fmaxf(0, s->content - s->view);
}

static void scroll_clamp(ScrollState *s) {
    s->offset = fmaxf(0, fminf(s->offset, scroll_max(s)));
}

/* Scroll state of the active view, NULL if none */
static ScrollState *active_scroll(FuiApp *a, const WorkspaceNode *n) {
    if (!content(a, n)) {
        return NULL;
    }
    WorkspaceId v = n->tabs[n->active];
    return v >= 0 && v < WORKSPACE_MAX_VIEWS ? &a->scroll[v] : NULL;
}

/* Measures the active view, clamps its scroll and lays it out shifted by the offset */
static void layout_content(FuiApp *a, const WorkspaceNode *n) {
    FuiWidget *w = content(a, n);
    ScrollState *s = active_scroll(a, n);
    if (!w || !s) {
        return;
    }
    float pad = a->theme.content_padding;
    WorkspaceRect r = content_rect(a, n);
    float h = fui_measure(w, &a->ctx, (FuiSize) { r.w, r.h }).h;
    s->content = h + 2 * pad;
    s->view = n->body.h;
    scroll_clamp(s);
    fui_layout(w, &a->ctx, (WorkspaceRect) { r.x, r.y - s->offset, r.w, fmaxf(r.h, h) });
}

/* Lays out the content of every panel under id */
static void layout_all(FuiApp *a, WorkspaceId id) {
    if (id < 0 || id >= WORKSPACE_MAX_NODES) {
        return;
    }
    const WorkspaceNode *n = &a->workspace.nodes[id];
    if (n->kind == WORKSPACE_SPLIT) {
        layout_all(a, n->child[0]);
        layout_all(a, n->child[1]);
    } else {
        layout_content(a, n);
    }
}

/* Area the thumb moves in, along the right edge of the body */
static WorkspaceRect track(const FuiApp *a, const WorkspaceNode *n) {
    float w = a->theme.scrollbar_width;
    WorkspaceRect b = n->body;
    return (WorkspaceRect) { b.x + b.w - w - 3, b.y + 3, w, fmaxf(0, b.h - 6) };
}

static WorkspaceRect thumb(const FuiApp *a, const WorkspaceNode *n, const ScrollState *s) {
    WorkspaceRect tr = track(a, n);
    float h = fmaxf(fminf(a->theme.scrollbar_min_thumb, tr.h), tr.h * s->view / s->content);
    float y = tr.y, m = scroll_max(s);
    if (m > 0) {
        y += (tr.h - h) * s->offset / m;
    }
    return (WorkspaceRect) { tr.x, y, tr.w, h };
}

/* Widens the thin track so it is easy to hit */
static WorkspaceRect grab_area(const FuiApp *a, const WorkspaceNode *n) {
    WorkspaceRect tr = track(a, n);
    float extra = fmaxf(0, a->theme.scrollbar_reveal / 2 - tr.w);
    tr.x -= extra;
    tr.w += extra + 3;
    return tr;
}

/* Scroll state of a panel whose content overflows, else NULL */
static ScrollState *scrollable(FuiApp *a, const WorkspaceNode *n) {
    ScrollState *s = active_scroll(a, n);
    return s && scroll_max(s) > 0 ? s : NULL;
}

static void scroll_thumb_to(FuiApp *a, const WorkspaceNode *n, ScrollState *s, float top) {
    WorkspaceRect tr = track(a, n), th = thumb(a, n, s);
    float free = tr.h - th.h;
    if (free > 0) {
        s->offset = (top - tr.y) / free * scroll_max(s);
        scroll_clamp(s);
    }
}

/* Grabs the thumb, or jumps when the track is clicked */
static bool scrollbar_down(FuiApp *a, WorkspaceId id, const WorkspaceNode *n) {
    ScrollState *s = scrollable(a, n);
    float mx = a->ctx.mouse_x, my = a->ctx.mouse_y;
    if (!s || !workspace_contains(grab_area(a, n), mx, my)) {
        return false;
    }
    WorkspaceRect th = thumb(a, n, s);
    if (my < th.y || my >= th.y + th.h) {
        /* Center the thumb on the click, then drag from there */
        scroll_thumb_to(a, n, s, my - th.h / 2);
        th = thumb(a, n, s);
    }
    a->thumb_node = id;
    a->thumb_offset = my - th.y;
    return true;
}

static void thumb_motion(FuiApp *a) {
    const WorkspaceNode *n = &a->workspace.nodes[a->thumb_node];
    ScrollState *s = scrollable(a, n);
    if (s) {
        scroll_thumb_to(a, n, s, a->ctx.mouse_y - a->thumb_offset);
    }
}

/* Time since the previous frame, capped for fades */
static float frame_delta(const FuiApp *a) {
    return (float) fmin(.1, fmax(0, a->ctx.time - a->last_frame));
}

/* Fades the thumb in near the right edge, while dragging, or shortly after a wheel scroll */
static void render_scrollbar(FuiApp *a, WorkspaceId id, const WorkspaceNode *n, float dt) {
    ScrollState *s = scrollable(a, n);
    if (!s) {
        return;
    }
    const FuiTheme *t = &a->theme;
    float mx = a->ctx.mouse_x, my = a->ctx.mouse_y;
    bool dragging = a->thumb_node == id;
    bool near = a->drag_node == WORKSPACE_NONE && a->resize_node == WORKSPACE_NONE
      && workspace_contains(n->body, mx, my) && mx >= n->body.x + n->body.w - t->scrollbar_reveal;
    bool show = dragging || near || a->ctx.time - s->last_used < SCROLL_SHOW_TIME;
    float step = dt / (float) SCROLL_FADE_TIME;
    s->alpha = show ? fminf(1, s->alpha + step) : fmaxf(0, s->alpha - step);
    if (s->alpha <= 0) {
        return;
    }
    WorkspaceRect th = thumb(a, n, s);
    FuiColor c = dragging || (near && workspace_contains(grab_area(a, n), mx, my)) ? t->scrollbar_hover : t->scrollbar;
    c.a *= s->alpha;
    box(a, th, th.w / 2, c);
}

/* Calculate drag handle area */
static WorkspaceRect split_handle(const WorkspaceNode *n) {
    WorkspaceRect r = n->divider;
    if (n->vertical) {
        float width = fminf(r.w, DRAG_HANDLE_SIZE);
        r.x += (r.w - width) * .5f;
        r.w = width;
    } else {
        float height = fminf(r.h, DRAG_HANDLE_SIZE);
        r.y += (r.h - height) * .5f;
        r.h = height;
    }
    return r;
}

static void resize_split(FuiApp *a) {
    WorkspaceNode *n = &a->workspace.nodes[a->resize_node];
    float pos = n->vertical ? a->ctx.mouse_y - n->body.y : a->ctx.mouse_x - n->body.x;
    float span = n->vertical ? n->body.h - n->divider.h : n->body.w - n->divider.w;
    if (span > 0) {
        n->ratio = fmaxf(.05f, fminf(.95f, (pos - a->resize_offset) / span));
    }
}

static WorkspaceDock zone(WorkspaceRect r, float x, float y) {
    float u = (x - r.x) / r.w, v = (y - r.y) / r.h;
    float d = fminf(fminf(u, 1 - u), fminf(v, 1 - v));
    if (d > .24f) {
        return WORKSPACE_CENTER;
    }
    if (d == u) {
        return WORKSPACE_LEFT;
    }
    if (d == 1 - u) {
        return WORKSPACE_RIGHT;
    }
    if (d == v) {
        return WORKSPACE_TOP;
    }
    return WORKSPACE_BOTTOM;
}

static WorkspaceRect preview(WorkspaceRect r, WorkspaceDock s) {
    switch (s) {
    case WORKSPACE_LEFT:
        r.w *= .35f;
        break;
    case WORKSPACE_RIGHT:
        r.x += r.w * .65f;
        r.w *= .35f;
        break;
    case WORKSPACE_TOP:
        r.h *= .35f;
        break;
    case WORKSPACE_BOTTOM:
        r.y += r.h * .65f;
        r.h *= .35f;
        break;
    default:
        break;
    }
    return r;
}

static void draw_close(FuiApp *a, WorkspaceRect r, FuiColor c, bool hovered) {
    if (hovered) {
        box(a, r, 3, a->theme.control_hover);
    }
    float cx = r.x + r.w / 2, cy = r.y + r.h / 2, s = r.w * .22f;
    renderer_line(a->renderer, cx - s, cy - s, cx + s, cy + s, 1.2f, c);
    renderer_line(a->renderer, cx - s, cy + s, cx + s, cy - s, 1.2f, c);
}

static void render_tabs(FuiApp *a, WorkspaceId id) {
    static WorkspaceRect rects[WORKSPACE_MAX_VIEWS];
    const FuiTheme *t = &a->theme;
    const WorkspaceNode *n = &a->workspace.nodes[id];
    float mx = a->ctx.mouse_x, my = a->ctx.mouse_y;
    bool dragging = a->drag_node != WORKSPACE_NONE;
    int count = tab_rects(a, n, rects);
    for (int i = 0; i < count; i++) {
        WorkspaceRect r = rects[i];
        bool active = i == n->active;
        bool hovered = !dragging && workspace_contains(r, mx, my);
        FuiColor color = active ? t->text_bright : t->text_secondary;
        renderer_push_clip(a->renderer, r);
        box(a, r, t->corner_radius, active ? t->tab_active : t->tab_inactive);

        float text_w = r.w - t->tab_text_inset - tab_trailing(a, n, r.h);
        if (n->closable) {
            WorkspaceRect c = close_rect(a, r);
            bool pressed = a->close_node == id && a->close_tab == i;
            if (active || hovered || pressed) {
                draw_close(a, c, color, !dragging && workspace_contains(c, mx, my));
            }
        }
        char title[256];
        renderer_ellipsize(
          a->renderer, a->workspace.views[n->tabs[i]].title, t->font_size, fmaxf(0, text_w), title, sizeof title);
        float th = 0;
        renderer_measure(a->renderer, title, t->font_size, NULL, &th);
        text(a, r.x + t->tab_text_inset, r.y + (r.h - th) / 2, title, color);
        renderer_pop_clip(a->renderer);
    }
}

static void render_node(FuiApp *a, WorkspaceId id) {
    if (id < 0 || id >= WORKSPACE_MAX_NODES) {
        return;
    }
    WorkspaceNode *n = &a->workspace.nodes[id];
    if (n->rect.w < 1 || n->rect.h < 1) {
        return;
    }

    renderer_push_clip(a->renderer, n->rect);

    if (n->kind == WORKSPACE_SPLIT) {
        WorkspaceRect r = split_handle(n);
        bool highlighted = a->resize_node == id || workspace_contains(r, a->ctx.mouse_x, a->ctx.mouse_y);
        box(a, r, 3, highlighted ? a->theme.split_handle_active : a->theme.split_handle);
        render_node(a, n->child[0]);
        render_node(a, n->child[1]);
        renderer_pop_clip(a->renderer);
        return;
    }

    renderer_rect(a->renderer, n->rect, a->theme.corner_radius, 1, a->theme.panel, a->theme.panel_border);
    box(a, n->header, a->theme.corner_radius, a->theme.tab_bar);

    render_tabs(a, id);

    FuiWidget *w = content(a, n);
    if (w) {
        layout_content(a, n);
        renderer_push_clip(a->renderer, n->body);
        fui_draw(w, &a->ctx);
        render_scrollbar(a, id, n, frame_delta(a));
        renderer_pop_clip(a->renderer);
    }
    renderer_pop_clip(a->renderer);
}

/* Count consecutive clicks at the same spot within the double click window */
static int click_count(FuiApp *a) {
    uint64_t now = stm_now();
    bool again = a->clicks > 0 && stm_sec(stm_diff(now, a->last_click)) <= DOUBLE_CLICK_SECONDS
      && hypotf(a->ctx.mouse_x - a->last_click_x, a->ctx.mouse_y - a->last_click_y) <= DOUBLE_CLICK_DISTANCE;
    a->clicks = again ? a->clicks + 1 : 1;
    a->last_click = now;
    a->last_click_x = a->ctx.mouse_x;
    a->last_click_y = a->ctx.mouse_y;
    return a->clicks;
}

static void set_mouse(FuiApp *a, const sapp_event *e) {
    a->ctx.mouse_x = e->mouse_x / a->dpi;
    a->ctx.mouse_y = e->mouse_y / a->dpi;
}

static FuiEvent pointer_event(FuiApp *a, FuiEventType type, const sapp_event *e, int clicks) {
    return (FuiEvent) {
        .type = type,
        .x = a->ctx.mouse_x,
        .y = a->ctx.mouse_y,
        .button = e->mouse_button,
        .clicks = clicks,
        .mods = e->modifiers,
    };
}

static void mouse_down(FuiApp *a, const sapp_event *e) {
    Workspace *t = &a->workspace;
    float mx = a->ctx.mouse_x, my = a->ctx.mouse_y;
    int clicks = e->mouse_button == SAPP_MOUSEBUTTON_LEFT ? click_count(a) : 1;
    WorkspaceId id = workspace_hit(t, t->focus, mx, my);
    if (id == WORKSPACE_NONE) {
        return;
    }
    WorkspaceNode *n = &t->nodes[id];
    if (e->mouse_button == SAPP_MOUSEBUTTON_RIGHT) {
        workspace_focus(t, id);
        return;
    }
    if (n->kind == WORKSPACE_SPLIT) {
        if (e->mouse_button == SAPP_MOUSEBUTTON_LEFT && workspace_contains(split_handle(n), mx, my)) {
            a->resize_node = id;
            a->resize_offset = n->vertical ? my - n->divider.y : mx - n->divider.x;
        }
        return;
    }
    if (workspace_contains(n->header, mx, my)) {
        if (tab_down(a, id, e->mouse_button) || e->mouse_button != SAPP_MOUSEBUTTON_LEFT) {
            return;
        }
        if (clicks >= 2) {
            workspace_focus(t, id);
            return;
        }
        /* Pressing empty tab bar space drags the whole panel */
        static WorkspaceRect rects[WORKSPACE_MAX_VIEWS];
        int i = tab_at(a, n, rects, mx, my);
        if (i >= 0) {
            n->active = i;
        }
        a->drag_node = id;
        a->drag_tab = i;
        a->drag_start_x = mx;
        a->drag_start_y = my;
        a->drag_moved = false;
        return;
    }
    if (e->mouse_button != SAPP_MOUSEBUTTON_LEFT && e->mouse_button != SAPP_MOUSEBUTTON_MIDDLE) {
        return;
    }
    if (e->mouse_button == SAPP_MOUSEBUTTON_LEFT && scrollbar_down(a, id, n)) {
        return;
    }
    fui_set_focus(&a->ctx, NULL);
    FuiWidget *w = content(a, n);
    if (w && workspace_contains(n->body, mx, my)) {
        /* Bounds may be stale after a focus change */
        layout_content(a, n);
        FuiEvent ev = pointer_event(a, FUI_EVENT_MOUSE_DOWN, e, clicks);
        fui_handle(w, &a->ctx, &ev);
    }
}

/* Where the current drag would land, false if nowhere valid */
static bool drop_target(const FuiApp *a, WorkspaceId *target, WorkspaceDock *side) {
    const Workspace *t = &a->workspace;
    WorkspaceId id = workspace_hit(t, t->focus, a->ctx.mouse_x, a->ctx.mouse_y);
    if (a->drag_node == WORKSPACE_NONE || id == WORKSPACE_NONE || t->nodes[id].kind != WORKSPACE_PANEL) {
        return false;
    }
    WorkspaceDock s = zone(t->nodes[id].rect, a->ctx.mouse_x, a->ctx.mouse_y);
    if (id == a->drag_node && (a->drag_tab < 0 || s == WORKSPACE_CENTER || t->nodes[id].count == 1)) {
        return false;
    }
    *target = id;
    *side = s;
    return true;
}

static void mouse_up(FuiApp *a, const sapp_event *e) {
    Workspace *t = &a->workspace;
    FuiWidget *w = a->ctx.captured;
    if (w) {
        FuiEvent ev = pointer_event(a, FUI_EVENT_MOUSE_UP, e, 0);
        fui_handle(w, &a->ctx, &ev);
        if (a->ctx.captured == w && e->mouse_button == SAPP_MOUSEBUTTON_LEFT) {
            fui_release(&a->ctx);
        }
    }
    if (tab_up(a, e->mouse_button) || e->mouse_button != SAPP_MOUSEBUTTON_LEFT) {
        return;
    }
    WorkspaceId target;
    WorkspaceDock side;
    if (a->drag_node != WORKSPACE_NONE && a->drag_moved && drop_target(a, &target, &side)) {
        if (a->drag_tab >= 0) {
            workspace_dock_tab(t, a->drag_node, a->drag_tab, target, side);
        } else if (side == WORKSPACE_CENTER) {
            workspace_merge_panel(t, a->drag_node, target);
        } else {
            workspace_dock_group(t, a->drag_node, target, side);
        }
    }
    a->drag_node = a->resize_node = a->thumb_node = WORKSPACE_NONE;
    a->drag_moved = false;
}

/* Delivers e to the content under its point, true if handled */
static bool send_to_body(FuiApp *a, const FuiEvent *e) {
    Workspace *t = &a->workspace;
    WorkspaceId id = workspace_hit(t, t->focus, e->x, e->y);
    if (id == WORKSPACE_NONE) {
        return false;
    }
    WorkspaceNode *n = &t->nodes[id];
    FuiWidget *w = content(a, n);
    if (!w || !workspace_contains(n->body, e->x, e->y)) {
        return false;
    }
    layout_content(a, n);
    return fui_handle(w, &a->ctx, e);
}

/* Wheel not consumed by content, panel scrolling goes here */
static void wheel_scroll(FuiApp *a, float dy) {
    Workspace *t = &a->workspace;
    float mx = a->ctx.mouse_x, my = a->ctx.mouse_y;
    WorkspaceId id = workspace_hit(t, t->focus, mx, my);
    if (id == WORKSPACE_NONE) {
        return;
    }
    const WorkspaceNode *n = &t->nodes[id];
    ScrollState *s = scrollable(a, n);
    if (!s || !workspace_contains(n->body, mx, my)) {
        return;
    }
    s->offset -= dy * a->theme.scroll_step;
    scroll_clamp(s);
    s->last_used = a->ctx.time;
}

static void key_down(FuiApp *a, const sapp_event *e) {
    Workspace *t = &a->workspace;
    if (a->ctx.focused) {
        FuiEvent ev = { .type = FUI_EVENT_KEY, .key = e->key_code, .repeat = e->key_repeat, .mods = e->modifiers };
        if (fui_handle(a->ctx.focused, &a->ctx, &ev)) {
            return;
        }
    }
    if (e->key_repeat) {
        return;
    }
    if (e->key_code == SAPP_KEYCODE_ESCAPE) {
        a->drag_node = a->resize_node = a->close_node = a->thumb_node = WORKSPACE_NONE;
        a->drag_moved = false;
        fui_release(&a->ctx);
        if (t->focus != WORKSPACE_NONE && t->nodes[t->focus].parent != WORKSPACE_NONE) {
            workspace_focus(t, t->nodes[t->focus].parent);
        }
    } else if (e->key_code == SAPP_KEYCODE_HOME) {
        workspace_focus(t, t->root);
    } else if (e->key_code == SAPP_KEYCODE_Z) {
        WorkspaceId z = workspace_zoom_child(t, a->ctx.mouse_x, a->ctx.mouse_y);
        if (z != WORKSPACE_NONE) {
            workspace_focus(t, z);
        }
    }
}

static void handle(FuiApp *a, const sapp_event *e) {
    if (e->type == SAPP_EVENTTYPE_KEY_DOWN) {
        key_down(a, e);
        return;
    }
    if (e->type == SAPP_EVENTTYPE_CHAR) {
        if (a->ctx.focused) {
            FuiEvent ev = { .type = FUI_EVENT_CHAR, .codepoint = e->char_code, .mods = e->modifiers };
            fui_handle(a->ctx.focused, &a->ctx, &ev);
        }
        return;
    }
    if (e->type == SAPP_EVENTTYPE_MOUSE_SCROLL) {
        set_mouse(a, e);
        FuiEvent ev = {
            .type = FUI_EVENT_WHEEL,
            .x = a->ctx.mouse_x,
            .y = a->ctx.mouse_y,
            .wheel_x = e->scroll_x,
            .wheel_y = e->scroll_y,
            .mods = e->modifiers,
        };
        if (!send_to_body(a, &ev)) {
            wheel_scroll(a, e->scroll_y);
        }
        return;
    }
    if (e->type == SAPP_EVENTTYPE_MOUSE_MOVE) {
        set_mouse(a, e);
        if (a->drag_node != WORKSPACE_NONE
          && hypotf(a->ctx.mouse_x - a->drag_start_x, a->ctx.mouse_y - a->drag_start_y) > 5) {
            a->drag_moved = true;
        }
        if (a->thumb_node != WORKSPACE_NONE) {
            thumb_motion(a);
        }
        if (a->resize_node != WORKSPACE_NONE) {
            resize_split(a);
        }
        return;
    }
    if (e->type == SAPP_EVENTTYPE_MOUSE_DOWN) {
        set_mouse(a, e);
        mouse_down(a, e);
        return;
    }
    if (e->type == SAPP_EVENTTYPE_MOUSE_UP) {
        set_mouse(a, e);
        mouse_up(a, e);
    }
}

static void render_dock_preview(FuiApp *a) {
    WorkspaceId target;
    WorkspaceDock side;
    if (!a->drag_moved || !drop_target(a, &target, &side)) {
        return;
    }
    renderer_rect(a->renderer, preview(a->workspace.nodes[target].rect, side), a->theme.corner_radius, 2,
      a->theme.dock_fill, a->theme.dock_border);
}

static void render_frame(FuiApp *a) {
    if (!renderer_begin(a->renderer, a->width, a->height, a->dpi, a->theme.canvas)) {
        return;
    }

    WorkspaceRect bounds = { 0, 0, a->width, a->height };
    renderer_clip(a->renderer, bounds);
    render_node(a, a->workspace.focus);
    render_dock_preview(a);

    if (!renderer_end(a->renderer)) {
        fprintf(stderr, "Frame: text draw buffers overflowed\n");
    }
}

/* Window size in logical pixels and context state */
static void update(FuiApp *a) {
    a->dpi = sapp_dpi_scale();
    a->width = sapp_widthf() / a->dpi;
    a->height = sapp_heightf() / a->dpi;
    a->ctx.time = stm_sec(stm_now());
}

static void update_blocked(FuiApp *a) {
    a->ctx.blocked = a->resize_node != WORKSPACE_NONE || a->thumb_node != WORKSPACE_NONE
      || (a->drag_node != WORKSPACE_NONE && a->drag_moved);
}

FuiApp *fui_app_create(const FuiAppConfig *cfg) {
    char font[1024];
    const char *font_path = cfg ? cfg->font_path : NULL;
    if (!font_path) {
        if (!sysfont_find(font, sizeof font)) {
            fprintf(stderr, "Error: no system font found, pass a font path\n");
            return NULL;
        }
        font_path = font;
    }

    FuiApp *a = calloc(1, sizeof *a);
    if (!a) {
        return NULL;
    }
    stm_setup();
    a->theme = cfg && cfg->theme ? *cfg->theme : fui_theme_default();
    a->renderer = renderer_create(font_path);
    if (!a->renderer) {
        free(a);
        return NULL;
    }
    renderer_set_font_scale(a->renderer, a->theme.font_scale);
    a->ctx.renderer = a->renderer;
    a->ctx.theme = &a->theme;
    workspace_init(&a->workspace);
    a->drag_node = a->resize_node = a->close_node = a->thumb_node = WORKSPACE_NONE;
    a->dpi = 1;
    if (cfg && cfg->build) {
        cfg->build(a, cfg->user);
    }
    return a;
}

void fui_app_frame(FuiApp *a) {
    update(a);
    update_blocked(a);
    workspace_layout(&a->workspace, canvas(a));
    layout_all(a, a->workspace.focus);
    render_frame(a);
    a->last_frame = a->ctx.time;
}

void fui_app_event(FuiApp *a, const sapp_event *e) {
    update(a);
    handle(a, e);
    update_blocked(a);
    workspace_layout(&a->workspace, canvas(a));
    layout_all(a, a->workspace.focus);
}

void fui_app_destroy(FuiApp *a) {
    if (!a) {
        return;
    }
    for (int i = 0; i < a->workspace.view_count; i++) {
        fui_destroy(a->workspace.views[i].user);
        a->workspace.views[i].user = NULL;
    }
    renderer_destroy(a->renderer);
    free(a);
}

Workspace *fui_app_workspace(FuiApp *a) {
    return &a->workspace;
}

const FuiTheme *fui_app_theme(FuiApp *a) {
    return &a->theme;
}

FuiContext *fui_app_context(FuiApp *a) {
    return &a->ctx;
}

WorkspaceId fui_app_add_view(FuiApp *a, const char *title, FuiWidget *content) {
    WorkspaceId v = workspace_add_view(&a->workspace, title, content);
    if (v == WORKSPACE_NONE) {
        fui_destroy(content);
    }
    return v;
}

/* State for fui_app_run, sokol_app callbacks take no user data here */
static struct {
    FuiAppConfig cfg;
    FuiApp *app;
    int exit_code;
} run;

static void on_init(void) {
    run.app = fui_app_create(&run.cfg);
    if (!run.app) {
        run.exit_code = 1;
        sapp_quit();
    }
}

static void on_frame(void) {
    if (run.app) {
        fui_app_frame(run.app);
    }
}

static void on_event(const sapp_event *e) {
    if (run.app) {
        fui_app_event(run.app, e);
    }
}

static void on_cleanup(void) {
    fui_app_destroy(run.app);
    run.app = NULL;
}

int fui_app_run(const FuiAppConfig *cfg) {
    static char font[1024];
    run.cfg = cfg ? *cfg : (FuiAppConfig) { 0 };
    run.exit_code = 0;
    if (!run.cfg.font_path) {
        if (!sysfont_find(font, sizeof font)) {
            fprintf(stderr, "Error: no system font found, pass a font path\n");
            return 2;
        }
        run.cfg.font_path = font;
    }

    sapp_run(&(sapp_desc) {
      .init_cb = on_init,
      .frame_cb = on_frame,
      .event_cb = on_event,
      .cleanup_cb = on_cleanup,
      .width = run.cfg.width > 0 ? run.cfg.width : DEFAULT_WIDTH,
      .height = run.cfg.height > 0 ? run.cfg.height : DEFAULT_HEIGHT,
      .high_dpi = true,
      .window_title = run.cfg.title ? run.cfg.title : DEFAULT_TITLE,
      .logger.func = slog_func,
    });
    return run.exit_code;
}
