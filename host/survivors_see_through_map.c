// ((Survivors) see-through) where Link can stand, from the game's own collision files (Phive/StaticCompoundBody/<map>/*.bphsc.zs)
#include "survivors_see_through_map.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "../third_party/zstd/lib/zstd.h"

#define SVM_FILE_MAX ((size_t)1 << 29)
#define SVM_HITS 12
#define SVM_BODY 1.6f   // metres of room a floor needs over it
#define SVM_DEPTH 8
#define SVM_BOUNDS 2048

enum { SK_NONE, SK_COMPOUND, SK_MESH, SK_CONVEX, SK_OTHER };

static ZSTD_DDict *svm_dd;
static unsigned svm_dd_id;

static uint32_t rd32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}
static int32_t rdi32(const uint8_t *p) { return (int32_t)rd32(p); }
static int64_t rdi64(const uint8_t *p) {
    int64_t v;
    memcpy(&v, p, 8);
    return v;
}
static float rdf(const uint8_t *p) {
    float v;
    memcpy(&v, p, 4);
    return v;
}
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

static uint8_t *read_file(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    *n = 0;
    if (!f) return NULL;
    uint8_t *d = NULL;
    const long len = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    if (len > 0 && (size_t)len <= SVM_FILE_MAX && !fseek(f, 0, SEEK_SET) && (d = (uint8_t *)malloc((size_t)len)) &&
        fread(d, 1, (size_t)len, f) != (size_t)len)
        free(d), d = NULL;
    fclose(f);
    if (d) *n = (size_t)len;
    return d;
}

static uint8_t *unz(const uint8_t *src, size_t n, size_t *out_n) {
    *out_n = 0;
    if (n >= 5 && !memcmp(src, "Phive", 5)) {
        uint8_t *c = (uint8_t *)malloc(n);
        if (c) memcpy(c, src, n), *out_n = n;
        return c;
    }
    const unsigned id = ZSTD_getDictID_fromFrame(src, n);
    if (id && (!svm_dd || id != svm_dd_id)) return NULL;
    ZSTD_DCtx *dc = ZSTD_createDCtx();
    if (!dc) return NULL;
    if (id) ZSTD_DCtx_refDDict(dc, svm_dd);
    const unsigned long long known = ZSTD_getFrameContentSize(src, n);
    size_t cap = known != ZSTD_CONTENTSIZE_UNKNOWN && known != ZSTD_CONTENTSIZE_ERROR && known <= SVM_FILE_MAX ? (size_t)known : n * 4;
    uint8_t *out = (uint8_t *)malloc(cap ? cap : 1);
    ZSTD_inBuffer in = {src, n, 0};
    ZSTD_outBuffer o = {out, cap, 0};
    size_t r = 1;
    while (out && r) {
        r = ZSTD_decompressStream(dc, &o, &in);
        if (ZSTD_isError(r)) break;
        if (r && o.pos == o.size) {
            if (cap >= SVM_FILE_MAX) break;
            cap = cap * 2 > SVM_FILE_MAX ? SVM_FILE_MAX : cap * 2;
            uint8_t *grown = (uint8_t *)realloc(out, cap);
            if (!grown) break;
            out = grown, o.dst = out, o.size = cap;
        } else if (r && in.pos == in.size) break;
    }
    ZSTD_freeDCtx(dc);
    if (!out || r) return free(out), NULL;
    *out_n = o.pos;
    return out;
}

static int sarc_find(const uint8_t *d, size_t n, const char *name, size_t *start, size_t *end) {
    if (n < 0x14 || memcmp(d, "SARC", 4) || d[6] != 0xff || d[7] != 0xfe) return 0;
    const size_t header = d[4] | (size_t)d[5] << 8, base = rd32(d + 12);
    if (header > n || n - header < 12 || memcmp(d + header, "SFAT", 4)) return 0;
    const size_t count = d[header + 6] | (size_t)d[header + 7] << 8, nodes = header + 12, names = nodes + 16 * count + 8;   // 8: SFNT's head
    if (names > n) return 0;
    const size_t want = strlen(name);
    for (size_t i = 0; i < count; i++) {
        const uint32_t attr = rd32(d + nodes + 16 * i + 4);
        if (!(attr & 0x01000000)) continue;
        const size_t at = names + 4 * (size_t)(attr & 0xffff);
        if (at > n || n - at <= want || memcmp(d + at, name, want) || d[at + want]) continue;
        const size_t s = base + rd32(d + nodes + 16 * i + 8), e = base + rd32(d + nodes + 16 * i + 12);
        if (s > e || e > n) return 0;
        *start = s, *end = e;
        return 1;
    }
    return 0;
}

