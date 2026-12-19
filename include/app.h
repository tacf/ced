#ifndef FUI_APP_H
#define FUI_APP_H

#include "theme.h"
#include "ui.h"
#include "workspace.h"

#include "sokol_app.h"

typedef struct FuiApp FuiApp;

typedef struct {
    const char *title;                      /* default "Fractal" */
    int width, height;                      /* default 1200x780 */
    const char *font_path;                  /* NULL uses sysfont_find */
    const FuiTheme *theme;                  /* NULL uses fui_theme_default */
    void (*build)(FuiApp *app, void *user); /* called once after init to populate the workspace */
    void *user;
} FuiAppConfig;

/* Runs sapp_run, returns exit code (1 on init failure, 2 if no font found) */
int fui_app_run(const FuiAppConfig *cfg);

/* For hosts that own the sokol_app callbacks. Create from init_cb. */
FuiApp *fui_app_create(const FuiAppConfig *cfg);
void fui_app_frame(FuiApp *app);
void fui_app_event(FuiApp *app, const sapp_event *e);
/* Destroys every view's content widget */
void fui_app_destroy(FuiApp *app);

Workspace *fui_app_workspace(FuiApp *app);
const FuiTheme *fui_app_theme(FuiApp *app);
FuiContext *fui_app_context(FuiApp *app);
/* View user pointer is content, the app owns it */
WorkspaceId fui_app_add_view(FuiApp *app, const char *title, FuiWidget *content);

#endif
