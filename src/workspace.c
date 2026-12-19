#include "workspace.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static bool live(const Workspace *t, WorkspaceId n) {
    return n >= 0 && n < WORKSPACE_MAX_NODES && t->nodes[n].kind != WORKSPACE_FREE;
}

static float clamp(float x, float a, float b) {
    return x < a ? a : x > b ? b : x;
}

static WorkspaceId alloc_node(Workspace *t, WorkspaceKind k) {
    for (int i = 0; i < WORKSPACE_MAX_NODES; i++) {
        if (!live(t, i)) {
            WorkspaceNode *n = &t->nodes[i];
            memset(n, 0, sizeof *n);
            n->kind = k;
            n->parent = n->child[0] = n->child[1] = WORKSPACE_NONE;
            n->ratio = .5f;
            return i;
        }
    }
    return WORKSPACE_NONE;
}

static bool ancestor(const Workspace *t, WorkspaceId a, WorkspaceId b) {
    for (int i = 0; i < WORKSPACE_MAX_NODES && live(t, b); i++, b = t->nodes[b].parent) {
        if (a == b) {
            return true;
        }
    }
    return false;
}

static bool attached(const Workspace *t, WorkspaceId n) {
    return live(t, t->root) && ancestor(t, t->root, n);
}

static bool has_view(const Workspace *t, WorkspaceId v) {
    for (int i = 0; i < WORKSPACE_MAX_NODES; i++) {
        if (t->nodes[i].kind == WORKSPACE_PANEL) {
            for (int j = 0; j < t->nodes[i].count; j++) {
                if (t->nodes[i].tabs[j] == v) {
                    return true;
                }
            }
        }
    }
    return false;
}

void workspace_init(Workspace *t) {
    memset(t, 0, sizeof *t);
    t->root = t->focus = WORKSPACE_NONE;
}

WorkspaceId workspace_add_view(Workspace *t, const char *title, void *user) {
    if (t->view_count == WORKSPACE_MAX_VIEWS) {
        return WORKSPACE_NONE;
    }
    int i = t->view_count++;
    snprintf(t->views[i].title, sizeof t->views[i].title, "%s", title ? title : "");
    t->views[i].user = user;
    return i;
}

bool workspace_add_tab(Workspace *t, WorkspaceId p, WorkspaceId v) {
    if (!live(t, p) || t->nodes[p].kind != WORKSPACE_PANEL || v < 0 || v >= t->view_count || has_view(t, v)
      || t->nodes[p].count == WORKSPACE_MAX_VIEWS) {
        return false;
    }
    WorkspaceNode *n = &t->nodes[p];
    n->tabs[n->count++] = v;
    return true;
}

WorkspaceId workspace_panel(Workspace *t, WorkspaceId v) {
    WorkspaceId p = alloc_node(t, WORKSPACE_PANEL);
    if (p != WORKSPACE_NONE && !workspace_add_tab(t, p, v)) {
        t->nodes[p].kind = WORKSPACE_FREE;
        return WORKSPACE_NONE;
    }
    if (p != WORKSPACE_NONE) {
        t->nodes[p].closable = t->tabs_closable;
    }
    return p;
}

static void children(Workspace *t, WorkspaceId p, WorkspaceId a, WorkspaceId b, bool vertical, float ratio) {
    WorkspaceNode *n = &t->nodes[p];
    n->child[0] = a;
    n->child[1] = b;
    n->vertical = vertical;
    n->ratio = clamp(ratio, .05f, .95f);
    t->nodes[a].parent = t->nodes[b].parent = p;
}

WorkspaceId workspace_split(Workspace *t, WorkspaceId a, WorkspaceId b, bool vertical, float ratio) {
    if (!live(t, a) || !live(t, b) || a == b || t->nodes[a].parent != WORKSPACE_NONE
      || t->nodes[b].parent != WORKSPACE_NONE || a == t->root || b == t->root || !isfinite(ratio)) {
        return WORKSPACE_NONE;
    }
    WorkspaceId p = alloc_node(t, WORKSPACE_SPLIT);
    if (p != WORKSPACE_NONE) {
        children(t, p, a, b, vertical, ratio);
    }
    return p;
}

bool workspace_set_root(Workspace *t, WorkspaceId n) {
    if (t->root != WORKSPACE_NONE || !live(t, n) || t->nodes[n].parent != WORKSPACE_NONE) {
        return false;
    }
    t->root = t->focus = n;
    return true;
}

bool workspace_focus(Workspace *t, WorkspaceId n) {
    if (!attached(t, n)) {
        return false;
    }
    t->focus = n;
    return true;
}

static void replace(Workspace *t, WorkspaceId old, WorkspaceId next) {
    WorkspaceId p = t->nodes[old].parent;
    if (p == WORKSPACE_NONE) {
        t->root = next;
    } else {
        t->nodes[p].child[t->nodes[p].child[1] == old] = next;
    }
    t->nodes[next].parent = p;
}

