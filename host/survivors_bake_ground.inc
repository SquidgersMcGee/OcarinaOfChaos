#ifndef SURVIVORS_BAKE_GROUND_INC
#define SURVIVORS_BAKE_GROUND_INC

#define GR_W 260
#define GR_PLANE 417792u

typedef struct { float x0, z0, size, step; float *h; } GrTile;
typedef struct { char name[64]; double pos[3]; } GrSoft;
typedef struct { GrTile *t; int n, rebuilt, tiles, clamped, failed; GrSoft *soft; int nsoft; } GrEdits;

static uint32_t gr_ofs(int y, int x) {   // Matches ofs_init in survivors_editor.c
    const int BH = 16, WG = (GR_W * 4 + 63) / 64;
    const int xb = 4 * x;
    const int gob = ((xb % 64) / 32) * 256 + ((y % 8) / 4) * 128 + ((xb % 32) / 16) * 64 + ((y % 4) / 2) * 32 + (y % 2) * 16 + (xb % 16);
    return (uint32_t)((((y / (8 * BH)) * WG + xb / 64) * (512 * BH) + ((y % (8 * BH)) / 8) * 512 + gob));
}

static void gr_parent(const char *p, int up, char *out, size_t cap) {
    snprintf(out, cap, "%s", p);
    size_t n = strlen(out);
    while (n && (out[n - 1] == '/' || out[n - 1] == '\\')) out[--n] = 0;
    for (; up > 0 && n; up--) {
        while (n && out[n - 1] != '/' && out[n - 1] != '\\') n--;
        while (n && (out[n - 1] == '/' || out[n - 1] == '\\')) n--;
        out[n] = 0;
    }
}

static void ground_edits_free(GrEdits *g) {
    for (int i = 0; i < g->n; i++) free(g->t[i].h);
    free(g->t), free(g->soft);
    memset(g, 0, sizeof *g);
}

static void gr_soft_load(GrEdits *g, const char *level) {   // survivors_editor_ai.inc ai_own_save: name x y z rx ry rz scale owner solid
    char path[900], line[512];
    snprintf(path, sizeof path, "%s/ai/owners.tsv", level);
    FILE *f = fopen(path, "r");
    int cap = 0;
    while (f && fgets(line, sizeof line, f)) {
        GrSoft s;
        double rot[3], sc;
        int owner, solid;
        if (sscanf(line, "%63s %lf %lf %lf %lf %lf %lf %lf %d %d", s.name, &s.pos[0], &s.pos[1], &s.pos[2], &rot[0], &rot[1], &rot[2], &sc, &owner,
                   &solid) != 10 || solid)
            continue;
        if (g->nsoft == cap) {
            GrSoft *q = (GrSoft *)realloc(g->soft, sizeof *q * (size_t)(cap = cap ? cap * 2 : 64));
            if (!q) break;
            g->soft = q;
        }
        g->soft[g->nsoft++] = s;
    }
    if (f) fclose(f);
}

static int ground_soft(const GrEdits *g, const char *name, const double pos[3]) {
    for (int i = 0; i < g->nsoft; i++) {
        const GrSoft *s = &g->soft[i];
        const double dx = s->pos[0] - pos[0], dy = s->pos[1] - pos[1], dz = s->pos[2] - pos[2];
        if (dx * dx + dy * dy + dz * dz <= 0.05 * 0.05 && !strcmp(s->name, name)) return 1;
    }
    return 0;
}

