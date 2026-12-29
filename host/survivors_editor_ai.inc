#include "survivors_ai.h"

void survivors_ai_serve(Ctx *c, int64_t now);
AiGrid *survivors_ai_grid(void);
void survivors_ai_level_changed(int new_level);
AiGrid *survivors_ai_grid_make(float period, float low);
int survivors_ai_grid_whole(void);
void survivors_ai_grid_whole_set(void);

int survivors_ai_link_want;   // the Design panel's AI link button: 1 on
#if defined(_WIN32)

#define AI_LOOK_TICKS 30
#define AI_SHOT_TICKS 600
#define AI_OWN_CAP 8192
#define AI_JOIN_CAP 32
#define AI_FOLLOW_NS 1500000

int rx_control_shot(const char *path, int64_t after, void (*done)(void *ctx, int64_t present, int ok), void *ctx);

static int ai_hide_panels;

typedef struct { char name[64]; float pos[3], rot[3], scale; uint8_t owner, solid; } AiOwn;
static AiOwn *ai_own;
static int ai_own_n;
static char ai_own_dir[MAX_PATH];

static int ai_same(const AiOwn *o, const EdActor *e) {
    for (int i = 0; i < 3; i++)
        if (fabsf(o->pos[i] - e->pos[i]) > 0.005f || fabsf(o->rot[i] - e->rot[i]) > 1e-4f) return 0;
    return fabsf(o->scale - e->scale) <= 1e-3f && !strcmp(o->name, e->name);
}
static int ai_own_find(const EdActor *e) {
    for (int i = ai_own_n - 1; i >= 0; i--)
        if (ai_same(&ai_own[i], e)) return i;
    return -1;
}
static void ai_own_path(char *out, size_t cap) {
    char d[MAX_PATH];
    snprintf(d, sizeof d, "%s\\ai", level_dir);
    CreateDirectoryA(d, NULL);
    snprintf(out, cap, "%s\\owners.tsv", d);
}
static void ai_own_sync(void) {
    if (!ai_own && !(ai_own = (AiOwn *)calloc(AI_OWN_CAP, sizeof *ai_own))) return;
    if (!strcmp(ai_own_dir, level_dir)) return;
    snprintf(ai_own_dir, sizeof ai_own_dir, "%s", level_dir);
    ai_own_n = 0;
    if (!level_dir[0]) return;
    char path[MAX_PATH], line[256];
    ai_own_path(path, sizeof path);
    FILE *f = fopen(path, "r");
    while (f && ai_own_n < AI_OWN_CAP && fgets(line, sizeof line, f)) {
        AiOwn *o = &ai_own[ai_own_n];
        int owner, solid;
        if (sscanf(line, "%63s %f %f %f %f %f %f %f %d %d", o->name, &o->pos[0], &o->pos[1], &o->pos[2], &o->rot[0], &o->rot[1], &o->rot[2],
                   &o->scale, &owner, &solid) == 10)
            o->owner = (uint8_t)owner, o->solid = (uint8_t)solid, ai_own_n++;
    }
    if (f) fclose(f);
}
static void ai_own_prune(void);
static void ai_own_save(void) {
    if (!ai_own || !level_dir[0]) return;
    ai_own_prune();
    char path[MAX_PATH];
    ai_own_path(path, sizeof path);
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < ai_own_n; i++) {
        const AiOwn *o = &ai_own[i];
        fprintf(f, "%s %.9g %.9g %.9g %.9g %.9g %.9g %.9g %d %d\n", o->name, o->pos[0], o->pos[1], o->pos[2], o->rot[0], o->rot[1], o->rot[2],
                o->scale, o->owner, o->solid);
    }
    fclose(f);
}
static void ai_own_prune(void) {
    int k = 0;
    for (int i = 0; i < ai_own_n; i++) {
        int live = 0;
        for (int a = 0; a < act_n && !live; a++) live = ai_same(&ai_own[i], &acts[a]);
        if (live) ai_own[k++] = ai_own[i];
    }
    ai_own_n = k;
}
static void ai_own_set(const EdActor *e, int owner, int solid) {
    ai_own_sync();
    if (!ai_own) return;
    int i = ai_own_find(e);
    if (i < 0 && !owner) return;
    if (i < 0) {
        if (ai_own_n == AI_OWN_CAP) ai_own_prune();
        if (ai_own_n == AI_OWN_CAP) memmove(&ai_own[0], &ai_own[1], sizeof *ai_own * (size_t)--ai_own_n);
        i = ai_own_n++;
    }
    AiOwn *o = &ai_own[i];
    snprintf(o->name, sizeof o->name, "%s", e->name);
    memcpy(o->pos, e->pos, sizeof o->pos), memcpy(o->rot, e->rot, sizeof o->rot);
    o->scale = e->scale, o->owner = (uint8_t)owner, o->solid = (uint8_t)solid;
}
static int ai_owner_of(const EdActor *e, int *solid) {
    ai_own_sync();
    const int i = ai_own ? ai_own_find(e) : -1;
    if (solid) *solid = i >= 0 ? ai_own[i].solid : 0;
    return i >= 0 ? ai_own[i].owner : AI_OWNER_NONE;
}

