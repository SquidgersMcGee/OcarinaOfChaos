#include "survivors.h"
#include "survivors_ai.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>

#if defined(_WIN32)
static SRWLOCK q_mu = SRWLOCK_INIT;
#define Q_LOCK() AcquireSRWLockExclusive(&q_mu)
#define Q_UNLOCK() ReleaseSRWLockExclusive(&q_mu)
#else
#include <pthread.h>
static pthread_mutex_t q_mu = PTHREAD_MUTEX_INITIALIZER;
#define Q_LOCK() pthread_mutex_lock(&q_mu)
#define Q_UNLOCK() pthread_mutex_unlock(&q_mu)
#endif

int survivors_ai_submit(const char *op, const char *args_json);
int survivors_ai_result(int ticket, char **out_json, int *ok);
void survivors_ai_cancel(int ticket);
void survivors_ai_serve(Ctx *c, int64_t now);
AiGrid *survivors_ai_grid(void);
void survivors_ai_level_changed(int new_level);
AiGrid *survivors_ai_grid_make(float period, float low);
int survivors_ai_grid_whole(void);
void survivors_ai_grid_whole_set(void);
void survivors_editor_ai_follow_all(void);

int survivors_editor_ai_open(void);
void survivors_editor_ai_save(void);
const char *survivors_editor_ai_map(void);
int survivors_editor_ai_box(float *period, float *low, float *h_lo, float *h_hi);
int survivors_editor_ai_ground_ex(const AiGrid *g, int x0, int z0, int x1, int z1, int heights, int paint);
int survivors_editor_ai_sample(AiGrid *g, int x0, int z0, int x1, int z1);
int survivors_editor_ai_fol_paint(const float (*line)[2], int ln, float r, const char *kind, float density);
int survivors_editor_ai_edited(const float box[4]);
int survivors_editor_ai_list(AiPlace *out, int cap);
int survivors_editor_ai_height(float x, float z, float *y);
int survivors_editor_ai_models(Ctx *c, const AiPlace *add, int add_n, int drop_owner, const float box[4]);
int survivors_editor_ai_one(Ctx *c, int op, int index, const AiPlace *p);
int survivors_editor_ai_undo(Ctx *c, int back);
int survivors_editor_ai_pick(float fx, float fy, AiPlace *out);   // -1: none there, -2: no view yet
int survivors_editor_ai_camera(const float eye[3], const float target[3]);
void survivors_editor_ai_begin(void);
int survivors_editor_ai_end(void);
int survivors_editor_ai_catalog(const char *text, int limit, AiBuf *out);
int survivors_editor_ai_clumps(const AiClump *cl, int n, int clear, const float box[4]);
int survivors_editor_ai_look(const float eye[3], const float target[3], const char *path);
int survivors_editor_ai_look_done(void);
const char *survivors_editor_level_dir(void);
const char *survivors_custom_files(void);

#define AI_Q 32
#define AI_VIEWS 16
#define AI_CLUMPS 2048
#define AI_PI 3.14159265358979
#define AREA_BLEND 15.0f   // metres inside a layout's area over which its ground blends into the ground round it

enum { R_FREE, R_WAIT, R_RUN, R_DONE };
typedef struct { int ticket, state, cancelled, ok; char op[16]; char *args, *out; } AiReq;
static AiReq q[AI_Q];
static int q_next = 1;

int survivors_ai_submit(const char *op, const char *args_json) {
    if (!survivors_editor_ai_open()) return 0;
    char *args = strdup(args_json && *args_json ? args_json : "{}");
    if (!args) return 0;
    int ticket = 0;
    Q_LOCK();
    for (int i = 0; i < AI_Q; i++)
        if (q[i].state == R_FREE) {
            ticket = q_next, q_next = q_next >= 0x3fffffff ? 1 : q_next + 1;
            memset(&q[i], 0, sizeof q[i]);
            q[i].ticket = ticket, q[i].state = R_WAIT, q[i].args = args;
            snprintf(q[i].op, sizeof q[i].op, "%s", op ? op : "");
            break;
        }
    Q_UNLOCK();
    if (!ticket) free(args);
    return ticket;
}
static char *dup_text(const char *s) {
    char *p = (char *)malloc(strlen(s) + 1);
    if (p) strcpy(p, s);
    return p;
}
int survivors_ai_result(int ticket, char **out_json, int *ok) {
    int found = 0, done = 0;
    Q_LOCK();
    for (int i = 0; i < AI_Q && !found; i++) {
        if (q[i].state == R_FREE || q[i].ticket != ticket) continue;
        found = 1;
        if (q[i].state != R_DONE) break;
        done = 1, *out_json = q[i].out, *ok = q[i].ok;
        free(q[i].args);
        memset(&q[i], 0, sizeof q[i]);
    }
    Q_UNLOCK();
    if (!found) *out_json = dup_text("{\"error\":\"gone\",\"message\":\"the level editor has no such request\"}"), *ok = 0;
    return !found || done;
}
void survivors_ai_cancel(int ticket) {
    Q_LOCK();
    for (int i = 0; i < AI_Q; i++) {
        if (q[i].state == R_FREE || q[i].ticket != ticket) continue;
        if (q[i].state == R_RUN) q[i].cancelled = 1;
        else free(q[i].args), free(q[i].out), memset(&q[i], 0, sizeof q[i]);
    }
    Q_UNLOCK();
}

static AiLayout lay, lay_tmp;
static float lay_area[4];
static int lay_area_on;
static volatile float cam_tan;
static void lay_view(void) {
    const double x = topdown_face[0], z = topdown_face[1], n = hypot(x, z);
    lay.view[0] = n > 1e-4 ? (float)(x / n) : 0, lay.view[1] = n > 1e-4 ? (float)(z / n) : -1;
    lay.cam[0] = (float)scfg.camera_height, lay.cam[1] = (float)scfg.camera_back, lay.cam[2] = cam_tan;
}
static int lay_have;
static AiGrid grid;
static int grid_shaped, grid_whole;
static float *shape_h;
static AiKit kit;
static int kit_ok;
static char kit_zone[64];
static AiPlace places[AI_PLACES], others[AI_PLACES];
static AiClump clumps[AI_CLUMPS];

AiGrid *survivors_ai_grid(void) { return grid.h ? &grid : NULL; }
int survivors_ai_grid_whole(void) { return grid.h && grid_whole; }
void survivors_ai_grid_whole_set(void) { grid_whole = grid.h != NULL; }
AiGrid *survivors_ai_grid_make(float period, float low) {
    if (grid.h) return &grid;
    if (!ai_grid_new(&grid, period, low)) return NULL;
    grid_shaped = 0, grid_whole = 0;
    return &grid;
}
void survivors_ai_level_changed(int new_level) {
    if (grid.h) ai_grid_free(&grid);
    grid_shaped = 0, grid_whole = 0, lay_have = 0;
    if (new_level) free(shape_h), shape_h = NULL;
}

