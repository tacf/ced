#include "renderer.h"
#include "colors.h"

#include <SDL3/SDL_main.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define OUTER_PADDING 6
#define DRAG_HANDLE_SIZE 32
#define DEFAULT_RECT_CORNER_RADIUS 4
#define DEFAULT_TAB_X_PAD 8
#define DEFAULT_TAB_Y_PAD 2
#define EDITOR_TITLE "Ced"

/* fake state per view just for demo purposes
 * we should probably extract views at some point
*/
typedef struct {
    int clicks;
} ViewState;

typedef struct {
    Workspace workspace;
    ViewState state[WORKSPACE_MAX_VIEWS];
    Renderer *renderer;
    WorkspaceId drag_node, resize_node;
    int drag_tab;
    bool drag_moved;
    float drag_start_x, drag_start_y;
    float mouse_x, mouse_y;
    float resize_offset;
    int width, height;
} App;

static void box(App *a, WorkspaceRect r, float radius, SDL_FColor color) {
    renderer_rect(a->renderer, r, radius, 0, color, color);
}

static void text(App *a, float x, float y, const char *s, SDL_FColor color) {
    renderer_text(a->renderer, x, y, s, color);
}

/* Content draw area rectangle */
static WorkspaceRect canvas(App *a) {
    return (WorkspaceRect) { OUTER_PADDING, OUTER_PADDING, fmaxf(0, a->width - (OUTER_PADDING * 2)),
        fmaxf(0, a->height - (OUTER_PADDING * 2)) };
}

static WorkspaceId panel(App *a, const char *name) {
    int i = a->workspace.view_count;
    return workspace_panel(&a->workspace, workspace_add_view(&a->workspace, name, &a->state[i]));
}

static WorkspaceRect tab_rect(const WorkspaceNode *n, int i) {
    float w = fminf(140, fmaxf(0, (n->header.w - 8) / n->count));
    return (WorkspaceRect) { n->header.x + 4 + i * w, n->header.y + 3, fmaxf(0, w - 2), fmaxf(0, n->header.h - 6) };
}