static int ground_edits_load(GrEdits *g, const char *base_dir, const char *level_romfs) {
    memset(g, 0, sizeof *g);
    char level[600], zone[600], path[900], map[64] = "", line[256];
    gr_parent(level_romfs, 1, level, sizeof level);
    gr_parent(base_dir, 2, zone, sizeof zone);
    gr_soft_load(g, level);
    snprintf(path, sizeof path, "%s/level.ini", level);
    FILE *f = fopen(path, "r");
    while (f && fgets(line, sizeof line, f))
        if (!strncmp(line, "map=", 4)) {
            snprintf(map, sizeof map, "%.63s", line + 4);
            map[strcspn(map, "\r\n")] = 0;
        }
    if (f) fclose(f);
    if (!map[0]) return 0;
    size_t n = 0;
    snprintf(path, sizeof path, "%s/TerrainArc/%s.tscb", level_romfs, map);
    uint8_t *d = bake_read(path, &n);
    if (!d) {
        snprintf(path, sizeof path, "%s/romfs/TerrainArc/%s.tscb", zone, map);
        d = bake_read(path, &n);
    }
    if (!d || n < 0x80) return free(d), 0;
    float scale;
    memcpy(&scale, d + 0x10, 4);
    const uint32_t areas = rd32(d + 0x38), arr = 0x78 + rd32(d + 0x78);
    g->t = (GrTile *)calloc(areas ? areas : 1, sizeof(GrTile));
    for (uint32_t i = 0; g->t && i < areas && (size_t)arr + 4 * i + 4 <= n; i++) {
        const uint32_t a = arr + 4 * i + rd32(d + arr + 4 * i);
        if ((size_t)a + 0x64 > n) continue;
        const uint32_t s = a + 0x60 + rd32(d + a + 0x60);
        if (s >= n) continue;
        char name[32];
        size_t len = 0;
        while (s + len < n && len < sizeof name - 1 && d[s + len]) len++;
        memcpy(name, d + s, len), name[len] = 0;
        float c[3];
        memcpy(c, d + a, 12);
        snprintf(path, sizeof path, "%s/edits/%s.planes", level, name);
        size_t pn = 0;
        uint8_t *pl = bake_read(path, &pn);
        if (!pl || pn < 16 + (size_t)GR_PLANE || rd32(pl) != 0x534c4e50u || rd32(pl + 12) != GR_PLANE) { free(pl); continue; }
        GrTile *t = &g->t[g->n];
        t->size = c[2] * scale, t->x0 = c[0] * scale - t->size / 2, t->z0 = c[1] * scale - t->size / 2, t->step = t->size / 256;
        t->h = (float *)malloc(sizeof(float) * GR_W * GR_W);
        for (int z = 0; t->h && z < GR_W; z++)
            for (int x = 0; x < GR_W; x++) memcpy(&t->h[z * GR_W + x], pl + 16 + gr_ofs(z, x), 4);
        free(pl);
        if (t->h && t->size > 0) g->n++;
        else free(t->h);
    }
    free(d);
    return g->n;
}

static int gr_height(const GrEdits *g, double x, double z, double *y) {   // as survivors_editor.c ground_at, edited tiles only
    const GrTile *best = NULL;
    for (int i = 0; i < g->n; i++) {
        const GrTile *t = &g->t[i];
        if (x >= t->x0 && x <= t->x0 + t->size && z >= t->z0 && z <= t->z0 + t->size && (!best || t->size < best->size)) best = t;
    }
    if (!best) return 0;
    const double fx = (x - best->x0) / best->step + 2, fz = (z - best->z0) / best->step + 2;
    int ix = (int)floor(fx), iz = (int)floor(fz);
    ix = ix < 0 ? 0 : ix > GR_W - 2 ? GR_W - 2 : ix;
    iz = iz < 0 ? 0 : iz > GR_W - 2 ? GR_W - 2 : iz;
    const double tx = fx - ix, tz = fz - iz;
    const float *h = best->h + iz * GR_W + ix;
    *y = (h[0] * (1 - tx) * (1 - tz) + h[1] * tx * (1 - tz) + h[GR_W] * (1 - tx) * tz + h[GR_W + 1] * tx * tz) * 800;
    return 1;
}