int survivors_places_dict(const char *zsdic_pack, char *msg, int msgn) {
    if (svm_dd) return 1;
    size_t n = 0, sn = 0, s = 0, e = 0;
    uint8_t *file = read_file(zsdic_pack, &n), *sarc = file ? unz(file, n, &sn) : NULL;
    free(file);
    if (sarc && sarc_find(sarc, sn, "zs.zsdic", &s, &e) && (svm_dd = ZSTD_createDDict(sarc + s, e - s))) svm_dd_id = ZSTD_getDictID_fromDDict(svm_dd);
    free(sarc);
    if (!svm_dd) snprintf(msg, (size_t)msgn, "the dictionary zs.zsdic was not read from %s", zsdic_pack);
    return svm_dd != NULL;
}

typedef struct { const uint8_t *d; size_t n; int ns; } Phive;

static int phive_open(const uint8_t *d, size_t n, Phive *p) {
    if (n < 0x10 || memcmp(d, "Phive", 5)) return 0;
    p->d = d, p->n = n, p->ns = d[0xb];
    return 0xc + 8 * (size_t)p->ns <= n;
}

static int phive_sec(const Phive *p, int k, const uint8_t **b, size_t *len) {
    if (k < 0 || k >= p->ns) return 0;
    const size_t off = rd32(p->d + 0xc + 4 * (size_t)k), sz = rd32(p->d + 0xc + 4 * (size_t)(p->ns + k));
    if (!sz || off > p->n || sz > p->n - off) return 0;
    *b = p->d + off, *len = sz;
    return 1;
}

typedef struct { size_t a, e; } Span;
typedef struct { Span data, tst, tna, item; } TagSpans;
typedef struct { size_t at; uint8_t kind; } TagItem;
typedef struct { const uint8_t *b; size_t n; TagItem *it; int nit; size_t root; int unknown; } TagFile;

static void tag_spans(const uint8_t *b, size_t at, size_t end, TagSpans *s, int depth) {
    while (at + 8 <= end) {
        const uint32_t w = be32(b + at);
        const size_t sz = w & 0x3fffffff;
        if (sz < 8 || sz > end - at) return;
        const uint8_t *t = b + at + 4;
        const Span sp = {at + 8, at + sz};
        if (!memcmp(t, "DATA", 4)) s->data = sp;
        else if (!memcmp(t, "TST1", 4)) s->tst = sp;
        else if (!memcmp(t, "TNA1", 4)) s->tna = sp;
        else if (!memcmp(t, "ITEM", 4)) s->item = sp;
        if (!(w >> 30) && depth < 3 && (!memcmp(t, "TAG0", 4) || !memcmp(t, "TYPE", 4) || !memcmp(t, "INDX", 4))) tag_spans(b, at + 8, at + sz, s, depth + 1);
        at += sz;
    }
}

static uint64_t var(const uint8_t *b, size_t end, size_t *p) {
    if (*p >= end) return *p = end + 1, 0;
    const uint8_t b0 = b[(*p)++];
    const int more = b0 < 0x80 ? 0 : b0 < 0xc0 ? 1 : b0 < 0xe0 ? 2 : b0 < 0xe8 ? 3 : b0 < 0xf0 ? 5 : 7;
    uint64_t v = more == 0 ? b0 : more == 1 ? b0 & 0x3f : more == 2 ? b0 & 0x1f : b0 & 0x07;
    if (*p + (size_t)more > end) return *p = end + 1, 0;
    for (int i = 0; i < more; i++) v = v << 8 | b[(*p)++];
    return v;
}

static uint8_t kind_named(const uint8_t *s, size_t len) {
    static const struct { const char *name; uint8_t kind; } known[] = {
        {"hknpCompoundShape", SK_COMPOUND}, {"hknpMeshShape", SK_MESH},         {"hknpBoxShape", SK_CONVEX},
        {"hknpConvexShape", SK_CONVEX},     {"hknpCapsuleShape", SK_CONVEX},    {"hknpCylinderShape", SK_CONVEX},
        {"hknpSphereShape", SK_CONVEX},
    };
    for (size_t i = 0; i < sizeof known / sizeof *known; i++)
        if (strlen(known[i].name) == len && !memcmp(known[i].name, s, len)) return known[i].kind;
    return len > 9 && !memcmp(s, "hknp", 4) && !memcmp(s + len - 5, "Shape", 5) ? SK_OTHER : SK_NONE;
}

