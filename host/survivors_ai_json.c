#include "survivors_ai.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { AiJDoc *d; const char *start, *p, *end; char *w; char *err; int errn; } AiJP;

static int j_fail(AiJP *p, const char *what) {
    if (p->err && p->errn > 0 && !p->err[0]) snprintf(p->err, (size_t)p->errn, "json: %s at byte %d", what, (int)(p->p - p->start));
    return -1;
}
static void j_space(AiJP *p) {
    while (p->p < p->end && (*p->p == ' ' || *p->p == '\t' || *p->p == '\n' || *p->p == '\r')) p->p++;
}
static int j_node(AiJP *p, int type) {
    AiJDoc *d = p->d;
    if (d->count == d->cap) {
        const int cap = d->cap ? d->cap * 2 : 256;
        AiJNode *n = (AiJNode *)realloc(d->n, sizeof(AiJNode) * (size_t)cap);
        if (!n) return j_fail(p, "out of memory");
        d->n = n, d->cap = cap;
    }
    AiJNode *n = &d->n[d->count];
    memset(n, 0, sizeof *n);
    n->type = type, n->first = -1, n->next = -1;
    return d->count++;
}
static int j_hex4(AiJP *p, unsigned *out) {
    if (p->end - p->p < 4) return 0;
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        const char c = p->p[i];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
        else return 0;
    }
    p->p += 4, *out = v;
    return 1;
}
static const char *j_string(AiJP *p) {
    if (p->p >= p->end || *p->p != '"') return j_fail(p, "a string expected"), NULL;
    p->p++;
    char *s = p->w;
    while (p->p < p->end && *p->p != '"') {
        char c = *p->p++;
        if (c != '\\') { *p->w++ = c; continue; }
        if (p->p >= p->end) break;
        c = *p->p++;
        if (c == 'n') *p->w++ = '\n';
        else if (c == 't') *p->w++ = '\t';
        else if (c == 'r') *p->w++ = '\r';
        else if (c == 'b') *p->w++ = '\b';
        else if (c == 'f') *p->w++ = '\f';
        else if (c == 'u') {
            unsigned u = 0, lo = 0;
            if (!j_hex4(p, &u)) return j_fail(p, "a bad \\u escape"), NULL;
            if (u >= 0xd800 && u < 0xdc00 && p->end - p->p >= 6 && p->p[0] == '\\' && p->p[1] == 'u') {
                p->p += 2;
                if (!j_hex4(p, &lo)) return j_fail(p, "a bad \\u escape"), NULL;
                u = 0x10000 + ((u - 0xd800) << 10) + (lo - 0xdc00);
            }
            if (u < 0x80) *p->w++ = (char)u;
            else if (u < 0x800) *p->w++ = (char)(0xc0 | (u >> 6)), *p->w++ = (char)(0x80 | (u & 63));
            else if (u < 0x10000) *p->w++ = (char)(0xe0 | (u >> 12)), *p->w++ = (char)(0x80 | ((u >> 6) & 63)), *p->w++ = (char)(0x80 | (u & 63));
            else *p->w++ = (char)(0xf0 | (u >> 18)), *p->w++ = (char)(0x80 | ((u >> 12) & 63)), *p->w++ = (char)(0x80 | ((u >> 6) & 63)), *p->w++ = (char)(0x80 | (u & 63));
        } else *p->w++ = c;
    }
    if (p->p >= p->end) return j_fail(p, "a string with no end"), NULL;
    p->p++;
    *p->w++ = 0;
    return s;
}
static int j_value(AiJP *p, int depth) {
    if (depth > 64) return j_fail(p, "nested too deep");
    j_space(p);
    if (p->p >= p->end) return j_fail(p, "a value expected");
    const char c = *p->p;
    if (c == '{' || c == '[') {
        const int obj = c == '{', me = j_node(p, obj ? AI_J_OBJ : AI_J_ARR);
        if (me < 0) return -1;
        p->p++;
        int last = -1;
        j_space(p);
        if (p->p < p->end && *p->p == (obj ? '}' : ']')) return p->p++, me;
        for (;;) {
            const char *key = NULL;
            j_space(p);
            if (obj) {
                key = j_string(p);
                if (!key) return -1;
                j_space(p);
                if (p->p >= p->end || *p->p != ':') return j_fail(p, "':' expected");
                p->p++;
            }
            const int v = j_value(p, depth + 1);
            if (v < 0) return -1;
            p->d->n[v].key = key;
            if (last < 0) p->d->n[me].first = v;
            else p->d->n[last].next = v;
            last = v;
            j_space(p);
            if (p->p >= p->end) return j_fail(p, "a list with no end");
            if (*p->p == ',') { p->p++; continue; }
            if (*p->p == (obj ? '}' : ']')) return p->p++, me;
            return j_fail(p, "',' expected");
        }
    }
    if (c == '"') {
        const int me = j_node(p, AI_J_STR);
        if (me < 0) return -1;
        const char *s = j_string(p);
        if (!s) return -1;
        p->d->n[me].s = s;
        return me;
    }
    if (p->end - p->p >= 4 && !memcmp(p->p, "true", 4)) {
        const int me = j_node(p, AI_J_BOOL);
        if (me >= 0) p->d->n[me].num = 1, p->p += 4;
        return me;
    }
    if (p->end - p->p >= 5 && !memcmp(p->p, "false", 5)) {
        const int me = j_node(p, AI_J_BOOL);
        if (me >= 0) p->p += 5;
        return me;
    }
    if (p->end - p->p >= 4 && !memcmp(p->p, "null", 4)) {
        const int me = j_node(p, AI_J_NULL);
        if (me >= 0) p->p += 4;
        return me;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        char tmp[64];
        size_t n = 0;
        while (p->p + n < p->end && n < sizeof tmp - 1 && p->p[n] && strchr("+-0123456789.eE", p->p[n])) tmp[n] = p->p[n], n++;
        tmp[n] = 0;
        char *stop = NULL;
        const double v = strtod(tmp, &stop);
        if (stop == tmp) return j_fail(p, "a bad number");
        const int me = j_node(p, AI_J_NUM);
        if (me < 0) return -1;
        p->d->n[me].num = v;
        p->p += stop - tmp;
        return me;
    }
    return j_fail(p, "a value expected");
}