typedef struct {
    int n, P, nk[256], kid[256][4], sp, stk[64], pos[64], nseen, sols;
    long steps;
    uint8_t fl[256], best[256], seen[256];
} GrRead;
static void gr_dfs(GrRead *r, int k);
static void gr_next(GrRead *r, int end) {
    while (r->sp) {
        const int t = r->sp - 1;
        if (++r->pos[t] < r->nk[r->stk[t]]) { gr_dfs(r, end); return; }
        r->sp--;
    }
    if (end == r->n && r->nseen == r->P && !r->sols++) memcpy(r->best, r->fl, (size_t)r->n);
}
static void gr_dfs(GrRead *r, int k) {   // make_gen_collision.tree_of: nodes in preorder, each a leaf of faces or a branch of the next nodes
    if (r->sols > 1 || ++r->steps > 4000000 || k >= r->n || r->sp >= 64) return;
    if (r->sp && r->kid[r->stk[r->sp - 1]][r->pos[r->sp - 1]] != k) return;
    int sp = r->sp, stk[64], pos[64];
    memcpy(stk, r->stk, sizeof stk), memcpy(pos, r->pos, sizeof pos);
    int leaf = 1;
    for (int j = 0; j < r->nk[k]; j++) leaf &= r->kid[k][j] < r->P && !r->seen[r->kid[k][j]];
    for (int j = 0; leaf && j < r->nk[k]; j++)
        for (int i = 0; i < j; i++) leaf &= r->kid[k][i] != r->kid[k][j];
    if (leaf) {
        for (int j = 0; j < r->nk[k]; j++) r->seen[r->kid[k][j]] = 1, r->nseen++;
        r->fl[k] = 1;
        gr_next(r, k + 1);
        for (int j = 0; j < r->nk[k]; j++) r->seen[r->kid[k][j]] = 0, r->nseen--;
        r->sp = sp, memcpy(r->stk, stk, sizeof stk), memcpy(r->pos, pos, sizeof pos);
    }
    int branch = r->nk[k] > 0 && r->kid[k][0] == k + 1;
    for (int j = 0; branch && j < r->nk[k]; j++) branch &= r->kid[k][j] < r->n;
    if (branch) {
        r->fl[k] = 0;
        r->stk[r->sp] = k, r->pos[r->sp] = 0, r->sp++;
        gr_dfs(r, k + 1);
        r->sp = sp, memcpy(r->stk, stk, sizeof stk), memcpy(r->pos, pos, sizeof pos);
    }
}
static void gr_kids(const BSec *s, GrRead *r) {
    r->n = (int)s->nbvh, r->P = (int)s->nprims;
    for (int k = 0; k < r->n; k++) {
        const uint8_t *u = s->bvh + 0x1c * k;
        r->nk[k] = 0;
        for (int j = 0; j < 4; j++) {
            int live = 1;
            for (int a = 0; a < 3; a++) live &= u[8 * a + j] <= u[8 * a + 4 + j];
            if (live) r->kid[k][r->nk[k]++] = u[24 + j];
        }
    }
}
static int gr_same_kids(const GrRead *a, const GrRead *b) {
    if (a->n != b->n || a->P != b->P) return 0;
    for (int k = 0; k < a->n; k++)
        if (a->nk[k] != b->nk[k] || memcmp(a->kid[k], b->kid[k], sizeof(int) * (size_t)a->nk[k])) return 0;
    return 1;
}

