/* ((Survivors) the level editor's collision bake: on Save, the placed models whose collision is a shape with no body of
   its own (catalog.tsv collision 'shape': most Land_ scenery, which the game bakes into a map's static compound when the
   map is built, so a copy made at run time has none) are baked into the level's own collision tiles, read at the next
   load of the level (docs/level-editor.md, "Collision on Save"). A port of triforce-tools\survivors_tiles\editor\
   bake_level_collision.py, proven in play on the flat Death Mountain template (wiki level-editor.md).

   Its inputs are unpacked once by triforce-tools ...\editor\prep_collision.py, so this needs neither zstd's dictionary
   nor a Havok tag file reader (the formats are in that script's head):
     <home>\editor_templates\<zone>\collision\<Area>\<tile>.cbase   each template tile's ground mesh, in parts
     <home>\editor_thumbs\shapes.bin                                every such model's own collision sections
   For each tile with props in its square: the tile's ground sections, then each prop's sections turned (Rz Ry Rx, the
   editor's order), scaled and moved, their vertices quantised again and their Aabb8 boxes made again from the moved
   faces; written as the tile's hknpMeshShape tag file, its shape file and its part file (one ground shape at the
   tile's origin, place kinds 8 and 7), in a zstd frame of stored blocks (no dictionary, no encoder), to
   <level>\romfs\<the tile's romfs path>. Every tile is written, at one size and layout for all its bakes, with a tiny
   piece 100 m under and over its ground for a tall box: Play it writes the new bake over the loaded one (survivors_custom.c). */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

#define BQ 512.0   /* vertex units a metre */
#define BFMAX 3.40282e38f

typedef struct { uint8_t *p; size_t n, cap; } Buf;
static int b_room(Buf *b, size_t more) {
    if (b->n + more <= b->cap) return 1;
    size_t c = b->cap ? b->cap : 4096;
    while (c < b->n + more) c *= 2;
    uint8_t *q = (uint8_t *)realloc(b->p, c);
    if (!q) return 0;
    b->p = q, b->cap = c;
    return 1;
}
static void b_put(Buf *b, const void *s, size_t n) {
    if (n && b_room(b, n)) memcpy(b->p + b->n, s, n), b->n += n;
}
static void b_zero(Buf *b, size_t n) {
    if (b_room(b, n)) memset(b->p + b->n, 0, n), b->n += n;
}
static void b_align(Buf *b, size_t a) { if (b->n % a) b_zero(b, a - b->n % a); }
static void b_u32(Buf *b, uint32_t v) { b_put(b, &v, 4); }
static void b_be32(Buf *b, uint32_t v) {
    const uint8_t q[4] = {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
    b_put(b, q, 4);
}
static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static void wr32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void wrf(uint8_t *p, float v) { memcpy(p, &v, 4); }

typedef struct {
    uint32_t nbvh, nprims, nverts, nint;
    uint8_t head[0x40];
    const uint8_t *bvh, *prims, *verts, *inter;
    uint16_t *tags;          /* 2 a primitive */
    const uint8_t *leaf;     /* a node's children are faces */
    uint8_t *own[3];         /* a moved section's own bvh, verts, tags */
} BSec;

static const uint8_t *sec_read(const uint8_t *p, const uint8_t *end, BSec *s) {
    const uint8_t *start = p;
    memset(s, 0, sizeof *s);
    if (end - p < 16 + 0x40) return NULL;
    s->nbvh = rd32(p), s->nprims = rd32(p + 4), s->nverts = rd32(p + 8), s->nint = rd32(p + 12);
    p += 16;
    size_t need = 0x40 + 0x1c * (size_t)s->nbvh + 4 * (size_t)s->nprims + s->nverts + s->nint + 4 * (size_t)s->nprims + s->nbvh;
    if ((size_t)(end - p) < need) return NULL;
    memcpy(s->head, p, 0x40), p += 0x40;
    s->bvh = p, p += 0x1c * (size_t)s->nbvh;
    s->prims = p, p += 4 * (size_t)s->nprims;
    s->verts = p, p += s->nverts;
    s->inter = p, p += s->nint;
    s->tags = (uint16_t *)malloc(4 * (size_t)s->nprims + 2);
    if (s->tags) memcpy(s->tags, p, 4 * (size_t)s->nprims);
    s->own[2] = (uint8_t *)s->tags;
    p += 4 * (size_t)s->nprims;
    s->leaf = p, p += s->nbvh;
    while ((p - start) % 4) p++;
    return s->tags ? p : NULL;
}
static void sec_free(BSec *s) { for (int i = 0; i < 3; i++) free(s->own[i]), s->own[i] = NULL; }
static int32_t sec_off(const BSec *s, int a) { return (int32_t)rd32(s->head + 0x20 + 4 * a); }

/* the section turned by R, scaled by sc and moved to at (metres in the tile): bake_level_collision.moved */
typedef struct { const BSec *s; const double (*W)[3]; uint8_t *bvh; float scl[3]; int bo[3]; } Walk;
static void face_box(const BSec *s, const double (*W)[3], int f, double lo[3], double hi[3]) {
    for (int a = 0; a < 3; a++) lo[a] = 1e30, hi[a] = -1e30;
    for (int v = 0; v < 4; v++) {
        const double *w = W[s->prims[4 * f + v]];
        for (int a = 0; a < 3; a++) lo[a] = fmin(lo[a], w[a]), hi[a] = fmax(hi[a], w[a]);
    }
}
static int clamp255(double v) { return v < 0 ? 0 : v > 255 ? 255 : (int)v; }
static void walk_node(Walk *w, int k, double lo[3], double hi[3], int depth) {
    const BSec *s = w->s;
    for (int a = 0; a < 3; a++) lo[a] = 1e30, hi[a] = -1e30;
    if (k < 0 || (uint32_t)k >= s->nbvh || depth > 64) return;
    const uint8_t *u = s->bvh + 0x1c * k;
    for (int j = 0; j < 4; j++) {
        int live = 1;
        for (int a = 0; a < 3; a++) live &= u[8 * a + j] <= u[8 * a + 4 + j];
        if (!live) continue;
        int c = u[24 + j];
        double cl[3], ch[3];
        if (s->leaf[k]) {
            if ((uint32_t)c >= s->nprims) continue;
            face_box(s, w->W, c, cl, ch);
        } else walk_node(w, c, cl, ch, depth + 1);
        for (int a = 0; a < 3; a++) {
            w->bvh[0x1c * k + 8 * a + j] = (uint8_t)clamp255(floor(cl[a] / w->scl[a]) - w->bo[a]);
            w->bvh[0x1c * k + 8 * a + 4 + j] = (uint8_t)clamp255(ceil(ch[a] / w->scl[a]) - w->bo[a]);
            lo[a] = fmin(lo[a], cl[a]), hi[a] = fmax(hi[a], ch[a]);
        }
    }
}
static int sec_moved(const BSec *s, const double R[3][3], double sc, const double at[3], BSec *o) {
    int nv = 0;
    for (uint32_t i = 0; i < 4 * s->nprims; i++) if (s->prims[i] + 1 > nv) nv = s->prims[i] + 1;
    if (nv == 0 || (size_t)nv * 6 > s->nverts) return 0;
    double (*W)[3] = (double (*)[3])malloc(sizeof(double[3]) * nv);
    if (!W) return 0;
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int i = 0; i < nv; i++) {
        uint16_t q[3];
        memcpy(q, s->verts + 6 * i, 6);
        double p[3];
        for (int a = 0; a < 3; a++) p[a] = (sec_off(s, a) + (double)q[a]) / BQ * sc;
        for (int a = 0; a < 3; a++) {
            W[i][a] = R[a][0] * p[0] + R[a][1] * p[1] + R[a][2] * p[2] + at[a];
            lo[a] = fmin(lo[a], W[i][a]), hi[a] = fmax(hi[a], W[i][a]);
        }
    }
    *o = *s;
    memset(o->own, 0, sizeof o->own);
    int32_t off[3];
    for (int a = 0; a < 3; a++) off[a] = (int32_t)floor(lo[a] * BQ) - 2;
    uint8_t *verts = (uint8_t *)malloc(6 * (size_t)nv);
    uint8_t *bvh = (uint8_t *)malloc(0x1c * (size_t)s->nbvh + 1);
    uint16_t *tags = (uint16_t *)malloc(4 * (size_t)s->nprims + 2);
    o->own[0] = bvh, o->own[1] = verts, o->own[2] = (uint8_t *)tags;
    int ok = verts && bvh && tags;
    for (int i = 0; ok && i < nv; i++)
        for (int a = 0; a < 3; a++) {
            long v = lround(W[i][a] * BQ) - off[a];
            if (v < 0 || v > 65535) ok = 0;   /* (over 128 m in one section: not taken) */
            else { uint16_t q = (uint16_t)v; memcpy(verts + 6 * i + 2 * a, &q, 2); }
        }
    for (uint32_t f = 0; ok && f < s->nprims; f++) {
        const uint8_t *q = s->prims + 4 * f;
        const int tri[2][3] = {{q[0], q[1], q[2]}, {q[0], q[2], q[3]}};
        for (int t = 0; t < 2; t++) {
            const double *a0 = W[tri[t][0]], *a1 = W[tri[t][1]], *a2 = W[tri[t][2]];
            double e1[3] = {a1[0] - a0[0], a1[1] - a0[1], a1[2] - a0[2]}, e2[3] = {a2[0] - a0[0], a2[1] - a0[1], a2[2] - a0[2]};
            double n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
            double len = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) + 1e-12;
            tags[2 * f + t] = n[1] / len > 0.5 ? 1 : 2;
        }
    }
    Walk w = {s, (const double (*)[3])W, bvh, {0}, {0}};
    for (int a = 0; ok && a < 3; a++) {
        float e = (float)fmax(fmax((hi[a] - lo[a] + 2) / 250.0, (fabs(hi[a]) + 2) / 32000.0), fmax((fabs(lo[a]) + 2) / 32000.0, 1e-3));
        w.scl[a] = e;
        w.bo[a] = (int)floor((lo[a] - 1) / e) - 1;
        if (w.bo[a] < -32768 || w.bo[a] > 32767 - 255 || ceil((hi[a] + 1) / e) - w.bo[a] > 255) ok = 0;
    }
    if (ok) {
        memcpy(bvh, s->bvh, 0x1c * (size_t)s->nbvh);
        double rl[3], rh[3];
        walk_node(&w, 0, rl, rh, 0);
        for (int a = 0; a < 3; a++) {
            wrf(o->head + 0x2c + 4 * a, w.scl[a]);
            int16_t b = (int16_t)w.bo[a];
            memcpy(o->head + 0x38 + 2 * a, &b, 2);
            wr32(o->head + 0x20 + 4 * a, (uint32_t)off[a]);
        }
        o->bvh = bvh, o->verts = verts, o->nverts = 6 * (uint32_t)nv, o->tags = tags;
    }
    free(W);
    if (!ok) sec_free(o);
    return ok;
}