static int fail(AiBuf *b, const char *code, const char *fmt, ...) {
    char msg[600];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    b->n = 0;
    if (b->p) b->p[0] = 0;
    ai_buf_printf(b, "{\"error\":");
    ai_buf_str(b, code);
    ai_buf_printf(b, ",\"message\":");
    ai_buf_str(b, msg);
    ai_buf_printf(b, "}");
    return 0;
}
static const char *zone_name(void) {
    const char *d = survivors_custom_files(), *s = strrchr(d, '\\'), *t = strrchr(d, '/');
    if (t > s) s = t;
    return s ? s + 1 : d;
}
static void ai_dir(char *out, size_t cap) {
    snprintf(out, cap, "%s\\ai", survivors_editor_level_dir());
    CreateDirectoryA(out, NULL);
}
static char *read_text(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *t = n >= 0 && n < (64L << 20) ? (char *)malloc((size_t)n + 1) : NULL;
    if (t && fread(t, 1, (size_t)n, f) != (size_t)n) free(t), t = NULL;
    fclose(f);
    if (t) t[n] = 0, *len = (size_t)n;
    return t;
}
static int kit_ready(AiBuf *b) {
    const char *z = zone_name();
    if (kit_ok && !strcmp(kit_zone, z)) return 1;
    if (kit_ok) ai_kit_free(&kit), kit_ok = 0;
    char rel[160], path[MAX_PATH], err[200];
    snprintf(rel, sizeof rel, "ai_kits\\%s\\kit.json", z);
    if (!z[0] || !survivors_home(path, sizeof path, rel)) return fail(b, "no_kit", "the level has no zone, so there is no kit");
    if (!ai_kit_load(path, &kit, err, sizeof err))
        return fail(b, "no_kit", "the kit %s was not read (%s): the game's update makes it (nx2/make_game.py, make_survivors_kits)", path, err);
    snprintf(kit_zone, sizeof kit_zone, "%s", z);
    return kit_ok = 1;
}
static int layout_ready(void) {
    if (lay_have) return 1;
    char dir[MAX_PATH], path[MAX_PATH + 16], err[200];
    size_t n = 0;
    ai_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s\\layout.json", dir);
    char *t = read_text(path, &n);
    lay_have = t && ai_layout_parse(t, n, &lay, err, sizeof err);
    free(t);
    return lay_have;
}
static void layout_save(void) {
    char dir[MAX_PATH], path[MAX_PATH + 16];
    AiBuf b = {0};
    ai_layout_json(&lay, &b);
    ai_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s\\layout.json", dir);
    FILE *f = b.failed ? NULL : fopen(path, "wb");
    if (f) fwrite(b.p, 1, b.n, f), fclose(f);
    ai_buf_free(&b);
    snprintf(path, sizeof path, "%s\\events.txt", survivors_editor_level_dir());
    int gates = 0;
    for (int i = 0; i < lay.n; i++) gates += lay.f[i].type == AI_GATE;
    if (!gates) {
        remove(path);
        return;
    }
    f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < lay.n; i++) {
        const AiFeature *g = &lay.f[i];
        float y;
        if (g->type != AI_GATE || !survivors_editor_ai_height(g->pt[0][0], g->pt[0][1], &y)) continue;
        fprintf(f, "gate %.0f %.2f %.2f %.2f %.4f %s\n", g->opens, g->pt[0][0], y, g->pt[0][1], g->yaw * AI_PI / 180, g->model);
    }
    fclose(f);
}

static void j_write(AiBuf *b, const AiJDoc *d, int node) {
    const AiJNode *n = &d->n[node];
    if (n->type == AI_J_NULL) ai_buf_printf(b, "null");
    else if (n->type == AI_J_BOOL) ai_buf_printf(b, n->num != 0 ? "true" : "false");
    else if (n->type == AI_J_NUM) ai_buf_printf(b, "%.17g", n->num);
    else if (n->type == AI_J_STR) ai_buf_str(b, n->s);
    else {
        const int obj = n->type == AI_J_OBJ;
        ai_buf_printf(b, obj ? "{" : "[");
        for (int i = n->first, k = 0; i >= 0; i = d->n[i].next, k++) {
            if (k) ai_buf_printf(b, ",");
            if (obj) ai_buf_str(b, d->n[i].key), ai_buf_printf(b, ":");
            j_write(b, d, i);
        }
        ai_buf_printf(b, obj ? "}" : "]");
    }
}
static int j_nums(const AiJDoc *d, int arr, float *out, int n) {
    if (arr < 0 || d->n[arr].type != AI_J_ARR || ai_j_len(d, arr) != n) return 0;
    for (int i = 0; i < n; i++) {
        const int e = ai_j_at(d, arr, i);
        if (d->n[e].type != AI_J_NUM) return 0;
        out[i] = (float)d->n[e].num;
    }
    return 1;
}
static int j_true(const AiJDoc *d, int node) { return node >= 0 && d->n[node].type == AI_J_BOOL && d->n[node].num != 0; }

typedef struct { float period, low, h_lo, h_hi; } Square;
static int square(Square *s, AiBuf *b) {
    if (!survivors_editor_ai_box(&s->period, &s->low, &s->h_lo, &s->h_hi))
        return fail(b, "no_square", "the zone's ground table (survivors_ground_%s.bin) was not read, or no tile of the level is found", survivors_editor_ai_map());
    ai_layout_box(s->low, s->period);
    return 1;
}
static void grid_cells(const Square *s, const float box[4], int *x0, int *z0, int *x1, int *z1) {
    const float gs = s->period / AI_N;
    int v[4] = {(int)floorf((box[0] - s->low) / gs), (int)floorf((box[1] - s->low) / gs), (int)floorf((box[2] - s->low) / gs), (int)floorf((box[3] - s->low) / gs)};
    for (int i = 0; i < 4; i++) v[i] = v[i] < 0 ? 0 : v[i] > AI_N - 1 ? AI_N - 1 : v[i];
    *x0 = v[0], *z0 = v[1], *x1 = v[2], *z1 = v[3];
}
static void box_add(float box[4], float x, float z, float r) {
    box[0] = fminf(box[0], x - r), box[1] = fminf(box[1], z - r), box[2] = fmaxf(box[2], x + r), box[3] = fmaxf(box[3], z + r);
}
static void feature_box(const AiFeature *f, float box[4]) {
    if (f->type == AI_PATH)
        for (int p = 0; p < f->point_n; p++) box_add(box, f->pt[p][0], f->pt[p][1], f->pt[p][3]);
    else if (f->type == AI_RAMP)
        for (int p = 0; p < 2; p++) box_add(box, f->pt[p][0], f->pt[p][1], f->width);
    else if (f->type == AI_LANDMARK || f->type == AI_GATE) {
        const AiKitModel *m = kit_ok ? ai_kit_find(&kit, f->model) : NULL;
        box_add(box, f->pt[0][0], f->pt[0][1], m ? fmaxf(m->size[0], m->size[2]) * f->scale : 10);
    } else if (f->shape == AI_POLY)
        for (int p = 0; p < f->point_n; p++) box_add(box, f->pt[p][0], f->pt[p][1], 0);
    else box_add(box, f->pt[0][0], f->pt[0][1], f->r1);
}
static int inside(const float box[4], float x, float z) { return x >= box[0] && z >= box[1] && x <= box[2] && z <= box[3]; }
static int64_t ms_since(int64_t t0) { return (hos_now_ns() - t0) / 1000000; }

static void report(AiBuf *b, const AiPlace *list, int n) {
    AiCheck chk;
    lay_view();
    ai_check(&lay, &grid, &kit, list, n, &chk, b);
}

