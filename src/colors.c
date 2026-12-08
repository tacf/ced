#include "colors.h"

#define RGBA_HEX(rgb, alpha)                                                                                           \
    { ((rgb) >> 16 & 0xffu) / 255.f, ((rgb) >> 8 & 0xffu) / 255.f, ((rgb) & 0xffu) / 255.f, (alpha) }

const SDL_FColor CED_COLOR_CANVAS = { .035f, .043f, .058f, 1.f };
const SDL_FColor CED_COLOR_PANEL = RGBA_HEX(0x141d2a, 1.f);
const SDL_FColor CED_COLOR_PANEL_BORDER = RGBA_HEX(0x354459, 1.f);
const SDL_FColor CED_COLOR_TAB_BAR = RGBA_HEX(0x212c3c, 1.f);
const SDL_FColor CED_COLOR_TAB_ACTIVE = RGBA_HEX(0x365679, 1.f);
const SDL_FColor CED_COLOR_TAB_INACTIVE = RGBA_HEX(0x293749, 1.f);
const SDL_FColor CED_COLOR_SPLIT_HANDLE = RGBA_HEX(0x647b96, 1.f);
const SDL_FColor CED_COLOR_SPLIT_HANDLE_ACTIVE = RGBA_HEX(0x8bc4fa, 1.f);

const SDL_FColor CED_COLOR_TEXT = RGBA_HEX(0xe3edff, 1.f);
const SDL_FColor CED_COLOR_TEXT_SECONDARY = RGBA_HEX(0xaebed2, 1.f);
const SDL_FColor CED_COLOR_TEXT_MUTED = RGBA_HEX(0x8c9fb7, 1.f);
const SDL_FColor CED_COLOR_TEXT_BRIGHT = RGBA_HEX(0xffffff, 1.f);

const SDL_FColor CED_COLOR_COUNTER = RGBA_HEX(0x314d6b, 1.f);
const SDL_FColor CED_COLOR_SAMPLE_CIRCLE = RGBA_HEX(0x346d92, 1.f);
const SDL_FColor CED_COLOR_SAMPLE_RECT = RGBA_HEX(0x253e55, 1.f);
const SDL_FColor CED_COLOR_SAMPLE_BORDER = RGBA_HEX(0x78b5dd, 1.f);
const SDL_FColor CED_COLOR_DOCK_FILL = RGBA_HEX(0x4c9bf0, .24f);
const SDL_FColor CED_COLOR_DOCK_BORDER = RGBA_HEX(0x80bfff, .95f);