typedef struct { const void *top, *bottom; int n, in_redo; } AiJoin;
static AiJoin ai_join[AI_JOIN_CAP];
static int ai_join_n;
static const void *ai_step_key(const EdStep *s) { return s->models ? (const void *)s->acts : s->n ? (const void *)s->data[0] : NULL; }
static void ai_join_drop(int j) { memmove(&ai_join[j], &ai_join[j + 1], sizeof ai_join[0] * (size_t)(ai_join_n - j - 1)), ai_join_n--; }
static void ai_join_mark(int in_redo, int n) {
    const EdStep *s = in_redo ? redo : undo;
    const int count = in_redo ? redo_n : undo_n;
    if (n < 2 || count < n) return;
    if (ai_join_n == AI_JOIN_CAP) ai_join_drop(0);
    ai_join[ai_join_n++] = (AiJoin){ai_step_key(&s[count - 1]), ai_step_key(&s[count - n]), n, in_redo};
}
static int ai_join_find(int in_redo) {
    const EdStep *s = in_redo ? redo : undo;
    const int count = in_redo ? redo_n : undo_n;
    if (!count) return -1;
    for (int j = ai_join_n - 1; j >= 0; j--) {
        const AiJoin *a = &ai_join[j];
        if (a->in_redo == in_redo && a->n <= count && a->top && a->top == ai_step_key(&s[count - 1]) && a->bottom == ai_step_key(&s[count - a->n])) return j;
    }
    return -1;
}
static int ai_undo_pair(Ctx *c, int back) {
    stroke_end();
    const int j = ai_join_find(!back);
    if (j < 0) return 0;
    const int n = ai_join[j].n;
    ai_join_drop(j);
    EdStep *from = back ? undo : redo, *to = back ? redo : undo;
    int *fn = back ? &undo_n : &redo_n, *tn = back ? &redo_n : &undo_n;
    if (*fn < n || *tn + n > ED_UNDO) return say("no room to %s the AI's command", back ? "undo" : "redo"), 1;
    for (int k = 0; k < n; k++) {
        EdStep tmp;
        memset(&tmp, 0, sizeof tmp);
        step_swap(c, &from[*fn - 1], &tmp);
        memset(&from[--*fn], 0, sizeof from[0]);
        to[(*tn)++] = tmp;
    }
    ai_join_mark(back, n);
    unsaved = 1;
    fol_live_all(1);
    say(back ? "undone (the AI's command, %d steps)" : "redone (the AI's command, %d steps)", n);
    return 1;
}

static const void *ai_seen_undo_top, *ai_seen_redo_top;
static int ai_seen_undo_n = -1, ai_seen_redo_n;
static void ai_stack_seen(void) {
    ai_seen_undo_n = undo_n, ai_seen_redo_n = redo_n;
    ai_seen_undo_top = undo_n ? ai_step_key(&undo[undo_n - 1]) : NULL, ai_seen_redo_top = redo_n ? ai_step_key(&redo[redo_n - 1]) : NULL;
}
static EdStep ai_tsteps[ED_UNDO], ai_mstep;
static int ai_tstep_n, ai_mstep_on, ai_cmd_on, ai_undo_short;
void survivors_editor_ai_begin(void) {
    stroke_end();
    for (int k = 0; k < ai_tstep_n; k++) step_free(&ai_tsteps[k]);
    if (ai_mstep_on) step_free(&ai_mstep);
    memset(ai_tsteps, 0, sizeof ai_tsteps), memset(&ai_mstep, 0, sizeof ai_mstep);
    ai_tstep_n = 0, ai_mstep_on = 0, ai_undo_short = 0, ai_cmd_on = 1;
}
static void ai_push(EdStep *s) {
    if (undo_n == ED_UNDO) {
        step_free(&undo[0]);
        memmove(&undo[0], &undo[1], sizeof undo[0] * (ED_UNDO - 1));
        memset(&undo[ED_UNDO - 1], 0, sizeof undo[0]);
        undo_n--;
    }
    undo[undo_n++] = *s;
    memset(s, 0, sizeof *s);
}
int survivors_editor_ai_end(void) {
    int pushed = 0;
    for (int k = 0; k < ai_tstep_n; k++)
        if (ai_tsteps[k].n) ai_push(&ai_tsteps[k]), pushed++;
    if (ai_mstep_on) ai_push(&ai_mstep), pushed++;
    ai_tstep_n = 0, ai_mstep_on = 0, ai_cmd_on = 0;
    if (!pushed) return 0;
    for (int i = 0; i < redo_n; i++) step_free(&redo[i]);
    redo_n = 0;
    for (int j = ai_join_n - 1; j >= 0; j--)
        if (ai_join[j].in_redo) ai_join_drop(j);
    if (pushed > 1) ai_join_mark(0, pushed);
    ai_stack_seen();
    unsaved = 1;
    return ai_undo_short ? -pushed : pushed;
}
static void ai_take_tile(int ti) {
    if (!ai_cmd_on) return;
    for (int k = 0; k < ai_tstep_n; k++)
        for (int i = 0; i < ai_tsteps[k].n; i++)
            if (ai_tsteps[k].tile[i] == ti) return;
    if (!ai_tstep_n || ai_tsteps[ai_tstep_n - 1].n >= ED_STEP_TILES) {
        if (ai_tstep_n >= ED_UNDO - 1) { ai_undo_short = 1; return; }
        memset(&ai_tsteps[ai_tstep_n++], 0, sizeof ai_tsteps[0]);
    }
    step_take(&ai_tsteps[ai_tstep_n - 1], ti);
}
static void ai_models_before(void) {
    if (!ai_cmd_on) { models_step(); return; }
    if (ai_mstep_on) return;
    memset(&ai_mstep, 0, sizeof ai_mstep);
    ai_mstep_on = models_snap(&ai_mstep);
}

int survivors_editor_ai_open(void) { return ed_on && level_dir[0] && ground_ok; }
void survivors_editor_ai_save(void) { if (ed_on && level_dir[0] && unsaved) edits_save(); }
const char *survivors_editor_ai_map(void) { return ed_map; }