static int cmd_status(AiBuf *b) {
    Square s;
    const int sq = survivors_editor_ai_box(&s.period, &s.low, &s.h_lo, &s.h_hi);
    ai_buf_printf(b, "{\"open\":%s,\"zone\":", survivors_editor_ai_open() ? "true" : "false");
    ai_buf_str(b, zone_name());
    ai_buf_printf(b, ",\"level\":");
    ai_buf_str(b, survivors_editor_level_dir());
    if (sq) ai_buf_printf(b, ",\"box\":[%g,%g,%g,%g],\"height\":[%g,%g]", s.low, s.low, s.low + s.period, s.low + s.period, s.h_lo, s.h_hi);
    else ai_buf_printf(b, ",\"box\":null,\"height\":null");
    ai_buf_printf(b, ",\"models\":%d,\"cap\":%d,\"layout\":%s,\"request\":%s}", survivors_editor_ai_list(NULL, 0), AI_LIVE,
                  layout_ready() ? "true" : "false", survivors_request_ready() ? "true" : "false");
    return 1;
}
static int cmd_guide(AiBuf *b) {
    if (!kit_ready(b)) return 0;
    char p1[MAX_PATH], p2[MAX_PATH], rel[160];
    size_t n1 = 0, n2 = 0;
    snprintf(rel, sizeof rel, "ai\\survivors_ai_guide_%s.md", zone_name());
    char *general = survivors_home(p1, sizeof p1, "ai\\survivors_ai_guide.md") ? read_text(p1, &n1) : NULL;
    char *zone = survivors_home(p2, sizeof p2, rel) ? read_text(p2, &n2) : NULL;
    if (!general) {
        free(zone);
        return fail(b, "no_guide", "the guide %s is not there", p1);
    }
    ai_buf_printf(b, "{\"general\":");
    ai_buf_str(b, general);
    ai_buf_printf(b, ",\"zone\":");
    if (zone) ai_buf_str(b, zone);
    else ai_buf_printf(b, "null");
    free(general), free(zone);
    static const char *const names[AI_GROUPS] = {"wall", "block", "rock", "pebble", "prop", "tree", "mass"};
    ai_buf_printf(b, ",\"edge\":{\"cover\":%.2f,\"out\":[", kit.edge_cover);
    for (int i = 0; i < kit.edge_n; i++) ai_buf_printf(b, "%s%g", i ? "," : "", kit.edge_out[i]);
    ai_buf_printf(b, "],\"ground\":[");
    for (int i = 0; i < kit.edge_n; i++) ai_buf_printf(b, "%s%.1f", i ? "," : "", kit.edge_ground[i]);
    ai_buf_printf(b, "],\"top\":[");
    for (int i = 0; i < kit.edge_n; i++) ai_buf_printf(b, "%s%.1f", i ? "," : "", kit.edge_top[i]);
    ai_buf_printf(b, "]},\"groups\":[");
    for (int g = 0; g < AI_GROUPS; g++) {
        ai_buf_printf(b, "%s{\"group\":\"%s\",\"models\":[", g ? "," : "", names[g]);
        for (int i = 0, k = 0; i < kit.model_n; i++) {
            const AiKitModel *m = &kit.models[i];
            if (m->group != g) continue;
            ai_buf_printf(b, "%s{\"name\":", k++ ? "," : "");
            ai_buf_str(b, m->name);
            ai_buf_printf(b, ",\"size\":[%.2f,%.2f,%.2f],\"scatter\":%d,\"open\":[%.2f,%.0f]}", m->size[0], m->size[1], m->size[2], m->scatter ? 1 : 0, m->open_side, m->open_at);
        }
        ai_buf_printf(b, "]}");
    }
    ai_buf_printf(b, "]}");
    return 1;
}

