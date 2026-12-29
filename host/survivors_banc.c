#include "survivors_banc.h"
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif
#include "../third_party/zstd/lib/zstd.h"

#define BANC_FILE_MAX ((size_t)1 << 28)
#define BANC_TEXT_MAX ((size_t)1 << 24)
#define BANC_OUT_MAX ((size_t)1 << 30)
#define BANC_DEPTH_MAX 64
#define BANC_NODES_MAX (1u << 22)
#define BANC_LINE_MAX 1024
#define BANC_BLOCK 131072
#define BANC_NONE UINT32_MAX

static int say(char *msg, int msgn, const char *fmt, ...) {
    if (msg && msgn > 0) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(msg, (size_t)msgn, fmt, ap);
        va_end(ap);
    }
    return 0;
}

static uint32_t fnv32(const void *p, size_t n) {
    uint32_t h = 0x811c9dc5u;
    for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t *)p)[i]) * 0x01000193u;
    return h;
}
static uint64_t fnv64(const void *p, size_t n) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t *)p)[i]) * 0x100000001b3ull;
    return h;
}

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t le64(const uint8_t *p) { return le32(p) | (uint64_t)le32(p + 4) << 32; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }

typedef struct { uint8_t *p; size_t n, cap; int bad; } BBuf;
static int b_room(BBuf *b, size_t more) {
    if (b->bad) return 0;
    if (more <= b->cap - b->n) return 1;
    if (more > BANC_OUT_MAX - b->n) return b->bad = 1, 0;
    size_t c = b->cap ? b->cap : 4096;
    while (c - b->n < more) c *= 2;
    uint8_t *q = (uint8_t *)realloc(b->p, c);
    if (!q) return b->bad = 1, 0;
    b->p = q, b->cap = c;
    return 1;
}
static void b_put(BBuf *b, const void *s, size_t n) {
    if (n && b_room(b, n)) memcpy(b->p + b->n, s, n), b->n += n;
}
static void b_zero(BBuf *b, size_t n) {
    if (n && b_room(b, n)) memset(b->p + b->n, 0, n), b->n += n;
}
static void b_align(BBuf *b, size_t a) { if (b->n % a) b_zero(b, a - b->n % a); }
static void b_u32(BBuf *b, uint32_t v) {
    uint8_t q[4];
    wr32(q, v);
    b_put(b, q, 4);
}
static void b_u64(BBuf *b, uint64_t v) { b_u32(b, (uint32_t)v), b_u32(b, (uint32_t)(v >> 32)); }

static uint32_t rd(const uint8_t *d, size_t n, size_t o, int bytes, int be) {
    if (o > n || bytes > 4 || n - o < (size_t)bytes) return 0;
    uint32_t v = 0;
    for (int i = 0; i < bytes; i++) v |= (uint32_t)d[o + (be ? bytes - 1 - i : i)] << (8 * i);
    return v;
}

static int sarc_find(const uint8_t *d, size_t n, const char *name, size_t *start, size_t *end) {
    if (n < 0x14 || memcmp(d, "SARC", 4)) return 0;
    const int be = d[6] == 0xfe && d[7] == 0xff;
    const size_t header = rd(d, n, 4, 2, be), base = rd(d, n, 12, 4, be);
    if (header > n || n - header < 12 || memcmp(d + header, "SFAT", 4)) return 0;
    const size_t count = rd(d, n, header + 6, 2, be), nodes = header + 12, names = nodes + 16 * count + 8;   // 8: SFNT's header
    if (names > n) return 0;
    const size_t want = strlen(name);
    for (size_t i = 0; i < count; i++) {
        const uint32_t attr = rd(d, n, nodes + 16 * i + 4, 4, be);
        if (!(attr & 0x01000000)) continue;
        const size_t at = names + 4 * (size_t)(attr & 0xffffff);
        if (at > n || n - at <= want || memcmp(d + at, name, want) || d[at + want]) continue;
        const size_t s = base + rd(d, n, nodes + 16 * i + 8, 4, be), e = base + rd(d, n, nodes + 16 * i + 12, 4, be);
        if (s > e || e > n) return 0;
        *start = s, *end = e;
        return 1;
    }
    return 0;
}

static uint8_t *read_all(const char *path, size_t max, size_t *n, int *found) {
    FILE *f = path ? fopen(path, "rb") : NULL;
    *n = 0;
    if (found) *found = f != NULL;
    if (!f) return NULL;
    uint8_t *d = NULL;
    const long len = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    if (len >= 0 && (unsigned long)len <= max && !fseek(f, 0, SEEK_SET) && (d = (uint8_t *)malloc((size_t)len + 1)) &&
        fread(d, 1, (size_t)len, f) != (size_t)len)
        free(d), d = NULL;
    fclose(f);
    if (d) d[len] = 0, *n = (size_t)len;
    return d;
}

