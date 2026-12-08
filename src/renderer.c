#include "renderer.h"

#include "shape_hlsl.h"
#include "text_hlsl.h"
#include "vertex_hlsl.h"

#include <SDL3_shadercross/SDL_shadercross.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    float rect[4], viewport[4], fill[4], stroke[4], style[4];
} Uniform;

#define CACHE 512

typedef struct {
    char *key;
    SDL_GPUTexture *tex;
    int w, h;
} Label;

struct Renderer {
    SDL_Window *window;
    SDL_GPUDevice *device;
    SDL_GPUGraphicsPipeline *shape, *text;
    SDL_GPUSampler *sampler;
    TTF_Font *font;
    char *font_path;
    bool claimed, ttf, cross;
    SDL_GPUCommandBuffer *cmd;
    SDL_GPURenderPass *pass;
    Uint32 pw, ph;
    float w, h, scale;
    Label cache[CACHE];
    int count;
};

static SDL_GPUShader *compile_shader(Renderer *g, const char *source, SDL_ShaderCross_ShaderStage stage) {
    SDL_ShaderCross_HLSL_Info hlsl = { .source = source, .entrypoint = "main", .shader_stage = stage };
    size_t length = 0;
    void *bytes = SDL_ShaderCross_CompileSPIRVFromHLSL(&hlsl, &length);
    if (!bytes) {
        return NULL;
    }
    SDL_ShaderCross_SPIRV_Info spirv = {
        .bytecode = bytes,
        .bytecode_size = length,
        .entrypoint = hlsl.entrypoint,
        .shader_stage = stage,
    };
    SDL_ShaderCross_GraphicsShaderMetadata *metadata = SDL_ShaderCross_ReflectGraphicsSPIRV(bytes, length, 0);
    SDL_GPUShader *result =
      metadata ? SDL_ShaderCross_CompileGraphicsShaderFromSPIRV(g->device, &spirv, &metadata->resource_info, 0) : NULL;
    SDL_free(metadata);
    SDL_free(bytes);
    return result;
}

static SDL_GPUGraphicsPipeline *pipeline(Renderer *g, SDL_GPUShader *vs, SDL_GPUShader *fs) {
    SDL_GPUColorTargetDescription target = { .format = SDL_GetGPUSwapchainTextureFormat(g->device, g->window),
        .blend_state = { .src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA,
          .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
          .color_blend_op = SDL_GPU_BLENDOP_ADD,
          .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
          .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
          .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
          .enable_blend = true } };
    SDL_GPUGraphicsPipelineCreateInfo p = { .vertex_shader = vs,
        .fragment_shader = fs,
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .rasterizer_state = { .fill_mode = SDL_GPU_FILLMODE_FILL, .cull_mode = SDL_GPU_CULLMODE_NONE },
        .target_info = { .color_target_descriptions = &target, .num_color_targets = 1 } };
    return SDL_CreateGPUGraphicsPipeline(g->device, &p);
}

static void clear_labels(Renderer *g) {
    for (int i = 0; i < g->count; i++) {
        SDL_ReleaseGPUTexture(g->device, g->cache[i].tex);
        SDL_free(g->cache[i].key);
    }
    g->count = 0;
}

Renderer *renderer_create(SDL_Window *window, const char *font_path) {
    Renderer *g = calloc(1, sizeof *g);
    if (!g) {
        return NULL;
    }
    g->window = window;
    g->font_path = SDL_strdup(font_path);
    if (!g->font_path) {
        goto fail;
    }
    if (!SDL_ShaderCross_Init()) {
        goto fail;
    }
    g->cross = true;
    /* Let SDL select the GPU backend. */
    g->device = SDL_CreateGPUDevice(SDL_ShaderCross_GetHLSLShaderFormats(), true, NULL);
    if (!g->device) {
        goto fail;
    }
    SDL_Log("SDL GPU backend: %s", SDL_GetGPUDeviceDriver(g->device));
    if (!SDL_ClaimWindowForGPUDevice(g->device, window)) {
        goto fail;
    }
    g->claimed = true;
    SDL_GPUShader *vs = compile_shader(g, vertex_hlsl, SDL_SHADERCROSS_SHADERSTAGE_VERTEX);
    SDL_GPUShader *fs = compile_shader(g, shape_hlsl, SDL_SHADERCROSS_SHADERSTAGE_FRAGMENT);
    SDL_GPUShader *ts = compile_shader(g, text_hlsl, SDL_SHADERCROSS_SHADERSTAGE_FRAGMENT);
    if (vs && fs && ts) {
        g->shape = pipeline(g, vs, fs);
        g->text = pipeline(g, vs, ts);
    }
    if (vs) {
        SDL_ReleaseGPUShader(g->device, vs);
    }
    if (fs) {
        SDL_ReleaseGPUShader(g->device, fs);
    }
    if (ts) {
        SDL_ReleaseGPUShader(g->device, ts);
    }
    if (!g->shape || !g->text) {
        goto fail;
    }
    SDL_GPUSamplerCreateInfo si = { .min_filter = SDL_GPU_FILTER_LINEAR,
        .mag_filter = SDL_GPU_FILTER_LINEAR,
        .mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST,
        .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE };
    g->sampler = SDL_CreateGPUSampler(g->device, &si);
    if (!g->sampler) {
        goto fail;
    }
    if (!TTF_Init()) {
        goto fail;
    }
    g->ttf = true;
    g->font = TTF_OpenFont(font_path, 14);
    if (!g->font) {
        goto fail;
    }
    g->scale = 1;
    return g;
fail:
    SDL_Log("GPU initialization: %s", SDL_GetError());
    renderer_destroy(g);
    return NULL;
}