int survivors_editor_ai_box(float *period, float *low, float *h_lo, float *h_hi) {
    const char *survivors_custom_files(void);
    const char *d = survivors_custom_files();
    char path[MAX_PATH], magic[4];
    float sq[2] = {0, 0};
    uint32_t n = 0;
    if (!d[0] || !ed_map[0]) return 0;
    snprintf(path, sizeof path, "%s\\survivors_ground_%s.bin", d, ed_map);
    FILE *f = fopen(path, "rb");
    const int ok = f && fread(magic, 1, 4, f) == 4 && !memcmp(magic, "SVGR", 4) && fread(&n, 4, 1, f) == 1 && fread(sq, 4, 2, f) == 2 && sq[0] > 0;
    if (f) fclose(f);
    if (!ok) return 0;
    *period = sq[0], *low = sq[1];
    int survivors_custom_floor(float *low, float *period);
    survivors_custom_floor(low, period);   // where Link can walk: the floor pieces, else the ground table's square
    float lo = -1e9f, hi = 1e9f;
    int any = 0;
    for (int i = 0; i < tile_n; i++) {
        const EdTile *t = &tiles[i];
        if (!t->addr || t->x0 > *low + *period || t->z0 > *low + *period || t->x0 + t->size < *low || t->z0 + t->size < *low) continue;
        lo = fmaxf(lo, t->lo), hi = fminf(hi, t->hi), any = 1;
    }
    *h_lo = lo, *h_hi = hi;
    return any ? 1 : 0;
}

static int ai_tile_write(int ti, const AiGrid *g, float wx0, float wz0, float wx1, float wz1, int heights, int paint, int take) {
    EdTile *t = &tiles[ti];
    if (!tile_live(t) || (!heights && !t->paint)) return 0;
    int xa = (int)floor((wx0 - t->x0) / t->step) + 2, xb = (int)ceil((wx1 - t->x0) / t->step) + 2;
    int za = (int)floor((wz0 - t->z0) / t->step) + 2, zb = (int)ceil((wz1 - t->z0) / t->step) + 2;
    if (xb < 0 || zb < 0 || xa > ED_W - 1 || za > ED_W - 1) return 0;
    xa = xa < 0 ? 0 : xa, za = za < 0 ? 0 : za, xb = xb > ED_W - 1 ? ED_W - 1 : xb, zb = zb > ED_W - 1 ? ED_W - 1 : zb;
    if (take) ai_take_tile(ti);
    const float gs = g->period / AI_N;
    int any = 0;
    for (int z = za; z <= zb; z++)
        for (int x = xa; x <= xb; x++) {
            if (z == 0 && x <= 1) continue;
            const float wx = t->x0 + (x - 2) * t->step, wz = t->z0 + (z - 2) * t->step;
            if (wx < wx0 || wx > wx1 || wz < wz0 || wz > wz1) continue;
            any = 1;
            if (heights) {
                double v = ai_grid_at(g, wx, wz);
                v = v < t->lo ? t->lo : v > t->hi ? t->hi : v;
                *hp(t, z, x) = (float)(v / 800);
            }
            if (paint && t->paint) {
                int gi = (int)((wx - g->low) / gs), gk = (int)((wz - g->low) / gs);
                gi = gi < 0 ? 0 : gi > AI_N - 1 ? AI_N - 1 : gi, gk = gk < 0 ? 0 : gk > AI_N - 1 ? AI_N - 1 : gk;
                const size_t cc = (size_t)gk * AI_N + gi;
                uint8_t a = g->id[2 * cc], b = g->id[2 * cc + 1], wb = g->weight[cc], wa = (uint8_t)(255 - wb);
                if (!wb || a == b) b = 127, wa = 255, wb = 0;
                else if (wb > wa) { const uint8_t u = a; a = b, b = u; const uint8_t v = wa; wa = wb, wb = v; }
                uint8_t *id = idp(t, z, x), *w = wtp(t, z, x);
                id[0] = a, id[1] = b, id[2] = id[3] = 127;
                w[0] = wa, w[1] = wb, w[2] = w[3] = 0;
            }
        }
    if (!any) return 0;
    tile_marked(t), tile_keep(t);
    return 1;
}
int survivors_editor_ai_ground_ex(const AiGrid *g, int x0, int z0, int x1, int z1, int heights, int paint) {
    if (!g || !g->h) return 0;
    const float gs = g->period / AI_N;
    const float wx0 = g->low + x0 * gs, wz0 = g->low + z0 * gs, wx1 = g->low + (x1 + 1) * gs, wz1 = g->low + (z1 + 1) * gs;
    if (heights && ground_keep_begin(wx0, wz0, wx1, wz1)) ai_models_before();
    int n = 0;
    for (int i = 0; i < tile_n; i++) n += ai_tile_write(i, g, wx0, wz0, wx1, wz1, heights, paint, 1);
    if (n) fol_live_area(wx0, wz0, wx1, wz1, 15, 1);
    if (heights) ground_keep_end();
    return n;
}
int survivors_editor_ai_ground(const AiGrid *g, int x0, int z0, int x1, int z1) { return survivors_editor_ai_ground_ex(g, x0, z0, x1, z1, 1, 1); }

static const EdTile *ai_finest_paint(double x, double z) {
    const EdTile *best = NULL;
    for (int i = 0; i < tile_n; i++)
        if (tiles[i].paint && tile_has(&tiles[i], x, z) && (!best || tiles[i].size < best->size)) best = &tiles[i];
    return best;
}
int survivors_editor_ai_sample(AiGrid *g, int x0, int z0, int x1, int z1) {
    if (!g || !g->h) return 0;
    const float gs = g->period / AI_N;
    int n = 0;
    for (int k = z0 < 0 ? 0 : z0; k <= z1 && k < AI_N; k++)
        for (int i = x0 < 0 ? 0 : x0; i <= x1 && i < AI_N; i++) {
            const float x = g->low + (i + 0.5f) * gs, z = g->low + (k + 0.5f) * gs;
            const size_t cc = (size_t)k * AI_N + i;
            if (!ground_at(x, z, &g->h[cc])) continue;
            n++;
            const EdTile *t = ai_finest_paint(x, z);
            if (!t) continue;
            int tx = (int)lround((x - t->x0) / t->step) + 2, tz = (int)lround((z - t->z0) / t->step) + 2;
            tx = tx < 0 ? 0 : tx > ED_W - 1 ? ED_W - 1 : tx, tz = tz < 0 ? 0 : tz > ED_W - 1 ? ED_W - 1 : tz;
            const uint8_t *id = idp(t, tz, tx), *w = wtp(t, tz, tx);
            int a = -1, b = -1;
            for (int s = 0; s < 4; s++) {
                if (!w[s] || id[s] == 127) continue;
                if (a < 0 || w[s] > w[a]) b = a, a = s;
                else if (b < 0 || w[s] > w[b]) b = s;
            }
            if (a < 0) continue;
            g->id[2 * cc] = id[a], g->id[2 * cc + 1] = b >= 0 ? id[b] : id[a];
            g->weight[cc] = b >= 0 ? (uint8_t)(255 * w[b] / (w[a] + w[b])) : 0;
        }
    return n;
}
int survivors_editor_ai_edited(const float box[4]) {
    for (int i = 0; i < tile_n; i++) {
        const EdTile *t = &tiles[i];
        if (t->mine && t->addr && t->x0 < box[2] && t->z0 < box[3] && t->x0 + t->size > box[0] && t->z0 + t->size > box[1]) return 1;
    }
    return 0;
}