/* the tile's ground mesh, as prep_collision.py unpacked it */
typedef struct {
    uint8_t *file;
    float org[3];
    char rel[260];
    const uint8_t *dhead, *shape_hdr, *mats, *layers, *sdkv, *type, *mesh;
    uint32_t ndhead, nshape_hdr, nmats, nlayers, nsdkv, ntype, nmesh;
    uint32_t ti[7], fl[7];
    BSec *secs;
    int nsec, cap;
    size_t nfile;
} Base;
enum { T_MESH, T_TAGS, T_NODE, T_SEC, T_BVH, T_PRIM, T_U8 };

static uint8_t *bake_read(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = len > 0 ? (uint8_t *)malloc((size_t)len) : NULL;
    if (b && fread(b, 1, (size_t)len, f) != (size_t)len) free(b), b = NULL;
    fclose(f);
    if (b) *n = (size_t)len;
    return b;
}
static int base_blob(const uint8_t **p, const uint8_t *end, const uint8_t **out, uint32_t *n) {
    if (end - *p < 4) return 0;
    *n = rd32(*p), *p += 4;
    if ((size_t)(end - *p) < *n) return 0;
    *out = *p, *p += *n;
    return 1;
}
static void base_free(Base *b) {
    for (int i = 0; i < b->nsec; i++) sec_free(&b->secs[i]);
    free(b->secs), free(b->file);
    memset(b, 0, sizeof *b);
}
static int base_load(const char *path, Base *b) {
    memset(b, 0, sizeof *b);
    size_t n = 0;
    if (!(b->file = bake_read(path, &n)) || n < 24 || memcmp(b->file, "CBAS", 4) || rd32(b->file + 4) != 1) return base_free(b), 0;
    const uint8_t *p = b->file + 8, *end = b->file + n, *rel;
    uint32_t nrel;
    memcpy(b->org, p, 12), p += 12;
    b->nfile = n;
    if (!base_blob(&p, end, &rel, &nrel) || nrel >= sizeof b->rel) return base_free(b), 0;
    memcpy(b->rel, rel, nrel), b->rel[nrel] = 0;
    if (!base_blob(&p, end, &b->dhead, &b->ndhead) || !base_blob(&p, end, &b->shape_hdr, &b->nshape_hdr) ||
        !base_blob(&p, end, &b->mats, &b->nmats) || !base_blob(&p, end, &b->layers, &b->nlayers) ||
        !base_blob(&p, end, &b->sdkv, &b->nsdkv) || !base_blob(&p, end, &b->type, &b->ntype) ||
        !base_blob(&p, end, &b->mesh, &b->nmesh) || b->nmesh != 0xa0 || b->nshape_hdr != 0x30 || end - p < 60)
        return base_free(b), 0;
    for (int t = 0; t < 7; t++) b->ti[t] = rd32(p), b->fl[t] = rd32(p + 4), p += 8;
    int ns = (int)rd32(p);
    p += 4;
    b->cap = ns + 64;
    if (!(b->secs = (BSec *)calloc((size_t)b->cap, sizeof(BSec)))) return base_free(b), 0;
    for (int i = 0; i < ns; i++, b->nsec++)
        if (!(p = sec_read(p, end, &b->secs[i]))) return base_free(b), 0;
    return 1;
}
static int base_add(Base *b, const BSec *s) {
    if (b->nsec == b->cap) {
        BSec *q = (BSec *)realloc(b->secs, sizeof(BSec) * (size_t)(b->cap * 2));
        if (!q) return 0;
        b->secs = q, b->cap *= 2;
    }
    b->secs[b->nsec++] = *s;
    return 1;
}

