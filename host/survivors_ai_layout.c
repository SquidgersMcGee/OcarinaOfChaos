#include "survivors_ai.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N AI_N
#define NN (AI_N * AI_N)
#define BOX 125.0f        // metres from the level's centre to its side, until ai_layout_box gives the level's box
#define K_ROCK 2.5f       // metres up a metre, rock from a floor
#define K_DROP 3.5f       // metres up a metre, a drop's side and the step limit
#define NEAR_BLUR 7.0f   // metres: the rock outside takes its base height from the floors this far round, with no step between two floors
#define MESA_FROM 4.0f    // metres from a floor: the kit's ground profile up to here, then the ground under the rock face
#define NOISE_M 0.8f
#define LIP 1.4f
#define CLIMB 0.7f        // the steepest slope Link walks
#define SLOPE_WIDE 30.0f  // metres: the land's height follows the floors' heights this far round
#define SLOPE_NEAR 14.0f  // metres from a floor where the bank begins to go into the land
#define SLOPE_BLEND 12.0f // metres over which it goes
#define SLOPE_FALL 1.2f   // metres down a metre, the land under a path's downhill edge
#define WALL_C 6.0f       // metres at the box's side with no floor

void ai_i_edt(const uint8_t *set, float *dist, int32_t *src);
int ai_i_cell(const AiGrid *g, float x, float z);
float ai_i_noise(uint32_t seed, float wave, float x, float z);

void ai_i_edt(const uint8_t *set, float *dist, int32_t *src) {
    int *row = (int *)malloc(sizeof(int) * NN), *v = (int *)malloc(sizeof(int) * N);
    double *z = (double *)malloc(sizeof(double) * (N + 1)), *f = (double *)malloc(sizeof(double) * N);
    if (!row || !v || !z || !f) {
        for (int i = 0; i < NN; i++) dist[i] = 1e9f;
        free(row), free(v), free(z), free(f);
        return;
    }
    for (int j = 0; j < N; j++) {
        int last = -1;
        for (int i = 0; i < N; i++) {
            if (set[i * N + j]) last = i;
            row[i * N + j] = last;
        }
        last = -1;
        for (int i = N - 1; i >= 0; i--) {
            if (set[i * N + j]) last = i;
            const int up = row[i * N + j];
            if (last >= 0 && (up < 0 || last - i < i - up)) row[i * N + j] = last;
        }
    }
    for (int i = 0; i < N; i++) {
        int k = -1;
        for (int q = 0; q < N; q++) {
            const int r = row[i * N + q];
            if (r < 0) continue;
            f[q] = (double)(i - r) * (i - r);
            double s = 0;
            while (k >= 0) {
                s = ((f[q] + (double)q * q) - (f[v[k]] + (double)v[k] * v[k])) / (2.0 * (q - v[k]));
                if (s > z[k]) break;
                k--;
            }
            k++;
            v[k] = q, z[k] = k ? s : -1e30, z[k + 1] = 1e30;
        }
        if (k < 0) {
            for (int j = 0; j < N; j++) {
                dist[i * N + j] = 1e9f;
                if (src) src[i * N + j] = -1;
            }
            continue;
        }
        int m = 0;
        for (int j = 0; j < N; j++) {
            while (z[m + 1] < j) m++;
            const int q = v[m];
            dist[i * N + j] = (float)sqrt((double)(j - q) * (j - q) + f[q]);
            if (src) src[i * N + j] = row[i * N + q] * N + q;
        }
    }
    free(row), free(v), free(z), free(f);
}

int ai_i_cell(const AiGrid *g, float x, float z) {
    int j = (int)floorf((x - g->low) / g->period * N), i = (int)floorf((z - g->low) / g->period * N);
    j = j < 0 ? 0 : j >= N ? N - 1 : j, i = i < 0 ? 0 : i >= N ? N - 1 : i;
    return i * N + j;
}

static float lattice(uint32_t seed, int ix, int iz) {
    uint32_t x = seed ^ ((uint32_t)ix * 0x9e3779b1u) ^ ((uint32_t)iz * 0x85ebca77u);
    x ^= x >> 16, x *= 0x7feb352du, x ^= x >> 15, x *= 0x846ca68bu, x ^= x >> 16;
    return (float)(x & 0xffffff) / 8388607.5f - 1.0f;
}
float ai_i_noise(uint32_t seed, float wave, float x, float z) {
    const float u = x / wave, w = z / wave, fu = floorf(u), fw = floorf(w);
    const int ix = (int)fu, iz = (int)fw;
    float a = u - fu, b = w - fw;
    a = a * a * (3 - 2 * a), b = b * b * (3 - 2 * b);
    const float top = lattice(seed, ix, iz) * (1 - a) + lattice(seed, ix + 1, iz) * a;
    const float bot = lattice(seed, ix, iz + 1) * (1 - a) + lattice(seed, ix + 1, iz + 1) * a;
    return (top * (1 - b) + bot * b) * 2.7f;   // 2.7: the gain that gives a spread of about 1
}

