#include "survivors.h"
#include "survivors_see_through_map.h"
#include <sys/stat.h>

#define ST_SIDE 256      // samples a side of the grid round Link
#define ST_STEP 0.5      // metres
#define ST_CLIMB 0.6f    // metres a walk goes up or down from one sample to the next
#define ST_AWAY 32       // metres Link goes from the grid's middle before it is laid again
#define ST_BELOW 4.0f    // metres under Link's feet: lower floors are not places he could be
#define ST_FILES 1024

extern const char *hos_romfs_dir;
int hos_mods_romfs(const char *rel, char *out, size_t cap);
int survivors_ground_cut_place(float x, float z, float *floor, float *top);

typedef struct { float *h, *under; uint8_t *walk; int n; float x0, z0, step; } StOut;
static StOut st_out[3];   // in turn: the renderer reads the newest while the one after it is written
static volatile LONG st_cur = -1, st_gen, st_started;
static volatile LONGLONG st_asked_ns;

typedef struct { char rel[200], path[MAX_PATH], group[96]; int64_t at; } StFile;
static StFile st_files[ST_FILES];
static int st_nfiles;
static SRWLOCK st_files_lock = SRWLOCK_INIT;

static SvmPlaces pl;
static char pl_key[160];

// nn_fs.c host_path: every RomFS file the game opens, at the host path it is read from (a mod's or the RomFS's)
void survivors_see_through_file(const char *rest, const char *path) {
    static const char pre[] = "Phive/StaticCompoundBody/", post[] = ".bphsc.zs";
    const size_t n = strlen(rest), np = sizeof pre - 1, nq = sizeof post - 1;
    if (n <= np + nq || n >= sizeof st_files[0].rel || _strnicmp(rest, pre, np) || _stricmp(rest + n - nq, post)) return;
    const char *name = strrchr(rest, '/') + 1;
    char group[96];
    size_t g = 0;
    while (name[g] && name[g] != '.' && g + 1 < sizeof group) group[g] = name[g], g++;
    group[g] = 0;
    char *x = strstr(group, "_X");
    while (x && strstr(x + 1, "_X")) x = strstr(x + 1, "_X");
    if (x && x[2] >= '0' && x[2] <= '9' && strstr(x, "_Z")) *x = 0;
    AcquireSRWLockExclusive(&st_files_lock);
    int slot = -1, old = 0;
    for (int i = 0; i < st_nfiles; i++) {
        if (!_stricmp(st_files[i].rel, rest)) {
            slot = i;
            break;
        }
        if (st_files[i].at < st_files[old].at) old = i;
    }
    if (slot < 0) slot = st_nfiles < ST_FILES ? st_nfiles++ : old;
    StFile *f = &st_files[slot];
    snprintf(f->rel, sizeof f->rel, "%s", rest), snprintf(f->path, sizeof f->path, "%s", path), snprintf(f->group, sizeof f->group, "%s", group);
    f->at = hos_now_ns();
    ReleaseSRWLockExclusive(&st_files_lock);
}

static int file_cmp(const void *a, const void *b) {
    const int64_t x = ((const StFile *)a)->at, y = ((const StFile *)b)->at;
    return x > y ? -1 : x < y;
}