/* make_collision.build_tree: a 4-wide hkcdSimdTree over the sections' boxes; node 0 empty, node 1 the root */
typedef struct { int leaf, parent, depth, leaves, nk, kid[4]; float box[4][6]; } TNode;
typedef struct { TNode *n; int count, cap; const float (*box)[6]; } Tree;
static void sort_axis(int *ids, int n, const float (*box)[6], int axis) {   /* stable, as Python's sorted (a node's sections) */
    for (int i = 1; i < n; i++) {
        int id = ids[i], j = i;
        float k = box[id][axis] + box[id][axis + 3];
        while (j > 0 && box[ids[j - 1]][axis] + box[ids[j - 1]][axis + 3] > k) ids[j] = ids[j - 1], j--;
        ids[j] = id;
    }
}
static void box_union(float *u, const float *b) {
    for (int a = 0; a < 3; a++) u[a] = fminf(u[a], b[a]), u[a + 3] = fmaxf(u[a + 3], b[a + 3]);
}
static int tree_make(Tree *t, int *ids, int n, int parent, float out[6], int *depth, int *leaves) {
    if (t->count == t->cap) {
        TNode *q = (TNode *)realloc(t->n, sizeof(TNode) * (size_t)(t->cap * 2));
        if (!q) return -1;
        t->n = q, t->cap *= 2;
    }
    int k = t->count++;
    TNode nd;
    memset(&nd, 0, sizeof nd);
    nd.parent = parent;
    float u[6] = {BFMAX, BFMAX, BFMAX, -BFMAX, -BFMAX, -BFMAX};
    for (int i = 0; i < n; i++) box_union(u, t->box[ids[i]]);
    if (n <= 4) {
        nd.leaf = 1, nd.depth = 1, nd.leaves = n, nd.nk = n;
        for (int i = 0; i < n; i++) nd.kid[i] = ids[i], memcpy(nd.box[i], t->box[ids[i]], sizeof nd.box[i]);
    } else {
        sort_axis(ids, n, t->box, u[3] - u[0] >= u[5] - u[2] ? 0 : 2);
        for (int g = 0; g < 4; g++) {
            int a = n * g / 4, z = n * (g + 1) / 4, d = 0, lv = 0;
            if (z <= a) continue;
            float cb[6];
            int c = tree_make(t, ids + a, z - a, k, cb, &d, &lv);
            if (c < 0) return -1;
            nd.kid[nd.nk] = c, memcpy(nd.box[nd.nk], cb, sizeof cb), nd.nk++;
            if (d > nd.depth) nd.depth = d;
            nd.leaves += lv;
        }
        nd.depth += 1;
    }
    t->n[k] = nd;
    memcpy(out, u, sizeof u), *depth = nd.depth, *leaves = nd.leaves;
    return k;
}
static int tree_write(Buf *o, const float (*box)[6], int n) {
    Tree t = {(TNode *)malloc(sizeof(TNode) * 64), 1, 64, box};
    int *ids = (int *)malloc(sizeof(int) * (size_t)(n ? n : 1));
    if (!t.n || !ids) return free(t.n), free(ids), -1;
    for (int i = 0; i < n; i++) ids[i] = i;
    float u[6];
    int d, lv;
    if (tree_make(&t, ids, n, 0, u, &d, &lv) < 0) return free(t.n), free(ids), -1;
    for (int k = 0; k < t.count; k++) {
        float b[6][4];
        uint32_t data[4];
        for (int j = 0; j < 4; j++) b[0][j] = b[2][j] = b[4][j] = BFMAX, b[1][j] = b[3][j] = b[5][j] = -BFMAX;
        if (k == 0) {
            memset(data, 0, sizeof data);
            b_put(o, b, sizeof b), b_put(o, data, sizeof data), b_zero(o, 16);
            continue;
        }
        const TNode *nd = &t.n[k];
        for (int j = 0; j < 4; j++) data[j] = nd->leaf ? 0xffffffffu : 0;
        for (int j = 0; j < nd->nk; j++) {
            for (int a = 0; a < 3; a++) b[2 * a][j] = nd->box[j][a], b[2 * a + 1][j] = nd->box[j][a + 3];
            data[j] = (uint32_t)nd->kid[j];
        }
        const uint8_t flags[8] = {0, 0, 0, 0, (uint8_t)nd->leaf, (uint8_t)nd->depth, 0, 0};
        b_put(o, b, sizeof b), b_put(o, data, sizeof data), b_put(o, flags, 8);
        b_u32(o, (uint32_t)nd->parent), b_u32(o, (uint32_t)nd->leaves);
    }
    int count = t.count;
    free(t.n), free(ids);
    return count;
}