static void ai_place_of(const EdActor *e, AiPlace *p) {
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", e->name);
    memcpy(p->pos, e->pos, sizeof p->pos), memcpy(p->rot, e->rot, sizeof p->rot);
    int solid = 0;
    p->scale = e->scale, p->owner = (uint8_t)ai_owner_of(e, &solid), p->solid = (uint8_t)solid, p->painted = (uint8_t)(e->painted != 0);
    p->fixed = (uint8_t)(e->fixed != 0);
}
int survivors_editor_ai_list(AiPlace *out, int cap) {
    if (!out) return act_n;
    int n = 0;
    for (int i = 0; i < act_n && n < cap; i++) ai_place_of(&acts[i], &out[n++]);
    return n;
}
int survivors_editor_ai_height(float x, float z, float *y) { return ground_at(x, z, y); }
static int ai_add(const AiPlace *p) {
    const int was = act_n;
    actor_add(p->name, p->pos, p->rot, p->scale);
    if (act_n == was) return 0;
    acts[act_n - 1].painted = p->painted;
    ai_own_set(&acts[act_n - 1], p->owner, p->solid);
    return 1;
}
int survivors_editor_ai_models(Ctx *c, const AiPlace *add, int add_n, int drop_owner, const float box[4]) {
    ai_own_sync();
    ai_models_before();
    for (int i = act_n - 1; drop_owner > AI_OWNER_NONE && i >= 0; i--) {
        const EdActor *e = &acts[i];
        if (e->pos[0] < box[0] || e->pos[2] < box[1] || e->pos[0] > box[2] || e->pos[2] > box[3]) continue;
        if (ai_owner_of(e, NULL) == drop_owner) actor_remove(c, i);
    }
    int added = 0;
    for (int i = 0; i < add_n; i++) added += ai_add(&add[i]);
    sel = -1;
    ai_own_save();
    return added;
}
int survivors_editor_ai_one(Ctx *c, int op, int index, const AiPlace *p) {
    ai_own_sync();
    if (op && (index < 0 || index >= act_n || acts[index].fixed)) return 0;
    ai_models_before();
    int ok = 1;
    if (op == 0) ok = ai_add(p);
    else if (op == 1) {
        EdActor *e = &acts[index];
        int solid = 0;
        const int owner = ai_owner_of(e, &solid);
        memcpy(e->pos, p->pos, sizeof e->pos), memcpy(e->rot, p->rot, sizeof e->rot);
        e->scale = p->scale > 0.01f ? p->scale : 1, e->remake = 1, unsaved = 1;
        if (owner) ai_own_set(e, owner, solid);
    } else actor_remove(c, index);
    sel = -1;
    ai_own_save();
    return ok;
}
int survivors_editor_ai_pick(float fx, float fy, AiPlace *out) {
    AcquireSRWLockShared(&ed_lock);
    const int i = view_ok ? pick_actor(fx * 2.0 - 1, 1 - fy * 2.0, scr_aspect) : -2;
    ReleaseSRWLockShared(&ed_lock);
    if (i >= 0) ai_place_of(&acts[i], out);
    return i;
}
int survivors_editor_ai_undo(Ctx *c, int back) {
    const int had = back ? undo_n : redo_n;
    if (!ai_undo_pair(c, back)) do_undo(c, back);
    return (back ? undo_n : redo_n) != had;
}

int survivors_editor_ai_catalog(const char *text, int limit, AiBuf *out) {
    assets_load();
    int n = 0;
    for (int i = 0; i < asset_n && n < limit; i++) {
        if (!has_text(assets[i], text)) continue;
        ai_buf_printf(out, "%s{\"name\":", n ? "," : "");
        ai_buf_str(out, assets[i]);
        const int k = asset_kind ? asset_kind[i] : -1;
        if (k >= 0) ai_buf_printf(out, ",\"kind\":"), ai_buf_str(out, kind_names[k]);
        if (asset_size && asset_size[i] >= 0) ai_buf_printf(out, ",\"size\":%.2f", asset_size[i]);
        ai_buf_printf(out, "}");
        n++;
    }
    return n;
}