static uint8_t *unzstd(const uint8_t *src, size_t n, const ZSTD_DDict *ddict, size_t max, size_t *out_n) {
    const unsigned long long size = ZSTD_getFrameContentSize(src, n);
    if (size == ZSTD_CONTENTSIZE_UNKNOWN || size == ZSTD_CONTENTSIZE_ERROR || size == 0 || size > max) return NULL;
    uint8_t *out = (uint8_t *)malloc((size_t)size);
    ZSTD_DCtx *dctx = out ? ZSTD_createDCtx() : NULL;
    const size_t got = dctx ? (ddict ? ZSTD_decompress_usingDDict(dctx, out, (size_t)size, src, n, ddict)
                                     : ZSTD_decompressDCtx(dctx, out, (size_t)size, src, n)) : 0;
    if (dctx) ZSTD_freeDCtx(dctx);
    if (!dctx || ZSTD_isError(got) || got != size) {
        free(out);
        return NULL;
    }
    *out_n = (size_t)size;
    return out;
}

static void zstd_stored(const BBuf *in, BBuf *out) {
    const uint8_t head[5] = {0x28, 0xb5, 0x2f, 0xfd, 0xe0};   // single segment, 8-byte content size, no dictionary id, no checksum
    b_put(out, head, 5), b_u64(out, in->n);
    size_t at = 0;
    do {
        const size_t len = in->n - at > BANC_BLOCK ? BANC_BLOCK : in->n - at;
        const uint32_t bh = (uint32_t)(len << 3) | (at + len == in->n ? 1u : 0u);   // block type 0: stored
        const uint8_t q[3] = {(uint8_t)bh, (uint8_t)(bh >> 8), (uint8_t)(bh >> 16)};
        b_put(out, q, 3), b_put(out, in->p + at, len);
        at += len;
    } while (at < in->n);
}

static void make_dirs(char *path) {
    for (char *p = path + (path[0] ? 1 : 0); *p; p++)
        if (*p == '\\' || *p == '/') {
            const char c = *p;
            *p = 0;
#ifdef _WIN32
            CreateDirectoryA(path, NULL);
#else
            mkdir(path, 0755);
#endif
            *p = c;
        }
}

static int write_file(const char *path, const BBuf *b) {
    char dir[4096];
    const size_t len = strlen(path);
    if (len >= sizeof dir) return 0;
    memcpy(dir, path, len + 1);
    make_dirs(dir);
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    const int ok = fwrite(b->p, 1, b->n, f) == b->n;
    if (fclose(f) || !ok) return remove(path), 0;
    return 1;
}

typedef struct {
    char *text;
    size_t n, cap;
    uint32_t *at, count, room;
    uint32_t *slot, nslot;
} BPool;

static const char *pool_str(const BPool *p, uint32_t id) { return p->text + p->at[id]; }

static int pool_rehash(BPool *p, uint32_t nslot) {
    uint32_t *s = (uint32_t *)calloc(nslot, sizeof *s);
    if (!s) return 0;
    for (uint32_t id = 0; id < p->count; id++) {
        const char *t = pool_str(p, id);
        uint32_t i = fnv32(t, strlen(t)) & (nslot - 1);
        while (s[i]) i = (i + 1) & (nslot - 1);
        s[i] = id + 1;
    }
    free(p->slot);
    p->slot = s, p->nslot = nslot;
    return 1;
}

static uint32_t pool_intern(BPool *p, const char *s, size_t len) {
    if (len > BANC_TEXT_MAX || p->count >= BANC_NODES_MAX) return BANC_NONE;
    if ((p->count + 1) * 2 > p->nslot && !pool_rehash(p, p->nslot ? p->nslot * 2 : 1024)) return BANC_NONE;
    uint32_t i = fnv32(s, len) & (p->nslot - 1);
    for (; p->slot[i]; i = (i + 1) & (p->nslot - 1)) {
        const char *t = pool_str(p, p->slot[i] - 1);
        if (!strncmp(t, s, len) && !t[len]) return p->slot[i] - 1;
    }
    if (len + 1 > BANC_OUT_MAX - p->n) return BANC_NONE;
    if (p->cap - p->n < len + 1) {
        size_t c = p->cap ? p->cap : 65536;
        while (c - p->n < len + 1) c *= 2;
        char *q = (char *)realloc(p->text, c);
        if (!q) return BANC_NONE;
        p->text = q, p->cap = c;
    }
    if (p->count == p->room) {
        const uint32_t r = p->room ? p->room * 2 : 1024;
        uint32_t *q = (uint32_t *)realloc(p->at, r * sizeof *q);
        if (!q) return BANC_NONE;
        p->at = q, p->room = r;
    }
    memcpy(p->text + p->n, s, len), p->text[p->n + len] = 0;
    p->at[p->count] = (uint32_t)p->n, p->n += len + 1;
    p->slot[i] = p->count + 1;
    return p->count++;
}

static uint32_t pool_cstr(BPool *p, const char *s) { return pool_intern(p, s, strlen(s)); }

