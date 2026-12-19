#if defined(SOKOL_IMPL) && !defined(SOKOL_FONT_IMPL)
#define SOKOL_FONT_IMPL
#endif
#ifndef SOKOL_FONT_INCLUDED
/*
    CUSTOM Sokol Styled Font Implementation (not an official sokol header)

    sokol_font.h - on-demand font atlases for sokol_gfx.h and sokol_gl.h

    sokol_font supports TrueType and OpenType CFF1 fonts from memory,
    rasterizes glyphs as needed, and draws UTF-8 text with sokol-gl. Font
    decoding, rasterization, and caching are all handled in this header.

    Do this:
        #define SOKOL_IMPL or
        #define SOKOL_FONT_IMPL
    before you include this file in *one* C or C++ file to create the
    implementation.

    SOKOL_IMPL also enables the implementation. Include sokol_gfx.h and
    sokol_gl.h before this header in the implementation translation unit.
    Other translation units can include the API declarations from C or C++.
    Link with sokol-gfx, sokol-gl and the platform's math library where
    required.

    Optionally override the public symbol prefixes:

    SOKOL_FONT_API_DECL - public declaration prefix (default: extern, or
                          dllimport/dllexport when SOKOL_DLL is set)
    SOKOL_API_DECL      - fallback for SOKOL_FONT_API_DECL
    SOKOL_API_IMPL      - public definition prefix (default: empty)

    To customize memory allocation and receive diagnostics, set the optional
    allocator and logger fields of sfont_desc_t. Both allocator callbacks
    must be supplied together. By default, malloc/realloc/free are used and
    no diagnostics are logged. Always zero-initialize sfont_desc_t before
    filling selected fields.

    HOW TO
    ======

    1. Call sg_setup() and sgl_setup(), then create a font context:

            sfont_create(NULL)

       Pass an sfont_desc_t to choose the atlas dimensions and options.
       Check for NULL before using the context. Use the same sokol-gl
       context for creation and drawing.

    2. Register a font from memory:

            sfont_font_t font = sfont_add_font(ctx, font_bytes, font_length,
                                               false)

       A nonzero font.id identifies the font in this context. Font bytes
       are not copied. Keep them valid and unchanged until sfont_destroy().

    3. Set the desired sokol-gl projection and modelview matrices. For
       top-left framebuffer coordinates with Y increasing downward, use
       this sequence at the start of the frame:

            sgl_defaults()
            sgl_matrix_mode_projection()
            sgl_ortho(0, framebuffer_width, framebuffer_height, 0, -1, 1)
            sgl_matrix_mode_modelview()

       Measure and queue a label at (20, 32) in that coordinate system:

            sfont_measure(ctx, font, 18.0f, text, text_length, &width, &height)
            sfont_draw(ctx, font, 18.0f, text, text_length, 20.0f, 32.0f,
                1.0f, 0xffffffffu)

       Here text is a UTF-8 byte buffer and text_length is its length in
       bytes, excluding any terminator. Check each result for SFONT_OK.
       The color uses the same packing as sgl_v2f_t2f_c1i(), with red in
       the low byte and alpha in the high byte.

    4. After the last draw for the frame, call sfont_flush() once to upload
       new glyphs, then submit inside a sokol-gfx render pass:

            sfont_flush(ctx)
            sg_begin_pass(&pass)
            sgl_draw()
            sg_end_pass()
            sg_commit()

       For a custom sokol-gl context, submit with sgl_context_draw().
       Use sgl_draw_layer() or sgl_context_draw_layer() for nonzero layers.

    5. After submitting the last frame that uses the font context, call
       sfont_destroy() before sgl_shutdown() and sg_shutdown().

    FONT DECODING AND RASTERIZATION
    ===============================

    Font tables are read directly from the supplied bytes. Unicode cmap
    tables select glyphs. Symbol cmaps are used as a fallback, with code
    points below 256 also tried in the U+F000 private range. Vertical
    metrics come from hhea, or from OS/2 when USE_TYPO_METRICS is set or
    hhea has no ascender and descender.

    Kerning uses the GPOS kern feature when the font has one, otherwise the
    legacy kern table (Microsoft and Apple versions). The choice is made
    once per font. Text script is not detected, so the GPOS kern lookups of
    every script's default language system are combined. Each lookup only
    applies to the glyphs it covers.

    TrueType glyphs use quadratic outlines and may contain transformed
    components. CFF1 glyphs use Type 2 charstrings, cubic outlines, the
    font matrix, and seac accented characters. Outlines are flattened into
    short line segments. Pixel coverage is computed exactly from the signed
    area of each segment (nonzero filling for ordinary fonts). Glyph
    hinting is not applied.

    Smooth fonts map coverage through an optional gamma curve. Pixelated
    fonts keep linear coverage, which is fully on or off wherever outlines
    sit on the pixel grid.

    TEXT LAYOUT
    ===========

    Size is the ascender-to-descender height in pixels, not a point size.
    Use sfont_size_for_em() to convert an em size. Valid sizes are 0.2
    through 3276. Smooth fonts round sizes to tenths of a pixel for
    caching. Pixelated fonts use the exact size, so pixel grids stay exact.
    The draw position is the top-left of the first line. Text uses UTF-8.
    Invalid bytes and embedded NULs use the replacement character. LF and
    CRLF start new lines. Tab advances to the next multiple of four space
    widths. Other control characters are skipped. Missing code points use
    glyph zero.

    Layout uses the default font instance, horizontal advances and pair
    kerning in input order. It does not perform shaping, bidirectional
    reordering, font fallback, or automatic word wrapping. Smooth fonts
    accumulate fractional advances and round each glyph to the pixel grid.
    Pixelated fonts round every advance.

    sfont_measure() returns the widest line advance and total line height,
    including empty lines and a trailing newline. Zero-length text measures
    (0, 0). Either output pointer may be NULL. Measurements are in raster
    pixels. If needed multiply them by the scale used in sfont_draw().
    Draw scale must be positive and finite.

    sfont_fit() reports the byte count of the longest prefix on the first
    line that fits the supplied width. A line break is not included in that
    prefix, even when max_width is infinite. It does not split UTF-8 code
    points. Negative or NaN widths do not fit any bytes.

    sfont_query_metrics() reports the ascender, descender, line gap, line
    height, and baseline offset that layout uses at a given size.

    For smooth HiDPI text, rasterize at the display density and draw with
    scale 1. For pixelated text, register the font with pixelated=true,
    rasterize at a size from sfont_size_for_em(), and draw at an integer
    scale. Pass whole-pixel x and y positions for crisp results.

    GLYPH CACHE AND ATLASES
    =======================

    Glyphs are cached by font, glyph index and size. Drawing adds missing
    glyphs to horizontal shelves with a one-pixel transparent border.
    Cached glyphs stay in place until the cache is cleared.

    A context allocates one atlas per filtering mode in use (see
    sfont_filter_t). Atlas dimensions default to 1024x1024. The width must
    be a multiple of 64 for aligned staging-buffer uploads. Both dimensions
    must fit sg_query_limits().max_image_size_2d. Atlases must also fit the
    staging upload's signed 32-bit pitch limits. They have fixed sizes and
    do not grow.

    The CPU copy of an atlas stores one byte per pixel. On the GL and GLES3
    backends the GPU texture is single channel (R8) and drawn with a small
    custom shader. Other backends upload an RGBA8 texture through the
    default sokol-gl shader.

    SFONT_ATLAS_FULL means the remaining atlas space cannot hold a glyph.
    Submit pending sokol-gl draw commands and clear the cache between frames
    before retrying, or set sfont_desc_t.clear_when_full to let the context
    clear itself at the first draw after the next sfont_flush(). Do not
    clear the cache while queued draw commands still reference cached
    glyphs, since their UVs would be stale. Glyphs that are larger than the
    whole atlas are drawn as blanks and logged once.

    Glyphs whose outlines are malformed or unsupported are cached as blanks
    and logged once. The rest of the string is still drawn.

    sfont_query_cache_info() reports cache usage. Drawing caches visible
    glyphs before recording any quads. A failed draw can therefore leave
    glyphs cached but will not queue a partial string. Call sfont_flush()
    outside a render pass after all text drawing and before sgl_draw().
    Flushing uploads the changed atlas rows. A sokol-gfx staging buffer can
    be uploaded once per frame, so glyphs first drawn after sfont_flush()
    appear in the next frame.

    sfont_draw_clipped() skips glyphs whose approximate horizontal bounds
    are entirely outside the requested range. It does not clip partially
    visible quads. Use a rendering scissor for hard clipping.

    Text uses the active sokol-gl matrices, layer, context and draw buffers.
    sfont_draw() restores the previous pipeline but leaves texturing
    disabled. Use sgl_error() to inspect sokol-gl draw buffer errors.

    MIXING TEXT WITH OTHER DRAWS
    ============================

    sgl_draw() submits all queued text at once. To interleave text with
    draws from your own sokol-gfx pipelines, record the frame first and
    replay it in order:

        - while recording, give each run of consecutive text calls its own
          layer with sgl_layer(n), and set sgl_scissor_rect() inside that
          layer if the text needs clipping
        - remember where each layer falls among your own draw commands
        - call sfont_flush(), then begin the pass
        - replay your commands, calling sgl_draw_layer(n) at each text run
        - re-apply your pipeline and scissor after every sgl_draw_layer()

    Recording before the pass also means newly cached glyphs are uploaded
    by that sfont_flush() and appear in the same frame.

    LIMITATIONS
    ===========

    Supported outlines are TrueType glyf and OpenType CFF1. Collections,
    WOFF/WOFF2, CFF2, color glyphs, and variable-font axis changes are not
    supported. Font data must be trusted. Bounds checks are present, but
    this is not a hardened decoder for hostile font files.

    LICENSE
    =======
    zlib/libpng license

    Copyright (c) 2026 Tiago Ferreira

    This software is provided 'as-is', without any express or implied warranty.
    In no event will the authors be held liable for any damages arising from the
    use of this software.

    Permission is granted to anyone to use this software for any purpose,
    including commercial applications, and to alter it and redistribute it
    freely, subject to the following restrictions:

        1. The origin of this software must not be misrepresented; you must not
        claim that you wrote the original software. If you use this software in
        a product, an acknowledgment in the product documentation would be
        appreciated but is not required.

        2. Altered source versions must be plainly marked as such, and must not
        be misrepresented as being the original software.

        3. This notice may not be removed or altered from any source
        distribution.
*/
#define SOKOL_FONT_INCLUDED (1)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(SOKOL_API_DECL) && !defined(SOKOL_FONT_API_DECL)
#define SOKOL_FONT_API_DECL SOKOL_API_DECL
#endif
#ifndef SOKOL_FONT_API_DECL
#if defined(_WIN32) && defined(SOKOL_DLL) && defined(SOKOL_FONT_IMPL)
#define SOKOL_FONT_API_DECL __declspec(dllexport)
#elif defined(_WIN32) && defined(SOKOL_DLL)
#define SOKOL_FONT_API_DECL __declspec(dllimport)
#else
#define SOKOL_FONT_API_DECL extern
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Opaque font and glyph cache associated with a sokol-gl context. */
typedef struct sfont_context_t sfont_context_t;

/* Context-local font handle. id 0 is invalid. */
typedef struct sfont_font_t {
  uint32_t id;
} sfont_font_t;

/* Custom allocation matches the alloc/free pair used by Sokol utilities. */
typedef struct sfont_allocator_t {
  void *(*alloc_fn)(size_t size, void *user_data);
  void (*free_fn)(void *ptr, void *user_data);
  void *user_data;
} sfont_allocator_t;

typedef enum sfont_log_item_t {
  SFONT_LOGITEM_INVALID_DESC,
  SFONT_LOGITEM_ALLOC_FAILED,
  SFONT_LOGITEM_INVALID_FONT_DATA,
  SFONT_LOGITEM_GFX_FAILED,
  SFONT_LOGITEM_ATLAS_FULL,
  SFONT_LOGITEM_RASTER_FAILED,
  SFONT_LOGITEM_GLYPH_TOO_LARGE,
} sfont_log_item_t;

/* Log levels follow Sokol: 0=panic, 1=error, 2=warning, 3=info. */
typedef struct sfont_logger_t {
  void (*func)(const char *tag, uint32_t log_level, uint32_t log_item_id,
               const char *message_or_null, uint32_t line_nr,
               const char *filename_or_null, void *user_data);
  void *user_data;
} sfont_logger_t;

/* Zero-initialize this descriptor, then set any desired fields. */
typedef struct sfont_desc_t {
  int atlas_width;             // default: 1024, must be a multiple of 64
  int atlas_height;            // default: 1024, minimum: 3
  bool clear_when_full;        // clear after the next flush once full
  float gamma;                 // smooth coverage gamma, default: 1 (linear)
  sfont_allocator_t allocator; // [optional] both callbacks required together
  sfont_logger_t logger;       // [optional] default: silent
} sfont_desc_t;

typedef enum sfont_result_t {
  SFONT_OK,               // operation succeeded
  SFONT_INVALID_CONTEXT,  // context is NULL
  SFONT_INVALID_FONT,     // font handle is not registered in the context
  SFONT_INVALID_SIZE,     // size is outside the valid raster range
  SFONT_INVALID_TEXT,     // missing text buffer
  SFONT_INVALID_ARGUMENT, // bad position, scale, width or output buffer
  SFONT_MISSING_GLYPH,    // icon text maps to a missing or empty glyph
  SFONT_ATLAS_FULL,       // remaining atlas space cannot hold a glyph
  SFONT_RASTER_FAILED,    // icon outline is invalid or unsupported
  SFONT_OUT_OF_MEMORY,    // a CPU allocation failed
} sfont_result_t;

/* Atlas index for each filtering mode. */
typedef enum sfont_filter_t {
  SFONT_FILTER_SMOOTH,    // linear filtering, antialiased coverage
  SFONT_FILTER_PIXELATED, // nearest filtering, linear coverage
  SFONT_FILTER_COUNT,
} sfont_filter_t;

typedef struct sfont_cache_info_t {
  size_t font_count;
  size_t glyph_count;
  int atlas_width;
  int atlas_height;
  bool single_channel; // GPU atlases use R8 instead of RGBA8
  int used_height[SFONT_FILTER_COUNT];
  int shelf_count[SFONT_FILTER_COUNT];
} sfont_cache_info_t;

/* Vertical metrics in raster pixels at a given size. */
typedef struct sfont_metrics_t {
  float ascender;    // distance above the baseline
  float descender;   // distance below the baseline
  float line_gap;    // extra space between lines
  float line_height; // advance from one line to the next, rounded
  float baseline;    // offset from the line top to the baseline, rounded
} sfont_metrics_t;

/* Create a context. NULL or zero fields select the defaults. */
SOKOL_FONT_API_DECL sfont_context_t *sfont_create(const sfont_desc_t *desc);

/* Release the context and its CPU and graphics resources. */
SOKOL_FONT_API_DECL void sfont_destroy(sfont_context_t *ctx);

/* Register font bytes (borrowed, not copied). Returns id 0 on failure. */
SOKOL_FONT_API_DECL sfont_font_t sfont_add_font(sfont_context_t *ctx,
                                                const void *bytes,
                                                size_t length, bool pixelated);

/* Convert an em size in pixels to an ascender-to-descender size. */
SOKOL_FONT_API_DECL float sfont_size_for_em(const sfont_context_t *ctx,
                                            sfont_font_t font, float em_size);

/* Report the vertical metrics layout uses at this size. */
SOKOL_FONT_API_DECL sfont_result_t
sfont_query_metrics(const sfont_context_t *ctx, sfont_font_t font, float size,
                    sfont_metrics_t *metrics);

/* Measure text in raster pixels without allocating glyphs. */
SOKOL_FONT_API_DECL sfont_result_t sfont_measure(const sfont_context_t *ctx,
                                                 sfont_font_t font, float size,
                                                 const char *text,
                                                 size_t length, float *width,
                                                 float *height);

/* Fit a complete UTF-8 prefix into the width, stopping before the first LF. */
SOKOL_FONT_API_DECL sfont_result_t sfont_fit(const sfont_context_t *ctx,
                                             sfont_font_t font, float size,
                                             const char *text, size_t length,
                                             float max_width, size_t *fitted,
                                             float *width);

/* Queue text quads using the active sokol-gl matrices. */
SOKOL_FONT_API_DECL sfont_result_t sfont_draw(sfont_context_t *ctx,
                                              sfont_font_t font, float size,
                                              const char *text, size_t length,
                                              float x, float y, float scale,
                                              uint32_t rgba);

/* Cull glyphs outside [left, right]. Partially visible quads are kept. */
SOKOL_FONT_API_DECL sfont_result_t
sfont_draw_clipped(sfont_context_t *ctx, sfont_font_t font, float size,
                   const char *text, size_t length, float x, float y,
                   float scale, uint32_t rgba, float left, float right);

/* Rasterize centered white ink. rgba holds at least width*height*4 bytes. */
SOKOL_FONT_API_DECL sfont_result_t sfont_raster_icon(sfont_context_t *ctx,
                                                     sfont_font_t font,
                                                     const char *text,
                                                     size_t length,
                                                     uint8_t *rgba, int width,
                                                     int height);