static int cmd_layout(Ctx *c, const AiJDoc *d, AiBuf *b) {
    const int64_t t0 = hos_now_ns();
    Square s;
    char err[300];
    if (!square(&s, b) || !kit_ready(b)) return 0;
    const int whole = ai_j_get(d, 0, "layout"), change = ai_j_get(d, 0, "change"), remove = ai_j_get(d, 0, "remove");
    const int had = layout_ready() && grid.h && grid_shaped;
    float box[4] = {1e9f, 1e9f, -1e9f, -1e9f}, area[4];
    int use_area = 0;
    if (whole >= 0) {
        if (d->n[whole].type != AI_J_OBJ) return fail(b, "bad_request", "layout: an object");
        AiBuf t = {0};
        j_write(&t, d, whole);
        const int ok = !t.failed && ai_layout_parse(t.p, t.n, &lay_tmp, err, sizeof err);
        ai_buf_free(&t);
        if (!ok) return fail(b, "bad_layout", "%s", err);
        lay = lay_tmp;
        box[0] = box[1] = -1e9f, box[2] = box[3] = 1e9f;
        if (j_nums(d, ai_j_get(d, 0, "area"), area, 4)) {
            if (!(area[2] - area[0] >= 2 * AREA_BLEND && area[3] - area[1] >= 2 * AREA_BLEND)) return fail(b, "bad_request", "area: [x0, z0, x1, z1], each side %g m or more", 2 * AREA_BLEND);
            memcpy(box, area, sizeof area), use_area = 1;
        }
        memcpy(lay_area, area, sizeof area), lay_area_on = use_area;
    } else if (change >= 0 || remove >= 0) {
        if (!layout_ready()) return fail(b, "no_layout", "no layout is kept for this level: send the whole layout first");
        AiLayout *next = &lay_tmp;
        *next = lay;
        for (int i = 0; i < ai_j_len(d, remove); i++) {
            const char *name = ai_j_str(d, ai_j_at(d, remove, i), "");
            for (int k = 0; k < next->n; k++)
                if (name[0] && !strcmp(next->f[k].name, name)) {
                    feature_box(&next->f[k], box);
                    memmove(&next->f[k], &next->f[k + 1], sizeof next->f[0] * (size_t)(next->n - k - 1)), next->n--, k--;
                }
        }
        for (int i = 0; i < ai_j_len(d, change); i++) {
            static AiLayout one;
            AiBuf t = {0};
            ai_buf_printf(&t, "{\"seed\":%u,\"start\":[%.9g,%.9g],\"features\":[", (unsigned)next->seed, next->start[0], next->start[1]);
            j_write(&t, d, ai_j_at(d, change, i));
            ai_buf_printf(&t, "]}");
            const int ok = !t.failed && ai_layout_parse(t.p, t.n, &one, err, sizeof err);
            ai_buf_free(&t);
            if (!ok) return fail(b, "bad_layout", "change %d: %s", i, err);
            const AiFeature *f = &one.f[0];
            int k = 0;
            while (k < next->n && !(f->name[0] && !strcmp(next->f[k].name, f->name))) k++;
            if (k == next->n && next->n == AI_FEATURES) return fail(b, "bad_layout", "%d features at most", AI_FEATURES);
            if (k < next->n) feature_box(&next->f[k], box);
            else next->n++;
            next->f[k] = *f;
            feature_box(f, box);
        }
        float v[2];
        if (j_nums(d, ai_j_get(d, 0, "start"), v, 2)) next->start[0] = v[0], next->start[1] = v[1];
        lay = *next;
        if (box[2] < box[0]) box[0] = box[1] = -1e9f, box[2] = box[3] = 1e9f;
        else box[0] -= 20, box[1] -= 20, box[2] += 20, box[3] += 20;
        if (lay_area_on) {
            box[0] = fmaxf(box[0], lay_area[0]), box[1] = fmaxf(box[1], lay_area[1]), box[2] = fminf(box[2], lay_area[2]), box[3] = fminf(box[3], lay_area[3]);
            if (box[2] - box[0] < 2 * AREA_BLEND || box[3] - box[1] < 2 * AREA_BLEND) memcpy(box, lay_area, sizeof box);
            use_area = 1;
        }
    } else return fail(b, "bad_request", "layout: {\"layout\":{...}} or {\"change\":[...],\"remove\":[...]}");
    if (!had && !use_area) box[0] = box[1] = -1e9f, box[2] = box[3] = 1e9f;
    box[0] = fmaxf(box[0], s.low), box[1] = fmaxf(box[1], s.low), box[2] = fminf(box[2], s.low + s.period), box[3] = fminf(box[3], s.low + s.period);
    AiGrid ng;
    if (!ai_grid_new(&ng, s.period, s.low)) return lay_have = 0, fail(b, "no_memory", "the grid was not made");
    if (!ai_layout_shape(&lay, &kit, s.h_lo, s.h_hi, &ng, err, sizeof err)) {
        ai_grid_free(&ng);
        lay_have = 0;
        return fail(b, "bad_layout", "%s", err);
    }
    int x0, z0, x1, z1;
    grid_cells(&s, box, &x0, &z0, &x1, &z1);
    if (use_area) {
        if (!grid.h && !survivors_ai_grid_make(s.period, s.low)) return ai_grid_free(&ng), fail(b, "no_memory", "the grid was not made");
        if (!survivors_editor_ai_sample(&grid, 0, 0, AI_N - 1, AI_N - 1)) return ai_grid_free(&ng), fail(b, "no_ground", "no tile of the level is under the area");
        const float gs = s.period / AI_N;
        for (int k = 0; k < AI_N; k++)
            for (int i = 0; i < AI_N; i++) {
                const size_t cc = (size_t)k * AI_N + i;
                const float x = s.low + (i + 0.5f) * gs, z = s.low + (k + 0.5f) * gs;
                const float e = fminf(fminf(x - box[0], box[2] - x), fminf(z - box[1], box[3] - z));
                if (e <= 0) {
                    ng.h[cc] = grid.h[cc], ng.id[2 * cc] = grid.id[2 * cc], ng.id[2 * cc + 1] = grid.id[2 * cc + 1], ng.weight[cc] = grid.weight[cc];
                    ng.part[cc] = whole < 0 && inside(lay_area, x, z) ? grid.part[cc] : AI_ROCKY;
                } else if (e < AREA_BLEND) {
                    const float w = 0.5f - 0.5f * cosf((float)AI_PI * e / AREA_BLEND);
                    ng.h[cc] = grid.h[cc] + (ng.h[cc] - grid.h[cc]) * w;
                }
            }
    }
    int hand = 0;
    if (shape_h) {
        for (int k = z0; k <= z1 && !hand; k += 2)
            for (int i = x0; i <= x1 && !hand; i += 2) {
                const float x = s.low + (i + 0.5f) * s.period / AI_N, z = s.low + (k + 0.5f) * s.period / AI_N;
                float y;
                hand = survivors_editor_ai_height(x, z, &y) && fabsf(y - shape_h[k * AI_N + i]) > 0.15f;
            }
    } else hand = survivors_editor_ai_edited(box);
    const int all_box = x0 == 0 && z0 == 0 && x1 == AI_N - 1 && z1 == AI_N - 1, old_whole = grid.h && grid_whole;
    if (!shape_h) shape_h = (float *)malloc(sizeof(float) * AI_N * AI_N);
    if (shape_h) memcpy(shape_h, ng.h, sizeof(float) * AI_N * AI_N);
    if (!all_box && old_whole && !use_area)
        for (int k = 0; k < AI_N; k++)
            for (int i = 0; i < AI_N; i++) {
                if (k >= z0 && k <= z1 && i >= x0 && i <= x1) continue;
                const size_t cc = (size_t)k * AI_N + i;
                ng.h[cc] = grid.h[cc], ng.id[2 * cc] = grid.id[2 * cc], ng.id[2 * cc + 1] = grid.id[2 * cc + 1], ng.weight[cc] = grid.weight[cc];
            }
    if (grid.h) ai_grid_free(&grid);
    grid = ng, lay_have = 1, grid_shaped = 1, grid_whole = all_box || old_whole || use_area;
    survivors_editor_ai_begin();
    lay_view();
    const int wn = ai_walls(&lay, &grid, &kit, others, AI_LIVE);
    const int tiles = survivors_editor_ai_ground_ex(&grid, x0, z0, x1, z1, 1, 1);
    int n = 0;
    for (int i = 0; i < wn; i++)
        if (inside(box, others[i].pos[0], others[i].pos[2])) places[n++] = others[i];
    const int added = survivors_editor_ai_models(c, places, n, AI_OWNER_SHAPE, box);
    const int steps = survivors_editor_ai_end();
    if (!grid_whole) survivors_editor_ai_follow_all();
    layout_save();
    const int all = survivors_editor_ai_list(places, AI_PLACES);
    ai_buf_printf(b, "{\"walls\":%d,\"tiles\":%d,\"undo\":\"%s\",\"report\":", added, tiles, steps < 0 ? "partial" : "whole");
    report(b, places, all);
    ai_buf_printf(b, ",\"replaced_hand_sculpt\":%s,\"ms\":%lld}", hand ? "true" : "false", (long long)ms_since(t0));
    return 1;
}

static int cmd_dress(Ctx *c, const AiJDoc *d, AiBuf *b) {
    const int64_t t0 = hos_now_ns();
    Square s;
    if (!square(&s, b) || !kit_ready(b)) return 0;
    if (!layout_ready() || !grid.h || !grid_shaped) return fail(b, "no_layout", "no shaped layout in memory: send layout first");
    float box[4] = {s.low, s.low, s.low + s.period, s.low + s.period};
    if (ai_j_get(d, 0, "box") >= 0 && !j_nums(d, ai_j_get(d, 0, "box"), box, 4)) return fail(b, "bad_request", "box: [x0, z0, x1, z1]");
    const int clear = j_true(d, ai_j_get(d, 0, "clear"));
    const double dens = ai_j_get(d, 0, "density") >= 0 ? ai_j_num(d, ai_j_get(d, 0, "density"), 1) : 1;
    if (!(dens >= 0.25 && dens <= 12)) return fail(b, "bad_request", "density: a number from 0.25 to 12");
    lay.density = (float)dens;
    int n = 0, cn = 0, wn = 0;
    if (!clear) {
        const int all = survivors_editor_ai_list(others, AI_PLACES);
        for (int i = 0; i < all; i++)
            if (others[i].owner == AI_OWNER_SHAPE) others[wn++] = others[i];
        n = ai_dress(&lay, &grid, &kit, others, wn, box, places, AI_LIVE, clumps, AI_CLUMPS, &cn);
    }
    survivors_editor_ai_begin();
    const int added = survivors_editor_ai_models(c, places, n, AI_OWNER_DRESS, box);
    survivors_editor_ai_end();
    const int painted = survivors_editor_ai_clumps(clumps, cn, 1, box);
    const int all = survivors_editor_ai_list(places, AI_PLACES);
    ai_buf_printf(b, "{\"models\":%d,\"clumps\":%d,\"clumps_painted\":%d,\"report\":", added, cn, painted);
    report(b, places, all);
    ai_buf_printf(b, ",\"ms\":%lld}", (long long)ms_since(t0));
    return 1;
}