static WorkspaceRect counter_rect(const WorkspaceNode *panel) {
    return (WorkspaceRect) { panel->body.x + 14, panel->body.y + 67, 124, 32 };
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

static void resize_split(App *a) {
    WorkspaceNode *n = &a->workspace.nodes[a->resize_node];
    float pos = n->vertical ? a->mouse_y - n->body.y : a->mouse_x - n->body.x;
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

static void render_node(App *a, WorkspaceId id) {
    WorkspaceNode *n = &a->workspace.nodes[id];
    if (n->rect.w < 1 || n->rect.h < 1) {
        return;
    }

    renderer_clip(a->renderer, n->rect);

    if (n->kind == WORKSPACE_SPLIT) {
        WorkspaceRect r = split_handle(n);
        bool highlighted = a->resize_node == id || workspace_contains(r, a->mouse_x, a->mouse_y);
        box(a, r, 3, highlighted ? CED_COLOR_SPLIT_HANDLE_ACTIVE : CED_COLOR_SPLIT_HANDLE);
        render_node(a, n->child[0]);
        render_node(a, n->child[1]);
        return;
    }

    renderer_rect(a->renderer, n->rect, DEFAULT_RECT_CORNER_RADIUS, 1, CED_COLOR_PANEL, CED_COLOR_PANEL_BORDER);
    box(a, n->header, DEFAULT_RECT_CORNER_RADIUS, CED_COLOR_TAB_BAR);

    for (int i = 0; i < n->count; i++) {
        WorkspaceRect r = tab_rect(n, i);
        renderer_clip(a->renderer, r);
        box(a, r, DEFAULT_RECT_CORNER_RADIUS, i == n->active ? CED_COLOR_TAB_ACTIVE : CED_COLOR_TAB_INACTIVE);
        text(a, r.x + DEFAULT_TAB_X_PAD, r.y + DEFAULT_TAB_Y_PAD, a->workspace.views[n->tabs[i]].title,
          i == n->active ? CED_COLOR_TEXT_BRIGHT : CED_COLOR_TEXT_SECONDARY);
    }

    renderer_clip(a->renderer, n->body);
    WorkspaceView *v = &a->workspace.views[n->tabs[n->active]];
    ViewState *s = v->user;

    float x = n->body.x + 14, y = n->body.y + 14;
    text(a, x, y, v->title, CED_COLOR_TEXT);
    text(a, x, y + 25, "Persistent view instance", CED_COLOR_TEXT_MUTED);
    box(a, counter_rect(n), DEFAULT_RECT_CORNER_RADIUS, CED_COLOR_COUNTER);

    char msg[64];
    snprintf(msg, sizeof msg, "Clicks: %d", s->clicks);
    text(a, x + 10, y + 60, msg, CED_COLOR_TEXT_BRIGHT);

    if (n->body.w > 190 && n->body.h > 180) {
        float d = 38;
        renderer_rect(a->renderer, (WorkspaceRect) { x, y + 102, d, d }, d / 2, 1.5f, CED_COLOR_SAMPLE_CIRCLE,
          CED_COLOR_SAMPLE_BORDER);
        renderer_rect(a->renderer, (WorkspaceRect) { x + 50, y + 102, 78, d }, 12, 1.5f, CED_COLOR_SAMPLE_RECT,
          CED_COLOR_SAMPLE_BORDER);
    }
}

static void handle(App *a, SDL_Event *e) {
    Workspace *t = &a->workspace;
    if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) {
        if (e->key.key == SDLK_ESCAPE) {
            a->drag_node = a->resize_node = WORKSPACE_NONE;
            a->drag_moved = false;
            if (t->nodes[t->focus].parent != WORKSPACE_NONE) {
                workspace_focus(t, t->nodes[t->focus].parent);
            }
        } else if (e->key.key == SDLK_HOME) {
            workspace_focus(t, t->root);
        } else if (e->key.key == SDLK_Z) {
            WorkspaceId z = workspace_zoom_child(t, a->mouse_x, a->mouse_y);
            if (z != WORKSPACE_NONE) {
                workspace_focus(t, z);
            }
        }
        return;
    }
    if (e->type == SDL_EVENT_MOUSE_MOTION) {
        a->mouse_x = e->motion.x;
        a->mouse_y = e->motion.y;
        if (a->drag_node != WORKSPACE_NONE && hypotf(a->mouse_x - a->drag_start_x, a->mouse_y - a->drag_start_y) > 5) {
            a->drag_moved = true;
        }
        if (a->resize_node != WORKSPACE_NONE) {
            resize_split(a);
        }
        return;
    }
    if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        a->mouse_x = e->button.x;
        a->mouse_y = e->button.y;
        WorkspaceId id = workspace_hit(t, t->focus, a->mouse_x, a->mouse_y);
        if (id == WORKSPACE_NONE) {
            return;
        }
        WorkspaceNode *n = &t->nodes[id];
        if (e->button.button == SDL_BUTTON_RIGHT) {
            workspace_focus(t, id);
            return;
        }
        if (e->button.button != SDL_BUTTON_LEFT) {
            return;
        }
        if (n->kind == WORKSPACE_SPLIT) {
            if (workspace_contains(split_handle(n), a->mouse_x, a->mouse_y)) {
                a->resize_node = id;
                a->resize_offset = n->vertical ? a->mouse_y - n->divider.y : a->mouse_x - n->divider.x;
            }
            return;
        }
        if (workspace_contains(n->header, a->mouse_x, a->mouse_y)) {
            if (e->button.clicks >= 2) {
                workspace_focus(t, id);
                return;
            }
            for (int i = 0; i < n->count; i++) {
                if (workspace_contains(tab_rect(n, i), a->mouse_x, a->mouse_y)) {
                    n->active = i;
                    a->drag_node = id;
                    a->drag_tab = i;
                    a->drag_start_x = a->mouse_x;
                    a->drag_start_y = a->mouse_y;
                    a->drag_moved = false;
                    break;
                }
            }
        } else if (workspace_contains(counter_rect(n), a->mouse_x, a->mouse_y)) {
            ViewState *v = t->views[n->tabs[n->active]].user;
            v->clicks = (v->clicks + 1) % 100;
        }
    }
    if (e->type == SDL_EVENT_MOUSE_BUTTON_UP && e->button.button == SDL_BUTTON_LEFT) {
        a->mouse_x = e->button.x;
        a->mouse_y = e->button.y;
        if (a->drag_node != WORKSPACE_NONE && a->drag_moved) {
            WorkspaceId target = workspace_hit(t, t->focus, a->mouse_x, a->mouse_y);
            if (target != WORKSPACE_NONE && t->nodes[target].kind == WORKSPACE_PANEL) {
                WorkspaceDock side = zone(t->nodes[target].rect, a->mouse_x, a->mouse_y);
                workspace_dock_tab(t, a->drag_node, a->drag_tab, target, side);
            }
        }
        a->drag_node = a->resize_node = WORKSPACE_NONE;
        a->drag_moved = false;
    }
}