// the newest map whose collision holds Link: its files; 0 none
static int st_map(const float link[3], StFile *pick, int most, uint32_t *key) {
    static StFile snap[ST_FILES];
    AcquireSRWLockShared(&st_files_lock);
    const int n = st_nfiles;
    memcpy(snap, st_files, sizeof(StFile) * (size_t)n);
    ReleaseSRWLockShared(&st_files_lock);
    qsort(snap, (size_t)n, sizeof *snap, file_cmp);
    const char *group = NULL;
    for (int i = 0; i < n && !group; i++) {
        float lo[3], hi[3];
        if (survivors_places_bounds(snap[i].path, lo, hi) && link[0] >= lo[0] - 1 && link[0] <= hi[0] + 1 && link[2] >= lo[2] - 1 &&
            link[2] <= hi[2] + 1 && link[1] >= lo[1] - 30 && link[1] <= hi[1] + 30)
            group = snap[i].group;
    }
    int k = 0;
    uint32_t h = 2166136261u;
    for (int i = 0; group && i < n && k < most; i++) {
        if (strcmp(snap[i].group, group)) continue;
        struct stat st;
        const long long size = stat(snap[i].path, &st) ? -1 : (long long)st.st_size, time = size < 0 ? -1 : (long long)st.st_mtime;
        for (const char *c = snap[i].path; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
        h = (h ^ (uint32_t)size) * 16777619u, h = (h ^ (uint32_t)time) * 16777619u;
        pick[k++] = snap[i];
    }
    *key = h;
    return k;
}

static void pl_round(const float link[3], double x0, double z0) {
    const size_t cells = (size_t)ST_SIDE * ST_SIDE;
    survivors_places_free(&pl);
    pl.floor = (float *)malloc(sizeof(float) * SVM_FLOORS * cells), pl.top = (float *)malloc(sizeof(float) * cells);
    pl.under = (float *)malloc(sizeof(float) * cells);
    if (!pl.floor || !pl.top || !pl.under) {
        survivors_places_free(&pl);
        return;
    }
    int table = 0;
    for (int i = 0; i < ST_SIDE; i++)
        for (int j = 0; j < ST_SIDE; j++) {
            const size_t s = (size_t)i * ST_SIDE + j;
            float *fl = pl.floor + s * SVM_FLOORS;
            for (int k = 0; k < SVM_FLOORS; k++) fl[k] = NAN;
            pl.under[s] = NAN;
            if (survivors_ground_cut_place((float)(x0 + j * ST_STEP), (float)(z0 + i * ST_STEP), &fl[0], &pl.top[s])) table = 1;
            else fl[0] = pl.top[s] = link[1];
        }
    pl.n = ST_SIDE, pl.x0 = x0, pl.z0 = z0, pl.step = ST_STEP;
    static int told = -1;
    if (table != told) hos_log("survivors: see-through: no collision file holds Link: %s round him", (told = table) ? "the ground table" : "a flat floor");
}

static void st_publish(const float *h, const uint8_t *walk, const float *under) {
    const LONG cur = InterlockedCompareExchange(&st_cur, 0, 0);
    const int next = cur < 0 ? 0 : (cur + 1) % 3;
    StOut *o = &st_out[next];
    const size_t cells = (size_t)pl.n * pl.n;
    if (o->n != pl.n) {
        free(o->h), free(o->walk), free(o->under);
        o->h = (float *)malloc(sizeof(float) * cells), o->walk = (uint8_t *)malloc(cells), o->under = (float *)malloc(sizeof(float) * cells);
        o->n = o->h && o->walk && o->under ? pl.n : 0;
        if (!o->n) return;
    }
    memcpy(o->h, h, sizeof(float) * cells), memcpy(o->walk, walk, cells), memcpy(o->under, under, sizeof(float) * cells);
    o->x0 = (float)pl.x0, o->z0 = (float)pl.z0, o->step = (float)pl.step;
    InterlockedExchange(&st_cur, next);
    InterlockedIncrement(&st_gen);
}

static DWORD WINAPI st_main(LPVOID arg) {
    (void)arg;
    static StFile files[ST_FILES];
    static const char *paths[ST_FILES];
    float *h = NULL, *now_h = NULL, *was_h = NULL, *under = NULL;
    uint8_t *walk = NULL, *was = NULL, *kind = NULL;
    int *queue = NULL, cap = 0, ticks = 0, dict = 0;
    float pub_y = 1e30f;
    for (;; Sleep(250)) {
        if (hos_now_ns() - st_asked_ns > 2000000000LL) continue;
        const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
        if (!dict) {
            char pack[MAX_PATH], msg[300];
            if (!hos_mods_romfs("Pack/ZsDic.pack.zs", pack, sizeof pack)) snprintf(pack, sizeof pack, "%s/Pack/ZsDic.pack.zs", hos_romfs_dir ? hos_romfs_dir : "romfs");
            dict = survivors_places_dict(pack, msg, sizeof msg) ? 1 : -1;
            if (dict < 0) hos_log("survivors: see-through: %s", msg);
        }
        uint32_t fkey = 0;
        const int nf = dict > 0 ? st_map(link, files, ST_FILES, &fkey) : 0;
        const double half = ST_SIDE * ST_STEP / 2;
        const int away = !pl.n || fabs(link[0] - (pl.x0 + half)) > ST_AWAY || fabs(link[2] - (pl.z0 + half)) > ST_AWAY;
        char key[sizeof pl_key];
        if (nf) snprintf(key, sizeof key, "map %s %08x", files[0].group, fkey);
        else snprintf(key, sizeof key, "round %s", survivors_map_ground());
        int changed = 0;
        if (strcmp(key, pl_key) || away) {
            const double x0 = floor(link[0] / 8.0) * 8 - half, z0 = floor(link[2] / 8.0) * 8 - half;
            int built = 0;
            if (nf) {
                char msg[400];
                for (int i = 0; i < nf; i++) paths[i] = files[i].path;
                const int64_t t0 = hos_now_ns();
                survivors_places_free(&pl);
                built = survivors_places_build(paths, nf, x0, z0, ST_SIDE, ST_STEP, &pl, msg, sizeof msg);
                hos_log("survivors: see-through: %s: %s (%.0f ms)", files[0].group, msg, (hos_now_ns() - t0) * 1e-6);
            }
            if (!built) pl_round(link, x0, z0);
            snprintf(pl_key, sizeof pl_key, "%s", key), changed = 1;
        }
        if (!pl.n) continue;
        const int cells = pl.n * pl.n;
        if (cells > cap) {
            free(h), free(now_h), free(was_h), free(under), free(walk), free(was), free(kind), free(queue);
            h = (float *)malloc(sizeof(float) * (size_t)cells), now_h = (float *)malloc(sizeof(float) * (size_t)cells);
            was_h = (float *)malloc(sizeof(float) * (size_t)cells), walk = (uint8_t *)malloc((size_t)cells), was = (uint8_t *)malloc((size_t)cells);
            kind = (uint8_t *)malloc((size_t)cells), queue = (int *)malloc(sizeof(int) * (size_t)cells), under = (float *)malloc(sizeof(float) * (size_t)cells);
            cap = h && now_h && was_h && under && walk && was && kind && queue ? cells : 0;
            if (!cap) continue;
            changed = 1;
        }
        if (changed) memset(was, 0, (size_t)cells);
        const int cj = (int)lround((link[0] - pl.x0) / pl.step), ci = (int)lround((link[2] - pl.z0) / pl.step);
        const int on_walk = ci >= 0 && cj >= 0 && ci < pl.n && cj < pl.n && was[ci * pl.n + cj] && fabsf(was_h[ci * pl.n + cj] - link[1]) < 1.0f;
        const int climbed = fabsf(link[1] - pub_y) >= 0.5f;
        if (!changed && !climbed && on_walk && ++ticks < 8) continue;
        ticks = 0;
        if (survivors_places_walk(&pl, link, ST_CLIMB, walk, now_h, queue) < 0 && !changed && !climbed) continue;
        int added = 0, moved = 0, total = 0;
        for (int s = 0; s < cells; s++) {
            if (walk[s]) {
                added += !was[s], moved += was[s] && was_h[s] != now_h[s];
                was[s] = 1, was_h[s] = now_h[s];
            }
            total += was[s];
        }
        if (!changed && !added && !moved && !climbed) continue;
        pub_y = link[1];
        survivors_places_heights(&pl, was, was_h, link[1] - ST_BELOW, h, kind, under);
        st_publish(h, kind, under);
        if (changed || added || moved)
            hos_log("survivors: see-through: %d of %d samples where Link can stand (%d new, %d on another floor), from %.1f %.1f %.1f", total, cells,
                    added, moved, link[0], link[1], link[2]);
    }
    return 0;
}

static void st_foes(MkwVkSurvivors *f);

void survivors_see_through_hud(MkwVkSurvivors *f) {
    f->cut_on = scfg.see_through && hos_survivors_topdown() && !survivors_editor_editing();
    if (!f->cut_on) return;
    st_asked_ns = hos_now_ns();
    if (!InterlockedCompareExchange(&st_started, 1, 0)) {
        HANDLE t = CreateThread(NULL, 0, st_main, NULL, 0, NULL);
        if (t) CloseHandle(t);
        else InterlockedExchange(&st_started, 0);
    }
    for (int i = 0; i < 3; i++) f->cut_link[i] = survivors_link_pos[i];
    st_foes(f);
    f->cut_floor = (float)scfg.see_through_floor, f->cut_edge = (float)scfg.see_through_edge, f->cut_radius = (float)scfg.see_through_radius;
    f->cut_loose = scfg.see_through_loose, f->cut_bones_bytes = scfg.see_through_bones_bytes;
    const LONG cur = InterlockedCompareExchange(&st_cur, 0, 0);
    if (cur < 0) return;
    const StOut *o = &st_out[cur];
    f->cut_h = o->h, f->cut_walk = o->walk, f->cut_n = o->n, f->cut_x0 = o->x0, f->cut_z0 = o->z0, f->cut_step = o->step;
    f->cut_gen = (uint32_t)InterlockedCompareExchange(&st_gen, 0, 0);
}

static void st_foes(MkwVkSurvivors *f) {
    float at[16][3];
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    const int n = survivors_actors_people(link, at, 16);
    for (int i = 0; i < n; i++) f->cut_foe[i][0] = at[i][0], f->cut_foe[i][1] = at[i][2], f->cut_foe[i][2] = at[i][1] - 0.5f, f->cut_foe[i][3] = at[i][1] + 3.0f;
    f->cut_foe_n = n;
}