static int item_cmp(const void *a, const void *b) {
    const size_t x = ((const TagItem *)a)->at, y = ((const TagItem *)b)->at;
    return x < y ? -1 : x > y;
}

static int tag_open(const uint8_t *b, size_t n, TagFile *t) {
    memset(t, 0, sizeof *t);
    TagSpans s = {{0, 0}, {0, 0}, {0, 0}, {0, 0}};
    tag_spans(b, 0, n, &s, 0);
    if (!s.data.e || !s.tst.e || !s.tna.e || !s.item.e) return 0;
    size_t nstr = 0;
    for (size_t i = s.tst.a; i < s.tst.e; i++) nstr += !b[i];
    size_t *str = (size_t *)malloc(sizeof(size_t) * (nstr + 1));
    if (!str) return 0;
    nstr = 0;
    for (size_t i = s.tst.a, start = s.tst.a; i < s.tst.e; i++)
        if (!b[i]) str[nstr++] = start, start = i + 1;
    size_t p = s.tna.a;
    const uint64_t ntypes = var(b, s.tna.e, &p);
    uint8_t *kinds = ntypes && ntypes < 1u << 20 ? (uint8_t *)calloc((size_t)ntypes, 1) : NULL;
    for (uint64_t ty = 1; kinds && ty < ntypes && p <= s.tna.e; ty++) {
        const uint64_t name = var(b, s.tna.e, &p), targs = var(b, s.tna.e, &p);
        for (uint64_t k = 0; k < targs && p <= s.tna.e; k++) var(b, s.tna.e, &p), var(b, s.tna.e, &p);
        if (name < nstr) {
            const size_t a = str[name];
            kinds[ty] = kind_named(b + a, strlen((const char *)b + a));
        }
    }
    const size_t nitem = (s.item.e - s.item.a) / 12;
    t->it = kinds && p <= s.tna.e ? (TagItem *)malloc(sizeof(TagItem) * (nitem + 1)) : NULL;
    for (size_t i = 1; t->it && i < nitem; i++) {
        const uint8_t *e = b + s.item.a + 12 * i;
        const uint32_t ty = rd32(e) & 0xffffff, off = rd32(e + 4);
        if (ty >= ntypes || off >= s.data.e - s.data.a) continue;
        const size_t at = s.data.a + off;
        if (i == 1) t->root = at;
        if (kinds[ty]) t->it[t->nit].at = at, t->it[t->nit++].kind = kinds[ty];
    }
    free(str), free(kinds);
    if (!t->it || !t->root) return free(t->it), t->it = NULL, 0;
    qsort(t->it, (size_t)t->nit, sizeof *t->it, item_cmp);
    t->b = b, t->n = n;
    return 1;
}

static uint8_t tag_kind(const TagFile *t, size_t at) {
    int lo = 0, hi = t->nit - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (t->it[mid].at == at) return t->it[mid].kind;
        if (t->it[mid].at < at) lo = mid + 1;
        else hi = mid - 1;
    }
    return SK_NONE;
}

typedef void (*FaceFn)(void *u, const double *a, const double *b, const double *c);
typedef struct {
    FaceFn face;
    void *u;
    const uint8_t *rows;
    size_t nrows;
    long long faces, unknown, sensors;
} Walk;

static int view(const TagFile *t, size_t at, size_t elem, size_t *base, size_t *count) {
    if (at + 8 > t->n) return 0;
    const int64_t a = (int64_t)at + rdi32(t->b + at), c = rdi32(t->b + at + 4);
    if (a < 0 || c < 0 || (uint64_t)a > t->n || (uint64_t)c * elem > t->n - (uint64_t)a) return 0;
    *base = (size_t)a, *count = (size_t)c;
    return 1;
}

static void put(const double M[9], const double tr[3], const double v[3], double out[3]) {
    for (int a = 0; a < 3; a++) out[a] = M[3 * a] * v[0] + M[3 * a + 1] * v[1] + M[3 * a + 2] * v[2] + tr[a];
}