typedef struct {
    uint8_t type;
    uint32_t key, word;
    uint64_t wide;
    uint32_t *kids, nkids, room;
} BNode;

typedef struct {
    BNode *v;
    uint32_t n, room, root;
    BPool pool;
} BTree;

static void tree_free(BTree *t) {
    for (uint32_t i = 0; i < t->n; i++) free(t->v[i].kids);
    free(t->v), free(t->pool.text), free(t->pool.at), free(t->pool.slot);
    memset(t, 0, sizeof *t);
}

static uint32_t node_new(BTree *t, uint8_t type) {
    if (t->n >= BANC_NODES_MAX) return BANC_NONE;
    if (t->n == t->room) {
        const uint32_t r = t->room ? t->room * 2 : 4096;
        BNode *q = (BNode *)realloc(t->v, r * sizeof *q);
        if (!q) return BANC_NONE;
        t->v = q, t->room = r;
    }
    BNode *x = &t->v[t->n];
    memset(x, 0, sizeof *x);
    x->type = type, x->key = BANC_NONE;
    return t->n++;
}

static int node_reserve(BTree *t, uint32_t x, uint32_t room) {
    BNode *p = &t->v[x];
    if (room <= p->room) return 1;
    uint32_t *q = (uint32_t *)realloc(p->kids, (size_t)room * sizeof *q);
    if (!q) return 0;
    p->kids = q, p->room = room;
    return 1;
}

static int node_add(BTree *t, uint32_t parent, uint32_t kid) {
    BNode *p = &t->v[parent];
    if (p->nkids >= 0xffffff) return 0;
    if (p->nkids == p->room && !node_reserve(t, parent, p->room ? p->room * 2 : 4)) return 0;
    p = &t->v[parent];
    p->kids[p->nkids++] = kid;
    return 1;
}

typedef struct {
    const uint8_t *d;
    size_t n;
    uint32_t *keys, nkeys, *strs, nstrs;
    BTree *t;
    char why[256];
} BReader;

static uint32_t bad(BReader *r, size_t at, const char *fmt, ...) {
    if (!r->why[0]) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(r->why, sizeof r->why, fmt, ap);
        va_end(ap);
        const size_t len = strlen(r->why);
        snprintf(r->why + len, sizeof r->why - len, " (byte 0x%x)", (unsigned)at);
    }
    return BANC_NONE;
}

static int read_table(BReader *r, uint32_t off, uint32_t **ids, uint32_t *count) {
    *ids = NULL, *count = 0;
    if (!off) return 1;
    if (off >= r->n || r->n - off < 4 || r->d[off] != 0xc2) return bad(r, off, "a name table is cut short or is not a name table"), 0;
    const uint32_t n = le32(r->d + off) >> 8;
    if ((r->n - off - 4) / 4 < (size_t)n + 1) return bad(r, off, "a name table is longer than the file"), 0;
    uint32_t *v = (uint32_t *)malloc(((size_t)n + 1) * sizeof *v);
    if (!v) return bad(r, off, "out of memory"), 0;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t o = le32(r->d + off + 4 + 4 * (size_t)i);
        if (o >= r->n - off) return free(v), bad(r, off, "a name starts past the end of the file"), 0;
        const uint8_t *s = r->d + off + o, *z = (const uint8_t *)memchr(s, 0, r->n - off - o);
        if (!z) return free(v), bad(r, off, "a name has no end"), 0;
        if ((v[i] = pool_intern(&r->t->pool, (const char *)s, (size_t)(z - s))) == BANC_NONE)
            return free(v), bad(r, off, "out of memory or too many names"), 0;
    }
    *ids = v, *count = n;
    return 1;
}

static uint32_t read_node(BReader *r, uint32_t off, int depth);

static uint32_t read_value(BReader *r, uint8_t type, uint32_t word, int depth, size_t at) {
    if (type == 0xc0 || type == 0xc1) return read_node(r, word, depth + 1);
    uint32_t x;
    switch (type) {
    case 0xa0:
        if (word >= r->nstrs) return bad(r, at, "a string number past the string table");
        if ((x = node_new(r->t, type)) != BANC_NONE) r->t->v[x].word = r->strs[word];
        break;
    case 0xd0: case 0xd1: case 0xd2: case 0xd3: case 0xff:
        if ((x = node_new(r->t, type)) != BANC_NONE) r->t->v[x].word = type == 0xff ? 0 : word;
        break;
    case 0xd4: case 0xd5: case 0xd6:
        if (word >= r->n || r->n - word < 8) return bad(r, at, "a 64-bit value past the end of the file");
        if ((x = node_new(r->t, type)) != BANC_NONE) r->t->v[x].wide = le64(r->d + word);
        break;
    default:
        return bad(r, at, "a value of type 0x%02x, which it does not read", type);
    }
    return x == BANC_NONE ? bad(r, at, "out of memory or more than %u values", BANC_NODES_MAX) : x;
}

