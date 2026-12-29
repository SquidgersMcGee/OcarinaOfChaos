/* ((Survivors) The ground's height under a place, for things the host makes (enemies, pots, chests, props). On a flat
   floor they went at Link's height; the island floor (triforce-tools survivors_tiles\make_island.py, 2026-12-03) has
   the map's own cliffs, slopes and hollow, repeated every scroll_tile metres, so each place reads its height from the
   table make_island.py writes beside the game (the setting ground=, e.g. survivors_ground_LostWood_01.bin).
   File: 'SVGR', u32 n, f32 period, f32 low corner, then n x n f32 heights in metres, rows z; texel (i, j) is at
   x = low + (j + 0.5) * period / n, z likewise with i. The heights repeat every period in the map's own (local)
   coordinates, which the scroll keeps in step: it moves things by whole periods. */
#include "survivors.h"

static SRWLOCK ground_lock = SRWLOCK_INIT;
static float *ground_h;          // n x n, or NULL
static uint32_t ground_n;
static double ground_period, ground_low;
static char ground_file[128];    // the file loaded (or tried): loaded again when the setting names another
static char ground_dir[260];     // (and from which custom level's template: survivors_custom_files)
static float *rock_h;            // the floor with the rock walls' tops (make_dress_real.py): ground_n x ground_n, or NULL
static float *floor_h;           // gen_level.py's floor mask: 1 floor Link can walk, 0 land (plateaus, ledges); or NULL

// mods.c survivors_maps: the picked map's copy of a file the settings name, else the name
void survivors_map_file(const char *name, char *out, size_t cap) {
    const char *hos_mods_survivors_map(void);
    const char *map = hos_mods_survivors_map();
    const char *b = strrchr(name, '\\'), *f = strrchr(name, '/');
    const char *base = b > f ? b + 1 : f ? f + 1 : name;
    const char *survivors_custom_files(void);   // ((level editor) a custom level: its template's file or none, survivors_custom.c)
    const char *own = survivors_custom_files();
    if (own[0] && name[0]) {
        snprintf(out, cap, "%s\\%s", own, base);
        return;
    }
    if (map[0] && name[0] && (size_t)snprintf(out, cap, "%s/%s", map, base) < cap) {
        FILE *t = fopen(out, "rb");
        if (t) {
            fclose(t);
            return;
        }
    }
    const int whole = name[0] == '\\' || name[0] == '/' || (name[0] && name[1] == ':');
    if (whole || !name[0] || !survivors_home(out, cap, name)) snprintf(out, cap, "%s", name);
}

static float *side_load(const char *ground, const char *ext, const char *what) {
    char path[512];
    const size_t len = strlen(ground);
    if (len < 5 || strcmp(ground + len - 4, ".bin")) return NULL;
    snprintf(path, sizeof path, "%.*s%s", (int)(len - 4), ground, ext);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    float *h = NULL;
    char magic[4];
    uint32_t n = 0;
    float period = 0, low = 0;
    if (fread(magic, 1, 4, f) == 4 && !memcmp(magic, "SVGR", 4) && fread(&n, 4, 1, f) == 1 && fread(&period, 4, 1, f) == 1 &&
        fread(&low, 4, 1, f) == 1 && n == ground_n && period == (float)ground_period && low == (float)ground_low) {
        h = (float *)malloc((size_t)n * n * sizeof *h);
        if (h && fread(h, sizeof *h, (size_t)n * n, f) == (size_t)n * n) hos_log("survivors: ground: %s %s", what, path);
        else free(h), h = NULL, hos_log("survivors: ground: %s: short file", path);
    } else
        hos_log("survivors: ground: %s: not on the ground table's grid", path);
    fclose(f);
    return h;
}

