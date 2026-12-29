#include "survivors_ai.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N AI_N
#define NN (AI_N * AI_N)
#define C 256             // points a side of the walk graph
#define SPOTS 20

void ai_i_edt(const uint8_t *set, float *dist, int32_t *src);
int ai_i_cell(const AiGrid *g, float x, float z);
int ai_i_mid(const AiLayout *l, const AiGrid *g, const float *din, float x, float z);
void ai_i_rock_top(const AiGrid *g, const AiKit *k, const AiPlace *p, int n, float *S);
const AiKitModel **ai_i_models(const AiKit *k, const AiPlace *p, int n);
float ai_i_rim_air(const AiGrid *g, const AiKitModel *const *ms, const AiPlace *walls, int n, int self, const float *ground);
int ai_i_faces_cam(const AiLayout *l, const AiKitModel *m, float yaw);
int ai_i_open_air(const AiGrid *g, const AiKitModel *m, const AiPlace *a, const float *S, const float *ground);
float ai_i_stands(const AiKitModel *m, float sc);
float ai_i_low_ground(const AiGrid *g, const AiKitModel *m, float x, float z, float yaw, float sc);
float ai_i_on_floor(const AiGrid *g, const AiKitModel *m, float ox, float oz, float yaw, float sc, float y0);

typedef struct { const char *fault; float x, z; char name[AI_NAME]; } Spot;
typedef struct { Spot s[SPOTS]; int n; } Spots;

static void spot(Spots *sp, const char *fault, float x, float z, const char *name) {
    if (sp->n >= SPOTS) return;
    Spot *s = &sp->s[sp->n++];
    s->fault = fault, s->x = x, s->z = z;
    snprintf(s->name, sizeof s->name, "%s", name ? name : "");
}
static int walks(const AiGrid *g, int c) { return g->part[c] == AI_WALK || g->part[c] == AI_RAMPED; }

static void reach(const AiLayout *l, const AiGrid *g, AiCheck *out, Spots *sp) {
    const int k = N / C;
    const float step = g->period / N;
    uint8_t *seen = (uint8_t *)calloc(C * C, 1);
    int *queue = (int *)malloc(sizeof(int) * C * C), head = 0, tail = 0;
    int *total = (int *)calloc(AI_FEATURES, sizeof(int)), *got = (int *)calloc(AI_FEATURES, sizeof(int)), *first = (int *)malloc(sizeof(int) * AI_FEATURES);
    if (!seen || !queue || !total || !got || !first) { free(seen), free(queue), free(total), free(got), free(first); return; }
    const int sc = ai_i_cell(g, l->start[0], l->start[1]), si = sc / N / k, sj = sc % N / k;
    for (int ring = 0; ring <= 3 && !tail; ring++)
        for (int i = si - ring; i <= si + ring && !tail; i++)
            for (int j = sj - ring; j <= sj + ring && !tail; j++)
                if (i >= 0 && j >= 0 && i < C && j < C && walks(g, i * k * N + j * k)) seen[i * C + j] = 1, queue[tail++] = i * C + j;
    while (head < tail) {
        const int c = queue[head++], i = c / C, j = c % C;
        const float h = g->h[i * k * N + j * k];
        for (int di = -1; di <= 1; di++)
            for (int dj = -1; dj <= 1; dj++) {
                const int ni = i + di, nj = j + dj;
                if ((!di && !dj) || ni < 0 || nj < 0 || ni >= C || nj >= C || seen[ni * C + nj] || !walks(g, ni * k * N + nj * k)) continue;
                if (fabsf(g->h[ni * k * N + nj * k] - h) > 0.7f * step * k * hypotf((float)di, (float)dj)) continue;
                seen[ni * C + nj] = 1, queue[tail++] = ni * C + nj;
            }
    }
    for (int i = 0; i < C; i++)
        for (int j = 0; j < C; j++) {
            const int c = i * k * N + j * k, fi = g->feature[c];
            if (!walks(g, c) || fi < 0) continue;
            total[fi]++;
            if (seen[i * C + j]) got[fi]++;
            else if (total[fi] - got[fi] == 1) first[fi] = c;
        }
    for (int fi = 0; fi < l->n; fi++)
        if (total[fi] && got[fi] * 2 < total[fi]) {
            out->unreachable++;
            spot(sp, "unreachable", g->low + (first[fi] % N + 0.5f) * step, g->low + (first[fi] / N + 0.5f) * step, l->f[fi].name);
        }
    free(seen), free(queue), free(total), free(got), free(first);
}