static uint32_t read_node(BReader *r, uint32_t off, int depth) {
    if (depth > BANC_DEPTH_MAX) return bad(r, off, "lists and dictionaries nested more than %d deep", BANC_DEPTH_MAX);
    if (off >= r->n || r->n - off < 4) return bad(r, off, "a list or dictionary past the end of the file");
    const uint8_t type = r->d[off];
    if (type != 0xc0 && type != 0xc1) return bad(r, off, "a node of type 0x%02x where a list or dictionary should be", type);
    const uint32_t n = le32(r->d + off) >> 8;
    const size_t types = (size_t)off + 4, pad = ((size_t)n + 3) & ~(size_t)3, left = r->n - types;
    if (type == 0xc0 ? left < pad + 4 * (size_t)n : left / 8 < n) return bad(r, off, "a list or dictionary longer than the file");
    if (n > BANC_NODES_MAX - r->t->n) return bad(r, off, "more than %u values", BANC_NODES_MAX);
    const uint32_t x = node_new(r->t, type);
    if (x == BANC_NONE || !node_reserve(r->t, x, n)) return bad(r, off, "out of memory");
    for (uint32_t i = 0; i < n; i++) {
        uint32_t kid, key = BANC_NONE;
        if (type == 0xc0) {
            const size_t at = types + pad + 4 * (size_t)i;
            kid = read_value(r, r->d[types + i], le32(r->d + at), depth, at);
        } else {
            const size_t at = types + 8 * (size_t)i;
            const uint32_t k = le32(r->d + at);
            if ((k & 0xffffff) >= r->nkeys) return bad(r, at, "a key number past the key table");
            key = r->keys[k & 0xffffff];
            kid = read_value(r, (uint8_t)(k >> 24), le32(r->d + at + 4), depth, at);
        }
        if (kid == BANC_NONE) return BANC_NONE;
        r->t->v[kid].key = key;
        node_add(r->t, x, kid);
    }
    return x;
}

static int byml_parse(const uint8_t *d, size_t n, BTree *t, char *why, size_t whyn) {
    BReader r = {d, n, NULL, 0, NULL, 0, t, ""};
    int ok = 0;
    if (n < 16 || d[0] != 'Y' || d[1] != 'B') snprintf(r.why, sizeof r.why, "it is not a little-endian BYML file");
    else if (read_table(&r, le32(d + 4), &r.keys, &r.nkeys) && read_table(&r, le32(d + 8), &r.strs, &r.nstrs))
        ok = (t->root = read_node(&r, le32(d + 12), 0)) != BANC_NONE;
    free(r.keys), free(r.strs);
    if (!ok) snprintf(why, whyn, "%s", r.why);
    return ok;
}

typedef int (*BLess)(const void *ctx, uint32_t a, uint32_t b);

static void msort(uint32_t *a, uint32_t *tmp, uint32_t n, BLess less, const void *ctx) {
    for (uint32_t w = 1; w < n; w *= 2) {
        for (uint32_t lo = 0; lo < n; lo += 2 * w) {
            const uint32_t mid = lo + w < n ? lo + w : n, hi = lo + 2 * w < n ? lo + 2 * w : n;
            uint32_t i = lo, j = mid, k = lo;
            while (i < mid && j < hi) tmp[k++] = less(ctx, a[j], a[i]) ? a[j++] : a[i++];
            while (i < mid) tmp[k++] = a[i++];
            while (j < hi) tmp[k++] = a[j++];
        }
        memcpy(a, tmp, (size_t)n * sizeof *a);
    }
}

static int less_text(const void *ctx, uint32_t a, uint32_t b) {
    const BPool *p = (const BPool *)ctx;
    return strcmp(pool_str(p, a), pool_str(p, b)) < 0;
}

typedef struct {
    BTree *t;
    uint32_t *keyrank, *strrank, *tmp;
    BBuf *out;
} BWriter;

static int less_key(const void *ctx, uint32_t a, uint32_t b) {
    const BWriter *w = (const BWriter *)ctx;
    return w->keyrank[w->t->v[a].key] < w->keyrank[w->t->v[b].key];
}

static void mark(const BTree *t, uint32_t x, uint8_t *as_key, uint8_t *as_str) {
    const BNode *nd = &t->v[x];
    for (uint32_t i = 0; i < nd->nkids; i++) {
        const BNode *k = &t->v[nd->kids[i]];
        if (nd->type == 0xc1) as_key[k->key] = 1;
        if (k->type == 0xa0) as_str[k->word] = 1;
        if (k->type == 0xc0 || k->type == 0xc1) mark(t, nd->kids[i], as_key, as_str);
    }
}

static void sort_dicts(BWriter *w, uint32_t x) {
    BNode *nd = &w->t->v[x];
    if (nd->type == 0xc1) msort(nd->kids, w->tmp, nd->nkids, less_key, w);
    for (uint32_t i = 0; i < nd->nkids; i++) {
        const uint8_t type = w->t->v[nd->kids[i]].type;
        if (type == 0xc0 || type == 0xc1) sort_dicts(w, nd->kids[i]);
    }
}

