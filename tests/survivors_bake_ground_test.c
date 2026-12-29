#include "survivors_bake.c"
#include "survivors_bake_ground.inc"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

enum { SX = 8, SZ = 16, NF = SX * SZ, NVX = SX + 1, NV = (SX + 1) * (SZ + 1), STEPU = 500 };
static const float ORG[3] = {100, 0, 200};

typedef struct { uint8_t bvh[0x1c * 64]; uint8_t leaf[64]; int n, face; } Mould;
static int mould_node(Mould *m, int depth) {
    const int k = m->n++;
    uint8_t *u = m->bvh + 0x1c * k;
    for (int a = 0; a < 3; a++)
        for (int j = 0; j < 4; j++) u[8 * a + j] = 255, u[8 * a + 4 + j] = 0;
    const int kids = depth == 2 ? 2 : 4;
    m->leaf[k] = depth == 3;
    for (int j = 0; j < kids; j++) {
        for (int a = 0; a < 3; a++) u[8 * a + j] = 0, u[8 * a + 4 + j] = 255;
        u[24 + j] = (uint8_t)(depth == 3 ? m->face++ : mould_node(m, depth + 1));
    }
    return k;
}

static void put_blob(Buf *o, const void *p, uint32_t n) { b_u32(o, n), b_put(o, p, n); }

static void put_section(Buf *o, const Mould *m, int32_t ox, int32_t oz) {
    b_u32(o, (uint32_t)m->n), b_u32(o, NF), b_u32(o, 6 * NV), b_u32(o, 32);
    uint8_t head[0x40] = {0};
    const int32_t off[3] = {ox, 90 * 512 - 2, oz};
    memcpy(head + 0x20, off, 12);
    b_put(o, head, 0x40), b_put(o, m->bvh, 0x1c * (size_t)m->n);
    for (int f = 0; f < NF; f++) {
        const int r = f / SX, c = f % SX;
        const uint8_t q[4] = {(uint8_t)(r * NVX + c), (uint8_t)((r + 1) * NVX + c), (uint8_t)((r + 1) * NVX + c + 1), (uint8_t)(r * NVX + c + 1)};
        b_put(o, q, 4);
    }
    for (int i = 0; i < NV; i++) {
        const uint16_t q[3] = {(uint16_t)(i % NVX * STEPU), 2, (uint16_t)(i / NVX * STEPU)};
        b_put(o, q, 6);
    }
    b_zero(o, 32);
    for (int i = 0; i < 2 * NF; i++) { const uint16_t t = 1; b_put(o, &t, 2); }
    b_zero(o, (size_t)m->n);
    b_align(o, 4);
}

static int write_file(const char *path, const Buf *b) {
    char p[900];
    snprintf(p, sizeof p, "%s", path);
    make_dirs(p);
    FILE *f = fopen(p, "wb");
    if (!f) return 0;
    const int ok = fwrite(b->p, 1, b->n, f) == b->n;
    fclose(f);
    return ok;
}

typedef struct { const char *name; float x0, z0, size; int edited, kind; } TTile;
static float tile_h(int kind, double x) { return kind == 0 ? (float)(90 + 2 * (x - 100)) : kind == 1 ? 95.0f : 300.0f; }