static int lay_fail(char *err, int errn, const char *fmt, ...) {
    if (err && errn > 0 && !err[0]) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(err, (size_t)errn, fmt, ap);
        va_end(ap);
    }
    return 0;
}
static int nums(const AiJDoc *d, int arr, float *out, int n) {
    if (arr < 0 || d->n[arr].type != AI_J_ARR || ai_j_len(d, arr) != n) return 0;
    for (int i = 0; i < n; i++) {
        const int e = ai_j_at(d, arr, i);
        if (d->n[e].type != AI_J_NUM) return 0;
        out[i] = (float)d->n[e].num;
    }
    return 1;
}
static int num(const AiJDoc *d, int node, float *out) {
    if (node < 0 || d->n[node].type != AI_J_NUM) return 0;
    *out = (float)d->n[node].num;
    return 1;
}
static float box_lo = -BOX, box_hi = BOX;
void ai_layout_box(float low, float period) { box_lo = low, box_hi = low + period; }
static int in_box(float x, float z) { return x >= box_lo && x <= box_hi && z >= box_lo && z <= box_hi; }
static const char *const type_names[] = {"floor", "path", "ramp", "drop", "landmark", "gate"};

static int parse_shape(const AiJDoc *d, int o, AiFeature *f, int i, char *err, int errn) {
    const int poly = ai_j_get(d, o, "poly"), disc = ai_j_get(d, o, "disc"), ring = ai_j_get(d, o, "ring");
    float v[4];
    if (poly >= 0) {
        const int n = ai_j_len(d, poly);
        if (n < 3) return lay_fail(err, errn, "feature %d: a poly needs 3 points or more", i);
        if (n > AI_POINTS) return lay_fail(err, errn, "feature %d: %d points, the most is %d", i, n, AI_POINTS);
        f->shape = AI_POLY, f->point_n = n;
        for (int p = 0; p < n; p++) {
            if (!nums(d, ai_j_at(d, poly, p), f->pt[p], 2)) return lay_fail(err, errn, "feature %d: poly point %d is not [x, z]", i, p);
            if (!in_box(f->pt[p][0], f->pt[p][1])) return lay_fail(err, errn, "feature %d: poly point %d is outside the box", i, p);
        }
        return 1;
    }
    if (disc >= 0) {
        if (!nums(d, disc, v, 3) || v[2] <= 0) return lay_fail(err, errn, "feature %d: disc is not [cx, cz, r]", i);
        f->shape = AI_DISC, f->point_n = 1, f->pt[0][0] = v[0], f->pt[0][1] = v[1], f->r0 = 0, f->r1 = v[2];
    } else if (ring >= 0) {
        if (!nums(d, ring, v, 4) || v[2] < 0 || v[3] <= v[2]) return lay_fail(err, errn, "feature %d: ring is not [cx, cz, r0, r1]", i);
        f->shape = AI_RING, f->point_n = 1, f->pt[0][0] = v[0], f->pt[0][1] = v[1], f->r0 = v[2], f->r1 = v[3];
    } else return lay_fail(err, errn, "feature %d: no poly, disc or ring", i);
    if (!in_box(v[0], v[1])) return lay_fail(err, errn, "feature %d: the centre is outside the box", i);
    return 1;
}

