#include "dom.h"
#include "arch.h"
#include "lib.h"

typedef struct {
    Frag *pool;
    int cap, used;
} FragStore;

static FragStore g_frags;

void doc_reset_fragments(void) {
    g_frags.pool = NULL;
    g_frags.cap = 0;
    g_frags.used = 0;
}
int doc_fragment_count(void) { return g_frags.used; }

Frag *frag_new(void) {
    if (!g_frags.pool || g_frags.used >= g_frags.cap) {
        int cap = 8192;
        g_frags.pool = (Frag *)arena_alloc(sizeof(Frag) * cap);
        g_frags.cap = cap;
        g_frags.used = 0;
    }
    Frag *f = &g_frags.pool[g_frags.used++];
    memset(f, 0, sizeof(*f));
    return f;
}

static char *astrndup(const char *s, int len) {
    char *d = (char *)arena_alloc((u64)len + 1);
    if (!d) return NULL;
    memcpy(d, s, (size_t)len);
    d[len] = 0;
    return d;
}

static int is_void_tag(const char *t) {
    static const char *voids[] = {"br", "hr", "img", "input", "meta", "link", "area",
                                  "base", "col", "embed", "param", "source", "track", "wbr", NULL};
    for (int i = 0; voids[i]; i++) if (strcmp(t, voids[i]) == 0) return 1;
    return 0;
}

static int is_known_tag(const char *t) {
    static const char *tags[] = {
        "html", "head", "body", "div", "span", "p", "h1", "h2", "h3", "h4", "h5", "h6",
        "a", "b", "strong", "i", "em", "u", "small", "big", "code", "pre", "ul", "ol", "li",
        "button", "input", "textarea", "select", "option", "label", "br", "hr", "img", "svg",
        "table", "tr", "td", "th", "tbody", "thead", "section", "header", "footer", "nav",
        "main", "aside", "article", "style", "script", "title", "meta", "link", "form",
        "canvas", "video", "audio", "iframe", "template", "slot", "dialog", "bdi", "mark", NULL
    };
    for (int i = 0; tags[i]; i++) if (strcmp(t, tags[i]) == 0) return 1;
    return 0;
}

static Node *node_new(int type, const char *tag) {
    Node *n = (Node *)arena_alloc(sizeof(Node));
    if (!n) return NULL;
    n->type = (u8)type;
    if (tag) {
        int tl = (int)strlen(tag);
        if (tl > 11) tl = 11;
        char tmp[12];
        memcpy(tmp, tag, (size_t)tl);
        tmp[tl] = 0;
        n->tag = astrndup(tmp, tl);
    }
    return n;
}

static void node_append(Node *parent, Node *child) {
    child->parent = parent;
    if (parent->last) {
        parent->last->next = child;
        parent->last = child;
    } else {
        parent->first = parent->last = child;
    }
}

static void node_add_attr(Node *n, const char *key, const char *val, int len) {
    Attr *na = (Attr *)arena_alloc(sizeof(Attr) * (u64)(n->nattrs + 1));
    if (!na) return;
    if (n->nattrs) memcpy(na, n->attrs, sizeof(Attr) * (size_t)n->nattrs);
    na[n->nattrs].key = astrndup(key, (int)strlen(key));
    na[n->nattrs].value = astrndup(val, len);
    n->attrs = na;
    n->nattrs++;
}

const char *node_attr(Node *n, const char *key) {
    if (!n) return NULL;
    for (int i = 0; i < n->nattrs; i++) {
        if (strcmp(n->attrs[i].key, key) == 0) return n->attrs[i].value;
    }
    return NULL;
}

int node_has_attr(Node *n, const char *key) {
    return node_attr(n, key) != NULL;
}