static int gr_section(BSec *s, const GrEdits *g, const float org[3], GrRead *mould, int *mould_ok, int *clamped) {
    if (s->nbvh == 0 || s->nbvh > 256 || s->nprims == 0 || s->nprims > 256) return 0;
    int nv = 0;
    for (uint32_t i = 0; i < 4 * s->nprims; i++) if (s->prims[i] + 1 > nv) nv = s->prims[i] + 1;
    if ((size_t)nv * 6 > s->nverts) return 0;
    double (*W)[3] = (double (*)[3])malloc(sizeof(double[3]) * (size_t)nv);
    if (!W) return -1;
    int moved = 0;
    for (int i = 0; i < nv; i++) {
        uint16_t q[3];
        memcpy(q, s->verts + 6 * i, 6);
        for (int a = 0; a < 3; a++) W[i][a] = (sec_off(s, a) + (double)q[a]) / BQ;
        double y;
        if (gr_height(g, org[0] + W[i][0], org[2] + W[i][2], &y)) {
            y -= org[1];
            if (fabs(y * BQ - (sec_off(s, 1) + (double)q[1])) >= 1) moved = 1;
            W[i][1] = y;
        }
    }
    if (!moved) return free(W), 0;
    GrRead *r = (GrRead *)calloc(1, sizeof *r);
    if (!r) return free(W), -1;
    gr_kids(s, r);
    if (*mould_ok < 0 || !gr_same_kids(r, mould)) {
        gr_dfs(r, 0);
        *mould_ok = r->sols == 1;
        memcpy(mould, r, sizeof *r);
        memcpy(mould->fl, r->best, (size_t)r->n);
    }
    free(r);
    if (*mould_ok != 1) return free(W), -1;
    double ylo = 1e30, yhi = -1e30;
    for (int i = 0; i < nv; i++) ylo = fmin(ylo, W[i][1]), yhi = fmax(yhi, W[i][1]);
    const int32_t offy = (int32_t)floor(ylo * BQ) - 2;
    if (lround(yhi * BQ) - offy > 65535) ++*clamped;
    uint8_t *verts = (uint8_t *)malloc(s->nverts);
    uint8_t *bvh = (uint8_t *)malloc(0x1c * (size_t)s->nbvh);
    if (!verts || !bvh) return free(W), free(verts), free(bvh), -1;
    memcpy(verts, s->verts, s->nverts);
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int i = 0; i < nv; i++) {
        long v = lround(W[i][1] * BQ) - offy;
        uint16_t q = (uint16_t)(v < 0 ? 0 : v > 65535 ? 65535 : v);
        memcpy(verts + 6 * i + 2, &q, 2);
        W[i][1] = (offy + (double)q) / BQ;
        for (int a = 0; a < 3; a++) lo[a] = fmin(lo[a], W[i][a]), hi[a] = fmax(hi[a], W[i][a]);
    }
    BSec m = *s;
    m.leaf = mould->fl;
    Walk w = {&m, (const double (*)[3])W, bvh, {0}, {0}};
    int ok = 1;
    for (int a = 0; ok && a < 3; a++) {
        float e = (float)fmax(fmax((hi[a] - lo[a] + 2) / 250.0, (fabs(hi[a]) + 2) / 32000.0), fmax((fabs(lo[a]) + 2) / 32000.0, 1e-3));
        w.scl[a] = e;
        w.bo[a] = (int)floor((lo[a] - 1) / e) - 1;
        if (w.bo[a] < -32768 || w.bo[a] > 32767 - 255 || ceil((hi[a] + 1) / e) - w.bo[a] > 255) ok = 0;
    }
    if (!ok) return free(W), free(verts), free(bvh), -1;
    memcpy(bvh, s->bvh, 0x1c * (size_t)s->nbvh);
    double rl[3], rh[3];
    walk_node(&w, 0, rl, rh, 0);
    for (uint32_t f = 0; f < s->nprims; f++) {
        const uint8_t *q = s->prims + 4 * f;
        const int tri[2][3] = {{q[0], q[1], q[2]}, {q[0], q[2], q[3]}};
        for (int t = 0; t < 2; t++) {
            const double *a0 = W[tri[t][0]], *a1 = W[tri[t][1]], *a2 = W[tri[t][2]];
            const double e1[3] = {a1[0] - a0[0], a1[1] - a0[1], a1[2] - a0[2]}, e2[3] = {a2[0] - a0[0], a2[1] - a0[1], a2[2] - a0[2]};
            const double n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
            const double len = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) + 1e-12;
            s->tags[2 * f + t] = n[1] / len > 0.5 ? 1 : 2;
        }
    }
    for (int a = 0; a < 3; a++) {
        wrf(s->head + 0x2c + 4 * a, w.scl[a]);
        int16_t b = (int16_t)w.bo[a];
        memcpy(s->head + 0x38 + 2 * a, &b, 2);
    }
    wr32(s->head + 0x24, (uint32_t)offy);
    free(s->own[0]), free(s->own[1]);
    s->own[0] = bvh, s->own[1] = verts, s->bvh = bvh, s->verts = verts;
    free(W);
    return 1;
}

static int ground_sections(Base *b, GrEdits *g) {
    if (!g->n) return 0;
    GrRead *mould = (GrRead *)calloc(1, sizeof *mould);
    if (!mould) return 0;
    int mould_ok = -1, done = 0;
    for (int i = 0; i < b->nsec; i++) {
        const int r = gr_section(&b->secs[i], g, b->org, mould, &mould_ok, &g->clamped);
        if (r > 0) done++;
        else if (r < 0) g->failed++;
    }
    free(mould);
    g->rebuilt += done, g->tiles += done > 0;
    return done;
}

static void ground_note(const GrEdits *g, char *msg, int msgn) {
    const size_t at = strlen(msg);
    if (g->n && (size_t)msgn > at)
        snprintf(msg + at, (size_t)msgn - at, "; ground: %d sections in %d tiles from %d edited planes (%d cut at 128 m, %d not taken)", g->rebuilt,
                 g->tiles, g->n, g->clamped, g->failed);
}

#endif