int ai_layout_parse(const char *json, size_t len, AiLayout *l, char *err, int errn) {
    AiJDoc d;
    memset(l, 0, sizeof *l);
    if (err && errn > 0) err[0] = 0;
    if (!ai_j_parse(&d, json, len, err, errn)) return 0;
    int ok = 0;
    float v[4];
    const int feats = ai_j_get(&d, 0, "features"), count = ai_j_len(&d, feats);
    const double seed = ai_j_num(&d, ai_j_get(&d, 0, "seed"), 1);
    l->seed = seed >= 0 && seed < 4294967296.0 ? (uint32_t)seed : 1;
    l->slope = !strcmp(ai_j_str(&d, ai_j_get(&d, 0, "ground"), ""), "slope");
    const int rocks = ai_j_get(&d, 0, "rocks");
    l->rocks = rocks >= 0 && d.n[rocks].type == AI_J_BOOL && d.n[rocks].num != 0;
    if (d.n[0].type != AI_J_OBJ || feats < 0 || d.n[feats].type != AI_J_ARR) lay_fail(err, errn, "layout: no features list");
    else if (count > AI_FEATURES) lay_fail(err, errn, "layout: %d features, the most is %d", count, AI_FEATURES);
    else if (!nums(&d, ai_j_get(&d, 0, "start"), l->start, 2)) lay_fail(err, errn, "layout: start is not [x, z]");
    else if (!in_box(l->start[0], l->start[1])) lay_fail(err, errn, "layout: start is outside the box");
    else ok = 1;
    int o = ok ? d.n[feats].first : -1;
    for (int i = 0; ok && i < count; i++, o = d.n[o].next) {
        AiFeature *f = &l->f[i];
        const char *type = ai_j_str(&d, ai_j_get(&d, o, "type"), ""), *name = ai_j_str(&d, ai_j_get(&d, o, "name"), "");
        const int walls = ai_j_get(&d, o, "walls");
        ok = 0;
        for (f->type = 0; f->type <= AI_GATE && strcmp(type, type_names[f->type]); f->type++) {}
        if (f->type > AI_GATE) { lay_fail(err, errn, "feature %d: unknown type \"%s\"", i, type); break; }
        if (strlen(name) >= AI_NAME) { lay_fail(err, errn, "feature %d: the name is too long", i); break; }
        snprintf(f->name, sizeof f->name, "%s", name);
        f->walls = walls < 0 || d.n[walls].type != AI_J_BOOL || d.n[walls].num != 0;
        f->scale = 1, f->ragged = 2;
        if (f->type == AI_FLOOR) {
            if (!num(&d, ai_j_get(&d, o, "h"), &f->h)) { lay_fail(err, errn, "feature %d: a floor needs the number h", i); break; }
            if (!parse_shape(&d, o, f, i, err, errn)) break;
        } else if (f->type == AI_DROP) {
            if (!num(&d, ai_j_get(&d, o, "depth"), &f->depth) || f->depth <= 0) { lay_fail(err, errn, "feature %d: a drop needs the number depth, over 0", i); break; }
            if (!parse_shape(&d, o, f, i, err, errn)) break;
        } else if (f->type == AI_PATH) {
            const int pts = ai_j_get(&d, o, "points"), n = ai_j_len(&d, pts);
            if (n < 2) { lay_fail(err, errn, "feature %d: a path needs 2 points or more", i); break; }
            if (n > AI_POINTS) { lay_fail(err, errn, "feature %d: %d points, the most is %d", i, n, AI_POINTS); break; }
            int p = 0;
            for (; p < n; p++) {
                if (!nums(&d, ai_j_at(&d, pts, p), f->pt[p], 4) || f->pt[p][3] <= 0) { lay_fail(err, errn, "feature %d: path point %d is not [x, z, h, width]", i, p); break; }
                if (!in_box(f->pt[p][0], f->pt[p][1])) { lay_fail(err, errn, "feature %d: path point %d is outside the box", i, p); break; }
            }
            if (p < n) break;
            f->point_n = n;
            const int rag = ai_j_get(&d, o, "ragged");
            if (rag >= 0 && (!num(&d, rag, &f->ragged) || f->ragged < 0)) { lay_fail(err, errn, "feature %d: ragged is not a number", i); break; }
        } else if (f->type == AI_RAMP) {
            if (!nums(&d, ai_j_get(&d, o, "from"), f->pt[0], 3) || !nums(&d, ai_j_get(&d, o, "to"), f->pt[1], 3)) { lay_fail(err, errn, "feature %d: a ramp needs from and to as [x, z, h]", i); break; }
            if (!num(&d, ai_j_get(&d, o, "width"), &f->width) || f->width <= 0) { lay_fail(err, errn, "feature %d: a ramp needs the number width", i); break; }
            if (!in_box(f->pt[0][0], f->pt[0][1]) || !in_box(f->pt[1][0], f->pt[1][1])) { lay_fail(err, errn, "feature %d: a ramp end is outside the box", i); break; }
            if (f->pt[0][0] == f->pt[1][0] && f->pt[0][1] == f->pt[1][1]) { lay_fail(err, errn, "feature %d: the ramp has no length", i); break; }
            f->point_n = 2;
        } else {
            const char *model = ai_j_str(&d, ai_j_get(&d, o, "model"), "");
            if (!model[0] || strlen(model) >= AI_NAME) { lay_fail(err, errn, "feature %d: a %s needs a model name", i, type_names[f->type]); break; }
            snprintf(f->model, sizeof f->model, "%s", model);
            if (!nums(&d, ai_j_get(&d, o, "at"), v, 2)) { lay_fail(err, errn, "feature %d: a %s needs at as [x, z]", i, type_names[f->type]); break; }
            if (!in_box(v[0], v[1])) { lay_fail(err, errn, "feature %d: the %s is outside the box", i, type_names[f->type]); break; }
            f->pt[0][0] = v[0], f->pt[0][1] = v[1], f->point_n = 1;
            f->yaw = (float)ai_j_num(&d, ai_j_get(&d, o, "yaw"), 0);
            f->scale = (float)ai_j_num(&d, ai_j_get(&d, o, "scale"), 1);
            if (!(f->scale > 0)) { lay_fail(err, errn, "feature %d: the landmark's scale is not over 0", i); break; }
            if (f->type == AI_GATE) {
                f->scale = 1;
                if (!num(&d, ai_j_get(&d, o, "opens"), &f->opens) || f->opens <= 0) { lay_fail(err, errn, "feature %d: a gate needs opens, the seconds of a 10-minute run, over 0", i); break; }
            }
        }
        ok = 1, l->n = i + 1;
    }
    ai_j_free(&d);
    if (!ok) l->n = 0;
    return ok;
}

