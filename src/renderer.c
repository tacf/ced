#include "renderer.h"

#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_gl.h"
#include "sokol_glue.h"
#include "sokol_log.h"
#include "sokol_font.h"

#include "ui.glsl.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CLIP_MAX 32

/* Shapes and text are recorded during the frame and replayed in order.
   Each run of consecutive text calls lives in its own sokol-gl layer. */
typedef enum { CMD_SHAPE, CMD_TEXT } CmdKind;

typedef struct {
    int x, y, w, h;
} Scissor;

typedef struct {
    CmdKind kind;
    Scissor clip;
    int layer;
    vs_params_t params;
} Cmd;

struct Renderer {
    sg_pipeline shape;
    sfont_context_t *fonts;
    sfont_font_t font;
    void *font_data;
    bool gfx, gl;
    Cmd *cmds;
    int count, capacity, layers;
    Scissor clips[CLIP_MAX];
    int depth; /* may exceed CLIP_MAX, extra pushes are ignored */
    FuiColor clear;
    float w, h, scale;
    int font_scale;
    int pw, ph;
};

static void *read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    void *data = NULL;
    long n = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    if (n > 0 && fseek(f, 0, SEEK_SET) == 0 && (data = malloc((size_t) n))) {
        if (fread(data, 1, (size_t) n, f) != (size_t) n) {
            free(data);
            data = NULL;
        }
    }
    fclose(f);
    *size = data ? (size_t) n : 0;
    return data;
}

static const char *backend_name(sg_backend b) {
    switch (b) {
    case SG_BACKEND_GLCORE:
        return "OpenGL";
    case SG_BACKEND_GLES3:
        return "OpenGL ES 3";
    case SG_BACKEND_D3D11:
        return "Direct3D 11";
    case SG_BACKEND_METAL_MACOS:
        return "Metal";
    default:
        return "other";
    }
}

static void font_log(
  const char *tag, uint32_t level, uint32_t item, const char *msg, uint32_t line, const char *file, void *user) {
    (void) item;
    (void) file;
    (void) user;
    fprintf(stderr, "[%s] level %u line %u: %s\n", tag, level, line, msg ? msg : "");
}

Renderer *renderer_create(const char *font_path) {
    Renderer *g = calloc(1, sizeof *g);
    if (!g) {
        return NULL;
    }
    sg_setup(&(sg_desc) { .environment = sglue_environment(), .logger.func = slog_func });
    g->gfx = sg_isvalid();
    if (!g->gfx) {
        goto fail;
    }
    sgl_setup(&(sgl_desc_t) { .logger.func = slog_func });
    g->gl = true;
    fprintf(stderr, "sokol backend: %s\n", backend_name(sg_query_backend()));

    g->shape = sg_make_pipeline(&(sg_pipeline_desc) {
      .shader = sg_make_shader(shape_shader_desc(sg_query_backend())),
      .colors[0].blend = { .enabled = true,
        .src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA,
        .dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        .src_factor_alpha = SG_BLENDFACTOR_ONE,
        .dst_factor_alpha = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA },
      .label = "shape-pipeline",
    });
    if (sg_query_pipeline_state(g->shape) != SG_RESOURCESTATE_VALID) {
        goto fail;
    }

    g->fonts = sfont_create(&(sfont_desc_t) { .clear_when_full = true, .logger.func = font_log });
    size_t size = 0;
    g->font_data = g->fonts ? read_file(font_path, &size) : NULL;
    if (!g->font_data) {
        fprintf(stderr, "Font: cannot read %s\n", font_path);
        goto fail;
    }
    g->font = sfont_add_font(g->fonts, g->font_data, size, false);
    if (!g->font.id) {
        goto fail;
    }
    g->scale = 1;
    return g;
fail:
    fprintf(stderr, "Renderer initialization failed\n");
    renderer_destroy(g);
    return NULL;
}

void renderer_destroy(Renderer *g) {
    if (!g) {
        return;
    }
    sfont_destroy(g->fonts);
    if (g->gl) {
        sgl_shutdown();
    }
    if (g->gfx) {
        sg_shutdown();
    }
    free(g->font_data);
    free(g->cmds);
    free(g);
}

bool renderer_begin(Renderer *g, float w, float h, float scale, FuiColor clear_color) {
    if (w <= 0 || h <= 0 || scale <= 0) {
        return false;
    }
    g->w = w;
    g->h = h;
    g->scale = scale;
    g->pw = sapp_width();
    g->ph = sapp_height();
    g->clear = clear_color;
    g->count = 0;
    g->layers = 0;
    g->depth = 1;
    g->clips[0] = (Scissor) { 0, 0, g->pw, g->ph };

    /* Text is positioned in framebuffer pixels with a top-left origin. */
    sgl_defaults();
    sgl_matrix_mode_projection();
    sgl_ortho(0, (float) g->pw, (float) g->ph, 0, -1, 1);
    sgl_matrix_mode_modelview();
    return true;
}

