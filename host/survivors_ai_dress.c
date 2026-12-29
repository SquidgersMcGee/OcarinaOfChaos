#include "survivors_ai.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N AI_N
#define NN (AI_N * AI_N)
#define AI_PI 3.14159265f
#define MASS_FROM 6.0f    // metres from the floor: a mountain mass stands back of the wall line
#define MASS_OUT 80.0f    // metres from the floor the mountain behind the walls is built out to
#define MASS_NEED 10.0f   // metres of rock under the mountain's line where a mass is tried
#define MASS_GAP 7.0f     // metres between the cells a mass is tried at
#define MASS_GAIN 600.0f  // m3 of mountain a mass must add
#ifndef FILL_OUT
#define FILL_OUT 20.0f    // metres from the floor the wall models fill to; the masses stand past it
#endif
#define MASS_TRY 6
#define MASS_RISE 0.4f    // metres up for each metre out past AI_MOUNT_OUT
#define OPEN_MIN 0.08f    // a model with a smaller open share has faces on every side
#define OPEN_SEEN 1.0f    // metres of a wall's open side over what stands behind it: the side shows
#define TILT_MOST 0.2f    // radians: the most a loose rock leans
#define REFILL_GAP 3.5f   // metres: a floor edge with no rock this near behind it gets a piece with no open edge
#define CAM_SIDE -0.17f   // an open side may point up to 10 degrees toward the camera
#define RIM_BASE 0.4f     // a wall piece's open edges in this low share of its height must stand in what is under them
#define RIM_SEEN 0.5f     // metres an open edge stands over the ground and other rock before it counts as seen
#define RIM_MOST 0.15f    // a wall piece with a larger share of its open edges seen is not used
#define TOP_GRID 4.5f     // metres: one try for a rock in each square of this size on the land behind the walls
#define TOP_NOISE 0.35f    // rocks go only where a slow noise is over this, so they stand in groups
#define TOP_FROM (AI_MOUNT_OUT + 9.0f)     // metres from a floor where those rocks begin
#define TREE_BACK 1.5f    // metres behind the rock face a tree stands
#define TREE_LEAN 30.0f   // degrees: the most a tree leans toward the path
#define DROP_MOST 0.35f   // a wall piece that must go down more than this share of its height to stand in the ground is not used there
#define SUNK 0.3f         // metres every part of a wall piece's underside stands in what is under it
#define WALL_IN 1.5f      // metres the first rock of a wall may stand in from the floor's edge
#define TOP_OVER 3.0f     // metres a wall piece may stand over the kit's edge profile, and over what stands at its open side
#define FILL_FROM 4.0f    // metres under the profile at the floor edge: a piece goes in
#define FILL_FAR 0.3f     // more metres under it for each metre out
#define FILL_GAIN 50.0f   // m3 of the profile a piece must fill
#define CLEAR 5.0f        // metres kept bare round the start and each landmark
#define FALL_TRY 6         // rock models tried at each drop edge spot
#define SPIRE_GAP 11.0f   // metres between rock pinnacles tried on a drop's floor
#define SPIRE_FROM 6.0f   // metres from a floor's edge they begin
#define SPIRE_UNDER_MIN 9.0f   // metres a pinnacle's top stands under the floor above it, least
#define SPIRE_UNDER_MAX 22.0f  // and most
#define BARE_STEEP 1.2f   // metres up for each metre across: a seen face this steep shows its stretched ground and gets rock
#define BARE_GAP 4.0f     // metres between the rocks put on bare faces in one pass
#define BARE_TRY 5
#define BARE_PASSES 3
#define FALL_UNDER 0.4f   // share of a drop piece's footprint that may lie under the floor it hangs from
#define FALL_GAP 5.0f     // metres between drop edge spots
#define FALL_TIERS 6       // rock models at most down a drop's face under its top one
#define FALL_DEEP 40.0f   // metres under the floor the drop's rock goes at most
#define FALL_K 3.5f       // metres down a metre out, a drop's side; Matches K_DROP in survivors_ai_layout.c
#define BENCH_NEAR 6.0f    // metres: rock this near a higher floor than the one it rises from is a bank between two floors
#define BENCH_STEP 1.5f    // metres higher that floor must be
#define BENCH_OVER 1.0f    // metres a bank's rock stands over the higher floor at most
#define SLOPE_COVER 2.5f  // metres the rock models stand over the land on a slope
#define SEEN_TAN 0.4228f  // tan of the play camera's half height view when not known: 0.4 rad, sv_room_half_fov's value when not read
#define SEEN_WIDE 1.7778f // screen width over height
#define SEEN_PAD 3.0f     // metres round each place Link stands: the camera trails him
#define SEEN_EVERY 2.0f   // metres between the places Link stands that are tried
#define PARKING 0.7476f   // anchors a gap of edge when they land at random and keep the gap

void ai_i_edt(const uint8_t *set, float *dist, int32_t *src);
int ai_i_cell(const AiGrid *g, float x, float z);
int ai_i_mid(const AiLayout *l, const AiGrid *g, const float *din, float x, float z);
void ai_i_cover(const AiGrid *g, const AiKitModel *m, float cx, float cz, float yaw, float sc, float f, float top, float *own, float *other, float *up_min);

enum { E_FLAT, E_RISE, E_FALL };
typedef struct { uint32_t s; } Rng;
typedef struct { float *p; int n, cap; } Pts;
typedef struct {
    const AiLayout *l;
    const AiGrid *g;
    const AiKit *k;
    float step, box[4];
    float *din, *dout, *nx, *nz;
    uint8_t *walk, *kind;
    int *edge, edge_n;
    float keep[AI_FEATURES + 1][2];
    const uint8_t *seen;   // NN: the play camera shows the cell's rock; NULL all
    float *see_lo, *see_hi;   // NN: the lowest and highest metres the play camera shows over each cell; NULL all
    int keep_n;
} Prep;

static uint32_t r_u32(Rng *r) {
    uint32_t x = r->s += 0x9e3779b9u;
    x ^= x >> 16, x *= 0x85ebca6bu, x ^= x >> 13, x *= 0xc2b2ae35u, x ^= x >> 16;
    return x;
}
static float r_01(Rng *r) { return (float)(r_u32(r) >> 8) / 16777216.0f; }
static float r_uni(Rng *r, float a, float b) { return a + (b - a) * r_01(r); }
static float r_gauss(Rng *r, float sigma) {
    const float u = r_01(r) + 1e-7f, v = r_01(r);
    return sigma * sqrtf(-2 * logf(u)) * cosf(2 * AI_PI * v);
}
static int pts_far(const Pts *a, float x, float z, float gap) {
    for (int i = 0; i < a->n; i++)
        if (hypotf(x - a->p[i * 2], z - a->p[i * 2 + 1]) <= gap) return 0;
    return 1;
}
static void pts_add(Pts *a, float x, float z) {
    if (a->n == a->cap) {
        const int cap = a->cap ? a->cap * 2 : 256;
        float *p = (float *)realloc(a->p, sizeof(float) * 2 * (size_t)cap);
        if (!p) return;
        a->p = p, a->cap = cap;
    }
    a->p[a->n * 2] = x, a->p[a->n * 2 + 1] = z, a->n++;
}

int ai_i_mid(const AiLayout *l, const AiGrid *g, const float *din, float x, float z) {
    const int c = ai_i_cell(g, x, z), fi = g->feature[c];
    if (fi < 0 || l->f[fi].type != AI_PATH || g->part[c] != AI_WALK) return 0;
    float w = l->f[fi].pt[0][3];
    for (int p = 1; p < l->f[fi].point_n; p++) w = fminf(w, l->f[fi].pt[p][3]);
    return din[c] * g->period / N > 0.3f * w;
}

void ai_i_cover(const AiGrid *g, const AiKitModel *m, float cx, float cz, float yaw, float sc, float f, float top, float *own, float *other, float *up_min) {
    const float step = g->period / N, fx = sinf(yaw), fz = cosf(yaw);
    int own_n = 0, other_n = 0;
    float up = 1e9f;
    for (float b = m->lo[2] * sc; b < m->hi[2] * sc; b += step)
        for (float a = m->lo[0] * sc; a < m->hi[0] * sc; a += step) {
            const float wx = cx + fz * a + fx * b, wz = cz - fx * a + fz * b;
            if (wx < g->low || wz < g->low || wx >= g->low + g->period || wz >= g->low + g->period) continue;
            const int c = ai_i_cell(g, wx, wz);
            if (g->part[c] != AI_WALK && g->part[c] != AI_RAMPED) continue;
            const float h = g->h[c];
            if (fabsf(h - f) < 1.5f) own_n++;
            else if (h < top + 0.2f) other_n++;
            if (h > f + 1.5f && h < up) up = h;
        }
    *own = own_n * step * step, *other = other_n * step * step;
    if (up_min) *up_min = up;
}

static float low_walk(const AiGrid *g, const AiKitModel *m, float cx, float cz, float yaw, float sc) {
    const float step = g->period / N, fx = sinf(yaw), fz = cosf(yaw);
    float low = 1e9f;
    for (float b = m->lo[2] * sc; b < m->hi[2] * sc; b += step)
        for (float a = m->lo[0] * sc; a < m->hi[0] * sc; a += step) {
            const float wx = cx + fz * a + fx * b, wz = cz - fx * a + fz * b;
            if (wx < g->low || wz < g->low || wx >= g->low + g->period || wz >= g->low + g->period) continue;
            const int c = ai_i_cell(g, wx, wz);
            if ((g->part[c] == AI_WALK || g->part[c] == AI_RAMPED) && g->h[c] < low) low = g->h[c];
        }
    return low;
}