static void json_shape(const AiFeature *f, AiBuf *out) {
    if (f->shape == AI_DISC) ai_buf_printf(out, ",\"disc\":[%g,%g,%g]", f->pt[0][0], f->pt[0][1], f->r1);
    else if (f->shape == AI_RING) ai_buf_printf(out, ",\"ring\":[%g,%g,%g,%g]", f->pt[0][0], f->pt[0][1], f->r0, f->r1);
    else {
        ai_buf_printf(out, ",\"poly\":[");
        for (int p = 0; p < f->point_n; p++) ai_buf_printf(out, "%s[%g,%g]", p ? "," : "", f->pt[p][0], f->pt[p][1]);
        ai_buf_printf(out, "]");
    }
}
void ai_layout_json(const AiLayout *l, AiBuf *out) {
    ai_buf_printf(out, "{\"seed\":%u,%s%s\"start\":[%g,%g],\"features\":[", (unsigned)l->seed, l->slope ? "\"ground\":\"slope\"," : "",
                  l->rocks ? "\"rocks\":true," : "", l->start[0], l->start[1]);
    for (int i = 0; i < l->n; i++) {
        const AiFeature *f = &l->f[i];
        ai_buf_printf(out, "%s{\"type\":\"%s\"", i ? "," : "", type_names[f->type]);
        ai_buf_printf(out, ",\"name\":"), ai_buf_str(out, f->name);
        if (f->type == AI_FLOOR) ai_buf_printf(out, ",\"h\":%g", f->h), json_shape(f, out);
        else if (f->type == AI_DROP) ai_buf_printf(out, ",\"depth\":%g", f->depth), json_shape(f, out);
        else if (f->type == AI_PATH) {
            ai_buf_printf(out, ",\"points\":[");
            for (int p = 0; p < f->point_n; p++) ai_buf_printf(out, "%s[%g,%g,%g,%g]", p ? "," : "", f->pt[p][0], f->pt[p][1], f->pt[p][2], f->pt[p][3]);
            ai_buf_printf(out, "],\"ragged\":%g", f->ragged);
        } else if (f->type == AI_RAMP)
            ai_buf_printf(out, ",\"from\":[%g,%g,%g],\"to\":[%g,%g,%g],\"width\":%g", f->pt[0][0], f->pt[0][1], f->pt[0][2], f->pt[1][0], f->pt[1][1], f->pt[1][2], f->width);
        else {
            ai_buf_printf(out, ",\"model\":"), ai_buf_str(out, f->model);
            ai_buf_printf(out, ",\"at\":[%g,%g],\"yaw\":%g", f->pt[0][0], f->pt[0][1], f->yaw);
            if (f->type == AI_GATE) ai_buf_printf(out, ",\"opens\":%g", f->opens);
            else ai_buf_printf(out, ",\"scale\":%g", f->scale);
        }
        if (!f->walls) ai_buf_printf(out, ",\"walls\":false");
        ai_buf_printf(out, "}");
    }
    ai_buf_printf(out, "]}");
}

int ai_grid_new(AiGrid *g, float period, float low) {
    memset(g, 0, sizeof *g);
    g->period = period, g->low = low;
    g->h = (float *)calloc(NN, sizeof(float));
    g->part = (uint8_t *)calloc(NN, 1);
    g->feature = (int16_t *)malloc(NN * sizeof(int16_t));
    g->id = (uint8_t *)calloc(NN, 2);
    g->weight = (uint8_t *)calloc(NN, 1);
    if (!g->h || !g->part || !g->feature || !g->id || !g->weight) return ai_grid_free(g), 0;
    for (int i = 0; i < NN; i++) g->feature[i] = -1;
    return 1;
}
void ai_grid_free(AiGrid *g) {
    free(g->h), free(g->part), free(g->feature), free(g->id), free(g->weight);
    memset(g, 0, sizeof *g);
}
float ai_grid_at(const AiGrid *g, float x, float z) {
    float u = (x - g->low) / g->period * N - 0.5f, w = (z - g->low) / g->period * N - 0.5f;
    u = u < 0 ? 0 : u > N - 1 ? N - 1 : u, w = w < 0 ? 0 : w > N - 1 ? N - 1 : w;
    int j = (int)u, i = (int)w;
    if (j > N - 2) j = N - 2;
    if (i > N - 2) i = N - 2;
    const float a = u - j, b = w - i;
    const float *h = g->h + i * N + j;
    return (h[0] * (1 - a) + h[1] * a) * (1 - b) + (h[N] * (1 - a) + h[N + 1] * a) * b;
}

static float cx_of(const AiGrid *g, int j) { return g->low + (j + 0.5f) * g->period / N; }
static int cmp_float(const void *a, const void *b) {
    const float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}
