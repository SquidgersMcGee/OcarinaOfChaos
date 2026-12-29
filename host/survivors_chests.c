#include "survivors.h"
#include <sys/stat.h>

/* ((Survivors) Weapon chests. A run starts with chest_start chests far from Link (chest_ring_min to chest_ring_max walking metres,
   spread around him); more come only from a boss or a mini-boss dying (survivors_chest_drop, from survivors_combat.c).
   Link near one (chest_radius) pressing interact (the game's A, E by default) opens its lid, then the card picker (survivors_levelup.c) offers chest_choices weapons he has not got.
   The chest is the game's own actor (CHEST_ACTOR); its place is also kept here, so the chest still works and shows on the
   HUD if the actor is not made. The HUD shows an arrow at the screen's edge to each chest off screen. */

#define CHESTS 16
#define CHEST_ACTOR "Obj_TBox_A_01"
#define CHEST_FIND_NS 300000000LL   // how often a chest with no actor yet looks for the one made at its place
#define CHEST_FIND_TRIES 20
#define CHEST_FIND_NEAR 12.0   // metres from Link: a chest this near is looked for with no limit of tries
#define CHEST_OPEN_NS 800000000LL   // from the lid's animation to the cards
#define CHEST_GONE_NS 1000000000LL   // from the cards asked for to the chest's removal, once the game runs again
#define FN_AS_PLAY 0x802222a0ULL   // main+0x2022a0: plays an animation by name on an actor
#define CHEST_MAKE_NEAR 50.0   // metres from Link: the actor is made
#define CHEST_DROP_FAR 65.0   // metres from Link: the actor is removed, the place kept; under survivors_scroll.c's SCROLL_RADIUS (70)

typedef struct {
    int live, made, tries;
    float pos[3];
    uint64_t actor;
    int64_t look;
    int64_t opened_at;   // 0: closed
    int carded;
    int boss;
} Chest;

static SRWLOCK chest_lock = SRWLOCK_INIT;
static Chest chests[CHESTS];
static float drop_q[CHESTS][3];   // chests dropped by bosses, not yet placed (from the damage update)
static int drop_n;
static int started;
static double seen_scroll[2];
static uint32_t chest_rng = 0x6d2b79f5u;

static double chest_rand01(void) {
    chest_rng ^= chest_rng << 13, chest_rng ^= chest_rng >> 17, chest_rng ^= chest_rng << 5;
    return (chest_rng & 0xffffff) / (double)0x1000000;
}

static void chest_add(const float pos[3], const char *why, int boss) {   // the caller holds chest_lock
    for (int i = 0; i < CHESTS; i++)
        if (!chests[i].live) {
            memset(&chests[i], 0, sizeof chests[i]);
            chests[i].live = 1, chests[i].boss = boss;
            memcpy(chests[i].pos, pos, sizeof chests[i].pos);
            hos_log("survivors: chest: %s at %.1f %.1f %.1f (%.1f m from Link)", why, pos[0], pos[1], pos[2],
                    hypot(pos[0] - survivors_link_pos[0], pos[2] - survivors_link_pos[2]));
            return;
        }
    hos_log("survivors: chest: no room for one more (%s)", why);
}

void survivors_chest_drop(const float pos[3]) {
    if (!scfg.chest_boss) return;
    AcquireSRWLockExclusive(&chest_lock);
    if (drop_n < CHESTS) memcpy(drop_q[drop_n++], pos, sizeof drop_q[0]);
    ReleaseSRWLockExclusive(&chest_lock);
}

void survivors_chest_spawn(const float pos[3]) {
    AcquireSRWLockExclusive(&chest_lock);
    if (drop_n < CHESTS) memcpy(drop_q[drop_n++], pos, sizeof drop_q[0]);
    ReleaseSRWLockExclusive(&chest_lock);
}

// takes TBoxOpen out of Obj_TBox's attention list (BYML: LookOnly is string 0, TBoxOpen string 1 of the two-entry list)
int survivors_chest_no_open(uint8_t *f, size_t fn) {
    static const uint8_t list[] = {0xc0, 2, 0, 0, 0xa0, 0xa0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0};
    static const char look[] = "ClientParam/LookOnly_High_Medium.", open[] = "ClientParam/TBoxOpen.";
    if (fn != 352 || memcmp(f, "YB", 2) || memcmp(f + fn - sizeof list, list, sizeof list)) return 0;
    const size_t first = 0x34 + 0x14 + 15, second = 0x34 + 0x66 + 15;   // past "Work/Attention/"
    if (memcmp(f + first, look, sizeof look - 1) || memcmp(f + second, open, sizeof open - 1)) return 0;
    f[fn - 8] = 0;
    return 1;
}