float ai_i_on_floor(const AiGrid *g, const AiKitModel *m, float ox, float oz, float yaw, float sc, float y0) {
    const float fx = sinf(yaw), fz = cosf(yaw), lo = g->low, hi = g->low + g->period;
    const int w = m->relief ? m->relief_w : (int)ceilf(m->size[0]), d = m->relief ? m->relief_d : (int)ceilf(m->size[2]);
    float area = 0;
    for (int v = 0; v < d; v++)
        for (int u = 0; u < w; u++) {
            const int t = m->relief ? m->relief[v * w + u] : (int)(m->hi[1] * 10);
            if (t <= AI_NO_TOP) continue;
            for (int q = 0; q < 4; q++) {
                const float a = (m->lo[0] + u + 0.25f + 0.5f * (q & 1)) * sc, b = (m->lo[2] + v + 0.25f + 0.5f * (q >> 1)) * sc;
                const float wx = ox + fz * a + fx * b, wz = oz - fx * a + fz * b;
                if (wx < lo || wz < lo || wx >= hi || wz >= hi) continue;
                const int c = ai_i_cell(g, wx, wz);
                if ((g->part[c] == AI_WALK || g->part[c] == AI_RAMPED) && y0 + t * 0.1f * sc > g->h[c] + 0.5f) area += 0.25f * sc * sc;
            }
        }
    return area;
}
static int in_grid(const AiGrid *g, float x, float z) { return x >= g->low && z >= g->low && x < g->low + g->period && z < g->low + g->period; }
static float hat(const Prep *p, float x, float z) { return p->g->h[ai_i_cell(p->g, x, z)]; }
static int is_walk(const Prep *p, float x, float z) { return p->walk[ai_i_cell(p->g, x, z)]; }
static int is_clear(const Prep *p, float x, float z) {
    for (int i = 0; i < p->keep_n; i++)
        if (hypotf(x - p->keep[i][0], z - p->keep[i][1]) <= CLEAR) return 0;
    return 1;
}
static int in_box(const Prep *p, float x, float z) { return x > p->box[0] && z > p->box[1] && x < p->box[2] && z < p->box[3]; }

static void prep_free(Prep *p) {
    free(p->din), free(p->dout), free(p->nx), free(p->nz), free(p->walk), free(p->kind), free(p->edge), free(p->see_lo), free(p->see_hi);
    memset(p, 0, sizeof *p);
}
static int prep_new(Prep *p, const AiLayout *l, const AiGrid *g, const AiKit *k, const float box[4], Rng *r) {
    memset(p, 0, sizeof *p);
    p->l = l, p->g = g, p->k = k, p->step = g->period / N;
    p->box[0] = p->box[1] = g->low, p->box[2] = p->box[3] = g->low + g->period;
    if (box) memcpy(p->box, box, sizeof p->box);
    p->keep[0][0] = l->start[0], p->keep[0][1] = l->start[1], p->keep_n = 1;
    for (int i = 0; i < l->n; i++)
        if (l->f[i].type == AI_LANDMARK || l->f[i].type == AI_GATE) p->keep[p->keep_n][0] = l->f[i].pt[0][0], p->keep[p->keep_n][1] = l->f[i].pt[0][1], p->keep_n++;
    p->din = (float *)malloc(sizeof(float) * NN), p->dout = (float *)malloc(sizeof(float) * NN);
    p->nx = (float *)malloc(sizeof(float) * NN), p->nz = (float *)malloc(sizeof(float) * NN);
    p->walk = (uint8_t *)malloc(NN), p->kind = (uint8_t *)calloc(NN, 1), p->edge = (int *)malloc(sizeof(int) * NN);
    float *sd = (float *)malloc(sizeof(float) * NN);
    if (!p->din || !p->dout || !p->nx || !p->nz || !p->walk || !p->kind || !p->edge || !sd) return free(sd), prep_free(p), 0;
    int walk_n = 0;
    for (int c = 0; c < NN; c++) walk_n += p->walk[c] = g->part[c] == AI_WALK || g->part[c] == AI_RAMPED;
    if (!walk_n) return free(sd), prep_free(p), 0;
    ai_i_edt(p->walk, p->dout, NULL);
    for (int c = 0; c < NN; c++) p->kind[c] = !p->walk[c];
    ai_i_edt(p->kind, p->din, NULL);
    float kern[13], sum = 0;
    for (int t = -6; t <= 6; t++) sum += kern[t + 6] = expf(-0.5f * t * t / 4.0f);
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            float v = 0;
            for (int t = -6; t <= 6; t++) {
                const int q = j + t < 0 ? 0 : j + t >= N ? N - 1 : j + t;
                v += kern[t + 6] * (p->dout[i * N + q] - p->din[i * N + q]);
            }
            p->nx[i * N + j] = v / sum;
        }
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            float v = 0;
            for (int t = -6; t <= 6; t++) v += kern[t + 6] * p->nx[(i + t < 0 ? 0 : i + t >= N ? N - 1 : i + t) * N + j];
            sd[i * N + j] = v / sum;
        }
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            const int j0 = j ? j - 1 : j, j1 = j < N - 1 ? j + 1 : j, i0 = i ? i - 1 : i, i1 = i < N - 1 ? i + 1 : i;
            const float gx = sd[i * N + j1] - sd[i * N + j0], gz = sd[i1 * N + j] - sd[i0 * N + j], len = hypotf(gx, gz) + 1e-9f;
            p->nx[i * N + j] = gx / len, p->nz[i * N + j] = gz / len;
        }
    free(sd);
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            const int c = i * N + j;
            const float x = g->low + (j + 0.5f) * p->step, z = g->low + (i + 0.5f) * p->step;
            p->kind[c] = E_FLAT;
            if (!p->walk[c] || p->din[c] > 1.01f || !in_box(p, x, z)) continue;
            const float o = hat(p, x + p->nx[c] * 5, z + p->nz[c] * 5) - g->h[c];
            p->kind[c] = o > 1.5f ? E_RISE : o < -2.5f && g->part[c] != AI_RAMPED ? E_FALL : E_FLAT;
            p->edge[p->edge_n++] = c;
        }
    for (int i = p->edge_n - 1; i > 0; i--) {
        const int q = (int)(r_u32(r) % (uint32_t)(i + 1)), t = p->edge[i];
        p->edge[i] = p->edge[q], p->edge[q] = t;
    }
    return 1;
}

static int fits(const AiKitModel *m, int group, int rises) {
    return m->group == group && m->scatter == 1 && (rises < 0 || m->rises == rises) && !strstr(m->name, "lava");
}
static long weight(const AiKitModel *m) {
    if (m->group == AI_MASS) return 1;
    if (m->group == AI_WALL) return (long)fmaxf(1.0f, m->size[0] * m->size[2] / 25.0f);   // footprint in 5 m squares
    return m->count < 1 ? 1 : m->count;
}
static const AiKitModel *pick(const AiKit *k, Rng *r, int group, int rises) {
    long total = 0;
    for (int i = 0; i < k->model_n; i++)
        if (fits(&k->models[i], group, rises)) total += weight(&k->models[i]);
    if (!total) return NULL;
    long at = (long)(r_01(r) * (float)total);
    for (int i = 0; i < k->model_n; i++) {
        const AiKitModel *m = &k->models[i];
        if (!fits(m, group, rises)) continue;
        at -= weight(m);
        if (at < 0) return m;
    }
    for (int i = k->model_n - 1; i >= 0; i--)
        if (fits(&k->models[i], group, rises)) return &k->models[i];
    return NULL;
}
static float scale_of(const AiKit *k, Rng *r, int group) {
    const float lo = k->group[group].scale[0], hi = k->group[group].scale[1];
    return lo > 0 && hi >= lo ? r_uni(r, lo, hi) : 1.0f;
}
float ai_i_noise(uint32_t seed, float wave, float x, float z);
float ai_i_low_ground(const AiGrid *g, const AiKitModel *m, float x, float z, float yaw, float sc) {
    const float fx = sinf(yaw), fz = cosf(yaw);
    float low = ai_grid_at(g, x, z);
    for (int i = 0; i < 25; i++) {
        const float a = (m->lo[0] + m->size[0] * (i % 5) / 4.0f) * sc, b = (m->lo[2] + m->size[2] * (i / 5) / 4.0f) * sc;
        const float wx = x + fz * a + fx * b, wz = z - fx * a + fz * b;
        if (wx > g->low && wz > g->low && wx < g->low + g->period && wz < g->low + g->period) low = fminf(low, ai_grid_at(g, wx, wz));
    }
    return low;
}
float ai_i_stands(const AiKitModel *m, float sc) { return fminf(m->bottom, -0.15f * m->size[1] * sc); }
static int has_stance(const AiKitModel *m) { return m->bottom != 0 || m->top != 0; }
static float rad(float deg) { return deg * AI_PI / 180.0f; }

static int put(AiPlace *out, int *n, int cap, const char *name, float x, float y, float z, float rx, float yaw, float rz, float sc, int owner, int solid) {
    if (*n >= cap) return 0;
    AiPlace *a = &out[(*n)++];
    memset(a, 0, sizeof *a);
    snprintf(a->name, sizeof a->name, "%s", name);
    a->pos[0] = x, a->pos[1] = y, a->pos[2] = z, a->rot[0] = rx, a->rot[1] = yaw, a->rot[2] = rz, a->scale = sc;
    a->owner = (uint8_t)owner, a->solid = (uint8_t)solid;
    return 1;
}