static void shape_mask(const AiFeature *f, const AiGrid *g, uint8_t *mask) {
    const float step = g->period / N;
    memset(mask, 0, NN);
    if (f->shape != AI_POLY) {
        int j0 = (int)((f->pt[0][0] - f->r1 - g->low) / step) - 1, j1 = (int)((f->pt[0][0] + f->r1 - g->low) / step) + 2;
        int i0 = (int)((f->pt[0][1] - f->r1 - g->low) / step) - 1, i1 = (int)((f->pt[0][1] + f->r1 - g->low) / step) + 2;
        j0 = j0 < 0 ? 0 : j0, i0 = i0 < 0 ? 0 : i0, j1 = j1 > N ? N : j1, i1 = i1 > N ? N : i1;
        for (int i = i0; i < i1; i++)
            for (int j = j0; j < j1; j++) {
                const float r = hypotf(cx_of(g, j) - f->pt[0][0], cx_of(g, i) - f->pt[0][1]);
                mask[i * N + j] = r >= f->r0 && r < f->r1;
            }
        return;
    }
    for (int i = 0; i < N; i++) {
        const float z = cx_of(g, i);
        float xs[AI_POINTS];
        int n = 0;
        for (int p = 0; p < f->point_n; p++) {
            const float *a = f->pt[p], *b = f->pt[(p + 1) % f->point_n];
            if ((a[1] > z) != (b[1] > z)) xs[n++] = a[0] + (z - a[1]) / (b[1] - a[1]) * (b[0] - a[0]);
        }
        qsort(xs, (size_t)n, sizeof(float), cmp_float);
        for (int s = 0; s + 1 < n; s += 2) {
            int j0 = (int)ceilf((xs[s] - g->low) / step - 0.5f), j1 = (int)ceilf((xs[s + 1] - g->low) / step - 0.5f);
            if (j0 < 0) j0 = 0;
            if (j1 > N) j1 = N;
            for (int j = j0; j < j1; j++) mask[i * N + j] = 1;
        }
    }
}

static void paint_path(const AiFeature *f, int idx, uint32_t seed, AiGrid *g, float *fh, float *best, float *bw, float *bh) {
    const float step = g->period / N;
    const int n = f->point_n;
    for (int i = 0; i < NN; i++) best[i] = 1e9f;
    for (int s = 0; s < n; s++) {
        const float *p1 = f->pt[s], *p2 = f->pt[s + 1 < n ? s + 1 : s];
        float p0[2], p3[2];
        for (int a = 0; a < 2; a++) {
            p0[a] = s > 0 ? f->pt[s - 1][a] : 2 * p1[a] - p2[a];
            p3[a] = s + 2 < n ? f->pt[s + 2][a] : 2 * p2[a] - p1[a];
        }
        int m = s + 1 < n ? (int)(hypotf(p2[0] - p1[0], p2[1] - p1[1]) / 0.5f) : 1;
        if (m < 2 && s + 1 < n) m = 2;
        for (int q = 0; q < m; q++) {
            const float t = (float)q / m, h = p1[2] + (p2[2] - p1[2]) * t, w = p1[3] + (p2[3] - p1[3]) * t;
            float c[2];
            for (int a = 0; a < 2; a++)
                c[a] = 0.5f * (2 * p1[a] + (-p0[a] + p2[a]) * t + (2 * p0[a] - 5 * p1[a] + 4 * p2[a] - p3[a]) * t * t + (-p0[a] + 3 * p1[a] - 3 * p2[a] + p3[a]) * t * t * t);
            const float reach = w / 2 + f->ragged * 3 + step;
            int j0 = (int)((c[0] - reach - g->low) / step), j1 = (int)((c[0] + reach - g->low) / step) + 1;
            int i0 = (int)((c[1] - reach - g->low) / step), i1 = (int)((c[1] + reach - g->low) / step) + 1;
            j0 = j0 < 0 ? 0 : j0, i0 = i0 < 0 ? 0 : i0, j1 = j1 > N ? N : j1, i1 = i1 > N ? N : i1;
            for (int i = i0; i < i1; i++)
                for (int j = j0; j < j1; j++) {
                    const float dd = hypotf(cx_of(g, j) - c[0], cx_of(g, i) - c[1]);
                    if (dd < best[i * N + j]) best[i * N + j] = dd, bw[i * N + j] = w, bh[i * N + j] = h;
                }
        }
    }
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            const int c = i * N + j;
            if (best[c] > 1e8f) continue;
            const float rag = f->ragged * ai_i_noise(seed + 977u * (uint32_t)idx, 8.0f, cx_of(g, j), cx_of(g, i));
            if (best[c] < bw[c] / 2 + rag) fh[c] = bh[c], g->part[c] = AI_WALK, g->feature[c] = (int16_t)idx;
        }
}

static void paint_ramp(const AiFeature *f, int idx, AiGrid *g, float *fh) {
    const float dx = f->pt[1][0] - f->pt[0][0], dz = f->pt[1][1] - f->pt[0][1], len = hypotf(dx, dz), ux = dx / len, uz = dz / len;
    const float step = g->period / N, r = f->width / 2 + step;
    int j0 = (int)((fminf(f->pt[0][0], f->pt[1][0]) - r - g->low) / step) - 1, j1 = (int)((fmaxf(f->pt[0][0], f->pt[1][0]) + r - g->low) / step) + 2;
    int i0 = (int)((fminf(f->pt[0][1], f->pt[1][1]) - r - g->low) / step) - 1, i1 = (int)((fmaxf(f->pt[0][1], f->pt[1][1]) + r - g->low) / step) + 2;
    j0 = j0 < 0 ? 0 : j0, i0 = i0 < 0 ? 0 : i0, j1 = j1 > N ? N : j1, i1 = i1 > N ? N : i1;
    for (int i = i0; i < i1; i++)
        for (int j = j0; j < j1; j++) {
            const float x = cx_of(g, j) - f->pt[0][0], z = cx_of(g, i) - f->pt[0][1], t = x * ux + z * uz, s = -x * uz + z * ux;
            if (t < 0 || t > len || fabsf(s) > f->width / 2) continue;
            const int c = i * N + j;
            fh[c] = f->pt[0][2] + (f->pt[1][2] - f->pt[0][2]) * t / len, g->part[c] = AI_RAMPED, g->feature[c] = (int16_t)idx;
        }
}