static int decode_entity(const char *p, char *out, int *out_len) {
    if (strncmp(p, "&amp;", 5) == 0) { out[0] = '&'; *out_len = 1; return 5; }
    if (strncmp(p, "&lt;", 4) == 0) { out[0] = '<'; *out_len = 1; return 4; }
    if (strncmp(p, "&gt;", 4) == 0) { out[0] = '>'; *out_len = 1; return 4; }
    if (strncmp(p, "&quot;", 6) == 0) { out[0] = '"'; *out_len = 1; return 6; }
    if (strncmp(p, "&apos;", 6) == 0) { out[0] = '\''; *out_len = 1; return 6; }
    if (strncmp(p, "&nbsp;", 6) == 0) { out[0] = (char)0xC2; out[1] = (char)0xA0; *out_len = 2; return 6; }
    if (p[0] == '&' && p[1] == '#') {
        int v = 0, i = 2;
        if (p[2] == 'x' || p[2] == 'X') {
            i = 3;
            while ((p[i] >= '0' && p[i] <= '9') || (p[i] >= 'a' && p[i] <= 'f') || (p[i] >= 'A' && p[i] <= 'F')) {
                char c = p[i];
                int d = (c >= '0' && c <= '9') ? c - '0' : ((c >= 'a' && c <= 'f') ? c - 'a' + 10 : c - 'A' + 10);
                v = v * 16 + d;
                i++;
                if (i > 10) break;
            }
        } else {
            while (p[i] >= '0' && p[i] <= '9') { v = v * 10 + (p[i] - '0'); i++; if (i > 10) break; }
        }
        if (p[i] == ';' && v > 0 && v < 0x110000) {
            *out_len = utf8_encode((u32)v, out);
            return i + 1;
        }
    }
    return 0;
}

static Node *parse_text(const char **pp, int raw) {
    const char *p = *pp;
    const char *start = p;
    const char *end = strchr(p, '<');
    if (!end) end = p + strlen(p);
    int len = (int)(end - start);
    char *buf = (char *)arena_alloc((u64)len * 2 + 1);
    if (!buf) { *pp = end; return NULL; }
    int o = 0;
    for (int i = 0; i < len;) {
        if (!raw && p[i] == '&') {
            char tmp[8];
            int ol = 0;
            int consumed = decode_entity(p + i, tmp, &ol);
            if (consumed > 0) {
                for (int k = 0; k < ol; k++) buf[o++] = tmp[k];
                i += consumed;
                continue;
            }
        }
        buf[o++] = p[i++];
    }
    buf[o] = 0;
    *pp = end;
    Node *n = node_new(1, NULL);
    if (!n) return NULL;
    n->text = buf;
    return n;
}