static void detach(Workspace *t, WorkspaceId n) {
    WorkspaceId p = t->nodes[n].parent;
    WorkspaceId sibling = t->nodes[p].child[t->nodes[p].child[0] == n];
    replace(t, p, sibling);
    if (t->focus == p) {
        t->focus = sibling;
    }
    t->nodes[p].kind = WORKSPACE_FREE;
    t->nodes[n].parent = WORKSPACE_NONE;
}

static void insert(Workspace *t, WorkspaceId p, WorkspaceId moving, WorkspaceId target, WorkspaceDock side) {
    replace(t, target, p);
    bool first = side == WORKSPACE_LEFT || side == WORKSPACE_TOP;
    children(t, p, first ? moving : target, first ? target : moving, side == WORKSPACE_TOP || side == WORKSPACE_BOTTOM,
      first ? .35f : .65f);
}

static WorkspaceId remove_tab(WorkspaceNode *n, int i) {
    WorkspaceId v = n->tabs[i];
    memmove(n->tabs + i, n->tabs + i + 1, (size_t) (n->count - i - 1) * sizeof n->tabs[0]);
    n->count--;
    if (n->active > i) {
        n->active--;
    }
    if (n->active >= n->count) {
        n->active = n->count ? n->count - 1 : 0;
    }
    return v;
}

static bool side_ok(WorkspaceDock s) {
    return s >= WORKSPACE_CENTER && s <= WORKSPACE_BOTTOM;
}

bool workspace_dock_tab(Workspace *t, WorkspaceId from, int tab, WorkspaceId target, WorkspaceDock side) {
    if (!attached(t, from) || !attached(t, target) || !side_ok(side)) {
        return false;
    }
    WorkspaceNode *a = &t->nodes[from], *b = &t->nodes[target];
    if (a->kind != WORKSPACE_PANEL || tab < 0 || tab >= a->count || b->kind != WORKSPACE_PANEL) {
        return false;
    }
    if (from == target && (side == WORKSPACE_CENTER || a->count == 1)) {
        return false;
    }
    if (side == WORKSPACE_CENTER && b->count == WORKSPACE_MAX_VIEWS) {
        return false;
    }
    WorkspaceId leaf = WORKSPACE_NONE, split = WORKSPACE_NONE;
    if (side != WORKSPACE_CENTER) {
        leaf = alloc_node(t, WORKSPACE_PANEL);
        if (leaf == WORKSPACE_NONE) {
            return false;
        }
        split = alloc_node(t, WORKSPACE_SPLIT);
        if (split == WORKSPACE_NONE) {
            t->nodes[leaf].kind = WORKSPACE_FREE;
            return false;
        }
    }
    WorkspaceId v = remove_tab(a, tab);
    bool lost_focus = !a->count && t->focus == from;
    if (!a->count) {
        detach(t, from);
        a->kind = WORKSPACE_FREE;
    }
    if (side == WORKSPACE_CENTER) {
        b->tabs[b->count++] = v;
        b->active = b->count - 1;
    } else {
        t->nodes[leaf].tabs[0] = v;
        t->nodes[leaf].count = 1;
        t->nodes[leaf].closable = t->tabs_closable;
        insert(t, split, leaf, target, side);
    }
    if (lost_focus) {
        t->focus = side == WORKSPACE_CENTER ? target : leaf;
    }
    return true;
}

bool workspace_set_closable(Workspace *t, WorkspaceId p, bool closable) {
    if (!live(t, p) || t->nodes[p].kind != WORKSPACE_PANEL) {
        return false;
    }
    t->nodes[p].closable = closable;
    return true;
}

/* View stays registered, an emptied non root panel is removed */
bool workspace_close_tab(Workspace *t, WorkspaceId p, int tab) {
    if (!attached(t, p) || t->nodes[p].kind != WORKSPACE_PANEL || !t->nodes[p].closable) {
        return false;
    }
    WorkspaceNode *n = &t->nodes[p];
    if (tab < 0 || tab >= n->count) {
        return false;
    }
    remove_tab(n, tab);
    if (!n->count && n->parent != WORKSPACE_NONE) {
        /* Sibling takes the parent's place */
        WorkspaceNode *parent = &t->nodes[n->parent];
        WorkspaceId sibling = parent->child[parent->child[0] == p];
        bool lost_focus = t->focus == p;
        detach(t, p);
        n->kind = WORKSPACE_FREE;
        if (lost_focus) {
            t->focus = sibling;
        }
    }
    return true;
}

/* Moves all tabs of from into target, keeping from's active view active */
bool workspace_merge_panel(Workspace *t, WorkspaceId from, WorkspaceId target) {
    if (from == target || !attached(t, from) || !attached(t, target) || t->nodes[from].kind != WORKSPACE_PANEL
      || t->nodes[target].kind != WORKSPACE_PANEL || t->nodes[target].count + t->nodes[from].count > WORKSPACE_MAX_VIEWS) {
        return false;
    }
    WorkspaceId active = t->nodes[from].tabs[t->nodes[from].active];
    for (int i = t->nodes[from].count; i > 0; i--) {
        workspace_dock_tab(t, from, 0, target, WORKSPACE_CENTER);
    }
    WorkspaceNode *b = &t->nodes[target];
    for (int i = 0; i < b->count; i++) {
        if (b->tabs[i] == active) {
            b->active = i;
        }
    }
    return true;
}