static const int near_dj[8] = {-1, 0, 1, -1, 1, -1, 0, 1}, near_di[8] = {-1, -1, -1, 0, 0, 1, 1, 1};

static void cone_low(const float *fh, const uint8_t *fixed, float rise, float *env, int32_t *src) {
    for (int c = 0; c < NN; c++) src[c] = fixed[c] ? c : -1, env[c] = fixed[c] ? fh[c] : 1e30f;
    for (int round = 0; round < 2; round++)
        for (int dir = 0; dir < 2; dir++)
            for (int a = 0; a < N; a++)
                for (int b = 0; b < N; b++) {
                    const int i = dir ? N - 1 - a : a, j = dir ? N - 1 - b : b, c = i * N + j;
                    for (int e = 0; e < 4; e++) {
                        const int q = dir ? 7 - e : e, ni = i + near_di[q], nj = j + near_dj[q];
                        if (ni < 0 || nj < 0 || ni >= N || nj >= N) continue;
                        const int s = src[ni * N + nj];
                        if (s < 0 || s == src[c]) continue;
                        const float v = fh[s] + rise * hypotf((float)(s % N - j), (float)(s / N - i));
                        if (v < env[c]) env[c] = v, src[c] = s;
                    }
                }
}

static void limit_steps(float *h, const uint8_t *fixed, float rise, float *lo, float *hi) {
    const float cost[8] = {rise * 1.41421356f, rise, rise * 1.41421356f, rise, rise, rise * 1.41421356f, rise, rise * 1.41421356f};
    for (int c = 0; c < NN; c++) lo[c] = h[c], hi[c] = fixed[c] ? h[c] : -1e30f;
    for (int round = 0, changed = 1; changed && round < 64; round++) {
        changed = 0;
        for (int dir = 0; dir < 2; dir++)
            for (int a = 0; a < N; a++)
                for (int b = 0; b < N; b++) {
                    const int i = dir ? N - 1 - a : a, j = dir ? N - 1 - b : b, c = i * N + j;
                    for (int e = 0; e < 4; e++) {
                        const int q = dir ? 7 - e : e, ni = i + near_di[q], nj = j + near_dj[q];
                        if (ni < 0 || nj < 0 || ni >= N || nj >= N) continue;
                        const int m = ni * N + nj;
                        if (lo[m] + cost[q] < lo[c] - 1e-4f) lo[c] = lo[m] + cost[q], changed = 1;
                        if (hi[m] - cost[q] > hi[c] + 1e-4f) hi[c] = hi[m] - cost[q], changed = 1;
                    }
                }
    }
    for (int c = 0; c < NN; c++)
        if (!fixed[c]) h[c] = lo[c] > hi[c] ? lo[c] : hi[c];
}

static void box_blur(float *v, float *tmp, int reach) {
    for (int pass = 0; pass < 6; pass++) {
        const int rows = pass & 1;
        for (int a = 0; a < N; a++) {
            double sum = 0;
            int n = 0;
            for (int b = 0; b < N + reach; b++) {
                if (b < N) sum += v[rows ? b * N + a : a * N + b], n++;
                if (b - 2 * reach - 1 >= 0) sum -= v[rows ? (b - 2 * reach - 1) * N + a : a * N + b - 2 * reach - 1], n--;
                if (b - reach >= 0) tmp[rows ? (b - reach) * N + a : a * N + b - reach] = (float)(sum / n);
            }
        }
        memcpy(v, tmp, sizeof(float) * NN);
    }
}
static void blur_free(float *h, const uint8_t *fixed, float sigma, float *tmp, float *out) {
    float k[7], sum = 0;
    for (int t = -3; t <= 3; t++) sum += k[t + 3] = expf(-0.5f * t * t / (sigma * sigma));
    for (int t = 0; t < 7; t++) k[t] /= sum;
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            float v = 0;
            for (int t = -3; t <= 3; t++) v += k[t + 3] * h[i * N + (j + t < 0 ? 0 : j + t >= N ? N - 1 : j + t)];
            tmp[i * N + j] = v;
        }
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            float v = 0;
            for (int t = -3; t <= 3; t++) v += k[t + 3] * tmp[(i + t < 0 ? 0 : i + t >= N ? N - 1 : i + t) * N + j];
            out[i * N + j] = v;
        }
    for (int c = 0; c < NN; c++)
        if (!fixed[c]) h[c] = out[c];
}

static void slopes(const float *h, float step, float *s) {
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            const int j0 = j ? j - 1 : j, j1 = j < N - 1 ? j + 1 : j, i0 = i ? i - 1 : i, i1 = i < N - 1 ? i + 1 : i;
            const float gx = (h[i * N + j1] - h[i * N + j0]) / ((j1 - j0) * step), gz = (h[i1 * N + j] - h[i0 * N + j]) / ((i1 - i0) * step);
            s[i * N + j] = hypotf(gx, gz);
        }
}