static int ai_fol_kind(const char *kind) {
    static const char *const alias[FOL_KINDS] = {"Grass", "Moss", "Stone", "Under"};
    for (int k = 0; k < FOL_KINDS; k++)
        if (!_stricmp(kind, fol_live_kind[k]) || !_stricmp(kind, fol_ground_names[k]) || !_strnicmp(kind, alias[k], strlen(alias[k]))) return k;
    if (!_strnicmp(kind, "Turf", 4)) return 0;
    return -1;
}
int survivors_editor_ai_clumps(const AiClump *cl, int n, int clear, const float box[4]) {
    if (!fol_layer()) return -1;
    if (clear)
        for (int k = 0; k < FOL_KINDS; k++)
            for (int z = 0; z < fol_h; z++)
                for (int x = 0; x < fol_w; x++) {
                    const float cx = fol_x0 + (x + 0.5f) * FOL_CELL, cz = fol_z0 + (z + 0.5f) * FOL_CELL;
                    if (cx >= box[0] && cz >= box[1] && cx <= box[2] && cz <= box[3]) fol_grid[k][(size_t)z * fol_w + x] = 0;
                }
    const uint8_t v = (uint8_t)(fol_gdensity * 255.0f + 0.5f);
    int painted = 0;
    for (int i = 0; i < n; i++) {
        const int k = ai_fol_kind(cl[i].kind);
        if (k < 0) continue;
        const float r = fmaxf(cl[i].radius, FOL_CELL / 2);
        const int x0 = (int)floorf((cl[i].x - r - fol_x0) / FOL_CELL), x1 = (int)floorf((cl[i].x + r - fol_x0) / FOL_CELL);
        const int z0 = (int)floorf((cl[i].z - r - fol_z0) / FOL_CELL), z1 = (int)floorf((cl[i].z + r - fol_z0) / FOL_CELL);
        for (int z = z0 < 0 ? 0 : z0; z <= z1 && z < fol_h; z++)
            for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < fol_w; x++) {
                uint8_t *g = &fol_grid[k][(size_t)z * fol_w + x];
                if (*g < v) *g = v;
            }
        painted++;
    }
    fol_edited = 1, unsaved = 1;
    fol_live_area(box[0], box[1], box[2], box[3], 15, 0);
    return painted;
}

static int ai_look_state, ai_look_ticks, ai_look_result, ai_look_gen;
static double ai_cam_keep[5], ai_look_eye[3], ai_look_yaw, ai_look_pitch;
static char ai_look_path[MAX_PATH];
static int ai_look_pick = -1;
static volatile int ai_shot_gen_done, ai_shot_ok;
static void ai_shot_done(void *ctx, int64_t present, int ok) {
    (void)present;
    __atomic_store_n(&ai_shot_ok, ok, __ATOMIC_RELAXED);
    __atomic_store_n(&ai_shot_gen_done, (int)(intptr_t)ctx, __ATOMIC_RELEASE);
}
int survivors_editor_ai_look(const float eye[3], const float target[3], const char *path) {
    if (ai_look_state || !cam_ready) return 0;
    const double x = eye[0] - target[0], y = eye[1] - target[1], z = eye[2] - target[2];
    if (x * x + y * y + z * z < 1e-6) return 0;
    memcpy(ai_cam_keep, cam_eye, sizeof cam_eye), ai_cam_keep[3] = cam_yaw, ai_cam_keep[4] = cam_pitch;
    for (int i = 0; i < 3; i++) ai_look_eye[i] = eye[i];
    ai_look_yaw = atan2(x, z), ai_look_pitch = atan2(y, hypot(x, z));
    snprintf(ai_look_path, sizeof ai_look_path, "%s", path);
    ai_look_state = 1, ai_look_ticks = 0, ai_look_result = 0;
    ai_look_pick = asset_pick, asset_pick = -1;
    return 1;
}
static void ai_look_end(int result) {
    memcpy(cam_eye, ai_cam_keep, sizeof cam_eye), cam_yaw = ai_cam_keep[3], cam_pitch = ai_cam_keep[4];
    ai_hide_panels = 0, ai_look_result = result, ai_look_state = 3;
    if (asset_pick < 0) asset_pick = ai_look_pick;
    ai_look_pick = -1;
}
int survivors_editor_ai_look_done(void) {
    if (ai_look_state != 3) return ai_look_state ? 0 : -1;
    ai_look_state = 0;
    return ai_look_result;
}
int survivors_editor_ai_camera(const float eye[3], const float target[3]) {
    const double x = eye[0] - target[0], y = eye[1] - target[1], z = eye[2] - target[2];
    if (ai_look_state || !cam_ready || x * x + y * y + z * z < 1e-6) return 0;
    for (int i = 0; i < 3; i++) cam_eye[i] = eye[i];
    cam_yaw = atan2(x, z), cam_pitch = atan2(y, hypot(x, z));
    return 1;
}
static void ai_look_tick(void) {
    if (ai_look_state != 1 && ai_look_state != 2) return;
    if (!ed_on) return ai_look_end(-1);
    memcpy(cam_eye, ai_look_eye, sizeof cam_eye), cam_yaw = ai_look_yaw, cam_pitch = ai_look_pitch;
    ai_hide_panels = 1, asset_pick = -1;
    if (ai_look_state == 1) {
        if (++ai_look_ticks < AI_LOOK_TICKS) return;
        ai_look_gen = ai_look_gen % 1000000 + 1;
        if (!rx_control_shot(ai_look_path, -1, ai_shot_done, (void *)(intptr_t)ai_look_gen)) return ai_look_end(-1);
        ai_look_state = 2, ai_look_ticks = 0;
        return;
    }
    if (__atomic_load_n(&ai_shot_gen_done, __ATOMIC_ACQUIRE) == ai_look_gen) return ai_look_end(__atomic_load_n(&ai_shot_ok, __ATOMIC_RELAXED) ? 1 : -1);
    if (++ai_look_ticks > AI_SHOT_TICKS) ai_look_end(-1);
}

