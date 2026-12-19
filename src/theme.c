#include "theme.h"

#define RGBA_HEX(rgb, alpha)                                                                                           \
    { ((rgb) >> 16 & 0xffu) / 255.f, ((rgb) >> 8 & 0xffu) / 255.f, ((rgb) & 0xffu) / 255.f, (alpha) }

FuiTheme fui_theme_default(void) {
    return (FuiTheme) {
        .canvas = { .035f, .043f, .058f, 1.f },
        .panel = RGBA_HEX(0x141d2a, 1.f),
        .panel_border = RGBA_HEX(0x354459, 1.f),
        .tab_bar = RGBA_HEX(0x212c3c, 1.f),
        .tab_active = RGBA_HEX(0x365679, 1.f),
        .tab_inactive = RGBA_HEX(0x293749, 1.f),
        .split_handle = RGBA_HEX(0x647b96, 1.f),
        .split_handle_active = RGBA_HEX(0x8bc4fa, 1.f),

        .text = RGBA_HEX(0xe3edff, 1.f),
        .text_secondary = RGBA_HEX(0xaebed2, 1.f),
        .text_muted = RGBA_HEX(0x8c9fb7, 1.f),
        .text_bright = RGBA_HEX(0xffffff, 1.f),

        .button = RGBA_HEX(0x314d6b, 1.f),
        .button_hover = RGBA_HEX(0x3b5d82, 1.f),
        .button_pressed = RGBA_HEX(0x26405a, 1.f),
        .shape_fill = RGBA_HEX(0x346d92, 1.f),
        .shape_fill_alt = RGBA_HEX(0x253e55, 1.f),
        .shape_border = RGBA_HEX(0x78b5dd, 1.f),
        .dock_fill = RGBA_HEX(0x4c9bf0, .24f),
        .dock_border = RGBA_HEX(0x80bfff, .95f),
        .control_hover = RGBA_HEX(0xffffff, .08f),

        .scrollbar = RGBA_HEX(0xffffff, .22f),
        .scrollbar_hover = RGBA_HEX(0xffffff, .40f),

        .font_size = 14,
        .font_scale = 0,
        .margin = 6,
        .corner_radius = 4,
        .grip_dot_size = 3,
        .grip_dot_gap = 3,
        .content_padding = 14,
        .tab_min_width = 80,
        .tab_max_width = 200,
        .tab_close_size = 18,
        .tab_text_inset = 8,

        .scrollbar_width = 6,
        .scrollbar_min_thumb = 24,
        .scrollbar_reveal = 32,
        .scroll_step = 48,
    };
}