static int relief_w(const AiKitModel *m) { return m->relief ? m->relief_w : (int)ceilf(m->size[0]); }
static int relief_d(const AiKitModel *m) { return m->relief ? m->relief_d : (int)ceilf(m->size[2]); }
static float own_top(const AiKitModel *m, const AiPlace *a, float wx, float wz) {
    const float fx = sinf(a->rot[1]), fz = cosf(a->rot[1]), dx = wx - a->pos[0], dz = wz - a->pos[2];
    const float u = (fz * dx - fx * dz) / a->scale - m->lo[0], v = (fx * dx + fz * dz) / a->scale - m->lo[2];
    if (u < 0 || v < 0 || (int)u >= relief_w(m) || (int)v >= relief_d(m)) return -1e9f;
    const int t = m->relief ? m->relief[(int)v * relief_w(m) + (int)u] : (int)(m->hi[1] * 10);
    return t <= AI_NO_TOP ? -1e9f : a->pos[1] + t * 0.1f * a->scale;
}
void ai_i_rock_top(const AiGrid *g, const AiKit *k, const AiPlace *p, int n, float *S) {
    memcpy(S, g->h, sizeof(float) * NN);
    for (int i = 0; i < n; i++) {
        const AiKitModel *m = ai_kit_find(k, p[i].name);
        if (!m || (m->group != AI_WALL && m->group != AI_MASS)) continue;
        const float fx = sinf(p[i].rot[1]), fz = cosf(p[i].rot[1]), sc = p[i].scale, lo = g->low, hi = g->low + g->period;
        for (int v = 0; v < relief_d(m); v++)
            for (int u = 0; u < relief_w(m); u++) {
                const int t = m->relief ? m->relief[v * relief_w(m) + u] : (int)(m->hi[1] * 10);
                if (t <= AI_NO_TOP) continue;
                for (int q = 0; q < 4; q++) {
                    const float a = (m->lo[0] + u + 0.25f + 0.5f * (q & 1)) * sc, b = (m->lo[2] + v + 0.25f + 0.5f * (q >> 1)) * sc;
                    const float wx = p[i].pos[0] + fz * a + fx * b, wz = p[i].pos[2] - fx * a + fz * b;
                    if (wx < lo || wz < lo || wx >= hi || wz >= hi) continue;
                    const int c = ai_i_cell(g, wx, wz);
                    if (p[i].pos[1] + t * 0.1f * sc > S[c]) S[c] = p[i].pos[1] + t * 0.1f * sc;
                }
            }
    }
}
typedef struct { float sx, sz, dx, dz, top, t; } Rim;
static float open_wide(const AiKitModel *m, const AiPlace *a) {
    return (fabsf(sinf(rad(m->open_at))) * m->size[2] + fabsf(cosf(rad(m->open_at))) * m->size[0]) * a->scale;
}
static int rim_of(const AiKitModel *m, const AiPlace *a, float lat, Rim *r) {
    const float at = a->rot[1] + rad(m->open_at), fx = sinf(a->rot[1]), fz = cosf(a->rot[1]), sc = a->scale;
    const float ca = (m->lo[0] + m->hi[0]) / 2 * sc, cb = (m->lo[2] + m->hi[2]) / 2 * sc;
    r->dx = sinf(at), r->dz = cosf(at), r->top = -1e9f, r->t = 0;
    r->sx = a->pos[0] + fz * ca + fx * cb + r->dz * lat, r->sz = a->pos[2] - fx * ca + fz * cb - r->dx * lat;
    for (float t = 0; t < 45; t += 0.5f) {
        const float top = own_top(m, a, r->sx + r->dx * t, r->sz + r->dz * t);
        if (top > -1e8f) r->top = top, r->t = t;
    }
    return r->top > -1e8f;
}
const AiKitModel **ai_i_models(const AiKit *k, const AiPlace *p, int n) {
    const AiKitModel **ms = (const AiKitModel **)malloc(sizeof(*ms) * (size_t)(n > 0 ? n : 1));
    for (int i = 0; ms && i < n; i++) ms[i] = ai_kit_find(k, p[i].name);
    return ms;
}
float ai_i_rim_air(const AiGrid *g, const AiKitModel *const *ms, const AiPlace *walls, int n, int self, const float *ground) {
    const AiPlace *a = &walls[self];
    const AiKitModel *m = ms[self];
    if (!m || m->rim_n <= 0) return 0;
    const float fx = sinf(a->rot[1]), fz = cosf(a->rot[1]), sc = a->scale;
    int air = 0;
    for (int i = 0; i < m->rim_n; i++) {
        const float pa = m->rim[i * 3] * 0.1f * sc, pb = m->rim[i * 3 + 2] * 0.1f * sc;
        const float wx = a->pos[0] + fz * pa + fx * pb, wz = a->pos[2] - fx * pa + fz * pb, wy = a->pos[1] + m->rim[i * 3 + 1] * 0.1f * sc;
        if (!in_grid(g, wx, wz)) continue;
        float cover = ground[ai_i_cell(g, wx, wz)];
        for (int o = 0; o < n && wy - cover > RIM_SEEN; o++) {
            const AiKitModel *om = ms[o];
            if (o == self || !om || (om->group != AI_WALL && om->group != AI_MASS) || !om->relief || fabsf(walls[o].pos[0] - wx) > 90 || fabsf(walls[o].pos[2] - wz) > 90) continue;
            if (om) cover = fmaxf(cover, own_top(om, &walls[o], wx, wz));
        }
        air += wy - cover > RIM_SEEN;
    }
    return (float)air / (float)m->rim_n;
}
int ai_i_open_air(const AiGrid *g, const AiKitModel *m, const AiPlace *a, const float *S, const float *ground) {
    if (m->open_side < OPEN_MIN) return 0;
    const float wide = open_wide(m, a);
    int seen = 0;
    for (int line = -1; line <= 1; line++) {
        Rim r;
        if (!rim_of(m, a, line * wide * 0.3f, &r)) continue;
        float behind = -1e9f;
        for (float t = r.t + 0.6f; t <= r.t + 2.2f; t += 0.5f) {
            const float wx = r.sx + r.dx * t, wz = r.sz + r.dz * t;
            if (!in_grid(g, wx, wz)) { behind = 1e9f; break; }
            const int c = ai_i_cell(g, wx, wz);
            behind = fmaxf(behind, fmaxf(S[c], ground[c]));
        }
        seen += r.top - behind > OPEN_SEEN;
    }
    return seen >= 2;
}
static float hang(const Prep *p, const float *S, const AiKitModel *m, float sc, float yaw, float ox, float oz, float y0) {
    const float fx = sinf(yaw), fz = cosf(yaw), lo = p->g->low, hi = p->g->low + p->g->period;
    const int open = m->open_side >= OPEN_MIN;
    const float oa = sinf(rad(m->open_at)), ob = cosf(rad(m->open_at)), ca = (m->lo[0] + m->hi[0]) / 2 * sc, cb = (m->lo[2] + m->hi[2]) / 2 * sc;
    float most = 0;
    if (m->rim_n > 0) {
        for (int i = 0; i < m->rim_n; i++) {
            const float a = m->rim[i * 3] * 0.1f * sc, b = m->rim[i * 3 + 2] * 0.1f * sc, wx = ox + fz * a + fx * b, wz = oz - fx * a + fz * b;
            if (wx < lo || wz < lo || wx >= hi || wz >= hi) continue;
            if (open && (a - ca) * oa + (b - cb) * ob > 0) continue;
            if (m->rim[i * 3 + 1] * 0.1f > m->lo[1] + m->size[1] * RIM_BASE) continue;
            most = fmaxf(most, y0 + m->rim[i * 3 + 1] * 0.1f * sc - S[ai_i_cell(p->g, wx, wz)]);
        }
        return most;
    }
    if (!m->under) return 0;
    for (int v = 0; v < m->relief_d; v++)
        for (int u = 0; u < m->relief_w; u++) {
            const int t = m->under[v * m->relief_w + u];
            if (t <= AI_NO_TOP) continue;
            const float a = (m->lo[0] + u + 0.5f) * sc, b = (m->lo[2] + v + 0.5f) * sc, wx = ox + fz * a + fx * b, wz = oz - fx * a + fz * b;
            if (wx < lo || wz < lo || wx >= hi || wz >= hi) continue;
            if (open) {
                const int W = m->relief_w, D = m->relief_d;
                const int rim = u == 0 || v == 0 || u == W - 1 || v == D - 1 || m->under[v * W + u - 1] <= AI_NO_TOP || m->under[v * W + u + 1] <= AI_NO_TOP || m->under[(v - 1) * W + u] <= AI_NO_TOP || m->under[(v + 1) * W + u] <= AI_NO_TOP;
                if (!rim || (a - ca) * oa + (b - cb) * ob > 0) continue;
            }
            most = fmaxf(most, y0 + t * 0.1f * sc - S[ai_i_cell(p->g, wx, wz)]);
        }
    return most;
}
typedef struct { float yaw, front, back, mid, wide; } Stand;
int ai_i_faces_cam(const AiLayout *l, const AiKitModel *m, float yaw) {
    if (m->open_side < OPEN_MIN) return 0;
    if (l->view[0] == 0 && l->view[1] == 0) return 1;
    return sinf(yaw + rad(m->open_at)) * l->view[0] + cosf(yaw + rad(m->open_at)) * l->view[1] < CAM_SIDE;
}
static int hole_in(const AiLayout *l, float nx, float nz) { return (l->view[0] == 0 && l->view[1] == 0) || nx * l->view[0] + nz * l->view[1] >= CAM_SIDE; }
static Stand stand_of(const AiKitModel *m, float sc, float nx, float nz, int hole_in, float turn) {
    Stand s;
    s.yaw = (m->open_side < OPEN_MIN ? atan2f(-nx, -nz) : (hole_in ? atan2f(nx, nz) : atan2f(-nx, -nz)) - rad(m->open_at)) + turn;
    const float fx = sinf(s.yaw), fz = cosf(s.yaw);
    float p0 = 1e9f, p1 = -1e9f, q0 = 1e9f, q1 = -1e9f;
    for (int i = 0; i < 4; i++) {
        const float a = (i & 1 ? m->hi[0] : m->lo[0]) * sc, b = (i & 2 ? m->hi[2] : m->lo[2]) * sc;
        const float ox = fz * a + fx * b, oz = -fx * a + fz * b, pp = -(ox * nx + oz * nz), qq = ox * nz - oz * nx;
        p0 = fminf(p0, pp), p1 = fmaxf(p1, pp), q0 = fminf(q0, qq), q1 = fmaxf(q1, qq);
    }
    s.front = p1, s.back = -p0, s.mid = (q0 + q1) / 2, s.wide = q1 - q0;
    return s;
}
static float fit(const Prep *p, float *S, const float *T, const AiKitModel *m, float sc, float yaw, float ox, float oz, float y0, int write, float *bad, float *over) {
    const float fx = sinf(yaw), fz = cosf(yaw), area = 0.25f * sc * sc, lo = p->g->low, hi = p->g->low + p->g->period;
    const int w = m->relief ? m->relief_w : (int)ceilf(m->size[0]), d = m->relief ? m->relief_d : (int)ceilf(m->size[2]);
    float gain = 0;
    *bad = *over = 0;
    for (int v = 0; v < d; v++)
        for (int u = 0; u < w; u++) {
            const int t = m->relief ? m->relief[v * w + u] : (int)(m->hi[1] * 10);
            if (t <= AI_NO_TOP) continue;
            const float top = y0 + t * 0.1f * sc;
            for (int q = 0; q < 4; q++) {
                const float a = (m->lo[0] + u + 0.25f + 0.5f * (q & 1)) * sc, b = (m->lo[2] + v + 0.25f + 0.5f * (q >> 1)) * sc;
                const float wx = ox + fz * a + fx * b, wz = oz - fx * a + fz * b;
                if (wx < lo || wz < lo || wx >= hi || wz >= hi) continue;
                const int c = ai_i_cell(p->g, wx, wz);
                if (p->walk[c]) {
                    if (top > p->g->h[c] + 0.5f) *bad += area;
                    continue;
                }
                if (top <= S[c]) continue;
                if (T[c] > -1e8f) {
                    const float use = fminf(top, T[c] + TOP_OVER) - S[c];
                    if (use > 0 && (!p->seen || p->seen[c])) gain += use * area;
                    if (top > T[c] + 2 * TOP_OVER) *over += (top - T[c] - 2 * TOP_OVER) * area;
                } else *over += (top - S[c]) * area;
                if (write) S[c] = top;
            }
        }
    return gain;
}