static struct { float at[2], zoom; char path[MAX_PATH + 32]; int ok; } views[AI_VIEWS];
static int view_n, view_at, look_count;
static int look_start(AiBuf *b) {
    while (view_at < view_n) {
        float ground;
        const float *at = views[view_at].at, zoom = views[view_at].zoom;
        if (!survivors_editor_ai_height(at[0], at[1], &ground)) {
            views[view_at++].ok = 0;
            continue;
        }
        double fx = topdown_face[0], fz = topdown_face[1];
        const double fn = hypot(fx, fz);
        if (fn > 1e-4) fx /= fn, fz /= fn;
        else fx = 0, fz = -1;
        const double up = survivors_camera_height() * zoom, back = survivors_camera_back() * zoom;
        const float target[3] = {at[0], ground, at[1]};
        const float eye[3] = {(float)(at[0] - fx * back), (float)(ground + up), (float)(at[1] - fz * back)};
        if (survivors_editor_ai_look(eye, target, views[view_at].path)) return 1;
        return fail(b, "look_failed", "the editor's camera is not ready, or a picture is being taken");
    }
    return 1;
}
static int look_answer(AiBuf *b) {
    int any = 0;
    ai_buf_printf(b, "{\"pictures\":[");
    for (int i = 0; i < view_n; i++) {
        ai_buf_printf(b, "%s{\"path\":", i ? "," : "");
        ai_buf_str(b, views[i].path);
        ai_buf_printf(b, ",\"at\":[%g,%g],\"zoom\":%g,\"ok\":%s}", views[i].at[0], views[i].at[1], views[i].zoom, views[i].ok ? "true" : "false");
        any |= views[i].ok;
    }
    ai_buf_printf(b, "]}");
    return any ? 1 : fail(b, "look_failed", "no picture was taken (no ground under the views, or the renderer took no shot)");
}
static void view_add(float x, float z, float zoom) {
    if (view_n == AI_VIEWS) return;
    char dir[MAX_PATH];
    ai_dir(dir, sizeof dir);
    views[view_n].at[0] = x, views[view_n].at[1] = z, views[view_n].zoom = zoom > 0.05f ? zoom : 1, views[view_n].ok = 0;
    snprintf(views[view_n].path, sizeof views[0].path, "%s\\look_%d.png", dir, ++look_count);
    view_n++;
}
// the model the Select tool takes at a window point (at: [x, y], 0..1 from its top left); eye and target: a test's camera
static int cmd_pick(const AiJDoc *d, AiBuf *b) {
    float at[2], eye[3], target[3];
    if (j_nums(d, ai_j_get(d, 0, "eye"), eye, 3) && j_nums(d, ai_j_get(d, 0, "target"), target, 3))
        return survivors_editor_ai_camera(eye, target) ? (ai_buf_printf(b, "{\"camera\":true}"), 1)
                                                      : fail(b, "busy", "no camera yet, a look's pictures on, or eye at target");
    if (!j_nums(d, ai_j_get(d, 0, "at"), at, 2) || at[0] < 0 || at[0] > 1 || at[1] < 0 || at[1] > 1)
        return fail(b, "bad_request", "pick: at: [x, y], 0..1 of the window from its top left");
    AiPlace p;
    const int i = survivors_editor_ai_pick(at[0], at[1], &p);
    if (i == -2) return fail(b, "no_view", "the editor has no camera view yet");
    if (i < 0) return ai_buf_printf(b, "{\"index\":-1}"), 1;
    ai_buf_printf(b, "{\"index\":%d,\"name\":", i);
    ai_buf_str(b, p.name);
    ai_buf_printf(b, ",\"pos\":[%.2f,%.2f,%.2f],\"scale\":%.3f}", p.pos[0], p.pos[1], p.pos[2], p.scale);
    return 1;
}
static int cmd_look(const AiJDoc *d, AiBuf *b) {
    view_n = 0, view_at = 0;
    if (j_true(d, ai_j_get(d, 0, "standard"))) {
        if (!layout_ready()) return fail(b, "no_layout", "standard views need the kept layout");
        view_add(lay.start[0], lay.start[1], 4);
        const AiFeature *p = NULL;
        for (int i = 0; i < lay.n && !p; i++)
            if (lay.f[i].type == AI_PATH) p = &lay.f[i];
        if (p) {
            double len = 0;
            for (int k = 1; k < p->point_n; k++) len += hypot(p->pt[k][0] - p->pt[k - 1][0], p->pt[k][1] - p->pt[k - 1][1]);
            for (int v = 0; v < 5; v++) {
                double want = len * v / 4, run = 0;
                int k = 1;
                while (k < p->point_n - 1 && run + hypot(p->pt[k][0] - p->pt[k - 1][0], p->pt[k][1] - p->pt[k - 1][1]) < want)
                    run += hypot(p->pt[k][0] - p->pt[k - 1][0], p->pt[k][1] - p->pt[k - 1][1]), k++;
                const double seg = hypot(p->pt[k][0] - p->pt[k - 1][0], p->pt[k][1] - p->pt[k - 1][1]), t = seg > 0 ? fmin(1, (want - run) / seg) : 0;
                view_add((float)(p->pt[k - 1][0] + (p->pt[k][0] - p->pt[k - 1][0]) * t), (float)(p->pt[k - 1][1] + (p->pt[k][1] - p->pt[k - 1][1]) * t), 1);
            }
        }
    }
    const int vs = ai_j_get(d, 0, "views");
    for (int i = 0; i < ai_j_len(d, vs); i++) {
        const int v = ai_j_at(d, vs, i);
        float at[2];
        if (!j_nums(d, ai_j_get(d, v, "at"), at, 2)) return fail(b, "bad_request", "views[%d].at: [x, z]", i);
        view_add(at[0], at[1], (float)ai_j_num(d, ai_j_get(d, v, "zoom"), 1));
    }
    if (!view_n) return fail(b, "bad_request", "look: views, or standard: true");
    if (!look_start(b)) return 0;
    return view_at < view_n ? -1 : look_answer(b);
}
static int look_step(AiBuf *b) {
    const int r = survivors_editor_ai_look_done();
    if (!r) return -1;
    views[view_at++].ok = r > 0;
    if (view_at < view_n && !look_start(b)) return 0;
    return view_at < view_n ? -1 : look_answer(b);
}