Doc *doc_create(const char *html, const char *css) {
    Doc *doc = (Doc *)arena_alloc(sizeof(Doc));
    if (!doc) return NULL;
    doc->css = (char *)arena_alloc(96 * 1024);
    if (css) strcpy(doc->css, css);
    else doc->css[0] = 0;

    Node *root = node_new(0, "document");
    doc->root = root;

    Node *stack[96];
    int sp = 0;
    stack[sp++] = root;

    const char *p = html;
    while (*p) {
        if (*p != '<') {
            Node *t = parse_text(&p, 0);
            if (t) node_append(stack[sp - 1], t);
            continue;
        }
        if (strncmp(p, "<!--", 4) == 0) {
            const char *e = strstr(p + 4, "-->");
            p = e ? e + 3 : p + strlen(p);
            continue;
        }
        if (p[1] == '!' || p[1] == '?') {
            const char *e = strchr(p, '>');
            p = e ? e + 1 : p + strlen(p);
            continue;
        }
        if (p[1] == '/') {
            p += 2;
            char name[16];
            int i = 0;
            while (*p && *p != '>' && *p != ' ' && i < 15) name[i++] = (char)to_lower((u8)*p++);
            name[i] = 0;
            while (*p && *p != '>') p++;
            if (*p) p++;
            for (int k = sp - 1; k >= 1; k--) {
                if (strcmp(stack[k]->tag, name) == 0) {
                    sp = k;
                    break;
                }
            }
            continue;
        }
        /* opening tag */
        p++;
        char name[16];
        int i = 0;
        while (*p && *p != '>' && *p != '/' && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r' && i < 15)
            name[i++] = (char)to_lower((u8)*p++);
        name[i] = 0;
        if (i == 0) { p++; continue; }

        if (strcmp(name, "style") == 0) {
            const char *e = strstr(p, "</style>");
            int clen = e ? (int)(e - p) : (int)strlen(p);
            size_t cur = strlen(doc->css);
            if (cur + (size_t)clen + 2 < 96 * 1024) {
                memcpy(doc->css + cur, p, (size_t)clen);
                doc->css[cur + clen] = '\n';
                doc->css[cur + clen + 1] = 0;
            }
            p = e ? e + 8 : p + strlen(p);
            continue;
        }
        if (strcmp(name, "script") == 0) {
            const char *e = strstr(p, "</script>");
            p = e ? e + 9 : p + strlen(p);
            continue;
        }

        Node *el = node_new(0, name);
        int self_close = 0;
        if (!el) { while (*p && *p != '>') p++; if (*p) p++; continue; }
        for (;;) {
            while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
            if (*p == '>') { p++; break; }
            if (*p == '/' && p[1] == '>') { self_close = 1; p += 2; break; }
            if (!*p) break;
            char an[40];
            int ai = 0;
            while (*p && *p != '=' && *p != '>' && *p != ' ' && *p != '/' && *p != '\t' && *p != '\n' && ai < 39)
                an[ai++] = (char)to_lower((u8)*p++);
            an[ai] = 0;
            while (*p == ' ' || *p == '\t' || *p == '\n') p++;
            if (*p == '=') {
                p++;
                while (*p == ' ' || *p == '\t' || *p == '\n') p++;
                const char *vs;
                int vl;
                if (*p == '"' || *p == '\'') {
                    char q = *p++;
                    vs = p;
                    while (*p && *p != q) p++;
                    vl = (int)(p - vs);
                    if (*p == q) p++;
                } else {
                    vs = p;
                    while (*p && *p != ' ' && *p != '>' && *p != '\t' && *p != '\n') p++;
                    vl = (int)(p - vs);
                }
                if (ai > 0) node_add_attr(el, an, vs, vl);
            } else if (ai > 0) {
                node_add_attr(el, an, "", 0);
            }
        }
        node_append(stack[sp - 1], el);
        if (!self_close && !is_void_tag(name)) {
            if (sp < 96) stack[sp++] = el;
        }
        (void)is_known_tag;
    }

    if (doc->viewport_w == 0) { doc->viewport_w = 1280; doc->viewport_h = 800; }
    return doc;
}

void doc_set_hover(Doc *doc, Node *n) {
    if (!n) { doc_clear_hover(doc); return; }
    int depth = 0;
    Node *cur = n;
    while (cur && cur != doc->root) { depth++; cur = cur->parent; }
    if (depth > 63) return;
    int path[64];
    cur = n;
    for (int i = depth - 1; i >= 0; i--) {
        Node *p = cur->parent;
        int idx = 0;
        for (Node *c = p->first; c && c != cur; c = c->next) idx++;
        path[i] = idx;
        cur = p;
    }
    for (int i = 0; i < depth; i++) doc->hover_path[i] = path[i];
    doc->hover_depth = depth;
    doc->have_hover = 1;
    /* apply to current tree, if present */
    Node *r = doc_resolve_path(doc, path, depth);
    while (r) { r->hover = 1; r = r->parent; }
}

void doc_clear_hover(Doc *doc) {
    doc->have_hover = 0;
    doc->hover_depth = 0;
}

void node_path(Node *n, int *path, int *depth) {
    int d = 0;
    Node *cur = n;
    while (cur && cur->parent) { d++; cur = cur->parent; }
    if (*depth < d) d = *depth;
    cur = n;
    for (int i = d - 1; i >= 0; i--) {
        Node *p = cur->parent;
        int idx = 0;
        for (Node *c = p->first; c && c != cur; c = c->next) idx++;
        path[i] = idx;
        cur = p;
    }
    *depth = d;
}

Node *doc_resolve_path(Doc *doc, const int *path, int depth) {
    Node *cur = doc->root;
    for (int i = 0; i < depth && cur; i++) {
        Node *c = cur->first;
        int idx = path[i];
        while (c && idx > 0) { c = c->next; idx--; }
        cur = c;
    }
    return cur;
}