static int chest_play_open(Ctx *c, uint64_t actor) {
    const A64Fn play = a64_lookup(FN_AS_PLAY);
    if (!play || !sv_plausible(actor, 0x328)) return 0;
    static const char name[] = "FrontOpenSmall";
    const float rate = 1.0f, none[2] = {-1.0f, -1.0f};
    const Ctx saved = *c;
    const uint64_t frame = (c->x[31] - 0x400) & ~0xfULL, text = frame + 0x40;
    memset(A64_PTR(frame), 0, 0x80);
    memcpy(A64_PTR(text), name, sizeof name);
    recomp_store64_sp(c, frame + 0x00, actor);
    recomp_store64_sp(c, frame + 0x08, text);
    memcpy(A64_PTR(frame + 0x14), &rate, 4);
    memcpy(A64_PTR(frame + 0x18), none, 8);
    c->x[31] = frame;
    c->x[0] = frame;
    play(c);
    const int ok = (int)(c->x[0] & 1);
    *c = saved;
    return ok;
}

static int chest_claimed(uint64_t a) {
    for (int i = 0; i < CHESTS; i++)
        if (chests[i].live && chests[i].actor == a) return 1;
    return 0;
}

// metres to the nearest of the first n places (1e9: none)
static double chest_nearest(const float at[3], float (*placed)[3], int n) {
    double best = 1e9;
    for (int i = 0; i < n; i++) best = fmin(best, hypot(placed[i][0] - at[0], placed[i][2] - at[2]));
    return best;
}

#define CHEST_WALK_CELL 2.0   // metres a side of the walking map's cells

// a place chest_ring_min to chest_ring_max walking metres from Link, toward want (radians) first; 0: none
static int chest_walk_pick(const float *walk, int side, const float link[3], double want, double window, float (*placed)[3], int i) {
    const int r = side / 2;
    for (int pass = 0; pass < 4; pass++) {   // 0: its own direction, spaced; 1: any direction, spaced; 2: the most spaced; 3: the farthest walk
        const double win = pass == 0 ? window : M_PI;
        int count = 0;
        double best_gap = -1, best_walk = 0;
        float best[3] = {0};
        for (int a = 0; a < side; a++)
            for (int b = 0; b < side; b++) {
                const float w = walk[(size_t)a * side + b];
                if (!(pass == 3 ? w > best_walk && w < INFINITY : w >= scfg.chest_ring_min && w <= scfg.chest_ring_max)) continue;
                float at[3] = {link[0] + (float)((b - r) * CHEST_WALK_CELL), link[1], link[2] + (float)((a - r) * CHEST_WALK_CELL)};
                if (fabs(remainder(atan2(at[0] - link[0], at[2] - link[2]) - want, 2 * M_PI)) > win) continue;
                if (!survivors_ground_place(link, at, 0.0f)) continue;
                const double gap = chest_nearest(at, placed, i);
                if (pass < 2 && gap < scfg.chest_spacing) continue;
                if (pass == 3 || (pass == 2 ? gap > best_gap : chest_rand01() * ++count < 1.0))
                    best_gap = gap, best_walk = w, memcpy(best, at, sizeof best);
            }
        if (best_gap < 0) continue;
        survivors_ground_at(best[0], best[2], &best[1]);
        memcpy(placed[i], best, sizeof best);
        hos_log("survivors: chest: %.0f walking metres from Link (%s)", best_walk,
                pass == 0 ? "its own direction" : pass == 1 ? "another direction" : pass == 2 ? "no place spaced from the others" : "none in the ring: the farthest place Link can walk to");
        return 1;
    }
    return 0;
}

#define CHEST_ARENA_OUT 0.87   // share of the arena's half side from its middle to a start chest