static uint64_t ai_seen_addr[ED_TILES];
static uint8_t *ai_seen_mine[ED_TILES];
static int ai_seen_n;
static char ai_seen_level[MAX_PATH];
static int ai_dirty, ai_dx0, ai_dz0, ai_dx1, ai_dz1, ai_drow, ai_dirty_fresh, ai_was_stroking;
static float ai_stroke_box[4];
static void ai_dirty_cells(int x0, int z0, int x1, int z1, int fresh) {
    x0 = x0 < 0 ? 0 : x0, z0 = z0 < 0 ? 0 : z0, x1 = x1 > AI_N - 1 ? AI_N - 1 : x1, z1 = z1 > AI_N - 1 ? AI_N - 1 : z1;
    if (x1 < x0 || z1 < z0) return;
    if (ai_dirty) x0 = x0 < ai_dx0 ? x0 : ai_dx0, z0 = z0 < ai_dz0 ? z0 : ai_dz0, x1 = x1 > ai_dx1 ? x1 : ai_dx1, z1 = z1 > ai_dz1 ? z1 : ai_dz1;
    ai_dx0 = x0, ai_dz0 = z0, ai_dx1 = x1, ai_dz1 = z1, ai_drow = z0, ai_dirty = 1, ai_dirty_fresh |= fresh;
}
static void ai_dirty_world(const AiGrid *g, float x0, float z0, float x1, float z1) {
    const float gs = g->period / AI_N;
    ai_dirty_cells((int)floorf((x0 - g->low) / gs) - 1, (int)floorf((z0 - g->low) / gs) - 1, (int)floorf((x1 - g->low) / gs) + 1,
                   (int)floorf((z1 - g->low) / gs) + 1, 0);
}
void survivors_editor_ai_follow_all(void) { ai_dirty_cells(0, 0, AI_N - 1, AI_N - 1, 1); }
static AiGrid *ai_follow_grid(void) {
    AiGrid *g = survivors_ai_grid();
    float period, low, lo, hi;
    if (g || !level_dir[0] || !survivors_editor_ai_box(&period, &low, &lo, &hi)) return g;
    if ((g = survivors_ai_grid_make(period, low))) survivors_editor_ai_follow_all();
    return g;
}
static void ai_step_dirty(const AiGrid *g, const EdStep *st) {
    for (int i = 0; i < st->n; i++) {
        const EdTile *t = &tiles[st->tile[i]];
        ai_dirty_world(g, t->x0 - 2 * t->step, t->z0 - 2 * t->step, t->x0 + t->size + 2 * t->step, t->z0 + t->size + 2 * t->step);
    }
}
static void ai_follow_tick(void) {
    const int stroke_now = stroking && tool <= T_PAINT;
    if (ai_cmd_on) return;
    if (stroke_now && aim_ok) {
        if (!ai_was_stroking) ai_stroke_box[0] = ai_stroke_box[1] = 1e9f, ai_stroke_box[2] = ai_stroke_box[3] = -1e9f;
        ai_stroke_box[0] = fminf(ai_stroke_box[0], aim[0] - radius), ai_stroke_box[1] = fminf(ai_stroke_box[1], aim[2] - radius);
        ai_stroke_box[2] = fmaxf(ai_stroke_box[2], aim[0] + radius), ai_stroke_box[3] = fmaxf(ai_stroke_box[3], aim[2] + radius);
        AiGrid *g = ai_follow_grid();
        if (g) ai_dirty_world(g, aim[0] - radius, aim[2] - radius, aim[0] + radius, aim[2] + radius);
    }
    const int undo_new = undo_n > ai_seen_undo_n || (undo_n && undo_n == ai_seen_undo_n && ai_step_key(&undo[undo_n - 1]) != ai_seen_undo_top);
    const int redo_new = redo_n > ai_seen_redo_n;
    const int changed = undo_n != ai_seen_undo_n || redo_n != ai_seen_redo_n || undo_new ||
                        (redo_n && ai_step_key(&redo[redo_n - 1]) != ai_seen_redo_top);
    if (changed && ai_seen_undo_n >= 0) {
        AiGrid *g = ai_follow_grid();
        const int moved = abs(undo_n - ai_seen_undo_n) > 1 || abs(redo_n - ai_seen_redo_n) > 1;
        if (!g) {
        } else if (moved) ai_dirty_cells(0, 0, AI_N - 1, AI_N - 1, 0);
        else if (undo_new && ai_was_stroking && ai_stroke_box[2] >= ai_stroke_box[0])
            ai_dirty_world(g, ai_stroke_box[0], ai_stroke_box[1], ai_stroke_box[2], ai_stroke_box[3]);
        else if (undo_new) ai_step_dirty(g, &undo[undo_n - 1]);
        else if (redo_new) ai_step_dirty(g, &redo[redo_n - 1]);
        else ai_dirty_cells(0, 0, AI_N - 1, AI_N - 1, 0);
    }
    ai_stack_seen();
    ai_was_stroking = stroke_now;
    AiGrid *g = survivors_ai_grid();
    if (!ai_dirty || !g || !ground_ok) return;
    const int64_t t0 = hos_now_ns();
    while (ai_drow <= ai_dz1 && hos_now_ns() - t0 < AI_FOLLOW_NS) survivors_editor_ai_sample(g, ai_dx0, ai_drow, ai_dx1, ai_drow), ai_drow++;
    if (ai_drow > ai_dz1) {
        if (ai_dirty_fresh) survivors_ai_grid_whole_set();
        ai_dirty = 0, ai_dirty_fresh = 0;
    }
}

static uint64_t ai_seen_addr[ED_TILES];
static uint8_t *ai_seen_mine[ED_TILES];
static int ai_seen_n;
static char ai_seen_level[MAX_PATH];
static void ai_tiles_tick(void) {
    const int new_level = strcmp(ai_seen_level, level_dir) != 0;
    if (new_level || (!tile_n && ai_seen_n)) {
        snprintf(ai_seen_level, sizeof ai_seen_level, "%s", level_dir);
        survivors_ai_level_changed(new_level);
        ai_join_n = 0, ai_dirty = 0, ai_dirty_fresh = 0, ai_was_stroking = 0;
        ai_stack_seen();
    }
    AiGrid *g = survivors_ai_grid_whole() ? survivors_ai_grid() : NULL;
    int put = 0;
    for (int i = 0; i < tile_n; i++) {
        const int changed = i >= ai_seen_n || tiles[i].addr != ai_seen_addr[i] || (ai_seen_mine[i] && ai_seen_mine[i] != tiles[i].mine);
        if (changed && g && tile_live(&tiles[i])) put += ai_tile_write(i, g, g->low, g->low, g->low + g->period, g->low + g->period, 1, 1, 0);
        ai_seen_addr[i] = tiles[i].addr, ai_seen_mine[i] = tiles[i].mine;
    }
    ai_seen_n = tile_n;
    if (put) {
        fol_live_all(1);
        hos_log("survivors: editor: %d tiles found again: the kept ground (the AI's and the hand's) put back", put);
    }
    ai_follow_tick();
}
int hos_control_ai_link(int on);

