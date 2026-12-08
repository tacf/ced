#ifndef CED_RENDERER_H
#define CED_RENDERER_H

#include "workspace.h"

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

typedef struct Renderer Renderer;

Renderer *renderer_create(SDL_Window *window, const char *font_path);
void renderer_destroy(Renderer *g);
bool renderer_begin(Renderer *g, float logical_w, float logical_h, SDL_FColor clear_color);
bool renderer_end(Renderer *g);
void renderer_rect(Renderer *g, WorkspaceRect r, float radius, float border, SDL_FColor fill, SDL_FColor stroke);
void renderer_text(Renderer *g, float x, float y, const char *text, SDL_FColor color);
void renderer_clip(Renderer *g, WorkspaceRect r);

#endif