static void place_json(AiBuf *b, int index, const AiPlace *p) {
    ai_buf_printf(b, "{\"index\":%d,\"name\":", index);
    ai_buf_str(b, p->name);
    ai_buf_printf(b, ",\"at\":[%.2f,%.2f],\"y\":%.2f,\"yaw\":%.1f,\"scale\":%.3f,\"owner\":\"%s\",\"painted\":%s}", p->pos[0], p->pos[2], p->pos[1],
                  p->rot[1] * 180 / AI_PI, p->scale, p->owner == AI_OWNER_SHAPE ? "shape" : p->owner == AI_OWNER_DRESS ? "dress" : "hand",
                  p->painted ? "true" : "false");
}
static int cmd_read(const AiJDoc *d, AiBuf *b) {
    float v[5];
    const int line = ai_j_get(d, 0, "line"), grid_n = ai_j_get(d, 0, "grid"), models = ai_j_get(d, 0, "models");
    if (line >= 0 || grid_n >= 0) {
        if (!j_nums(d, line >= 0 ? line : grid_n, v, 5)) return fail(b, "bad_request", "[x0, z0, x1, z1, n]");
        const int n = (int)v[4], cap = line >= 0 ? 1000 : 64;
        if (n < 2 || n > cap) return fail(b, "bad_request", "n: 2 .. %d", cap);
        ai_buf_printf(b, "{\"heights\":[");
        for (int r = 0; r < (line >= 0 ? 1 : n); r++) {
            if (line < 0) ai_buf_printf(b, "%s[", r ? "," : "");
            for (int i = 0; i < n; i++) {
                const float t = (float)i / (n - 1), tz = line >= 0 ? t : (float)r / (n - 1);
                const float x = v[0] + (v[2] - v[0]) * t, z = v[1] + (v[3] - v[1]) * tz;
                float y;
                if (survivors_editor_ai_height(x, z, &y)) ai_buf_printf(b, "%s%.2f", i ? "," : "", y);
                else ai_buf_printf(b, "%snull", i ? "," : "");
            }
            if (line < 0) ai_buf_printf(b, "]");
        }
        ai_buf_printf(b, "]}");
        return 1;
    }
    if (models >= 0) {
        if (!j_nums(d, models, v, 4)) return fail(b, "bad_request", "models: [x0, z0, x1, z1]");
        const int n = survivors_editor_ai_list(places, AI_PLACES);
        ai_buf_printf(b, "{\"models\":[");
        for (int i = 0, k = 0; i < n; i++)
            if (!places[i].fixed && inside(v, places[i].pos[0], places[i].pos[2])) {
                if (k++) ai_buf_printf(b, ",");
                place_json(b, i, &places[i]);
            }
        ai_buf_printf(b, "]}");
        return 1;
    }
    if (j_true(d, ai_j_get(d, 0, "layout"))) {
        if (!layout_ready()) return ai_buf_printf(b, "{\"layout\":null}"), 1;
        ai_buf_printf(b, "{\"layout\":");
        ai_layout_json(&lay, b);
        ai_buf_printf(b, "}");
        return 1;
    }
    if (j_true(d, ai_j_get(d, 0, "report"))) {
        if (!kit_ready(b)) return 0;
        if (!layout_ready() || !grid.h || !grid_shaped) return fail(b, "no_layout", "no shaped layout in memory: send layout first");
        const int n = survivors_editor_ai_list(places, AI_PLACES);
        ai_buf_printf(b, "{\"report\":");
        report(b, places, n);
        ai_buf_printf(b, "}");
        return 1;
    }
    return fail(b, "bad_request", "read: line, grid, models, layout or report");
}

static int cmd_request(AiBuf *b) {
    float box[4];
    const int got = survivors_request_json(b, box);
    if (!got) return ai_buf_printf(b, "{\"request\":null,\"note\":\"The player has sent nothing: they box an area in the editor's Design view and press Send to AI.\"}"), 1;
    const int n = got == 1 ? survivors_editor_ai_list(places, AI_PLACES) : 0;
    int k = 0, more = 0;
    ai_buf_printf(b, ",\"models\":[");
    for (int i = 0; i < n; i++)
        if (!places[i].fixed && inside(box, places[i].pos[0], places[i].pos[2])) {
            if (k >= 300) {
                more++;
                continue;
            }
            if (k++) ai_buf_printf(b, ",");
            place_json(b, i, &places[i]);
        }
    ai_buf_printf(b, "],\"models_left_out\":%d}", more);
    return 1;
}
static int has_text(const char *name, const char *want) {
    for (const char *p = name; *p; p++) {
        int k = 0;
        while (want[k] && tolower((unsigned char)p[k]) == tolower((unsigned char)want[k])) k++;
        if (!want[k]) return 1;
    }
    return !want[0];
}
static int cmd_models(Ctx *c, const AiJDoc *d, AiBuf *b) {
    const int find = ai_j_get(d, 0, "find"), place = ai_j_get(d, 0, "place"), move = ai_j_get(d, 0, "move"), remove = ai_j_get(d, 0, "remove");
    if (find >= 0) {
        const char *text = ai_j_str(d, find, "");
        const int limit = (int)ai_j_num(d, ai_j_get(d, 0, "limit"), 20);
        static const char *const names[AI_GROUPS] = {"wall", "block", "rock", "pebble", "prop", "tree", "mass"};
        ai_buf_printf(b, "{\"kit\":[");
        if (kit_ready(b))
            for (int i = 0, k = 0; i < kit.model_n && k < limit; i++) {
                const AiKitModel *m = &kit.models[i];
                if (!has_text(m->name, text)) continue;
                ai_buf_printf(b, "%s{\"name\":", k++ ? "," : "");
                ai_buf_str(b, m->name);
                ai_buf_printf(b, ",\"group\":\"%s\",\"size\":[%.2f,%.2f,%.2f]}", names[m->group], m->size[0], m->size[1], m->size[2]);
            }
        else return 0;
        ai_buf_printf(b, "],\"catalog\":[");
        survivors_editor_ai_catalog(text, limit, b);
        ai_buf_printf(b, "]}");
        return 1;
    }
    if (place < 0 && move < 0 && remove < 0) return fail(b, "bad_request", "models: find, place, move or remove");
    const int n = survivors_editor_ai_list(places, AI_PLACES);
    int placed = 0, moved = 0, removed = 0;
    survivors_editor_ai_begin();
    for (int i = 0; i < ai_j_len(d, place); i++) {
        const int o = ai_j_at(d, place, i);
        AiPlace p;
        float at[2];
        memset(&p, 0, sizeof p);
        const char *name = ai_j_str(d, ai_j_get(d, o, "name"), "");
        if (!name[0] || strlen(name) >= AI_NAME || !j_nums(d, ai_j_get(d, o, "at"), at, 2)) continue;
        snprintf(p.name, sizeof p.name, "%s", name);
        p.pos[0] = at[0], p.pos[2] = at[1];
        if (ai_j_get(d, o, "y") >= 0) p.pos[1] = (float)ai_j_num(d, ai_j_get(d, o, "y"), 0);
        else if (!survivors_editor_ai_height(at[0], at[1], &p.pos[1])) continue;
        p.rot[1] = (float)(ai_j_num(d, ai_j_get(d, o, "yaw"), 0) * AI_PI / 180), p.scale = (float)ai_j_num(d, ai_j_get(d, o, "scale"), 1);
        placed += survivors_editor_ai_one(c, 0, 0, &p);
    }
    for (int i = 0; i < ai_j_len(d, move); i++) {
        const int o = ai_j_at(d, move, i), index = (int)ai_j_num(d, ai_j_get(d, o, "index"), -1);
        if (index < 0 || index >= n) continue;
        AiPlace p = places[index];
        float at[2];
        if (j_nums(d, ai_j_get(d, o, "at"), at, 2)) {
            p.pos[0] = at[0], p.pos[2] = at[1];
            if (ai_j_get(d, o, "y") < 0) survivors_editor_ai_height(at[0], at[1], &p.pos[1]);
        }
        if (ai_j_get(d, o, "y") >= 0) p.pos[1] = (float)ai_j_num(d, ai_j_get(d, o, "y"), p.pos[1]);
        if (ai_j_get(d, o, "yaw") >= 0) p.rot[1] = (float)(ai_j_num(d, ai_j_get(d, o, "yaw"), 0) * AI_PI / 180);
        p.scale = (float)ai_j_num(d, ai_j_get(d, o, "scale"), p.scale);
        moved += survivors_editor_ai_one(c, 1, index, &p);
    }
    static uint8_t gone[AI_PLACES];
    memset(gone, 0, sizeof gone);
    for (int i = 0; i < ai_j_len(d, remove); i++) {
        const int index = (int)ai_j_num(d, ai_j_at(d, remove, i), -1);
        if (index >= 0 && index < n) gone[index] = 1;
    }
    for (int i = n - 1; i >= 0; i--)
        if (gone[i]) removed += survivors_editor_ai_one(c, 2, i, NULL);
    survivors_editor_ai_end();
    ai_buf_printf(b, "{\"placed\":%d,\"moved\":%d,\"removed\":%d,\"models\":%d}", placed, moved, removed, survivors_editor_ai_list(NULL, 0));
    return 1;
}