bool workspace_dock_group(Workspace *t, WorkspaceId from, WorkspaceId target, WorkspaceDock side) {
    if (!attached(t, from) || !attached(t, target) || from == t->root || !side_ok(side) || side == WORKSPACE_CENTER
      || ancestor(t, from, target) || t->nodes[from].parent == target) {
        return false;
    }
    WorkspaceId p = alloc_node(t, WORKSPACE_SPLIT);
    if (p == WORKSPACE_NONE) {
        return false;
    }
    detach(t, from);
    insert(t, p, from, target, side);
    return true;
}

bool workspace_contains(WorkspaceRect r, float x, float y) {
    return r.w > 0 && r.h > 0 && x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

static void layout(Workspace *t, WorkspaceId id, WorkspaceRect r) {
    WorkspaceNode *n = &t->nodes[id];
    n->rect = r;
    float h = n->kind == WORKSPACE_PANEL ? fminf(32, r.h * .30f) : 0;
    n->header = (WorkspaceRect) { r.x, r.y, r.w, h };
    n->body = (WorkspaceRect) { r.x, r.y + h, r.w, fmaxf(0, r.h - h) };
    n->divider = (WorkspaceRect) { 0 };
    if (n->kind != WORKSPACE_SPLIT) {
        return;
    }
    WorkspaceRect first = n->body;
    WorkspaceRect second = n->body;
    float span = n->vertical ? n->body.h : n->body.w;
    float gap = fminf(6, span * .10f);
    float available = fmaxf(0, span - gap);
    float first_span = available * clamp(n->ratio, .05f, .95f);

    if (n->vertical) {
        first.h = first_span;
        second.y += first_span + gap;
        second.h = available - first_span;
        n->divider = (WorkspaceRect) { first.x, first.y + first.h, first.w, gap };
    } else {
        first.w = first_span;
        second.x += first_span + gap;
        second.w = available - first_span;
        n->divider = (WorkspaceRect) { first.x + first.w, first.y, gap, first.h };
    }
    layout(t, n->child[0], first);
    layout(t, n->child[1], second);
}

void workspace_layout(Workspace *t, WorkspaceRect r) {
    if (attached(t, t->focus)) {
        r.w = fmaxf(0, r.w);
        r.h = fmaxf(0, r.h);
        layout(t, t->focus, r);
    }
}

WorkspaceId workspace_hit(const Workspace *t, WorkspaceId id, float x, float y) {
    if (!live(t, id) || !workspace_contains(t->nodes[id].rect, x, y)) {
        return WORKSPACE_NONE;
    }
    const WorkspaceNode *n = &t->nodes[id];
    if (n->kind == WORKSPACE_SPLIT) {
        for (int i = 0; i < 2; i++) {
            WorkspaceId h = workspace_hit(t, n->child[i], x, y);
            if (h != WORKSPACE_NONE) {
                return h;
            }
        }
    }
    return id;
}

WorkspaceId workspace_zoom_child(const Workspace *t, float x, float y) {
    if (!attached(t, t->focus)) {
        return WORKSPACE_NONE;
    }
    const WorkspaceNode *n = &t->nodes[t->focus];
    if (n->kind == WORKSPACE_SPLIT) {
        for (int i = 0; i < 2; i++) {
            if (workspace_contains(t->nodes[n->child[i]].rect, x, y)) {
                return n->child[i];
            }
        }
    }
    return WORKSPACE_NONE;
}

static bool verify(const Workspace *t, WorkspaceId id, WorkspaceId parent, bool *seen, bool *views) {
    if (!live(t, id) || seen[id]) {
        return false;
    }
    seen[id] = true;
    const WorkspaceNode *n = &t->nodes[id];
    if (n->parent != parent) {
        return false;
    }
    if (n->kind == WORKSPACE_SPLIT) {
        return isfinite(n->ratio) && n->ratio >= .05f && n->ratio <= .95f && verify(t, n->child[0], id, seen, views)
          && verify(t, n->child[1], id, seen, views);
    }
    /* Only the root panel may be empty */
    if (n->kind != WORKSPACE_PANEL || n->count < (parent == WORKSPACE_NONE ? 0 : 1) || n->count > WORKSPACE_MAX_VIEWS
      || n->active < 0 || n->active >= (n->count ? n->count : 1)) {
        return false;
    }
    for (int i = 0; i < n->count; i++) {
        WorkspaceId v = n->tabs[i];
        if (v < 0 || v >= t->view_count || views[v]) {
            return false;
        }
        views[v] = true;
    }
    return true;
}

bool workspace_valid(const Workspace *t) {
    bool seen[WORKSPACE_MAX_NODES] = { 0 }, views[WORKSPACE_MAX_VIEWS] = { 0 };
    if (!verify(t, t->root, WORKSPACE_NONE, seen, views) || !attached(t, t->focus)) {
        return false;
    }
    for (int i = 0; i < WORKSPACE_MAX_NODES; i++) {
        if (live(t, i) != seen[i]) {
            return false;
        }
    }
    return true;
}
