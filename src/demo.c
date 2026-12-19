#include "app.h"
#include "widgets.h"

#include <stdio.h>

/* Click counters, one per sample view */
static int sample_clicks[16];
static int sample_count;

static void count_click(FuiWidget *button, void *user) {
    int *clicks = user;
    *clicks = (*clicks + 1) % 100;
    char msg[32];
    snprintf(msg, sizeof msg, "Clicks: %d", *clicks);
    fui_button_set_text(button, msg);
}

static FuiWidget *sample_view(const FuiTheme *t, const char *title) {
    int *clicks = &sample_clicks[sample_count++ % 16];
    *clicks = 0;
    FuiWidget *shapes = fui_hstack(12);
    fui_stack_add(shapes, fui_shape_border(fui_shape_fill(fui_circle(38), t->shape_fill), 1.5f, t->shape_border));
    fui_stack_add(
      shapes, fui_shape_border(fui_shape_fill(fui_rect(78, 38, 12), t->shape_fill_alt), 1.5f, t->shape_border));

    FuiWidget *v = fui_vstack(10);
    fui_stack_add(v, fui_label_color(fui_label(title), t->text));
    fui_stack_add(v, fui_label_color(fui_label("Persistent view instance"), t->text_muted));
    fui_stack_add(v, fui_button_min_size(fui_button("Clicks: 0", count_click, clicks), 124, 32));
    fui_stack_add(v, fui_spacer(0, 4));
    fui_stack_add(v, shapes);
    return v;
}

/* File list long enough to need scrolling */
static FuiWidget *explorer_view(const FuiTheme *t) {
    FuiWidget *list = fui_vstack(8);
    fui_stack_add(list, fui_label_color(fui_label("Files"), t->text_muted));
    for (int i = 1; i <= 40; i++) {
        char name[32];
        snprintf(name, sizeof name, "file_%02d.c", i);
        fui_stack_add(list, fui_label_color(fui_label(name), t->text));
    }
    return list;
}

static WorkspaceId view(FuiApp *app, const char *title) {
    return fui_app_add_view(app, title, sample_view(fui_app_theme(app), title));
}

static WorkspaceId panel(FuiApp *app, const char *title) {
    return workspace_panel(fui_app_workspace(app), view(app, title));
}

/* Initial layout */
static void build(FuiApp *app, void *user) {
    (void) user;
    Workspace *ws = fui_app_workspace(app);
    ws->tabs_closable = true;

    WorkspaceId explorer = workspace_panel(ws, fui_app_add_view(app, "Explorer", explorer_view(fui_app_theme(app))));
    WorkspaceId editor = panel(app, "Editor");
    WorkspaceId terminal = panel(app, "Terminal");
    WorkspaceId inspector = panel(app, "Inspector");
    WorkspaceId layers = panel(app, "Layers");
    workspace_add_tab(ws, editor, view(app, "Preview of a very long document name"));

    WorkspaceId middle = workspace_split(ws, editor, terminal, true, .72f);
    WorkspaceId right = workspace_split(ws, inspector, layers, true, .58f);
    WorkspaceId work = workspace_split(ws, middle, right, false, .76f);
    workspace_set_root(ws, workspace_split(ws, explorer, work, false, .20f));
}

int main(int argc, char **argv) {
    return fui_app_run(&(FuiAppConfig) {
      .title = "Ced",
      .font_path = argc >= 2 ? argv[1] : NULL,
      .build = build,
    });
}