int main(int argc, char **argv) {
    if (argc != 2) return printf("survivors_bake_ground_test <empty folder>\n"), 2;
    const char *tmp = argv[1];
    char path[900], base_dir[900], romfs[900];
    Mould m;
    memset(&m, 0, sizeof m);
    mould_node(&m, 0);
    CHECK(m.n == 53 && m.face == NF, "mould: %d nodes, %d faces", m.n, m.face);

    Buf cb = {0};
    b_put(&cb, "CBAS", 4), b_u32(&cb, 1), b_put(&cb, ORG, 12);
    const char rel[] = "Phive/StaticCompoundBody/Area/T.bphsc.zs";
    uint8_t zero[0xa0] = {0};
    put_blob(&cb, rel, (uint32_t)strlen(rel));
    put_blob(&cb, zero, 16), put_blob(&cb, zero, 0x30), put_blob(&cb, zero, 4), put_blob(&cb, zero, 4);
    put_blob(&cb, zero, 4), put_blob(&cb, zero, 4), put_blob(&cb, zero, 0xa0);
    for (int t = 0; t < 7; t++) b_u32(&cb, (uint32_t)t + 1), b_u32(&cb, 0);
    b_u32(&cb, 3);
    put_section(&cb, &m, 0, 0);
    put_section(&cb, &m, SX * STEPU, 0);
    put_section(&cb, &m, 0, SZ * STEPU);
    snprintf(base_dir, sizeof base_dir, "%s/zone/collision/Area", tmp);
    snprintf(path, sizeof path, "%s/T.cbase", base_dir);
    CHECK(write_file(path, &cb), "%s not written", path);
    free(cb.p);

    const TTile tt[4] = {{"fine", 100, 200, 4, 1, 0}, {"coarse", 100, 200, 8, 1, 1}, {"spike", 110, 200, 2, 1, 2}, {"plain", 100, 200, 1, 0, 0}};
    Buf ts = {0};
    b_zero(&ts, 0x80);
    const float one = 1;
    memcpy(ts.p + 0x10, &one, 4), wr32(ts.p + 0x38, 4), wr32(ts.p + 0x78, 8);
    b_zero(&ts, 0x10 + 4 * 0x100);
    for (int i = 0; i < 4; i++) {
        const uint32_t a = 0x100 + 0x100 * (uint32_t)i;
        wr32(ts.p + 0x80 + 4 * i, a - (0x80 + 4 * (uint32_t)i));
        const float c[3] = {tt[i].x0 + tt[i].size / 2, tt[i].z0 + tt[i].size / 2, tt[i].size};
        memcpy(ts.p + a, c, 12), wr32(ts.p + a + 0x60, 0x10);
        memcpy(ts.p + a + 0x70, tt[i].name, strlen(tt[i].name) + 1);
        if (!tt[i].edited) continue;
        Buf pl = {0};
        const uint32_t head[4] = {0x534c4e50u, 1, 0, GR_PLANE};
        b_put(&pl, head, 16), b_zero(&pl, GR_PLANE);
        const float step = tt[i].size / 256;
        for (int z = 0; z < GR_W; z++)
            for (int x = 0; x < GR_W; x++) {
                const float h = tile_h(tt[i].kind, tt[i].x0 + (x - 2) * step) / 800;
                memcpy(pl.p + 16 + gr_ofs(z, x), &h, 4);
            }
        snprintf(path, sizeof path, "%s/level/edits/%s.planes", tmp, tt[i].name);
        CHECK(write_file(path, &pl), "%s not written", path);
        free(pl.p);
    }
    snprintf(path, sizeof path, "%s/zone/romfs/TerrainArc/M.tscb", tmp);
    CHECK(write_file(path, &ts), "%s not written", path);
    free(ts.p);
    Buf ini = {0};
    b_put(&ini, "name=t\nmap=M\n", 13);
    snprintf(path, sizeof path, "%s/level/level.ini", tmp);
    CHECK(write_file(path, &ini), "%s not written", path);
    free(ini.p);
    snprintf(romfs, sizeof romfs, "%s/level/romfs", tmp);

    Base b;
    snprintf(path, sizeof path, "%s/T.cbase", base_dir);
    if (!base_load(path, &b)) return printf("FAIL: base_load %s\n", path), 1;
    CHECK(b.nsec == 3, "%d sections", b.nsec);

    GrRead *r = (GrRead *)calloc(1, sizeof *r);
    gr_kids(&b.secs[0], r);
    gr_dfs(r, 0);
    CHECK(r->sols == 1 && !memcmp(r->best, m.leaf, (size_t)m.n), "tree reading: %d readings", r->sols);
    free(r);

    uint8_t keep2[6 * NV], head2[0x40];
    memcpy(keep2, b.secs[2].verts, sizeof keep2), memcpy(head2, b.secs[2].head, 0x40);
    GrEdits g;
    CHECK(ground_edits_load(&g, base_dir, romfs) == 3, "%d edited planes", g.n);
    const int done = ground_sections(&b, &g);
    CHECK(done == 2, "%d sections rebuilt", done);
    CHECK(g.clamped == 1 && g.failed == 0, "%d cut, %d not taken", g.clamped, g.failed);
    CHECK(!memcmp(keep2, b.secs[2].verts, sizeof keep2) && !memcmp(head2, b.secs[2].head, 0x40), "the unedited section changed");

    int steep = 0, flat = 0;
    for (int k = 0; k < 2; k++) {
        const BSec *s = &b.secs[k];
        double Wv[NV][3];
        for (int i = 0; i < NV; i++) {
            uint16_t q[3];
            memcpy(q, s->verts + 6 * i, 6);
            for (int a = 0; a < 3; a++) Wv[i][a] = (sec_off(s, a) + (double)q[a]) / BQ;
            const double lx = Wv[i][0], lz = Wv[i][2];
            double want = 90;
            if (lx >= 10 && lx <= 12 && lz <= 2) want = (sec_off(s, 1) + 65535.0) / BQ;
            else if (lx <= 4 && lz <= 4) want = 90 + 2 * lx;
            else if (lx <= 8 && lz <= 8) want = 95;
            CHECK(fabs(Wv[i][1] - want) < 1.5 / BQ, "section %d vertex %d at %.3f %.3f: %.4f, not %.4f", k, i, lx, lz, Wv[i][1], want);
        }
        float scl[3];
        int16_t bo[3];
        memcpy(scl, s->head + 0x2c, 12), memcpy(bo, s->head + 0x38, 6);
        for (int n = 0; n < m.n; n++) {
            if (!m.leaf[n]) continue;
            const uint8_t *u = s->bvh + 0x1c * n;
            for (int j = 0; j < 4; j++) {
                if (u[j] > u[4 + j]) continue;
                const int f = u[24 + j];
                for (int v = 0; v < 4; v++)
                    for (int a = 0; a < 3; a++) {
                        const double p = Wv[s->prims[4 * f + v]][a], lo = (bo[a] + u[8 * a + j]) * (double)scl[a], hi = (bo[a] + u[8 * a + 4 + j]) * (double)scl[a];
                        CHECK(p >= lo - 1e-6 && p <= hi + 1e-6, "section %d face %d outside its box on axis %d", k, f, a);
                    }
            }
        }
        for (int f = 0; f < NF; f++) {
            double xmax = 0, zmax = 0, xmin = 1e9, zmin = 1e9;
            for (int v = 0; v < 4; v++) {
                const double *p = Wv[s->prims[4 * f + v]];
                xmax = fmax(xmax, p[0]), zmax = fmax(zmax, p[2]), xmin = fmin(xmin, p[0]), zmin = fmin(zmin, p[2]);
            }
            if (k == 0 && xmax <= 4 && zmax <= 4) { steep++; CHECK(s->tags[2 * f] == 2 && s->tags[2 * f + 1] == 2, "ramp face %d not tag 2", f); }
            if (zmin > 8 || (k == 0 && xmin > 4 && xmax < 8 && zmax < 4)) { flat++; CHECK(s->tags[2 * f] == 1 && s->tags[2 * f + 1] == 1, "flat face %d not tag 1", f); }
        }
    }
    CHECK(steep == 16 && flat > 0, "faces checked: %d ramp, %d flat", steep, flat);

    Buf tf = {0};
    CHECK(tagfile(&b, &tf) && tf.n > 0, "tagfile");
    free(tf.p);
    char msg[300] = "collision: x";
    ground_note(&g, msg, sizeof msg);
    CHECK(strstr(msg, "ground: 2 sections in 1 tiles from 3 edited planes (1 cut at 128 m, 0 not taken)") != NULL, "note: %s", msg);
    ground_edits_free(&g);
    base_free(&b);

    snprintf(path, sizeof path, "%s/other/romfs", tmp);
    CHECK(ground_edits_load(&g, base_dir, path) == 0, "a level with no level.ini has edits");
    ground_edits_free(&g);

    if (!fails) printf("all passed\n");
    return fails != 0;
}