static Scissor *top(Renderer *g) {
    return &g->clips[(g->depth < CLIP_MAX ? g->depth : CLIP_MAX) - 1];
}

static Cmd *push(Renderer *g, CmdKind kind) {
    if (g->count == g->capacity) {
        int capacity = g->capacity ? g->capacity * 2 : 256;
        Cmd *cmds = realloc(g->cmds, (size_t) capacity * sizeof *cmds);
        if (!cmds) {
            return NULL;
        }
        g->cmds = cmds;
        g->capacity = capacity;
    }
    Cmd *c = &g->cmds[g->count++];
    c->kind = kind;
    c->clip = *top(g);
    return c;
}

bool renderer_end(Renderer *g) {
    /* Glyph uploads must happen outside the render pass. */
    sfont_flush(g->fonts);
    sg_begin_pass(&(sg_pass) {
      .action.colors[0] = { .load_action = SG_LOADACTION_CLEAR,
        .clear_value = { g->clear.r, g->clear.g, g->clear.b, g->clear.a } },
      .swapchain = sglue_swapchain(),
    });
    bool shape_bound = false;
    for (int i = 0; i < g->count; i++) {
        const Cmd *c = &g->cmds[i];
        if (c->kind == CMD_TEXT) {
            sgl_draw_layer(c->layer);
            shape_bound = false;
            continue;
        }
        if (!shape_bound) {
            sg_apply_pipeline(g->shape);
            shape_bound = true;
        }
        sg_apply_scissor_rect(c->clip.x, c->clip.y, c->clip.w, c->clip.h, true);
        sg_apply_uniforms(UB_vs_params, &SG_RANGE(c->params));
        sg_draw(0, 6, 1);
    }
    sg_end_pass();
    sg_commit();
    return sgl_error().any == false;
}

static Scissor to_scissor(Renderer *g, WorkspaceRect r) {
    float sx = g->pw / g->w, sy = g->ph / g->h;
    int x = (int) floorf(r.x * sx), y = (int) floorf(r.y * sy), ex = (int) ceilf((r.x + r.w) * sx),
        ey = (int) ceilf((r.y + r.h) * sy);
    x = x < 0 ? 0 : x > g->pw ? g->pw : x;
    y = y < 0 ? 0 : y > g->ph ? g->ph : y;
    ex = ex < x ? x : ex > g->pw ? g->pw : ex;
    ey = ey < y ? y : ey > g->ph ? g->ph : ey;
    return (Scissor) { x, y, ex - x, ey - y };
}

void renderer_clip(Renderer *g, WorkspaceRect r) {
    *top(g) = to_scissor(g, r);
}

WorkspaceRect renderer_current_clip(Renderer *g) {
    if (g->pw <= 0 || g->ph <= 0 || g->w <= 0 || g->h <= 0) {
        return (WorkspaceRect) { 0, 0, g->w, g->h };
    }
    const Scissor *s = top(g);
    float sx = g->w / g->pw, sy = g->h / g->ph;
    return (WorkspaceRect) { s->x * sx, s->y * sy, s->w * sx, s->h * sy };
}

void renderer_push_clip(Renderer *g, WorkspaceRect r) {
    if (g->depth++ >= CLIP_MAX) {
        return;
    }
    Scissor a = g->clips[g->depth - 2], b = to_scissor(g, r);
    int x = a.x > b.x ? a.x : b.x, y = a.y > b.y ? a.y : b.y;
    int ex = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w, ey = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
    g->clips[g->depth - 1] = (Scissor) { x, y, ex > x ? ex - x : 0, ey > y ? ey - y : 0 };
}

void renderer_pop_clip(Renderer *g) {
    if (g->depth > 1) {
        g->depth--;
    }
}

void renderer_rect(Renderer *g, WorkspaceRect r, float radius, float border, FuiColor fill, FuiColor stroke) {
    const float pad = 2;
    if (r.w <= 0 || r.h <= 0) {
        return;
    }
    Cmd *c = push(g, CMD_SHAPE);
    if (!c) {
        return;
    }
    c->params = (vs_params_t) {
        .rect = { r.x - pad, r.y - pad, r.w + 2 * pad, r.h + 2 * pad },
        .viewport = { g->w, g->h, 0, 0 },
        .fill = { fill.r, fill.g, fill.b, fill.a },
        .stroke = { stroke.r, stroke.g, stroke.b, stroke.a },
        .style = { radius, border, pad, 0 },
    };
}