static int mirrored(const double M[9]) { return M[0] * (M[4] * M[8] - M[5] * M[7]) - M[1] * (M[3] * M[8] - M[5] * M[6]) + M[2] * (M[3] * M[7] - M[4] * M[6]) < 0; }

static void emit(Walk *w, int flip, const double *a, const double *b, const double *c) {
    if (flip) w->face(w->u, a, c, b);
    else w->face(w->u, a, b, c);
    w->faces++;
}

static void walk_mesh(Walk *w, const TagFile *t, size_t at, const double M[9], const double tr[3]) {
    size_t sa, sn;
    if (at + 144 > t->n || !view(t, at + 136, 64, &sa, &sn)) return;
    const double inv[3] = {rdf(t->b + at + 80), rdf(t->b + at + 84), rdf(t->b + at + 88)};
    static double W[256][3];
    const int flip = mirrored(M);
    for (size_t s = 0; s < sn; s++) {
        const size_t g = sa + 64 * s;
        size_t pa, pn, va, vb;
        if (!view(t, g + 8, 4, &pa, &pn) || !view(t, g + 16, 1, &va, &vb)) continue;
        const int32_t off[3] = {rdi32(t->b + g + 32), rdi32(t->b + g + 36), rdi32(t->b + g + 40)};
        if (off[0] == 0x7fffffff || off[1] == 0x7fffffff || off[2] == 0x7fffffff) continue;
        const size_t nv = vb / 6 > 256 ? 256 : vb / 6;
        for (size_t v = 0; v < nv; v++) {
            const uint8_t *q = t->b + va + 6 * v;
            const double p[3] = {((double)off[0] + (q[0] | q[1] << 8)) * inv[0], ((double)off[1] + (q[2] | q[3] << 8)) * inv[1],
                                 ((double)off[2] + (q[4] | q[5] << 8)) * inv[2]};
            put(M, tr, p, W[v]);
        }
        for (size_t f = 0; f < pn; f++) {
            const uint8_t *q = t->b + pa + 4 * f;
            if (q[0] >= nv || q[1] >= nv || q[2] >= nv || q[3] >= nv || (q[0] == q[1] && q[1] == q[2])) continue;
            emit(w, flip, W[q[0]], W[q[1]], W[q[2]]);
            if (q[3] != q[2]) emit(w, flip, W[q[0]], W[q[2]], W[q[3]]);
        }
    }
}

static void walk_convex(Walk *w, const TagFile *t, size_t at, const double M[9], const double tr[3]) {
    size_t va, vn, fa, fn, ia, in;
    if (at + 108 > t->n || !view(t, at + 56, 12, &va, &vn) || !view(t, at + 72, 4, &fa, &fn) || !view(t, at + 80, 1, &ia, &in) || !vn) return;
    if (vn > 256) vn = 256;
    const double rad = rdf(t->b + at + 104);
    double L[256][3], mid[3] = {0, 0, 0}, lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    static double W[256][3];
    const int flip = mirrored(M);
    for (size_t v = 0; v < vn; v++)
        for (int a = 0; a < 3; a++) {
            L[v][a] = rdf(t->b + va + 12 * v + 4 * (size_t)a), mid[a] += L[v][a] / (double)vn;
            lo[a] = fmin(lo[a], L[v][a]), hi[a] = fmax(hi[a], L[v][a]);
        }
    for (size_t v = 0; v < vn; v++)
        for (int a = 0; a < 3; a++) {
            const double d = L[v][a] - mid[a];
            if (rad > 0 && fabs(d) > 1e-5) L[v][a] += d > 0 ? rad : -rad;
        }
    if (!fn) {
        static const uint8_t quads[6][4] = {{2, 6, 7, 3}, {0, 1, 5, 4}, {1, 3, 7, 5}, {0, 4, 6, 2}, {4, 5, 7, 6}, {0, 2, 3, 1}};
        for (int c = 0; c < 8; c++) {
            const double p[3] = {c & 1 ? hi[0] + rad : lo[0] - rad, c & 2 ? hi[1] + rad : lo[1] - rad, c & 4 ? hi[2] + rad : lo[2] - rad};
            put(M, tr, p, W[c]);
        }
        for (int f = 0; f < 6; f++) {
            emit(w, flip, W[quads[f][0]], W[quads[f][1]], W[quads[f][2]]);
            emit(w, flip, W[quads[f][0]], W[quads[f][2]], W[quads[f][3]]);
        }
        return;
    }
    for (size_t v = 0; v < vn; v++) put(M, tr, L[v], W[v]);
    for (size_t f = 0; f < fn; f++) {
        const size_t first = t->b[fa + 4 * f] | (size_t)t->b[fa + 4 * f + 1] << 8, cnt = t->b[fa + 4 * f + 2];
        if (first + cnt > in) continue;
        const uint8_t *ring = t->b + ia + first;
        for (size_t j = 1; j + 1 < cnt; j++)
            if (ring[0] < vn && ring[j] < vn && ring[j + 1] < vn) emit(w, flip, W[ring[0]], W[ring[j]], W[ring[j + 1]]);
    }
}