// the enclosed level: the walkable place nearest the point at angle ang, CHEST_ARENA_OUT of the way to the edge; 0: none
static int chest_arena_pick(const float *walk, int side, const float link[3], double ang, float out[3]) {
    double cx, cz, half;
    if (!survivors_arena_box(&cx, &cz, &half)) return 0;
    const double tx = cx + sin(ang) * half * CHEST_ARENA_OUT, tz = cz + cos(ang) * half * CHEST_ARENA_OUT;
    const int r = side / 2;
    double best = 1e18, best_walk = 0;
    for (int a = 0; a < side; a++)
        for (int b = 0; b < side; b++) {
            const float w = walk[(size_t)a * side + b];
            if (!(w < INFINITY)) continue;
            const float x = link[0] + (float)((b - r) * CHEST_WALK_CELL), z = link[2] + (float)((a - r) * CHEST_WALK_CELL);
            const double d = (x - tx) * (x - tx) + (z - tz) * (z - tz);
            if (d >= best || survivors_arena_out(x, z, 2.0f) || survivors_on_rock(x, z)) continue;
            best = d, best_walk = w, out[0] = x, out[2] = z;
        }
    if (best == 1e18) return 0;
    survivors_ground_at(out[0], out[2], &out[1]);
    hos_log("survivors: chest: arena end at %.1f %.1f %.1f, %.0f m from the middle, %.0f walking metres from Link", out[0], out[1], out[2],
            hypot(out[0] - cx, out[2] - cz), best_walk);
    return 1;
}

static int chest_start(const float link[3], float (*placed)[3]) {
    const int n = survivors_map_chest_start();
    const uint64_t t = (uint64_t)hos_now_ns();
    chest_rng ^= (uint32_t)(t ^ (t >> 32));
    if (!chest_rng) chest_rng = 0x6d2b79f5u;
    const double base = chest_rand01() * 2 * M_PI;
    double cx, cz, half;
    if (n && survivors_arena_box(&cx, &cz, &half)) {
        int side = 0;
        float *walk = survivors_walk_map(link, half * 2.9, CHEST_WALK_CELL, &side);
        for (int i = 0; i < n; i++) {
            const double ang = base + 2 * M_PI * i / n;
            if (walk && chest_arena_pick(walk, side, link, ang, placed[i])) continue;
            placed[i][0] = (float)(cx + sin(ang) * half * CHEST_ARENA_OUT), placed[i][1] = link[1], placed[i][2] = (float)(cz + cos(ang) * half * CHEST_ARENA_OUT);
            survivors_ground_at(placed[i][0], placed[i][2], &placed[i][1]);
            hos_log("survivors: chest: arena end %d: no walkable place found, put at %.1f %.1f", i, placed[i][0], placed[i][2]);
        }
        free(walk);
        return n;
    }
    int side = 0;
    const int64_t t0 = hos_now_ns();
    float *walk = n ? survivors_walk_map(link, scfg.chest_ring_max, CHEST_WALK_CELL, &side) : NULL;
    if (walk) hos_log("survivors: chest: walking map %d x %d in %.0f ms", side, side, (hos_now_ns() - t0) * 1e-6);
    for (int i = 0; i < n; i++) {
        if (walk) {
            if (!chest_walk_pick(walk, side, link, base + 2 * M_PI * i / n, M_PI / n, placed, i)) memcpy(placed[i], link, sizeof placed[i]);
            continue;
        }
        float at[3], best[3] = {0};
        double best_gap = -1;
        int on_ground = 0;
        for (int tries = 0; tries < 200; tries++) {   // (on the island floor: its own ground, within reach of Link's, survivors_ground.c)
            const double spread = tries < 8 ? (1 + tries) * M_PI / n : 2 * M_PI;   // near its own share of the circle first, then anywhere
            const double ang = base + 2 * M_PI * i / n + (chest_rand01() - 0.5) * spread;
            const double d = scfg.chest_ring_min + chest_rand01() * (scfg.chest_ring_max - scfg.chest_ring_min);
            at[0] = (float)(link[0] + sin(ang) * d), at[1] = link[1], at[2] = (float)(link[2] + cos(ang) * d);
            if (!survivors_ground_place(link, at, 0.0f)) continue;
            on_ground++;
            const double gap = chest_nearest(at, placed, i);
            if (gap > best_gap) best_gap = gap, memcpy(best, at, sizeof best);
            if (gap >= scfg.chest_spacing) break;
        }
        if (best_gap < 0) memcpy(best, at, sizeof best);   // (no place on the ground found: the last one tried)
        else if (best_gap < scfg.chest_spacing) hos_log("survivors: chest: no place %.0f m from the others: %.1f m is the best (%d places on the ground)", scfg.chest_spacing, best_gap, on_ground);
        memcpy(placed[i], best, sizeof best);
    }
    free(walk);
    return n;
}

