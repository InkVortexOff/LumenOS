#ifndef LUMEN_DOM_H
#define LUMEN_DOM_H

#include "types.h"
#include "font.h"

#define STYLE_AUTO INT32_MIN

typedef struct { int top, right, bottom, left; } Box4;

enum {
    DISP_BLOCK = 0,
    DISP_INLINE = 1,
    DISP_INLINE_BLOCK = 2,
    DISP_FLEX = 3,
    DISP_NONE = 4,
};

enum { FLEX_ROW = 0, FLEX_COL = 1 };
enum { JUST_START = 0, JUST_CENTER = 1, JUST_END = 2, JUST_BETWEEN = 3 };
enum { ALIGN_START = 0, ALIGN_CENTER = 1, ALIGN_END = 2, ALIGN_STRETCH = 3 };
enum { POS_STATIC = 0, POS_RELATIVE = 1, POS_ABSOLUTE = 2 };
enum { TA_LEFT = 0, TA_CENTER = 1, TA_RIGHT = 2 };
enum { BG_NONE = 0, BG_SOLID = 1, BG_GRAD_V = 2, BG_GRAD_H = 3, BG_GRAD_D = 4 };
enum { WS_NORMAL = 0, WS_NOWRAP = 1, WS_PRE = 2 };

typedef struct {
    int width, height;
    u8 width_pct, height_pct;
    int min_width, max_width;
    Box4 margin, padding;
    u8 margin_auto[4];
    int border_w;
    u32 border_color;
    int border_bottom_w;
    u32 border_bottom_color;
    int radius;

    u32 color;
    u32 bg1, bg2;
    u8 bg_type;
    u8 font_family;
    u8 bold;
    int font_size;
    int line_height;
    u8 text_align;
    u8 white_space;

    u8 display;
    u8 flex_dir;
    u8 justify;
    u8 align_items;
    u8 position;
    int top, bottom, left, right;
    int flex_grow;
    int gap;
    int z_index;

    int shadow_x, shadow_y, shadow_blur;
    u32 shadow_color;
    u8 overflow_hidden;
    u8 opacity;
} Style;

typedef struct Frag Frag;
typedef struct Node Node;

typedef struct {
    char *key;
    char *value;
} Attr;

struct Node {
    u8 type;        /* 0 element, 1 text */
    u8 hover;
    u8 active;
    u8 is_block;
    const char *tag;
    char *text;
    Attr *attrs;
    int nattrs;
    Node *parent, *first, *last, *next;
    Style st;
    int x, y, w, h;
    int cx, cy, cw, ch;
    Frag *frags;
    u8 box_set;
};

struct Frag {
    Node *node;
    const char *text;
    int len;
    int x, baseline;
    int w, line_h;
    int adv;
    const FontFace *font;
    u32 color;
    Frag *next;
};

typedef struct Doc {
    Node *root;
    int width, height;
    int hover_path[64];
    int hover_depth;
    int have_hover;
    int viewport_w, viewport_h;
    char *css;      /* theme css + page css + inline <style> */
} Doc;

Doc *doc_create(const char *html, const char *css);
void doc_layout(Doc *doc, int width, int height);
void doc_paint(Doc *doc, int ox, int oy, int clip_x, int clip_y, int clip_w, int clip_h);
Node *doc_hit(Doc *doc, int px, int py);
Node *doc_hit_action(Doc *doc, int px, int py);
void doc_set_hover(Doc *doc, Node *n);
void doc_clear_hover(Doc *doc);
const char *node_attr(Node *n, const char *key);
int node_has_attr(Node *n, const char *key);
void node_path(Node *n, int *path, int *depth);
Node *doc_resolve_path(Doc *doc, const int *path, int depth);
int doc_fragment_count(void);
void doc_reset_fragments(void);
Frag *frag_new(void);
int text_width_raw(const FontFace *f, const char *s, int len);
int line_height_of(const Style *st);

/* css */
void css_compute_styles(Doc *doc);
void style_init_default(Style *s, const Style *parent, const char *tag);
void style_apply_decl(Style *s, const char *prop, const char *val);
u32 parse_color(const char *s, int *ok);
void doc_add_css_text(Doc *doc, const char *txt, int len);

/* layout */
void layout_document(Doc *doc);
int paint_text_width(const FontFace *f, const char *s, int len);
const FontFace *style_font(const Style *st);

/* paint */
typedef struct {
    int x0, y0, x1, y1;
    int active;
} ClipRect;

void paint_doc(Doc *doc, int clip_x, int clip_y, int clip_w, int clip_h);
void draw_text(const FontFace *f, const char *s, int len, int x, int baseline, u32 color, u8 alpha);
void draw_text_clipped(const FontFace *f, const char *s, int len, int x, int baseline, u32 color, u8 alpha);

#endif