static float *slope_land(const AiGrid *g, const uint8_t *fixed, const float *fh, float *num, float *den) {
    const float step = g->period / N;
    double s[3][4] = {{0}};
    for (int c = 0; c < NN; c++) {
        if (!fixed[c]) continue;
        const double v[3] = {1, cx_of(g, c % N), cx_of(g, c / N)};
        for (int a = 0; a < 3; a++) {
            for (int b = 0; b < 3; b++) s[a][b] += v[a] * v[b];
            s[a][3] += v[a] * fh[c];
        }
    }
    for (int a = 0; a < 3; a++) {
        int p = a;
        for (int b = a + 1; b < 3; b++)
            if (fabs(s[b][a]) > fabs(s[p][a])) p = b;
        for (int t = 0; t < 4; t++) {
            const double x = s[a][t];
            s[a][t] = s[p][t], s[p][t] = x;
        }
        if (fabs(s[a][a]) < 1e-9) return NULL;
        for (int b = 0; b < 3; b++) {
            if (b == a) continue;
            const double k = s[b][a] / s[a][a];
            for (int t = a; t < 4; t++) s[b][t] -= k * s[a][t];
        }
    }
    const double p0 = s[0][3] / s[0][0], px = s[1][3] / s[1][1], pz = s[2][3] / s[2][2];
    float *land = (float *)malloc(sizeof(float) * NN), *tmp = (float *)malloc(sizeof(float) * NN);
    if (!land || !tmp) return free(land), free(tmp), NULL;
    for (int c = 0; c < NN; c++) {
        land[c] = (float)(p0 + px * cx_of(g, c % N) + pz * cx_of(g, c / N));
        num[c] = fixed[c] ? fh[c] - land[c] : 0, den[c] = fixed[c];
    }
    box_blur(num, tmp, (int)(SLOPE_WIDE / step));
    box_blur(den, tmp, (int)(SLOPE_WIDE / step));
    for (int c = 0; c < NN; c++) land[c] += num[c] / fmaxf(den[c], 0.02f);
    free(tmp);
    return land;
}