/* make_collision.write_tagfile, shape_file and part_file */
typedef struct { uint32_t ti, at, cnt; } Item;
static uint32_t put_item(Buf *data, Item *items, int *ni, const Base *b, int type, const void *blob, size_t n, uint32_t cnt) {
    b_align(data, 16);
    uint32_t at = (uint32_t)data->n;
    b_put(data, blob, n);
    items[(*ni)++] = (Item){b->ti[type] | (b->fl[type] << 24), at, cnt};
    return at;
}
static void chunk(Buf *o, const char *tag, const Buf *payload, int leaf) {
    b_be32(o, (uint32_t)(payload->n + 8) | (leaf ? 0x40000000u : 0));
    b_put(o, tag, 4), b_put(o, payload->p, payload->n);
}
static int tagfile(const Base *b, Buf *out) {
    int n = b->nsec, ok = 1;
    int keybits = 9 + (n <= 2 ? 1 : (int)ceil(log2((double)n)));
    Buf runs = {0};
    int nruns = 0, last = -1;
    float (*box)[6] = (float (*)[6])malloc(sizeof(float[6]) * (size_t)n);
    if (!box) return 0;
    for (int j = 0; j < n; j++) {
        const BSec *s = &b->secs[j];
        for (uint32_t p = 0; p < s->nprims; p++)
            for (int t = 0; t < (s->prims[4 * p + 2] != s->prims[4 * p + 3] ? 2 : 1); t++) {
                int tag = s->tags[2 * p + t];
                if (tag != last) b_u32(&runs, ((uint32_t)j << 9) | (p << 1) | (uint32_t)t), b_u32(&runs, (uint32_t)tag), nruns++, last = tag;
            }
        float *u = box[j];
        u[0] = u[1] = u[2] = BFMAX, u[3] = u[4] = u[5] = -BFMAX;
        for (uint32_t v = 0; v + 6 <= s->nverts; v += 6) {
            uint16_t q[3];
            memcpy(q, s->verts + v, 6);
            for (int a = 0; a < 3; a++) {
                float m = (float)((sec_off(s, a) + (double)q[a]) / BQ);
                u[a] = fminf(u[a], m), u[a + 3] = fmaxf(u[a + 3], m);
            }
        }
    }
    b_u32(&runs, ((uint32_t)n << 9) | 510), b_u32(&runs, 0xffff), nruns++;
    Buf tree = {0}, data = {0};
    int nnodes = tree_write(&tree, (const float (*)[6])box, n);
    free(box);
    Item *items = (Item *)malloc(sizeof(Item) * (size_t)(8 + 4 * n));
    uint32_t *at = (uint32_t *)malloc(sizeof(uint32_t) * 4 * (size_t)n), *cnt = (uint32_t *)malloc(sizeof(uint32_t) * 4 * (size_t)n);
    if (nnodes < 0 || !items || !at || !cnt) ok = 0;
    if (ok) {
        int ni = 0;
        items[ni++] = (Item){0, 0, 0};
        uint8_t zero[0xa0] = {0};
        uint32_t mesh_at = put_item(&data, items, &ni, b, T_MESH, zero, 0xa0, 1);
        uint32_t tags_at = put_item(&data, items, &ni, b, T_TAGS, runs.p, runs.n, (uint32_t)nruns);
        uint32_t nodes_at = put_item(&data, items, &ni, b, T_NODE, tree.p, tree.n, (uint32_t)nnodes);
        Buf secz = {0};
        b_zero(&secz, 0x40 * (size_t)n);
        uint32_t secs_at = put_item(&data, items, &ni, b, T_SEC, secz.p, secz.n, (uint32_t)n);
        free(secz.p);
        for (int f = 0; f < 4; f++)
            for (int j = 0; j < n; j++) {
                const BSec *s = &b->secs[j];
                const void *blob = f == 0 ? (const void *)s->bvh : f == 1 ? (const void *)s->prims : f == 2 ? (const void *)s->verts : (const void *)s->inter;
                size_t len = f == 0 ? 0x1c * (size_t)s->nbvh : f == 1 ? 4 * (size_t)s->nprims : f == 2 ? s->nverts : s->nint;
                uint32_t c = f == 0 ? s->nbvh : f == 1 ? s->nprims : (uint32_t)len;
                at[4 * j + f] = put_item(&data, items, &ni, b, f == 0 ? T_BVH : f == 1 ? T_PRIM : T_U8, blob, len, c), cnt[4 * j + f] = c;
            }
        for (int j = 0; j < n; j++) {
            uint8_t h[0x40];
            memcpy(h, b->secs[j].head, 0x40);
            uint32_t s0 = secs_at + 0x40 * (uint32_t)j;
            for (int f = 0; f < 4; f++) {
                int32_t rel = cnt[4 * j + f] ? (int32_t)(at[4 * j + f] - (s0 + 8 * f)) : 0;
                wr32(h + 8 * f, (uint32_t)rel), wr32(h + 8 * f + 4, cnt[4 * j + f]);
            }
            memcpy(data.p + s0, h, 0x40);
        }
        uint8_t m[0xa0];
        memcpy(m, b->mesh, 0xa0);
        m[0x1c] = (uint8_t)keybits;
        wr32(m + 0x60, tags_at - (mesh_at + 0x60)), wr32(m + 0x64, (uint32_t)nruns);
        int64_t q = (int64_t)nodes_at - (mesh_at + 0x68);
        memcpy(m + 0x68, &q, 8), wr32(m + 0x70, (uint32_t)nnodes), wr32(m + 0x74, 0);
        wr32(m + 0x88, secs_at - (mesh_at + 0x88)), wr32(m + 0x8c, (uint32_t)n);
        memcpy(data.p + mesh_at, m, 0xa0);
        b_align(&data, 16);
        Buf item = {0}, itemc = {0}, indx = {0}, body = {0};
        for (int i = 0; i < ni; i++) b_u32(&item, items[i].ti), b_u32(&item, items[i].at), b_u32(&item, items[i].cnt);
        chunk(&itemc, "ITEM", &item, 1);
        b_put(&body, b->sdkv, b->nsdkv);
        chunk(&body, "DATA", &data, 1);
        b_put(&body, b->type, b->ntype);
        chunk(&indx, "INDX", &itemc, 0);
        b_put(&body, indx.p, indx.n);
        chunk(out, "TAG0", &body, 0);
        free(item.p), free(itemc.p), free(indx.p), free(body.p);
        ok = out->n > 0;
    }
    free(runs.p), free(tree.p), free(data.p), free(items), free(at), free(cnt);
    return ok;
}
static size_t offs_room(const Base *b) { return b->ndhead; }
static int part_file(const Base *b, const Buf *tf, Buf *out) {
    Buf sh = {0};   /* shape_file */
    const size_t room = (b->nfile + 0x20ffff) & ~(size_t)0xffff;   // from the template alone: every bake of a tile the same size (survivors_custom.c live_collision)
    size_t ntf = (tf->n + 15) & ~(size_t)15;
    if (ntf < room) ntf = room;
    uint8_t hdr[0x30];
    memcpy(hdr, b->shape_hdr, 0x30);
    uint32_t o1 = 0x30 + (uint32_t)ntf, o2 = o1 + b->nmats, o3 = o2 + b->nlayers;
    const uint32_t offs4[4] = {0x30, o1, o2, o3}, sizes4[4] = {(uint32_t)ntf, b->nmats, b->nlayers, 0};
    memcpy(hdr + 0xc, offs4, 16), memcpy(hdr + 0x1c, sizes4, 16);
    b_put(&sh, hdr, 0x30), b_put(&sh, tf->p, tf->n), b_zero(&sh, ntf - tf->n), b_put(&sh, b->mats, b->nmats), b_put(&sh, b->layers, b->nlayers);
    b_align(&sh, 16);
    const uint8_t *d = b->dhead;
    int n = d[0xb];
    uint32_t offs[256], sizes[256] = {0}, noffs[256] = {0};
    if (n < 15 || 0xc + 8 * (size_t)n > offs_room(b)) return free(sh.p), 0;
    memcpy(offs, d + 0xc, 4 * (size_t)n);
    if (offs[11] + 0x2c > b->ndhead) return free(sh.p), 0;
    memcpy(sizes, d + 0xc + 4 * n, 4 * (size_t)n);
    Buf places = {0};
    for (int kind = 8; kind >= 7; kind--) {
        uint8_t e[0x2c];
        memcpy(e, d + offs[11], 0x2c);
        memcpy(e + 0x18, b->org, 12), wr32(e + 0x24, (uint32_t)kind);
        b_put(&places, e, 0x2c);
    }
    b_align(&places, 16);
    uint32_t nsizes[256] = {0};
    for (int k = 0; k < 11; k++) noffs[k] = offs[k], nsizes[k] = sizes[k];
    noffs[11] = offs[11], nsizes[11] = (uint32_t)places.n;
    uint32_t at = offs[11] + (uint32_t)places.n;
    for (int k = 0; k < 2; k++) noffs[12 + k] = at, nsizes[12 + k] = (uint32_t)sh.n, at += (uint32_t)sh.n;
    noffs[14] = at;
    b_put(out, d, offs[11]);
    memcpy(out->p + 0xc, noffs, 4 * (size_t)n), memcpy(out->p + 0xc + 4 * n, nsizes, 4 * (size_t)n);
    b_put(out, places.p, places.n), b_put(out, sh.p, sh.n), b_put(out, sh.p, sh.n);
    free(sh.p), free(places.p);
    return 1;
}
/* a zstd frame of stored blocks: single segment, the content size in 8 bytes, no dictionary id, no checksum */
static void zstd_stored(const Buf *in, Buf *out) {
    const uint8_t head[5] = {0x28, 0xb5, 0x2f, 0xfd, 0xe0};
    uint64_t n = in->n;
    b_put(out, head, 5), b_put(out, &n, 8);
    size_t at = 0;
    do {
        size_t len = in->n - at > 131072 ? 131072 : in->n - at;
        uint32_t bh = (uint32_t)(len << 3) | (at + len == in->n ? 1u : 0u);   /* type 0: stored */
        const uint8_t q[3] = {(uint8_t)bh, (uint8_t)(bh >> 8), (uint8_t)(bh >> 16)};
        b_put(out, q, 3), b_put(out, in->p + at, len);
        at += len;
    } while (at < in->n);
}