#define EVENTS 8
#define GATE_CLEAR 4.0   // metres: a gate is not made with Link this near its place
#define GATE_FIND_TRIES 20
typedef struct {
    int gate, placed, done, tries;
    double at;   // seconds of run
    float pos[3], yaw;
    char name[64];
    uint64_t actor;
    int64_t look;
} SvEvent;
static SvEvent sv_events[EVENTS];
static int sv_nevents;
static char sv_events_file[512];
static time_t sv_events_mtime;
static double sv_events_clock = -1;
static float sv_start[2];
static int sv_has_start;
static SRWLOCK sv_events_lock = SRWLOCK_INIT;

static void sv_events_load_locked(void) {
    const char *survivors_custom_dir(void);   // ((level editor) the custom level's folder or "", survivors_custom.c)
    const char *dir = survivors_custom_dir();
    char own[512];
    if (dir[0]) snprintf(own, sizeof own, "%s\\events.txt", dir);
    const char *name = dir[0] ? own : survivors_map_events();
    struct stat st;
    const time_t mtime = dir[0] && !stat(own, &st) ? st.st_mtime : 0;
    if (!strcmp(name, sv_events_file) && mtime == sv_events_mtime) return;
    snprintf(sv_events_file, sizeof sv_events_file, "%s", name);
    sv_events_mtime = mtime;
    sv_nevents = 0, sv_events_clock = -1, sv_has_start = 0;
    if (!name[0]) return;
    void survivors_map_file(const char *name, char *out, size_t cap);   // survivors_ground.c
    char path[512], line[256];
    if (dir[0]) snprintf(path, sizeof path, "%s", own);
    else survivors_map_file(name, path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) {
        hos_log("survivors: events: no file %s", path);
        return;
    }
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        SvEvent e = {0};
        if (sscanf(line, "start %f %f", &sv_start[0], &sv_start[1]) == 2) {
            sv_has_start = 1;
            continue;
        }
        if (sscanf(line, "gate %lf %f %f %f %f %63s", &e.at, &e.pos[0], &e.pos[1], &e.pos[2], &e.yaw, e.name) == 6) e.gate = 1;
        else if (sscanf(line, "chest %lf %f %f", &e.at, &e.pos[0], &e.pos[2]) != 3) {
            if (line[0] && line[0] != '#') hos_log("survivors: events: line skipped: %s", line);
            continue;
        }
        if (sv_nevents == EVENTS) {
            hos_log("survivors: events: more than %d lines: the rest skipped", EVENTS);
            break;
        }
        sv_events[sv_nevents++] = e;
    }
    fclose(f);
    hos_log("survivors: events: %d from %s%s", sv_nevents, path, sv_has_start ? ", with a start place" : "");
}

static void sv_events_load(void) {
    AcquireSRWLockExclusive(&sv_events_lock);
    sv_events_load_locked();
    ReleaseSRWLockExclusive(&sv_events_lock);
}

int survivors_events_start(float xz[2]) {
    AcquireSRWLockExclusive(&sv_events_lock);
    sv_events_load_locked();
    const int has = sv_has_start;
    if (has) xz[0] = sv_start[0], xz[1] = sv_start[1];
    ReleaseSRWLockExclusive(&sv_events_lock);
    return has;
}

static uint64_t sv_gate_find(Ctx *c, const SvEvent *e) {
    uint64_t got[8];
    const int n = survivors_actors_named(c, e->name, e->pos, 2.5f, got, 8);
    return n > 0 ? got[0] : 0;
}