static void steps(const AiGrid *g, AiCheck *out, Spots *sp) {
    const float step = g->period / N;
    float found[256][2];
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            const int c = i * N + j;
            if (!walks(g, c)) continue;
            int bad = 0;
            for (int di = -2; di <= 2 && !bad; di++)
                for (int dj = -2; dj <= 2 && !bad; dj++) {
                    const int ni = i + di, nj = j + dj;
                    if (ni < 0 || nj < 0 || ni >= N || nj >= N || hypotf((float)di, (float)dj) * step > 1.0f) continue;
                    bad = fabsf(g->h[ni * N + nj] - g->h[c]) > 7.0f;
                }
            if (!bad) continue;
            const float x = g->low + (j + 0.5f) * step, z = g->low + (i + 0.5f) * step;
            int near_one = 0;
            for (int q = 0; q < out->steps && q < 256 && !near_one; q++) near_one = hypotf(x - found[q][0], z - found[q][1]) < 10.0f;
            if (near_one || out->steps >= 256) continue;
            found[out->steps][0] = x, found[out->steps][1] = z, out->steps++;
            spot(sp, "step", x, z, "");
        }
}

void ai_check(const AiLayout *l, const AiGrid *g, const AiKit *k, const AiPlace *p, int n, AiCheck *out, AiBuf *report) {
    AiCheck local;
    Spots sp;
    if (!out) out = &local;
    memset(out, 0, sizeof *out);
    sp.n = 0;
    out->models = n, out->cap = AI_LIVE;
    reach(l, g, out, &sp);
    steps(g, out, &sp);
    uint8_t *rock = (uint8_t *)malloc(NN);
    float *din = (float *)malloc(sizeof(float) * NN), *top = (float *)malloc(sizeof(float) * NN);
    const AiKitModel **ms = ai_i_models(k, p, n);
    if (top) ai_i_rock_top(g, k, p, n, top);
    if (rock && din) {
        int rock_n = 0;
        for (int c = 0; c < NN; c++) rock_n += rock[c] = !walks(g, c);
        if (rock_n) ai_i_edt(rock, din, NULL);
        else for (int c = 0; c < NN; c++) din[c] = 1e9f;
        for (int i = 0; i < n; i++) {
            const AiKitModel *m = ai_kit_find(k, p[i].name);
            const float x = p[i].pos[0], z = p[i].pos[2];
            if (ai_i_mid(l, g, din, x, z)) out->on_path++, spot(&sp, "on_path", x, z, p[i].name);
            if (!m) continue;
            if (m->group == AI_WALL || m->group == AI_MASS) {
                if (ai_i_on_floor(g, m, x, z, p[i].rot[1], p[i].scale, p[i].pos[1]) > 6.0f) out->walls_on_floor++, spot(&sp, "wall_on_floor", x, z, p[i].name);
                if (ai_i_faces_cam(l, m, p[i].rot[1]) && ((top && ai_i_open_air(g, m, &p[i], top, g->h)) || (ms && ai_i_rim_air(g, ms, p, n, i, g->h) > 0.15f))) out->open_sides++, spot(&sp, "open_side", x, z, p[i].name);
            } else if (m->group != AI_TREE) {
                const float bottom = p[i].pos[1] + m->lo[1] * p[i].scale - ai_i_low_ground(g, m, x, z, p[i].rot[1], p[i].scale);
                if (bottom > 0.5f) out->floating++, spot(&sp, "floats", x, z, p[i].name);
                else if (p[i].pos[1] + m->hi[1] * p[i].scale < ai_grid_at(g, x, z) - 0.2f) out->floating++, spot(&sp, "sunk", x, z, p[i].name);
            }
        }
    }
    free(rock), free(din), free(top), free((void *)ms);
    for (int i = 0; i < l->n; i++) {
        const AiFeature *f = &l->f[i];
        if (f->type != AI_PATH) continue;
        int at = 0;
        for (int q = 1; q < f->point_n; q++)
            if (f->pt[q][3] < f->pt[at][3]) at = q;
        if (f->pt[at][3] < k->path_build) out->narrow++, spot(&sp, "narrow", f->pt[at][0], f->pt[at][1], f->name);
    }
    if (n > AI_PLACES) spot(&sp, "too_many_models", l->start[0], l->start[1], "");
    if (!report) return;
    ai_buf_printf(report, "{\"unreachable\":%d,\"steps\":%d,\"walls_on_floor\":%d,\"on_path\":%d,\"floating\":%d,\"narrow\":%d,\"open_sides\":%d,\"models\":%d,\"cap\":%d,\"places\":[",
                  out->unreachable, out->steps, out->walls_on_floor, out->on_path, out->floating, out->narrow, out->open_sides, out->models, out->cap);
    for (int i = 0; i < sp.n; i++) {
        ai_buf_printf(report, "%s{\"fault\":\"%s\",\"x\":%.1f,\"z\":%.1f,\"name\":", i ? "," : "", sp.s[i].fault, sp.s[i].x, sp.s[i].z);
        ai_buf_str(report, sp.s[i].name);
        ai_buf_printf(report, "}");
    }
    ai_buf_printf(report, "]}");
}