static double seg_dist(double px, double pz, const float *a, const float *q) {
    const double vx = q[0] - a[0], vz = q[1] - a[1], l2 = vx * vx + vz * vz;
    double t = l2 > 1e-9 ? ((px - a[0]) * vx + (pz - a[1]) * vz) / l2 : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return hypot(px - a[0] - t * vx, pz - a[1] - t * vz);
}
static int cmd_ground(const AiJDoc *d, AiBuf *b) {
    Square s;
    if (!square(&s, b)) return 0;
    static float line[AI_POINTS][2];
    int ln = 0;
    const int at = ai_j_get(d, 0, "at"), along = ai_j_get(d, 0, "along");
    if (j_nums(d, at, line[0], 2)) line[1][0] = line[0][0], line[1][1] = line[0][1], ln = 2;
    else
        for (int i = 0; i < ai_j_len(d, along) && ln < AI_POINTS; i++)
            if (j_nums(d, ai_j_at(d, along, i), line[ln], 2)) ln++;
    if (ln == 1) line[1][0] = line[0][0], line[1][1] = line[0][1], ln = 2;
    const float r = (float)ai_j_num(d, ai_j_get(d, 0, "radius"), 0);
    const int raise = ai_j_get(d, 0, "raise"), flatten = ai_j_get(d, 0, "flatten"), smooth = ai_j_get(d, 0, "smooth"), paint = ai_j_get(d, 0, "paint");
    if (!ln || !(r > 0) || r > 120) return fail(b, "bad_request", "ground: at [x, z] or along [[x, z], ..], and radius (0 .. 120 m)");
    const int foliage = ai_j_get(d, 0, "foliage");
    if (foliage >= 0) {
        const float dens = (float)ai_j_num(d, ai_j_get(d, 0, "density"), 1);
        if (!(dens >= 0 && dens <= 1)) return fail(b, "bad_request", "density: 0 (clear) .. 1 (full)");
        survivors_editor_ai_begin();
        const int n = survivors_editor_ai_fol_paint((const float (*)[2])line, ln, r, ai_j_str(d, foliage, ""), dens);
        survivors_editor_ai_end();
        if (n == -2) return fail(b, "bad_request", "foliage: Grass, Moss, Stone or Undergrowth");
        if (n < 0) return fail(b, "no_ground", "the level has no foliage layer here");
        ai_buf_printf(b, "{\"foliage_cells\":%d}", n);
        return 1;
    }
    if (raise < 0 && flatten < 0 && !j_true(d, smooth) && paint < 0) return fail(b, "bad_request", "ground: raise, flatten, smooth, paint or foliage");
    if (!grid.h) {
        if (!survivors_ai_grid_make(s.period, s.low)) return fail(b, "no_memory", "the grid was not made");
        survivors_editor_ai_follow_all();
    }
    float box[4] = {1e9f, 1e9f, -1e9f, -1e9f};
    for (int i = 0; i < ln; i++) box_add(box, line[i][0], line[i][1], r + 1);
    int x0, z0, x1, z1;
    grid_cells(&s, box, &x0, &z0, &x1, &z1);
    if (!survivors_editor_ai_sample(&grid, x0 - 1, z0 - 1, x1 + 1, z1 + 1)) return fail(b, "no_ground", "no tile of the level is under that place");
    const float gs = s.period / AI_N;
    const int w = x1 - x0 + 3;
    float *before = (float *)malloc(sizeof(float) * (size_t)w * (z1 - z0 + 3));
    if (!before) return fail(b, "no_memory", "no room for the smoothing");
    for (int k = z0 - 1; k <= z1 + 1; k++)
        for (int i = x0 - 1; i <= x1 + 1; i++) {
            const int kk = k < 0 ? 0 : k > AI_N - 1 ? AI_N - 1 : k, ii = i < 0 ? 0 : i > AI_N - 1 ? AI_N - 1 : i;
            before[(k - z0 + 1) * w + (i - x0 + 1)] = grid.h[kk * AI_N + ii];
        }
    const float raise_m = (float)ai_j_num(d, raise, 0), flat_h = (float)ai_j_num(d, flatten, 0);
    const double hard = fmin(fmax(ai_j_num(d, ai_j_get(d, 0, "hardness"), 0), 0), 1);   // fraction of the radius at full strength
    const int paint_id = (int)ai_j_num(d, paint, 0);
    if (paint >= 0 && (paint_id < 0 || paint_id > 254 || paint_id == 127 || paint_id == 170 || paint_id == 174))
        return free(before), fail(b, "bad_request", "paint: a ground id 0 .. 254 (not 127, 170 or 174)");
    int changed = 0;
    for (int k = z0; k <= z1; k++)
        for (int i = x0; i <= x1; i++) {
            const double x = s.low + (i + 0.5) * gs, z = s.low + (k + 0.5) * gs;
            double dist = 1e9;
            for (int p = 1; p < ln; p++) dist = fmin(dist, seg_dist(x, z, line[p - 1], line[p]));
            if (dist >= r) continue;
            const double q = dist / r;
            const float f = q <= hard ? 1.0f : (float)(0.5 * (1 + cos(AI_PI * (q - hard) / (1 - hard))));
            const size_t cc = (size_t)k * AI_N + i;
            float *h = &grid.h[cc];
            if (raise >= 0) *h += raise_m * f;
            else if (flatten >= 0) *h += (flat_h - *h) * f;
            else if (paint < 0) {
                float sum = 0;
                for (int dz = -1; dz <= 1; dz++)
                    for (int dx = -1; dx <= 1; dx++) sum += before[(k - z0 + 1 + dz) * w + (i - x0 + 1 + dx)];
                *h += (sum / 9 - *h) * f;
            } else {
                grid.id[2 * cc + 1] = grid.id[2 * cc], grid.id[2 * cc] = (uint8_t)paint_id, grid.weight[cc] = (uint8_t)(255 * (1 - f));
            }
            changed++;
        }
    free(before);
    survivors_editor_ai_begin();
    const int tiles = survivors_editor_ai_ground_ex(&grid, x0, z0, x1, z1, paint < 0, paint >= 0);
    survivors_editor_ai_end();
    ai_buf_printf(b, "{\"points\":%d,\"tiles\":%d,\"box\":[%g,%g,%g,%g]}", changed, tiles, s.low + x0 * gs, s.low + z0 * gs, s.low + (x1 + 1) * gs, s.low + (z1 + 1) * gs);
    return 1;
}