static float seen_cut(float a, float b, float H, float *lo, float *hi) {
    if (a > 1e-6f) *hi = fminf(*hi, H + b / a);
    else if (a < -1e-6f) *lo = fmaxf(*lo, H + b / a);
    else if (b < 0) *hi = -1e9f;
    return *lo <= *hi;
}
static void seen_span(const AiLayout *l, float s, float f, float *lo, float *hi) {
    const float H = l->cam[0] > 1 ? l->cam[0] : 18.0f, B = l->cam[1] > 0 ? l->cam[1] : 9.0f, n = sqrtf(H * H + B * B), F = f + B, tv = l->cam[2] > 0.05f ? l->cam[2] : SEEN_TAN, th = tv * SEEN_WIDE;
    *lo = -40.0f, *hi = 80.0f;   // metres over Link's feet
    (void)(seen_cut(B + tv * H, F * (tv * B - H), H, lo, hi) && seen_cut(tv * H - B, F * (tv * B + H), H, lo, hi) && seen_cut(H, F * B - fabsf(s) * n / th, H, lo, hi));
}
static void seen_new(Prep *p) {
    const AiLayout *l = p->l;
    const AiGrid *g = p->g;
    if (l->view[0] == 0 && l->view[1] == 0) return;
    float *lo = (float *)malloc(sizeof(float) * NN), *hi = (float *)malloc(sizeof(float) * NN);
    if (!lo || !hi) {
        free(lo), free(hi);
        return;
    }
    for (int c = 0; c < NN; c++) lo[c] = 1e9f, hi[c] = -1e9f;
    const float vx = l->view[0], vz = l->view[1], reach = 45.0f;
    const int every = (int)fmaxf(1, SEEN_EVERY / p->step), r = (int)(reach / p->step);
    typedef struct { int di, dj; float a, b; } Off;
    Off *off = (Off *)malloc(sizeof(Off) * (size_t)(2 * r + 1) * (size_t)(2 * r + 1));
    int off_n = 0;
    for (int dj = -r; dj <= r && off; dj++)
        for (int di = -r; di <= r; di++) {
            const float dx = di * p->step, dz = dj * p->step, f = dx * vx + dz * vz, s = fmaxf(0, fabsf(dx * vz - dz * vx) - SEEN_PAD);
            float a = 1e9f, b = -1e9f;
            for (int k = -1; k <= 1; k++) {
                float l0, h0;
                seen_span(l, s, f + k * SEEN_PAD, &l0, &h0);
                if (l0 <= h0) a = fminf(a, l0), b = fmaxf(b, h0);
            }
            if (a <= b) off[off_n++] = (Off){di, dj, a, b};
        }
    for (int j = 0; j < N && off; j += every)
        for (int i = 0; i < N; i += every) {
            const int c = j * N + i;
            if (!p->walk[c]) continue;
            const float y = g->h[c];
            for (int o = 0; o < off_n; o++) {
                const int ii = i + off[o].di, jj = j + off[o].dj;
                if (ii < 0 || jj < 0 || ii >= N || jj >= N) continue;
                const int q = jj * N + ii;
                lo[q] = fminf(lo[q], y + off[o].a), hi[q] = fmaxf(hi[q], y + off[o].b);
            }
        }
    free(off);
    p->see_lo = lo, p->see_hi = hi;
}
static int in_from_side(const AiGrid *g, const AiKitModel *m, float sc, float x, float z) {
    const float r = 0.5f * fmaxf(m->size[0], m->size[2]) * sc;
    return x - r > g->low && z - r > g->low && x + r < g->low + g->period && z + r < g->low + g->period;
}
static int is_seen(const Prep *p, float x, float z, float y0, float y1) {
    if (!p->see_lo || !in_grid(p->g, x, z)) return 1;
    const int c = ai_i_cell(p->g, x, z);
    return y1 >= p->see_lo[c] && y0 <= p->see_hi[c];
}

