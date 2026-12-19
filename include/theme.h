#ifndef FUI_THEME_H
#define FUI_THEME_H

#include "colors.h"

/* Colors and metrics used by the workspace and widgets */
typedef struct FuiTheme {
    FuiColor canvas;
    FuiColor panel;
    FuiColor panel_border;
    FuiColor tab_bar;
    FuiColor tab_active;
    FuiColor tab_inactive;
    FuiColor split_handle;
    FuiColor split_handle_active;

    FuiColor text;
    FuiColor text_secondary;
    FuiColor text_muted;
    FuiColor text_bright;

    FuiColor button;
    FuiColor button_hover;
    FuiColor button_pressed;
    FuiColor shape_fill;
    FuiColor shape_fill_alt;
    FuiColor shape_border;
    FuiColor dock_fill;
    FuiColor dock_border;
    FuiColor control_hover;

    FuiColor scrollbar;
    FuiColor scrollbar_hover;

    float font_size; /* em size in logical pixels */
    int font_scale;  /* 0 follows the DPI scale, N > 0 renders at N device px per logical px */
    float margin;    /* space around the workspace */
    float corner_radius;
    float grip_dot_size;
    float grip_dot_gap;
    float content_padding;
    float tab_min_width;
    float tab_max_width;
    float tab_close_size;
    float tab_text_inset;

    float scrollbar_width;
    float scrollbar_min_thumb;
    float scrollbar_reveal; /* distance from the right edge that shows the bar */
    float scroll_step;      /* pixels per wheel notch */
} FuiTheme;

FuiTheme fui_theme_default(void);

#endif