/* Discard cached glyphs between frames. */
SOKOL_FONT_API_DECL void sfont_clear_cache(sfont_context_t *ctx);

/* Inspect cached glyphs and atlas shelf usage. NULL returns zeroes. */
SOKOL_FONT_API_DECL sfont_cache_info_t
sfont_query_cache_info(const sfont_context_t *ctx);

/* Upload changed atlas rows before opening the pass. */
SOKOL_FONT_API_DECL void sfont_flush(sfont_context_t *ctx);

#ifdef __cplusplus
} /* extern "C" */
inline sfont_context_t *sfont_create(const sfont_desc_t &desc) {
  return sfont_create(&desc);
}
#endif
#endif /* SOKOL_FONT_INCLUDED */

/*-- IMPLEMENTATION ----------------------------------------------------------*/
#if defined(SOKOL_FONT_IMPL) && !defined(SOKOL_FONT_IMPL_INCLUDED)
#define SOKOL_FONT_IMPL_INCLUDED (1)

#if !defined(SOKOL_GFX_INCLUDED)
#error "Please include sokol_gfx.h before sokol_font.h"
#endif
#if !defined(SOKOL_GL_INCLUDED)
#error "Please include sokol_gl.h before sokol_font.h"
#endif
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifndef SOKOL_API_IMPL
#define SOKOL_API_IMPL
#endif

/* C99 compound literals compat for C++11/17 */
// clang-format off
#ifdef __cplusplus
#define _sfont_literal(type, ...) type{__VA_ARGS__}
#else
#define _sfont_literal(type, ...) (type){__VA_ARGS__}
#endif
// clang-format on

/* Single-channel atlases need a custom shader, provided for GL only. */
#if defined(SOKOL_GLCORE) || defined(SOKOL_GLES3)
#define _SFONT_R8_SHADER (1)
#endif

#define _SFONT_MAX_EDGES (1u << 20)
#define _SFONT_MAX_KERN_LOOKUPS 32

typedef struct {
  const uint8_t *data;
  size_t size;
} _sfont_bytes;

typedef struct {
  float x, y;
} _sfont_vec;

typedef struct {
  _sfont_vec a, b;
} _sfont_edge;

typedef struct {
  _sfont_edge *edges;
  size_t count, capacity;
  float scale, offset_x;
  const sfont_allocator_t *allocator;
  bool failed, out_of_memory;
} _sfont_path;

typedef struct {
  _sfont_bytes table;
  uint32_t count;
  uint8_t offset_size;
  size_t data_start;
} _sfont_cff_index;

/* Predefined CFF charsets, plus custom charset data. */
enum {
  _SFONT_CHARSET_ISO_ADOBE,
  _SFONT_CHARSET_EXPERT,
  _SFONT_CHARSET_EXPERT_SUBSET,
  _SFONT_CHARSET_CUSTOM,
};

typedef struct {
  _sfont_bytes bytes, select, charset;
  _sfont_cff_index chars, globals, locals, dicts;
  unsigned charset_kind, glyph_count;
  float unit_x, unit_y; /* font matrix relative to head.unitsPerEm */
} _sfont_cff;

typedef struct {
  _sfont_bytes cmap, hmtx, loca, glyf, kern, gpos_lookups;
  _sfont_cff cff;
  int ascender, descender, line_gap, span, units_per_em, glyph_count,
      metric_count;
  unsigned kern_lookup_count;
  uint16_t kern_lookups[_SFONT_MAX_KERN_LOOKUPS];
  bool long_loca, pixelated, cmap_symbol;
} _sfont_face;

/* Cache entry states. Blank and full entries stop repeated raster work. */
enum {
  _SFONT_GLYPH_READY,
  _SFONT_GLYPH_BLANK,
  _SFONT_GLYPH_FULL,
};

typedef struct {
  uint32_t font_key, size, index;
  int left, top, x, y, width, height;
  uint8_t state;
} _sfont_glyph;

typedef struct {
  int x, y, height;
} _sfont_shelf;

typedef struct {
  sg_image image;
  sg_view view;
  sg_sampler sampler;
  sg_buffer staging;
  uint8_t *pixels; /* one coverage byte per pixel */
  uint8_t *upload; /* RGBA rows for backends without the R8 shader */
  _sfont_shelf *shelves;
  int shelf_count, used_height, dirty_start, dirty_end;
  bool full_logged;
} _sfont_atlas;

/* Quad recorded during layout and emitted once the whole string is ready. */
typedef struct {
  float x0, y0, x1, y1, u0, v0, u1, v1;
} _sfont_rect;

struct sfont_context_t {
  sfont_allocator_t allocator;
  sfont_logger_t logger;
  _sfont_face *faces;
  size_t face_count, face_capacity;
  _sfont_glyph *glyphs;
  size_t glyph_count, glyph_capacity;
  _sfont_rect *rects;
  size_t rect_count, rect_capacity;
  int width, height;
  bool single_channel, clear_when_full, clear_pending;
  uint32_t flush_count, full_flush;
  sg_shader shader;
  sgl_pipeline pipeline;
  uint8_t lut[SFONT_FILTER_COUNT][256]; /* coverage to alpha */
  _sfont_atlas atlases[SFONT_FILTER_COUNT];
};

static void _sfont_log(const sfont_logger_t *logger, uint32_t level,
                       sfont_log_item_t item, const char *message,
                       uint32_t line) {
  if (logger && logger->func) {
    logger->func("sfont", level, (uint32_t)item, message, line, "sokol_font.h",
                 logger->user_data);
  }
}

#define _SFONT_LOG(logger, item, message)                                      \
  _sfont_log(logger, 1, item, message, __LINE__)
#define _SFONT_WARN(logger, item, message)                                     \
  _sfont_log(logger, 2, item, message, __LINE__)

static void *_sfont_alloc(const sfont_allocator_t *allocator, size_t size) {
  if (!size) {
    return NULL;
  }
  return allocator && allocator->alloc_fn
             ? allocator->alloc_fn(size, allocator->user_data)
             : malloc(size);
}

static void *_sfont_alloc_clear(const sfont_allocator_t *allocator,
                                size_t size) {
  void *ptr = _sfont_alloc(allocator, size);
  if (ptr) {
    memset(ptr, 0, size);
  }
  return ptr;
}

static void _sfont_free(const sfont_allocator_t *allocator, void *ptr) {
  if (!ptr) {
    return;
  }
  if (allocator && allocator->free_fn) {
    allocator->free_fn(ptr, allocator->user_data);
  } else {
    free(ptr);
  }
}

/* SFNT access: bounded slices avoid reading past truncated font tables. */

#define _SFONT_TAG(a, b, c, d)                                                 \
  ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 |            \
   (uint32_t)(d))

static bool _sfont_has(_sfont_bytes s, size_t offset, size_t size) {
  return offset <= s.size && size <= s.size - offset;
}

static _sfont_bytes _sfont_slice(_sfont_bytes s, size_t offset, size_t size) {
  return s.data && _sfont_has(s, offset, size)
             ? _sfont_literal(_sfont_bytes, s.data + offset, size)
             : _sfont_literal(_sfont_bytes, 0);
}

static _sfont_bytes _sfont_tail(_sfont_bytes s, size_t offset) {
  return _sfont_has(s, offset, 0) ? _sfont_slice(s, offset, s.size - offset)
                                  : _sfont_literal(_sfont_bytes, 0);
}

static uint32_t _sfont_uint(_sfont_bytes s, size_t offset, unsigned size) {
  uint32_t value = 0;
  if (_sfont_has(s, offset, size)) {
    for (unsigned i = 0; i < size; i++) {
      value = (value << 8) | s.data[offset + i];
    }
  }
  return value;
}

static unsigned _sfont_u16(_sfont_bytes s, size_t offset) {
  return _sfont_uint(s, offset, 2);
}

static int _sfont_i16(_sfont_bytes s, size_t offset) {
  return (int16_t)_sfont_u16(s, offset);
}

static uint32_t _sfont_u32(_sfont_bytes s, size_t offset) {
  return _sfont_uint(s, offset, 4);
}

static _sfont_bytes _sfont_table(_sfont_bytes font, uint32_t tag) {
  unsigned count = _sfont_u16(font, 4);
  if (!_sfont_has(font, 12, (size_t)count * 16)) {
    return _sfont_literal(_sfont_bytes, 0);
  }

  for (unsigned i = 0; i < count; i++) {
    size_t offset = 12 + (size_t)i * 16;
    if (_sfont_u32(font, offset) == tag) {
      return _sfont_slice(font, _sfont_u32(font, offset + 8),
                          _sfont_u32(font, offset + 12));
    }
  }
  return _sfont_literal(_sfont_bytes, 0);
}


static _sfont_bytes _sfont_cmap(_sfont_bytes table, bool *symbol) {
  _sfont_bytes best = {0};
  /* Prefer Unicode 32-bit subtables, then BMP format 4, then simple maps,
     then Windows Symbol maps. */
  int priority = 0;
  *symbol = false;
  unsigned count = _sfont_u16(table, 2);
  if (!_sfont_has(table, 4, (size_t)count * 8)) {
    return best;
  }

  for (unsigned i = 0; i < count; i++) {
    size_t offset = 4 + (size_t)i * 8;
    unsigned platform = _sfont_u16(table, offset);
    unsigned encoding = _sfont_u16(table, offset + 2);
    bool is_symbol = platform == 3 && encoding == 0;
    if (platform != 0 && !is_symbol &&
        !(platform == 3 && (encoding == 1 || encoding == 10))) {
      continue;
    }
    _sfont_bytes map = _sfont_tail(table, _sfont_u32(table, offset + 4));
    unsigned format = _sfont_u16(map, 0);
    int rank = 0;
    if (format == 12 || format == 13) {
      map = _sfont_slice(map, 0, _sfont_u32(map, 4));
      if (map.size >= 16 && _sfont_u32(map, 12) <= (map.size - 16) / 12) {
        rank = 4;
      }
    } else if (format == 4) {
      /* The 16-bit length overflows in large tables, so keep the tail. */
      unsigned n = _sfont_u16(map, 6) / 2;
      if (n && _sfont_has(map, 16, 8 * (size_t)n)) {
        rank = 3;
      }
    } else if (format == 6 || format == 0) {
      map = _sfont_slice(map, 0, _sfont_u16(map, 2));
      if ((format == 0 && map.size >= 262) ||
          (format == 6 && map.size >= 10 &&
           _sfont_has(map, 10, 2 * (size_t)_sfont_u16(map, 8)))) {
        rank = 2;
      }
    }
    if (rank && is_symbol) {
      rank = 1;
    }
    if (rank > priority) {
      best = map;
      priority = rank;
      *symbol = is_symbol;
    }
  }
  return best;
}

static uint32_t _sfont_map(_sfont_bytes map, uint32_t cp) {
  /* cmap 12/13 use ordered 32-bit ranges. Format 4 uses BMP segments. */
  unsigned format = _sfont_u16(map, 0);
  if (format == 12 || format == 13) {
    uint32_t low = 0, high = _sfont_u32(map, 12);
    while (low < high) {
      uint32_t mid = low + (high - low) / 2;
      size_t at = 16 + (size_t)mid * 12;
      uint32_t first = _sfont_u32(map, at), last = _sfont_u32(map, at + 4);
      if (cp < first) {
        high = mid;
      } else if (cp > last) {
        low = mid + 1;
      } else {
        uint32_t glyph = _sfont_u32(map, at + 8);
        uint32_t delta = format == 12 ? cp - first : 0;
        return glyph <= UINT16_MAX && delta <= UINT16_MAX - glyph
                   ? glyph + delta
                   : 0;
      }
    }
  } else if (format == 4 && cp <= UINT16_MAX) {
    unsigned n = _sfont_u16(map, 6) / 2;
    unsigned low = 0, high = n;
    while (low < high) {
      unsigned mid = low + (high - low) / 2;
      if (cp > _sfont_u16(map, 14 + 2 * mid)) {
        low = mid + 1;
      } else {
        high = mid;
      }
    }
    if (low < n && cp >= _sfont_u16(map, 16 + 2 * (n + low))) {
      unsigned start = _sfont_u16(map, 16 + 2 * (n + low));
      unsigned delta = _sfont_u16(map, 16 + 2 * (2 * n + low));
      size_t at = 16 + 2 * (3 * (size_t)n + low);
      unsigned offset = _sfont_u16(map, at);
      if (!offset) {
        return (uint16_t)(cp + delta);
      }

      unsigned glyph = _sfont_u16(map, at + offset + 2 * (cp - start));
      if (glyph) {
        return (uint16_t)(glyph + delta);
      }
    }
  } else if (format == 6) {
    unsigned first = _sfont_u16(map, 6);
    if (cp >= first && cp - first < _sfont_u16(map, 8)) {
      return _sfont_u16(map, 10 + 2 * (cp - first));
    }

  } else if (format == 0 && cp < 256) {
    return _sfont_uint(map, 6 + cp, 1);
  }

  return 0;
}

/* Outline geometry: flatten quadratic/cubic segments into directed edges. */

static void *_sfont_reserve(const sfont_allocator_t *allocator, void *data,
                            size_t *capacity, size_t needed, size_t stride) {
  if (needed <= *capacity) {
    return data;
  }

  if (!stride || needed > SIZE_MAX / stride) {
    return NULL;
  }

  size_t next = *capacity && *capacity <= SIZE_MAX / 2 ? *capacity * 2 : 64;
  if (next < needed) {
    next = needed;
  }

  if (next > SIZE_MAX / stride) {
    return NULL;
  }

  void *allocation;
  if (allocator && allocator->alloc_fn) {
    allocation = _sfont_alloc(allocator, next * stride);
    if (allocation && data) {
      memcpy(allocation, data, *capacity * stride);
      _sfont_free(allocator, data);
    }
  } else {
    allocation = realloc(data, next * stride);
  }
  if (allocation) {
    *capacity = next;
  }

  return allocation;
}

static _sfont_vec _sfont_add(_sfont_vec a, _sfont_vec b) {
  return _sfont_literal(_sfont_vec, a.x + b.x, a.y + b.y);
}