static void make_dirs(char *path) {   /* every folder of the file's path */
    for (char *p = path + 3; *p; p++)
        if (*p == '\\' || *p == '/') {
            char c = *p;
            *p = 0;
#ifdef _WIN32
            CreateDirectoryA(path, NULL);
#else
            mkdir(path, 0755);
#endif
            *p = c;
        }
}

#include "survivors_bake_ground.inc"

static char bake_tiles[64][900];   // the last bake's tile files
static int bake_ntiles;
const char *survivors_bake_tile(int i) { return i >= 0 && i < bake_ntiles ? bake_tiles[i] : NULL; }

typedef struct { char name[96]; uint32_t at, len; } ShapeIdx;
typedef struct { char name[96]; double pos[3], rot[3], scale; int shape; } BakeProp;

/* level_romfs: <level>\romfs; base_dir: <home>\editor_templates\<zone>\collision\<Area>. Returns the tiles written
   (0: none had props), -1 when the inputs are missing; msg says what was done. */
int survivors_bake_collision(const char *base_dir, const char *shapes_path, const char *actors_path, const char *level_romfs,
                             char *msg, int msgn) {
    snprintf(msg, (size_t)msgn, "collision: nothing baked");
    bake_ntiles = 0;
    FILE *f = fopen(shapes_path, "rb");
    if (!f) return snprintf(msg, (size_t)msgn, "collision: no %s (triforce-tools prep_collision.py)", shapes_path), -1;
    uint8_t h[12];
    ShapeIdx *idx = NULL;
    int nidx = 0;
    if (fread(h, 1, 12, f) == 12 && !memcmp(h, "SHPS", 4) && rd32(h + 4) == 1) {
        nidx = (int)rd32(h + 8);
        idx = (ShapeIdx *)calloc((size_t)(nidx ? nidx : 1), sizeof *idx);
        for (int i = 0; idx && i < nidx; i++) {
            int len = fgetc(f);
            if (len < 0 || len >= 96 || fread(idx[i].name, 1, (size_t)len, f) != (size_t)len || fread(&idx[i].at, 4, 1, f) != 1) { nidx = i; break; }
        }
        fseek(f, 0, SEEK_END);
        long end = ftell(f);
        for (int i = 0; idx && i < nidx; i++) idx[i].len = (i + 1 < nidx ? idx[i + 1].at : (uint32_t)end) - idx[i].at;
    }
    if (!idx) return fclose(f), snprintf(msg, (size_t)msgn, "collision: %s not read", shapes_path), -1;
    /* the props with a shape */
    BakeProp *props = NULL;
    int np = 0, cap = 0;
    GrEdits ge;
    ground_edits_load(&ge, base_dir, level_romfs);
    FILE *a = fopen(actors_path, "r");
    char line[512];
    while (a && fgets(line, sizeof line, a)) {
        BakeProp p;
        memset(&p, 0, sizeof p);
        if (line[0] == '#' || sscanf(line, "%95s %lf %lf %lf %lf %lf %lf %lf", p.name, &p.pos[0], &p.pos[1], &p.pos[2], &p.rot[0], &p.rot[1],
                                     &p.rot[2], &p.scale) != 8) continue;
        p.shape = -1;
        if (ground_soft(&ge, p.name, p.pos)) continue;
        for (int i = 0; i < nidx; i++) if (!strcmp(idx[i].name, p.name)) { p.shape = i; break; }
        if (p.shape < 0) continue;
        if (np == cap) {
            BakeProp *q = (BakeProp *)realloc(props, sizeof *props * (size_t)(cap = cap ? cap * 2 : 64));
            if (!q) break;
            props = q;
        }
        props[np++] = p;
    }
    if (a) fclose(a);
    /* the tiles: their origins give the tile size */
    char names[64][260];
    int nt = 0;
#ifdef _WIN32
    char pat[600];
    snprintf(pat, sizeof pat, "%s\\*.cbase", base_dir);
    WIN32_FIND_DATAA fd;
    HANDLE fh = FindFirstFileA(pat, &fd);
    if (fh != INVALID_HANDLE_VALUE) {
        do if (nt < 64) snprintf(names[nt++], 260, "%s", fd.cFileName);
        while (FindNextFileA(fh, &fd));
        FindClose(fh);
    }
#else
    DIR *dd = opendir(base_dir);
    for (struct dirent *e; dd && (e = readdir(dd));) {
        size_t l = strlen(e->d_name);
        if (l > 6 && !strcmp(e->d_name + l - 6, ".cbase") && nt < 64) snprintf(names[nt++], 260, "%s", e->d_name);
    }
    if (dd) closedir(dd);
#endif
    if (!nt) {
        free(idx), free(props), fclose(f), ground_edits_free(&ge);
        return snprintf(msg, (size_t)msgn, "collision: no tiles in %s (prep_collision.py)", base_dir), -1;
    }
    float ox[64];
    int nox = 0;
    for (int t = 0; t < nt; t++) {   /* (only the origin: the first 20 bytes) */
        char path[900];
        snprintf(path, sizeof path, "%s/%s", base_dir, names[t]);
        FILE *bf = fopen(path, "rb");
        uint8_t q[20];
        if (bf && fread(q, 1, 20, bf) == 20) {
            float x;
            memcpy(&x, q + 8, 4);
            int seen = 0;
            for (int i = 0; i < nox; i++) seen |= fabsf(ox[i] - x) < 0.01f;
            if (!seen) ox[nox++] = x;
        }
        if (bf) fclose(bf);
    }
    float size = 1e9f;
    for (int i = 0; i < nox; i++)
        for (int j = 0; j < nox; j++) if (ox[j] > ox[i] + 0.01f && ox[j] - ox[i] < size) size = ox[j] - ox[i];
    if (size > 1e8f) size = 281.25f;
    int written = 0, added = 0, baked = 0, dropped = 0;
    uint8_t *pin = nidx ? (uint8_t *)malloc(idx[0].len + 1) : NULL;   // the tall box's pieces: a model's section (a ground section's tree needs gr_section's mould)
    BSec pin_sec;
    const int pin_ok = pin && idx[0].len > 4 && !fseek(f, (long)idx[0].at, SEEK_SET) && fread(pin, 1, idx[0].len, f) == idx[0].len &&
                       rd32(pin) > 0 && sec_read(pin + 4, pin + idx[0].len, &pin_sec) != NULL;
    for (int t = 0; t < nt; t++) {
        char path[900];
        snprintf(path, sizeof path, "%s/%s", base_dir, names[t]);
        Base b;
        if (!base_load(path, &b)) continue;
        double ylo = 1e30, yhi = -1e30;
        for (int i = 0; i < b.nsec; i++)
            for (uint32_t v = 0; v + 6 <= b.secs[i].nverts; v += 6) {
                uint16_t q;
                memcpy(&q, b.secs[i].verts + v + 2, 2);
                const double y = (sec_off(&b.secs[i], 1) + (double)q) / BQ;
                ylo = fmin(ylo, y), yhi = fmax(yhi, y);
            }
        ground_sections(&b, &ge);
        char out[900];
        snprintf(out, sizeof out, "%s/%s", level_romfs, b.rel);
        int mine = 0, nrec = 0;
        uint8_t **recs = (uint8_t **)calloc((size_t)(np ? np : 1), sizeof *recs);   /* (the moved sections' primitives point into these) */
        for (int i = 0; recs && i < np; i++) {
            const BakeProp *p = &props[i];
            if (!(p->pos[0] >= b.org[0] && p->pos[0] < b.org[0] + size && p->pos[2] >= b.org[2] && p->pos[2] < b.org[2] + size)) continue;
            mine++;
            const ShapeIdx *s = &idx[p->shape];
            uint8_t *rec = (uint8_t *)malloc(s->len + 1);
            if (!rec || fseek(f, (long)s->at, SEEK_SET) || fread(rec, 1, s->len, f) != s->len) { free(rec); continue; }
            recs[nrec++] = rec;
            double cx = cos(p->rot[0]), sx = sin(p->rot[0]), cy = cos(p->rot[1]), sy = sin(p->rot[1]), cz = cos(p->rot[2]), sz = sin(p->rot[2]);
            /* Rz Ry Rx */
            const double R[3][3] = {{cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx},
                                    {sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx},
                                    {-sy, cy * sx, cy * cx}};
            const double at[3] = {p->pos[0] - b.org[0], p->pos[1], p->pos[2] - b.org[2]};
            const uint8_t *q = rec + 4, *end = rec + s->len;
            uint32_t ns = rd32(rec);
            for (uint32_t k = 0; k < ns && q; k++) {
                BSec src, m;
                if (!(q = sec_read(q, end, &src))) break;
                if (sec_moved(&src, R, p->scale > 0 ? p->scale : 1.0, at, &m)) {
                    if (base_add(&b, &m)) added++;
                    else sec_free(&m), dropped++;
                } else dropped++;
                sec_free(&src);
            }
        }
        static const double I[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        for (int e = 0; pin_ok && ylo <= yhi && e < 2; e++) {   // a model's section at 1/1000 size 100 m under and over the template's ground: the body's box, made once at load, takes in later heights
            const double at[3] = {1, e ? yhi + 100 : ylo - 100, 1};
            BSec m;
            if (sec_moved(&pin_sec, I, 0.001, at, &m) && !base_add(&b, &m)) sec_free(&m);
        }
        Buf tf = {0}, part = {0}, zs = {0};
        if (tagfile(&b, &tf) && part_file(&b, &tf, &part)) {
            zstd_stored(&part, &zs);
            make_dirs(out);
            FILE *o = fopen(out, "wb");
            if (o && fwrite(zs.p, 1, zs.n, o) == zs.n) {
                written++, baked += mine;
                if (bake_ntiles < 64) snprintf(bake_tiles[bake_ntiles++], sizeof bake_tiles[0], "%s", out);
            }
            if (o) fclose(o);
        }
        free(tf.p), free(part.p), free(zs.p);
        base_free(&b);
        for (int i = 0; i < nrec; i++) free(recs[i]);
        free(recs);
    }
    if (pin_ok) sec_free(&pin_sec);
    free(pin), free(idx), free(props), fclose(f);
    snprintf(msg, (size_t)msgn, "collision: %d models baked into %d tiles (%d sections, %d not taken)", baked, written, added, dropped);
    ground_note(&ge, msg, msgn);
    ground_edits_free(&ge);
    return written;
}

/* ---- the ground foliage: the Foliage tool's layer (edits\foliage.bin) as the scene's flnt files ----
   foliage.bin 2: 'FOLG' 2, w, h, corner x z, cell (2 m), 4 planes of w x h bytes (Grass, Moss, Stones, Undergrowth: 0 none
   .. 255 full), then the ground's height at each of the (w+1) x (h+1) cell corners by a painted cell, then 'FSZ2' and
   each kind's size range in %, lo and hi as u16 (survivors_editor.c; fol_cell.h fol_size_byte), then 'DRWN', corner x z,
   step (fol_cell.h FOL_DRAWN_STEP), w h (u32) and the ground at the game's drawn mesh corners by painted cells (else 0),
   then 'FSZC' and a kind's cells' size lo, then size hi, in FOL_SIZE_STEP % (0: the FSZ2 range).
   <zone>\foliage.fprep (prep_collision.py): the scene's names, its ResFoliageScene (every kind off) and, a kind, where its
   IsEnable switch is, the real file's head and real instances' look bytes. Written (wiki terrain.md, version 4): a kind
   kind the scene can switch on always gets <Scene>.<Scene>.<Kind>.flnt.zs, a reserve over the level's square (its ground
   table's, 250 m: at most 64 x 64 cells of 4 m) so that the editor can paint it live (survivors_editor.c fol_live_*):
   the cells listed z, then x, then layer (FOL_LAYERS: Turf and Moss 4, the 16384 their raised lists take; Stone and
   Undergrowth 1, the game's 4096), each listing FOL_MAX x 16 / layers instances at random in its cell with a real
   instance's 9 look bytes; a cell's y byte 0 (500 m under the ground) is a layer off, else the cell's 4 m band and each
   instance's y byte its ground less 5 cm. A layer is on where the 4 m cell's mean thickness x layers / 255 > layer +
   0.3. The order breaks the file's z, y, x sort once some cells are off: the game draws it so (seen 2026-12-16, wiki
   level-editor.md). Every kind written is switched on. */
static const char *const fol_kind_names[4] = {"Turf", "Moss", "Stone", "Undergrowth4"};
static const float FOL_MAX[4] = {16.0f, 16.0f, 16.0f, 16.0f};   /* instances a m2 at full density: 256 a 4 m cell, a real listing's most */
static const int FOL_LAYERS[4] = {4, 4, 1, 1};
#include "fol_cell.h"
/* the ground's height under (x, z) from foliage.bin 2's corner heights (0 where none was kept), and its thickness there */
static int fol_bin_height(const float *hy, uint32_t w, uint32_t h, float x0, float z0, float cell, double x, double z, double *y) {
    const double fx = (x - x0) / cell, fz = (z - z0) / cell;
    const long cx = (long)floor(fx), cz = (long)floor(fz);
    if (!hy || cx < 0 || cz < 0 || cx >= (long)w || cz >= (long)h) return 0;
    const double tx = fx - cx, tz = fz - cz;
    const float c[4] = {hy[(size_t)cz * (w + 1) + cx], hy[(size_t)cz * (w + 1) + cx + 1], hy[(size_t)(cz + 1) * (w + 1) + cx],
                        hy[(size_t)(cz + 1) * (w + 1) + cx + 1]};
    if (c[0] != 0 && c[1] != 0 && c[2] != 0 && c[3] != 0)
        return *y = c[0] * (1 - tx) * (1 - tz) + c[1] * tx * (1 - tz) + c[2] * (1 - tx) * tz + c[3] * tx * tz, 1;
    double sum = 0;
    int n = 0;
    for (int i = 0; i < 4; i++) if (c[i] != 0) sum += c[i], n++;
    return n ? (*y = sum / n, 1) : 0;
}
typedef struct { const float *hy; uint32_t w, h; float x0, z0, cell; const float *dy; uint32_t dw, dh; float dx0, dz0; } FolBinGround;
static int fol_bin_ground(void *ctx, double x, double z, double *y) {
    const FolBinGround *g = (const FolBinGround *)ctx;
    return fol_drawn_height(g->dy, g->dw, g->dh, g->dx0, g->dz0, x, z, y) || fol_bin_height(g->hy, g->w, g->h, g->x0, g->z0, g->cell, x, z, y);
}
static uint32_t fol_rng(uint32_t *s) { *s ^= *s << 13, *s ^= *s >> 17, *s ^= *s << 5; return *s; }
static double fol_unit(uint32_t *s) { return (fol_rng(s) >> 8) / 16777216.0; }

int survivors_bake_foliage(const char *fprep_path, const char *foliage_path, const char *level_romfs, float sq_x0, float sq_z0, float sq_size,
                           char *msg, int msgn) {
    snprintf(msg, (size_t)msgn, "foliage: none painted");
    if (!(sq_size > 0)) return snprintf(msg, (size_t)msgn, "foliage: no ground table square"), -1;
    size_t np = 0, nf = 0;
    uint8_t *prep = bake_read(fprep_path, &np);
    if (!prep || np < 8 || memcmp(prep, "FPRP", 4) || rd32(prep + 4) != 1) {
        free(prep);
        return snprintf(msg, (size_t)msgn, "foliage: no %s (prep_collision.py; Colossus has no foliage switches)", fprep_path), -1;
    }
    const uint8_t *p = prep + 8, *end = prep + np, *area, *scene, *rel, *yml;
    uint32_t narea, nscene, nrel, nyml;
    struct { uint32_t sw; const uint8_t *head; uint8_t data; uint32_t ntails; const uint8_t *tails; } kd[4];
    int ok = base_blob(&p, end, &area, &narea) && base_blob(&p, end, &scene, &nscene) && base_blob(&p, end, &rel, &nrel) &&
             base_blob(&p, end, &yml, &nyml) && narea < 64 && nscene < 64 && nrel < 200;
    for (int k = 0; ok && k < 4; k++) {
        if (end - p < 33) { ok = 0; break; }
        kd[k].sw = rd32(p), kd[k].head = p + 4, kd[k].data = p[28], kd[k].ntails = rd32(p + 29), p += 33;
        if ((size_t)(end - p) < 9 * (size_t)kd[k].ntails) { ok = 0; break; }
        kd[k].tails = p, p += 9 * (size_t)kd[k].ntails;
    }
    if (!ok) return free(prep), snprintf(msg, (size_t)msgn, "foliage: %s not read", fprep_path), -1;
    char sarea[64], sscene[64], srel[200], path[900];
    memcpy(sarea, area, narea), sarea[narea] = 0, memcpy(sscene, scene, nscene), sscene[nscene] = 0, memcpy(srel, rel, nrel), srel[nrel] = 0;
    uint8_t *flags = (uint8_t *)malloc(nyml + 1);
    if (!flags) return free(prep), -1;
    memcpy(flags, yml, nyml);
    uint8_t *fol = bake_read(foliage_path, &nf);
    uint32_t w = 0, h = 0;
    float x0 = 0, z0 = 0, cell = 2.0f;
    if (fol && nf >= 28 && rd32(fol) == 0x474c4f46u && rd32(fol + 4) == 2) {
        w = rd32(fol + 8), h = rd32(fol + 12);
        memcpy(&x0, fol + 16, 4), memcpy(&z0, fol + 20, 4), memcpy(&cell, fol + 24, 4);
        if (!w || !h || (uint64_t)w * h > 4096u * 4096u || nf < 28 + 4 * (size_t)w * h + 4 * (size_t)(w + 1) * (h + 1)) w = h = 0;
    } else if (fol && nf >= 8 && rd32(fol + 4) == 1) snprintf(msg, (size_t)msgn, "foliage: saved before its heights were kept: save the level again");
    const float *hy = w ? (const float *)(fol + 28 + 4 * (size_t)w * h) : NULL;   /* (28: 4-aligned) */
    uint16_t pct[4][2] = {{100, 100}, {100, 100}, {100, 100}, {100, 100}};   /* each kind's size range in %, after the heights: 'FSZ2' lo hi a kind (u16) */
    const size_t sz_at = 28 + 4 * (size_t)w * h + 4 * (size_t)(w + 1) * (h + 1);
    if (w && nf >= sz_at + 20 && !memcmp(fol + sz_at, "FSZ2", 4)) memcpy(pct, fol + sz_at + 4, 16);
    const float *dy = NULL;   /* after FSZ2: 'DRWN', corner x z, step, w h (u32), the ground at the drawn mesh's corners by painted cells (fol_cell.h) */
    uint32_t dw = 0, dh = 0;
    float dx0 = 0, dz0 = 0, dstep = 0;
    if (w && nf >= sz_at + 44 && !memcmp(fol + sz_at, "FSZ2", 4) && !memcmp(fol + sz_at + 20, "DRWN", 4)) {
        memcpy(&dx0, fol + sz_at + 24, 4), memcpy(&dz0, fol + sz_at + 28, 4), memcpy(&dstep, fol + sz_at + 32, 4);
        dw = rd32(fol + sz_at + 36), dh = rd32(fol + sz_at + 40);
        if (fabs(dstep - FOL_DRAWN_STEP) < 1e-4 && dw && dh && (uint64_t)dw * dh <= 8192u * 8192u && nf >= sz_at + 44 + 4 * (size_t)dw * dh)
            dy = (const float *)(fol + sz_at + 44);
        else dw = dh = 0;
    }
    const uint8_t *szc = NULL;   /* after DRWN: 'FSZC', a kind's w x h size lo then w x h size hi in FOL_SIZE_STEP % (0 unset) */
    if (w && nf >= sz_at + 44 && !memcmp(fol + sz_at + 20, "DRWN", 4)) {
        const size_t at = sz_at + 44 + 4 * (size_t)rd32(fol + sz_at + 36) * rd32(fol + sz_at + 40);
        if ((uint64_t)rd32(fol + sz_at + 36) * rd32(fol + sz_at + 40) <= 8192u * 8192u && nf >= at + 4 + 8 * (size_t)w * h && !memcmp(fol + at, "FSZC", 4))
            szc = fol + at + 4;
    }
    int kinds_on = 0, listings_all = 0, on_all = 0;
    size_t inst_all = 0;
    /* the reserve's cells: the square's 4 m cells, at most 64 a side (kept round its middle) */
    long gx0 = (long)floor(sq_x0 / 4.0), gz0 = (long)floor(sq_z0 / 4.0);
    long gw = (long)ceil((sq_x0 + sq_size) / 4.0) - gx0, gh = (long)ceil((sq_z0 + sq_size) / 4.0) - gz0;
    if (gw > 64) gx0 += (gw - 64) / 2, gw = 64;
    if (gh > 64) gz0 += (gh - 64) / 2, gh = 64;
    if (gx0 + 127 < 0 || gx0 + gw + 127 > 255 || gz0 + 127 < 0 || gz0 + gh + 127 > 255) gw = gh = 0;
    for (int k = 0; k < 4; k++) {
        snprintf(path, sizeof path, "%s/Foliage/Placement/Scene/%s/%s.%s.%s.flnt.zs", level_romfs, sarea, sscene, sscene, fol_kind_names[k]);
        const uint8_t *g = w ? fol + 28 + (size_t)k * w * h : NULL;
        if (kd[k].sw == 0xffffffffu || kd[k].sw + 4 > nyml || !kd[k].ntails || !gw) { remove(path); continue; }
        const int L = FOL_LAYERS[k];
        int m = (int)ceil(FOL_MAX[k] * 16.0 / L);
        if (m > 256) m = 256;
        const uint32_t listings = (uint32_t)(gw * gh * L);
        Buf raw = {0}, zs = {0};
        float head[6];
        memcpy(head, kd[k].head, 24);
        if (FOL_STRETCH_AT[k] >= 0) head[FOL_STRETCH_AT[k] + 1] *= (float)FOL_STRETCH;
        int size_lo = fol_size_byte(k, pct[k][0], head), size_hi = fol_size_byte(k, pct[k][1], head);
        if (size_lo > size_hi) size_lo = size_hi;
        uint8_t byte_of[FOL_SIZE_STEPS + 1];
        fol_size_bytes(k, head, byte_of);
        const uint8_t *szlo = szc ? szc + 2 * (size_t)k * w * h : NULL, *szhi = szc ? szlo + (size_t)w * h : NULL;
        b_u32(&raw, 4), b_u32(&raw, listings), b_put(&raw, head, 24);
        const size_t cells_at = raw.n;
        uint8_t *cells = (uint8_t *)calloc(listings, 4), *rows = (uint8_t *)calloc((size_t)listings * m, 12);
        double *gy = (double *)malloc((sizeof(double) + 1) * (size_t)L * m);
        if (!cells || !rows || !gy) { free(cells), free(rows), free(gy), free(raw.p); continue; }
        int on_here = 0;
        for (long cz = 0; cz < gh; cz++)
            for (long cx = 0; cx < gw; cx++) {
                const double wx = (gx0 + cx) * 4.0, wz = (gz0 + cz) * 4.0;
                uint32_t rng = 0x9e3779b9u ^ (uint32_t)(k * 7919 + 1) ^ (uint32_t)((gx0 + cx) * 73856093) ^ (uint32_t)((gz0 + cz) * 19349663);
                const size_t first = (size_t)((cz * gw + cx) * L);
                const int places = L * m;
                uint8_t *on_at = (uint8_t *)(gy + places), band_byte[16];
                for (int i = 0; i < places; i++) {
                    uint8_t sx, sz;
                    fol_place_spot(gx0 + cx, gz0 + cz, k, i, &sx, &sz);
                    on_at[i] = fol_grid_at(g, (int)w, (int)h, x0, z0, cell, wx + sx / 64.0, wz + sz / 64.0) / 255.0 > fol_place_draw(gx0 + cx, gz0 + cz, i);
                }
                for (int i = 0; i < places; i++) {   /* (every place's look bytes, on or off: the editor takes them for the places it turns on) */
                    uint8_t *r = rows + 12 * (first * m + (size_t)i);
                    r[0] = (uint8_t)(fol_unit(&rng) * 256), r[2] = (uint8_t)(fol_unit(&rng) * 256);
                    memcpy(r + 3, kd[k].tails + 9 * (fol_rng(&rng) % kd[k].ntails), 9);
                }
                FolBinGround fg = {hy, w, h, x0, z0, cell, dy, dw, dh, dx0, dz0};
                const FolPaint paint = {g, (int)w, (int)h, x0, z0, cell, szlo, szhi, byte_of};
                fol_cell_lay(L, m, on_at, gx0 + cx, gz0 + cz, wx, wz, fol_bin_ground, &fg, &paint, k, kd[k].tails, kd[k].ntails, FOL_SIZE_AT[k], size_lo, size_hi,
                             rows + 12 * first * m, band_byte);
                for (int l = 0; l < L; l++) {
                    uint8_t *c4 = cells + 4 * (first + (size_t)l);
                    c4[0] = (uint8_t)(127 + gx0 + cx), c4[1] = band_byte[l], c4[2] = (uint8_t)(127 + gz0 + cz), c4[3] = kd[k].data;
                    on_here += band_byte[l] != 0;
                }
            }
        b_put(&raw, cells, (size_t)listings * 4);
        for (uint32_t i = 0; i <= listings; i++) b_u32(&raw, i * (uint32_t)m);
        b_put(&raw, rows, (size_t)listings * m * 12);
        (void)cells_at;
        zstd_stored(&raw, &zs);
        make_dirs(path);
        FILE *o = fopen(path, "wb");
        if (o && fwrite(zs.p, 1, zs.n, o) == zs.n) wr32(flags + kd[k].sw, 1), kinds_on++, listings_all += (int)listings, on_all += on_here, inst_all += (size_t)listings * m;
        if (o) fclose(o);
        free(cells), free(rows), free(gy), free(raw.p), free(zs.p);
    }
    snprintf(path, sizeof path, "%s/%s", level_romfs, srel);
    if (kinds_on) {   /* (the scene's switches: the kinds written on, the rest off as the template has them) */
        make_dirs(path);
        FILE *o = fopen(path, "wb");
        if (o) fwrite(flags, 1, nyml, o), fclose(o);
        snprintf(msg, (size_t)msgn, "foliage: %d kinds, %d of %d listings on (%zu places), cells %ld x %ld from %ld %ld", kinds_on, on_all,
                 listings_all, inst_all, gw, gh, gx0 * 4, gz0 * 4);
    } else remove(path);
    free(flags), free(fol), free(prep);
    return kinds_on;
}

#ifdef SURVIVORS_BAKE_MAIN   /* a check off the game: bake <base dir> <shapes.bin> <actors.txt> <level romfs> */
int main(int argc, char **argv) {   /* or: bake foliage <foliage.fprep> <foliage.bin> <level romfs> [x0 z0 size] (default -125 -125 250) */
    char msg[300];
    if ((argc == 5 || argc == 8) && !strcmp(argv[1], "foliage")) {
        const float x0 = argc == 8 ? (float)atof(argv[5]) : -125, z0 = argc == 8 ? (float)atof(argv[6]) : -125, sz = argc == 8 ? (float)atof(argv[7]) : 250;
        int r = survivors_bake_foliage(argv[2], argv[3], argv[4], x0, z0, sz, msg, sizeof msg);
        printf("%s\n", msg);
        return r < 0;
    }
    if (argc != 5) return fprintf(stderr, "bake <base dir> <shapes.bin> <actors.txt> <level romfs>\n"), 2;
    int r = survivors_bake_collision(argv[1], argv[2], argv[3], argv[4], msg, sizeof msg);
    printf("%s\n", msg);
    return r < 0;
}
#endif
