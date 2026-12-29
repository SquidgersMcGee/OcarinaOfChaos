#include "survivors_ai.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const group_names[AI_GROUPS] = {"wall", "block", "rock", "pebble", "prop", "tree", "mass"};

static void vec(const AiJDoc *d, int arr, float *out, int n) {
    for (int i = 0; i < n; i++) out[i] = (float)ai_j_num(d, ai_j_at(d, arr, i), 0);
}
static int kit_fail(AiKit *k, AiJDoc *d, char *text, char *err, int errn, const char *what) {
    if (err && errn > 0 && !err[0]) snprintf(err, (size_t)errn, "kit: %s", what);
    ai_j_free(d), free(text), ai_kit_free(k);
    return 0;
}

int ai_kit_load(const char *path, AiKit *k, char *err, int errn) {
    memset(k, 0, sizeof *k);
    if (err && errn > 0) err[0] = 0;
    AiJDoc d;
    memset(&d, 0, sizeof d);
    FILE *f = fopen(path, "rb");
    if (!f) return kit_fail(k, &d, NULL, err, errn, "the file is not there");
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = size > 0 ? (char *)malloc((size_t)size) : NULL;
    const size_t got = text ? fread(text, 1, (size_t)size, f) : 0;
    fclose(f);
    if (!text || got != (size_t)size) return kit_fail(k, &d, text, err, errn, "the file was not read");
    if (!ai_j_parse(&d, text, got, err, errn)) return kit_fail(k, &d, text, err, errn, "not JSON");
    if (ai_j_num(&d, ai_j_get(&d, 0, "version"), 0) != 1) return kit_fail(k, &d, text, err, errn, "version is not 1");
    snprintf(k->zone, sizeof k->zone, "%s", ai_j_str(&d, ai_j_get(&d, 0, "zone"), ""));
    const int path_o = ai_j_get(&d, 0, "path"), ids = ai_j_get(&d, 0, "ids"), groups = ai_j_get(&d, 0, "groups");
    k->path_real = (float)ai_j_num(&d, ai_j_get(&d, path_o, "real"), 5.0);
    k->path_build = (float)ai_j_num(&d, ai_j_get(&d, path_o, "build"), 10.5);
    const int fl = ai_j_get(&d, ids, "floor"), ed = ai_j_get(&d, ids, "edge");
    if (ai_j_len(&d, fl) != 4 || ai_j_len(&d, ed) != 2) return kit_fail(k, &d, text, err, errn, "ids needs 4 floor ids and 2 edge ids");
    for (int i = 0; i < 4; i++) k->id_floor[i] = (uint8_t)ai_j_num(&d, ai_j_at(&d, fl, i), 0);
    for (int i = 0; i < 2; i++) k->id_edge[i] = (uint8_t)ai_j_num(&d, ai_j_at(&d, ed, i), 0);
    k->id_steep = (uint8_t)ai_j_num(&d, ai_j_get(&d, ids, "steep"), k->id_edge[0]);
    // Death Mountain Trail's, for a kit that has none
    static const float out0[10] = {1, 2, 3, 4, 6, 8, 10, 14, 18, 24}, ground0[10] = {0.4f, 0.9f, 1.7f, 2.7f, 4.2f, 6.2f, 8.4f, 10.1f, 12.2f, 15.5f};
    static const float top0[10] = {2.8f, 6.7f, 8.4f, 9.7f, 12.4f, 14.2f, 15.1f, 17.1f, 18.6f, 20.9f};
    const int eo = ai_j_get(&d, 0, "edge"), e_out = ai_j_get(&d, eo, "out"), e_ground = ai_j_get(&d, eo, "ground"), e_top = ai_j_get(&d, eo, "top");
    const int en = ai_j_len(&d, e_out);
    if (en >= 2 && en <= AI_EDGE && ai_j_len(&d, e_ground) == en && ai_j_len(&d, e_top) == en) {
        k->edge_n = en, k->edge_cover = (float)ai_j_num(&d, ai_j_get(&d, eo, "cover"), 0.55);
        vec(&d, e_out, k->edge_out, en), vec(&d, e_ground, k->edge_ground, en), vec(&d, e_top, k->edge_top, en);
    } else {
        k->edge_n = 10, k->edge_cover = 0.55f;
        memcpy(k->edge_out, out0, sizeof out0), memcpy(k->edge_ground, ground0, sizeof ground0), memcpy(k->edge_top, top0, sizeof top0);
    }
    for (int g = 0; g < AI_GROUPS; g++) {
        const int o = ai_j_get(&d, groups, group_names[g]);
        AiKitGroup *kg = &k->group[g];
        kg->per_m = (float)ai_j_num(&d, ai_j_get(&d, o, "per_m"), 0);
        kg->gap = (float)ai_j_num(&d, ai_j_get(&d, o, "gap"), 0);
        kg->overlap = (float)ai_j_num(&d, ai_j_get(&d, o, "overlap"), 0);
        kg->turn = (float)ai_j_num(&d, ai_j_get(&d, o, "turn"), 0);
        kg->band = (float)ai_j_num(&d, ai_j_get(&d, o, "band"), 0);
        const int sc = ai_j_get(&d, o, "scale");
        kg->scale[0] = (float)ai_j_num(&d, ai_j_at(&d, sc, 0), 1);
        kg->scale[1] = (float)ai_j_num(&d, ai_j_at(&d, sc, 1), 1);
    }
    const int fol = ai_j_get(&d, 0, "foliage");
    for (int i = 0; i < ai_j_len(&d, fol) && k->foliage_n < 8; i++) {
        const int o = ai_j_at(&d, fol, i);
        AiKitFoliage *kf = &k->foliage[k->foliage_n++];
        snprintf(kf->kind, sizeof kf->kind, "%s", ai_j_str(&d, ai_j_get(&d, o, "kind"), ""));
        kf->per_m2 = (float)ai_j_num(&d, ai_j_get(&d, o, "per_m2"), 0);
        kf->band = (float)ai_j_num(&d, ai_j_get(&d, o, "band"), 2.5);
    }
    const int models = ai_j_get(&d, 0, "models"), n = ai_j_len(&d, models);
    if (models < 0) return kit_fail(k, &d, text, err, errn, "no models");
    k->models = (AiKitModel *)calloc((size_t)(n ? n : 1), sizeof(AiKitModel));
    if (!k->models) return kit_fail(k, &d, text, err, errn, "out of memory");
    int o = d.n[models].first;
    for (int i = 0; i < n; i++, o = d.n[o].next) {
        AiKitModel *m = &k->models[k->model_n];
        const char *name = ai_j_str(&d, ai_j_get(&d, o, "name"), ""), *group = ai_j_str(&d, ai_j_get(&d, o, "group"), "");
        int g = 0;
        while (g < AI_GROUPS && strcmp(group, group_names[g])) g++;
        if (!name[0] || strlen(name) >= AI_NAME || g == AI_GROUPS) {
            if (err && errn > 0) snprintf(err, (size_t)errn, "kit: model %d has a bad name or group", i);
            return kit_fail(k, &d, text, err, errn, "");
        }
        snprintf(m->name, sizeof m->name, "%s", name);
        m->group = g;
        m->rises = (int)ai_j_num(&d, ai_j_get(&d, o, "rises"), 0);
        m->scatter = (int)ai_j_num(&d, ai_j_get(&d, o, "scatter"), 0);
        m->count = (int)ai_j_num(&d, ai_j_get(&d, o, "count"), 1);
        vec(&d, ai_j_get(&d, o, "size"), m->size, 3);
        vec(&d, ai_j_get(&d, o, "lo"), m->lo, 3);
        vec(&d, ai_j_get(&d, o, "hi"), m->hi, 3);
        m->bottom = (float)ai_j_num(&d, ai_j_get(&d, o, "bottom"), 0);
        m->top = (float)ai_j_num(&d, ai_j_get(&d, o, "top"), 0);
        m->tilt = (float)ai_j_num(&d, ai_j_get(&d, o, "tilt"), 0);
        m->edge = (float)ai_j_num(&d, ai_j_get(&d, o, "edge"), 0);
        const int op = ai_j_get(&d, o, "open");
        m->open_side = (float)ai_j_num(&d, ai_j_at(&d, op, 0), 0);
        m->open_at = (float)ai_j_num(&d, ai_j_at(&d, op, 1), 180);
        const int rl = ai_j_get(&d, o, "relief"), rt = ai_j_get(&d, rl, "top");
        const int rw = (int)ai_j_num(&d, ai_j_get(&d, rl, "w"), 0), rz = (int)ai_j_num(&d, ai_j_get(&d, rl, "d"), 0);
        if (rw > 0 && rz > 0 && rw * rz <= 16384 && ai_j_len(&d, rt) == rw * rz && (m->relief = (int16_t *)malloc(sizeof(int16_t) * (size_t)(rw * rz)))) {
            m->relief_w = rw, m->relief_d = rz;
            int at = 0;
            for (int e = d.n[rt].first; e >= 0; e = d.n[e].next) m->relief[at++] = (int16_t)d.n[e].num;
            const int ru = ai_j_get(&d, rl, "low");
            if (ai_j_len(&d, ru) == rw * rz && (m->under = (int16_t *)malloc(sizeof(int16_t) * (size_t)(rw * rz)))) {
                at = 0;
                for (int e = d.n[ru].first; e >= 0; e = d.n[e].next) m->under[at++] = (int16_t)d.n[e].num;
            }
            const int rr = ai_j_get(&d, rl, "rim"), rn = ai_j_len(&d, rr);
            if (rn >= 3 && rn <= 6000 && (m->rim = (int16_t *)malloc(sizeof(int16_t) * (size_t)rn))) {
                at = 0;
                for (int e = d.n[rr].first; e >= 0; e = d.n[e].next) m->rim[at++] = (int16_t)d.n[e].num;
                m->rim_n = rn / 3;
            }
        }
        k->model_n++;
    }
    ai_j_free(&d), free(text);
    return 1;
}
void ai_kit_free(AiKit *k) {
    for (int i = 0; k->models && i < k->model_n; i++) free(k->models[i].relief), free(k->models[i].under), free(k->models[i].rim);
    free(k->models);
    memset(k, 0, sizeof *k);
}
const AiKitModel *ai_kit_find(const AiKit *k, const char *name) {
    for (int i = 0; i < k->model_n; i++)
        if (!strcmp(k->models[i].name, name)) return &k->models[i];
    return NULL;
}

float ai_kit_mount(const AiKit *k, float out) {
    const float last = k->edge_n > 0 ? k->edge_out[k->edge_n - 1] : 0, o = out < AI_MOUNT_OUT ? out : AI_MOUNT_OUT;
    return o <= last ? ai_kit_edge(k, k->edge_top, o) : ai_kit_edge(k, k->edge_top, last) + o - last;
}
float ai_kit_edge(const AiKit *k, const float *v, float out) {
    float x0 = 0, y0 = 0;
    if (out <= 0) return 0;
    for (int i = 0; i < k->edge_n; i++) {
        if (out <= k->edge_out[i]) return y0 + (v[i] - y0) * (out - x0) / (k->edge_out[i] - x0);
        x0 = k->edge_out[i], y0 = v[i];
    }
    return y0;
}