static void walk_shape(Walk *w, const TagFile *t, size_t at, const double M[9], const double tr[3], int depth) {
    const uint8_t kind = tag_kind(t, at);
    if (kind == SK_MESH) return walk_mesh(w, t, at, M, tr);
    if (kind == SK_CONVEX) return walk_convex(w, t, at, M, tr);
    if (kind != SK_COMPOUND || depth >= SVM_DEPTH || at + 68 > t->n) {
        w->unknown++;
        return;
    }
    const int64_t base = (int64_t)at + 56 + rdi64(t->b + at + 56), count = rdi32(t->b + at + 64);
    if (base < 0 || count < 0 || (uint64_t)base > t->n || (uint64_t)count * 64 > t->n - (uint64_t)base) return;
    for (int64_t i = 0; i < count; i++) {
        const uint8_t *e = t->b + base + 64 * i;
        const int64_t rel = rdi64(e + 48);
        if (!rel) continue;
        if (!depth) {
            const size_t tag = (size_t)(e[44] | e[45] << 8);
            if (20 * tag + 20 <= w->nrows && w->rows[20 * tag + 4]) {
                w->sensors++;
                continue;
            }
        }
        const double x = rdf(e), y = rdf(e + 4), z = rdf(e + 8), q = rdf(e + 12);
        const double s[3] = {rdf(e + 32), rdf(e + 36), rdf(e + 40)}, p[3] = {rdf(e + 16), rdf(e + 20), rdf(e + 24)};
        const double R[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * q), 2 * (x * z + y * q),
                             2 * (x * y + z * q), 1 - 2 * (x * x + z * z), 2 * (y * z - x * q),
                             2 * (x * z - y * q), 2 * (y * z + x * q), 1 - 2 * (x * x + y * y)};
        double N[9], nt[3];
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) N[3 * r + c] = (M[3 * r] * R[c] + M[3 * r + 1] * R[3 + c] + M[3 * r + 2] * R[6 + c]) * s[c];
        put(M, tr, p, nt);
        const int64_t to = (int64_t)(e - t->b) + 48 + rel;
        if (to >= 0 && (uint64_t)to < t->n) walk_shape(w, t, (size_t)to, N, nt, depth + 1);
    }
}

static int walk_file(const uint8_t *d, size_t n, Walk *w) {
    Phive p;
    if (!phive_open(d, n, &p)) return 0;
    const uint8_t *rows = NULL, *rec = NULL, *b;
    size_t nrows = 0, nrec = 0, len;
    phive_sec(&p, 4, &rows, &nrows);
    w->rows = rows, w->nrows = nrows;
    uint8_t sensor[256] = {0};
    for (size_t r = 0; r + 20 <= nrows; r += 20) if (rows[r + 4]) sensor[rows[r + 5]] = 1;
    static const double I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    static const double zero[3] = {0, 0, 0};
    int tags = 0, subs = 0;
    for (int k = 0; k < p.ns; k++) {
        if (!phive_sec(&p, k, &b, &len) || len < 16) continue;
        TagFile t;
        if (!memcmp(b + 4, "TAG0", 4)) {
            if (!tag_open(b, len, &t)) continue;
            if (tag_kind(&t, t.root) == SK_COMPOUND) walk_shape(w, &t, t.root, I, zero, 0), tags++;
            free(t.it);
            continue;
        }
        if (memcmp(b, "Phive", 5)) continue;
        const int j = subs++;
        if (!j && !phive_sec(&p, k - 1, &rec, &nrec)) rec = NULL;
        Phive q;
        const uint8_t *tb;
        size_t tl;
        if (!rec || 44 * (size_t)j + 44 > nrec || sensor[rec[44 * j + 36]] || !phive_open(b, len, &q) || !phive_sec(&q, 0, &tb, &tl) || tl < 8 ||
            memcmp(tb + 4, "TAG0", 4) || !tag_open(tb, tl, &t))
            continue;
        const uint8_t *r = rec + 44 * j;
        const double S[9] = {rdf(r), 0, 0, 0, rdf(r + 4), 0, 0, 0, rdf(r + 8)}, at[3] = {rdf(r + 24), rdf(r + 28), rdf(r + 32)};
        walk_shape(w, &t, t.root, S, at, 1);
        free(t.it);
    }
    return tags + subs;
}

