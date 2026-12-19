#ifndef FUI_WORKSPACE_H
#define FUI_WORKSPACE_H

#include <stdbool.h>
#include <stddef.h>

#define WORKSPACE_MAX_NODES 256
#define WORKSPACE_MAX_VIEWS 256
#define WORKSPACE_NONE (-1)

typedef int WorkspaceId;

typedef struct {
    float x, y, w, h;
} WorkspaceRect;

typedef enum { WORKSPACE_FREE, WORKSPACE_PANEL, WORKSPACE_SPLIT } WorkspaceKind;

typedef enum { WORKSPACE_CENTER, WORKSPACE_LEFT, WORKSPACE_RIGHT, WORKSPACE_TOP, WORKSPACE_BOTTOM } WorkspaceDock;

typedef struct {
    char title[64];
    void *user;
} WorkspaceView;

typedef struct {
    WorkspaceKind kind;
    WorkspaceId parent, child[2];
    bool vertical, closable;
    float ratio;
    int count, active;
    WorkspaceId tabs[WORKSPACE_MAX_VIEWS];
    WorkspaceRect rect, header, body, divider;
} WorkspaceNode;

typedef struct {
    WorkspaceNode nodes[WORKSPACE_MAX_NODES];
    WorkspaceView views[WORKSPACE_MAX_VIEWS];
    int view_count;
    WorkspaceId root, focus;
    bool tabs_closable;
} Workspace;

void workspace_init(Workspace *t);
WorkspaceId workspace_add_view(Workspace *t, const char *title, void *user);
WorkspaceId workspace_panel(Workspace *t, WorkspaceId view);
WorkspaceId workspace_split(Workspace *t, WorkspaceId a, WorkspaceId b, bool vertical, float ratio);
bool workspace_set_root(Workspace *t, WorkspaceId node);
bool workspace_add_tab(Workspace *t, WorkspaceId panel, WorkspaceId view);
bool workspace_dock_tab(Workspace *t, WorkspaceId from, int tab, WorkspaceId target, WorkspaceDock side);
bool workspace_dock_group(Workspace *t, WorkspaceId from, WorkspaceId target, WorkspaceDock side);
bool workspace_set_closable(Workspace *t, WorkspaceId panel, bool closable);
bool workspace_close_tab(Workspace *t, WorkspaceId panel, int tab);
bool workspace_merge_panel(Workspace *t, WorkspaceId from, WorkspaceId target);
bool workspace_focus(Workspace *t, WorkspaceId node);
void workspace_layout(Workspace *t, WorkspaceRect rect);
WorkspaceId workspace_hit(const Workspace *t, WorkspaceId node, float x, float y);
WorkspaceId workspace_zoom_child(const Workspace *t, float x, float y);
bool workspace_contains(WorkspaceRect r, float x, float y);
bool workspace_valid(const Workspace *t);

#endif