// The create call's rotation is not used for the Land_ models: the turn is written into the bone world matrices
enum { AI_TURN_SLOTS = 16384, AI_TURN_FULL = 12000 };
typedef struct { uint64_t actor; int64_t made_at; float rot[3], col[3]; } AiTurn;
static AiTurn *ai_turns;
static int ai_turn_n;
static AiTurn *ai_turn_slot(uint64_t actor, int64_t made_at) {
    for (uint32_t i = (uint32_t)(actor >> 4) % AI_TURN_SLOTS;; i = (i + 1) % AI_TURN_SLOTS) {
        AiTurn *t = &ai_turns[i];
        if (!t->actor) ai_turn_n++, t->actor = actor, t->made_at = made_at, t->col[0] = t->col[1] = t->col[2] = 0;
        if (t->actor == actor && t->made_at == made_at) return t;
    }
}
static void ai_turn_trim(void) {
    AiTurn *old = ai_turns;
    if (!(ai_turns = (AiTurn *)calloc(AI_TURN_SLOTS, sizeof *ai_turns))) { ai_turns = old; return; }
    ai_turn_n = 0;
    for (int i = 0; i < act_n; i++)
        for (int k = 0; k < AI_TURN_SLOTS && acts[i].actor; k++)
            if (old[k].actor == acts[i].actor && old[k].made_at == acts[i].made_at) { *ai_turn_slot(old[k].actor, old[k].made_at) = old[k]; break; }
    free(old);
}
static void ai_turn_one(Ctx *c, const EdActor *e) {
    for (int i = 0; i < MV_SLOTS; i++)
        if (movers[i].who == e && movers[i].actor == e->actor) return;
    int bones = 0;
    const uint64_t m = sv_model_worlds(c, e->actor, &bones);
    if (!m || bones < 1 || !sv_bone_sane(c, m)) return;
    if (bones > MV_BONES) bones = MV_BONES;
    AiTurn *t = ai_turn_slot(e->actor, e->made_at);
    float col[3];
    for (int n = 0; n < 3; n++) col[n] = oot_load_float(c, m + 4 * (uint64_t)n);
    const float len = sqrtf(col[0] * col[0] + col[1] * col[1] + col[2] * col[2]);
    if (len < 1e-6f) return;
    for (int n = 0; n < 3; n++) col[n] /= len;
    if (!memcmp(t->rot, e->rot, sizeof t->rot) &&
        col[0] * t->col[0] + col[1] * t->col[1] + col[2] * t->col[2] > 0.9995f) return;
    const float cx = cosf(e->rot[0]), sx = sinf(e->rot[0]), cy = cosf(e->rot[1]), sy = sinf(e->rot[1]), cz = cosf(e->rot[2]), sz = sinf(e->rot[2]);
    const float r[9] = {cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx,
                        sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx,
                        -sy, cy * sx, cy * cx};
    for (int k = 0; k < bones; k++) {
        const uint64_t b = m + 0x40 * (uint64_t)k;
        if (k && !sv_bone_sane(c, b)) continue;
        for (int j = 0; j < 4; j++) {
            float v[3], w[3];
            for (int n = 0; n < 3; n++) v[n] = oot_load_float(c, b + 16 * (uint64_t)j + 4 * (uint64_t)n) - (j == 3 ? e->made_pos[n] : 0);
            for (int n = 0; n < 3; n++) w[n] = r[3 * n] * v[0] + r[3 * n + 1] * v[1] + r[3 * n + 2] * v[2] + (j == 3 ? e->made_pos[n] : 0);
            for (int n = 0; n < 3; n++) bone_store(c, b + 16 * (uint64_t)j + 4 * (uint64_t)n, w[n]);
            if (!k && !j) {
                const float wl = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
                for (int n = 0; n < 3; n++) t->col[n] = wl > 1e-6f ? w[n] / wl : 0;
            }
        }
    }
    sv_model_bones_written(c, e->actor);
    memcpy(t->rot, e->rot, sizeof t->rot);
}
static void ai_turn_note(Ctx *c, const EdActor *e) {   // the editor turned the bones to e->rot: not turned again
    if (!ai_turns) return;
    int bones = 0;
    const uint64_t m = sv_model_worlds(c, e->actor, &bones);
    if (!m || bones < 1) return;
    AiTurn *t = ai_turn_slot(e->actor, e->made_at);
    float col[3];
    for (int n = 0; n < 3; n++) col[n] = oot_load_float(c, m + 4 * (uint64_t)n);
    const float len = sqrtf(col[0] * col[0] + col[1] * col[1] + col[2] * col[2]);
    for (int n = 0; n < 3; n++) t->col[n] = len > 1e-6f ? col[n] / len : 0;
    memcpy(t->rot, e->rot, sizeof t->rot);
}
static void ai_turn_tick(Ctx *c) {
    if (!ai_turns && !(ai_turns = (AiTurn *)calloc(AI_TURN_SLOTS, sizeof *ai_turns))) return;
    if (ai_turn_n > AI_TURN_FULL) ai_turn_trim();
    for (int i = 0; i < act_n; i++) {
        const EdActor *e = &acts[i];
        if (e->actor && !e->remake && (e->rot[0] != 0 || e->rot[1] != 0 || e->rot[2] != 0) && sv_plausible(e->actor + 0x31c, 12)) ai_turn_one(c, e);
    }
}
static void ai_unpaint_owned(void) {
    static char done[MAX_PATH];
    if (!level_dir[0] || !act_n || !strcmp(done, level_dir)) return;
    snprintf(done, sizeof done, "%s", level_dir);
    for (int i = 0; i < act_n; i++)
        if (acts[i].painted && ai_owner_of(&acts[i], NULL) != AI_OWNER_NONE) acts[i].painted = 0;
}
void survivors_editor_ai_tick(Ctx *c, int64_t now) {
    static int linked = -1;
    if (linked != survivors_ai_link_want) linked = survivors_ai_link_want, hos_control_ai_link(linked);
    ai_unpaint_owned();
    ai_tiles_tick();
    if (ed_on || act_n) ai_turn_tick(c);   // (a level played too: the create call's turn is not used)
    survivors_ai_serve(c, now);
    ai_look_tick();
}