// A client with no schema sends an object, a list, a number or true/false as a string: this gives the value back
static char *args_plain(const char *a) {
    const size_t n = strlen(a);
    char *out = (char *)malloc(n + 1), *o = out;
    if (!out) return NULL;
    int depth = 0, value = 0;
    for (const char *p = a; *p;) {
        if (*p != '"') {
            if (*p == '{' || *p == '[') depth++;
            if (*p == '}' || *p == ']') depth--;
            if (*p == ':' && depth == 1) value = 1;
            if (*p == ',' && depth == 1) value = 0;
            *o++ = *p++;
            continue;
        }
        const char *e = p + 1;
        while (*e && *e != '"') e += (*e == '\\' && e[1]) ? 2 : 1;
        if (!*e) { memcpy(o, p, strlen(p)), o += strlen(p); break; }
        char *in = o;
        for (const char *q = p + 1; q < e; q++) {
            if (*q != '\\') { *in++ = *q; continue; }
            q++;
            if (*q == 'n' || *q == 't' || *q == 'r') *in++ = ' ';
            else if (*q == 'u') *in++ = '\\', *in++ = 'u';
            else *in++ = *q;
        }
        *in = 0;
        const char *t = o;
        while (*t == ' ') t++;
        char *end = NULL;
        const double num = strtod(t, &end);
        (void)num;
        const int plain = depth == 1 && value && (*t == '{' || *t == '[' || !strcmp(t, "true") || !strcmp(t, "false") || (end > t && !*end));
        if (plain) o = in;
        else memcpy(o, p, (size_t)(e + 1 - p)), o += e + 1 - p;
        p = e + 1;
    }
    *o = 0;
    return out;
}

static int run(Ctx *c, const char *op, const char *args_in, AiBuf *b) {
    AiJDoc d;
    char err[200];
    char *args = args_plain(args_in);
    if (!args) return fail(b, "bad_request", "args: no memory");
    const int parsed = ai_j_parse(&d, args, strlen(args), err, sizeof err);
    free(args);
    if (!parsed) return fail(b, "bad_request", "args: %s", err);
    int r;
    if (d.n[0].type != AI_J_OBJ) r = fail(b, "bad_request", "args: an object");
    else if (!strcmp(op, "status")) r = cmd_status(b);
    else if (!survivors_editor_ai_open()) r = fail(b, "editor_closed", "the level editor is not open");
    else if (!strcmp(op, "guide")) r = cmd_guide(b);
    else if (!strcmp(op, "layout")) r = cmd_layout(c, &d, b);
    else if (!strcmp(op, "dress")) r = cmd_dress(c, &d, b);
    else if (!strcmp(op, "look")) r = cmd_look(&d, b);
    else if (!strcmp(op, "pick")) r = cmd_pick(&d, b);
    else if (!strcmp(op, "read")) r = cmd_read(&d, b);
    else if (!strcmp(op, "models")) r = cmd_models(c, &d, b);
    else if (!strcmp(op, "ground")) r = cmd_ground(&d, b);
    else if (!strcmp(op, "request")) r = cmd_request(b);
    else if (!strcmp(op, "inbox")) survivors_sketch_inbox(b), r = 1;
    else if (!strcmp(op, "undo") || !strcmp(op, "redo")) {
        const int done = survivors_editor_ai_undo(c, !strcmp(op, "undo"));
        r = done ? (ai_buf_printf(b, "{\"%s\":true}", op), 1) : fail(b, "nothing", "nothing to %s", op);
    } else r = fail(b, "bad_request", "unknown op %s", op);
    ai_j_free(&d);
    return r;
}

static int running = -1;
static AiBuf run_buf;
static void finish(int slot, AiBuf *b, int ok) {
    if (ok) survivors_editor_ai_save();
    char *out = b->failed || !b->p ? dup_text("{\"error\":\"no_memory\",\"message\":\"the answer did not fit in memory\"}") : b->p;
    if (b->failed) ai_buf_free(b), ok = 0;
    memset(b, 0, sizeof *b);
    Q_LOCK();
    if (q[slot].cancelled) free(out), free(q[slot].args), memset(&q[slot], 0, sizeof q[slot]);
    else q[slot].out = out, q[slot].ok = ok, q[slot].state = R_DONE;
    Q_UNLOCK();
}
void survivors_ai_serve(Ctx *c, int64_t now) {
    (void)now;
    {
        const uint64_t singleton = recomp_load64(c, 0x84ca6bc0ULL);
        const uint64_t manager = singleton ? recomp_load64(c, singleton) : 0;
        const uint64_t cameras = manager && recomp_load32(c, manager + 32) ? recomp_load64(c, manager + 40) : 0;
        const uint64_t camera = cameras ? recomp_load64(c, cameras) : 0;
        const uint64_t proj = camera ? recomp_load64(c, camera + 0x80) : 0;
        const float fov = proj && recomp_load64(c, proj) == 0x84c18c70ULL ? oot_load_float(c, proj + 0xa0) : 0;   // Matches sv_room_half_fov in survivors_camera.c
        if (fov > 0.1f && fov < 3.0f && fabsf(tanf(fov / 2) - cam_tan) > 1e-3f) {
            cam_tan = tanf(fov / 2);
            hos_log("survivors: ai: the play camera's height view %.1f deg", fov * 57.29578f);
        }
    }
    if (running >= 0) {
        const int r = look_step(&run_buf);
        if (r >= 0) finish(running, &run_buf, r), running = -1;
        return;
    }
    int slot = -1;
    char op[16] = "";
    char *args = NULL;
    Q_LOCK();
    for (int i = 0; i < AI_Q; i++)
        if (q[i].state == R_WAIT && (slot < 0 || q[i].ticket < q[slot].ticket)) slot = i;
    if (slot >= 0) q[slot].state = R_RUN, args = q[slot].args, memcpy(op, q[slot].op, sizeof op);
    Q_UNLOCK();
    if (slot < 0) return;
    memset(&run_buf, 0, sizeof run_buf);
    const int r = run(c, op, args, &run_buf);
    if (r < 0) running = slot;
    else finish(slot, &run_buf, r);
}

// TRIFORCE_SURVIVORS_AI_EDIT=<level folder>: a scripted test opens that level in the editor with no menu click; TRIFORCE_SURVIVORS_AI_PLAY=<level folder> plays it. -1: nothing to start
int survivors_ai_autostart(void) {
    static int done;
    extern volatile int hos_oot_title_up;   // oot_autoload.c: the title's list was up
    const char *play = getenv("TRIFORCE_SURVIVORS_AI_PLAY");
    const char *want = play && play[0] ? play : getenv("TRIFORCE_SURVIVORS_AI_EDIT");
    if (done || !want || !want[0] || !hos_oot_title_up) return -1;
    done = 1;
    static MkwVkCustomLevels list;
    int hos_survivors_custom(int op, int arg, MkwVkCustomLevels *out);
    const int n = hos_survivors_custom(0, 0, &list);
    extern int survivors_ai_link_want;   // (survivors_editor_ai.inc)
    for (int i = 0; i < n; i++)
        if (!strcmp(list.item[i].folder, want)) {
            if (!(play && play[0])) survivors_ai_link_want = 1;   // the test drives the editor through the AI link
            return hos_survivors_custom(play && play[0] ? 2 : 3, i, &list);
        }
    hos_log("survivors ai: no level %s to open", want);
    return -1;
}