static uint32_t put_table(BBuf *b, const BPool *p, const uint32_t *ids, uint32_t n) {
    const uint32_t at = (uint32_t)b->n;
    b_u32(b, 0xc2u | n << 8);
    size_t o = 4 + 4 * ((size_t)n + 1);
    for (uint32_t i = 0; i < n; i++) b_u32(b, (uint32_t)o), o += strlen(pool_str(p, ids[i])) + 1;
    b_u32(b, (uint32_t)o);
    for (uint32_t i = 0; i < n; i++) b_put(b, pool_str(p, ids[i]), strlen(pool_str(p, ids[i])) + 1);
    b_align(b, 4);
    return at;
}

static uint32_t put_node(BWriter *w, uint32_t x) {
    const BNode *nd = &w->t->v[x];
    BBuf *b = w->out;
    const size_t at = b->n;
    const uint32_t n = nd->nkids;
    size_t slot, step;
    b_u32(b, (uint32_t)nd->type | n << 8);
    if (nd->type == 0xc1) {
        for (uint32_t i = 0; i < n; i++) {
            const BNode *k = &w->t->v[nd->kids[i]];
            b_u32(b, w->keyrank[k->key] | (uint32_t)k->type << 24), b_u32(b, 0);
        }
        slot = at + 8, step = 8;
    } else {
        for (uint32_t i = 0; i < n; i++) b_put(b, &w->t->v[nd->kids[i]].type, 1);
        b_align(b, 4);
        slot = b->n, step = 4;
        b_zero(b, 4 * (size_t)n);
    }
    for (uint32_t i = 0; i < n; i++) {
        const BNode *k = &w->t->v[nd->kids[i]];
        uint32_t val;
        switch (k->type) {
        case 0xc0: case 0xc1: val = put_node(w, nd->kids[i]); break;
        case 0xd4: case 0xd5: case 0xd6: b_align(b, 8), val = (uint32_t)b->n, b_u64(b, k->wide); break;
        case 0xa0: val = w->strrank[k->word]; break;
        case 0xd0: val = k->word != 0; break;
        default: val = k->word;
        }
        if (b->bad) return 0;
        wr32(b->p + slot + step * i, val);
    }
    return (uint32_t)at;
}

static uint32_t rank_names(const BPool *p, const uint8_t *used, uint32_t *ids, uint32_t *tmp, uint32_t *rank) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < p->count; i++)
        if (used[i]) ids[n++] = i;
    msort(ids, tmp, n, less_text, p);
    for (uint32_t i = 0; i < n; i++) rank[ids[i]] = i;
    return n;
}

static int byml_write(BTree *t, BBuf *b, char *why, size_t whyn) {
    const BPool *p = &t->pool;
    const size_t most = (p->count > t->n ? p->count : t->n) + 1;
    uint8_t *as_key = (uint8_t *)calloc(p->count + 1, 1), *as_str = (uint8_t *)calloc(p->count + 1, 1);
    uint32_t *keyrank = (uint32_t *)malloc((p->count + 1) * sizeof *keyrank), *strrank = (uint32_t *)malloc((p->count + 1) * sizeof *strrank);
    uint32_t *keys = (uint32_t *)malloc((p->count + 1) * sizeof *keys), *strs = (uint32_t *)malloc((p->count + 1) * sizeof *strs);
    uint32_t *tmp = (uint32_t *)malloc(most * sizeof *tmp);
    int ok = 0;
    if (as_key && as_str && keyrank && strrank && keys && strs && tmp) {
        mark(t, t->root, as_key, as_str);
        const uint32_t nk = rank_names(p, as_key, keys, tmp, keyrank), ns = rank_names(p, as_str, strs, tmp, strrank);
        BWriter w = {t, keyrank, strrank, tmp, b};
        sort_dicts(&w, t->root);
        b_zero(b, 16);
        const uint32_t ko = nk ? put_table(b, p, keys, nk) : 0, so = ns ? put_table(b, p, strs, ns) : 0;
        const uint32_t ro = put_node(&w, t->root);
        if (!b->bad) {
            b->p[0] = 'Y', b->p[1] = 'B', b->p[2] = 7, b->p[3] = 0;
            wr32(b->p + 4, ko), wr32(b->p + 8, so), wr32(b->p + 12, ro);
            ok = 1;
        }
    }
    if (!ok) snprintf(why, whyn, "out of memory, or the BYML file would pass %u MB", (unsigned)(BANC_OUT_MAX >> 20));
    free(as_key), free(as_str), free(keyrank), free(strrank), free(keys), free(strs), free(tmp);
    return ok;
}