int ai_walls(const AiLayout *l, const AiGrid *g, const AiKit *k, AiPlace *out, int cap) {
    int n = 0;
    for (int i = 0; i < l->n; i++) {
        const AiFeature *f = &l->f[i];
        if (f->type != AI_LANDMARK) continue;
        const AiKitModel *m = ai_kit_find(k, f->model);
        const float y = ai_grid_at(g, f->pt[0][0], f->pt[0][1]) - (m ? m->lo[1] * f->scale : 0);
        if (!put(out, &n, cap, f->model, f->pt[0][0], y, f->pt[0][1], 0, rad(f->yaw), 0, f->scale, AI_OWNER_SHAPE, 1)) return n;
    }
    if (!l->rocks) return n;
    const int first = n;
    Rng r = {l->seed * 2654435761u + 101u};
    Prep p;
    if (!prep_new(&p, l, g, k, NULL, &r)) return n;
    const AiKitGroup *kg = &k->group[AI_WALL];
    const float gap = kg->gap > 0 ? kg->gap : 4.0f, lap = kg->overlap > 0 && kg->overlap < 0.95f ? kg->overlap : 0.58f;
    const float turn = kg->turn > 0 ? rad(kg->turn) : 0.18f;
    const AiKitModel *thin[3] = {NULL, NULL, NULL};
    for (int i = 0; i < k->model_n; i++) {
        const AiKitModel *m = &k->models[i];
        if (!fits(m, AI_WALL, 1)) continue;
        for (int s = 0; s < 3; s++)
            if (!thin[s] || m->size[2] < thin[s]->size[2]) {
                for (int t = 2; t > s; t--) thin[t] = thin[t - 1];
                thin[s] = m;
                break;
            }
    }
    Pts rise = {NULL, 0, 0}, fall = {NULL, 0, 0};
    int full = 0;
    const float row_in = ai_kit_edge(k, k->edge_top, 4.0f);
    float *S = (float *)malloc(sizeof(float) * NN), *T = (float *)malloc(sizeof(float) * NN), *dist = (float *)malloc(sizeof(float) * NN);
    int32_t *src = (int32_t *)malloc(sizeof(int32_t) * NN), *want = (int32_t *)malloc(sizeof(int32_t) * NN);
    int want_n = 0;
    if (!S || !T || !dist || !src || !want) full = 1;
    else {
        memcpy(S, g->h, sizeof(float) * NN);
        ai_i_edt(p.walk, dist, src);
        for (int c = 0; c < NN; c++) {
            T[c] = -1e9f;
            const float d = dist[c] * p.step;
            if (p.walk[c] || g->part[c] == AI_FALL || d > MASS_OUT) continue;
            const int fi = g->feature[src[c]];
            if (p.kind[src[c]] != E_RISE || (fi >= 0 && !l->f[fi].walls)) continue;
            T[c] = g->h[src[c]] + ai_kit_mount(k, d) + fmaxf(0, d - AI_MOUNT_OUT) * MASS_RISE;
            if (l->slope) T[c] = fminf(T[c], g->h[c] + SLOPE_COVER);
            want[want_n++] = c;
        }
        float *up = (float *)malloc(sizeof(float) * NN), *row = (float *)malloc(sizeof(float) * NN);
        if (up && row) {
            const int rr = (int)(BENCH_NEAR / p.step);
            for (int c = 0; c < NN; c++) up[c] = p.walk[c] ? g->h[c] : -1e9f;
            for (int z = 0; z < N; z++)
                for (int x = 0; x < N; x++) {
                    float b = -1e9f;
                    for (int i = x > rr ? x - rr : 0; i <= x + rr && i < N; i++) b = fmaxf(b, up[z * N + i]);
                    row[z * N + x] = b;
                }
            for (int x = 0; x < N; x++)
                for (int z = 0; z < N; z++) {
                    float b = -1e9f;
                    for (int i = z > rr ? z - rr : 0; i <= z + rr && i < N; i++) b = fmaxf(b, row[i * N + x]);
                    up[z * N + x] = b;
                }
            int kept = 0;
            for (int e = 0; e < want_n; e++) {
                const int c = want[e];
                if (up[c] > g->h[src[c]] + BENCH_STEP) T[c] = fminf(T[c], up[c] + BENCH_OVER);
                if (T[c] > g->h[c]) want[kept++] = c;
                else T[c] = -1e9f;
            }
            want_n = kept;
        }
        free(up), free(row);
    }
    uint8_t *seen = NULL;
    if (!full) seen_new(&p);
    if (p.see_lo && (seen = (uint8_t *)calloc(NN, 1))) {
        for (int c = 0; c < NN; c++) seen[c] = p.walk[c] || (T[c] > -1e8f && T[c] >= p.see_lo[c] && g->h[c] <= p.see_hi[c]);
        int kept = 0;
        for (int e = 0; e < want_n; e++)
            if (seen[want[e]]) want[kept++] = want[e];
        want_n = kept, p.seen = seen;
    }
    float *T0 = T ? (float *)malloc(sizeof(float) * NN) : NULL;
    if (T0) memcpy(T0, T, sizeof(float) * NN);
    int32_t *anc = (int32_t *)malloc(sizeof(int32_t) * NN);
    float *ancf = (float *)malloc(sizeof(float) * NN);
    int anc_n = 0;
    for (int e = 0; e < p.edge_n && anc && ancf; e++) {
        const int c = p.edge[e], fi = g->feature[c];
        if (p.kind[c] == E_RISE && !(fi >= 0 && !l->f[fi].walls)) anc[anc_n] = c, ancf[anc_n++] = g->h[c];
    }
    for (int t = 1; t * AI_ROW < AI_MOUNT_OUT && anc && ancf && !full; t++)
        for (int c = 0; c < NN; c++) {
            const float d = dist[c] * p.step;
            if (p.walk[c] || g->part[c] == AI_FALL || d < t * AI_ROW || d >= t * AI_ROW + 1.5f * p.step) continue;
            const int fi = g->feature[src[c]];
            if (seen && !seen[c]) continue;
            if (p.kind[src[c]] == E_RISE && !(fi >= 0 && !l->f[fi].walls)) anc[anc_n] = c, ancf[anc_n++] = g->h[src[c]] + ai_kit_mount(k, d) - row_in;
        }
    for (int i = want_n - 1; i > 0 && !full; i--) {
        const int q = (int)(r_u32(&r) % (uint32_t)(i + 1)), t = want[i];
        want[i] = want[q], want[q] = t;
    }
    Pts mass = {NULL, 0, 0};
    for (int e = 0; e < want_n && !full && S; e++) {
        const int c = want[e];
        const float d = dist[c] * p.step;
        if (d < MASS_FROM || T[c] - S[c] < MASS_NEED) continue;
        const float x = g->low + (c % N + 0.5f) * p.step, z = g->low + (c / N + 0.5f) * p.step, f = g->h[src[c]], nx = p.nx[c], nz = p.nz[c];
        if (!is_clear(&p, x, z) || !pts_far(&mass, x, z, MASS_GAP)) continue;
        const AiKitModel *bq = NULL;
        float best = 0, bx = 0, bz = 0, byaw = 0, by = 0, bsc = 1;
        for (int t = 0; t < MASS_TRY; t++) {
            const AiKitModel *q = pick(k, &r, AI_MASS, -1);
            if (!q) break;
            const float sc = scale_of(k, &r, AI_MASS), h = q->size[1] * sc;
            const Stand s = stand_of(q, sc, nx, nz, hole_in(l, nx, nz), r_uni(&r, -AI_PI, AI_PI) * (q->open_side < OPEN_MIN ? 1.0f : 0.15f));
            const float half = (s.front + s.back) / 2, ox = x + nx * (s.front - half) - nz * s.mid, oz = z + nz * (s.front - half) + nx * s.mid;
            const float top = f + (T[c] - f) * r_uni(&r, 1.0f, 1.25f), y1 = top - h - q->lo[1] * sc;
            const float drop = fmaxf(0, hang(&p, S, q, sc, s.yaw, ox, oz, y1) + SUNK), y0 = y1 - drop;
            float bad, over;
            if (drop > DROP_MOST * h) continue;
            const float gain = fit(&p, S, T, q, sc, s.yaw, ox, oz, y0, 0, &bad, &over);
            if (bad > 0.0f) continue;
            const float score = gain - 2 * over;
            if (score > best) best = score, bq = q, bx = ox, bz = oz, byaw = s.yaw, by = y0, bsc = sc;
        }
        if (!bq || best < MASS_GAIN) continue;
        float bad, over;
        fit(&p, S, T, bq, bsc, byaw, bx, bz, by, 1, &bad, &over);
        pts_add(&mass, x, z);
        if (!put(out, &n, cap, bq->name, bx, by, bz, 0, byaw, 0, bsc, AI_OWNER_SHAPE, 1)) full = 1;
    }
    free(mass.p);
    for (int again = 0; again < 2 && !full && S && T0; again++) {
    if (again) {
        ai_i_rock_top(g, k, out, n, S);
        memcpy(T, T0, sizeof(float) * NN);
        rise.n = 0;
        for (int i = first; i < n; i++) pts_add(&rise, out[i].pos[0], out[i].pos[2]);
    }
    for (int e = 0; e < anc_n && !full && thin[0]; e++) {
        const int c = anc[e];
        const float x = g->low + (c % N + 0.5f) * p.step, z = g->low + (c / N + 0.5f) * p.step, nx = p.nx[c], nz = p.nz[c], f = ancf[e];
        if (!is_clear(&p, x, z) || (!again && !pts_far(&rise, x, z, gap))) continue;
        if (again) {
            float rock = 0;
            for (float d = 0.5f; d <= REFILL_GAP; d += 0.5f)
                if (in_grid(g, x + nx * d, z + nz * d)) rock = fmaxf(rock, S[ai_i_cell(g, x + nx * d, z + nz * d)] - g->h[ai_i_cell(g, x + nx * d, z + nz * d)]);
            if (rock >= 1.5f) continue;
        }
        int done = 0;
        for (int t = 0; t < (again ? 12 : 4) && !done && !full; t++) {
            const AiKitModel *q = pick(k, &r, AI_WALL, 1);
            if (!q || (again && (q->rim_n > 0 || q->open_side >= OPEN_MIN))) continue;
            const float sc = scale_of(k, &r, AI_WALL), h = q->size[1] * sc;
            const Stand s = stand_of(q, sc, nx, nz, hole_in(l, nx, nz), r_gauss(&r, turn * 0.6f));
            if (!pts_far(&rise, x, z, fmaxf(1.0f, s.wide * (1 - lap)))) continue;
            for (float near = -WALL_IN; near < 0.1f && !done; near += 0.75f) {
                const float top = f + ai_kit_edge(k, k->edge_top, near + (s.front + s.back) / 2) * r_uni(&r, 1.05f, 1.4f), base = fminf(top - h, f - 0.5f);
                const float ox = x + nx * (near + s.front) - nz * s.mid, oz = z + nz * (near + s.front) + nx * s.mid, y1 = base - q->lo[1] * sc;
                const float drop = fmaxf(0, hang(&p, S, q, sc, s.yaw, ox, oz, y1) + SUNK), y0 = y1 - drop;
                float bad, over;
                if (drop > DROP_MOST * h) continue;
                const float gain = fit(&p, S, T, q, sc, s.yaw, ox, oz, y0, 0, &bad, &over);
                if (bad > 3.0f || gain < 40.0f || over > gain) continue;
                fit(&p, S, T, q, sc, s.yaw, ox, oz, y0, 1, &bad, &over);
                pts_add(&rise, x, z);
                done = 1;
                if (!put(out, &n, cap, q->name, ox, y0, oz, 0, s.yaw, 0, sc, AI_OWNER_SHAPE, 1)) full = 1;
            }
        }
    }
    if (again) break;
    for (int i = want_n - 1; i > 0; i--) {
        const int q = (int)(r_u32(&r) % (uint32_t)(i + 1)), t = want[i];
        want[i] = want[q], want[q] = t;
    }
    for (int e = 0; e < want_n && !full && thin[0]; e++) {
        const int c = want[e];
        if (dist[c] * p.step > FILL_OUT || T[c] - S[c] < FILL_FROM + FILL_FAR * fminf(dist[c] * p.step, 6.0f)) continue;
        const float x = g->low + (c % N + 0.5f) * p.step, z = g->low + (c / N + 0.5f) * p.step, f = g->h[src[c]];
        if (!is_clear(&p, x, z)) continue;
        const AiKitModel *q = pick(k, &r, AI_WALL, 1);
        const float sc = scale_of(k, &r, AI_WALL), h = q->size[1] * sc;
        const float top = fminf(f + (T[c] - f) * r_uni(&r, 1.05f, 1.35f), g->h[c] - 1.0f + h), y1 = top - h - q->lo[1] * sc;
        float best = 0, bx = 0, bz = 0, byaw = 0, by = 0;
        for (int o = 0; o < 3; o++) {
            const float nx = p.nx[c], nz = p.nz[c];
            const Stand s = stand_of(q, sc, nx, nz, hole_in(l, nx, nz), r_gauss(&r, 0.3f));
            const float half = (s.front + s.back) / 2, ox = x + nx * (s.front - half) - nz * s.mid, oz = z + nz * (s.front - half) + nx * s.mid;
            float bad, over;
            const float drop = fmaxf(0, hang(&p, S, q, sc, s.yaw, ox, oz, y1) + SUNK), y0 = y1 - drop;
            if (drop > DROP_MOST * h) continue;
            const float gain = fit(&p, S, T, q, sc, s.yaw, ox, oz, y0, 0, &bad, &over);
            if (bad > 0.0f || gain < FILL_GAIN) continue;
            const float hx = x + nx * (half + 1), hz = z + nz * (half + 1), bare = q->open_side < OPEN_MIN || !in_grid(g, hx, hz) ? 0 : fmaxf(0, top - drop - S[ai_i_cell(g, hx, hz)] - TOP_OVER);
            const float score = gain - 2 * over - (ai_i_faces_cam(l, q, s.yaw) ? bare * s.wide * 3 : 0);
            if (score > best) best = score, bx = ox, bz = oz, byaw = s.yaw, by = y0;
        }
        if (best < FILL_GAIN) continue;
        float bad, over;
        fit(&p, S, T, q, sc, byaw, bx, bz, by, 1, &bad, &over);
        if (!put(out, &n, cap, q->name, bx, by, bz, 0, byaw, 0, sc, AI_OWNER_SHAPE, 1)) full = 1;
    }
    for (int round = 0; round < 4 && S && T && !full; round++) {
        ai_i_rock_top(g, k, out, n, S);
        memcpy(T, g->h, sizeof(float) * NN);
        int kept = first;
        const AiKitModel **ms = ai_i_models(k, out, n);
        uint8_t *drop = (uint8_t *)calloc((size_t)(n > 0 ? n : 1), 1);
        for (int i = first; i < n && ms && drop; i++)
            drop[i] = ms[i] && ai_i_faces_cam(l, ms[i], out[i].rot[1]) && (ai_i_open_air(g, ms[i], &out[i], S, T) || ai_i_rim_air(g, ms, out, n, i, T) > RIM_MOST);
        for (int i = first; i < n; i++)
            if (!drop || !drop[i]) out[kept++] = out[i];
        free((void *)ms), free(drop);
        if (kept == n) break;
        n = kept;
    }
    }
    free(T0), free(anc), free(ancf), free(seen);
    p.seen = NULL;
    free(S), free(T), free(dist), free(src), free(want);
    for (int e = 0; e < p.edge_n && !full; e++) {
        const int c = p.edge[e], fi = g->feature[c];
        if (p.kind[c] != E_FALL || (fi >= 0 && !l->f[fi].walls)) continue;
        const float x = g->low + (c % N + 0.5f) * p.step, z = g->low + (c / N + 0.5f) * p.step, nx = p.nx[c], nz = p.nz[c], f = g->h[c];
        if (!is_clear(&p, x, z) || !pts_far(&fall, x, z, FALL_GAP)) continue;
        const AiKitModel *m = NULL;
        float sc = 1, yaw = 0, top = 0, cx = 0, cz = 0, own, other;
        for (int t = 0; t < FALL_TRY && !m; t++) {
            const AiKitModel *q = pick(k, &r, AI_WALL, 0);
            if (!q) break;
            sc = scale_of(k, &r, AI_WALL);
            const Stand st = stand_of(q, sc, -nx, -nz, hole_in(l, -nx, -nz), r_gauss(&r, turn));
            yaw = st.yaw;
            const float under = r_uni(&r, 1.2f, 3.0f);
            for (float out_by = 1.6f; out_by < 6.0f && !m; out_by += 1.5f) {
                cx = x + nx * (out_by + st.back) + nz * st.mid, cz = z + nz * (out_by + st.back) - nx * st.mid;
                top = fminf(f, low_walk(g, q, cx, cz, yaw, sc)) - under;
                ai_i_cover(g, q, cx, cz, yaw, sc, f, top, &own, &other, NULL);
                if (!in_from_side(g, q, sc, cx, cz) || p.walk[ai_i_cell(g, cx, cz)]) continue;
                if (ai_i_faces_cam(l, q, yaw)) break;
                if (own <= FALL_UNDER * q->size[0] * q->size[2] * sc * sc && other <= 0 && is_seen(&p, cx, cz, top - q->size[1] * sc, top)) m = q;
            }
        }
        if (!m) continue;
        pts_add(&fall, x, z);
        if (!put(out, &n, cap, m->name, cx, top - m->hi[1] * sc, cz, r_gauss(&r, 0.05f), yaw, 0, sc, AI_OWNER_SHAPE, 1)) break;
        float tier = top - m->size[1] * sc * r_uni(&r, 0.55f, 0.75f);
        for (int t = 0; t < FALL_TIERS && tier > f - FALL_DEEP && !full; t++) {
            const AiKitModel *m2 = pick(k, &r, AI_WALL, 0);
            if (!m2) break;
            const float sc2 = scale_of(k, &r, AI_WALL), out_by = (f - tier) / FALL_K + 1.6f + r_uni(&r, -0.5f, 1.0f), side = r_uni(&r, -2, 2);
            const Stand st = stand_of(m2, sc2, -nx, -nz, hole_in(l, -nx, -nz), r_gauss(&r, 0.3f));
            const float y2 = st.yaw, ux = x + nx * (out_by + st.back) + nz * (st.mid + side), uz = z + nz * (out_by + st.back) - nx * (st.mid + side);
            if (ai_i_faces_cam(l, m2, y2)) continue;
            if (!in_from_side(g, m2, sc2, ux, uz) || tier < hat(&p, ux, uz) + 1.0f || p.walk[ai_i_cell(g, ux, uz)] || !is_seen(&p, ux, uz, tier - m2->size[1] * sc2, tier)) break;
            ai_i_cover(g, m2, ux, uz, y2, sc2, f, tier, &own, &other, NULL);
            if (other > 0) break;
            if (!put(out, &n, cap, m2->name, ux, tier - m2->hi[1] * sc2, uz, r_gauss(&r, 0.05f), y2, 0, sc2, AI_OWNER_SHAPE, 1)) full = 1;
            tier -= m2->size[1] * sc2 * r_uni(&r, 0.55f, 0.75f);
        }
    }
    float *pd = (float *)malloc(sizeof(float) * NN);
    int32_t *ps = (int32_t *)malloc(sizeof(int32_t) * NN);
    if (pd && ps && !full) {
        ai_i_edt(p.walk, pd, ps);
        Pts spire = {NULL, 0, 0};
        for (float sz = g->low + SPIRE_GAP / 2; sz < g->low + g->period && !full; sz += SPIRE_GAP)
            for (float sx = g->low + SPIRE_GAP / 2; sx < g->low + g->period && !full; sx += SPIRE_GAP) {
                const float x = sx + r_uni(&r, -SPIRE_GAP / 3, SPIRE_GAP / 3), z = sz + r_uni(&r, -SPIRE_GAP / 3, SPIRE_GAP / 3);
                if (!in_grid(g, x, z)) continue;
                const int c = ai_i_cell(g, x, z);
                if (g->part[c] != AI_FALL || pd[c] * p.step < SPIRE_FROM) continue;
                const float rim = g->h[ps[c]], ground = g->h[c];
                if (rim - ground < SPIRE_UNDER_MIN + 6.0f) continue;
                const AiKitModel *m = pick(k, &r, AI_WALL, -1);
                if (!m) break;
                const float sc = scale_of(k, &r, AI_WALL), top = fminf(rim - r_uni(&r, SPIRE_UNDER_MIN, SPIRE_UNDER_MAX), ground + m->size[1] * sc * 0.85f);
                if (top < ground + 4.0f || !is_seen(&p, x, z, ground, top) || !pts_far(&spire, x, z, SPIRE_GAP * 0.6f)) continue;
                float own, other;
                const float yaw = m->open_side < OPEN_MIN || (l->view[0] == 0 && l->view[1] == 0) ? r_uni(&r, 0, 2 * AI_PI) : atan2f(l->view[0], l->view[1]) - rad(m->open_at) + r_gauss(&r, 0.3f);
                if (!in_from_side(g, m, sc, x, z)) continue;
                ai_i_cover(g, m, x, z, yaw, sc, rim, top, &own, &other, NULL);
                if (own > 0 || other > 0) continue;
                pts_add(&spire, x, z);
                if (!put(out, &n, cap, m->name, x, top - m->hi[1] * sc, z, 0, yaw, 0, sc, AI_OWNER_SHAPE, 1)) full = 1;
            }
        free(spire.p);
    }
    float *rock = (float *)malloc(sizeof(float) * NN);
    for (int pass = 0; pass < BARE_PASSES && rock && !full; pass++) {
        ai_i_rock_top(g, k, out, n, rock);
        Pts bare = {NULL, 0, 0};
        const int every = (int)(BARE_GAP / p.step / 2) + 1, at = (int)(r_u32(&r) % (unsigned)every);
        for (int iz = 1 + at; iz < N - 1 && !full; iz += every)
            for (int ix = 1 + (at * 7 + iz) % every; ix < N - 1 && !full; ix += every) {
                const int c = iz * N + ix;
                if (p.walk[c] || rock[c] > g->h[c] + 0.5f) continue;
                const float gx = (g->h[c + 1] - g->h[c - 1]) / (2 * p.step), gz = (g->h[c + N] - g->h[c - N]) / (2 * p.step), gl = sqrtf(gx * gx + gz * gz);
                const float x = g->low + (ix + 0.5f) * p.step, z = g->low + (iz + 0.5f) * p.step;
                if (gl < BARE_STEEP || !is_seen(&p, x, z, g->h[c], g->h[c]) || !pts_far(&bare, x, z, BARE_GAP)) continue;
                const float ux = gx / gl, uz = gz / gl;
                for (int t = 0; t < BARE_TRY; t++) {
                    const AiKitModel *m = pick(k, &r, AI_WALL, 0);
                    if (!m) break;
                    const float sc = scale_of(k, &r, AI_WALL);
                    const Stand st = stand_of(m, sc, ux, uz, hole_in(l, ux, uz), r_gauss(&r, 0.3f));
                    const float back = r_uni(&r, 0.5f, 2.0f), cx = x - ux * (st.back - back) - uz * st.mid, cz = z - uz * (st.back - back) + ux * st.mid;
                    if (!in_from_side(g, m, sc, cx, cz)) continue;
                    const float fx = sinf(st.yaw), fz = cosf(st.yaw);
                    float low = 1e9f;
                    for (int q = 0; q < 9; q++) {
                        const float a = (m->lo[0] + (m->hi[0] - m->lo[0]) * (0.1f + 0.4f * (q % 3))) * sc, b = (m->lo[2] + (m->hi[2] - m->lo[2]) * (0.1f + 0.4f * (q / 3))) * sc;
                        const float wx = cx + fz * a + fx * b, wz = cz - fx * a + fz * b;
                        if (in_grid(g, wx, wz)) low = fminf(low, hat(&p, wx, wz));
                    }
                    const float want = hat(&p, x + ux * back, z + uz * back) + r_uni(&r, 0.3f, 2.0f);
                    const float y0 = fminf(want - m->hi[1] * sc, low - SUNK - m->lo[1] * sc);
                    if (y0 + m->hi[1] * sc < g->h[c] + 1.0f || ai_i_on_floor(g, m, cx, cz, st.yaw, sc, y0) > 0) continue;
                    if (!is_seen(&p, cx, cz, y0 + m->lo[1] * sc, y0 + m->hi[1] * sc)) continue;
                    pts_add(&bare, x, z);
                    if (!put(out, &n, cap, m->name, cx, y0, cz, 0, st.yaw, 0, sc, AI_OWNER_SHAPE, 1)) full = 1;
                    break;
                }
            }
        free(bare.p);
    }
    free(rock);
    free(pd), free(ps);
    free(rise.p), free(fall.p);
    prep_free(&p);
    return n;
}