static _sfont_vec _sfont_mid(_sfont_vec a, _sfont_vec b) {
  return _sfont_literal(_sfont_vec, (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
}

static void _sfont_line(_sfont_path *p, _sfont_vec a, _sfont_vec b) {
  if (p->failed || (a.x == b.x && a.y == b.y)) {
    return;
  }

  if (!isfinite(a.x) || !isfinite(a.y) || !isfinite(b.x) || !isfinite(b.y) ||
      p->count == _SFONT_MAX_EDGES) {
    p->failed = true;
    return;
  }
  _sfont_edge edge = _sfont_literal(
      _sfont_edge, {a.x * p->scale + p->offset_x, -a.y * p->scale},
      {b.x * p->scale + p->offset_x, -b.y * p->scale});
  if (!isfinite(edge.a.x) || !isfinite(edge.a.y) || !isfinite(edge.b.x) ||
      !isfinite(edge.b.y)) {
    p->failed = true;
    return;
  }

  _sfont_edge *edges = (_sfont_edge *)_sfont_reserve(
      p->allocator, p->edges, &p->capacity, p->count + 1, sizeof(*p->edges));
  if (!edges) {
    p->failed = p->out_of_memory = true;
    return;
  }
  p->edges = edges;
  p->edges[p->count++] = edge;
}

static bool _sfont_flat(_sfont_path *p, _sfont_vec a, _sfont_vec b) {
  return fabsf(a.x - b.x) * p->scale <= 0.2f &&
         fabsf(a.y - b.y) * p->scale <= 0.2f;
}

static void _sfont_quad(_sfont_path *p, _sfont_vec a, _sfont_vec b,
                        _sfont_vec c, int depth) {
  _sfont_vec ab = _sfont_mid(a, b), bc = _sfont_mid(b, c);
  _sfont_vec mid = _sfont_mid(ab, bc);
  if (depth == 10 || _sfont_flat(p, mid, _sfont_mid(a, c))) {
    _sfont_line(p, a, c);
  } else if (!p->failed) {
    _sfont_quad(p, a, ab, mid, depth + 1);
    _sfont_quad(p, mid, bc, c, depth + 1);
  }
}

static void _sfont_cubic(_sfont_path *p, _sfont_vec a, _sfont_vec b,
                         _sfont_vec c, _sfont_vec d, int depth) {
  _sfont_vec chord_b = {(2 * a.x + d.x) / 3, (2 * a.y + d.y) / 3};
  _sfont_vec chord_c = {(a.x + 2 * d.x) / 3, (a.y + 2 * d.y) / 3};
  if (depth == 10 ||
      (_sfont_flat(p, b, chord_b) && _sfont_flat(p, c, chord_c))) {
    _sfont_line(p, a, d);
  } else if (!p->failed) {
    _sfont_vec ab = _sfont_mid(a, b), bc = _sfont_mid(b, c),
               cd = _sfont_mid(c, d);
    _sfont_vec abc = _sfont_mid(ab, bc), bcd = _sfont_mid(bc, cd);
    _sfont_vec mid = _sfont_mid(abc, bcd);
    _sfont_cubic(p, a, ab, abc, mid, depth + 1);
    _sfont_cubic(p, mid, bcd, cd, d, depth + 1);
  }
}

/* TrueType outlines: simple contours and recursively composed components. */

/* Composite-glyph flags from the OpenType glyf specification. */
enum {
  _sfont_tt_arg_words = 1 << 0,
  _sfont_tt_args_xy = 1 << 1,
  _sfont_tt_scale = 1 << 3,
  _sfont_tt_more_components = 1 << 5,
  _sfont_tt_xy_scale = 1 << 6,
  _sfont_tt_matrix = 1 << 7,
  _sfont_tt_scaled_offset = 1 << 11,
};

typedef struct {
  _sfont_vec pos;
  uint8_t flags;
  bool end;
} _sfont_point;
typedef struct {
  _sfont_point *points;
  size_t count, capacity;
  unsigned components;
  const sfont_allocator_t *allocator;
} _sfont_outline;

static bool _sfont_simple(_sfont_outline *outline, _sfont_bytes g,
                          unsigned contours) {
  if (!contours) {
    return true;
  }

  size_t end_at = 10 + 2 * contours;
  if (!_sfont_has(g, end_at, 2)) {
    return false;
  }

  size_t count = _sfont_u16(g, end_at - 2) + 1;
  if (count > 65536 - outline->count) {
    return false;
  }

  _sfont_point *allocation = (_sfont_point *)_sfont_reserve(
      outline->allocator, outline->points, &outline->capacity,
      outline->count + count, sizeof(*outline->points));
  if (!allocation) {
    return false;
  }

  outline->points = allocation;
  size_t at = end_at + 2 + _sfont_u16(g, end_at);
  _sfont_point *points = outline->points + outline->count;
  memset(points, 0, count * sizeof(*points));
  for (size_t i = 0; i < count;) {
    if (!_sfont_has(g, at, 1)) {
      return false;
    }

    uint8_t flags = g.data[at++];
    size_t repeat = 1;
    if (flags & 8) {
      if (!_sfont_has(g, at, 1)) {
        return false;
      }

      repeat += g.data[at++];
    }
    if (repeat > count - i) {
      return false;
    }

    while (repeat--) {
      points[i++].flags = flags;
    }
  }
  for (unsigned axis = 0; axis < 2; axis++) {
    unsigned short_bit = 2u << axis, same_bit = 16u << axis;
    int coord = 0;
    for (size_t i = 0; i < count; i++) {
      unsigned flags = points[i].flags;
      if (flags & short_bit) {
        if (!_sfont_has(g, at, 1)) {
          return false;
        }

        int delta = g.data[at++];
        coord += (flags & same_bit) ? delta : -delta;
      } else if (!(flags & same_bit)) {
        if (!_sfont_has(g, at, 2)) {
          return false;
        }

        coord += _sfont_i16(g, at);
        at += 2;
      }
      if (coord < INT16_MIN || coord > INT16_MAX) {
        return false;
      }

      if (axis == 0) {
        points[i].pos.x = (float)coord;
      } else {
        points[i].pos.y = (float)coord;
      }
    }
  }
  size_t first = 0;
  for (unsigned i = 0; i < contours; i++) {
    size_t end = _sfont_u16(g, 10 + 2 * i);
    if (end < first || end >= count) {
      return false;
    }

    points[end].end = true;
    first = end + 1;
  }
  outline->count += count;
  return true;
}

static _sfont_vec _sfont_transform(_sfont_vec v, float a, float b, float c,
                                   float d) {
  return _sfont_literal(_sfont_vec, a * v.x + c * v.y, b * v.x + d * v.y);
}

static bool _sfont_tt_outline(_sfont_outline *outline, const _sfont_face *face,
                              unsigned index, unsigned depth) {
  if (index >= (unsigned)face->glyph_count || depth > 16 ||
      ++outline->components > 2048) {
    return false;
  }
  unsigned stride = face->long_loca ? 4 : 2;
  uint32_t start = _sfont_uint(face->loca, (size_t)index * stride, stride);
  uint32_t end = _sfont_uint(face->loca, (size_t)(index + 1) * stride, stride);
  if (!face->long_loca) {
    start *= 2;
    end *= 2;
  }
  if (end < start || end > face->glyf.size) {
    return false;
  }

  if (start == end) {
    return true;
  }

  _sfont_bytes glyph = _sfont_slice(face->glyf, start, end - start);
  if (glyph.size < 10) {
    return false;
  }

  int contours = _sfont_i16(glyph, 0);
  if (contours >= 0) {
    return _sfont_simple(outline, glyph, (unsigned)contours);
  }

  size_t at = 10, parent = outline->count;
  unsigned flags;
  do {
    if (!_sfont_has(glyph, at, 4)) {
      return false;
    }

    flags = _sfont_u16(glyph, at);
    unsigned child = _sfont_u16(glyph, at + 2);
    at += 4;
    unsigned arg_size = (flags & _sfont_tt_arg_words) ? 2 : 1;
    unsigned transform_size = (flags & _sfont_tt_scale)      ? 2
                              : (flags & _sfont_tt_xy_scale) ? 4
                              : (flags & _sfont_tt_matrix)   ? 8
                                                             : 0;
    if (!_sfont_has(glyph, at, 2 * arg_size + transform_size)) {
      return false;
    }

    unsigned arg1 = _sfont_uint(glyph, at, arg_size);
    unsigned arg2 = _sfont_uint(glyph, at + arg_size, arg_size);
    at += 2 * arg_size;
    float a = 1, b = 0, c = 0, d = 1;
    if (transform_size) {
      a = (float)_sfont_i16(glyph, at) / 16384.0f;
      d = (float)_sfont_i16(glyph, at + transform_size - 2) / 16384.0f;
      if (transform_size == 8) {
        b = (float)_sfont_i16(glyph, at + 2) / 16384.0f;
        c = (float)_sfont_i16(glyph, at + 4) / 16384.0f;
      }
    }
    at += transform_size;
    size_t first = outline->count;
    if (!_sfont_tt_outline(outline, face, child, depth + 1)) {
      return false;
    }

    _sfont_vec shift;
    if (flags & _sfont_tt_args_xy) {
      shift.x = (float)(arg_size == 2 ? (int16_t)arg1 : (int8_t)arg1);
      shift.y = (float)(arg_size == 2 ? (int16_t)arg2 : (int8_t)arg2);
      if (flags & _sfont_tt_scaled_offset) {
        shift = _sfont_transform(shift, a, b, c, d);
      }

    } else {
      if (arg1 >= first - parent || arg2 >= outline->count - first) {
        return false;
      }

      _sfont_vec anchor = outline->points[parent + arg1].pos;
      _sfont_vec match =
          _sfont_transform(outline->points[first + arg2].pos, a, b, c, d);
      shift =
          _sfont_literal(_sfont_vec, anchor.x - match.x, anchor.y - match.y);
    }
    for (size_t i = first; i < outline->count; i++) {
      _sfont_point *point = &outline->points[i];
      point->pos = _sfont_add(_sfont_transform(point->pos, a, b, c, d), shift);
    }
  } while (flags & _sfont_tt_more_components);
  return true;
}

static void _sfont_tt_path(_sfont_path *path, const _sfont_outline *outline) {
  const _sfont_point *points = outline->points;
  for (size_t first = 0, end = 0; end < outline->count; end++) {
    if (!points[end].end) {
      continue;
    }

    _sfont_vec start, current;
    size_t i = first, limit = end + 1;
    if (points[first].flags & 1) {
      start = points[i++].pos;
    } else if (points[end].flags & 1) {
      start = points[--limit].pos;
    } else {
      start = _sfont_mid(points[first].pos, points[end].pos);
    }
    current = start;
    while (i < limit) {
      _sfont_point pt = points[i++];
      if (pt.flags & 1) {
        _sfont_line(path, current, pt.pos);
        current = pt.pos;
      } else {
        _sfont_vec next = start;
        if (i < limit) {
          if (points[i].flags & 1) {
            next = points[i++].pos;
          } else {
            // Consecutive control points imply a midpoint on the curve.
            next = _sfont_mid(pt.pos, points[i].pos);
          }
        }
        _sfont_quad(path, current, pt.pos, next, 0);
        current = next;
      }
    }
    _sfont_line(path, current, start);
    first = end + 1;
  }
}

/* CFF1: indexed byte strings, dictionaries, and Type 2 outline programs. */

static bool _sfont_cff_read_index(_sfont_bytes bytes, size_t *at,
                                  _sfont_cff_index *out) {
  memset(out, 0, sizeof(*out));

  if (!_sfont_has(bytes, *at, 2)) {
    return false;
  }

  uint32_t count = _sfont_u16(bytes, *at);
  *at += 2;
  if (!count) {
    return true;
  }

  if (!_sfont_has(bytes, *at, 1)) {
    return false;
  }

  unsigned stride = bytes.data[(*at)++];
  if (stride < 1 || stride > 4) {
    return false;
  }

  size_t offsets = (size_t)(count + 1) * stride;
  if (!_sfont_has(bytes, *at, offsets)) {
    return false;
  }

  uint32_t end = _sfont_uint(bytes, *at + offsets - stride, stride);
  if (!end || _sfont_uint(bytes, *at, stride) != 1) {
    return false;
  }

  if (!_sfont_has(bytes, *at + offsets, end - 1)) {
    return false;
  }

  _sfont_bytes table = _sfont_slice(bytes, *at, offsets + (size_t)(end - 1));
  *out =
      _sfont_literal(_sfont_cff_index, table, count, (uint8_t)stride, offsets);
  *at += table.size;

  return true;
}

static _sfont_bytes _sfont_cff_entry(_sfont_cff_index index, uint32_t entry) {
  if (entry >= index.count) {
    return _sfont_literal(_sfont_bytes, 0);
  }

  size_t at = (size_t)entry * index.offset_size;
  uint32_t first = _sfont_uint(index.table, at, index.offset_size);
  uint32_t end =
      _sfont_uint(index.table, at + index.offset_size, index.offset_size);

  if (!first || end < first || end - 1 > index.table.size - index.data_start) {
    return _sfont_literal(_sfont_bytes, 0);
  }

  return _sfont_slice(index.table, index.data_start + first - 1, end - first);
}


static bool _sfont_cff_real(_sfont_bytes bytes, size_t *at, double *value) {
  /* Packed BCD nibbles: digits, point, exponents, minus, end. */
  double mantissa = 0, scale = 1;
  int exponent = 0, exp_sign = 1, digits = 0;
  bool negative = false, fraction = false, in_exponent = false;
  while (*at < bytes.size) {
    unsigned byte = bytes.data[(*at)++];
    for (int shift = 4; shift >= 0; shift -= 4) {
      unsigned nibble = (byte >> shift) & 15;
      if (nibble <= 9) {
        if (in_exponent) {
          exponent = exponent < 1000 ? exponent * 10 + (int)nibble : exponent;
        } else if (digits < 17) {
          mantissa = mantissa * 10 + nibble;
          digits++;
          if (fraction) {
            scale *= 10;
          }
        } else if (!fraction) {
          exponent++; /* drop digits beyond double precision */
        }
      } else if (nibble == 10) {
        fraction = true;
      } else if (nibble == 11 || nibble == 12) {
        in_exponent = true;
        exp_sign = nibble == 12 ? -1 : 1;
      } else if (nibble == 14) {
        negative = true;
      } else if (nibble == 15) {
        double result = mantissa / scale * pow(10.0, exp_sign * exponent);
        *value = negative ? -result : result;
        return isfinite(*value);
      }
    }
  }
  return false;
}

static bool _sfont_cff_number(_sfont_bytes bytes, size_t *at, unsigned op,
                              bool dict, double *value) {
  if (op >= 32 && op <= 246) {
    *value = (int)op - 139;
  } else if (op >= 247 && op <= 254) {
    if (!_sfont_has(bytes, *at, 1)) {
      return false;
    }

    int n = bytes.data[(*at)++];
    *value = op < 251 ? ((int)op - 247) * 256 + n + 108
                      : -((int)op - 251) * 256 - n - 108;

  } else if (op == 28) {
    if (!_sfont_has(bytes, *at, 2)) {
      return false;
    }

    *value = _sfont_i16(bytes, *at);
    *at += 2;

  } else if ((dict && op == 29) || (!dict && op == 255)) {
    if (!_sfont_has(bytes, *at, 4)) {
      return false;
    }

    *value = (int32_t)_sfont_u32(bytes, *at);
    if (!dict) {
      *value /= 65536.0;
    }

    *at += 4;

  } else if (dict && op == 30) {
    return _sfont_cff_real(bytes, at, value);
  } else {
    return false;
  }

  return true;
}

typedef struct {
  size_t chars, private_size, private_at, subrs, dicts, select, charset;
  double matrix[6];
  bool has_matrix;
} _sfont_dict;

static size_t _sfont_cff_offset(double value) {
  return value >= 0 && value <= INT32_MAX && value == floor(value)
             ? (size_t)value
             : SIZE_MAX;
}

static bool _sfont_cff_dict(_sfont_bytes bytes, _sfont_dict *dict) {
  if (!bytes.data) {
    return false;
  }

  double args[48];
  unsigned count = 0;
  for (size_t at = 0; at < bytes.size;) {

    unsigned op = bytes.data[at++];
    if (op >= 28 && op != 31 && op != 255) {
    
      if (count == 48 || !_sfont_cff_number(bytes, &at, op, true, &args[count])) return false;

      count++;
      continue;
    }

    if (op == 12) {
      if (!_sfont_has(bytes, at, 1)) return false;

      op = 256u + bytes.data[at++];
    }

    if (op == 256 + 7) {

      if (count != 6) return false;
  
      memcpy(dict->matrix, args, sizeof(dict->matrix));
      dict->has_matrix = true;
    } else if (op == 15 || op == 17 || op == 18 || op == 19 ||
               op == 256 + 36 || op == 256 + 37) {
      if (count != (op == 18 ? 2u : 1u)) {
        return false;
      }

      size_t first = _sfont_cff_offset(args[0]);
      size_t second = count == 2 ? _sfont_cff_offset(args[1]) : 0;
      if (first == SIZE_MAX || second == SIZE_MAX) {
        return false;
      }

      switch (op) {
      case 15:
        dict->charset = first;
        break;
      case 17:
        dict->chars = first;
        break;
      case 18:
        dict->private_size = first;
        dict->private_at = second;
        break;
      case 19:
        dict->subrs = first;
        break;
      case 256 + 36:
        dict->dicts = first;
        break;
      case 256 + 37:
        dict->select = first;
        break;
      }
    }

    count = 0;
  }

  return count == 0;
}

static bool _sfont_cff_locals(_sfont_bytes bytes, _sfont_dict dict,
                              _sfont_cff_index *locals) {
  memset(locals, 0, sizeof(*locals));
  if (!dict.private_size) {
    return true;
  }

  _sfont_dict private_dict;
  memset(&private_dict, 0, sizeof(private_dict));
  if (!_sfont_cff_dict(_sfont_slice(bytes, dict.private_at, dict.private_size),
                       &private_dict)) {
    return false;
  }

  if (!private_dict.subrs) {
    return true;
  }

  if (!_sfont_has(bytes, dict.private_at, private_dict.subrs)) {
    return false;
  }

  size_t at = dict.private_at + private_dict.subrs;

  return _sfont_cff_read_index(bytes, &at, locals);
}

static bool _sfont_cff_init(_sfont_cff *out, _sfont_bytes bytes,
                            unsigned glyph_count, int units_per_em) {
  if (bytes.size < 4 || bytes.data[0] != 1 || bytes.data[2] < 4) {
    return false;
  }

  out->bytes = bytes;
  out->glyph_count = glyph_count;
  out->unit_x = out->unit_y = 1;
  _sfont_cff_index names, top, strings;
  size_t at = bytes.data[2];
  if (!_sfont_cff_read_index(bytes, &at, &names) || names.count != 1 ||
      !_sfont_cff_read_index(bytes, &at, &top) || top.count != 1 ||
      !_sfont_cff_read_index(bytes, &at, &strings) ||
      !_sfont_cff_read_index(bytes, &at, &out->globals)) {
    return false;
  }

  _sfont_dict dict;
  memset(&dict, 0, sizeof(dict));
  if (!_sfont_cff_dict(_sfont_cff_entry(top, 0), &dict) || !dict.chars ||
      !_sfont_cff_read_index(bytes, &dict.chars, &out->chars) ||
      out->chars.count != glyph_count) {
    return false;
  }

  /* Glyph units are FontMatrix scaled, metrics use head.unitsPerEm. */
  if (dict.has_matrix) {
    double ux = dict.matrix[0] * units_per_em;
    double uy = dict.matrix[3] * units_per_em;
    if (ux > 0 && uy > 0 && ux < 1e4 && uy < 1e4) {
      out->unit_x = (float)ux;
      out->unit_y = (float)uy;
    }
  }

  if (dict.charset <= _SFONT_CHARSET_EXPERT_SUBSET) {
    out->charset_kind = (unsigned)dict.charset;
  } else {
    out->charset_kind = _SFONT_CHARSET_CUSTOM;
    out->charset = _sfont_tail(bytes, dict.charset);
  }

  if (!dict.dicts && !dict.select) {
    return _sfont_cff_locals(bytes, dict, &out->locals);
  }

  if (!dict.dicts || !dict.select ||
      !_sfont_cff_read_index(bytes, &dict.dicts, &out->dicts)) {
    return false;
  }

  out->select = _sfont_tail(bytes, dict.select);
  if (!out->select.size || !out->dicts.count) {
    return false;
  }

  if (out->select.data[0] == 0) {
    return _sfont_has(out->select, 1, glyph_count);
  }

  if (out->select.data[0] != 3 || !_sfont_has(out->select, 1, 2)) {
    return false;
  }

  unsigned ranges = _sfont_u16(out->select, 1);

  return ranges && _sfont_has(out->select, 3, 3 * ranges + 2) &&
         _sfont_u16(out->select, 3) == 0 &&
         _sfont_u16(out->select, 3 + 3 * ranges) == glyph_count;
}

static bool _sfont_cff_glyph_locals(const _sfont_cff *cff, unsigned glyph,
                                    _sfont_cff_index *locals) {
  *locals = cff->locals;
  if (!cff->select.size) {
    return true;
  }

  unsigned fd = 0;
  if (cff->select.data[0] == 0) {
    fd = cff->select.data[1 + glyph];
  } else {
    unsigned low = 0, high = _sfont_u16(cff->select, 1);
    while (high - low > 1) {
      unsigned mid = low + (high - low) / 2;
      if (glyph < _sfont_u16(cff->select, 3 + 3 * mid)) {
        high = mid;
      } else {
        low = mid;
      }
    }
    fd = cff->select.data[5 + 3 * low];
  }

  _sfont_dict dict;
  memset(&dict, 0, sizeof(dict));

  return _sfont_cff_dict(_sfont_cff_entry(cff->dicts, fd), &dict) &&
         _sfont_cff_locals(cff->bytes, dict, locals);
}

/* Standard Encoding as runs of {first code, count, first SID}. */
static const uint8_t _sfont_std_encoding[][3] = {
    {32, 95, 1},    {161, 15, 96},  {177, 3, 111},  {180, 1, 114},
    {182, 6, 115},  {188, 2, 121},  {191, 1, 123},  {193, 4, 124},
    {197, 4, 128},  {202, 2, 132},  {205, 4, 134},  {225, 1, 138},
    {227, 1, 139},  {232, 4, 140},  {241, 1, 144},  {245, 1, 145},
    {248, 4, 146},
};

static unsigned _sfont_cff_std_sid(unsigned code) {
  for (size_t i = 0;
       i < sizeof(_sfont_std_encoding) / sizeof(_sfont_std_encoding[0]); i++) {
    unsigned first = _sfont_std_encoding[i][0];
    if (code >= first && code - first < _sfont_std_encoding[i][1]) {
      return _sfont_std_encoding[i][2] + (code - first);
    }
  }
  return 0;
}

/* Find the glyph whose charset SID matches, or 0 when absent. */
static unsigned _sfont_cff_glyph_for_sid(const _sfont_cff *cff, unsigned sid) {
  if (!sid || cff->select.size) {
    return 0; /* CID-keyed fonts have no seac */
  }
  if (cff->charset_kind == _SFONT_CHARSET_ISO_ADOBE) {
    return sid <= 228 && sid < cff->glyph_count ? sid : 0;
  }
  if (cff->charset_kind != _SFONT_CHARSET_CUSTOM) {
    return 0;
  }

  _sfont_bytes set = cff->charset;
  unsigned format = _sfont_uint(set, 0, 1);
  if (format == 0) {
    for (unsigned gid = 1; gid < cff->glyph_count; gid++) {
      if (_sfont_u16(set, 1 + 2 * (size_t)(gid - 1)) == sid) {
        return gid;
      }
    }
    return 0;
  }
  if (format != 1 && format != 2) {
    return 0;
  }
  unsigned left_size = format == 1 ? 1 : 2;
  size_t at = 1;
  for (unsigned gid = 1; gid < cff->glyph_count;) {
    if (!_sfont_has(set, at, 2 + left_size)) {
      return 0;
    }
    unsigned first = _sfont_u16(set, at);
    unsigned left = _sfont_uint(set, at + 2, left_size);
    at += 2 + left_size;
    if (sid >= first && sid - first <= left) {
      unsigned found = gid + (sid - first);
      return found < cff->glyph_count ? found : 0;
    }
    gid += left + 1;
  }
  return 0;
}

typedef struct {
  _sfont_path *path;
  const _sfont_cff *cff;
  _sfont_vec current, start;
  _sfont_cff_index locals, globals;
  float args[48], storage[32];
  unsigned count, hints, steps, random;
  bool width_seen, open, component; /* component: inside a seac part */
} _sfont_type2;

/* Relative charstring move, scaled from font matrix units. */
static _sfont_vec _sfont_type2_delta(const _sfont_type2 *p, float x, float y) {
  return _sfont_literal(_sfont_vec, x * p->cff->unit_x, y * p->cff->unit_y);
}

static void _sfont_type2_move(_sfont_type2 *p, float x, float y) {
  if (p->open) {
    _sfont_line(p->path, p->current, p->start);
  }

  p->current = _sfont_add(p->current, _sfont_type2_delta(p, x, y));
  p->start = p->current;
  p->open = true;
}

static void _sfont_type2_line(_sfont_type2 *p, float x, float y) {
  _sfont_vec next = _sfont_add(p->current, _sfont_type2_delta(p, x, y));
  _sfont_line(p->path, p->current, next);
  p->current = next;
}

static void _sfont_type2_curve(_sfont_type2 *p, float x1, float y1, float x2,
                               float y2, float x3, float y3) {
  _sfont_vec b = _sfont_add(p->current, _sfont_type2_delta(p, x1, y1));
  _sfont_vec c = _sfont_add(b, _sfont_type2_delta(p, x2, y2));
  _sfont_vec d = _sfont_add(c, _sfont_type2_delta(p, x3, y3));
  _sfont_cubic(p->path, p->current, b, c, d, 0);
  p->current = d;
}

static void _sfont_type2_rr(_sfont_type2 *p, const float *a) {
  _sfont_type2_curve(p, a[0], a[1], a[2], a[3], a[4], a[5]);
}

static void _sfont_type2_width(_sfont_type2 *p, bool has_width) {
  if (!p->width_seen && has_width && p->count) {
    p->count--;
    memmove(p->args, p->args + 1, p->count * sizeof(float));
  }

  p->width_seen = true;
}

static bool _sfont_type2_escape(_sfont_type2 *p, unsigned op) {
  /* Escaped Type 2 operators include curves (34..37) and stack arithmetic. */
  float *a = p->args;
  unsigned n = p->count;

  if (op >= 34 && op <= 37) {
    if (!p->open) {
      return false;
    }

    switch (op) {
    case 34:
      if (n != 7) {
        return false;
      }

      _sfont_type2_curve(p, a[0], 0, a[1], a[2], a[3], 0);
      _sfont_type2_curve(p, a[4], 0, a[5], -a[2], a[6], 0);
      break;
    case 35:
      if (n != 13) {
        return false;
      }

      _sfont_type2_rr(p, a);
      _sfont_type2_rr(p, a + 6);
      break;
    case 36:
      if (n != 9) {
        return false;
      }

      _sfont_type2_curve(p, a[0], a[1], a[2], a[3], a[4], 0);
      _sfont_type2_curve(p, a[5], 0, a[6], a[7], a[8], -(a[1] + a[3] + a[7]));
      break;
    case 37: {
      if (n != 11) {
        return false;
      }

      float x = a[0] + a[2] + a[4] + a[6] + a[8];
      float y = a[1] + a[3] + a[5] + a[7] + a[9];
      bool horizontal = fabsf(x) > fabsf(y);
      _sfont_type2_rr(p, a);
      _sfont_type2_curve(p, a[6], a[7], a[8], a[9], horizontal ? a[10] : -x,
                         horizontal ? -y : a[10]);
      break;
    }
    }
    p->count = 0;
    return true;
  }
  switch (op) {
  case 0:
    break;
  case 3:
  case 4:
  case 10:
  case 11:
  case 12:
  case 15:
  case 24: {
    if (n < 2) {
      return false;
    }

    float lhs = a[n - 2], rhs = a[n - 1];
    float value = 0;
    switch (op) {
    case 3:
      value = (float)(lhs != 0 && rhs != 0);
      break;
    case 4:
      value = (float)(lhs != 0 || rhs != 0);
      break;
    case 10:
      value = lhs + rhs;
      break;
    case 11:
      value = lhs - rhs;
      break;
    case 12:
      if (rhs == 0) {
        return false;
      }

      value = lhs / rhs;
      break;
    case 15:
      value = (float)(lhs == rhs);
      break;
    case 24:
      value = lhs * rhs;
      break;
    }

    if (!isfinite(value)) {
      return false;
    }

    n--;
    a[n - 1] = value;

    break;
  }
  case 5:
  case 9:
  case 14:
  case 26:
    if (!n || (op == 26 && a[n - 1] < 0)) {
      return false;
    }

    if (op == 5) {
      a[n - 1] = (float)(a[n - 1] == 0);
    }

    if (op == 9) {
      a[n - 1] = fabsf(a[n - 1]);
    }

    if (op == 14) {
      a[n - 1] = -a[n - 1];
    }

    if (op == 26) {
      a[n - 1] = sqrtf(a[n - 1]);
    }

    break;
  case 18:
    if (!n) {
      return false;
    }

    n--;
    break;
  case 20:
  case 21: {
    if (n < (op == 20 ? 2u : 1u) || !(a[n - 1] >= 0 && a[n - 1] < 32)) {
      return false;
    }

    unsigned i = (unsigned)a[n - 1];
    if (op == 20) {
      p->storage[i] = a[n - 2];
      n -= 2;
    } else {
      a[n - 1] = p->storage[i];
    }

    break;
  }
  case 22:
    if (n < 4) {
      return false;
    }

    if (a[n - 2] > a[n - 1]) {
      a[n - 4] = a[n - 3];
    }

    n -= 3;
    break;
  case 23:
    if (n == 48) {
      return false;
    }

    p->random = p->random * 1664525u + 1013904223u;
    a[n++] = (float)((p->random >> 8) + 1) / 16777216.0f;
    break;
  case 27:
    if (!n || n == 48) {
      return false;
    }

    a[n] = a[n - 1];
    n++;
    break;
  case 28: {
    if (n < 2) {
      return false;
    }

    float temp = a[n - 1];
    a[n - 1] = a[n - 2];
    a[n - 2] = temp;
    break;
  }
  case 29: {
    if (n < 2) {
      return false;
    }

    float i = fmaxf(0, fminf(a[n - 1], (float)(n - 2)));
    a[n - 1] = a[n - 2 - (unsigned)i];
    break;
  }
  case 30: {
    if (n < 2 || !(a[n - 2] >= 0 && a[n - 2] <= (float)(n - 2))) {
      return false;
    }

    if (fabsf(a[n - 1]) > 65536) {
      return false;
    }

    unsigned count = (unsigned)a[n - 2];
    int shift = (int)a[n - 1];
    n -= 2;
    if (count) {
      shift %= (int)count;
      if (shift < 0) {
        shift += (int)count;
      }

      float rotated[48];
      for (unsigned i = 0; i < count; i++) {
        rotated[(i + (unsigned)shift) % count] = a[n - count + i];
      }
      memcpy(a + n - count, rotated, count * sizeof(float));
    }

    break;
  }
  default:
    return false;
  }

  p->count = n;
  return true;
}

static bool _sfont_cff_seac(_sfont_type2 *p, const float *args);

/* Interpret a Type 2 program. 1=endchar, 0=subroutine return, -1=invalid. */
static int _sfont_type2_run(_sfont_type2 *p, _sfont_bytes bytes,
                            unsigned depth) {
  if (!bytes.data || depth > 10) {
    return -1;
  }

  for (size_t at = 0; at < bytes.size;) {
    if (p->path->failed || ++p->steps > 65536) {
      return -1;
    }

    unsigned op = bytes.data[at++];
    float *a = p->args;
    unsigned n = p->count;
    if (op >= 32 || op == 28) {
      double value;
      if (n == 48 || !_sfont_cff_number(bytes, &at, op, false, &value)) {
        return -1;
      }

      a[p->count++] = (float)value;
      continue;
    }

    if (op == 10 || op == 29) {
      if (!n || !(a[n - 1] >= -32768 && a[n - 1] <= 65535)) {
        return -1;
      }

      _sfont_cff_index index = op == 10 ? p->locals : p->globals;
      int bias = index.count < 1240 ? 107 : index.count < 33900 ? 1131 : 32768;
      int entry = (int)a[--p->count] + bias;
      if (entry < 0) {
        return -1;
      }

      int result = _sfont_type2_run(p, _sfont_cff_entry(index, (uint32_t)entry),
                                    depth + 1);
      if (result != 0) {
        return result;
      }

      continue;
    }

    if (op == 12) {
      if (!_sfont_has(bytes, at, 1) ||
          !_sfont_type2_escape(p, bytes.data[at++])) {
        return -1;
      }

      continue;
    }

    if (op == 11) {
      return depth ? 0 : -1;
    }

    if (op == 14) {
      _sfont_type2_width(p, n == 1 || n == 5);
      if (p->open) {
        _sfont_line(p->path, p->current, p->start);
        p->open = false;
      }

      if (p->count == 4 && !p->component) {
        /* Deprecated seac form: adx ady bchar achar endchar. */
        return _sfont_cff_seac(p, p->args) ? 1 : -1;
      }

      return p->count ? -1 : 1;
    }

    if (op == 1 || op == 3 || op == 18 || op == 23 || op == 19 || op == 20) {
      _sfont_type2_width(p, (n & 1) != 0);
      if (p->count & 1) {
        return -1;
      }

      p->hints += p->count / 2;

      if (p->hints > 96) {
        return -1;
      }

      if (op == 19 || op == 20) {
        size_t mask = (p->hints + 7) / 8;
        if (!_sfont_has(bytes, at, mask)) {
          return -1;
        }

        at += mask;
      }
    } else if (op == 4 || op == 21 || op == 22) {
      unsigned arity = op == 21 ? 2 : 1;
      _sfont_type2_width(p, n > arity);
      if (p->count != arity) {
        return -1;
      }

      _sfont_type2_move(p, op == 4 ? 0 : a[0],
                        op == 4    ? a[0]
                        : op == 21 ? a[1]
                                   : 0);
    } else {
      if (!p->open) {
        return -1;
      }

      switch (op) {
      case 5:
        if (!n || n % 2) {
          return -1;
        }

        for (unsigned i = 0; i < n; i += 2) {
          _sfont_type2_line(p, a[i], a[i + 1]);
        }
        break;
      case 6:
      case 7: {
        if (!n) {
          return -1;
        }

        bool horizontal = op == 6;
        for (unsigned i = 0; i < n; i++, horizontal = !horizontal) {
          _sfont_type2_line(p, horizontal ? a[i] : 0, horizontal ? 0 : a[i]);
        }
        break;
      }
      case 8:
      case 24:
        if (n < (op == 8 ? 6u : 8u) || (n - (op == 8 ? 0u : 2u)) % 6) {
          return -1;
        }

        for (unsigned i = 0; i + 6 <= n; i += 6) {
          _sfont_type2_rr(p, a + i);
        }
        if (op == 24) {
          _sfont_type2_line(p, a[n - 2], a[n - 1]);
        }

        break;
      case 25:
        if (n < 8 || n % 2) {
          return -1;
        }

        for (unsigned i = 0; i < n - 6; i += 2) {
          _sfont_type2_line(p, a[i], a[i + 1]);
        }
        _sfont_type2_rr(p, a + n - 6);
        break;
      case 26:
      case 27: {
        if (n < 4 || n % 4 > 1) {
          return -1;
        }

        float first = n % 4 ? a[0] : 0;
        for (unsigned i = n % 4; i < n; i += 4, first = 0) {
          if (op == 26) {
            _sfont_type2_curve(p, first, a[i], a[i + 1], a[i + 2], 0, a[i + 3]);
          } else {
            _sfont_type2_curve(p, a[i], first, a[i + 1], a[i + 2], a[i + 3], 0);
          }
        }
        break;
      }
      case 30:
      case 31: {
        if (n < 4 || n % 4 > 1) {
          return -1;
        }

        bool horizontal = op == 31;
        for (unsigned i = 0; i + 4 <= n; i += 4, horizontal = !horizontal) {
          float last = n - i == 5 ? a[i + 4] : 0;
          if (horizontal) {
            _sfont_type2_curve(p, a[i], 0, a[i + 1], a[i + 2], last, a[i + 3]);
          } else {
            _sfont_type2_curve(p, 0, a[i], a[i + 1], a[i + 2], a[i + 3], last);
          }
        }
        break;
      }
      default:
        return -1;
      }
    }
    p->count = 0;
  }
  return -1;
}

/* Run one glyph program with its pen starting at origin. */
static bool _sfont_cff_glyph(_sfont_path *path, const _sfont_cff *cff,
                             unsigned glyph, _sfont_vec origin,
                             bool component) {
  _sfont_type2 p;
  memset(&p, 0, sizeof(p));
  p.path = path;
  p.cff = cff;
  p.globals = cff->globals;
  p.random = glyph;
  p.current = origin;
  p.component = component;
  return _sfont_cff_glyph_locals(cff, glyph, &p.locals) &&
         _sfont_type2_run(&p, _sfont_cff_entry(cff->chars, glyph), 0) == 1;
}

/* Compose a seac glyph from Standard Encoding base and accent glyphs. */
static bool _sfont_cff_seac(_sfont_type2 *p, const float *args) {
  if (!(args[2] >= 0 && args[2] < 256 && args[3] >= 0 && args[3] < 256)) {
    return false;
  }
  unsigned base = _sfont_cff_glyph_for_sid(
      p->cff, _sfont_cff_std_sid((unsigned)args[2]));
  unsigned accent = _sfont_cff_glyph_for_sid(
      p->cff, _sfont_cff_std_sid((unsigned)args[3]));
  return base && accent &&
         _sfont_cff_glyph(p->path, p->cff, base,
                          _sfont_literal(_sfont_vec, 0, 0), true) &&
         _sfont_cff_glyph(p->path, p->cff, accent,
                          _sfont_type2_delta(p, args[0], args[1]), true);
}

static bool _sfont_cff_path(_sfont_path *path, const _sfont_cff *cff,
                            unsigned glyph) {
  return _sfont_cff_glyph(path, cff, glyph, _sfont_literal(_sfont_vec, 0, 0),
                          false);
}

/* Legacy kern pairs (Microsoft version 0 and Apple version 1 tables). */

static int _sfont_kern(_sfont_bytes table, unsigned left, unsigned right) {
  bool apple = _sfont_u32(table, 0) == 0x00010000;
  uint32_t count;
  size_t at, header = apple ? 8 : 6;
  if (apple) {
    count = _sfont_u32(table, 4);
    at = 8;
  } else {
    if (table.size < 4 || _sfont_u16(table, 0) != 0) {
      return 0;
    }
    count = _sfont_u16(table, 2);
    at = 4;
  }

  int total = 0;
  uint32_t key = (uint32_t)left << 16 | right;
  for (uint32_t i = 0; i < count && _sfont_has(table, at, header + 2); i++) {
    size_t length;
    unsigned format;
    bool usable, override = false;
    unsigned coverage = _sfont_u16(table, at + 4);
    if (apple) {
      length = _sfont_u32(table, at);
      format = coverage & 0xFF;
      usable = !(coverage & 0xE000); /* vertical, cross-stream, variation */
    } else {
      length = _sfont_u16(table, at + 2);
      format = coverage >> 8;
      usable = (coverage & 7) == 1; /* horizontal kerning values */
      override = (coverage & 8) != 0;
    }

    /* Format 0 size follows from nPairs. This also repairs Microsoft
       tables whose 16-bit length field overflowed. */
    size_t pairs_at = header + 8;
    unsigned pairs = _sfont_u16(table, at + header);
    if (format == 0 && length < pairs_at + (size_t)pairs * 6) {
      length = pairs_at + (size_t)pairs * 6;
    }
    _sfont_bytes sub = _sfont_slice(table, at, length);
    if (length < header || !sub.data) {
      break;
    }

    at += length;
    if (format != 0 || !usable ||
        !_sfont_has(sub, pairs_at, (size_t)pairs * 6)) {
      continue;
    }

    unsigned low = 0, high = pairs;
    while (low < high) {
      unsigned mid = low + (high - low) / 2;
      size_t pos = pairs_at + 6 * (size_t)mid;
      uint32_t pair = _sfont_u32(sub, pos);
      if (key < pair) {
        high = mid;
      } else if (key > pair) {
        low = mid + 1;
      } else {
        int value = _sfont_i16(sub, pos + 4);
        total = override ? value : total + value;
        break;
      }
    }
  }

  return total;
}

/* GPOS pair adjustment (lookup type 2, optionally wrapped in type 9). */

typedef struct {
  int advance; /* added to the pen before the second glyph */
  int place;   /* shifts only the second glyph */
} _sfont_kerning;

static int _sfont_coverage(_sfont_bytes table, unsigned glyph) {
  unsigned format = _sfont_u16(table, 0), count = _sfont_u16(table, 2);
  if (format != 1 && format != 2) {
    return -1;
  }

  unsigned stride = format == 1 ? 2 : 6;
  if (!_sfont_has(table, 4, (size_t)count * stride)) {
    return -1;
  }

  unsigned low = 0, high = count;
  while (low < high) {
    unsigned mid = low + (high - low) / 2, pos = 4 + mid * stride;
    unsigned first = _sfont_u16(table, pos);
    unsigned last = format == 1 ? first : _sfont_u16(table, pos + 2);
    if (glyph < first) {
      high = mid;
    } else if (glyph > last) {
      low = mid + 1;
    } else {
      return format == 1 ? (int)mid
                         : (int)(_sfont_u16(table, pos + 4) + glyph - first);
    }
  }

  return -1;
}

static unsigned _sfont_class(_sfont_bytes table, unsigned glyph) {
  unsigned format = _sfont_u16(table, 0);
  if (format == 1) {
    unsigned first = _sfont_u16(table, 2);
    if (glyph >= first && glyph - first < _sfont_u16(table, 4)) {
      return _sfont_u16(table, 6 + 2 * (glyph - first));
    }

  } else if (format == 2) {
    unsigned low = 0, high = _sfont_u16(table, 2);
    if (!_sfont_has(table, 4, (size_t)high * 6)) {
      return 0;
    }

    while (low < high) {
      unsigned mid = low + (high - low) / 2, pos = 4 + mid * 6;
      if (glyph < _sfont_u16(table, pos)) {
        high = mid;
      } else if (glyph > _sfont_u16(table, pos + 2)) {
        low = mid + 1;
      } else {
        return _sfont_u16(table, pos + 4);
      }
    }
  }

  return 0;
}

static unsigned _sfont_value_size(unsigned flags) {
  unsigned bytes = 0;
  for (; flags; flags >>= 1) {
    bytes += 2 * (flags & 1);
  }
  return bytes;
}

static bool _sfont_pair(_sfont_bytes table, unsigned left, unsigned right,
                        _sfont_kerning *out) {
  if (table.size < 10) {
    return false;
  }

  int coverage =
      _sfont_coverage(_sfont_tail(table, _sfont_u16(table, 2)), left);

  if (coverage < 0) {
    return false;
  }

  unsigned format = _sfont_u16(table, 0);
  unsigned f1 = _sfont_u16(table, 4), f2 = _sfont_u16(table, 6);
  if ((f1 | f2) & ~0xFFu) {
    return false;
  }

  unsigned record = _sfont_value_size(f1) + _sfont_value_size(f2);
  _sfont_bytes values;
  if (format == 1) {
    if ((unsigned)coverage >= _sfont_u16(table, 8) ||
        !_sfont_has(table, 10 + 2 * (size_t)coverage, 2)) {
      return false;
    }
    _sfont_bytes pairs =
        _sfont_tail(table, _sfont_u16(table, 10 + 2 * (size_t)coverage));
    unsigned low = 0, high = _sfont_u16(pairs, 0), stride = 2 + record;
    if (!_sfont_has(pairs, 2, (size_t)high * stride)) {
      return false;
    }

    while (low < high) {
      unsigned mid = low + (high - low) / 2, pos = 2 + mid * stride;
      unsigned second = _sfont_u16(pairs, pos);
      if (right < second) {
        high = mid;
      } else if (right > second) {
        low = mid + 1;
      } else {
        values = _sfont_slice(pairs, pos + 2, record);
        goto found;
      }
    }
    return false;
  }

  if (format == 2 && table.size >= 16) {
    unsigned a = _sfont_class(_sfont_tail(table, _sfont_u16(table, 8)), left);
    unsigned b = _sfont_class(_sfont_tail(table, _sfont_u16(table, 10)), right);
    unsigned columns = _sfont_u16(table, 14);
    if (a >= _sfont_u16(table, 12) || b >= columns) {
      return false;
    }

    size_t index = (size_t)a * columns + b;
    if (record && index > (table.size - 16) / record) {
      return false;
    }

    values = _sfont_slice(table, 16 + index * record, record);
    if (!values.data) {
      return false;
    }

  } else {
    return false;
  }

found:
  out->advance = (f1 & 4) ? _sfont_i16(values, _sfont_value_size(f1 & 3)) : 0;
  out->place = (f2 & 1) ? _sfont_i16(values, _sfont_value_size(f1)) : 0;
  return true;
}

static _sfont_bytes _sfont_gpos_lookup_table(_sfont_bytes lookups,
                                             unsigned index) {
  _sfont_bytes empty = {0};
  if (index >= _sfont_u16(lookups, 0) ||
      !_sfont_has(lookups, 2 + 2 * (size_t)index, 2)) {
    return empty;
  }
  unsigned offset = _sfont_u16(lookups, 2 + 2 * (size_t)index);
  return offset ? _sfont_tail(lookups, offset) : empty;
}

static bool _sfont_gpos_lookup(_sfont_bytes lookups, unsigned index,
                               unsigned left, unsigned right,
                               _sfont_kerning *out) {
  _sfont_bytes lookup = _sfont_gpos_lookup_table(lookups, index);
  unsigned type = _sfont_u16(lookup, 0);
  unsigned subtables = _sfont_u16(lookup, 4);
  if ((type != 2 && type != 9) ||
      !_sfont_has(lookup, 6, 2 * (size_t)subtables)) {
    return false;
  }
  /* Within one lookup, the first subtable covering the pair applies. */
  for (unsigned k = 0; k < subtables; k++) {
    unsigned sub_at = _sfont_u16(lookup, 6 + 2 * k);
    _sfont_bytes sub =
        sub_at ? _sfont_tail(lookup, sub_at) : _sfont_literal(_sfont_bytes, 0);
    if (type == 9) {
      if (sub.size < 8 || _sfont_u16(sub, 0) != 1 || _sfont_u16(sub, 2) != 2) {
        continue;
      }
      uint32_t ext_at = _sfont_u32(sub, 4);
      sub = ext_at ? _sfont_tail(sub, ext_at) : _sfont_literal(_sfont_bytes, 0);
    }
    if (_sfont_pair(sub, left, right, out)) {
      return true;
    }
  }
  return false;
}

/* Collect pair-adjustment lookups referenced by one kern feature. */
static void _sfont_gpos_add_feature(_sfont_face *face, _sfont_bytes features,
                                    _sfont_bytes lookups,
                                    unsigned feature_index) {
  if (feature_index >= _sfont_u16(features, 0)) {
    return;
  }
  size_t at = 2 + 6 * (size_t)feature_index;
  unsigned offset = _sfont_u16(features, at + 4);
  if (_sfont_u32(features, at) != _SFONT_TAG('k', 'e', 'r', 'n') || !offset) {
    return;
  }
  _sfont_bytes feature = _sfont_tail(features, offset);
  unsigned count = _sfont_u16(feature, 2);
  if (!_sfont_has(feature, 4, 2 * (size_t)count)) {
    return;
  }
  for (unsigned j = 0; j < count; j++) {
    unsigned index = _sfont_u16(feature, 4 + 2 * j);
    unsigned type = _sfont_u16(_sfont_gpos_lookup_table(lookups, index), 0);
    if (type != 2 && type != 9) {
      continue;
    }
    bool seen = false;
    for (unsigned k = 0; k < face->kern_lookup_count; k++) {
      seen = seen || face->kern_lookups[k] == index;
    }
    if (!seen && face->kern_lookup_count < _SFONT_MAX_KERN_LOOKUPS) {
      face->kern_lookups[face->kern_lookup_count++] = (uint16_t)index;
    }
  }
}

/* Default language system of one ScriptList record, else its first one. */
static _sfont_bytes _sfont_gpos_script_langsys(_sfont_bytes scripts,
                                               unsigned index) {
  _sfont_bytes empty = {0};
  unsigned offset = _sfont_u16(scripts, 2 + 6 * (size_t)index + 4);
  _sfont_bytes script = offset ? _sfont_tail(scripts, offset) : empty;
  if (script.size < 4) {
    return empty;
  }
  unsigned lang_at = _sfont_u16(script, 0);
  if (!lang_at && _sfont_u16(script, 2) && _sfont_has(script, 4, 6)) {
    lang_at = _sfont_u16(script, 8);
  }
  _sfont_bytes langsys = lang_at ? _sfont_tail(script, lang_at) : empty;
  return _sfont_has(langsys, 6, 2 * (size_t)_sfont_u16(langsys, 4)) ? langsys
                                                                     : empty;
}

/* Resolve the GPOS kern lookups once, so layout skips the table walk. Text
   script is not detected, so kern lookups of every script are combined.
   Lookups only match glyphs they cover, which keeps scripts apart. */
static void _sfont_gpos_init(_sfont_face *face, _sfont_bytes gpos) {
  if (gpos.size < 10 || _sfont_u16(gpos, 0) != 1) {
    return;
  }
  unsigned scripts_at = _sfont_u16(gpos, 4);
  unsigned features_at = _sfont_u16(gpos, 6);
  unsigned lookups_at = _sfont_u16(gpos, 8);
  if (!scripts_at || !features_at || !lookups_at) {
    return;
  }
  _sfont_bytes scripts = _sfont_tail(gpos, scripts_at);
  _sfont_bytes features = _sfont_tail(gpos, features_at);
  _sfont_bytes lookups = _sfont_tail(gpos, lookups_at);
  unsigned script_count = _sfont_u16(scripts, 0);
  if (!_sfont_has(scripts, 2, 6 * (size_t)script_count) ||
      !_sfont_has(features, 2, 6 * (size_t)_sfont_u16(features, 0)) ||
      !_sfont_has(lookups, 2, 2 * (size_t)_sfont_u16(lookups, 0))) {
    return;
  }

  for (unsigned s = 0; s < script_count; s++) {
    _sfont_bytes langsys = _sfont_gpos_script_langsys(scripts, s);
    if (!langsys.size) {
      continue;
    }
    unsigned required = _sfont_u16(langsys, 2);
    if (required != 0xFFFF) {
      _sfont_gpos_add_feature(face, features, lookups, required);
    }
    unsigned count = _sfont_u16(langsys, 4);
    for (unsigned i = 0; i < count; i++) {
      _sfont_gpos_add_feature(face, features, lookups,
                              _sfont_u16(langsys, 6 + 2 * i));
    }
  }

  /* Apply lookups in LookupList order. */
  for (unsigned i = 1; i < face->kern_lookup_count; i++) {
    uint16_t value = face->kern_lookups[i];
    unsigned j = i;
    for (; j > 0 && face->kern_lookups[j - 1] > value; j--) {
      face->kern_lookups[j] = face->kern_lookups[j - 1];
    }
    face->kern_lookups[j] = value;
  }
  face->gpos_lookups = lookups;
}

/* GPOS kerning replaces the legacy kern table whenever the font has it. */
static _sfont_kerning _sfont_face_kerning(const _sfont_face *face,
                                          unsigned left, unsigned right) {
  _sfont_kerning total = {0, 0};
  if (!face->kern_lookup_count) {
    total.advance = _sfont_kern(face->kern, left, right);
    return total;
  }
  for (unsigned i = 0; i < face->kern_lookup_count; i++) {
    _sfont_kerning value = {0, 0};
    if (_sfont_gpos_lookup(face->gpos_lookups, face->kern_lookups[i], left,
                           right, &value)) {
      total.advance += value.advance;
      total.place += value.place;
    }
  }
  return total;
}

/* Font loading and horizontal metrics. */

static bool _sfont_face_init(_sfont_face *face, _sfont_bytes bytes,
                             bool pixelated) {
  uint32_t signature = _sfont_u32(bytes, 0);
  bool cff = signature == _SFONT_TAG('O', 'T', 'T', 'O');
  if (signature != 0x00010000 && signature != _SFONT_TAG('t', 'r', 'u', 'e') &&
      !cff) {
    return false;
  }

  _sfont_bytes head = _sfont_table(bytes, _SFONT_TAG('h', 'e', 'a', 'd'));
  _sfont_bytes hhea = _sfont_table(bytes, _SFONT_TAG('h', 'h', 'e', 'a'));
  _sfont_bytes maxp = _sfont_table(bytes, _SFONT_TAG('m', 'a', 'x', 'p'));
  _sfont_bytes os2 = _sfont_table(bytes, _SFONT_TAG('O', 'S', '/', '2'));
  if (head.size < 54 || _sfont_u32(head, 12) != 0x5F0F3CF5 || hhea.size < 36 ||
      maxp.size < 6) {
    return false;
  }

  face->units_per_em = (int)_sfont_u16(head, 18);
  face->ascender = _sfont_i16(hhea, 4);
  face->descender = _sfont_i16(hhea, 6);
  face->line_gap = _sfont_i16(hhea, 8);
  if (os2.size >= 78) {
    if (_sfont_u16(os2, 62) & 0x80) { /* USE_TYPO_METRICS */
      face->ascender = _sfont_i16(os2, 68);
      face->descender = _sfont_i16(os2, 70);
      face->line_gap = _sfont_i16(os2, 72);
    } else if (!face->ascender && !face->descender) {
      face->ascender = (int)_sfont_u16(os2, 74);
      face->descender = -(int)_sfont_u16(os2, 76);
      face->line_gap = 0;
    }
  }
  face->span = face->ascender - face->descender;
  face->glyph_count = (int)_sfont_u16(maxp, 4);
  face->metric_count = (int)_sfont_u16(hhea, 34);
  if (face->units_per_em <= 0 || face->span <= 0 || face->glyph_count < 1 ||
      face->metric_count < 1 || face->metric_count > face->glyph_count) {
    return false;
  }

  face->pixelated = pixelated;
  face->cmap = _sfont_cmap(_sfont_table(bytes, _SFONT_TAG('c', 'm', 'a', 'p')),
                           &face->cmap_symbol);
  face->hmtx = _sfont_table(bytes, _SFONT_TAG('h', 'm', 't', 'x'));
  if (!face->cmap.size ||
      !_sfont_has(face->hmtx, 0,
                  (size_t)(face->glyph_count + face->metric_count) * 2)) {
    return false;
  }

  face->kern = _sfont_table(bytes, _SFONT_TAG('k', 'e', 'r', 'n'));
  _sfont_gpos_init(face, _sfont_table(bytes, _SFONT_TAG('G', 'P', 'O', 'S')));
  if (cff) {
    return _sfont_cff_init(&face->cff,
                           _sfont_table(bytes, _SFONT_TAG('C', 'F', 'F', ' ')),
                           (unsigned)face->glyph_count, face->units_per_em);
  }

  unsigned loca_format = _sfont_u16(head, 50);
  face->long_loca = loca_format == 1;
  face->loca = _sfont_table(bytes, _SFONT_TAG('l', 'o', 'c', 'a'));
  face->glyf = _sfont_table(bytes, _SFONT_TAG('g', 'l', 'y', 'f'));

  return loca_format <= 1 && face->glyf.data &&
         _sfont_has(face->loca, 0,
                    (size_t)(face->glyph_count + 1) *
                        (face->long_loca ? 4 : 2));
}

/* Map a code point, trying the U+F000 range for Symbol cmaps. */
static unsigned _sfont_face_glyph(const _sfont_face *face, uint32_t cp) {
  unsigned index = _sfont_map(face->cmap, cp);
  if (!index && face->cmap_symbol && cp < 256) {
    index = _sfont_map(face->cmap, 0xF000 + cp);
  }
  return index < (unsigned)face->glyph_count ? index : 0;
}

static float _sfont_face_advance(const _sfont_face *face, unsigned index) {
  unsigned metric = index < (unsigned)face->metric_count
                        ? index
                        : (unsigned)face->metric_count - 1;
  return (float)_sfont_u16(face->hmtx, 4 * (size_t)metric);
}

/* Glyph atlas: shelf packing, area coverage rasterizer, and cache lookup. */

static bool _sfont_pack(sfont_context_t *ctx, _sfont_atlas *atlas, int width,
                        int height, int *x, int *y) {
  int best = -1;
  for (int i = 0; i < atlas->shelf_count; i++) {
    _sfont_shelf *shelf = atlas->shelves + i;
    if (height <= shelf->height && width <= ctx->width - shelf->x &&
        (best < 0 || shelf->height < atlas->shelves[best].height)) {
      best = i;
    }
  }

  if ((best < 0 || atlas->shelves[best].height > height * 2) &&
      height <= ctx->height - atlas->used_height) {
    best = atlas->shelf_count++;
    atlas->shelves[best] =
        _sfont_literal(_sfont_shelf, 0, atlas->used_height, height);
    atlas->used_height += height;
  }

  if (best < 0) {
    return false;
  }

  _sfont_shelf *shelf = atlas->shelves + best;
  *x = shelf->x;
  *y = shelf->y;
  shelf->x += width;
  return true;
}

static void _sfont_path_bounds(const _sfont_path *p, _sfont_vec *min,
                               _sfont_vec *max) {
  *min = *max = p->edges[0].a;
  for (size_t i = 0; i < p->count; i++) {
    _sfont_edge e = p->edges[i];
    min->x = fminf(min->x, fminf(e.a.x, e.b.x));
    min->y = fminf(min->y, fminf(e.a.y, e.b.y));
    max->x = fmaxf(max->x, fmaxf(e.a.x, e.b.x));
    max->y = fmaxf(max->y, fmaxf(e.a.y, e.b.y));
  }
}

/* Add one edge's signed area to the accumulation rows. A running sum along
   each row then gives the exact coverage of every pixel. */
static void _sfont_accumulate(float *acc, size_t stride, int width,
                              int height, _sfont_vec p0, _sfont_vec p1) {
  if (p0.y == p1.y) {
    return;
  }
  float dir = 1;
  if (p0.y > p1.y) {
    _sfont_vec t = p0;
    p0 = p1;
    p1 = t;
    dir = -1;
  }

  float dxdy = (p1.x - p0.x) / (p1.y - p0.y);
  float x = p0.x;
  if (p0.y < 0) {
    x -= p0.y * dxdy;
  }
  int row_end = (int)fminf((float)height, ceilf(p1.y));
  float w = (float)width;
  for (int y = (int)fmaxf(0, p0.y); y < row_end; y++) {
    float *row = acc + (size_t)y * stride;
    float dy = fminf((float)(y + 1), p1.y) - fmaxf((float)y, p0.y);
    float x_next = x + dxdy * dy;
    float d = dy * dir;
    float x0 = fminf(fmaxf(fminf(x, x_next), 0), w);
    float x1 = fminf(fmaxf(fmaxf(x, x_next), 0), w);
    float x0_floor = floorf(x0), x1_ceil = ceilf(x1);
    int x0i = (int)x0_floor, x1i = (int)x1_ceil;
    if (x1i <= x0i + 1) {
      float xm = 0.5f * (x0 + x1) - x0_floor;
      row[x0i] += d - d * xm;
      row[x0i + 1] += d * xm;
    } else {
      float s = 1.0f / (x1 - x0);
      float x0f = x0 - x0_floor;
      float a0 = 0.5f * s * (1 - x0f) * (1 - x0f);
      float x1f = x1 - x1_ceil + 1;
      float am = 0.5f * s * x1f * x1f;
      row[x0i] += d * a0;
      if (x1i == x0i + 2) {
        row[x0i + 1] += d * (1 - a0 - am);
      } else {
        float a1 = s * (1.5f - x0f);
        row[x0i + 1] += d * (a1 - a0);
        for (int xi = x0i + 2; xi < x1i - 1; xi++) {
          row[xi] += d * s;
        }
        float a2 = a1 + (float)(x1i - x0i - 3) * s;
        row[x1i - 1] += d * (1 - a2 - am);
      }
      row[x1i] += d * am;
    }
    x = x_next;
  }
}

/* Zeroed accumulation rows for _sfont_raster_pixels(). NULL on failure. */
static float *_sfont_acc_alloc(const _sfont_path *p, int width, int height) {
  size_t stride = (size_t)width + 2;
  if ((size_t)height > SIZE_MAX / sizeof(float) / stride) {
    return NULL;
  }
  return (float *)_sfont_alloc_clear(p->allocator,
                                     stride * (size_t)height * sizeof(float));
}

/* Rasterize edges offset by (left, top) into one byte per output pixel.
   acc comes from _sfont_acc_alloc() with the same size and is consumed. */
static void _sfont_raster_pixels(const _sfont_path *p, float *acc,
                                 uint8_t *dest, size_t pixel_stride,
                                 size_t row_stride, float left, float top,
                                 int width, int height, const uint8_t *lut) {
  size_t stride = (size_t)width + 2;
  for (size_t i = 0; i < p->count; i++) {
    _sfont_edge e = p->edges[i];
    _sfont_accumulate(acc, stride, width, height,
                      _sfont_literal(_sfont_vec, e.a.x - left, e.a.y - top),
                      _sfont_literal(_sfont_vec, e.b.x - left, e.b.y - top));
  }

  for (int y = 0; y < height; y++) {
    const float *row = acc + (size_t)y * stride;
    uint8_t *out = dest + (size_t)y * row_stride;
    float sum = 0;
    for (int x = 0; x < width; x++) {
      sum += row[x];
      float coverage = fminf(fabsf(sum), 1.0f);
      out[(size_t)x * pixel_stride] = lut[(int)(coverage * 255.0f + 0.5f)];
    }
  }

  _sfont_free(p->allocator, acc);
}

/* Returns SFONT_INVALID_SIZE when the glyph cannot fit even an empty atlas. */
static sfont_result_t _sfont_raster(sfont_context_t *ctx, _sfont_atlas *atlas,
                                    _sfont_glyph *glyph, const _sfont_path *p,
                                    const uint8_t *lut) {
  if (!p->count) {
    return SFONT_OK;
  }

  _sfont_vec min, max;
  _sfont_path_bounds(p, &min, &max);
  const float coord_limit = 16777216;
  if (min.x < -coord_limit || min.y < -coord_limit || max.x > coord_limit ||
      max.y > coord_limit) {
    return SFONT_INVALID_SIZE;
  }

  int left = (int)floorf(min.x), top = (int)floorf(min.y);
  int width = (int)ceilf(max.x) - left, height = (int)ceilf(max.y) - top;
  if (!width || !height) {
    return SFONT_OK;
  }
  if (width > ctx->width - 2 || height > ctx->height - 2) {
    return SFONT_INVALID_SIZE;
  }

  /* Allocate before packing so a failure won't consume atlas space. */
  float *acc = _sfont_acc_alloc(p, width, height);
  if (!acc) {
    return SFONT_OUT_OF_MEMORY;
  }

  int px, py;
  if (!_sfont_pack(ctx, atlas, width + 2, height + 2, &px, &py)) {
    _sfont_free(p->allocator, acc);
    return SFONT_ATLAS_FULL;
  }

  size_t stride = (size_t)ctx->width;
  uint8_t *pixels = atlas->pixels + (size_t)(py + 1) * stride + (px + 1);
  _sfont_raster_pixels(p, acc, pixels, 1, stride, (float)left, (float)top,
                       width, height, lut);

  glyph->left = left - 1;
  glyph->top = top - 1;
  glyph->x = px;
  glyph->y = py;
  glyph->width = width + 2;
  glyph->height = height + 2;
  if (py < atlas->dirty_start) {
    atlas->dirty_start = py;
  }
  if (py + glyph->height > atlas->dirty_end) {
    atlas->dirty_end = py + glyph->height;
  }
  return SFONT_OK;
}

static bool _sfont_glyph_path(_sfont_path *path, const _sfont_face *face,
                              unsigned index) {
  if (face->cff.bytes.size) {
    return _sfont_cff_path(path, &face->cff, index) && !path->failed;
  }

  _sfont_outline outline = {0};
  outline.allocator = path->allocator;
  bool valid = _sfont_tt_outline(&outline, face, index, 0);
  if (valid) {
    _sfont_tt_path(path, &outline);
  }

  _sfont_free(outline.allocator, outline.points);
  return valid && !path->failed;
}

static size_t _sfont_cache_slot(const _sfont_glyph *glyphs, size_t capacity,
                                uint32_t font, uint32_t size, uint32_t index) {
  uint32_t hash = font * 0x9E3779B1u ^ size * 0x85EBCA6Bu ^ index * 0xC2B2AE35u;
  size_t slot = (hash ^ (hash >> 16)) & (capacity - 1);
  while (glyphs[slot].font_key &&
         (glyphs[slot].font_key != font || glyphs[slot].size != size ||
          glyphs[slot].index != index)) {
    slot = (slot + 1) & (capacity - 1);
  }

  return slot;
}

static bool _sfont_cache_grow(sfont_context_t *ctx) {
  size_t capacity = ctx->glyph_capacity ? ctx->glyph_capacity * 2 : 128;
  if (capacity <= ctx->glyph_capacity ||
      capacity > SIZE_MAX / sizeof(*ctx->glyphs)) {
    return false;
  }

  _sfont_glyph *glyphs = (_sfont_glyph *)_sfont_alloc_clear(
      &ctx->allocator, capacity * sizeof(*glyphs));
  if (!glyphs) {
    _SFONT_LOG(&ctx->logger, SFONT_LOGITEM_ALLOC_FAILED,
               "glyph cache allocation failed");
    return false;
  }

  for (size_t i = 0; i < ctx->glyph_capacity; i++) {
    _sfont_glyph g = ctx->glyphs[i];
    if (g.font_key) {
      glyphs[_sfont_cache_slot(glyphs, capacity, g.font_key, g.size, g.index)] =
          g;
    }
  }

  _sfont_free(&ctx->allocator, ctx->glyphs);
  ctx->glyphs = glyphs;
  ctx->glyph_capacity = capacity;
  return true;
}

/* Smooth sizes are rounded to tenths. Pixelated sizes stay exact. */
static float _sfont_size_key(const _sfont_face *face, float size,
                             uint32_t *key) {
  if (face->pixelated) {
    memcpy(key, &size, sizeof(*key));
    return size;
  }
  *key = (uint32_t)lroundf(size * 10.0f);
  return (float)*key / 10.0f;
}

static sfont_result_t _sfont_get_glyph(sfont_context_t *ctx, size_t font,
                                       float size, uint32_t size_key,
                                       uint32_t index, _sfont_glyph *out) {
  if (!ctx->glyph_capacity && !_sfont_cache_grow(ctx)) {
    return SFONT_OUT_OF_MEMORY;
  }

  uint32_t key = (uint32_t)font + 1;
  size_t slot =
      _sfont_cache_slot(ctx->glyphs, ctx->glyph_capacity, key, size_key, index);

  if (ctx->glyphs[slot].font_key) {
    *out = ctx->glyphs[slot];
    return out->state == _SFONT_GLYPH_FULL ? SFONT_ATLAS_FULL : SFONT_OK;
  }

  if (ctx->glyph_count >= ctx->glyph_capacity / 2) {
    if (!_sfont_cache_grow(ctx)) {
      return SFONT_OUT_OF_MEMORY;
    }

    slot = _sfont_cache_slot(ctx->glyphs, ctx->glyph_capacity, key, size_key,
                             index);
  }

  const _sfont_face *face = &ctx->faces[font];
  _sfont_atlas *atlas = &ctx->atlases[face->pixelated];
  _sfont_path path = {0};
  path.scale = size / (float)face->span;
  path.allocator = &ctx->allocator;
  _sfont_glyph glyph = {0};
  glyph.font_key = key;
  glyph.size = size_key;
  glyph.index = index;

  sfont_result_t result;
  if (_sfont_glyph_path(&path, face, index)) {
    result =
        _sfont_raster(ctx, atlas, &glyph, &path, ctx->lut[face->pixelated]);
  } else {
    result = path.out_of_memory ? SFONT_OUT_OF_MEMORY : SFONT_RASTER_FAILED;
  }
  _sfont_free(&ctx->allocator, path.edges);

  switch (result) {
  case SFONT_OK:
    glyph.state = _SFONT_GLYPH_READY;
    break;
  case SFONT_ATLAS_FULL:
    glyph.state = _SFONT_GLYPH_FULL;
    if (!atlas->full_logged) {
      _SFONT_WARN(&ctx->logger, SFONT_LOGITEM_ATLAS_FULL, "font atlas is full");
      atlas->full_logged = true;
    }
    if (ctx->clear_when_full && !ctx->clear_pending) {
      ctx->clear_pending = true;
      ctx->full_flush = ctx->flush_count;
    }
    break;
  case SFONT_INVALID_SIZE:
    glyph.state = _SFONT_GLYPH_BLANK;
    _SFONT_WARN(&ctx->logger, SFONT_LOGITEM_GLYPH_TOO_LARGE,
                "glyph is larger than the atlas, drawn blank");
    break;
  case SFONT_RASTER_FAILED:
    glyph.state = _SFONT_GLYPH_BLANK;
    _SFONT_WARN(&ctx->logger, SFONT_LOGITEM_RASTER_FAILED,
                "glyph outline is invalid or unsupported, drawn blank");
    break;
  default:
    _SFONT_LOG(&ctx->logger, SFONT_LOGITEM_ALLOC_FAILED,
               "glyph raster allocation failed");
    return result;
  }

  if (glyph.state != _SFONT_GLYPH_READY) {
    glyph.width = glyph.height = 0;
  }
  ctx->glyphs[slot] = glyph;
  ctx->glyph_count++;
  *out = glyph;
  return glyph.state == _SFONT_GLYPH_FULL ? SFONT_ATLAS_FULL : SFONT_OK;
}

/* Sokol graphics resources and public context lifecycle. */

#if defined(_SFONT_R8_SHADER)
/* sokol-gl's vertex shader, with coverage read from the red channel. */
#if defined(SOKOL_GLCORE)
static const char _sfont_vs_source[] =
    "#version 410\n"
    "uniform vec4 vs_params[8];\n"
    "layout(location = 0) in vec4 position;\n"
    "layout(location = 3) in float psize;\n"
    "layout(location = 0) out vec4 uv;\n"
    "layout(location = 1) in vec2 texcoord0;\n"
    "layout(location = 1) out vec4 color;\n"
    "layout(location = 2) in vec4 color0;\n"
    "void main() {\n"
    "  gl_Position = mat4(vs_params[0], vs_params[1], vs_params[2],\n"
    "                     vs_params[3]) * position;\n"
    "  gl_PointSize = psize;\n"
    "  uv = mat4(vs_params[4], vs_params[5], vs_params[6], vs_params[7]) *\n"
    "       vec4(texcoord0, 0.0, 1.0);\n"
    "  color = color0;\n"
    "}\n";
static const char _sfont_fs_source[] =
    "#version 410\n"
    "uniform sampler2D tex_smp;\n"
    "layout(location = 0) out vec4 frag_color;\n"
    "layout(location = 0) in vec4 uv;\n"
    "layout(location = 1) in vec4 color;\n"
    "void main() {\n"
    "  frag_color = vec4(color.rgb, color.a * texture(tex_smp, uv.xy).r);\n"
    "}\n";
#else
static const char _sfont_vs_source[] =
    "#version 300 es\n"
    "uniform vec4 vs_params[8];\n"
    "layout(location = 0) in vec4 position;\n"
    "layout(location = 3) in float psize;\n"
    "out vec4 uv;\n"
    "layout(location = 1) in vec2 texcoord0;\n"
    "out vec4 color;\n"
    "layout(location = 2) in vec4 color0;\n"
    "void main() {\n"
    "  gl_Position = mat4(vs_params[0], vs_params[1], vs_params[2],\n"
    "                     vs_params[3]) * position;\n"
    "  gl_PointSize = psize;\n"
    "  uv = mat4(vs_params[4], vs_params[5], vs_params[6], vs_params[7]) *\n"
    "       vec4(texcoord0, 0.0, 1.0);\n"
    "  color = color0;\n"
    "}\n";
static const char _sfont_fs_source[] =
    "#version 300 es\n"
    "precision mediump float;\n"
    "uniform highp sampler2D tex_smp;\n"
    "layout(location = 0) out highp vec4 frag_color;\n"
    "in highp vec4 uv;\n"
    "in highp vec4 color;\n"
    "void main() {\n"
    "  frag_color = vec4(color.rgb, color.a * texture(tex_smp, uv.xy).r);\n"
    "}\n";
#endif

static sg_shader _sfont_make_shader(void) {
  sg_shader_desc desc;
  memset(&desc, 0, sizeof(desc));
  desc.attrs[0].glsl_name = "position";
  desc.attrs[1].glsl_name = "texcoord0";
  desc.attrs[2].glsl_name = "color0";
  desc.attrs[3].glsl_name = "psize";
  for (int i = 0; i < 4; i++) {
    desc.attrs[i].base_type = SG_SHADERATTRBASETYPE_FLOAT;
  }
  desc.uniform_blocks[0].stage = SG_SHADERSTAGE_VERTEX;
  desc.uniform_blocks[0].size = 128; /* mvp and texture matrices */
  desc.uniform_blocks[0].glsl_uniforms[0].glsl_name = "vs_params";
  desc.uniform_blocks[0].glsl_uniforms[0].type = SG_UNIFORMTYPE_FLOAT4;
  desc.uniform_blocks[0].glsl_uniforms[0].array_count = 8;
  desc.views[0].texture.stage = SG_SHADERSTAGE_FRAGMENT;
  desc.views[0].texture.image_type = SG_IMAGETYPE_2D;
  desc.views[0].texture.sample_type = SG_IMAGESAMPLETYPE_FLOAT;
  desc.samplers[0].stage = SG_SHADERSTAGE_FRAGMENT;
  desc.samplers[0].sampler_type = SG_SAMPLERTYPE_FILTERING;
  desc.texture_sampler_pairs[0].stage = SG_SHADERSTAGE_FRAGMENT;
  desc.texture_sampler_pairs[0].view_slot = 0;
  desc.texture_sampler_pairs[0].sampler_slot = 0;
  desc.texture_sampler_pairs[0].glsl_name = "tex_smp";
  desc.vertex_func.source = _sfont_vs_source;
  desc.fragment_func.source = _sfont_fs_source;
  desc.label = "sokol-font-shader";
  return sg_make_shader(&desc);
}
#endif

static bool _sfont_atlas_init(sfont_context_t *ctx, _sfont_atlas *atlas,
                              sg_filter filter) {
  size_t count = (size_t)ctx->width * (size_t)ctx->height;
  size_t texel = ctx->single_channel ? 1 : 4;
  atlas->pixels = (uint8_t *)_sfont_alloc_clear(&ctx->allocator, count);
  atlas->shelves = (_sfont_shelf *)_sfont_alloc_clear(
      &ctx->allocator, (size_t)ctx->height * sizeof(*atlas->shelves));
  if (!ctx->single_channel) {
    atlas->upload = (uint8_t *)_sfont_alloc(&ctx->allocator, count * 4);
  }
  if (!atlas->pixels || !atlas->shelves ||
      (!ctx->single_channel && !atlas->upload)) {
    _SFONT_LOG(&ctx->logger, SFONT_LOGITEM_ALLOC_FAILED,
               "font atlas allocation failed");
    return false;
  }
  if (atlas->upload) {
    memset(atlas->upload, 255, count * 4);
  }
  atlas->dirty_start = ctx->height;

  sg_image_desc image;
  memset(&image, 0, sizeof(image));
  image.width = ctx->width;
  image.height = ctx->height;
  image.usage.copy_dst = true;
  image.pixel_format =
      ctx->single_channel ? SG_PIXELFORMAT_R8 : SG_PIXELFORMAT_RGBA8;
  image.label = "sokol-font-atlas";
  atlas->image = sg_make_image(&image);
  if (sg_query_image_state(atlas->image) != SG_RESOURCESTATE_VALID) {
    _SFONT_LOG(&ctx->logger, SFONT_LOGITEM_GFX_FAILED,
               "font atlas image creation failed");
    return false;
  }

  sg_view_desc view;
  memset(&view, 0, sizeof(view));
  view.texture.image = atlas->image;
  view.label = "sokol-font-atlas-view";
  atlas->view = sg_make_view(&view);

  sg_sampler_desc sampler;
  memset(&sampler, 0, sizeof(sampler));
  sampler.min_filter = filter;
  sampler.mag_filter = filter;
  sampler.wrap_u = SG_WRAP_CLAMP_TO_EDGE;
  sampler.wrap_v = SG_WRAP_CLAMP_TO_EDGE;
  sampler.label = "sokol-font-sampler";
  atlas->sampler = sg_make_sampler(&sampler);

  sg_buffer_desc staging;
  memset(&staging, 0, sizeof(staging));
  staging.size = count * texel;
  staging.usage.staging_buffer = true;
  staging.usage.write_transient = true;
  staging.usage.copy_src = true;
  staging.label = "sokol-font-staging";
  atlas->staging = sg_make_buffer(&staging);

  bool valid =
      sg_query_view_state(atlas->view) == SG_RESOURCESTATE_VALID &&
      sg_query_sampler_state(atlas->sampler) == SG_RESOURCESTATE_VALID &&
      sg_query_buffer_state(atlas->staging) == SG_RESOURCESTATE_VALID;
  if (!valid) {
    _SFONT_LOG(&ctx->logger, SFONT_LOGITEM_GFX_FAILED,
               "font atlas resources invalid");
  }
  return valid;
}

SOKOL_API_IMPL sfont_context_t *sfont_create(const sfont_desc_t *desc) {
  const sfont_logger_t *logger = desc ? &desc->logger : NULL;
  if (desc && (bool)(desc->allocator.alloc_fn != NULL) !=
                  (bool)(desc->allocator.free_fn != NULL)) {
    _SFONT_LOG(logger, SFONT_LOGITEM_INVALID_DESC,
               "both allocator callbacks are required");
    return NULL;
  }
  if (!sg_isvalid() || !sgl_get_context().id) {
    _SFONT_LOG(logger, SFONT_LOGITEM_GFX_FAILED,
               "sokol-gfx and sokol-gl must be initialized");
    return NULL;
  }

  int width = desc && desc->atlas_width ? desc->atlas_width : 1024;
  int height = desc && desc->atlas_height ? desc->atlas_height : 1024;
  float gamma = desc && desc->gamma != 0 ? desc->gamma : 1.0f;
  int limit = sg_query_limits().max_image_size_2d;
  if (width < 64 || height < 3 || width > limit || height > limit ||
      width % 64 || (size_t)width > SIZE_MAX / 4 / (size_t)height ||
      width > INT32_MAX / 4 / height) {
    _SFONT_LOG(logger, SFONT_LOGITEM_INVALID_DESC,
               "invalid font atlas dimensions");
    return NULL;
  }
  if (!(gamma > 0) || !isfinite(gamma)) {
    _SFONT_LOG(logger, SFONT_LOGITEM_INVALID_DESC, "invalid gamma");
    return NULL;
  }

  const sfont_allocator_t *allocator = desc ? &desc->allocator : NULL;
  sfont_context_t *ctx =
      (sfont_context_t *)_sfont_alloc_clear(allocator, sizeof(*ctx));
  if (!ctx) {
    _SFONT_LOG(logger, SFONT_LOGITEM_ALLOC_FAILED,
               "font context allocation failed");
    return NULL;
  }

  if (desc) {
    ctx->allocator = desc->allocator;
    ctx->logger = desc->logger;
    ctx->clear_when_full = desc->clear_when_full;
  }
  ctx->width = width;
  ctx->height = height;
  for (int i = 0; i < 256; i++) {
    float coverage = (float)i / 255.0f;
    ctx->lut[SFONT_FILTER_SMOOTH][i] =
        (uint8_t)lroundf(255.0f * powf(coverage, 1.0f / gamma));
    ctx->lut[SFONT_FILTER_PIXELATED][i] = (uint8_t)i;
  }

  sg_pipeline_desc pipeline;
  memset(&pipeline, 0, sizeof(pipeline));
#if defined(_SFONT_R8_SHADER)
  sg_pixelformat_info r8 = sg_query_pixelformat(SG_PIXELFORMAT_R8);
  if (r8.sample && r8.filter) {
    ctx->shader = _sfont_make_shader();
    ctx->single_channel =
        sg_query_shader_state(ctx->shader) == SG_RESOURCESTATE_VALID;
    pipeline.shader = ctx->shader;
    if (!ctx->single_channel) {
      sg_destroy_shader(ctx->shader);
      ctx->shader.id = SG_INVALID_ID;
      pipeline.shader = ctx->shader;
    }
  }
#endif
  pipeline.colors[0].blend.enabled = true;
  pipeline.colors[0].blend.src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA;
  pipeline.colors[0].blend.dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
  pipeline.colors[0].blend.src_factor_alpha = SG_BLENDFACTOR_ONE;
  pipeline.colors[0].blend.dst_factor_alpha =
      SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
  pipeline.label = "sokol-font-pipeline";

  ctx->pipeline = sgl_make_pipeline(&pipeline);

  if (!ctx->pipeline.id) {
    _SFONT_LOG(&ctx->logger, SFONT_LOGITEM_GFX_FAILED,
               "font pipeline creation failed");
    sfont_destroy(ctx);
    return NULL;
  }

  return ctx;
}

static void _sfont_atlas_discard(const sfont_allocator_t *allocator,
                                 _sfont_atlas *atlas) {
  sg_destroy_buffer(atlas->staging);
  sg_destroy_sampler(atlas->sampler);
  sg_destroy_view(atlas->view);
  sg_destroy_image(atlas->image);
  _sfont_free(allocator, atlas->shelves);
  _sfont_free(allocator, atlas->pixels);
  _sfont_free(allocator, atlas->upload);
  memset(atlas, 0, sizeof(*atlas));
}

SOKOL_API_IMPL void sfont_destroy(sfont_context_t *ctx) {
  if (!ctx) {
    return;
  }

  for (int i = 0; i < SFONT_FILTER_COUNT; i++) {
    _sfont_atlas_discard(&ctx->allocator, &ctx->atlases[i]);
  }

  if (ctx->pipeline.id) {
    sgl_destroy_pipeline(ctx->pipeline);
  }
  if (ctx->shader.id) {
    sg_destroy_shader(ctx->shader);
  }

  sfont_allocator_t allocator = ctx->allocator;
  _sfont_free(&allocator, ctx->rects);
  _sfont_free(&allocator, ctx->glyphs);
  _sfont_free(&allocator, ctx->faces);
  _sfont_free(&allocator, ctx);
}

SOKOL_API_IMPL sfont_font_t sfont_add_font(sfont_context_t *ctx,
                                           const void *bytes, size_t length,
                                           bool pixelated) {
  sfont_font_t invalid = {0};
  if (!ctx || !bytes || ctx->face_count >= UINT32_MAX - 1) {
    return invalid;
  }

  _sfont_face face;
  memset(&face, 0, sizeof(face));
  if (!_sfont_face_init(&face,
                        _sfont_literal(_sfont_bytes, (const uint8_t *)bytes,
                                       length),
                        pixelated)) {
    _SFONT_LOG(&ctx->logger, SFONT_LOGITEM_INVALID_FONT_DATA,
               "font data is unsupported or malformed");
    return invalid;
  }

  _sfont_atlas *atlas = &ctx->atlases[pixelated];
  if (!atlas->sampler.id &&
      !_sfont_atlas_init(ctx, atlas,
                         pixelated ? SG_FILTER_NEAREST : SG_FILTER_LINEAR)) {
    _sfont_atlas_discard(&ctx->allocator, atlas);
    return invalid;
  }

  _sfont_face *faces = (_sfont_face *)_sfont_reserve(
      &ctx->allocator, ctx->faces, &ctx->face_capacity, ctx->face_count + 1,
      sizeof(*ctx->faces));
  if (!faces) {
    _SFONT_LOG(&ctx->logger, SFONT_LOGITEM_ALLOC_FAILED,
               "font registration allocation failed");
    return invalid;
  }

  ctx->faces = faces;
  size_t index = ctx->face_count++;
  ctx->faces[index] = face;
  sfont_font_t font = {(uint32_t)index + 1};
  return font;
}

/* UTF-8 decoding and line layout (without shaping or bidirectional text). */

static bool _sfont_utf8(_sfont_bytes text, size_t *at, uint32_t *cp) {
  uint8_t first = text.data[(*at)++];
  if (first < 128) {
    *cp = first;
    return first != 0;
  }

  unsigned more;
  uint32_t value, minimum;
  if (first >= 0xC2 && first <= 0xDF) {
    more = 1;
    value = first & 0x1F;
    minimum = 0x80;
  } else if (first >= 0xE0 && first <= 0xEF) {
    more = 2;
    value = first & 0x0F;
    minimum = 0x800;
  } else if (first >= 0xF0 && first <= 0xF4) {
    more = 3;
    value = first & 0x07;
    minimum = 0x10000;
  } else {
    return false;
  }

  if (!_sfont_has(text, *at, more)) {
    return false;
  }

  while (more--) {

    uint8_t byte = text.data[(*at)++];
    if ((byte & 0xC0) != 0x80) {
      return false;
    }

    value = (value << 6) | (byte & 0x3F);
  }

  if (value < minimum || (value >= 0xD800 && value <= 0xDFFF) ||
      value > 0x10FFFF) {
    return false;
  }

  *cp = value;
  return true;
}

typedef struct {
  float x, y, scale;
  float left, right;
} _sfont_draw;

/* Shared measurement output. first_line_only distinguishes fitting from
   measuring. */
typedef struct {
  float max_width, width, height;
  size_t fitted;
  bool first_line_only;
} _sfont_fit;

static bool _sfont_push_rect(sfont_context_t *ctx, const _sfont_glyph *glyph,
                             float x, float y, const _sfont_draw *draw) {
  _sfont_rect *rects = (_sfont_rect *)_sfont_reserve(
      &ctx->allocator, ctx->rects, &ctx->rect_capacity, ctx->rect_count + 1,
      sizeof(*ctx->rects));
  if (!rects) {
    return false;
  }
  ctx->rects = rects;
  _sfont_rect *r = &ctx->rects[ctx->rect_count++];
  r->x0 = draw->x + (x + (float)glyph->left) * draw->scale;
  r->y0 = draw->y + (y + (float)glyph->top) * draw->scale;
  r->x1 = r->x0 + (float)glyph->width * draw->scale;
  r->y1 = r->y0 + (float)glyph->height * draw->scale;
  r->u0 = (float)glyph->x / (float)ctx->width;
  r->v0 = (float)glyph->y / (float)ctx->height;
  r->u1 = (float)(glyph->x + glyph->width) / (float)ctx->width;
  r->v1 = (float)(glyph->y + glyph->height) / (float)ctx->height;
  return true;
}

static bool _sfont_is_control(uint32_t cp) {
  return cp < 0x20 || (cp >= 0x7F && cp < 0xA0);
}

static sfont_result_t _sfont_layout(sfont_context_t *ctx, size_t font,
                                    float size, uint32_t size_key,
                                    _sfont_bytes text, _sfont_fit *fit,
                                    const _sfont_draw *draw) {
  const _sfont_face *face = &ctx->faces[font];
  bool pixel = face->pixelated;
  float em_scale = size / (float)face->span;
  float line_height = fmaxf(
      1, roundf((float)(face->span + face->line_gap) * em_scale));
  float baseline = floorf((float)face->ascender * em_scale);
  float space = _sfont_face_advance(face, _sfont_face_glyph(face, ' '));
  float tab = 4 * (pixel ? roundf(space * em_scale) : space * em_scale);
  float widest = 0, y = 0;
  size_t start = 0;

  for (;;) {
    size_t end = start;
    while (end < text.size && text.data[end] != '\n') {
      end++;
    }

    size_t content = end;
    while (content > start && text.data[content - 1] == '\r') {
      content--;
    }

    _sfont_bytes line = _sfont_slice(text, start, content - start);
    float x = 0;
    unsigned prev = UINT32_MAX;
    for (size_t at = 0; at < line.size;) {
      size_t offset = at;
      uint32_t cp;
      if (!_sfont_utf8(line, &at, &cp)) {
        cp = 0xFFFD;
        at = offset + 1;
      }

      if (_sfont_is_control(cp)) {
        float next = x;
        if (cp == '\t' && tab > 0) {
          next = (floorf(x / tab + 1e-4f) + 1) * tab;
        }
        if (fit && next > fit->max_width) {
          break;
        }
        if (fit) {
          fit->fitted = start + at;
        }
        x = next;
        prev = UINT32_MAX;
        continue;
      }

      unsigned index = _sfont_face_glyph(face, cp);
      float advance = _sfont_face_advance(face, index) * em_scale;
      float kern = 0, place = 0;
      if (prev != UINT32_MAX) {
        _sfont_kerning k = _sfont_face_kerning(face, prev, index);
        kern = (float)k.advance * em_scale;
        place = (float)k.place * em_scale;
      }
      if (pixel) {
        advance = roundf(advance);
        kern = roundf(kern);
        place = roundf(place);
      }
      float pen = x + kern;

      if (fit && pen + advance > fit->max_width) {
        break;
      }
      if (fit) {
        fit->fitted = start + at;
      }

      if (draw) {
        /* Snap the glyph origin to the raster grid it was drawn on. */
        float origin = pixel ? pen + place : roundf(pen + place);
        /* Keep some room for outlines overhanging their advances. */
        float left = draw->x + (origin - line_height) * draw->scale;
        float right = draw->x + (origin + advance + line_height) * draw->scale;
        if (right >= draw->left && left <= draw->right) {
          _sfont_glyph glyph;
          sfont_result_t result =
              _sfont_get_glyph(ctx, font, size, size_key, index, &glyph);
          if (result != SFONT_OK) {
            return result;
          }
          if (glyph.width &&
              !_sfont_push_rect(ctx, &glyph, origin, y + baseline, draw)) {
            return SFONT_OUT_OF_MEMORY;
          }
        }
      }

      x = pen + advance;
      prev = index;
    }

    widest = fmaxf(widest, x);
    y += line_height;

    if (end == text.size || (fit && fit->first_line_only)) {
      break;
    }

    start = end + 1;
  }

  if (fit) {
    fit->width = widest;
    fit->height = y;
  }
  return SFONT_OK;
}

static sfont_result_t _sfont_check(const sfont_context_t *ctx,
                                   sfont_font_t font) {
  if (!ctx) {
    return SFONT_INVALID_CONTEXT;
  }
  return font.id && font.id <= ctx->face_count ? SFONT_OK
                                               : SFONT_INVALID_FONT;
}

static sfont_result_t _sfont_text_params(const sfont_context_t *ctx,
                                         sfont_font_t font, float size,
                                         const char *text, size_t length) {
  sfont_result_t result = _sfont_check(ctx, font);
  if (result != SFONT_OK) {
    return result;
  }
  if (!(size >= 0.2f && size <= 3276.0f)) {
    return SFONT_INVALID_SIZE;
  }
  return text || !length ? SFONT_OK : SFONT_INVALID_TEXT;
}

SOKOL_API_IMPL sfont_result_t sfont_raster_icon(sfont_context_t *ctx,
                                                sfont_font_t font,
                                                const char *text,
                                                size_t length, uint8_t *rgba,
                                                int width, int height) {
  sfont_result_t result = _sfont_check(ctx, font);
  if (result != SFONT_OK) {
    return result;
  }
  if (!text || !length) {
    return SFONT_INVALID_TEXT;
  }
  if (!rgba || width <= 0 || height <= 0 || width > INT32_MAX / 4 ||
      (size_t)width > SIZE_MAX / 4 / (size_t)height) {
    return SFONT_INVALID_ARGUMENT;
  }

  const _sfont_face *face = &ctx->faces[font.id - 1];
  _sfont_path path = {0};
  path.scale = (float)height / (float)face->span;
  path.allocator = &ctx->allocator;
  _sfont_bytes bytes = {(const uint8_t *)text, length};
  result = SFONT_MISSING_GLYPH;
  for (size_t at = 0; at < length;) {
    uint32_t cp;
    if (!_sfont_utf8(bytes, &at, &cp)) {
      result = SFONT_INVALID_TEXT;
      goto done;
    }

    unsigned index = _sfont_face_glyph(face, cp);
    if (!index) {
      goto done;
    }
    if (!_sfont_glyph_path(&path, face, index)) {
      result = SFONT_RASTER_FAILED;
      goto done;
    }

    path.offset_x += _sfont_face_advance(face, index) * path.scale;
  }

  if (path.count) {
    _sfont_vec min, max;
    _sfont_path_bounds(&path, &min, &max);
    float ink_width = max.x - min.x, ink_height = max.y - min.y;
    if (ink_width <= 0 || ink_height <= 0) {
      goto done;
    }

    float scale =
        0.85f * fminf((float)width / ink_width, (float)height / ink_height);
    float x = ((float)width - ink_width * scale) * 0.5f;
    float y = ((float)height - ink_height * scale) * 0.5f;
    for (size_t i = 0; i < path.count; i++) {
      _sfont_edge *edge = &path.edges[i];
      edge->a = _sfont_literal(_sfont_vec, x + (edge->a.x - min.x) * scale,
                               y + (edge->a.y - min.y) * scale);
      edge->b = _sfont_literal(_sfont_vec, x + (edge->b.x - min.x) * scale,
                               y + (edge->b.y - min.y) * scale);
    }

    float *acc = _sfont_acc_alloc(&path, width, height);
    if (!acc) {
      result = SFONT_OUT_OF_MEMORY;
      goto done;
    }
    size_t stride = (size_t)width * 4;
    memset(rgba, 255, stride * (size_t)height);
    _sfont_raster_pixels(&path, acc, rgba + 3, 4, stride, 0, 0, width, height,
                         ctx->lut[SFONT_FILTER_SMOOTH]);
    result = SFONT_OK;
  }

done:
  _sfont_free(&ctx->allocator, path.edges);
  return result;
}

SOKOL_API_IMPL float sfont_size_for_em(const sfont_context_t *ctx,
                                       sfont_font_t font, float em_size) {
  if (_sfont_check(ctx, font) != SFONT_OK) {
    return 0;
  }
  const _sfont_face *face = &ctx->faces[font.id - 1];
  return em_size * (float)face->span / (float)face->units_per_em;
}

SOKOL_API_IMPL sfont_result_t sfont_query_metrics(const sfont_context_t *ctx,
                                                  sfont_font_t font,
                                                  float size,
                                                  sfont_metrics_t *metrics) {
  sfont_result_t result = _sfont_text_params(ctx, font, size, "", 0);
  if (result != SFONT_OK) {
    return result;
  }
  if (!metrics) {
    return SFONT_INVALID_ARGUMENT;
  }
  const _sfont_face *face = &ctx->faces[font.id - 1];
  uint32_t key;
  float em_scale = _sfont_size_key(face, size, &key) / (float)face->span;
  metrics->ascender = (float)face->ascender * em_scale;
  metrics->descender = -(float)face->descender * em_scale;
  metrics->line_gap = (float)face->line_gap * em_scale;
  metrics->line_height =
      fmaxf(1, roundf((float)(face->span + face->line_gap) * em_scale));
  metrics->baseline = floorf((float)face->ascender * em_scale);
  return SFONT_OK;
}

SOKOL_API_IMPL sfont_result_t sfont_measure(const sfont_context_t *ctx,
                                            sfont_font_t font, float size,
                                            const char *text, size_t length,
                                            float *width, float *height) {
  _sfont_fit fit;
  memset(&fit, 0, sizeof(fit));
  fit.max_width = INFINITY;
  sfont_result_t result = _sfont_text_params(ctx, font, size, text, length);
  if (result == SFONT_OK && length) {
    const _sfont_face *face = &ctx->faces[font.id - 1];
    uint32_t key;
    float quantized = _sfont_size_key(face, size, &key);
    /* Layout without draw state only reads the context. */
    result = _sfont_layout((sfont_context_t *)ctx, font.id - 1, quantized, key,
                           _sfont_literal(_sfont_bytes,
                                          (const uint8_t *)text, length),
                           &fit, NULL);
  }
  if (width) {
    *width = fit.width;
  }
  if (height) {
    *height = fit.height;
  }
  return result;
}

SOKOL_API_IMPL sfont_result_t sfont_fit(const sfont_context_t *ctx,
                                        sfont_font_t font, float size,
                                        const char *text, size_t length,
                                        float max_width, size_t *fitted,
                                        float *width) {
  _sfont_fit fit;
  memset(&fit, 0, sizeof(fit));
  fit.max_width = max_width;
  fit.first_line_only = true;
  sfont_result_t result = _sfont_text_params(ctx, font, size, text, length);
  if (result == SFONT_OK && length && max_width >= 0) {
    const _sfont_face *face = &ctx->faces[font.id - 1];
    uint32_t key;
    float quantized = _sfont_size_key(face, size, &key);
    result = _sfont_layout((sfont_context_t *)ctx, font.id - 1, quantized, key,
                           _sfont_literal(_sfont_bytes,
                                          (const uint8_t *)text, length),
                           &fit, NULL);
  }
  if (fitted) {
    *fitted = fit.fitted;
  }
  if (width) {
    *width = fit.width;
  }
  return result;
}

SOKOL_API_IMPL sfont_result_t sfont_draw_clipped(sfont_context_t *ctx,
                                                 sfont_font_t font, float size,
                                                 const char *text,
                                                 size_t length, float x,
                                                 float y, float scale,
                                                 uint32_t rgba, float left,
                                                 float right) {
  sfont_result_t result = _sfont_text_params(ctx, font, size, text, length);
  if (result != SFONT_OK) {
    return result;
  }
  if (!(scale > 0) || !isfinite(scale) || !isfinite(x) || !isfinite(y)) {
    return SFONT_INVALID_ARGUMENT;
  }
  if (!length) {
    return SFONT_OK;
  }

  /* A full atlas is cleared once the frame that filled it was flushed. */
  if (ctx->clear_pending && ctx->flush_count != ctx->full_flush) {
    sfont_clear_cache(ctx);
  }

  size_t index = font.id - 1;
  const _sfont_face *face = &ctx->faces[index];
  uint32_t key;
  float quantized = _sfont_size_key(face, size, &key);
  _sfont_draw draw;
  draw.x = x;
  draw.y = y;
  draw.scale = scale;
  draw.left = left;
  draw.right = right;
  /* Cache every visible glyph first so a failure cannot queue half a
     string. */
  ctx->rect_count = 0;
  result = _sfont_layout(ctx, index, quantized, key,
                         _sfont_literal(_sfont_bytes, (const uint8_t *)text,
                                        length),
                         NULL, &draw);
  if (result != SFONT_OK || !ctx->rect_count) {
    return result;
  }

  _sfont_atlas *atlas = &ctx->atlases[face->pixelated];
  sgl_enable_texture();
  sgl_texture(atlas->view, atlas->sampler);
  sgl_push_pipeline();
  sgl_load_pipeline(ctx->pipeline);
  sgl_begin_quads();
  for (size_t i = 0; i < ctx->rect_count; i++) {
    const _sfont_rect *r = &ctx->rects[i];
    sgl_v2f_t2f_c1i(r->x0, r->y0, r->u0, r->v0, rgba);
    sgl_v2f_t2f_c1i(r->x1, r->y0, r->u1, r->v0, rgba);
    sgl_v2f_t2f_c1i(r->x1, r->y1, r->u1, r->v1, rgba);
    sgl_v2f_t2f_c1i(r->x0, r->y1, r->u0, r->v1, rgba);
  }
  sgl_end();
  sgl_pop_pipeline();
  sgl_disable_texture();
  return SFONT_OK;
}

SOKOL_API_IMPL sfont_result_t sfont_draw(sfont_context_t *ctx,
                                         sfont_font_t font, float size,
                                         const char *text, size_t length,
                                         float x, float y, float scale,
                                         uint32_t rgba) {
  return sfont_draw_clipped(ctx, font, size, text, length, x, y, scale, rgba,
                            -INFINITY, INFINITY);
}

SOKOL_API_IMPL void sfont_clear_cache(sfont_context_t *ctx) {
  if (!ctx) {
    return;
  }
  ctx->glyph_count = 0;
  ctx->clear_pending = false;
  if (ctx->glyphs) {
    memset(ctx->glyphs, 0, ctx->glyph_capacity * sizeof(*ctx->glyphs));
  }
  for (int i = 0; i < SFONT_FILTER_COUNT; i++) {
    _sfont_atlas *atlas = &ctx->atlases[i];
    if (!atlas->pixels) {
      continue;
    }
    memset(atlas->pixels, 0, (size_t)ctx->width * (size_t)ctx->height);
    atlas->shelf_count = 0;
    atlas->used_height = 0;
    atlas->dirty_start = ctx->height;
    atlas->dirty_end = 0;
    atlas->full_logged = false;
  }
}

SOKOL_API_IMPL sfont_cache_info_t
sfont_query_cache_info(const sfont_context_t *ctx) {
  sfont_cache_info_t info;
  memset(&info, 0, sizeof(info));
  if (ctx) {
    info.font_count = ctx->face_count;
    info.glyph_count = ctx->glyph_count;
    info.atlas_width = ctx->width;
    info.atlas_height = ctx->height;
    info.single_channel = ctx->single_channel;
    for (int i = 0; i < SFONT_FILTER_COUNT; i++) {
      info.used_height[i] = ctx->atlases[i].used_height;
      info.shelf_count[i] = ctx->atlases[i].shelf_count;
    }
  }
  return info;
}

SOKOL_API_IMPL void sfont_flush(sfont_context_t *ctx) {
  if (!ctx) {
    return;
  }

  ctx->flush_count++;
  for (int i = 0; i < SFONT_FILTER_COUNT; i++) {
    _sfont_atlas *atlas = &ctx->atlases[i];
    int height = atlas->dirty_end - atlas->dirty_start;
    if (height <= 0) {
      continue;
    }

    /* Full rows keep the staging offset zero and the row pitch aligned. */
    size_t row = (size_t)ctx->width * (size_t)atlas->dirty_start;
    size_t count = (size_t)ctx->width * (size_t)height;
    const uint8_t *source = atlas->pixels + row;
    size_t pitch = (size_t)ctx->width;
    if (!ctx->single_channel) {
      uint8_t *upload = atlas->upload + row * 4;
      for (size_t p = 0; p < count; p++) {
        upload[4 * p + 3] = source[p];
      }
      source = upload;
      pitch *= 4;
    }

    sg_write_buffer_desc write;
    memset(&write, 0, sizeof(write));
    write.src.data.ptr = source;
    write.src.data.size = (size_t)height * pitch;
    write.dst.buffer = atlas->staging;
    sg_write_buffer_transient(&write);

    sg_copy_buffer_to_image_desc copy;
    memset(&copy, 0, sizeof(copy));
    copy.src.buffer = atlas->staging;
    copy.src.bytes_per_row = (int)pitch;
    copy.src.bytes_per_slice = (int)((size_t)height * pitch);
    copy.dst.image = atlas->image;
    copy.dst.y = atlas->dirty_start;
    copy.size.width = ctx->width;
    copy.size.height = height;
    sg_copy_buffer_to_image(&copy);
    atlas->dirty_start = ctx->height;
    atlas->dirty_end = 0;
  }
}

#undef _SFONT_LOG
#undef _SFONT_WARN
#undef _SFONT_TAG
#undef _sfont_literal
#endif /* SOKOL_FONT_IMPL_INCLUDED */