static void ground_load(void) {
    free(ground_h), ground_h = NULL, ground_n = 0;
    free(rock_h), rock_h = NULL;
    free(floor_h), floor_h = NULL;
    const char *name = survivors_map_ground();
    const char *survivors_custom_files(void);
    snprintf(ground_file, sizeof ground_file, "%s", name);
    snprintf(ground_dir, sizeof ground_dir, "%s", survivors_custom_files());
    if (!name[0]) return;
    char path[512];
    survivors_map_file(name, path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f) {
        hos_log("survivors: ground: no table %s (things go at Link's height)", path);
        return;
    }
    char magic[4];
    uint32_t n = 0;
    float period = 0, low = 0;
    if (fread(magic, 1, 4, f) == 4 && !memcmp(magic, "SVGR", 4) && fread(&n, 4, 1, f) == 1 && fread(&period, 4, 1, f) == 1 &&
        fread(&low, 4, 1, f) == 1 && n >= 2 && n <= 4096 && period > 0) {
        float *h = (float *)malloc((size_t)n * n * sizeof *h);
        if (h && fread(h, sizeof *h, (size_t)n * n, f) == (size_t)n * n) {
            ground_h = h, ground_n = n, ground_period = period, ground_low = low;
            hos_log("survivors: ground: %s: %u x %u, every %.1f m from %.1f%s", path, n, n, period, low,
                    survivors_map_scroll_tile() > 0 && fabs(period - survivors_map_scroll_tile()) > 0.01 ? "; scroll_tile differs: heights will be wrong after a scroll" : "");
        } else {
            free(h);
            hos_log("survivors: ground: %s: short file", path);
        }
    } else
        hos_log("survivors: ground: %s: not a ground table", path);
    fclose(f);
    if (ground_h) rock_h = side_load(path, ".rocks.bin", "rock floor"), floor_h = side_load(path, ".floor.bin", "floor mask");
}

static double table_at(const float *t, float x, float z) {
    const double n = ground_n;
    const double fx = (x - ground_low) / ground_period * n - 0.5, fz = (z - ground_low) / ground_period * n - 0.5;
    const double x0 = floor(fx), z0 = floor(fz), tx = fx - x0, tz = fz - z0;
    const int64_t N = ground_n;
    const int64_t i0 = (((int64_t)z0 % N) + N) % N, j0 = (((int64_t)x0 % N) + N) % N;
    const int64_t i1 = (i0 + 1) % N, j1 = (j0 + 1) % N;
    return t[i0 * N + j0] * (1 - tx) * (1 - tz) + t[i0 * N + j1] * tx * (1 - tz) + t[i1 * N + j0] * (1 - tx) * tz + t[i1 * N + j1] * tx * tz;
}

static int ground_fresh(void) {
    if (!survivors_tiled_map || !survivors_map_ground()[0]) return 0;
    AcquireSRWLockShared(&ground_lock);
    const char *survivors_custom_files(void);
    int fresh = !strcmp(ground_file, survivors_map_ground()) && !strcmp(ground_dir, survivors_custom_files());
    ReleaseSRWLockShared(&ground_lock);
    if (!fresh) {
        AcquireSRWLockExclusive(&ground_lock);
        if (strcmp(ground_file, survivors_map_ground()) || strcmp(ground_dir, survivors_custom_files())) ground_load();
        ReleaseSRWLockExclusive(&ground_lock);
    }
    return 1;
}

int survivors_ground_at(float x, float z, float *y) {
    int survivors_editor_ground(float x, float z, float *y);   // ((Survivors) a custom level: its live heights (survivors_editor.c)
    if (survivors_editor_ground(x, z, y)) return 1;
    if (!ground_fresh()) return 0;
    AcquireSRWLockShared(&ground_lock);
    const int ok = ground_h != NULL;
    if (ok) *y = (float)table_at(ground_h, x, z);
    ReleaseSRWLockShared(&ground_lock);
    return ok;
}

int survivors_on_rock(float x, float z) {
    if (!ground_fresh()) return 0;
    AcquireSRWLockShared(&ground_lock);
    const int on = ground_h && rock_h && table_at(rock_h, x, z) > table_at(ground_h, x, z) + 1.0;
    ReleaseSRWLockShared(&ground_lock);
    return on;
}

// ((Survivors) see-through) the floor at a place (NAN: a rock wall or the floor mask keeps Link off it) and the top of what stands there
int survivors_ground_cut_place(float x, float z, float *floor, float *top) {
    if (!ground_fresh()) return 0;
    AcquireSRWLockShared(&ground_lock);
    const int ok = ground_h != NULL;
    if (ok) {
        const double g = table_at(ground_h, x, z), r = rock_h ? table_at(rock_h, x, z) : g;
        const int blocked = r > g + 1.0 || (floor_h && table_at(floor_h, x, z) < 0.5);
        *floor = blocked ? NAN : (float)g;
        *top = (float)(r > g ? r : g);
    }
    ReleaseSRWLockShared(&ground_lock);
    return ok;
}