static void sv_events_tick(Ctx *c, const float link[3], int64_t now) {
    const double t = survivors_run_seconds();
    if (t < 0 || !sv_nevents) return;
    const double stretch = survivors_difficulty().clock_stretch;
    if (t < sv_events_clock - 0.5)
        for (int i = 0; i < sv_nevents; i++) sv_events[i].placed = sv_events[i].done = sv_events[i].tries = 0, sv_events[i].actor = 0;
    sv_events_clock = t;
    for (int i = 0; i < sv_nevents; i++) {
        SvEvent *e = &sv_events[i];
        if (e->done) continue;
        if (t >= e->at * stretch) {
            e->done = 1;
            if (!e->gate) {
                float at[3] = {e->pos[0], link[1], e->pos[2]};
                survivors_ground_at(at[0], at[2], &at[1]);
                survivors_chest_spawn(at);
                hos_log("survivors: events: chest at %.0f s, %.1f %.1f %.1f", t, at[0], at[1], at[2]);
                continue;
            }
            const uint64_t a = e->actor ? e->actor : sv_gate_find(c, e);
            if (a) survivors_actor_remove(c, a, "gate");
            hos_log("survivors: gate opened at %.0f s (%s at %.1f %.1f %.1f%s)", t, e->name, e->pos[0], e->pos[1], e->pos[2], a ? "" : ": no actor found");
            continue;
        }
        if (!e->gate) continue;
        if (!e->placed) {
            if (hypot(link[0] - e->pos[0], link[2] - e->pos[2]) < GATE_CLEAR) continue;
            e->actor = sv_gate_find(c, e);
            if (!e->actor && !survivors_create_turned(c, e->name, e->pos, 1.0f, e->yaw)) {
                hos_log("survivors: events: gate %s not made at %.1f %.1f %.1f", e->name, e->pos[0], e->pos[1], e->pos[2]);
                e->done = 1;
                continue;
            }
            e->placed = 1, e->look = now + 250000000LL;
            hos_log("survivors: events: gate %s %s at %.1f %.1f %.1f, opens at %.0f s", e->name, e->actor ? "found" : "made", e->pos[0], e->pos[1], e->pos[2], e->at * stretch);
        } else if (!e->actor && e->tries < GATE_FIND_TRIES && now >= e->look) {
            e->tries++, e->look = now + 250000000LL;
            e->actor = sv_gate_find(c, e);
            if (!e->actor && e->tries == GATE_FIND_TRIES) hos_log("survivors: events: gate %s not found after %d looks", e->name, e->tries);
        }
    }
}