int ai_layout_shape(const AiLayout *l, const AiKit *k, float h_lo, float h_hi, AiGrid *g, char *err, int errn) {
    if (err && errn > 0) err[0] = 0;
    const uint8_t all_ids[7] = {k->id_floor[0], k->id_floor[1], k->id_floor[2], k->id_floor[3], k->id_edge[0], k->id_edge[1], k->id_steep};
    for (int i = 0; i < 7; i++)
        if (all_ids[i] == 170 || all_ids[i] == 174) return lay_fail(err, errn, "shape: the kit has ground id %d, which the stages draw white", all_ids[i]);
    for (int i = 0; i < l->n; i++) {
        const AiFeature *f = &l->f[i];
        const int pts = f->type == AI_PATH ? f->point_n : f->type == AI_RAMP ? 2 : f->type == AI_FLOOR ? 1 : 0;
        for (int p = 0; p < pts; p++) {
            const float h = f->type == AI_FLOOR ? f->h : f->pt[p][2];
            if (h < h_lo || h > h_hi) return lay_fail(err, errn, "shape: feature %d (%s) has the height %g, outside %g .. %g", i, f->name, h, h_lo, h_hi);
        }
    }
    const float step = g->period / N, mid = g->low + g->period / 2;
    float *fl[6];
    uint8_t *fixed = (uint8_t *)calloc(NN, 1), *mask = (uint8_t *)calloc(NN, 1);
    int32_t *src = (int32_t *)malloc(sizeof(int32_t) * NN), *src2 = (int32_t *)malloc(sizeof(int32_t) * NN);
    int bad = !fixed || !mask || !src || !src2;
    for (int i = 0; i < 6; i++) bad |= !(fl[i] = (float *)calloc(NN, sizeof(float)));
    float *fh = fl[0], *dist = fl[1], *env = fl[2], *t1 = fl[3], *t2 = fl[4], *bottom = fl[5], *h = g->h;
    int ok = 0, floors = 0, drops = 0;
    if (bad) { lay_fail(err, errn, "shape: out of memory"); goto done; }

    memset(g->part, AI_ROCKY, NN);
    for (int c = 0; c < NN; c++) g->feature[c] = -1;
    for (int i = 0; i < l->n; i++) {
        if (l->f[i].type != AI_FLOOR) continue;
        shape_mask(&l->f[i], g, mask);
        for (int c = 0; c < NN; c++)
            if (mask[c]) fh[c] = l->f[i].h, g->part[c] = AI_WALK, g->feature[c] = (int16_t)i;
    }
    for (int i = 0; i < l->n; i++)
        if (l->f[i].type == AI_PATH) paint_path(&l->f[i], i, l->seed, g, fh, dist, t1, t2);
    for (int i = 0; i < l->n; i++)
        if (l->f[i].type == AI_RAMP) paint_ramp(&l->f[i], i, g, fh);
    for (int c = 0; c < NN; c++) floors += fixed[c] = g->part[c] != AI_ROCKY;
    if (!floors) { lay_fail(err, errn, "shape: the layout has no floor, path or ramp"); goto done; }
    for (int i = 0; i < l->n; i++) {
        if (l->f[i].type != AI_DROP) continue;
        shape_mask(&l->f[i], g, mask);
        for (int c = 0; c < NN; c++)
            if (mask[c] && !fixed[c]) g->part[c] = AI_FALL, g->feature[c] = (int16_t)i, drops++;
    }

    ai_i_edt(fixed, dist, src);
    cone_low(fh, fixed, K_ROCK * step, env, src2);
    float *land = NULL;
    if (l->slope) land = slope_land(g, fixed, fh, t1, t2);
    for (int c = 0; c < NN; c++) t1[c] = fh[src[c]];
    box_blur(t1, t2, (int)(NEAR_BLUR / step));
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            const int c = i * N + j;
            if (fixed[c]) { h[c] = fh[c]; continue; }
            const float dm = dist[c] * step;
            float near_h = fh[src[c]];
            if (g->part[c] == AI_FALL) {
                bottom[c] = near_h - l->f[g->feature[c]].depth;
                h[c] = near_h - K_DROP * dm > bottom[c] ? near_h - K_DROP * dm : bottom[c];
                continue;
            }
            near_h = t1[c];
            float fade = (dm - AI_MOUNT_OUT) / 8;
            fade = fade < 0 ? 0 : fade > 1 ? 1 : fade;
            const float low = ai_kit_edge(k, k->edge_ground, fminf(dm, MESA_FROM)), core = ai_kit_mount(k, dm) - AI_MOUNT_UNDER;
            float flank = near_h + fmaxf(low, core) + NOISE_M * fade * ai_i_noise(l->seed + 5, 18.0f, cx_of(g, j), cx_of(g, i));
            if (land) {
                const float up = land[c] - near_h, w = fminf(1, fmaxf(0, (dm - SLOPE_NEAR) / SLOPE_BLEND));
                const float bank = up >= 0 ? near_h + fminf(fmaxf(low, core), up) : fmaxf(land[c], near_h - SLOPE_FALL * dm), rock = bank + (land[c] - bank) * w;
                flank = rock + NOISE_M * fade * ai_i_noise(l->seed + 5, 18.0f, cx_of(g, j), cx_of(g, i));
            }
            h[c] = env[c] < flank ? env[c] : flank;
        }
    free(land);
    for (int c = 0; c < NN; c++) mask[c] = g->part[c] == AI_FALL;
    if (drops) {
        ai_i_edt(mask, dist, src);
        for (int c = 0; c < NN; c++) {
            if (fixed[c]) {
                if (dist[c] * step < 1.2f) h[c] += LIP, g->part[c] = AI_ROCKY;
            } else if (g->part[c] == AI_ROCKY) {
                const float v = bottom[src[c]] + K_DROP * dist[c] * step;
                if (v < h[c]) h[c] = v;
            }
        }
    }
    const int reach = (int)(2.0f / step);
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            float v = 1e30f;
            for (int t = -reach; t <= reach; t++) {
                const int q = j + t;
                if (q >= 0 && q < N && fixed[i * N + q] && fh[i * N + q] < v) v = fh[i * N + q];
            }
            t1[i * N + j] = v;
        }
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            const int c = i * N + j;
            if (g->part[c] != AI_WALK) continue;
            float v = 1e30f;
            for (int t = -reach; t <= reach; t++) {
                const int q = i + t;
                if (q >= 0 && q < N && t1[q * N + j] < v) v = t1[q * N + j];
            }
            if (v < fh[c] - 5.0f) h[c] += LIP, g->part[c] = AI_ROCKY;
        }

    limit_steps(h, fixed, K_DROP * step, t1, t2);
    blur_free(h, fixed, 1.5f / step, t1, t2);
    limit_steps(h, fixed, K_DROP * step, t1, t2);
    for (int c = 0; c < NN; c++)
        if (g->part[c] != AI_WALK && g->part[c] != AI_RAMPED) h[c] = h[c] < h_lo ? h_lo : h[c] > h_hi ? h_hi : h[c];

    slopes(h, step, t1);
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            const int c = i * N + j;
            const float off = fmaxf(fabsf(cx_of(g, j) - mid), fabsf(cx_of(g, i) - mid));
            if (g->part[c] == AI_WALK && t1[c] > CLIMB) g->part[c] = AI_ROCKY;
            if ((g->part[c] == AI_WALK || g->part[c] == AI_RAMPED) && off > g->period / 2 - WALL_C) g->part[c] = AI_ROCKY;
        }

    uint8_t walk_id = k->id_floor[0];
    for (int i = 0; i < 4; i++)
        if (k->id_floor[i] != k->id_steep) { walk_id = k->id_floor[i]; break; }
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            const int c = i * N + j;
            const int walk = g->part[c] == AI_WALK || g->part[c] == AI_RAMPED;
            g->id[c * 2] = g->id[c * 2 + 1] = walk ? walk_id : k->id_steep, g->weight[c] = 0;
        }
    ok = 1;
done:
    for (int i = 0; i < 6; i++) free(fl[i]);
    free(fixed), free(mask), free(src), free(src2);
    return ok;
}