int survivors_clear_of_rock(float pos[3]) {
    for (int r = 0; r <= 20; r++)
        for (int a = 0; a < (r ? 16 : 1); a++) {
            const float x = pos[0] + r * cosf(a * 0.3926991f), z = pos[2] + r * sinf(a * 0.3926991f);   // 0.3926991: 2 pi / 16
            if (survivors_on_rock(x, z) || survivors_on_rock(x + 1, z) || survivors_on_rock(x - 1, z) || survivors_on_rock(x, z + 1) ||
                survivors_on_rock(x, z - 1)) continue;
            pos[0] = x, pos[2] = z;
            return 1;
        }
    return 0;
}

static void heap_push(uint64_t **h, size_t *n, size_t *cap, uint64_t v) {
    if (*n == *cap) {
        *cap = *cap ? *cap * 2 : 1 << 16;
        *h = (uint64_t *)realloc(*h, *cap * sizeof **h);
    }
    size_t i = (*n)++;
    while (i && (*h)[(i - 1) / 2] > v) (*h)[i] = (*h)[(i - 1) / 2], i = (i - 1) / 2;
    (*h)[i] = v;
}

static uint64_t heap_pop(uint64_t *h, size_t *n) {
    const uint64_t top = h[0], last = h[--*n];
    size_t i = 0;
    for (;;) {
        size_t k = 2 * i + 1;
        if (k >= *n) break;
        if (k + 1 < *n && h[k + 1] < h[k]) k++;
        if (h[k] >= last) break;
        h[i] = h[k], i = k;
    }
    if (*n) h[i] = last;
    return top;
}

static int walk_step_ok(float x0, float z0, float x1, float z1, double len) {
    const int pieces = (int)ceil(len / (ground_period / ground_n));
    const double most = SV_WALK_SLOPE * len / pieces;
    double prev = table_at(ground_h, x0, z0);
    for (int p = 1; p <= pieces; p++) {
        const double t = (double)p / pieces, cur = table_at(ground_h, (float)(x0 + (x1 - x0) * t), (float)(z0 + (z1 - z0) * t));
        if (fabs(cur - prev) > most) return 0;
        prev = cur;
    }
    return 1;
}

float *survivors_walk_map(const float from[3], double radius, double cell, int *side_out) {
    if (!ground_fresh()) return NULL;
    const int r = (int)ceil(radius / cell), side = 2 * r + 1;
    const size_t cells = (size_t)side * side;
    float *out = (float *)malloc(cells * sizeof *out);
    uint8_t *blocked = (uint8_t *)calloc(cells, 1);
    uint32_t *cost = (uint32_t *)malloc(cells * sizeof *cost);
    if (!out || !blocked || !cost) {
        free(out), free(blocked), free(cost);
        return NULL;
    }
    AcquireSRWLockShared(&ground_lock);
    if (!ground_h) {
        ReleaseSRWLockShared(&ground_lock);
        free(out), free(blocked), free(cost);
        return NULL;
    }
    static const float probe[5][2] = {{0, 0}, {0.5f, 0}, {-0.5f, 0}, {0, 0.5f}, {0, -0.5f}};   // metres around the cell's middle
    for (int i = 0; i < side; i++)
        for (int j = 0; j < side; j++) {
            const size_t k = (size_t)i * side + j;
            const float x = from[0] + (float)((j - r) * cell), z = from[2] + (float)((i - r) * cell);
            for (int p = 0; p < 5 && (rock_h || floor_h) && !blocked[k]; p++) {
                const float px = x + probe[p][0] * (float)cell, pz = z + probe[p][1] * (float)cell;
                blocked[k] = (rock_h && table_at(rock_h, px, pz) > table_at(ground_h, px, pz) + 1.0) || (floor_h && table_at(floor_h, px, pz) < 0.5);
            }
        }
    for (size_t k = 0; k < cells; k++) cost[k] = UINT32_MAX;
    const size_t start = (size_t)r * side + r;
    const uint32_t limit = (uint32_t)(radius / cell * 10);   // cost: 10 a straight step, 14 a diagonal one
    uint64_t *heap = NULL;
    size_t hn = 0, hcap = 0;
    cost[start] = 0;
    heap_push(&heap, &hn, &hcap, start);
    static const int step[8][3] = {{1, 0, 10}, {-1, 0, 10}, {0, 1, 10}, {0, -1, 10}, {1, 1, 14}, {1, -1, 14}, {-1, 1, 14}, {-1, -1, 14}};
    while (hn) {
        const uint64_t top = heap_pop(heap, &hn);
        const size_t k = (size_t)(top & 0xffffffffu);
        const uint32_t c = (uint32_t)(top >> 32);
        if (c != cost[k] || c > limit) continue;
        const int i = (int)(k / side), j = (int)(k % side);
        for (int s = 0; s < 8; s++) {
            const int ni = i + step[s][1], nj = j + step[s][0];
            if (ni < 0 || nj < 0 || ni >= side || nj >= side) continue;
            const size_t n = (size_t)ni * side + nj;
            if (blocked[n]) continue;
            if (step[s][2] == 14 && (blocked[(size_t)i * side + nj] || blocked[(size_t)ni * side + j])) continue;
            const uint32_t nc = c + (uint32_t)step[s][2];
            if (nc >= cost[n]) continue;
            if (!walk_step_ok(from[0] + (float)((j - r) * cell), from[2] + (float)((i - r) * cell), from[0] + (float)((nj - r) * cell),
                              from[2] + (float)((ni - r) * cell), cell * step[s][2] / 10))
                continue;
            cost[n] = nc;
            heap_push(&heap, &hn, &hcap, (uint64_t)nc << 32 | n);
        }
    }
    free(heap);
    ReleaseSRWLockShared(&ground_lock);
    for (size_t k = 0; k < cells; k++) out[k] = cost[k] <= limit ? (float)(cost[k] * cell / 10) : INFINITY;
    free(blocked), free(cost);
    *side_out = side;
    return out;
}

