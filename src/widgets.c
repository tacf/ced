#include "widgets.h"

#include "sokol_app.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Heap copy of s, NULL becomes "" */
static char *copy_text(const char *s) {
    if (!s) {
        s = "";
    }
    size_t n = strlen(s) + 1;
    char *out = malloc(n);
    if (out) {
        memcpy(out, s, n);
    }
    return out;
}

/* Replaces *dst with a copy of s, keeps the old text on failure */
static void set_text(char **dst, const char *s) {
    char *t = copy_text(s);
    if (t) {
        free(*dst);
        *dst = t;
    }
}

/* Unset (all zero) colors fall back to the theme */
static FuiColor or_color(FuiColor c, FuiColor fallback) {
    return (c.r == 0 && c.g == 0 && c.b == 0 && c.a == 0) ? fallback : c;
}

static float or_float(float v, float fallback) {
    return v == 0 ? fallback : v;
}

static bool overlaps(WorkspaceRect a, WorkspaceRect b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

/* Label */

typedef struct {
    FuiWidget base;
    char *text;
    const char *(*text_fn)(void *user); /* overrides text when set */
    void *user;
    FuiColor color;
    float size;
} Label;

static const char *label_text(const Label *l) {
    const char *s = l->text_fn ? l->text_fn(l->user) : l->text;
    return s ? s : "";
}

static float label_font(const Label *l, const FuiContext *c) {
    return or_float(l->size, c->theme->font_size);
}

static FuiSize label_measure(FuiWidget *w, FuiContext *c, FuiSize max) {
    (void) max;
    Label *l = (Label *) w;
    return fui_measure_text(c, label_text(l), label_font(l, c));
}

static void label_draw(FuiWidget *w, FuiContext *c) {
    Label *l = (Label *) w;
    float size = label_font(l, c);
    const char *s = label_text(l);
    FuiSize m = fui_measure_text(c, s, size);
    WorkspaceRect b = w->bounds;
    renderer_text(c->renderer, b.x, b.y + (b.h - m.h) / 2, s, size, or_color(l->color, c->theme->text));
}

static void label_destroy(FuiWidget *w) {
    free(((Label *) w)->text);
    free(w);
}

static const FuiWidgetClass label_class = {
    .measure = label_measure,
    .draw = label_draw,
    .destroy = label_destroy,
};

static Label *as_label(FuiWidget *w) {
    return w && w->cls == &label_class ? (Label *) w : NULL;
}

FuiWidget *fui_label(const char *text) {
    Label *l = calloc(1, sizeof *l);
    if (!l) {
        return NULL;
    }
    l->base.cls = &label_class;
    l->text = copy_text(text);
    if (!l->text) {
        free(l);
        return NULL;
    }
    return &l->base;
}

FuiWidget *fui_label_dynamic(const char *(*text)(void *user), void *user) {
    Label *l = calloc(1, sizeof *l);
    if (!l) {
        return NULL;
    }
    l->base.cls = &label_class;
    l->text_fn = text;
    l->user = user;
    return &l->base;
}

FuiWidget *fui_label_color(FuiWidget *label, FuiColor c) {
    Label *l = as_label(label);
    if (l) {
        l->color = c;
    }
    return label;
}

FuiWidget *fui_label_size(FuiWidget *label, float size) {
    Label *l = as_label(label);
    if (l) {
        l->size = size;
    }
    return label;
}

void fui_label_set_text(FuiWidget *label, const char *text) {
    Label *l = as_label(label);
    if (l) {
        set_text(&l->text, text);
    }
}

/* Button */

typedef struct {
    FuiWidget base;
    char *text;
    FuiButtonFn on_click;
    void *user;
    FuiSize min_size;
    FuiSize padding;
    float radius; /* negative uses the theme corner radius */
} Button;

static FuiSize button_measure(FuiWidget *w, FuiContext *c, FuiSize max) {
    (void) max;
    Button *b = (Button *) w;
    FuiSize m = fui_measure_text(c, b->text, c->theme->font_size);
    return (FuiSize) {
        fmaxf(b->min_size.w, m.w + 2 * b->padding.w),
        fmaxf(b->min_size.h, m.h + 2 * b->padding.h),
    };
}

static void button_draw(FuiWidget *w, FuiContext *c) {
    Button *b = (Button *) w;
    const FuiTheme *t = c->theme;
    WorkspaceRect r = w->bounds;
    bool hovered = fui_hovered(c, w);
    FuiColor fill = t->button;
    if (c->captured == w && hovered) {
        fill = t->button_pressed;
    } else if (hovered) {
        fill = t->button_hover;
    }
    float radius = b->radius < 0 ? t->corner_radius : b->radius;
    renderer_rect(c->renderer, r, radius, 0, fill, fill);
    FuiSize m = fui_measure_text(c, b->text, t->font_size);
    renderer_text(c->renderer, r.x + b->padding.w, r.y + (r.h - m.h) / 2, b->text, t->font_size, t->text_bright);
}

static bool button_handle(FuiWidget *w, FuiContext *c, const FuiEvent *e) {
    Button *b = (Button *) w;
    if (e->type == FUI_EVENT_MOUSE_DOWN) {
        if (e->button == SAPP_MOUSEBUTTON_LEFT && workspace_contains(w->bounds, e->x, e->y)) {
            fui_capture(c, w);
            return true;
        }
    } else if (e->type == FUI_EVENT_MOUSE_UP && c->captured == w) {
        fui_release(c);
        if (workspace_contains(w->bounds, e->x, e->y) && b->on_click) {
            b->on_click(w, b->user);
        }
        return true;
    }
    return false;
}

static void button_destroy(FuiWidget *w) {
    free(((Button *) w)->text);
    free(w);
}

static const FuiWidgetClass button_class = {
    .measure = button_measure,
    .draw = button_draw,
    .handle = button_handle,
    .destroy = button_destroy,
};

static Button *as_button(FuiWidget *w) {
    return w && w->cls == &button_class ? (Button *) w : NULL;
}

FuiWidget *fui_button(const char *text, FuiButtonFn on_click, void *user) {
    Button *b = calloc(1, sizeof *b);
    if (!b) {
        return NULL;
    }
    b->base.cls = &button_class;
    b->text = copy_text(text);
    if (!b->text) {
        free(b);
        return NULL;
    }
    b->on_click = on_click;
    b->user = user;
    b->padding = (FuiSize) { 10, 7 };
    b->radius = -1;
    return &b->base;
}

FuiWidget *fui_button_min_size(FuiWidget *button, float w, float h) {
    Button *b = as_button(button);
    if (b) {
        b->min_size = (FuiSize) { w, h };
    }
    return button;
}

void fui_button_set_text(FuiWidget *button, const char *text) {
    Button *b = as_button(button);
    if (b) {
        set_text(&b->text, text);
    }
}

/* Shape */

typedef struct {
    FuiWidget base;
    float width, height, radius, border;
    FuiColor fill, stroke;
} Shape;

static FuiSize shape_measure(FuiWidget *w, FuiContext *c, FuiSize max) {
    (void) c;
    (void) max;
    Shape *s = (Shape *) w;
    return (FuiSize) { s->width, s->height };
}

static void shape_draw(FuiWidget *w, FuiContext *c) {
    Shape *s = (Shape *) w;
    renderer_rect(c->renderer, w->bounds, s->radius, s->border, or_color(s->fill, c->theme->shape_fill),
      or_color(s->stroke, c->theme->shape_border));
}

static const FuiWidgetClass shape_class = {
    .measure = shape_measure,
    .draw = shape_draw,
};

static Shape *as_shape(FuiWidget *w) {
    return w && w->cls == &shape_class ? (Shape *) w : NULL;
}

FuiWidget *fui_rect(float w, float h, float radius) {
    Shape *s = calloc(1, sizeof *s);
    if (!s) {
        return NULL;
    }
    s->base.cls = &shape_class;
    s->width = w;
    s->height = h;
    s->radius = radius;
    return &s->base;
}

FuiWidget *fui_circle(float diameter) {
    return fui_rect(diameter, diameter, diameter / 2);
}

FuiWidget *fui_shape_fill(FuiWidget *shape, FuiColor c) {
    Shape *s = as_shape(shape);
    if (s) {
        s->fill = c;
    }
    return shape;
}

FuiWidget *fui_shape_border(FuiWidget *shape, float width, FuiColor c) {
    Shape *s = as_shape(shape);
    if (s) {
        s->border = width;
        s->stroke = c;
    }
    return shape;
}

/* Spacer */

typedef struct {
    FuiWidget base;
    float width, height;
} Spacer;

static FuiSize spacer_measure(FuiWidget *w, FuiContext *c, FuiSize max) {
    (void) c;
    (void) max;
    Spacer *s = (Spacer *) w;
    return (FuiSize) { s->width, s->height };
}

static const FuiWidgetClass spacer_class = {
    .measure = spacer_measure,
};

FuiWidget *fui_spacer(float w, float h) {
    Spacer *s = calloc(1, sizeof *s);
    if (!s) {
        return NULL;
    }
    s->base.cls = &spacer_class;
    s->width = w;
    s->height = h;
    return &s->base;
}

/* Canvas */

typedef struct {
    FuiWidget base;
    float width, height; /* 0 fills the available space */
    FuiCanvasFn draw;
    void *user;
} Canvas;

static FuiSize canvas_measure(FuiWidget *w, FuiContext *c, FuiSize max) {
    (void) c;
    Canvas *v = (Canvas *) w;
    return (FuiSize) { or_float(v->width, max.w), or_float(v->height, max.h) };
}

static void canvas_draw(FuiWidget *w, FuiContext *c) {
    Canvas *v = (Canvas *) w;
    if (!v->draw) {
        return;
    }
    renderer_push_clip(c->renderer, w->bounds);
    v->draw(c, w->bounds, v->user);
    renderer_pop_clip(c->renderer);
}

static const FuiWidgetClass canvas_class = {
    .measure = canvas_measure,
    .draw = canvas_draw,
};

FuiWidget *fui_canvas(float w, float h, FuiCanvasFn draw, void *user) {
    Canvas *v = calloc(1, sizeof *v);
    if (!v) {
        return NULL;
    }
    v->base.cls = &canvas_class;
    v->width = w;
    v->height = h;
    v->draw = draw;
    v->user = user;
    return &v->base;
}

/* Stack */

typedef struct {
    FuiWidget base;
    bool vertical;
    float spacing, padding;
    FuiAlign align;
    FuiWidget **children;
    int count, cap;
} Stack;

static FuiSize stack_inner(const Stack *s, FuiSize avail) {
    return (FuiSize) { fmaxf(0, avail.w - 2 * s->padding), fmaxf(0, avail.h - 2 * s->padding) };
}

/* Main axis then cross axis */
static void stack_split(const Stack *s, FuiSize sz, float *main, float *cross) {
    *main = s->vertical ? sz.h : sz.w;
    *cross = s->vertical ? sz.w : sz.h;
}

static FuiSize stack_measure(FuiWidget *w, FuiContext *c, FuiSize max) {
    Stack *s = (Stack *) w;
    FuiSize in = stack_inner(s, max);
    float sum = 0, cross = 0;
    for (int i = 0; i < s->count; i++) {
        float m, cr;
        stack_split(s, fui_measure(s->children[i], c, in), &m, &cr);
        sum += m + (i > 0 ? s->spacing : 0);
        cross = fmaxf(cross, cr);
    }
    sum += 2 * s->padding;
    cross += 2 * s->padding;
    return s->vertical ? (FuiSize) { cross, sum } : (FuiSize) { sum, cross };
}

static void stack_layout(FuiWidget *w, FuiContext *c, WorkspaceRect r) {
    Stack *s = (Stack *) w;
    w->bounds = r;
    FuiSize in = stack_inner(s, (FuiSize) { r.w, r.h });
    float main_avail, cross_avail;
    stack_split(s, in, &main_avail, &cross_avail);
    float cursor = s->padding;
    for (int i = 0; i < s->count; i++) {
        FuiWidget *ch = s->children[i];
        float m, cross, offset = 0;
        stack_split(s, fui_measure(ch, c, in), &m, &cross);
        switch (s->align) {
        case FUI_ALIGN_CENTER:
            offset = (cross_avail - cross) / 2;
            break;
        case FUI_ALIGN_END:
            offset = cross_avail - cross;
            break;
        case FUI_ALIGN_STRETCH:
            cross = cross_avail;
            break;
        default:
            break;
        }
        if (s->vertical) {
            fui_layout(ch, c, (WorkspaceRect) { r.x + s->padding + offset, r.y + cursor, cross, m });
        } else {
            fui_layout(ch, c, (WorkspaceRect) { r.x + cursor, r.y + s->padding + offset, m, cross });
        }
        cursor += m + s->spacing;
    }
}

static void stack_draw(FuiWidget *w, FuiContext *c) {
    Stack *s = (Stack *) w;
    WorkspaceRect clip = renderer_current_clip(c->renderer);
    for (int i = 0; i < s->count; i++) {
        if (overlaps(s->children[i]->bounds, clip)) {
            fui_draw(s->children[i], c);
        }
    }
}

static bool stack_handle(FuiWidget *w, FuiContext *c, const FuiEvent *e) {
    Stack *s = (Stack *) w;
    return fui_dispatch_pointer(c, e, s->children, s->count);
}

static void stack_destroy(FuiWidget *w) {
    Stack *s = (Stack *) w;
    for (int i = 0; i < s->count; i++) {
        fui_destroy(s->children[i]);
    }
    free(s->children);
    free(s);
}

static const FuiWidgetClass stack_class = {
    .measure = stack_measure,
    .layout = stack_layout,
    .draw = stack_draw,
    .handle = stack_handle,
    .destroy = stack_destroy,
};

static FuiWidget *stack_new(bool vertical, float spacing) {
    Stack *s = calloc(1, sizeof *s);
    if (!s) {
        return NULL;
    }
    s->base.cls = &stack_class;
    s->vertical = vertical;
    s->spacing = spacing;
    return &s->base;
}

static Stack *as_stack(FuiWidget *w) {
    return w && w->cls == &stack_class ? (Stack *) w : NULL;
}

FuiWidget *fui_vstack(float spacing) {
    return stack_new(true, spacing);
}

FuiWidget *fui_hstack(float spacing) {
    return stack_new(false, spacing);
}

FuiWidget *fui_stack_add(FuiWidget *stack, FuiWidget *child) {
    Stack *s = as_stack(stack);
    if (!child) {
        return stack;
    }
    if (!s) {
        fui_destroy(child); /* nothing would own it */
        return stack;
    }
    if (s->count == s->cap) {
        int cap = s->cap ? s->cap * 2 : 8;
        FuiWidget **grown = realloc(s->children, (size_t) cap * sizeof *grown);
        if (!grown) {
            fui_destroy(child);
            return stack;
        }
        s->children = grown;
        s->cap = cap;
    }
    s->children[s->count++] = child;
    return stack;
}

FuiWidget *fui_stack_padding(FuiWidget *stack, float p) {
    Stack *s = as_stack(stack);
    if (s) {
        s->padding = p;
    }
    return stack;
}

FuiWidget *fui_stack_align(FuiWidget *stack, FuiAlign a) {
    Stack *s = as_stack(stack);
    if (s) {
        s->align = a;
    }
    return stack;
}