volatile int survivors_chest_near;   // (a closed chest within chest_radius at the last tick: survivors_ui_interact)
void survivors_chests_tick(Ctx *c, uint64_t actor, int64_t now) {
    (void)actor;
    int survivors_editor_editing(void);   // ((level editor) a level edited: no chests or gates, survivors_editor.c)
    if (survivors_editor_editing()) return;
    sv_events_load();
    const int boss_room = survivors_boss_room() || survivors_portal_loading();   // (the level's chests forgotten; the next run places its own)
    if (!topdown_field || !scfg.levelup || !hos_survivors_arena() || (survivors_hub_live && !survivors_tutorial_on()) || boss_room) {   // (the hub: no chests)
        survivors_chest_near = 0;
        if (started && (!topdown_field || boss_room || survivors_hub_live)) {
            hos_log("survivors: chest: the level's chests forgotten (%s)", boss_room ? "the boss room" : survivors_hub_live ? "the hub" : "out of the field");
            AcquireSRWLockExclusive(&chest_lock);
            memset(chests, 0, sizeof chests), drop_n = 0, started = 0;
            ReleaseSRWLockExclusive(&chest_lock);
        }
        return;
    }
    float link[3];
    for (int k = 0; k < 3; k++) link[k] = survivors_link_pos[k];
    if (link[0] == 0 && link[1] == 0 && link[2] == 0) return;   // (Link not seen yet)
    Chest make[2 * CHESTS];   // (a chest made and opened in one frame is in it twice)
    uint64_t play[CHESTS];
    int nmake = 0, opened = 0, nplay = 0, close_by = 0, boss_flag[CHESTS];
    static int64_t chest_press_seen;   // (the last press looked at: one press opens one chest)
    const int64_t pressed = __atomic_load_n(&survivors_interact_at, __ATOMIC_ACQUIRE);
    float start_at[8][3];   // (chest_start is at most 8: survivors_config.c)
    const int nstart = started || survivors_tutorial_on() ? 0 : chest_start(link, start_at);   // (outside the lock: the walking map takes a while)
    if (started) {
        AcquireSRWLockExclusive(&sv_events_lock);
        sv_events_tick(c, link, now);
        ReleaseSRWLockExclusive(&sv_events_lock);
    }
    AcquireSRWLockExclusive(&chest_lock);
    if (!started) {
        started = 1, drop_n = 0;
        memset(chests, 0, sizeof chests);
        seen_scroll[0] = survivors_scrolled[0], seen_scroll[1] = survivors_scrolled[1];
        for (int i = 0; i < nstart; i++) chest_add(start_at[i], "placed at the run's start", 0);
    }
    const double sx = survivors_scrolled[0] - seen_scroll[0], sz = survivors_scrolled[1] - seen_scroll[1];
    if (sx != 0 || sz != 0) {   // the floor scrolled: every chest with no actor moves with it, near or far
        seen_scroll[0] = survivors_scrolled[0], seen_scroll[1] = survivors_scrolled[1];
        for (int i = 0; i < CHESTS; i++) {
            Chest *h = &chests[i];
            if (h->live && !h->actor) h->pos[0] += (float)sx, h->pos[2] += (float)sz;
        }
    }
    for (int i = 0; i < drop_n; i++) chest_add(drop_q[i], "dropped by a boss", 1);
    drop_n = 0;
    for (int i = 0; i < CHESTS; i++) {
        Chest *h = &chests[i];
        if (!h->live) continue;
        if (h->actor && sv_plausible(h->actor + 0x31c, 12)) {
            float at[3];
            memcpy(at, A64_PTR(h->actor + 0x31c), sizeof at);
            if (isfinite(at[0]) && isfinite(at[1]) && isfinite(at[2])) memcpy(h->pos, at, sizeof at);
        }
        const double away = hypot(link[0] - h->pos[0], link[2] - h->pos[2]);
        if (!h->opened_at && h->made && away > CHEST_DROP_FAR) {   // far: only the place is kept (a far actor is not moved by a scroll)
            uint64_t a = h->actor;
            if (!a) {
                uint64_t found[4];
                const int n = survivors_actors_named(c, "Obj_TBox", h->pos, 3.0f, found, 4);
                for (int k = 0; k < n && !a; k++)
                    if (!chest_claimed(found[k])) a = found[k];
            }
            if (a) make[nmake] = *h, make[nmake].actor = a, make[nmake].made = -2, nmake++;
            h->actor = 0, h->made = 0, h->tries = 0, h->look = 0;
            continue;
        }
        if (!h->made && !h->opened_at) {
            if (away >= CHEST_MAKE_NEAR) continue;
            survivors_ground_place(link, h->pos, 0.0f);   // (its height from the ground table)
            h->made = 1, make[nmake++] = *h;
        }
        if (h->opened_at) {
            if (!h->carded && now - h->opened_at >= CHEST_OPEN_NS) h->carded = 1, h->opened_at = now, boss_flag[opened++] = h->boss;
            else if (h->carded && !survivors_held && now - h->opened_at >= CHEST_GONE_NS) {
                make[nmake] = *h, make[nmake].made = -1, nmake++;   // (removed below, outside the lock)
                h->live = 0;
            }
            continue;
        }
        if (survivors_held) continue;
        const double flat = hypot(link[0] - h->pos[0], link[2] - h->pos[2]);
        if (flat > scfg.chest_radius || fabs(link[1] - h->pos[1]) > 2.5) continue;
        close_by = 1;   /* (opened by interact, A: survivors_ui_interact, a press since the last frame) */
        if (pressed <= chest_press_seen) continue;
        chest_press_seen = pressed;
        hos_log("survivors: chest: opened at %.1f %.1f %.1f", h->pos[0], h->pos[1], h->pos[2]);
        h->opened_at = now;
        if (h->actor) play[nplay++] = h->actor;
        else h->carded = 1, boss_flag[opened++] = h->boss;
    }
    ReleaseSRWLockExclusive(&chest_lock);
    survivors_chest_near = close_by;
    if (pressed > chest_press_seen) chest_press_seen = pressed;   // (a press away from chests is spent)
    for (int i = 0; i < nplay; i++) {
        const int ok = chest_play_open(c, play[i]);
        hos_log("survivors: chest: lid animation %s", ok ? "played" : "not played");
    }
    for (int i = 0; i < opened; i++) survivors_levelup_chest(boss_flag[i]);
    for (int i = 0; i < nmake; i++) {
        if (make[i].made < 0) {
            if (make[i].actor) survivors_actor_remove(c, make[i].actor, "chest");
            if (make[i].made == -2) hos_log("survivors: chest: Link is far: its actor removed, its place kept at %.1f %.1f", make[i].pos[0], make[i].pos[2]);
            continue;
        }
        const int ok = survivors_create(c, CHEST_ACTOR, make[i].pos, 1.0f);
        hos_log("survivors: chest: %s %s", CHEST_ACTOR, ok ? "made" : "not made (the HUD still shows it)");
    }
    AcquireSRWLockExclusive(&chest_lock);
    for (int i = 0; i < CHESTS; i++) {   // the actor made at each chest's place
        Chest *h = &chests[i];
        const int close = hypot(link[0] - h->pos[0], link[2] - h->pos[2]) < CHEST_FIND_NEAR;
        if (!h->live || !h->made || h->actor || (h->tries >= CHEST_FIND_TRIES && !close) || now < h->look) continue;
        h->look = now + CHEST_FIND_NS, h->tries++;
        uint64_t found[8];
        const int n = survivors_actors_named(c, "Obj_TBox", h->pos, 3.0f, found, 8);
        for (int k = 0; k < n; k++)
            if (!chest_claimed(found[k])) {
                h->actor = found[k];
                hos_log("survivors: chest: actor %#llx found after %d looks", (unsigned long long)found[k], h->tries);
                break;
            }
        if (!h->actor && h->tries == CHEST_FIND_TRIES) hos_log("survivors: chest: no actor found at %.1f %.1f %.1f", h->pos[0], h->pos[1], h->pos[2]);
    }
    ReleaseSRWLockExclusive(&chest_lock);
}