int ai_j_parse(AiJDoc *d, const char *text, size_t len, char *err, int errn) {
    memset(d, 0, sizeof *d);
    if (err && errn > 0) err[0] = 0;
    d->text = (char *)malloc(len + 1);
    if (!d->text) {
        if (err && errn > 0) snprintf(err, (size_t)errn, "json: out of memory");
        return 0;
    }
    AiJP p = {d, text, text, text + len, d->text, err, errn};
    const int root = j_value(&p, 0);
    j_space(&p);
    if (root == 0 && p.p == p.end) return 1;
    if (root == 0) j_fail(&p, "text after the value");
    ai_j_free(d);
    return 0;
}
void ai_j_free(AiJDoc *d) {
    free(d->n), free(d->text);
    memset(d, 0, sizeof *d);
}
int ai_j_get(const AiJDoc *d, int obj, const char *key) {
    if (obj < 0 || obj >= d->count || d->n[obj].type != AI_J_OBJ) return -1;
    for (int i = d->n[obj].first; i >= 0; i = d->n[i].next)
        if (d->n[i].key && !strcmp(d->n[i].key, key)) return i;
    return -1;
}
int ai_j_len(const AiJDoc *d, int arr) {
    if (arr < 0 || arr >= d->count || (d->n[arr].type != AI_J_ARR && d->n[arr].type != AI_J_OBJ)) return 0;
    int n = 0;
    for (int i = d->n[arr].first; i >= 0; i = d->n[i].next) n++;
    return n;
}
int ai_j_at(const AiJDoc *d, int arr, int i) {
    if (arr < 0 || arr >= d->count || i < 0 || (d->n[arr].type != AI_J_ARR && d->n[arr].type != AI_J_OBJ)) return -1;
    int k = d->n[arr].first;
    while (k >= 0 && i-- > 0) k = d->n[k].next;
    return k;
}
double ai_j_num(const AiJDoc *d, int node, double otherwise) {
    if (node < 0 || node >= d->count || (d->n[node].type != AI_J_NUM && d->n[node].type != AI_J_BOOL)) return otherwise;
    return d->n[node].num;
}
const char *ai_j_str(const AiJDoc *d, int node, const char *otherwise) {
    if (node < 0 || node >= d->count || d->n[node].type != AI_J_STR) return otherwise;
    return d->n[node].s;
}

static int buf_room(AiBuf *b, size_t more) {
    if (b->failed) return 0;
    if (b->n + more + 1 <= b->cap) return 1;
    size_t cap = b->cap ? b->cap * 2 : 1024;
    while (cap < b->n + more + 1) cap *= 2;
    char *p = (char *)realloc(b->p, cap);
    if (!p) return b->failed = 1, 0;
    b->p = p, b->cap = cap;
    return 1;
}
void ai_buf_printf(AiBuf *b, const char *fmt, ...) {
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    const int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n >= 0 && buf_room(b, (size_t)n)) vsnprintf(b->p + b->n, (size_t)n + 1, fmt, ap2), b->n += (size_t)n;
    va_end(ap2);
}
void ai_buf_str(AiBuf *b, const char *s) {
    if (!s) s = "";
    if (!buf_room(b, strlen(s) * 6 + 2)) return;
    char *w = b->p + b->n;
    *w++ = '"';
    for (; *s; s++) {
        const unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') *w++ = '\\', *w++ = (char)c;
        else if (c == '\n') *w++ = '\\', *w++ = 'n';
        else if (c == '\t') *w++ = '\\', *w++ = 't';
        else if (c == '\r') *w++ = '\\', *w++ = 'r';
        else if (c < 0x20) w += sprintf(w, "\\u%04x", c);
        else *w++ = (char)c;
    }
    *w++ = '"', *w = 0;
    b->n = (size_t)(w - b->p);
}
void ai_buf_free(AiBuf *b) {
    free(b->p);
    memset(b, 0, sizeof *b);
}