#define STONE_BAND 1.5f     // metres in from a path's edge where loose stones lie
#define STONE_SHARE 0.06f   // share of the kit's stone clumps per m2 that dress paints
#define FOL_SHARE 0.35f     // share of the kit's other clumps per m2 that dress paints
#define MOSS_FROM 8.0f      // metres from the walk area where moss grows on slopes
#define MOSS_SLOPE_LO 0.3f  // rise per metre: flatter ground gets no moss
#define MOSS_SLOPE_HI 1.2f  // rise per metre: steeper ground gets no moss
#define MOSS_SHARE 0.25f    // share of the moss cells that get a clump
#define FEET_SHARE 0.5f     // share of rock feet that get moss or grass
static void clump(AiClump *clumps, int cap, int *n, const char *kind, float x, float z, Rng *r) {
    if (*n >= cap) return;
    AiClump *c = &clumps[(*n)++];
    memset(c, 0, sizeof *c);
    snprintf(c->kind, sizeof c->kind, "%s", kind);
    c->x = x, c->z = z, c->count = 3 + (int)(r_u32(r) % 12u), c->radius = 0.7f;
}

int ai_dress(const AiLayout *l, const AiGrid *g, const AiKit *k, const AiPlace *walls, int wall_n, const float box[4],
             AiPlace *out, int cap, AiClump *clumps, int clump_cap, int *clump_n) {
    static const int groups[4] = {AI_BLOCK, AI_ROCK, AI_PEBBLE, AI_PROP};
    static const float gap0[4] = {3.0f, 2.2f, 1.5f, 12.0f}, band0[4] = {1.8f, 1.5f, 1.5f, 1.2f}, tilt0[4] = {0.25f, 0.4f, 0.4f, 0.0f};
    int n = 0, cn = 0, full = 0;
    const float dens = l->density > 0 ? l->density : 1;
    if (clump_n) *clump_n = 0;
    Rng r = {l->seed * 2246822519u + 211u};
    Prep p;
    if (!prep_new(&p, l, g, k, box, &r)) return 0;
    seen_new(&p);
    Pts anchors[4] = {{NULL, 0, 0}, {NULL, 0, 0}, {NULL, 0, 0}, {NULL, 0, 0}}, feet = {NULL, 0, 0};
    for (int e = 0; e < p.edge_n && !full; e++) {
        const int c = p.edge[e], kd = p.kind[c];
        const float x = g->low + (c % N + 0.5f) * p.step, z = g->low + (c / N + 0.5f) * p.step, nx = p.nx[c], nz = p.nz[c];
        if (g->part[c] == AI_RAMPED || !is_clear(&p, x, z)) continue;
        for (int s = 0; s < 4 && !full; s++) {
            const int grp = groups[s];
            const AiKitGroup *kg = &k->group[grp];
            const float gap = kg->gap > 0 ? kg->gap : gap0[s], band = kg->band > 0 ? kg->band : band0[s];
            if (kg->per_m <= 0 || (grp == AI_PROP && kd == E_FALL) || !pts_far(&anchors[s], x, z, gap)) continue;
            pts_add(&anchors[s], x, z);
            const float want = kg->per_m * gap / PARKING * dens;
            const int count = (int)want + (r_01(&r) < want - (float)(int)want);
            for (int q = 0; q < count; q++) {
                const AiKitModel *m = pick(k, &r, grp, -1);
                if (!m) break;
                const float sc = scale_of(k, &r, grp), lx = r_uni(&r, -gap / 2, gap / 2), up = r_01(&r);
                float d = r_uni(&r, 0, band);
                if (grp == AI_BLOCK) d = r_uni(&r, -0.5f, band);
                else if (grp == AI_PROP) d = r_uni(&r, 0.3f, fmaxf(0.4f, band));
                else if (up < 0.33f) d = -r_uni(&r, 1.0f, 4.0f);
                const float px = x - nx * d - nz * lx, pz = z - nz * d + nx * lx;
                const float spin = r_uni(&r, 0, 2 * AI_PI), face = atan2f(-nx, -nz) + r_gauss(&r, 0.5f), lift = r_01(&r), wob = r_uni(&r, -0.15f, 0.15f);
                const float tilt = fminf(m->tilt > 0 ? rad(m->tilt) : tilt0[s], TILT_MOST), rx = fmaxf(-TILT_MOST, fminf(TILT_MOST, r_gauss(&r, tilt))), rz = fmaxf(-TILT_MOST, fminf(TILT_MOST, r_gauss(&r, tilt)));
                const float lean = 0.5f * fmaxf(m->size[0], m->size[2]) * sc * (fabsf(sinf(rx)) + fabsf(sinf(rz)));
                const float gnd = ai_i_low_ground(g, m, px, pz, grp == AI_PROP ? face : spin, sc) - (grp == AI_PROP ? 0 : lean);
                if (!in_box(&p, px, pz) || !is_clear(&p, px, pz) || ai_i_mid(l, g, p.din, px, pz)) continue;
                if (g->part[ai_i_cell(g, px, pz)] == AI_FALL) continue;
                if (!is_walk(&p, px, pz) && (grp == AI_PROP || (grp == AI_BLOCK && kd != E_RISE))) continue;
                float y, top;
                if (has_stance(m)) top = ai_i_stands(m, sc) + wob + m->size[1] * sc, y = gnd + top - m->hi[1] * sc;
                else if (grp == AI_BLOCK) top = fminf(0.3f + 1.3f * lift, 0.85f * m->size[1] * sc), y = gnd + top - m->hi[1] * sc;
                else if (grp == AI_PROP) top = m->size[1] * sc, y = gnd - m->lo[1] * sc - 0.05f;
                else top = fminf(0.05f + 0.45f * lift, 0.85f * m->size[1] * sc), y = gnd + top - m->hi[1] * sc;
                if (y + m->hi[1] * sc < ai_grid_at(g, px, pz) + 0.2f || !is_seen(&p, px, pz, y + m->lo[1] * sc, y + m->hi[1] * sc)) continue;
                if (!put(out, &n, cap, m->name, px, y, pz, rx, grp == AI_PROP ? face : spin, rz, sc, AI_OWNER_DRESS, grp == AI_BLOCK && top > 0.9f)) { full = 1; break; }
                if (grp == AI_BLOCK || grp == AI_ROCK) pts_add(&feet, px, pz);
            }
        }
    }
    const AiKitGroup *tg = &k->group[AI_TREE];
    float *rock = (float *)malloc(sizeof(float) * NN);
    if (rock) ai_i_rock_top(g, k, walls, wall_n, rock);
    for (int i = 0; i < wall_n && !full && tg->per_m > 0; i++) {
        const AiPlace *w = &walls[i];
        const AiKitModel *wm = ai_kit_find(k, w->name);
        if (!wm || wm->group != AI_WALL || wm->rises != 1) continue;
        const int wc = ai_i_cell(g, w->pos[0], w->pos[2]);
        const float fx = -p.nx[wc], fz = -p.nz[wc], lap = k->group[AI_WALL].overlap;
        float to_floor = -1;
        for (float t = 0; t < 30 && to_floor < 0; t += 0.5f)
            if (in_grid(g, w->pos[0] + fx * t, w->pos[2] + fz * t) && is_walk(&p, w->pos[0] + fx * t, w->pos[2] + fz * t)) to_floor = t;
        if (to_floor < 0.5f) continue;
        const float x = w->pos[0] + fx * (to_floor - 0.5f), z = w->pos[2] + fz * (to_floor - 0.5f);
        const float chance = dens * tg->per_m * wm->size[0] * w->scale * (1 - (lap > 0 && lap < 0.95f ? lap : 0.58f));
        const float roll = r_01(&r), turn = r_gauss(&r, 0.3f), lean = r_uni(&r, 50, 75), vary = r_uni(&r, 0.85f, 1.15f);
        const AiKitModel *m = pick(k, &r, AI_TREE, -1);
        if (!m || roll >= chance || !in_box(&p, x, z) || !is_clear(&p, x, z) || p.dout[ai_i_cell(g, x, z)] * p.step > 2.0f) continue;
        const float gnd = hat(&p, x, z);
        float tx = 0, tz = 0, y = 0;
        int found = 0;
        for (float t = 0.5f; t < 8 && rock && !found; t += 0.5f) {
            tx = x - fx * t, tz = z - fz * t;
            if (!in_grid(g, tx, tz) || !in_box(&p, tx, tz)) break;
            const float face = rock[ai_i_cell(g, tx, tz)];
            if (face < gnd + 3.0f) continue;
            tx -= fx * TREE_BACK, tz -= fz * TREE_BACK;
            if (!in_grid(g, tx, tz) || !in_box(&p, tx, tz)) break;
            y = rock[ai_i_cell(g, tx, tz)] - 0.3f, found = y >= gnd + 3.0f;
            break;
        }
        if (!found) continue;
        const float sc = scale_of(k, &r, AI_TREE);
        if (!is_seen(&p, tx, tz, y, y + m->size[1] * sc)) continue;
        if (!put(out, &n, cap, m->name, tx, y, tz, rad(fminf(m->tilt > 0 ? m->tilt * vary : lean, TREE_LEAN)), atan2f(fx, fz) + turn, 0, sc, AI_OWNER_DRESS, 0)) full = 1;
    }
    free(rock);
    const float top_grid = TOP_GRID / sqrtf(dens);
    for (float tz0 = g->low + top_grid / 2; tz0 < g->low + g->period && !full; tz0 += top_grid)
        for (float tx0 = g->low + top_grid / 2; tx0 < g->low + g->period && !full; tx0 += top_grid) {
            const float x = tx0 + r_uni(&r, -top_grid / 2, top_grid / 2), z = tz0 + r_uni(&r, -top_grid / 2, top_grid / 2);
            const int grp = AI_ROCK;
            const AiKitModel *m = pick(k, &r, grp, -1);
            const float sc = scale_of(k, &r, grp), spin = r_uni(&r, 0, 2 * AI_PI), show = r_uni(&r, 0.5f, 0.8f);
            if (!m || !in_grid(g, x, z) || !in_box(&p, x, z) || ai_i_noise(l->seed + 23, 28.0f, x, z) < TOP_NOISE) continue;
            const int c = ai_i_cell(g, x, z);
            if (p.walk[c] || g->part[c] == AI_FALL || p.dout[c] * p.step < TOP_FROM) continue;
            const float y = ai_i_low_ground(g, m, x, z, spin, sc) + show * m->size[1] * sc - m->hi[1] * sc;
            if (y + m->hi[1] * sc < ai_grid_at(g, x, z) + 0.3f || !is_seen(&p, x, z, y + m->lo[1] * sc, y + m->hi[1] * sc)) continue;
            if (!put(out, &n, cap, m->name, x, y, z, 0, spin, 0, sc, AI_OWNER_DRESS, grp == AI_BLOCK)) full = 1;
        }
    if (clumps && clump_cap > 0 && k->foliage_n > 0) {
        int *pool = (int *)malloc(sizeof(int) * NN);
        for (int fo = 0; fo < k->foliage_n && pool; fo++) {
            const AiKitFoliage *kf = &k->foliage[fo];
            const int stone = !strncmp(kf->kind, "Stone", 5);
            const float band = stone ? STONE_BAND : kf->band > 0 ? kf->band : 2.5f;
            int pool_n = 0;
            for (int i = 1; i < N - 1; i++)
                for (int j = 1; j < N - 1; j++) {
                    const int c = i * N + j;
                    const float x = g->low + (j + 0.5f) * p.step, z = g->low + (i + 0.5f) * p.step;
                    if (!in_box(&p, x, z)) continue;
                    if (p.walk[c]) {
                        if (p.din[c] * p.step > band || g->part[c] == AI_RAMPED) continue;
                    } else if (stone) {
                        continue;
                    } else {
                        const float slope = hypotf(g->h[c + 1] - g->h[c - 1], g->h[c + N] - g->h[c - N]) / (2 * p.step);
                        if (g->part[c] == AI_FALL || p.dout[c] * p.step > 4.0f || slope > 1.428f) continue;   // 1.428: the slope of 55 degrees
                    }
                    pool[pool_n++] = c;
                }
            const int want = (int)(kf->per_m2 * (stone ? STONE_SHARE : FOL_SHARE) * (float)pool_n * p.step * p.step);
            for (int q = 0; q < want && pool_n; q++) {
                const int c = pool[r_u32(&r) % (uint32_t)pool_n];
                const float x = g->low + (c % N + r_01(&r)) * p.step, z = g->low + (c / N + r_01(&r)) * p.step;
                if (is_clear(&p, x, z)) clump(clumps, clump_cap, &cn, kf->kind, x, z, &r);
            }
        }
        int moss_n = 0;
        for (int i = 1; i < N - 1 && pool; i++)
            for (int j = 1; j < N - 1; j++) {
                const int c = i * N + j;
                const float x = g->low + (j + 0.5f) * p.step, z = g->low + (i + 0.5f) * p.step;
                if (!in_box(&p, x, z) || p.walk[c] || g->part[c] == AI_FALL || p.dout[c] * p.step > MOSS_FROM) continue;
                const float slope = hypotf(g->h[c + 1] - g->h[c - 1], g->h[c + N] - g->h[c - N]) / (2 * p.step);
                if (slope < MOSS_SLOPE_LO || slope > MOSS_SLOPE_HI) continue;
                pool[moss_n++] = c;
            }
        for (int q = 0, want = (int)(MOSS_SHARE * (float)moss_n); q < want && moss_n; q++) {
            const int c = pool[r_u32(&r) % (uint32_t)moss_n];
            const float x = g->low + (c % N + r_01(&r)) * p.step, z = g->low + (c / N + r_01(&r)) * p.step;
            if (is_clear(&p, x, z)) clump(clumps, clump_cap, &cn, "Moss", x, z, &r);
        }
        free(pool);
        for (int i = 0; i < feet.n; i++) {
            const float roll = r_01(&r), ox = r_uni(&r, -1, 1), oz = r_uni(&r, -1, 1);
            if (roll < FEET_SHARE && !ai_i_mid(l, g, p.din, feet.p[i * 2] + ox, feet.p[i * 2 + 1] + oz)) clump(clumps, clump_cap, &cn, roll < FEET_SHARE / 2 ? "Moss" : "Turf", feet.p[i * 2] + ox, feet.p[i * 2 + 1] + oz, &r);
        }
    }
    if (clump_n) *clump_n = cn;
    for (int s = 0; s < 4; s++) free(anchors[s].p);
    free(feet.p);
    prep_free(&p);
    return n;
}