static int off_table(float x, float z, float margin) {   // margin metres inside the table's edge
    AcquireSRWLockShared(&ground_lock);
    const float a = ground_low + margin, b = ground_low + ground_period - margin;
    const int off = ground_h && (x < a || x > b || z < a || z > b);
    ReleaseSRWLockShared(&ground_lock);
    return off;
}

#define ARENA_PLACE_MARGIN 1.5f   // metres inside the arena's edge for a placed thing

#define FLOOR_EDGE_IN 2.0   // metres inside a custom level's floor edge where its arena ends

int survivors_arena_box(double *cx, double *cz, double *half) {
    const double want = survivors_map_arena();
    float fl, fp;
    int survivors_custom_floor(float *low, float *period);   // survivors_custom.c
    if (want <= 0 && survivors_custom_floor(&fl, &fp) && fp > 2 * FLOOR_EDGE_IN + 2) {
        *cx = fl + fp / 2.0, *cz = fl + fp / 2.0, *half = fp / 2.0 - FLOOR_EDGE_IN;
        return 1;
    }
    if (want <= 0 || !ground_fresh()) return 0;
    AcquireSRWLockShared(&ground_lock);
    const int ok = ground_h != NULL;
    const double mid = ground_low + ground_period / 2, most = ground_period / 2 - 2;
    ReleaseSRWLockShared(&ground_lock);
    if (!ok || most <= 1) return 0;
    *cx = mid, *cz = mid, *half = want < most ? want : most;
    return 1;
}

int survivors_arena_out(float x, float z, float margin) {
    double cx, cz, half;
    if (!survivors_arena_box(&cx, &cz, &half)) return 0;
    const double h = half - margin;
    return fabs(x - cx) > h || fabs(z - cz) > h;
}

int survivors_arena_clamp(float pos[3], float margin) {
    double cx, cz, half;
    if (!survivors_arena_box(&cx, &cz, &half)) return 0;
    const double h = half - margin;
    const float x = (float)fmin(fmax(pos[0], cx - h), cx + h), z = (float)fmin(fmax(pos[2], cz - h), cz + h);
    const int moved = x != pos[0] || z != pos[2];
    pos[0] = x, pos[2] = z;
    return moved;
}

int survivors_ground_place(const float link[3], float pos[3], float up) {
    float g, lg;
    const int out = survivors_arena_clamp(pos, ARENA_PLACE_MARGIN);
    if (!survivors_ground_at(pos[0], pos[2], &g)) return 1;   // (no table: the place keeps its height)
    pos[1] = g + up;
    if (out) return 0;
    if (survivors_map_bounded() && off_table(pos[0], pos[2], 2.0f)) return 0;
    if (survivors_on_rock(pos[0], pos[2])) return 0;
    if (!survivors_ground_at(link[0], link[2], &lg)) return 1;
    return fabsf(g - lg) <= SV_GROUND_REACH;
}