static int walk_path(const char *path, Walk *w) {
    size_t n = 0, dn = 0;
    uint8_t *file = read_file(path, &n), *d = file ? unz(file, n, &dn) : NULL;
    free(file);
    const int ok = d && walk_file(d, dn, w);
    free(d);
    return ok;
}

typedef struct { float lo[3], hi[3]; } Box;

static void box_face(void *u, const double *a, const double *b, const double *c) {
    Box *x = (Box *)u;
    for (int k = 0; k < 3; k++)
        x->lo[k] = fminf(x->lo[k], (float)fmin(a[k], fmin(b[k], c[k]))), x->hi[k] = fmaxf(x->hi[k], (float)fmax(a[k], fmax(b[k], c[k])));
}

int survivors_places_bounds(const char *path, float lo[3], float hi[3]) {
    static struct { char path[600]; long long size, time; Box box; int ok; } cache[SVM_BOUNDS];
    static int ncache, next;
    struct stat st;
    if (stat(path, &st)) return 0;
    for (int i = 0; i < ncache; i++)
        if (cache[i].size == (long long)st.st_size && cache[i].time == (long long)st.st_mtime && !strcmp(cache[i].path, path)) {
            memcpy(lo, cache[i].box.lo, sizeof(float[3])), memcpy(hi, cache[i].box.hi, sizeof(float[3]));
            return cache[i].ok;
        }
    Box x = {{1e30f, 1e30f, 1e30f}, {-1e30f, -1e30f, -1e30f}};
    Walk w = {box_face, &x, NULL, 0, 0, 0, 0};
    const int ok = walk_path(path, &w) && w.faces > 0;
    const int slot = ncache < SVM_BOUNDS ? ncache++ : (next = (next + 1) % SVM_BOUNDS);
    snprintf(cache[slot].path, sizeof cache[slot].path, "%s", path);
    cache[slot].size = (long long)st.st_size, cache[slot].time = (long long)st.st_mtime, cache[slot].box = x, cache[slot].ok = ok;
    memcpy(lo, x.lo, sizeof(float[3])), memcpy(hi, x.hi, sizeof(float[3]));
    return ok;
}

typedef struct { float y; uint8_t kind; } Hit;   // kind 1 a floor (up, under 45 degrees), 2 other up, 3 down
typedef struct { int n; double x0, z0, step, xhi, zhi; Hit *hit; uint8_t *count; long long faces; } Grid;

static void grid_add(Grid *g, size_t i, float y, uint8_t kind) {
    Hit *h = g->hit + i * SVM_HITS;
    const int c = g->count[i];
    for (int k = 0; k < c; k++)
        if (fabsf(h[k].y - y) < 0.02f && (h[k].kind == 3) == (kind == 3)) {
            if (kind == 1) h[k].kind = 1;
            return;
        }
    if (c < SVM_HITS) {
        h[c].y = y, h[c].kind = kind, g->count[i] = (uint8_t)(c + 1);
        return;
    }
    int lo = 0;
    for (int k = 1; k < c; k++) if (h[k].y < h[lo].y) lo = k;
    if (y > h[lo].y) h[lo].y = y, h[lo].kind = kind;
}