static ZSTD_DDict *load_dict(const char *pack_path, char *why, size_t whyn) {
    size_t n = 0, sn = 0, s = 0, e = 0;
    uint8_t *file = read_all(pack_path, BANC_FILE_MAX, &n, NULL);
    if (!file) return snprintf(why, whyn, "the dictionary pack %s could not be read", pack_path ? pack_path : "(none)"), NULL;
    uint8_t *sarc = unzstd(file, n, NULL, BANC_FILE_MAX, &sn);
    free(file);
    if (!sarc) return snprintf(why, whyn, "the dictionary pack %s did not decode", pack_path), NULL;
    ZSTD_DDict *dd = NULL;
    if (!sarc_find(sarc, sn, "bcett.byml.zsdic", &s, &e)) snprintf(why, whyn, "the dictionary pack %s has no bcett.byml.zsdic", pack_path);
    else if (!(dd = ZSTD_createDDict(sarc + s, e - s))) snprintf(why, whyn, "the Banc dictionary in %s could not be loaded", pack_path);
    free(sarc);
    return dd;
}

static int banc_load(const char *zsdic_pack, const char *path, BTree *t, char *msg, int msgn) {
    size_t n = 0, rn = 0;
    uint8_t *file = read_all(path, BANC_FILE_MAX, &n, NULL), *raw = NULL;
    if (!file) return say(msg, msgn, "the template Banc %s could not be read", path ? path : "(none)"), 0;
    char why[512] = "";
    if (n >= 4 && file[0] == 'Y' && file[1] == 'B') raw = file, rn = n, file = NULL;
    else {
        if (!ZSTD_getDictID_fromFrame(file, n)) raw = unzstd(file, n, NULL, BANC_FILE_MAX, &rn);
        ZSTD_DDict *dd = raw ? NULL : load_dict(zsdic_pack, why, sizeof why);
        if (dd) raw = unzstd(file, n, dd, BANC_FILE_MAX, &rn), ZSTD_freeDDict(dd);
    }
    free(file);
    if (!raw) return say(msg, msgn, "the template Banc %s did not decode%s%s", path, why[0] ? ": " : "", why), 0;
    const int ok = byml_parse(raw, rn, t, why, sizeof why);
    free(raw);
    if (!ok) return tree_free(t), say(msg, msgn, "the template Banc %s could not be read as BYML: %s", path, why), 0;
    return 1;
}

typedef struct {
    char name[128];
    double p[3], r[3], s;
    int bake, has_h, line;
    uint64_t h;
} BModel;

static int hex16(const char *w, uint64_t *v) {
    uint64_t x = 0;
    for (int i = 0; i < 16; i++) {
        const char c = w[i];
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return 0;
        x = x << 4 | (uint64_t)d;
    }
    *v = x;
    return 1;
}

static int parse_models(const char *text, size_t n, BModel **out, int *count) {
    BModel *m = NULL;
    int nm = 0, room = 0, line = 0;
    for (size_t at = 0; at < n;) {
        const char *e = (const char *)memchr(text + at, '\n', n - at);
        const size_t len = e ? (size_t)(e - (text + at)) : n - at;
        char buf[BANC_LINE_MAX];
        BModel x;
        int used = 0;
        line++;
        if (len < sizeof buf) memcpy(buf, text + at, len), buf[len] = 0;
        at += len + 1;
        memset(&x, 0, sizeof x);
        if (len >= sizeof buf || buf[0] == '#' ||
            sscanf(buf, "%127s %lf %lf %lf %lf %lf %lf %lf%n", x.name, &x.p[0], &x.p[1], &x.p[2], &x.r[0], &x.r[1], &x.r[2], &x.s, &used) < 8)
            continue;
        if (!isfinite(x.p[0]) || !isfinite(x.p[1]) || !isfinite(x.p[2]) || !isfinite(x.r[0]) || !isfinite(x.r[1]) || !isfinite(x.r[2]) ||
            !isfinite(x.s))
            continue;
        for (const char *t = buf + used; *t;) {
            while (*t == ' ' || *t == '\t' || *t == '\r') t++;
            const char *w = t;
            while (*t && *t != ' ' && *t != '\t' && *t != '\r') t++;
            const size_t wl = (size_t)(t - w);
            if (wl == 4 && !memcmp(w, "bake", 4)) x.bake = 1;
            else if (wl == 17 && w[0] == 'h' && hex16(w + 1, &x.h)) x.has_h = 1;
        }
        if (nm == room) {
            if (nm >= (int)(BANC_NODES_MAX / 16)) break;
            const int r = room ? room * 2 : 256;
            BModel *q = (BModel *)realloc(m, (size_t)r * sizeof *q);
            if (!q) return free(m), 0;
            m = q, room = r;
        }
        x.line = line;
        m[nm++] = x;
    }
    *out = m, *count = nm;
    return 1;
}

typedef struct { uint64_t *v; size_t cap, n; } BSet;