void renderer_circle(Renderer *g, WorkspaceRect r, float border, FuiColor fill, FuiColor stroke) {
    renderer_rect(g, r, fminf(r.w, r.h) * .5f, border, fill, stroke);
}

void renderer_line(Renderer *g, float x0, float y0, float x1, float y1, float width, FuiColor color) {
    const float pad = 2;
    if (width <= 0) {
        return;
    }
    Cmd *c = push(g, CMD_SHAPE);
    if (!c) {
        return;
    }
    float e = width * .5f + pad;
    float minx = fminf(x0, x1) - e, miny = fminf(y0, y1) - e;
    float w = fabsf(x1 - x0) + 2 * e, h = fabsf(y1 - y0) + 2 * e;
    float cx = minx + w * .5f, cy = miny + h * .5f;
    c->params = (vs_params_t) {
        .rect = { minx, miny, w, h },
        .viewport = { g->w, g->h, 0, 0 },
        .fill = { color.r, color.g, color.b, color.a },
        .stroke = { color.r, color.g, color.b, color.a },
        .style = { width * .5f, 0, pad, 1 },
        .seg = { x0 - cx, y0 - cy, x1 - cx, y1 - cy },
    };
}

static uint32_t pack(FuiColor c) {
    uint32_t r = (uint32_t) lroundf(fminf(fmaxf(c.r, 0), 1) * 255.f);
    uint32_t gr = (uint32_t) lroundf(fminf(fmaxf(c.g, 0), 1) * 255.f);
    uint32_t b = (uint32_t) lroundf(fminf(fmaxf(c.b, 0), 1) * 255.f);
    uint32_t a = (uint32_t) lroundf(fminf(fmaxf(c.a, 0), 1) * 255.f);
    return r | gr << 8 | b << 16 | a << 24;
}

void renderer_set_font_scale(Renderer *g, int n) {
    g->font_scale = n > 0 ? n : 0;
}

/* Device pixels per logical pixel for text rasterization */
static float text_scale(const Renderer *g) {
    return g->font_scale > 0 ? (float) g->font_scale : g->scale;
}

static float raster_size(const Renderer *g, float em) {
    return sfont_size_for_em(g->fonts, g->font, em * text_scale(g));
}

void renderer_text(Renderer *g, float x, float y, const char *s, float size, FuiColor color) {
    if (!s || !*s || size <= 0) {
        return;
    }
    /* Start a new layer unless the previous command was text too. */
    if (!g->count || g->cmds[g->count - 1].kind != CMD_TEXT) {
        Cmd *c = push(g, CMD_TEXT);
        if (!c) {
            return;
        }
        c->layer = ++g->layers;
        sgl_layer(c->layer);
    }
    const Scissor *clip = top(g);
    sgl_scissor_rect(clip->x, clip->y, clip->w, clip->h, true);
    float ts = text_scale(g);
    sfont_draw(g->fonts, g->font, raster_size(g, size), s, strlen(s), roundf(x * g->scale), roundf(y * g->scale),
      g->scale / ts, pack(color));
}

void renderer_measure(Renderer *g, const char *s, float size, float *w, float *h) {
    float ts = text_scale(g), rs = raster_size(g, size), mw = 0, mh = 0;
    sfont_metrics_t m = { 0 };
    sfont_query_metrics(g->fonts, g->font, rs, &m);
    if (s && *s) {
        sfont_measure(g->fonts, g->font, rs, s, strlen(s), &mw, &mh);
    }
    if (w) {
        *w = mw / ts;
    }
    if (h) {
        *h = m.line_height / ts;
    }
}

size_t renderer_ellipsize(Renderer *g, const char *s, float size, float width, char *out, size_t cap) {
    if (!out || !cap) {
        return 0;
    }
    out[0] = 0;
    if (!s) {
        return 0;
    }
    float limit = width + .01f, w = 0, dots = 0;
    size_t n = strlen(s);
    renderer_measure(g, s, size, &w, NULL);
    if (w <= limit && n < cap) {
        memcpy(out, s, n + 1);
        return n;
    }
    renderer_measure(g, "...", size, &dots, NULL);
    if (dots > limit || cap < 4) {
        return 0;
    }
    size_t fitted = 0;
    float fw = 0;
    sfont_fit(g->fonts, g->font, raster_size(g, size), s, n, (limit - dots) * text_scale(g), &fitted, &fw);
    if (fitted > cap - 4) {
        /* Back off to a UTF-8 boundary that fits the buffer */
        fitted = cap - 4;
        while (fitted > 0 && ((unsigned char) s[fitted] & 0xc0) == 0x80) {
            fitted--;
        }
    }
    memcpy(out, s, fitted);
    memcpy(out + fitted, "...", 4);
    return fitted + 3;
}