/* only inside survivors_hud_tick (survivors_ndc) */
void survivors_chests_hud(MkwVkSurvivors *f) {
    float l[2];
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    if (survivors_boss_room() || survivors_portal_loading() || !survivors_ndc(link, 1.0, l)) return;
    static const float bx = 0.9f, by = 0.82f;   // the arrows' box, NDC
    AcquireSRWLockShared(&chest_lock);
    for (int i = 0; i < CHESTS && f->chest_n < MKWVK_SURV_CHESTS; i++) {
        const Chest *h = &chests[i];
        if (!h->live || h->opened_at) continue;
        float p[2];
        const double metres = hypot(h->pos[0] - link[0], h->pos[2] - link[2]);
        const int behind = !survivors_ndc(h->pos, 1.6, p);
        if (behind) {   // (behind the camera: the arrow points at a place 5 m from Link toward it)
            if (metres < 1e-3) continue;
            const float toward[3] = {link[0] + (float)((h->pos[0] - link[0]) * 5 / metres), link[1],
                                     link[2] + (float)((h->pos[2] - link[2]) * 5 / metres)};
            if (!survivors_ndc(toward, 1.0, p)) continue;
        }
        MkwVkSurvChest *m = &f->chest[f->chest_n++];
        m->metres = (float)metres;
        if (!behind && fabsf(p[0]) <= bx && fabsf(p[1]) <= by) {
            m->at[0] = p[0], m->at[1] = p[1], m->off = 0;
            continue;
        }
        float d[2] = {p[0] - l[0], p[1] - l[1]};
        const float len = sqrtf(d[0] * d[0] + d[1] * d[1]);
        if (len < 1e-4f) {
            f->chest_n--;
            continue;
        }
        d[0] /= len, d[1] /= len;
        float t = 1e9f;
        if (d[0] > 1e-4f) t = fminf(t, (bx - l[0]) / d[0]);
        if (d[0] < -1e-4f) t = fminf(t, (-bx - l[0]) / d[0]);
        if (d[1] > 1e-4f) t = fminf(t, (by - l[1]) / d[1]);
        if (d[1] < -1e-4f) t = fminf(t, (-by - l[1]) / d[1]);
        m->at[0] = l[0] + d[0] * t, m->at[1] = l[1] + d[1] * t;
        m->dir[0] = d[0], m->dir[1] = d[1], m->off = 1;
    }
    ReleaseSRWLockShared(&chest_lock);
}