void renderer_destroy(Renderer *g) {
    if (!g) {
        return;
    }
    if (g->device) {
        SDL_WaitForGPUIdle(g->device);
        clear_labels(g);
        if (g->shape) {
            SDL_ReleaseGPUGraphicsPipeline(g->device, g->shape);
        }
        if (g->text) {
            SDL_ReleaseGPUGraphicsPipeline(g->device, g->text);
        }
        if (g->sampler) {
            SDL_ReleaseGPUSampler(g->device, g->sampler);
        }
        if (g->claimed) {
            SDL_ReleaseWindowFromGPUDevice(g->device, g->window);
        }
        SDL_DestroyGPUDevice(g->device);
    }
    if (g->font) {
        TTF_CloseFont(g->font);
    }
    if (g->ttf) {
        TTF_Quit();
    }
    if (g->cross) {
        SDL_ShaderCross_Quit();
    }
    SDL_free(g->font_path);
    free(g);
}

bool renderer_begin(Renderer *g, float w, float h, SDL_FColor clear_color) {
    if (w <= 0 || h <= 0) {
        return false;
    }
    g->w = w;
    g->h = h;
    g->cmd = SDL_AcquireGPUCommandBuffer(g->device);
    if (!g->cmd) {
        return false;
    }
    SDL_GPUTexture *swap = NULL;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(g->cmd, g->window, &swap, &g->pw, &g->ph) || !swap) {
        SDL_SubmitGPUCommandBuffer(g->cmd);
        g->cmd = NULL;
        return false;
    }
    float scale = (float) g->ph / h;
    if (fabsf(scale - g->scale) > .01f) {
        clear_labels(g);
        if (TTF_SetFontSize(g->font, 14 * scale)) {
            g->scale = scale;
        }
    }
    SDL_GPUColorTargetInfo ci = {
        .texture = swap, .clear_color = clear_color, .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE
    };
    g->pass = SDL_BeginGPURenderPass(g->cmd, &ci, 1, NULL);
    if (!g->pass) {
        SDL_SubmitGPUCommandBuffer(g->cmd);
        g->cmd = NULL;
        return false;
    }
    return true;
}

bool renderer_end(Renderer *g) {
    SDL_EndGPURenderPass(g->pass);
    g->pass = NULL;
    bool ok = SDL_SubmitGPUCommandBuffer(g->cmd);
    g->cmd = NULL;
    return ok;
}

void renderer_clip(Renderer *g, WorkspaceRect r) {
    float sx = g->pw / g->w, sy = g->ph / g->h;
    int x = (int) floorf(r.x * sx), y = (int) floorf(r.y * sy), ex = (int) ceilf((r.x + r.w) * sx),
        ey = (int) ceilf((r.y + r.h) * sy);
    x = SDL_clamp(x, 0, (int) g->pw);
    y = SDL_clamp(y, 0, (int) g->ph);
    ex = SDL_clamp(ex, x, (int) g->pw);
    ey = SDL_clamp(ey, y, (int) g->ph);
    SDL_Rect s = { x, y, ex - x, ey - y };
    SDL_SetGPUScissor(g->pass, &s);
}