static size_t set_at(const BSet *s, uint64_t x) { return (size_t)((x * 0x9e3779b97f4a7c15ull) >> 32) & (s->cap - 1); }
static int set_has(const BSet *s, uint64_t x) {
    if (!s->cap || !x) return 0;
    for (size_t i = set_at(s, x); s->v[i]; i = (i + 1) & (s->cap - 1))
        if (s->v[i] == x) return 1;
    return 0;
}
static int set_add(BSet *s, uint64_t x) {
    if (!x || set_has(s, x)) return 1;
    if ((s->n + 1) * 2 > s->cap) {
        BSet g = {(uint64_t *)calloc(s->cap ? s->cap * 2 : 1024, sizeof *g.v), s->cap ? s->cap * 2 : 1024, 0};
        if (!g.v) return 0;
        for (size_t i = 0; i < s->cap; i++)
            if (s->v[i]) set_add(&g, s->v[i]);
        free(s->v);
        *s = g;
    }
    size_t i = set_at(s, x);
    while (s->v[i]) i = (i + 1) & (s->cap - 1);
    s->v[i] = x, s->n++;
    return 1;
}

static int tree_hashes(const BTree *t, uint32_t x, uint32_t k_hash, BSet *s) {
    const BNode *nd = &t->v[x];
    for (uint32_t i = 0; i < nd->nkids; i++) {
        const BNode *k = &t->v[nd->kids[i]];
        if (nd->type == 0xc1 && k->key == k_hash) {
            if ((k->type == 0xd4 || k->type == 0xd5) && !set_add(s, k->wide)) return 0;
            if ((k->type == 0xd1 || k->type == 0xd3) && !set_add(s, k->word)) return 0;
        }
        if ((k->type == 0xc0 || k->type == 0xc1) && !tree_hashes(t, nd->kids[i], k_hash, s)) return 0;
    }
    return 1;
}

static uint32_t kid_new(BTree *t, uint32_t parent, uint32_t key, uint8_t type) {
    const uint32_t x = node_new(t, type);
    if (x == BANC_NONE) return BANC_NONE;
    t->v[x].key = key;
    return node_add(t, parent, x) ? x : BANC_NONE;
}

static int put_vec(BTree *t, uint32_t parent, uint32_t key, const double *v, int same) {
    const uint32_t a = kid_new(t, parent, key, 0xc0);
    if (a == BANC_NONE) return 0;
    for (int i = 0; i < 3; i++) {
        const uint32_t x = kid_new(t, a, BANC_NONE, 0xd2);
        if (x == BANC_NONE) return 0;
        const float f = (float)v[same ? 0 : i];
        memcpy(&t->v[x].word, &f, 4);
    }
    return 1;
}

static int add_models(BTree *t, const BModel *m, int nm, int *rehashed, char *msg, int msgn) {
    BPool *p = &t->pool;
    const uint32_t k_actors = pool_cstr(p, "Actors"), k_gyaml = pool_cstr(p, "Gyaml"), k_hash = pool_cstr(p, "Hash"),
                   k_srt = pool_cstr(p, "SRTHash"), k_translate = pool_cstr(p, "Translate"), k_rotate = pool_cstr(p, "Rotate"),
                   k_scale = pool_cstr(p, "Scale"), k_bake = pool_cstr(p, "Bakeable");
    if (k_actors == BANC_NONE || k_gyaml == BANC_NONE || k_hash == BANC_NONE || k_srt == BANC_NONE || k_translate == BANC_NONE ||
        k_rotate == BANC_NONE || k_scale == BANC_NONE || k_bake == BANC_NONE)
        return say(msg, msgn, "out of memory"), -1;
    if (t->v[t->root].type != 0xc1) return say(msg, msgn, "the template Banc's root is not a dictionary"), -1;
    uint32_t actors = BANC_NONE;
    for (uint32_t i = 0; i < t->v[t->root].nkids; i++)
        if (t->v[t->v[t->root].kids[i]].key == k_actors) actors = t->v[t->root].kids[i];
    if (actors == BANC_NONE && (actors = kid_new(t, t->root, k_actors, 0xc0)) == BANC_NONE) return say(msg, msgn, "out of memory"), -1;
    if (t->v[actors].type != 0xc0) return say(msg, msgn, "the template Banc's Actors is not a list"), -1;
    BSet tree = {0}, given = {0}, used = {0};
    int ok = tree_hashes(t, t->root, k_hash, &tree), added = 0;
    for (int i = 0; i < nm && ok; i++)
        if (m[i].has_h) ok = set_add(&given, m[i].h);
    *rehashed = 0;
    for (int i = 0; i < nm && ok; i++) {
        const BModel *x = &m[i];
        char text[1280], full[1300];
        const int tl = snprintf(text, sizeof text, "%s %.3f %.3f %.3f", x->name, x->p[0], x->p[1], x->p[2]);
        const int fl = snprintf(full, sizeof full, "%s %d", text, x->line);
        const int own = x->has_h && x->h && !set_has(&tree, x->h) && !set_has(&used, x->h);
        uint64_t hash = x->h;
        if (!own) {
            *rehashed += x->has_h;
            hash = fnv64(full, (size_t)fl);
            while (!hash || set_has(&tree, hash) || set_has(&used, hash) || set_has(&given, hash)) hash++;
        }
        const uint32_t d = kid_new(t, actors, BANC_NONE, 0xc1), name = pool_cstr(p, x->name);
        uint32_t g = BANC_NONE, h = BANC_NONE, s = BANC_NONE;
        ok = d != BANC_NONE && name != BANC_NONE && (g = kid_new(t, d, k_gyaml, 0xa0)) != BANC_NONE &&
             (h = kid_new(t, d, k_hash, 0xd5)) != BANC_NONE && (s = kid_new(t, d, k_srt, 0xd3)) != BANC_NONE;
        if (ok) {
            t->v[g].word = name, t->v[h].wide = hash, t->v[s].word = fnv32(text, (size_t)tl);
            ok = put_vec(t, d, k_translate, x->p, 0) && put_vec(t, d, k_rotate, x->r, 0) &&
                 (fabs(x->s - 1.0) <= 0.001 || put_vec(t, d, k_scale, &x->s, 1)) && set_add(&used, hash);
        }
        if (ok && x->bake && own) {
            const uint32_t b = kid_new(t, d, k_bake, 0xd0);
            if ((ok = b != BANC_NONE)) t->v[b].word = 1;
        }
        added += ok;
    }
    free(tree.v), free(given.v), free(used.v);
    if (!ok) return say(msg, msgn, "out of memory, or more than %u values in the Banc", BANC_NODES_MAX), -1;
    return added;
}