static void grid_face(void *u, const double *a, const double *b, const double *c) {
    Grid *g = (Grid *)u;
    const double xlo = fmin(a[0], fmin(b[0], c[0])), xhi = fmax(a[0], fmax(b[0], c[0]));
    const double zlo = fmin(a[2], fmin(b[2], c[2])), zhi = fmax(a[2], fmax(b[2], c[2]));
    if (xhi < g->x0 || zhi < g->z0 || xlo > g->xhi || zlo > g->zhi) return;
    const double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    const double ny = e1[2] * e2[0] - e1[0] * e2[2];
    const double nx = e1[1] * e2[2] - e1[2] * e2[1], nz = e1[0] * e2[1] - e1[1] * e2[0];
    const double len = sqrt(nx * nx + ny * ny + nz * nz);
    if (len < 1e-12 || fabs(ny) < 1e-3 * len) return;
    const uint8_t kind = ny < 0 ? 3 : ny >= 0.7071 * len ? 1 : 2;
    const double d = e1[0] * e2[2] - e2[0] * e1[2];
    int j0 = (int)ceil((xlo - g->x0) / g->step), j1 = (int)floor((xhi - g->x0) / g->step);
    int i0 = (int)ceil((zlo - g->z0) / g->step), i1 = (int)floor((zhi - g->z0) / g->step);
    if (j0 < 0) j0 = 0;
    if (i0 < 0) i0 = 0;
    if (j1 > g->n - 1) j1 = g->n - 1;
    if (i1 > g->n - 1) i1 = g->n - 1;
    g->faces += i0 <= i1 && j0 <= j1;
    for (int i = i0; i <= i1; i++)
        for (int j = j0; j <= j1; j++) {
            const double x = g->x0 + j * g->step - a[0], z = g->z0 + i * g->step - a[2];
            const double w1 = (x * e2[2] - e2[0] * z) / d, w2 = (e1[0] * z - x * e1[2]) / d;
            if (w1 < -1e-6 || w2 < -1e-6 || w1 + w2 > 1 + 1e-6) continue;
            grid_add(g, (size_t)i * g->n + j, (float)(a[1] + w1 * e1[1] + w2 * e2[1]), kind);
        }
}

void survivors_places_free(SvmPlaces *p) {
    free(p->floor), free(p->top), free(p->under);
    memset(p, 0, sizeof *p);
}

int survivors_places_build(const char *const *paths, int np, double x0, double z0, int n, double step, SvmPlaces *out, char *msg, int msgn) {
    memset(out, 0, sizeof *out);
    const size_t cells = (size_t)n * n;
    Grid g = {n, x0, z0, step, x0 + (n - 1) * step, z0 + (n - 1) * step, NULL, NULL, 0};
    g.hit = (Hit *)malloc(sizeof(Hit) * SVM_HITS * cells), g.count = (uint8_t *)calloc(cells, 1);
    out->floor = (float *)malloc(sizeof(float) * SVM_FLOORS * cells), out->top = (float *)malloc(sizeof(float) * cells);
    out->under = (float *)malloc(sizeof(float) * cells);
    if (!g.hit || !g.count || !out->floor || !out->top || !out->under) {
        free(g.hit), free(g.count), survivors_places_free(out);
        return snprintf(msg, (size_t)msgn, "places: out of memory"), 0;
    }
    int used = 0, unread = 0;
    long long unknown = 0, sensors = 0;
    for (int f = 0; f < np; f++) {
        float lo[3], hi[3];
        if (!survivors_places_bounds(paths[f], lo, hi)) {
            unread++;
            continue;
        }
        if (hi[0] < g.x0 || hi[2] < g.z0 || lo[0] > g.xhi || lo[2] > g.zhi) continue;
        Walk w = {grid_face, &g, NULL, 0, 0, 0, 0};
        if (walk_path(paths[f], &w)) used++, unknown += w.unknown, sensors += w.sensors;
    }
    int floors = 0;
    for (size_t s = 0; s < cells; s++) {
        Hit *hs = g.hit + s * SVM_HITS;
        const int c = g.count[s];
        for (int x = 1; x < c; x++)
            for (int y = x; y > 0 && hs[y].y < hs[y - 1].y; y--) {
                const Hit t = hs[y];
                hs[y] = hs[y - 1], hs[y - 1] = t;
            }
        int m = 0;
        for (int x = 0; x < c; x++) {
            if (m && fabsf(hs[x].y - hs[m - 1].y) < 0.05f && (hs[x].kind == 3) == (hs[m - 1].kind == 3)) {
                if (hs[x].kind == 1) hs[m - 1].kind = 1;
                continue;
            }
            hs[m++] = hs[x];
        }
        float *fl = out->floor + s * SVM_FLOORS;
        for (int k = 0; k < SVM_FLOORS; k++) fl[k] = NAN;
        out->top[s] = m ? hs[m - 1].y : NAN, out->under[s] = NAN;
        for (int x = m - 1; x >= 0; x--)
            if (hs[x].kind == 3) {
                out->under[s] = hs[x].y;
                break;
            }
        int k = 0;
        for (int x = m - 1; x >= 0 && k < SVM_FLOORS; x--)
            if (hs[x].kind == 1 && (x == m - 1 || (hs[x + 1].kind == 3 && hs[x + 1].y - hs[x].y >= SVM_BODY))) fl[k++] = hs[x].y;
        floors += k > 0;
    }
    free(g.hit), free(g.count);
    if (!used) survivors_places_free(out);
    else out->n = n, out->x0 = x0, out->z0 = z0, out->step = step;
    snprintf(msg, (size_t)msgn, "places: %d of %d collision files over %d x %d samples every %.2f m from %.1f %.1f, %d with a floor; %lld faces, %lld "
             "trigger shapes left out, %lld shapes of unknown kind, %d files not read", used, np, n, n, step, x0, z0, floors, g.faces, sensors, unknown, unread);
    return used > 0;
}