static void draw(Renderer *g, WorkspaceRect r, float radius, float border, float pad, SDL_FColor fill,
  SDL_FColor stroke, SDL_GPUTexture *tex) {
    if (r.w <= 0 || r.h <= 0) {
        return;
    }
    Uniform u = {
        .rect = { r.x - pad, r.y - pad, r.w + 2 * pad, r.h + 2 * pad },
        .viewport = { g->w, g->h, 0, 0 },
        .fill = { fill.r, fill.g, fill.b, fill.a },
        .stroke = { stroke.r, stroke.g, stroke.b, stroke.a },
        .style = { radius, border, pad, 0 },
    };
    SDL_BindGPUGraphicsPipeline(g->pass, tex ? g->text : g->shape);
    if (tex) {
        SDL_GPUTextureSamplerBinding b = { .texture = tex, .sampler = g->sampler };
        SDL_BindGPUFragmentSamplers(g->pass, 0, &b, 1);
    }
    SDL_PushGPUVertexUniformData(g->cmd, 0, &u, sizeof u);
    SDL_DrawGPUPrimitives(g->pass, 6, 1, 0, 0);
}

void renderer_rect(Renderer *g, WorkspaceRect r, float radius, float border, SDL_FColor fill, SDL_FColor stroke) {
    draw(g, r, radius, border, 2, fill, stroke, NULL);
}

/* Cached whole-label masks. Upload is submitted on a separate command buffer
   before the frame command buffer, so it is ready when the frame executes. */
static Label *label(Renderer *g, const char *s) {
    for (int i = 0; i < g->count; i++) {
        if (!strcmp(g->cache[i].key, s)) {
            return &g->cache[i];
        }
    }
    if (g->count == CACHE) {
        return NULL;
    }
    SDL_Surface *raw = TTF_RenderText_Blended(g->font, s, 0, (SDL_Color) { 255, 255, 255, 255 });
    if (!raw) {
        return NULL;
    }
    SDL_Surface *surf = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(raw);
    if (!surf) {
        return NULL;
    }
    int w = surf->w, h = surf->h;
    Uint32 row_pixels = ((Uint32) w + 63u) & ~63u;
    Uint32 size = row_pixels * (Uint32) h * 4u;
    SDL_GPUTextureCreateInfo ti = { .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER,
        .width = w,
        .height = h,
        .layer_count_or_depth = 1,
        .num_levels = 1 };
    SDL_GPUTexture *tex = SDL_CreateGPUTexture(g->device, &ti);
    SDL_GPUTransferBufferCreateInfo bi = { .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = size };
    SDL_GPUTransferBuffer *tb = SDL_CreateGPUTransferBuffer(g->device, &bi);
    bool ok = false;
    if (tex && tb) {
        Uint8 *p = SDL_MapGPUTransferBuffer(g->device, tb, false);
        if (p) {
            for (int y = 0; y < h; y++) {
                memcpy(
                  p + (size_t) y * row_pixels * 4, (Uint8 *) surf->pixels + (size_t) y * surf->pitch, (size_t) w * 4);
            }
            SDL_UnmapGPUTransferBuffer(g->device, tb);
            SDL_GPUCommandBuffer *c = SDL_AcquireGPUCommandBuffer(g->device);
            if (c) {
                SDL_GPUCopyPass *cp = SDL_BeginGPUCopyPass(c);
                if (cp) {
                    SDL_GPUTextureTransferInfo src = {
                        .transfer_buffer = tb, .pixels_per_row = row_pixels, .rows_per_layer = h
                    };
                    SDL_GPUTextureRegion dst = { .texture = tex, .w = w, .h = h, .d = 1 };
                    SDL_UploadToGPUTexture(cp, &src, &dst, false);
                    SDL_EndGPUCopyPass(cp);
                    ok = SDL_SubmitGPUCommandBuffer(c);
                } else {
                    SDL_CancelGPUCommandBuffer(c);
                }
            }
        }
    }
    if (tb) {
        SDL_ReleaseGPUTransferBuffer(g->device, tb);
    }
    SDL_DestroySurface(surf);
    char *key = ok ? SDL_strdup(s) : NULL;
    if (!key) {
        if (tex) {
            SDL_ReleaseGPUTexture(g->device, tex);
        }
        return NULL;
    }
    Label *l = &g->cache[g->count++];
    *l = (Label) { key, tex, w, h };
    return l;
}

void renderer_text(Renderer *g, float x, float y, const char *s, SDL_FColor color) {
    if (!s || !*s) {
        return;
    }
    Label *l = label(g, s);
    if (l) {
        draw(g, (WorkspaceRect) { x, y, l->w / g->scale, l->h / g->scale }, 0, 0, 0, color, color, l->tex);
    }
}