int survivors_banc_build(const char *zsdic_pack, const char *template_banc, const char *actors_txt, const char *out_banc, char *msg, int msgn) {
    say(msg, msgn, "%s", "");
    if (!template_banc || !actors_txt || !out_banc) return say(msg, msgn, "a path is missing"), -1;
    size_t tn = 0;
    int found = 0, nm = 0, rehashed = 0;
    char *text = (char *)read_all(actors_txt, BANC_TEXT_MAX, &tn, &found);
    if (!found) return remove(out_banc), say(msg, msgn, "no %s: no Banc written, the template's is used", actors_txt), 0;
    if (!text)
        return remove(out_banc), say(msg, msgn, "%s could not be read, or is over %u MB", actors_txt, (unsigned)(BANC_TEXT_MAX >> 20)), -1;
    BModel *m = NULL;
    const int parsed = parse_models(text, tn, &m, &nm);
    free(text);
    if (!parsed) return remove(out_banc), say(msg, msgn, "out of memory reading %s", actors_txt), -1;
    if (!nm)
        return free(m), remove(out_banc), say(msg, msgn, "%s has no model lines: no Banc written, the template's is used", actors_txt), 0;
    BTree t = {0};
    if (!banc_load(zsdic_pack, template_banc, &t, msg, msgn)) return free(m), remove(out_banc), -1;
    const int added = add_models(&t, m, nm, &rehashed, msg, msgn);
    free(m);
    BBuf raw = {0}, zs = {0};
    char why[256] = "";
    int ok = added >= 0 && byml_write(&t, &raw, why, sizeof why);
    tree_free(&t);
    if (ok) {
        zstd_stored(&raw, &zs);
        ok = !zs.bad;
        if (!ok) snprintf(why, sizeof why, "out of memory");
    }
    free(raw.p);
    if (ok && !write_file(out_banc, &zs)) ok = 0, snprintf(why, sizeof why, "%s could not be written", out_banc);
    free(zs.p);
    if (!ok) {
        remove(out_banc);
        if (added >= 0) say(msg, msgn, "the Banc was not written: %s", why);
        return -1;
    }
    say(msg, msgn, "%d models added to %s; %d had an h value of 0 or one already used, and were given a new Hash and no Bakeable",
        added, out_banc, rehashed);
    return added;
}

#ifdef SURVIVORS_BANC_MAIN
int main(int argc, char **argv) {
    char msg[1024] = "";
    if (argc == 5 && !strcmp(argv[1], "--round")) {
        BTree t = {0};
        BBuf raw = {0};
        char why[256] = "";
        if (!banc_load(argv[2], argv[3], &t, msg, sizeof msg)) return printf("-1 %s\n", msg), 1;
        const int ok = byml_write(&t, &raw, why, sizeof why) && write_file(argv[4], &raw);
        if (ok) printf("0 wrote %s, %u bytes, %u values\n", argv[4], (unsigned)raw.n, (unsigned)t.n);
        else printf("-1 %s\n", why[0] ? why : "the file could not be written");
        tree_free(&t), free(raw.p);
        return !ok;
    }
    if (argc == 5) {
        const int r = survivors_banc_build(argv[1], argv[2], argv[3], argv[4], msg, sizeof msg);
        printf("%d %s\n", r, msg);
        return r < 0;
    }
    fprintf(stderr, "banc <zsdic pack> <template banc> <actors.txt> <out banc>\nbanc --round <zsdic pack> <in banc> <out raw byml>\n");
    return 2;
}
#endif