int survivors_places_walk(const SvmPlaces *p, const float link[3], float climb, uint8_t *walk, float *floor_h, int *queue) {
    const int n = p->n;
    memset(walk, 0, (size_t)n * n);
    const int cj = (int)lround((link[0] - p->x0) / p->step), ci = (int)lround((link[2] - p->z0) / p->step);
    int start = -1;
    float start_h = 0, best = 1e30f;
    for (int di = -6; di <= 6; di++)
        for (int dj = -6; dj <= 6; dj++) {
            const int i = ci + di, j = cj + dj;
            if (i < 0 || j < 0 || i >= n || j >= n) continue;
            const float *fl = p->floor + ((size_t)i * n + j) * SVM_FLOORS;
            for (int k = 0; k < SVM_FLOORS && isfinite(fl[k]); k++) {
                const float score = (float)(di * di + dj * dj) + fabsf(fl[k] - link[1]) * 0.01f;
                if (fabsf(fl[k] - link[1]) < 2.5f && score < best) best = score, start = i * n + j, start_h = fl[k];
            }
        }
    if (start < 0) return -1;
    int head = 0, tail = 0;
    queue[tail++] = start, walk[start] = 1, floor_h[start] = start_h;
    while (head < tail) {
        const int s = queue[head++], i = s / n, j = s % n;
        const int nb[4][2] = {{i - 1, j}, {i + 1, j}, {i, j - 1}, {i, j + 1}};
        for (int k = 0; k < 4; k++) {
            const int a = nb[k][0], b = nb[k][1];
            if (a < 0 || b < 0 || a >= n || b >= n || walk[a * n + b]) continue;
            const int t = a * n + b;
            const float *fl = p->floor + (size_t)t * SVM_FLOORS;
            float pick = NAN, gap = climb;
            for (int f = 0; f < SVM_FLOORS && isfinite(fl[f]); f++)
                if (fabsf(fl[f] - floor_h[s]) <= gap) gap = fabsf(fl[f] - floor_h[s]), pick = fl[f];
            if (!isfinite(pick)) continue;
            walk[t] = 1, floor_h[t] = pick, queue[tail++] = t;
        }
    }
    return tail;
}

void survivors_places_heights(const SvmPlaces *p, const uint8_t *walk, const float *floor_h, float low_floor, float *h, uint8_t *kind, float *under) {
    const size_t cells = (size_t)p->n * p->n;
    float low = 1e30f;
    for (size_t s = 0; s < cells; s++) if (isfinite(p->top[s]) && p->top[s] < low) low = p->top[s];
    low = low < 1e29f ? low - 50 : -1e4f;
    for (size_t s = 0; s < cells; s++) {
        const int on = walk[s] && floor_h[s] >= low_floor;
        h[s] = on ? floor_h[s] : isfinite(p->top[s]) ? p->top[s] : low;
        kind[s] = on ? 1 : isfinite(p->top[s]) ? 0 : 2;
        under[s] = isfinite(p->under[s]) ? p->under[s] : -1e30f;
    }
}