/* Initial layout */
static void init_workspace(App *a) {
    workspace_init(&a->workspace);
    a->drag_node = a->resize_node = WORKSPACE_NONE;

    WorkspaceId explorer = panel(a, "Explorer");
    WorkspaceId editor = panel(a, "Editor");
    WorkspaceId terminal = panel(a, "Terminal");
    WorkspaceId inspector = panel(a, "Inspector");
    WorkspaceId layers = panel(a, "Layers");

    int i = a->workspace.view_count;
    workspace_add_tab(&a->workspace, editor, workspace_add_view(&a->workspace, "Preview", &a->state[i]));

    WorkspaceId middle = workspace_split(&a->workspace, editor, terminal, true, .72f);
    WorkspaceId right = workspace_split(&a->workspace, inspector, layers, true, .58f);
    WorkspaceId work = workspace_split(&a->workspace, middle, right, false, .76f);
    workspace_set_root(&a->workspace, workspace_split(&a->workspace, explorer, work, false, .20f));
}

static void render_dock_preview(App *a, WorkspaceRect bounds) {
    if (a->drag_node == WORKSPACE_NONE || !a->drag_moved) {
        return;
    }

    const Workspace *workspace = &a->workspace;
    WorkspaceId target = workspace_hit(workspace, workspace->focus, a->mouse_x, a->mouse_y);

    if (target == WORKSPACE_NONE || workspace->nodes[target].kind != WORKSPACE_PANEL) {
        return;
    }

    const WorkspaceNode *node = &workspace->nodes[target];
    WorkspaceDock side = zone(node->rect, a->mouse_x, a->mouse_y);

    renderer_clip(a->renderer, bounds);
    renderer_rect(a->renderer, preview(node->rect, side), DEFAULT_RECT_CORNER_RADIUS, 2, CED_COLOR_DOCK_FILL,
      CED_COLOR_DOCK_BORDER);
}

static void render_frame(App *a) {
    if (!renderer_begin(a->renderer, a->width, a->height, CED_COLOR_CANVAS)) {
        SDL_Delay(10);
        return;
    }

    WorkspaceRect bounds = { 0, 0, a->width, a->height };
    renderer_clip(a->renderer, bounds);
    render_node(a, a->workspace.focus);
    render_dock_preview(a, bounds);

    if (!renderer_end(a->renderer)) {
        SDL_Log("Frame: %s", SDL_GetError());
    }
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s /path/to/font.ttf\n", argv[0]);
        return 2;
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("%s", SDL_GetError());
        return 1;
    }

    SDL_Window *w = SDL_CreateWindow(EDITOR_TITLE, 1200, 780, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!w) {
        SDL_Quit();
        return 1;
    }

    App *a = calloc(1, sizeof *a);
    if (!a) {
        SDL_DestroyWindow(w);
        SDL_Quit();
        return 1;
    }

    a->renderer = renderer_create(w, argv[1]);
    if (!a->renderer) {
        free(a);
        SDL_DestroyWindow(w);
        SDL_Quit();
        return 1;
    }
    init_workspace(a);

    bool run = true;
    while (run) {
        SDL_GetWindowSize(w, &a->width, &a->height);
        workspace_layout(&a->workspace, canvas(a));
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) {
                run = false;
                break;
            }
            handle(a, &e);
            workspace_layout(&a->workspace, canvas(a));
        }
        if (!run) {
            break;
        }
        render_frame(a);
    }

    renderer_destroy(a->renderer);
    free(a);
    SDL_DestroyWindow(w);
    SDL_Quit();
    return 0;
}