int survivors_editor_ai_fol_paint(const float (*line)[2], int ln, float r, const char *kind, float density) {
    const int k = ai_fol_kind(kind);
    if (k < 0) return -2;
    if (!fol_layer()) return -1;
    float box[4] = {1e9f, 1e9f, -1e9f, -1e9f};
    for (int i = 0; i < ln; i++)
        box[0] = fminf(box[0], line[i][0] - r), box[1] = fminf(box[1], line[i][1] - r), box[2] = fmaxf(box[2], line[i][0] + r), box[3] = fmaxf(box[3], line[i][1] + r);
    const int x0 = (int)floorf((box[0] - fol_x0) / FOL_CELL), x1 = (int)floorf((box[2] - fol_x0) / FOL_CELL);
    const int z0 = (int)floorf((box[1] - fol_z0) / FOL_CELL), z1 = (int)floorf((box[3] - fol_z0) / FOL_CELL);
    int painted = 0;
    for (int z = z0 < 0 ? 0 : z0; z <= z1 && z < fol_h; z++)
        for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < fol_w; x++) {
            const float cx = fol_x0 + (x + 0.5f) * FOL_CELL, cz = fol_z0 + (z + 0.5f) * FOL_CELL;
            float d = 1e9f;
            for (int i = 0; i < ln; i++) {
                const float *a = line[i], *b = line[i + 1 < ln ? i + 1 : i];
                const float vx = b[0] - a[0], vz = b[1] - a[1], ll = vx * vx + vz * vz;
                const float t = ll > 0 ? fmaxf(0, fminf(1, ((cx - a[0]) * vx + (cz - a[1]) * vz) / ll)) : 0;
                d = fminf(d, hypotf(cx - a[0] - t * vx, cz - a[1] - t * vz));
            }
            if (d >= r) continue;
            const float f = 0.5f * (1 + cosf(3.14159265f * d / r));
            uint8_t *g = &fol_grid[k][(size_t)z * fol_w + x];
            *g = (uint8_t)(*g + (density * 255.0f - *g) * f + 0.5f);
            painted++;
        }
    fol_edited = 1, unsaved = 1;
    fol_live_area(box[0], box[1], box[2], box[3], 15, 0);
    return painted;
}
#else

int survivors_editor_ai_open(void) { return 0; }
void survivors_editor_ai_save(void) {}
const char *survivors_editor_ai_map(void) { return ""; }
int survivors_editor_ai_box(float *period, float *low, float *h_lo, float *h_hi) { (void)period, (void)low, (void)h_lo, (void)h_hi; return 0; }
int survivors_editor_ai_ground_ex(const AiGrid *g, int x0, int z0, int x1, int z1, int heights, int paint) { (void)g, (void)x0, (void)z0, (void)x1, (void)z1, (void)heights, (void)paint; return 0; }
int survivors_editor_ai_ground(const AiGrid *g, int x0, int z0, int x1, int z1) { (void)g, (void)x0, (void)z0, (void)x1, (void)z1; return 0; }
int survivors_editor_ai_sample(AiGrid *g, int x0, int z0, int x1, int z1) { (void)g, (void)x0, (void)z0, (void)x1, (void)z1; return 0; }
int survivors_editor_ai_edited(const float box[4]) { (void)box; return 0; }
int survivors_editor_ai_list(AiPlace *out, int cap) { (void)out, (void)cap; return 0; }
int survivors_editor_ai_height(float x, float z, float *y) { (void)x, (void)z, (void)y; return 0; }
int survivors_editor_ai_models(Ctx *c, const AiPlace *add, int add_n, int drop_owner, const float box[4]) { (void)c, (void)add, (void)add_n, (void)drop_owner, (void)box; return 0; }
int survivors_editor_ai_one(Ctx *c, int op, int index, const AiPlace *p) { (void)c, (void)op, (void)index, (void)p; return 0; }
int survivors_editor_ai_undo(Ctx *c, int back) { (void)c, (void)back; return 0; }
int survivors_editor_ai_pick(float fx, float fy, AiPlace *out) { (void)fx, (void)fy, (void)out; return -2; }
int survivors_editor_ai_camera(const float eye[3], const float target[3]) { (void)eye, (void)target; return 0; }
void survivors_editor_ai_begin(void) {}
int survivors_editor_ai_end(void) { return 0; }
int survivors_editor_ai_catalog(const char *text, int limit, AiBuf *out) { (void)text, (void)limit, (void)out; return 0; }
int survivors_editor_ai_clumps(const AiClump *cl, int n, int clear, const float box[4]) { (void)cl, (void)n, (void)clear, (void)box; return -1; }
int survivors_editor_ai_look(const float eye[3], const float target[3], const char *path) { (void)eye, (void)target, (void)path; return 0; }
int survivors_editor_ai_look_done(void) { return -1; }
int hos_control_ai_link(int on);
void survivors_editor_ai_tick(Ctx *c, int64_t now) {
    static int linked = -1;
    if (linked != survivors_ai_link_want) linked = survivors_ai_link_want, hos_control_ai_link(linked);
    survivors_ai_serve(c, now);
}
void survivors_editor_ai_follow_all(void) {}

int survivors_editor_ai_fol_paint(const float (*line)[2], int ln, float r, const char *kind, float density) { (void)line, (void)ln, (void)r, (void)kind, (void)density; return -1; }
#endif
