#include "survivors.h"

#define SCROLL_ACTORS 256
#define SCROLL_RADIUS 70.0f   // metres

volatile double survivors_scrolled[2];   // metres moved in all, x and z

static struct { uint64_t actor; float want[3]; int how; char name[48]; } scroll_moved[SCROLL_ACTORS];
static int scroll_n;
static int64_t scroll_check;

#define SCROLL_SEEN 512

static struct { uint64_t actor; char name[48]; } scroll_near[SCROLL_SEEN];   // every actor near Link at a scroll, before the others moved
static int scroll_near_n, scroll_near_told;
static float scroll_from[3], scroll_by[3];

static uint64_t scroll_components(Ctx *c, uint64_t a) {
    static const unsigned chain[] = {80, 32, 16, 8};
    if (!sv_plausible(a + 624, 8)) return 0;
    const uint64_t components = recomp_load64(c, a + 624);
    uint64_t p = components;
    for (unsigned i = 0; i < 4; i++) {
        if (!p || !sv_plausible(p + chain[i], 8)) return 0;
        p = recomp_load64(c, p + chain[i]);
    }
    return p && sv_plausible(p, 8) && recomp_load64(c, p) == 0x84c54f10ULL ? components : 0;
}

static int scroll_actor(Ctx *c, uint64_t a, const float by[3]) {
    float to[3];
    for (int k = 0; k < 3; k++) to[k] = oot_load_float(c, a + 0x31c + 4 * (uint64_t)k) + by[k];
    const uint64_t components = scroll_components(c, a);
    int how = 0;
    if (components && oot_put_link_turned(c, components, to, NAN)) how = 1;
    else if (survivors_body_shift(c, a, by)) how = 2;
    memcpy(A64_PTR(a + 0x31c), to, sizeof to);
    if (scroll_n < SCROLL_ACTORS) {
        scroll_moved[scroll_n].actor = a, scroll_moved[scroll_n].how = how;
        memcpy(scroll_moved[scroll_n].want, to, sizeof to);
        if (!sv_actor_name(c, a, scroll_moved[scroll_n].name)) scroll_moved[scroll_n].name[0] = 0;
        scroll_n++;
    }
    return how;
}

// (survivors_props.c moves its own props after a scroll, the way the scroll moves the others)
int survivors_actor_shift(Ctx *c, uint64_t a, const float by[3]) { return scroll_actor(c, a, by); }

static void scroll_report(Ctx *c) {
    static const char *const ways[] = {"position only", "controller", "body"};
    static int told;
    for (int i = 0; i < scroll_n && told < 200; i++) {
        if (!sv_plausible(scroll_moved[i].actor + 0x31c, 12)) continue;
        float at[3];
        memcpy(at, A64_PTR(scroll_moved[i].actor + 0x31c), sizeof at);
        told++;
        hos_log("survivors: scroll: %s by %s: wanted %.1f %.1f %.1f, 0.2 s later %.1f %.1f %.1f", scroll_moved[i].name, ways[scroll_moved[i].how],
                scroll_moved[i].want[0], scroll_moved[i].want[1], scroll_moved[i].want[2], at[0], at[1], at[2]);
    }
    if (!scroll_near_n) return;
    struct { const char *name; int n; double nearest; } left[64];
    int kinds = 0, moved = 0, behind = 0;
    for (int i = 0; i < scroll_near_n; i++) {
        if (!sv_plausible(scroll_near[i].actor + 0x31c, 12)) continue;
        float at[3];
        memcpy(at, A64_PTR(scroll_near[i].actor + 0x31c), sizeof at);
        const double was = hypot(at[0] - scroll_from[0], at[2] - scroll_from[2]);
        const double now_d = hypot(at[0] - scroll_from[0] - scroll_by[0], at[2] - scroll_from[2] - scroll_by[2]);
        if (now_d <= was) {
            moved++;
            continue;
        }
        behind++;
        int k = 0;
        while (k < kinds && strcmp(left[k].name, scroll_near[i].name)) k++;
        if (k == kinds) {
            if (kinds == 64) continue;
            left[kinds].name = scroll_near[i].name, left[kinds].n = 0, left[kinds].nearest = 1e9, kinds++;
        }
        left[k].n++;
        if (was < left[k].nearest) left[k].nearest = was;
    }
    hos_log("survivors: scroll: of %d actors within %.0f m of Link before it, %d moved with him, %d left behind (%d names)", scroll_near_n,
            SCROLL_RADIUS, moved, behind, kinds);
    for (int k = 0; k < kinds; k++)
        hos_log("survivors: scroll:   left behind: %s x%d, the nearest %.1f m from Link's place before", left[k].name, left[k].n, left[k].nearest);
    scroll_near_n = 0;
}

#define SCROLL_FELL 10.0f   // metres under the ground

#define FELL_TRAIL 64   // samples, one each 50 ms

static void scroll_fell(Ctx *c, uint64_t actor, uint64_t components, int64_t now) {
    static int64_t next, trail_t[FELL_TRAIL], trail_next;
    static float trail[FELL_TRAIL][4];
    static int trail_n;
    int survivors_editor_editing(void);   // ((level editor) Link is held under the floor while a level is edited)
    if (now < next || survivors_held || !actor || !hos_survivors_arena() || !survivors_tiled_map || survivors_editor_editing()) return;
    const uint64_t events = oot_singleton(c, OOT_EVENTMGR_SLOT);
    if (events && recomp_load64(c, events + 104)) return;
    float pos[3], ground;
    memcpy(pos, A64_PTR(actor + 0x31c), sizeof pos);
    if (!survivors_ground_at(pos[0], pos[2], &ground)) return;
    if (now >= trail_next) {
        float *t = trail[trail_n % FELL_TRAIL];
        t[0] = pos[0], t[1] = pos[1], t[2] = pos[2], t[3] = ground;
        trail_t[trail_n++ % FELL_TRAIL] = now, trail_next = now + 50000000LL;
    }
    if (pos[1] > ground - SCROLL_FELL) return;
    next = now + 1000000000LL;
    for (int k = trail_n > FELL_TRAIL ? trail_n - FELL_TRAIL : 0; k < trail_n; k++) {
        const float *t = trail[k % FELL_TRAIL];
        hos_log("survivors: pit trail %+.2f s: Link %.2f %.2f %.2f, ground table %.2f, %s", (trail_t[k % FELL_TRAIL] - now) / 1e9, t[0], t[1], t[2],
                t[3], survivors_on_rock(t[0], t[2]) ? "on rock" : "on floor");
    }
    trail_n = 0;
    float to[3] = {pos[0], ground + 0.5f, pos[2]};
    if (survivors_on_rock(to[0], to[2]) && survivors_clear_of_rock(to)) survivors_ground_at(to[0], to[2], &to[1]), to[1] += 0.5f;
    const int ok = oot_put_link_turned(c, components, to, NAN);
    if (ok) memcpy(A64_PTR(actor + 0x31c), to, sizeof to);
    hos_log("survivors: pit: Link fell through at %.1f %.1f %.1f: put on the ground at %.1f %.1f %.1f %s", pos[0], pos[1], pos[2], to[0], to[1], to[2],
            ok ? "done" : "FAILED");
}

// On arrival in a map with a ground table (a level, or the hub on one) Link comes in at the save's height and drops: put
// him on the ground at once. Arrival: a run started, the tiled map entered, or Link moved over 20 m at once (a load).
// Tried for 4 s after it (his controller may not be there yet), once it is done or he is already on the ground.
static void scroll_land(Ctx *c, uint64_t actor, uint64_t components, int64_t now) {
    static int gen = -1, was_tiled, start_due;
    static float last[3];
    static int64_t until;
    if (!actor || !survivors_playing()) return;
    float pos[3], ground;
    memcpy(pos, A64_PTR(actor + 0x31c), sizeof pos);
    const double jump = hypot(pos[0] - last[0], pos[2] - last[2]);
    const int arrive = gen != survivors_run_gen || (survivors_tiled_map && !was_tiled);
    if (arrive || jump > 20.0) until = now + 4000000000LL;
    if (arrive) start_due = 1;
    gen = survivors_run_gen, was_tiled = survivors_tiled_map;
    memcpy(last, pos, sizeof last);
    if (!until || now > until) return (void)(until = 0, start_due = 0);
    float at[2] = {pos[0], pos[2]};
    const char *test_start = getenv("TRIFORCE_SURVIVORS_TEST_START");   // "x,z": a scripted test's start place
    const int has_start = test_start ? sscanf(test_start, "%f,%f", &at[0], &at[1]) == 2 : survivors_events_start(at);
    const int to_start = start_due && survivors_tiled_map && has_start && hypot(pos[0] - at[0], pos[2] - at[1]) > 2.0;
    if (!to_start) at[0] = pos[0], at[1] = pos[2];
    if (!survivors_tiled_map || !survivors_ground_at(at[0], at[1], &ground)) return;
    if (!to_start && (pos[1] <= ground + 0.3f || pos[1] < ground - SCROLL_FELL)) {   // (on it already; far under it is the pit's)
        until = 0, start_due = 0;
        return;
    }
    float to[3] = {at[0], ground + 0.05f, at[1]};
    if (survivors_on_rock(to[0], to[2]) && survivors_clear_of_rock(to)) survivors_ground_at(to[0], to[2], &to[1]), to[1] += 0.05f;
    if (!oot_put_link_turned(c, components, to, NAN)) return;
    memcpy(A64_PTR(actor + 0x31c), to, sizeof to);
    memcpy(last, to, sizeof last);
    until = 0, start_due = 0;
    hos_log("survivors: land: Link came in at %.1f %.1f %.1f: put on the ground at %.1f %.1f %.1f%s", pos[0], pos[1], pos[2], to[0], to[1], to[2],
            to_start ? " (the map's start place)" : "");
}

#define ARENA_PUT_BACK 0.25f   // metres past the arena's edge before Link is put back
#define ARENA_PUT_TO 1.0f      // metres inside the edge he is put at

// The enclosed level: a push past the edge (a hit, a roll, a slide) puts Link back inside it.
static void scroll_edge(Ctx *c, uint64_t actor, uint64_t components, int64_t now) {
    static int64_t next;
    static int told;
    if (now < next || survivors_held || !actor || !hos_survivors_arena() || !survivors_tiled_map) return;
    if (!survivors_arena_out(survivors_link_pos[0], survivors_link_pos[2], -ARENA_PUT_BACK)) return;
    const uint64_t events = oot_singleton(c, OOT_EVENTMGR_SLOT);
    if (events && recomp_load64(c, events + 104)) return;
    float pos[3], to[3], ground;
    memcpy(pos, A64_PTR(actor + 0x31c), sizeof pos);
    if (!survivors_arena_out(pos[0], pos[2], -ARENA_PUT_BACK)) return;
    memcpy(to, pos, sizeof to);
    survivors_arena_clamp(to, ARENA_PUT_TO);
    if (survivors_ground_at(to[0], to[2], &ground) && to[1] < ground + 0.05f) to[1] = ground + 0.05f;
    next = now + 50000000LL;
    const int ok = oot_put_link_turned(c, components, to, NAN);
    if (ok) memcpy(A64_PTR(actor + 0x31c), to, sizeof to);
    if (told < 40) {
        told++;
        hos_log("survivors: edge: Link at %.1f %.1f %.1f, past the arena's edge: put back at %.1f %.1f %.1f %s", pos[0], pos[1], pos[2], to[0], to[1],
                to[2], ok ? "done" : "FAILED");
    }
}

// main+0x82c510: x0 Link's state. It sets his pit type (+0x191c), which starts the event DmF_SY_FallDown: a heart lost, Link put back.
int hos_sv_pit_test(Ctx *c) {
    static volatile int64_t next;
    const uint64_t state = c->x[0];
    if (!survivors_playing() || !topdown_field || !survivors_tiled_map || !sv_plausible(state, 0x1c40)) return 0;
    const uint32_t flags = (uint32_t)recomp_load32(c, state + 0x28);
    const int64_t now = hos_now_ns();
    if ((flags & 0x7c) && now >= next) {
        next = now + 1000000000LL;
        hos_log("survivors: pit: the game's test stopped at %.1f %.1f %.1f (flags %x %x %x)", survivors_link_pos[0], survivors_link_pos[1],
                survivors_link_pos[2], flags, (uint32_t)recomp_load32(c, state + 0x13d0), (uint32_t)recomp_load32(c, state + 0x13e8));
    }
    if (flags & 0x7c) recomp_store32(c, state + 0x28, flags & 0xffffff83u);
    return 1;
}

// main+0x4c48c0's display records: *(*(*(*(main+0x4c7e740))+0x1e8)+0xb28), count +0x10, 0x7408-byte records from +0x18;
// a record's +0x7400 is its scene record, the cut test's limits (+0xc bit 3: no cut), wiki camera-view-render.md
static uint64_t scroll_scene_record(Ctx *c, uint64_t *rec_out) {
    extern const uint64_t hos_main_base;
    uint64_t p = hos_main_base + 0x4c7e740;
    if (!sv_plausible(p, 8) || !sv_plausible(p = recomp_load64(c, p), 8) || !sv_plausible(p = recomp_load64(c, p), 0x1f0) ||
        !sv_plausible(p = recomp_load64(c, p + 0x1e8), 0xb30) || !sv_plausible(p = recomp_load64(c, p + 0xb28), 0x20) || !recomp_load32(c, p + 0x10))
        return 0;
    const uint64_t rec = recomp_load64(c, p + 0x18);
    if (!sv_plausible(rec, 0x7408)) return 0;
    const uint64_t scene = recomp_load64(c, rec + 0x7400);
    if (rec_out) *rec_out = rec;
    return sv_plausible(scene, 0x3470) ? scene : 0;
}

static uint64_t scroll_controller;
static struct { int64_t present; float from[3], by[3]; } scroll_fog = {-1, {0, 0, 0}, {0, 0, 0}};   // survivors_scroll_tick: a scroll asked, Link's place then

// TRIFORCE_SURVIVORS_SCROLL_FINDVIEW=1: once, 1.5 m before a scroll line, every stored copy of the drawn view (scene +0x2ff8) in guest memory
static void scroll_find_views(Ctx *c) {
#ifdef _WIN32
    uint64_t rec = 0;
    const uint64_t scene = scroll_scene_record(c, &rec);
    if (!scene) return;
    float v[12], eye[3];
    memcpy(v, A64_PTR(scene + 0x2ff8), sizeof v);
    for (int k = 0; k < 3; k++) eye[k] = -(v[k] * v[3] + v[4 + k] * v[7] + v[8 + k] * v[11]);
    hos_log("survivors: find views: view rows %.5f %.5f %.5f %.3f / %.5f %.5f %.5f %.3f / %.5f %.5f %.5f %.3f, eye %.2f %.2f %.2f; scene %llx record %llx "
            "controller %llx", v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11], eye[0], eye[1], eye[2],
            (unsigned long long)scene, (unsigned long long)rec, (unsigned long long)scroll_controller);
    static uint8_t buf[(1 << 20) + 64];
    const int64_t t0 = hos_now_ns();
    uint64_t scanned = 0;
    int hits = 0;
    for (uint64_t a = HOS_HEAP_BASE; a < HOS_SPACE_END && hits < 500;) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(A64_PTR(a), &mbi, sizeof mbi)) break;
        const uint64_t end = (uint64_t)((uint8_t *)mbi.BaseAddress - (uint8_t *)A64_PTR(0)) + mbi.RegionSize;
        if (mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
            for (uint64_t at = a; at < end && hits < 500; at += 1 << 20) {
                const size_t want = (size_t)(end - at < sizeof buf ? end - at : sizeof buf);
                SIZE_T got = 0;
                if (!ReadProcessMemory(GetCurrentProcess(), A64_PTR(at), buf, want, &got) || got < 48) continue;
                scanned += got < (1 << 20) ? got : (1 << 20);
                for (size_t i = 0; i + 48 <= got && i < (1 << 20); i += 4) {
                    float f[12];
                    memcpy(f, buf + i, sizeof f);
                    const char *kind = NULL;
                    if (!memcmp(f, v, 12) && !memcmp(f + 4, v + 4, 12) && !memcmp(f + 8, v + 8, 12) && fabsf(f[3] - v[3]) < 3) kind = "view";
                    else if (f[0] == v[0] && f[1] == v[4] && f[2] == v[8] && f[4] == v[1] && f[5] == v[5] && f[6] == v[9] && fabsf(f[3] - eye[0]) < 3)
                        kind = "inverse view";
                    else if (fabsf(f[0] - eye[0]) < 1.5f && fabsf(f[1] - eye[1]) < 1.5f && fabsf(f[2] - eye[2]) < 1.5f) kind = "eye";
                    if (!kind) continue;
                    const uint64_t g = at + i;
                    char where[48];
                    if (g >= scene && g < scene + 0x3840) snprintf(where, sizeof where, "scene +0x%llx", (unsigned long long)(g - scene));
                    else if (g >= rec && g < rec + 0x7408) snprintf(where, sizeof where, "record +0x%llx", (unsigned long long)(g - rec));
                    else if (scroll_controller && g >= scroll_controller && g < scroll_controller + 0x800)
                        snprintf(where, sizeof where, "controller +0x%llx", (unsigned long long)(g - scroll_controller));
                    else snprintf(where, sizeof where, "%llx", (unsigned long long)g);
                    hits++;
                    hos_log("survivors: find views: %s at %s: %.3f %.3f %.3f %.3f%s", kind, where, f[0], f[1], f[2], f[3],
                            kind[0] == 'v' ? f[3] == v[3] && f[7] == v[7] ? " (the same)" : " (another frame's)" : "");
                }
            }
        a = end > a ? end : a + 0x1000;
    }
    hos_log("survivors: find views: %d found in %llu MB, %.0f ms", hits, (unsigned long long)(scanned >> 20), (hos_now_ns() - t0) / 1e6);
#else
    (void)c;
#endif
}

// an older view the renderer kept (3 rows of 4 floats, world to view), against the new one: whole scroll tiles apart, it moves with the map
static int view_follow_scroll(Ctx *c, uint64_t old_view, uint64_t new_view, const char *what) {
    static int on = -1, told;
    if (on < 0) on = !(getenv("TRIFORCE_SURVIVORS_SCROLL_HISTORY") && *getenv("TRIFORCE_SURVIVORS_SCROLL_HISTORY") == '0');
    const double tile = survivors_map_scroll_tile();
    if (!on || tile <= 0 || !hos_survivors_arena() || !survivors_tiled_map || !sv_plausible(old_view, 48) || !sv_plausible(new_view, 48)) return 0;
    float o[12], n[12], eo[3], en[3];
    memcpy(o, A64_PTR(old_view), sizeof o), memcpy(n, A64_PTR(new_view), sizeof n);
    const float len = o[0] * o[0] + o[1] * o[1] + o[2] * o[2];
    if (!(len > 0.9f && len < 1.1f)) return 0;
    for (int k = 0; k < 3; k++)
        eo[k] = -(o[k] * o[3] + o[4 + k] * o[7] + o[8 + k] * o[11]), en[k] = -(n[k] * n[3] + n[4 + k] * n[7] + n[8 + k] * n[11]);
    const float dx = en[0] - eo[0], dz = en[2] - eo[2];
    if (!(fabsf(dx) < 1e6f && fabsf(dz) < 1e6f)) return 0;
    const float by[2] = {(float)(tile * round(dx / tile)), (float)(tile * round(dz / tile))};
    if ((by[0] == 0 && by[1] == 0) || !(fabsf(dx - by[0]) <= 20 && fabsf(dz - by[1]) <= 20)) return 0;
    for (int r = 0; r < 3; r++) o[r * 4 + 3] -= o[r * 4] * by[0] + o[r * 4 + 2] * by[1];
    memcpy(A64_PTR(old_view), o, sizeof o);
    if (told++ < 16) hos_log("survivors: scroll: %s at %llx moved %.0f %.0f m with the map", what, (unsigned long long)old_view, by[0], by[1]);
    return 1;
}

// the view buffer builder main+0x471580 (x0 its owner, *(x2+0x18) the camera with the new view): the view it kept at owner +0x10e8
int hos_sv_view_history(Ctx *c) {
    if (sv_plausible(c->x[2] + 0x18, 8)) view_follow_scroll(c, c->x[0] + 0x10e8, recomp_load64(c, c->x[2] + 0x18), "the view buffer's last view");
    return 0;
}

// the fog settings builder main+0x46fee0 (x0 its owner: +0x310 the camera's place before, +0x31c and +0x35c world-to-clip matrices before; *(x3+0x18) the camera, its place at +0x3c, +0x4c, +0x5c)
int hos_sv_fog_history(Ctx *c) {
    static int on = -1, told;
    if (on < 0) on = !(getenv("TRIFORCE_SURVIVORS_SCROLL_HISTORY") && *getenv("TRIFORCE_SURVIVORS_SCROLL_HISTORY") == '0');
    const double tile = survivors_map_scroll_tile();
    const uint64_t owner = c->x[0];
    if (!on || tile <= 0 || !hos_survivors_arena() || !survivors_tiled_map || !sv_plausible(owner + 0x310, 0x8c) || !sv_plausible(c->x[3] + 0x18, 8)) return 0;
    const uint64_t cam = recomp_load64(c, c->x[3] + 0x18);
    if (!sv_plausible(cam, 0x60)) return 0;
    float before[3];
    memcpy(before, A64_PTR(owner + 0x310), sizeof before);
    const float dx = oot_load_float(c, cam + 0x3c) - before[0], dz = oot_load_float(c, cam + 0x5c) - before[2];
    if (!(fabsf(dx) < 1e6f && fabsf(dz) < 1e6f)) return 0;
    const float by[2] = {(float)(tile * round(dx / tile)), (float)(tile * round(dz / tile))};
    if ((by[0] == 0 && by[1] == 0) || !(fabsf(dx - by[0]) <= 20 && fabsf(dz - by[1]) <= 20)) return 0;
    before[0] += by[0], before[2] += by[1];
    memcpy(A64_PTR(owner + 0x310), before, sizeof before);
    int moved = 0;
    for (int k = 0; k < 2; k++) {
        float m[16];
        memcpy(m, A64_PTR(owner + (k ? 0x35c : 0x31c)), sizeof m);
        const float len = m[12] * m[12] + m[13] * m[13] + m[14] * m[14];
        if (!(len > 0.8f && len < 1.25f)) continue;
        for (int r = 0; r < 4; r++) m[r * 4 + 3] -= m[r * 4] * by[0] + m[r * 4 + 2] * by[1];
        memcpy(A64_PTR(owner + (k ? 0x35c : 0x31c)), m, sizeof m);
        moved++;
    }
    if (told++ < 16) hos_log("survivors: scroll: the fog settings' last camera at %llx moved %.0f %.0f m with the map (%d of 2 matrices)", (unsigned long long)owner, by[0], by[1], moved);
    return 0;
}

// the scene buffer fill main+0x6bc520 (x0 the view's record: +0x10 passes, +0x18 their 0x480-byte entries, +0x40 view, +0x80 the view before)
int hos_sv_scene_history(Ctx *c) {
    const uint64_t rec = c->x[0];
    if (!sv_plausible(rec, 0x20)) return 0;
    const int n = (int)recomp_load32(c, rec + 0x10);
    const uint64_t e = recomp_load64(c, rec + 0x18);
    for (int i = 0; i < n && i < 16; i++) view_follow_scroll(c, e + (uint64_t)i * 0x480 + 0x80, e + (uint64_t)i * 0x480 + 0x40, "a pass's last view");
    return 0;
}

static int64_t nocut_until;
static int nocut_set;

static void scroll_nocut(Ctx *c, int64_t now, int start) {
    static int on = -1;
    if (on < 0) on = getenv("TRIFORCE_SURVIVORS_SCROLL_NOCUT") != NULL;
    if (!on) return;
    const uint64_t scene = scroll_scene_record(c, NULL);
    if (!scene) return;
    const uint32_t flags = (uint32_t)recomp_load32(c, scene + 0xc);
    if (start) {
        if (!(flags & 8)) recomp_store32(c, scene + 0xc, flags | 8), nocut_set = 1;
        nocut_until = now + 1000000000LL;
        hos_log("survivors: scroll: no cut for 1 s (scene %llx +0xc %x -> %x)", (unsigned long long)scene, flags, flags | 8);
    } else if (nocut_until && now > nocut_until) {
        if (nocut_set) recomp_store32(c, scene + 0xc, flags & ~8u);
        nocut_until = 0, nocut_set = 0;
    }
}

double survivors_scroll_line(void) { return survivors_map_scroll_tile() * 0.75; }

float survivors_scroll_tile(void) { return survivors_playing() && survivors_tiled_map && survivors_map_scroll_tile() > 0 ? (float)survivors_map_scroll_tile() : 0.0f; }

// host/oot_fov.c calls it in each update of the play camera, after the update built its view
void survivors_scroll_camera(Ctx *c, uint64_t controller) {
    scroll_controller = controller;
    static double seen[2];
    static int64_t until;
    static int scrolls, lines;
    const int64_t now = hos_now_ns();
    if (seen[0] != survivors_scrolled[0] || seen[1] != survivors_scrolled[1]) {
        seen[0] = survivors_scrolled[0], seen[1] = survivors_scrolled[1];
        if (scrolls++ < 6) until = now + 1000000000LL, lines = 0;
    }
    if (!sv_plausible(controller + 0xe8, 0xd8)) return;
    double eye[3];
    memcpy(eye, A64_PTR(controller + 0xe8), sizeof eye);
    {   // the game camera keeps its place behind Link through a scroll: the one-update overrides +0x180 eye and +0x198 look-at (wiki camera-view-render.md)
        static double off_eye[3], off_at[3], by_seen[2];
        static int have_off, hold_left;
        static int on = -1;
        if (on < 0) on = getenv("TRIFORCE_SURVIVORS_SCROLL_NO_CAMHOLD") == NULL;
        double at[3], link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
        memcpy(at, A64_PTR(controller + 0x110), sizeof at);
        const double by[2] = {survivors_scrolled[0] - by_seen[0], survivors_scrolled[1] - by_seen[1]};
        if (by[0] != 0 || by[1] != 0) by_seen[0] = survivors_scrolled[0], by_seen[1] = survivors_scrolled[1], hold_left = have_off ? 30 : 0;
        if (on && hold_left > 0) {
            static double last_link[3];
            if (by[0] != 0 || by[1] != 0) memcpy(last_link, link, sizeof link);
            if (fabs(link[0] - last_link[0]) > 20 || fabs(link[2] - last_link[2]) > 20) memcpy(link, last_link, sizeof link);   // (Link's actor one scroll behind for an update)
            memcpy(last_link, link, sizeof link);
            const double want_eye[3] = {link[0] + off_eye[0], link[1] + off_eye[1], link[2] + off_eye[2]};
            const double want_at[3] = {link[0] + off_at[0], link[1] + off_at[1], link[2] + off_at[2]};
            const double miss = fabs(eye[0] - want_eye[0]) + fabs(eye[2] - want_eye[2]);
            if (miss > 1.0) {
                memcpy(A64_PTR(controller + 0x180), want_eye, sizeof want_eye);
                memcpy(A64_PTR(controller + 0x198), want_at, sizeof want_at);
                hold_left--;
                if (lines < 40) hos_log("survivors: scroll camera hold: eye %.1f %.1f %.1f is %.1f m off; override %.1f %.1f %.1f", eye[0], eye[1], eye[2], miss,
                                        want_eye[0], want_eye[1], want_eye[2]);
            } else hold_left = 0;
        } else if (!(link[0] == 0 && link[1] == 0 && link[2] == 0) && fabs(eye[0] - link[0]) < 30 && fabs(eye[2] - link[2]) < 30) {
            for (int i = 0; i < 3; i++) off_eye[i] = eye[i] - link[i], off_at[i] = at[i] - link[i];
            have_off = 1;
        }
    }
    {   // TRIFORCE_SURVIVORS_CAMJUMP=1: once Link passes x 176 before any scroll, the camera alone goes one tile to -x for 1 s
        static int on = -1, done;
        static int64_t jump_until;
        static double off_e[3], off_a[3];
        if (on < 0) on = getenv("TRIFORCE_SURVIVORS_CAMJUMP") != NULL;
        const double tile = survivors_map_scroll_tile();
        if (on && !done && tile > 0 && survivors_scrolled[0] == 0 && survivors_link_pos[0] > 176) {
            for (int i = 0; i < 3; i++)
                off_e[i] = ((const double *)A64_PTR(controller + 0xe8))[i] - survivors_link_pos[i],
                off_a[i] = ((const double *)A64_PTR(controller + 0x110))[i] - survivors_link_pos[i];
            done = 1, jump_until = now + 1000000000LL;
            hos_log("survivors: camera jump test: the camera alone goes %.0f m to -x for 1 s (eye offset %.1f %.1f %.1f)", tile, off_e[0], off_e[1], off_e[2]);
        }
        if (jump_until && now < jump_until) {
            double e[3], a[3];
            for (int i = 0; i < 3; i++) e[i] = survivors_link_pos[i] + off_e[i], a[i] = survivors_link_pos[i] + off_a[i];
            e[0] -= tile, a[0] -= tile;
            memcpy(A64_PTR(controller + 0x180), e, sizeof e);
            memcpy(A64_PTR(controller + 0x198), a, sizeof a);
            static int told;
            const uint64_t vs = recomp_load64(c, controller + 0x18), v = vs ? recomp_load64(c, vs + 8) : 0;
            if (told++ < 12 && v && sv_plausible(v + 0x60, 24)) {
                const double *ge = (const double *)A64_PTR(controller + 0xe8), *gv = (const double *)A64_PTR(v + 0x60);
                hos_log("survivors: camera jump test %d: asked %.1f %.1f %.1f, the game camera's eye %.1f %.1f %.1f, its view's %.1f %.1f %.1f", told,
                        e[0], e[1], e[2], ge[0], ge[1], ge[2], gv[0], gv[1], gv[2]);
            }
        } else if (jump_until) {
            jump_until = 0;
            hos_log("survivors: camera jump test: the camera goes back");
        }
    }
    const uint64_t views = recomp_load64(c, controller + 0x18), view = views ? recomp_load64(c, views + 8) : 0;
    if (now <= until && lines < 40 && view && sv_plausible(view + 0x60, 24)) {
        double drawn[3];
        memcpy(drawn, A64_PTR(view + 0x60), sizeof drawn);
        uint64_t rec = 0;
        const uint64_t scene = scroll_scene_record(c, &rec);
        hos_log("survivors: scroll camera %d.%02d: the game camera's eye %.1f %.1f %.1f, its view's %.1f %.1f %.1f, Link %.1f %.1f %.1f; "
                "record +0x7338 %x, scene +0x12 %x +0xc %x",
                scrolls, lines++, eye[0], eye[1], eye[2], drawn[0], drawn[1], drawn[2], survivors_link_pos[0], survivors_link_pos[1],
                survivors_link_pos[2], rec ? (unsigned)recomp_load16(c, rec + 0x7338) : 0xffffu, scene ? (unsigned)recomp_load16(c, scene + 0x12) : 0xffffu,
                scene ? (unsigned)recomp_load32(c, scene + 0xc) : 0xffffffffu);
    }
}

#define DEST_ACTORS 1024
#define DEST_RADIUS 60.0f   // metres round Link's place after a scroll

static struct { uint64_t actor; char name[48]; } dest_seen[DEST_ACTORS];
static int dest_n, dest_step, dest_scrolls;
static int64_t dest_at;
static float dest_where[3];

static int64_t bake_scroll_at;
extern int64_t hos_fs_window_from, hos_fs_window_until;

// main+0x825540, x0 the bake scene: its setup, which names the Bake/Scene, Bake/Probe and Bake/Light files. Answers 0.
int hos_sv_bake_setup(Ctx *c) {
    static int calls;
    const int64_t now = hos_now_ns();
    if (calls++ < 40)
        hos_log("survivors: bake setup call %d (+%.0f ms after the last scroll): x0 %llx x1 %llx, from %llx", calls,
                bake_scroll_at ? (now - bake_scroll_at) / 1e6 : -1.0, (unsigned long long)c->x[0], (unsigned long long)c->x[1],
                (unsigned long long)c->x[30]);
    return 0;
}

#define BAKE_WORDS 0x120   // u32 words of the bake scene kept a frame (0x480 bytes)
#define BAKE_BEFORE 4
#define BAKE_FRAMES 24
static uint32_t bake_ring[BAKE_BEFORE][BAKE_WORDS], bake_snap[BAKE_FRAMES][BAKE_WORDS];
static int bake_ring_n, bake_snaps = -1, bake_dumps;
static int64_t bake_snap_for;

static void bake_record(Ctx *c, uint64_t b) {
    uint32_t now[BAKE_WORDS];
    for (int i = 0; i < BAKE_WORDS; i++) now[i] = (uint32_t)recomp_load32(c, b + 4 * i);
    if (bake_snaps < 0 && bake_scroll_at && bake_scroll_at != bake_snap_for && bake_dumps < 2 && bake_ring_n >= BAKE_BEFORE) {
        bake_snap_for = bake_scroll_at;
        for (int k = 0; k < BAKE_BEFORE; k++) memcpy(bake_snap[k], bake_ring[(bake_ring_n + k) % BAKE_BEFORE], sizeof now);
        bake_snaps = BAKE_BEFORE;
    }
    if (bake_snaps < 0) {
        memcpy(bake_ring[bake_ring_n++ % BAKE_BEFORE], now, sizeof now);
        return;
    }
    memcpy(bake_snap[bake_snaps++], now, sizeof now);
    if (bake_snaps < BAKE_FRAMES) return;
    int lines = 0;
    for (int i = 0; i < BAKE_WORDS && lines < 80; i++) {
        int differs = 0;
        for (int k = 1; k < BAKE_FRAMES; k++) differs |= bake_snap[k][i] != bake_snap[0][i];
        if (!differs) continue;
        char line[400];
        int len = snprintf(line, sizeof line, "survivors: bake diff %d +0x%03x:", bake_dumps, 4 * i);
        for (int k = 0; k < BAKE_FRAMES && len < (int)sizeof line - 12; k++)
            len += snprintf(line + len, sizeof line - len, "%s%x", k == BAKE_BEFORE ? " | " : " ", bake_snap[k][i]);
        hos_log("%s", line);
        lines++;
    }
    hos_log("survivors: bake diff %d: %d of %d words changed over %d frames (%d before the scroll)", bake_dumps, lines, BAKE_WORDS,
            BAKE_FRAMES, BAKE_BEFORE);
    bake_snaps = -1, bake_dumps++, bake_ring_n = 0;
}

// main+0x81fba0, x0 the bake scene: its light-map cell choice, once a frame. Answers 0.
int hos_sv_bake_stream(Ctx *c) {
    static int last[4], calls;
    static int64_t was_at;
    const uint64_t b = c->x[0];
    if (sv_plausible(b, 4 * BAKE_WORDS)) bake_record(c, b);
    if (!bake_scroll_at || !sv_plausible(b, 0x2c0)) return 0;
    if (bake_scroll_at != was_at) was_at = bake_scroll_at, calls = 0;
    if (calls >= 4) return 0;
    const int64_t now = hos_now_ns();
    int v[4];
    for (int i = 0; i < 4; i++) v[i] = (int)recomp_load32(c, b + 0x2a4 + 4 * i);
    hos_log("survivors: bake stream %d (+%.0f ms): mode %d blocks %d %d far %d %d (%s) ready %d busy %d cur %llx next %llx",
            calls, (now - bake_scroll_at) / 1e6, (int)recomp_load32(c, b + 0x2a0), v[0], v[1], v[2], v[3],
            memcmp(v, last, sizeof v) ? "changed" : "same", (int)recomp_load8(c, b + 0x2b4), (int)recomp_load8(c, b + 0x2b6),
            (unsigned long long)recomp_load64(c, b + 0x130), (unsigned long long)recomp_load64(c, b + 0x138));
    memcpy(last, v, sizeof v);
    calls++;
    return 0;
}

#define FADE_WINDOW_NS 1500000000ll   // after a scroll

// Object shape+0x18 fades in by byte +0x9e (alpha 0.1 a step); 0xff is the game's "shown"
static void fade_step(Ctx *c, uint64_t shape, int which) {
    static int lines, kept;
    if (!bake_scroll_at || !sv_plausible(shape, 0x90)) return;
    const int64_t now = hos_now_ns();
    if (now < bake_scroll_at || now - bake_scroll_at > FADE_WINDOW_NS) return;
    const uint64_t o = recomp_load64(c, shape + 0x18);
    if (!sv_plausible(o, 0xa0)) return;
    const uint32_t k = recomp_load8(c, o + 0x9e), f = recomp_load32(c, o + 0x98);
    if (lines < 24) {
        float at[3];
        memcpy(at, A64_PTR(o + 0x18), sizeof at);
        hos_log("survivors: %+.1f ms fade step %c: object %llx counter %u flags %x shape +0x86 %x at %.1f %.1f %.1f", (now - bake_scroll_at) / 1e6,
                which ? 'b' : 'a', (unsigned long long)o, k, f, recomp_load16(c, shape + 0x86), at[0], at[1], at[2]);
        lines++;
    }
    if (k >= 10 || (f & 0x800f83) != 0x800) return;
    const char *keep = getenv("TRIFORCE_SURVIVORS_SCROLL_FADE");
    if (keep && *keep == '1') return;
    recomp_store8(c, o + 0x9e, 0xff);
    const uint64_t rec = recomp_load64(c, o + 0x68);
    if (sv_plausible(rec, 0x40)) recomp_store32(c, rec + 0x3c, recomp_load32(c, rec + 0x3c) | 0xff);
    if (kept++ < 4) hos_log("survivors: fade step: object %llx set shown (counter was %u)", (unsigned long long)o, k);
}

// main+0x8c0c0, x1 {kind, ..., shape at +0x10}
int hos_sv_fade_step(Ctx *c) {
    if (sv_plausible(c->x[1], 0x18) && recomp_load32(c, c->x[1]) == 1) fade_step(c, recomp_load64(c, c->x[1] + 0x10), 0);
    return 0;
}

// main+0x3ae9ff0, x1 the shape
int hos_sv_fade_step2(Ctx *c) {
    fade_step(c, c->x[1], 1);
    return 0;
}

static void dest_names(Ctx *c, uint64_t a, char out[48]) {
    if (!sv_actor_name(c, a, out)) snprintf(out, 48, "(no name)");
}

static void dest_start(Ctx *c, const float to[3], int64_t now) {
    if (dest_scrolls++ >= 3) return;
    uint64_t got[DEST_ACTORS];
    memcpy(dest_where, to, sizeof dest_where);
    dest_n = survivors_actors_named(c, "", to, DEST_RADIUS, got, DEST_ACTORS);
    int land = 0;
    for (int i = 0; i < dest_n; i++) {
        dest_seen[i].actor = got[i];
        dest_names(c, got[i], dest_seen[i].name);
        land += !strncmp(dest_seen[i].name, "Land_", 5);
    }
    dest_at = now, dest_step = 0;
    hos_log("survivors: scroll actors: at the scroll, %d actors within %.0f m of Link's new place (%d Land_)", dest_n, DEST_RADIUS, land);
}

static void dest_check(Ctx *c, int64_t now) {
    static const int64_t at_ms[] = {100, 500, 1000, 2000};
    if (!dest_at || dest_step >= 4 || now < dest_at + at_ms[dest_step] * 1000000LL) return;
    uint64_t got[DEST_ACTORS];
    const int n = survivors_actors_named(c, "", dest_where, DEST_RADIUS, got, DEST_ACTORS);
    int kept = 0, fresh = 0, fresh_land = 0;
    char line[900];
    int len = 0;
    line[0] = 0;
    for (int i = 0; i < n; i++) {
        int was = 0;
        for (int k = 0; k < dest_n && !was; k++) was = dest_seen[k].actor == got[i];
        if (was) {
            kept++;
            continue;
        }
        char name[48];
        dest_names(c, got[i], name);
        fresh++, fresh_land += !strncmp(name, "Land_", 5);
        if (len < (int)sizeof line - 60) len += snprintf(line + len, sizeof line - len, "%s%s", len ? ", " : "", name);
    }
    hos_log("survivors: scroll actors +%lld ms: %d within %.0f m: %d were there at the scroll, %d gone, %d new (%d Land_): %s",
            (long long)at_ms[dest_step], n, DEST_RADIUS, kept, dest_n - kept, fresh, fresh_land, line);
    if (++dest_step >= 4) dest_at = 0;
}

// **Ghidra 0x7004c7f3e0: 7 view points x 2 buffers, 12 bytes each from +0x10 (x NaN: none), buffer bits at +0xb8
static uint64_t view_object(Ctx *c) {
    const uint64_t a = recomp_load64(c, 0x84c9f3e0ull);
    if (!sv_plausible(a, 8)) return 0;
    const uint64_t b = recomp_load64(c, a);
    if (!sv_plausible(b, 8)) return 0;
    const uint64_t v = recomp_load64(c, b);
    return sv_plausible(v, 0xc0) ? v : 0;
}

#define PRELOAD_FROM 120.0f   // metres from the centre

#define PROBE_MOST 1024   // blocks in a probe map

// Loader of the map's requests (main+0x822310's x0): +0x48 free slot list, +0x58 slots, +0xe8 queue (32-byte entries), +0xf0 room, +0xf4 count
static void probe_pool_log(Ctx *c, uint64_t level_obj, const char *when) {
    const uint64_t o = recomp_load64(c, level_obj + 0x18);
    const uint64_t q = sv_plausible(o, 0x18) ? recomp_load64(c, o + 0x10) : 0;
    if (!sv_plausible(q, 0xf8)) return;
    int free_slots = 0;
    for (uint64_t f = recomp_load64(c, q + 0x48); f && free_slots < 4096 && sv_plausible(f, 8); f = recomp_load64(c, f)) free_slots++;
    hos_log("survivors: probe loader %s: %d slots, %d free; %d requests waiting, room %d", when, (int)recomp_load32(c, q + 0x58), free_slots,
            (int)recomp_load32(c, q + 0xf4), (int)recomp_load32(c, q + 0xf0));
}

// main+0x3ab56f0 fills the map by the camera's block; in the arena every block gets the finest level when all its files fit the slots
int hos_sv_probe_want(Ctx *c) {
    static int on = -1, told;
    static int64_t scroll_seen;
    if (on < 0) on = !(getenv("TRIFORCE_SURVIVORS_SCROLL_PROBES") && *getenv("TRIFORCE_SURVIVORS_SCROLL_PROBES") == '0');
    const uint64_t map = c->x[1];
    if (!on || !hos_survivors_arena() || !survivors_tiled_map || !sv_plausible(map, 0x40)) return 0;
    if (bake_scroll_at != scroll_seen && told < 16) scroll_seen = bake_scroll_at, told++, probe_pool_log(c, c->x[0], "after a scroll");
    const uint64_t meta = recomp_load64(c, map + 8), o = recomp_load64(c, c->x[0] + 0x18);
    const uint64_t q = sv_plausible(o, 0x18) ? recomp_load64(c, o + 0x10) : 0;
    if (!sv_plausible(meta, 8) || !sv_plausible(q, 0x60)) return 0;
    const int levels = (int)recomp_load32(c, meta + 4), slots = (int)recomp_load32(c, q + 0x58);
    const uint32_t count = recomp_load32(c, map + 0x10);
    const uint64_t arr = recomp_load64(c, map + 0x18);
    if (levels < 2 || count == 0 || count > PROBE_MOST || !sv_plausible(arr, count * 4) || (int64_t)count * (levels - 1) > slots) return 0;
    int32_t *want = (int32_t *)A64_PTR(arr);
    int finer = 0;
    for (uint32_t i = 0; i < count; i++)
        if (want[i] > 0) want[i] = 0, finer++;
    if (finer && told < 16) {
        told++, hos_log("survivors: probe blocks: %d of %u set to the finest level (%d levels, %d slots)", finer, count, levels, slots);
        probe_pool_log(c, c->x[0], "then");
    }
    return 0;
}

// Points 2 (x), 3 (z), 4 (both) at Link one scroll on; the view test main+0x2c2e4b0 skips point 1. TRIFORCE_SURVIVORS_SCROLL_PRELOAD=0: off
static void view_preload(Ctx *c, uint64_t actor) {
    static int on = -1, told;
    static int wrote[3];
    static uint64_t wrote_in;
    static uint8_t saved[3][24];
    if (on < 0) on = !(getenv("TRIFORCE_SURVIVORS_SCROLL_PRELOAD") && *getenv("TRIFORCE_SURVIVORS_SCROLL_PRELOAD") == '0');
    const uint64_t v = view_object(c);
    if (!v || !actor) return;
    if (v != wrote_in) memset(wrote, 0, sizeof wrote), wrote_in = v;
    float pos[3];
    memcpy(pos, A64_PTR(actor + 0x31c), sizeof pos);
    const double tile = survivors_map_scroll_tile();
    const int live = on && tile > 0 && hos_survivors_arena() && survivors_tiled_map;
    float by[3] = {0, 0, 0};
    for (int k = 0; k < 3; k += 2)
        if (live && fabsf(pos[k]) > PRELOAD_FROM) by[k] = -(float)tile * (pos[k] > 0 ? 1.0f : -1.0f);
    const float want[3][2] = {{by[0], 0}, {0, by[2]}, {by[0] && by[2] ? by[0] : 0, by[0] && by[2] ? by[2] : 0}};
    for (int i = 0; i < 3; i++) {
        const uint64_t at = v + 0x10 + 0x18 * (i + 2);
        if (want[i][0] || want[i][1]) {
            const float dest[3] = {pos[0] + want[i][0], pos[1], pos[2] + want[i][1]};
            if (!wrote[i]) memcpy(saved[i], A64_PTR(at), sizeof saved[i]);
            for (int b = 0; b < 2; b++) memcpy(A64_PTR(at + 0xc * b), dest, sizeof dest);
            if (!wrote[i] && told < 12)
                told++, hos_log("survivors: view point %d at %.1f %.1f (Link %.1f %.1f; was x %.1f)", i + 2, dest[0], dest[2], pos[0], pos[2],
                                *(const float *)saved[i]);
            wrote[i] = 1;
        } else if (wrote[i]) {
            memcpy(A64_PTR(at), saved[i], sizeof saved[i]);
            wrote[i] = 0;
        }
    }
}

// a new cell for view point 6 makes the traverser list the map's static objects again from their records (~0.1 s); one trav after many record writes can leave some undrawn (run 2026-12-19)
static volatile int kick_asked;
void survivors_view_kick(void) { kick_asked = 1; }
static void view_kick_tick(Ctx *c) {
    static int left, phases, side;
    static uint64_t kicked;
    static uint8_t saved[24];
    const uint64_t v = view_object(c);
    if (!v) return;
    const uint64_t at = v + 0x10 + 0x18 * 6;
    if (phases && v != kicked) phases = 0, left = 0;
    if (__atomic_exchange_n(&kick_asked, 0, __ATOMIC_SEQ_CST)) {
        if (!phases) memcpy(saved, A64_PTR(at), sizeof saved), kicked = v, left = 0;
        phases = 3;
    }
    if (!phases) return;
    if (left > 0) {
        left--;
        return;
    }
    if (--phases == 0) {
        memcpy(A64_PTR(at), saved, sizeof saved);
        return;
    }
    side ^= 1;
    const float off_map[3] = {side ? 100000.0f : 90000.0f, 0, 100000.0f};
    for (int b = 0; b < 2; b++) memcpy(A64_PTR(at + 0xc * b), off_map, sizeof off_map);
    left = 10;   // updates, over the traverser's 6 frames between travs
}

// Link's controller takes the scroll one update late: the others and the scroll's count wait for this frame's view, then all are there together
static struct { int on; float from[3], by[3]; int64_t since; } scroll_pending;

// camera 0's view object (the camera manager *(*(main+0x4c86bc0)): count +0x20, array +0x28; the view at camera +0x78), as oot_gameplay_view in host/hos_main.c
static uint64_t scroll_gameplay_view(Ctx *c) {
    extern const uint64_t hos_main_base;
    const uint64_t singleton = recomp_load64(c, hos_main_base + 0x4c86bc0), manager = singleton ? recomp_load64(c, singleton) : 0;
    const uint64_t cameras = manager && recomp_load32(c, manager + 0x20) ? recomp_load64(c, manager + 0x28) : 0;
    const uint64_t camera = cameras ? recomp_load64(c, cameras) : 0;
    return camera ? recomp_load64(c, camera + 0x78) : 0;
}

extern volatile int64_t hos_present_count;

// the floor fog's fluid step main+0x46b8a0 (x0 the fluid object: flags +0x8, views +0x78, their 0x1600-byte records +0x80; the view index is the byte at x2+8). A record keeps its centre: floats +0x15d4 and +0x15dc, whole metres +0x15c8 and +0x15d0 (the step before: +0x15f0, +0x15f8), the window's corner +0x15e0 and +0x15e4
int hos_sv_fluid_history(Ctx *c) {
    static int on = -1, say = -1, told, calls;
    if (on < 0) {
        const char *all = getenv("TRIFORCE_SURVIVORS_SCROLL_HISTORY"), *own = getenv("TRIFORCE_SURVIVORS_SCROLL_FLUID_KEEP");
        on = !(all && *all == '0') && !(own && *own == '0'), say = getenv("TRIFORCE_SURVIVORS_SCROLL_FLUID") != NULL;
    }
    const double tile = survivors_map_scroll_tile();
    const uint64_t fluid = c->x[0], src = c->x[2];
    if (tile <= 0 || !hos_survivors_arena() || !survivors_tiled_map || !sv_plausible(fluid, 0x90) || !sv_plausible(src + 8, 1)) return 0;
    const uint32_t views = (uint32_t)recomp_load32(c, fluid + 0x78), index = recomp_load8(c, src + 8);
    const uint64_t rec = recomp_load64(c, fluid + 0x80) + (index < views ? index : 0) * 0x1600ULL, view = scroll_gameplay_view(c);
    if (!sv_plausible(rec + 0x15c8, 0x34) || !sv_plausible(view + 0x38, 24)) return 0;
    float eye[6], kept[3];
    memcpy(eye, A64_PTR(view + 0x38), sizeof eye), memcpy(kept, A64_PTR(rec + 0x15d4), sizeof kept);
    const float d[3] = {eye[3] - eye[0], eye[4] - eye[1], eye[5] - eye[2]}, len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    const float lead = (recomp_load32(c, fluid + 8) & 0x800000 ? 28.0f : 12.0f) / (len > 1e-4f ? len : 1e30f);   // metres ahead of the eye
    const float dx = eye[0] + lead * d[0] - kept[0], dz = eye[2] + lead * d[2] - kept[2];
    if (say && calls++ % 400 == 200)
        hos_log("survivors: fluid centre: from the view %.3f %.3f, kept %.3f %.3f, window corner %d %d", eye[0] + lead * d[0], eye[2] + lead * d[2], kept[0], kept[2],
                (int)recomp_load32(c, rec + 0x15e0), (int)recomp_load32(c, rec + 0x15e4));
    if (!(fabsf(dx) < 1e6f && fabsf(dz) < 1e6f)) return 0;
    const float by[2] = {(float)(tile * round(dx / tile)), (float)(tile * round(dz / tile))};
    if ((by[0] == 0 && by[1] == 0) || !(fabsf(dx - by[0]) <= 20 && fabsf(dz - by[1]) <= 20) || by[0] != roundf(by[0]) || by[1] != roundf(by[1])) return 0;
    if (told++ < 16)
        hos_log("survivors: scroll: the floor fog's centre in record %llx (kept %.1f %.1f, corner %d %d) %s %.0f %.0f m with the map, present %lld", (unsigned long long)rec, kept[0],
                kept[2], (int)recomp_load32(c, rec + 0x15e0), (int)recomp_load32(c, rec + 0x15e4), on ? "moved" : "is not moved (switched off)", by[0], by[1],
                (long long)hos_present_count);
    if (!on) return 0;
    kept[0] += by[0], kept[2] += by[1];
    memcpy(A64_PTR(rec + 0x15d4), kept, sizeof kept);
    static const uint16_t at[2][3] = {{0x15c8, 0x15e0, 0x15f0}, {0x15d0, 0x15e4, 0x15f8}};
    for (int axis = 0; axis < 2; axis++)
        for (int k = 0; k < 3; k++) {
            int32_t v;
            memcpy(&v, A64_PTR(rec + at[axis][k]), 4);
            v += (int32_t)by[axis];
            memcpy(A64_PTR(rec + at[axis][k]), &v, 4);
        }
    return 0;
}

// TRIFORCE_SURVIVORS_SCROLL_FINDSIM=<skip>: every 0x210-byte camera block whose place is whole metres near the view's eye (the floor fog's own camera); HOS_WATCH's file gets 4 of them: the ones a pointer leads to, then the others from index <skip>
static void scroll_find_sim(Ctx *c) {
#ifdef _WIN32
    const uint64_t view = scroll_gameplay_view(c);
    if (!sv_plausible(view + 0x38, 12)) return;
    float eye[3];
    memcpy(eye, A64_PTR(view + 0x38), sizeof eye);
    const int skip = atoi(getenv("TRIFORCE_SURVIVORS_SCROLL_FINDSIM"));
    static uint8_t buf[(1 << 20) + 0x400];
    uint64_t found[4], all[80], lo = ~0ULL, hi = 0;
    uint8_t pointed[80] = {0};
    int hits = 0, kept = 0, whole = 0, part = 0, pointers = 0;
    uint64_t scanned = 0;
    const int64_t t0 = hos_now_ns();
    for (uint64_t a = HOS_HEAP_BASE; a < HOS_SPACE_END && hits < 80;) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(A64_PTR(a), &mbi, sizeof mbi)) break;
        const uint64_t end = (uint64_t)((uint8_t *)mbi.BaseAddress - (uint8_t *)A64_PTR(0)) + mbi.RegionSize;
        if (mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
            for (uint64_t at = a; at < end && hits < 80; at += 1 << 20) {
                const size_t want = (size_t)(end - at < sizeof buf ? end - at : sizeof buf);
                SIZE_T got = 0;
                if (!ReadProcessMemory(GetCurrentProcess(), A64_PTR(at), buf, want, &got) || got < 0x210) continue;
                scanned += got < (1 << 20) ? got : (1 << 20);
                for (size_t i = 0; i + 0x210 <= got && i < (1 << 20); i += 4) {
                    float v, w[3];
                    memcpy(&v, buf + i, 4);
                    if (v == 0 || v != floorf(v) || fabsf(v - eye[0]) > 40) continue;
                    whole++;
                    memcpy(&w[0], buf + i + 0x70, 4), memcpy(&w[1], buf + i + 0x130, 4), memcpy(&w[2], buf + i + 0x1b0, 4);
                    const int same = (fabsf(w[0] + v) < 0.01f) + (fabsf(w[1] - v) < 0.01f) + (fabsf(w[2] - v) < 0.01f);
                    if (!same) continue;
                    if (part++ < 30)
                        hos_log("survivors: find sim: part match at %llx: +0x00 %.4f, +0x70 %.4f, +0x130 %.4f, +0x1b0 %.4f", (unsigned long long)(at + i), v, w[0], w[1], w[2]);
                    if (same < 3) continue;
                    uint64_t serial;
                    memcpy(&serial, buf + i + 0x200, 8);
                    all[hits] = at + i, lo = at + i < lo ? at + i : lo, hi = at + i > hi ? at + i : hi;
                    hos_log("survivors: find sim %d: block at %llx, place x %.0f, serial %016llx", hits, (unsigned long long)(at + i), v, (unsigned long long)serial);
                    hits++;
                }
            }
        a = end > a ? end : a + 0x1000;
    }
    for (uint64_t a = HOS_HEAP_BASE; hits && a < HOS_SPACE_END;) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(A64_PTR(a), &mbi, sizeof mbi)) break;
        const uint64_t end = (uint64_t)((uint8_t *)mbi.BaseAddress - (uint8_t *)A64_PTR(0)) + mbi.RegionSize;
        if (mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
            for (uint64_t at = a; at < end; at += 1 << 20) {
                const size_t want = (size_t)(end - at < (1 << 20) ? end - at : (1 << 20));
                SIZE_T got = 0;
                if (!ReadProcessMemory(GetCurrentProcess(), A64_PTR(at), buf, want, &got)) continue;
                for (size_t i = 0; i + 8 <= got; i += 8) {
                    uint64_t p;
                    memcpy(&p, buf + i, 8);
                    if (p < lo || p > hi) continue;
                    for (int k = 0; k < hits; k++)
                        if (all[k] == p) {
                            pointed[k] = 1;
                            if (pointers++ < 40) hos_log("survivors: find sim: block %d is pointed to from %llx", k, (unsigned long long)(at + i));
                        }
                }
            }
        a = end > a ? end : a + 0x1000;
    }
    for (int k = 0; k < hits && kept < 4; k++)
        if (pointed[k]) found[kept++] = all[k];
    for (int k = skip; k < hits && kept < 4; k++)
        if (!pointed[k]) found[kept++] = all[k];
    for (int k = 0; k < kept; k++) hos_log("survivors: find sim: watched %llx", (unsigned long long)found[k]);
    hos_log("survivors: find sim: %d found near eye x %.1f in %llu MB (%d whole numbers near it, %d part matches, %d pointers to them), %.0f ms", hits, eye[0],
            (unsigned long long)(scanned >> 20), whole, part, pointers, (hos_now_ns() - t0) / 1e6);
    const char *file = getenv("HOS_WATCH");
    char tmp[600];
    FILE *f = kept && file && *file && snprintf(tmp, sizeof tmp, "%s.tmp", file) > 0 ? fopen(tmp, "w") : NULL;
    for (int k = 0; f && k < kept; k++) fprintf(f, "%llx\n", (unsigned long long)found[k]);
    if (f) fclose(f), rename(tmp, file);
#else
    (void)c;
#endif
}

// TRIFORCE_SURVIVORS_SCROLL_FLUID=1: the floor fog's fluid object *(*(main+0x4e3e258)+0x1e8)+0xb68) (views +0x78, their 0x1600-byte records +0x80): its whole-metre words near the eye (HOS_WATCH's file gets 4) at the 150th call, and the words that change in the 4 calls from a scroll
static void scroll_fluid_log(Ctx *c, int calls) {
    enum { OBJ = 0x2900 / 4, REC = 0x1600 / 4, ALL = OBJ + REC };
    static uint32_t was[ALL], now[ALL];
    static double seen[2];
    static int left, have;
    extern const uint64_t hos_main_base;
    const uint64_t top = recomp_load64(c, hos_main_base + 0x4e3e258), mid = sv_plausible(top + 0x1e8, 8) ? recomp_load64(c, top + 0x1e8) : 0;
    const uint64_t fluid = sv_plausible(mid + 0xb68, 8) ? recomp_load64(c, mid + 0xb68) : 0;
    if (!sv_plausible(fluid, OBJ * 4)) {
        if (calls == 150) hos_log("survivors: fluid: no object (top %llx, middle %llx, fluid %llx)", (unsigned long long)top, (unsigned long long)mid, (unsigned long long)fluid);
        return;
    }
    const uint64_t rec = recomp_load64(c, fluid + 0x80);
    const int views = (int)recomp_load32(c, fluid + 0x78), has_rec = views > 0 && sv_plausible(rec, REC * 4);
    memcpy(now, A64_PTR(fluid), OBJ * 4);
    if (has_rec) memcpy(now + OBJ, A64_PTR(rec), REC * 4);
    else memset(now + OBJ, 0, REC * 4);
    if (calls == 150) {
        const uint64_t view = scroll_gameplay_view(c);
        const float eye = sv_plausible(view + 0x38, 4) ? oot_load_float(c, view + 0x38) : 0;
        uint64_t watch[4];
        int n = 0, told = 0;
        hos_log("survivors: fluid: object %llx, flags %08x, %d views, records %llx, +0x88 %u, +0x8c %u, eye x %.2f", (unsigned long long)fluid, now[2], views,
                (unsigned long long)rec, now[0x88 / 4], now[0x8c / 4], eye);
        for (int i = 0; i < ALL; i++) {
            float v;
            memcpy(&v, &now[i], 4);
            const float a = v * 32 + 16, b = v * 16 + 8;
            const char *kind = v != 0 && v == floorf(v) && fabsf(v - eye) <= 3 ? "whole metres" : fabsf(a - roundf(a)) < 1e-3f && fabsf(a - eye) <= 3 ? "32 m window" :
                               fabsf(b - roundf(b)) < 1e-3f && fabsf(b - eye) <= 3 ? "16 m window" : NULL;
            if (!kind || told++ >= 60) continue;
            const uint64_t at = i < OBJ ? fluid + 4 * (uint64_t)i : rec + 4 * (uint64_t)(i - OBJ);
            if (n < 4) watch[n++] = at;
            hos_log("survivors: fluid: %s +0x%x = %g (%s)%s", i < OBJ ? "object" : "record", (i < OBJ ? i : i - OBJ) * 4, v, kind, n <= 4 && watch[n - 1] == at ? ", watched" : "");
        }
        const char *file = getenv("HOS_WATCH");
        char tmp[600];
        FILE *f = n && file && *file && snprintf(tmp, sizeof tmp, "%s.tmp", file) > 0 ? fopen(tmp, "w") : NULL;
        for (int k = 0; f && k < n; k++) fprintf(f, "%llx\n", (unsigned long long)watch[k]);
        if (f) fclose(f), rename(tmp, file);
    }
    if (seen[0] != survivors_scrolled[0] || seen[1] != survivors_scrolled[1]) seen[0] = survivors_scrolled[0], seen[1] = survivors_scrolled[1], left = 4;
    if (left > 0 && have) {
        char line[1900];
        int len = 0, words = 0;
        for (int i = 0; i < ALL && words < 160; i++) {
            if (now[i] == was[i]) continue;
            float f[2];
            memcpy(&f[0], &was[i], 4), memcpy(&f[1], &now[i], 4);
            const int plain = (!was[i] || (was[i] & 0x7f800000 && fabsf(f[0]) > 1e-6f && fabsf(f[0]) < 1e7f)) && (!now[i] || (now[i] & 0x7f800000 && fabsf(f[1]) > 1e-6f && fabsf(f[1]) < 1e7f));
            len += plain ? snprintf(line + len, sizeof line - len, " %s+0x%x %g>%g", i < OBJ ? "o" : "r", (i < OBJ ? i : i - OBJ) * 4, f[0], f[1])
                         : snprintf(line + len, sizeof line - len, " %s+0x%x %08x>%08x", i < OBJ ? "o" : "r", (i < OBJ ? i : i - OBJ) * 4, was[i], now[i]);
            words++;
            if (len > 800) hos_log("survivors: fluid diff, present %lld, call %d from the scroll:%s", (long long)hos_present_count, 4 - left, line), len = 0;
        }
        if (len || !words) hos_log("survivors: fluid diff, present %lld, call %d from the scroll:%s (%d words)", (long long)hos_present_count, 4 - left, len ? line : "", words);
        left--;
    }
    memcpy(was, now, sizeof was), have = 1;
}

// the camera effect control's update main+0x2658f80 (x0 the control): its 150th call asks the diagnostics' data watches
int hos_sv_fog_control(Ctx *c) {
    static int calls, fluid = -1;
    calls++;
    if (fluid < 0) fluid = getenv("TRIFORCE_SURVIVORS_SCROLL_FLUID") != NULL;
    if (fluid) scroll_fluid_log(c, calls);
    if (calls == 150) {   // TRIFORCE_SURVIVORS_FOG_WATCH=<hex offset>,...: HOS_WATCH's file gets those words of the control (x0)
        const char *offs = getenv("TRIFORCE_SURVIVORS_FOG_WATCH"), *file = getenv("HOS_WATCH");
        char tmp[600];
        FILE *f = NULL;
        if (offs && file && *file && snprintf(tmp, sizeof tmp, "%s.tmp", file) > 0) f = fopen(tmp, "w");
        for (const char *q = offs; f && q && *q;) {
            char *end;
            const unsigned long long off = strtoull(q, &end, 16);
            if (end == q) break;
            fprintf(f, "%llx\n", (unsigned long long)c->x[0] + off);
            q = *end ? end + 1 : end;
        }
        if (f) fclose(f), rename(tmp, file), hos_log("survivors: fog control %llx: data watch asked (%s)", (unsigned long long)c->x[0], offs);
    }
    if (calls == 150 && getenv("TRIFORCE_SURVIVORS_SCROLL_FINDSIM")) scroll_find_sim(c);
    return 0;
}

static int scroll_nodes_later = -1;
static void scroll_nodes_log(Ctx *c, const float at[3], const char *when);

static void scroll_rest(Ctx *c, const float pos[3], const float by[3], int64_t now) {
    const float to[3] = {pos[0] + by[0], pos[1], pos[2] + by[2]};
    dest_start(c, to, now);
    bake_scroll_at = now;
    hos_fs_window_from = now, hos_fs_window_until = now + 3000000000LL;
    if (scroll_near_told < 3) {
        uint64_t got[SCROLL_SEEN];
        scroll_near_told++;
        scroll_near_n = survivors_actors_named(c, "", pos, SCROLL_RADIUS, got, SCROLL_SEEN);
        for (int i = 0; i < scroll_near_n; i++) {
            scroll_near[i].actor = got[i];
            if (!sv_actor_name(c, got[i], scroll_near[i].name)) snprintf(scroll_near[i].name, sizeof scroll_near[i].name, "(no name)");
        }
        memcpy(scroll_from, pos, sizeof scroll_from), memcpy(scroll_by, by, sizeof scroll_by);
    }
    scroll_n = 0;
    static const char *const kinds[] = {"Enemy_", "Obj_Rupee_", "Item_", "Weapon_Boomerang", "Shootable_", "ExpandFireField", "Obj_TBox", "Obj_Pot", "Obj_Heart", "Animal_"};
    for (unsigned k = 0; k < sizeof kinds / sizeof kinds[0]; k++) {
        uint64_t got[SCROLL_ACTORS];
        const int n = survivors_actors_named(c, kinds[k], pos, SCROLL_RADIUS, got, SCROLL_ACTORS);
        for (int i = 0; i < n; i++) scroll_actor(c, got[i], by);
    }
    AcquireSRWLockExclusive(&sv_foe_lock);
    for (int i = 0; i < SV_FOES; i++)
        for (int k = 0; k < 3; k++) sv_foes[i].pos[k] += by[k];
    for (int i = 0; i < SV_POPS; i++)
        for (int k = 0; k < 3; k++) sv_pops[i].pos[k] += by[k];
    ReleaseSRWLockExclusive(&sv_foe_lock);
    for (int k = 0; k < 3; k++) survivors_link_pos[k] = to[k];
    survivors_scrolled[0] += by[0], survivors_scrolled[1] += by[2];
    scroll_nodes_log(c, pos, "the place before the jump"), scroll_nodes_log(c, to, "the place after the jump, in the jump's update");
    scroll_nodes_later = 0;
    scroll_check = now + 200000000LL;
    scroll_nocut(c, now, 1);
    hos_log("survivors: scroll: Link %.1f %.1f %.1f -> %.1f %.1f %.1f, %d others moved", pos[0], pos[1], pos[2], to[0], to[1], to[2], scroll_n);
}

// host/hos_main.c calls it after the frame's top-down view and HUD are built
void survivors_scroll_finish(Ctx *c) {
    if (__atomic_exchange_n(&scroll_pending.on, 0, __ATOMIC_SEQ_CST)) scroll_rest(c, scroll_pending.from, scroll_pending.by, hos_now_ns());
}

void survivors_scroll_tick(Ctx *c, uint64_t actor, uint64_t components, int64_t now) {
    static int64_t next;
    if (__atomic_load_n(&scroll_pending.on, __ATOMIC_SEQ_CST) && now - scroll_pending.since > 100000000LL) survivors_scroll_finish(c);
    if (scroll_check && now >= scroll_check) scroll_check = 0, scroll_report(c);
    dest_check(c, now);
    view_preload(c, actor);
    view_kick_tick(c);
    scroll_nocut(c, now, 0);
    scroll_land(c, actor, components, now);
    {
        static int64_t test_next;
        static int test = -1;
        if (test < 0) test = getenv("TRIFORCE_SURVIVORS_TEST_START") != NULL;
        if (test && actor && now >= test_next) {
            test_next = now + 250000000LL;
            hos_log("survivors: test: Link %.2f %.2f %.2f, scrolled %.0f %.0f", oot_load_float(c, actor + 0x31c), oot_load_float(c, actor + 0x320),
                    oot_load_float(c, actor + 0x324), survivors_scrolled[0], survivors_scrolled[1]);
        }
    }
    if (scroll_nodes_later >= 0) {
        const int u = ++scroll_nodes_later;
        if (u == 1 || u == 2 || u == 3 || u == 5 || u == 10 || u == 30 || u == 90) {
            char when[40];
            snprintf(when, sizeof when, "%d updates after the jump", u);
            scroll_nodes_log(c, survivors_link_pos, when);
        }
        if (u >= 90) scroll_nodes_later = -1;
    }
    scroll_fell(c, actor, components, now);
    scroll_edge(c, actor, components, now);
    const double tile = survivors_map_scroll_tile();
    if (tile <= 0 || now < next || survivors_held || !actor || !hos_survivors_arena() || !survivors_tiled_map) return;
    const uint64_t events = oot_singleton(c, OOT_EVENTMGR_SLOT);
    if (events && recomp_load64(c, events + 104)) return;
    float pos[3];
    memcpy(pos, A64_PTR(actor + 0x31c), sizeof pos);
    {
        static int find = -1;
        if (find < 0) find = getenv("TRIFORCE_SURVIVORS_SCROLL_FINDVIEW") != NULL;
        if (find == 1 && (fabs(pos[0]) > survivors_scroll_line() - 1.5 || fabs(pos[2]) > survivors_scroll_line() - 1.5)) find = 0, scroll_find_views(c);
    }
    float by[3] = {0, 0, 0};
    for (int k = 0; k < 3; k += 2)
        if (fabs(pos[k]) > survivors_scroll_line()) by[k] = (float)(-tile * floor(pos[k] / tile + 0.5));
    static int two_step = -1;
    if (two_step < 0) two_step = !(getenv("TRIFORCE_SURVIVORS_SCROLL_TWO_STEP") && *getenv("TRIFORCE_SURVIVORS_SCROLL_TWO_STEP") == '0');
    if (by[0] == 0 && by[2] == 0) return;
    const float to[3] = {pos[0] + by[0], pos[1], pos[2] + by[2]};
    next = now + 500000000LL;
    if (!oot_put_link_turned(c, components, to, NAN)) {
        hos_log("survivors: scroll: Link's controller not found");
        return;
    }
    if (two_step) {
        memcpy(scroll_fog.from, pos, sizeof pos), memcpy(scroll_fog.by, by, sizeof by), scroll_fog.present = hos_present_count;
        memcpy(scroll_pending.from, pos, sizeof pos), memcpy(scroll_pending.by, by, sizeof by);
        scroll_pending.since = now;
        __atomic_store_n(&scroll_pending.on, 1, __ATOMIC_SEQ_CST);
        return;
    }
    memcpy(A64_PTR(actor + 0x31c), to, sizeof to);
    scroll_rest(c, pos, by, now);
}

// x0: two bits a piece, the low one keeps the piece; w7: pieces; w2, w3: the view (the caller main+0x3378530 writes
// w2 << 8 | w3 into the slot's +0x204). The pieces are the map's models (165 in Lost Woods), not only the terrain tiles.
// Seen 2026-12-03: kind 9 left to the game's test shows the stripped props; 1..4 test 165 pieces each, 5..7 none.
// floor_keep_views (the settings file, read again while the game runs) picks the kinds kept whole; the rest get the game's test.
// A custom level: the pieces wholly outside its play area (survivors_custom.c) get 00, so no ground is drawn past it.
// x6 the piece list (count at +0, pointers at +8); a piece: +0 u16 its number (its 2 bits in x0, below 0x800), +2 its parent's, +8 x, +0xc z, +0x10 side
static void floor_outside_hide(Ctx *c, unsigned char *keep) {
    float lo, per;
    int survivors_custom_floor(float *low, float *period);
    if (!survivors_custom_floor(&lo, &per)) return;
    const float hi = lo + per;
    const uint64_t list = c->x[6];
    if (!sv_plausible(list, 16)) return;
    const uint32_t n = recomp_load32(c, list);
    const uint64_t arr = recomp_load64(c, list + 8);
    if (!n || n > 0x10000 || !sv_plausible(arr, (uint64_t)n * 8)) return;
    uint32_t hidden = 0, all[8] = {0}, out[8] = {0}, cross[8] = {0};
    for (uint32_t i = 0; i < n; i++) {
        const uint64_t node = recomp_load64(c, arr + (uint64_t)i * 8);
        if (!sv_plausible(node, 0x14)) continue;
        const uint32_t idx = recomp_load16(c, node);
        const float x = oot_load_float(c, node + 8), z = oot_load_float(c, node + 0xc), h = oot_load_float(c, node + 0x10) / 2;
        const int k = h > 0 ? (int)fmin(7, fmax(0, log2(1000.0 / (2 * h)) + 0.5)) : 7;   // 0 a 1000 m piece, 1 500 m, 2 250 m ...
        all[k]++;
        const int outside = x - h >= hi - 0.01f || x + h <= lo + 0.01f || z - h >= hi - 0.01f || z + h <= lo + 0.01f;
        const int inside = x - h >= lo - 0.01f && x + h <= hi + 0.01f && z - h >= lo - 0.01f && z + h <= hi + 0.01f;
        if (!outside) {
            if (!inside) cross[k]++;
            continue;
        }
        out[k]++;
        if (idx >= 0x800) continue;
        keep[idx >> 2] &= (unsigned char)~(3u << ((idx & 3) << 1));
        hidden++;
    }
    static uint32_t told = ~0u;
    if (told != hidden) {
        told = hidden;
        char by[400] = "";
        size_t at = 0;
        for (int k = 0; k < 8 && at < sizeof by; k++)
            if (all[k]) at += (size_t)snprintf(by + at, sizeof by - at, " %.1f m: %u (%u out, %u across)", 1000.0 / (1 << k), all[k], out[k], cross[k]);
        hos_log("survivors: floor: %u of %u pieces outside the play area %.2f .. %.2f hidden;%s", hidden, n, lo, hi, by);
    }
}

int hos_sv_floor_pieces(Ctx *c) {
    static volatile int logged;
    static uint64_t seen[16];
    static volatile int nseen;
    static int gen;
    if (!survivors_playing()) return 0;
    const uint32_t pieces = (uint32_t)c->x[7], group = (uint32_t)c->x[2], kind = (uint32_t)c->x[3];
    const int keep_all = kind < 32 && (scfg.floor_keep >> kind & 1);
    if (gen != scfg_gen) gen = scfg_gen, nseen = 0;
    const uint64_t key = (uint64_t)group << 32 | kind;
    int known = 0;
    for (int i = 0; i < nseen && i < 16; i++) known |= seen[i] == key;
    if (!known && nseen < 16) {
        seen[nseen] = key;
        nseen++;
        hos_log("survivors: floor view %u/%u, %u pieces, %s (value %u)", group, kind, pieces, keep_all ? "all kept" : "the game's test", scfg.floor_value);
    }
    if (!keep_all) return 0;
    const size_t bytes = ((uint64_t)pieces * 2 + 7) >> 3;
    if (!bytes || bytes > 0x4000) return 0;
    unsigned char *keep = A64_PTR(c->x[0]);
    memset(keep, (int)(scfg.floor_value * 0x55u), bytes);   // (each piece's 2 bits; 1 as before)
    if (scfg.floor_value == 1) keep[0] |= 3;
    floor_outside_hide(c, keep);
    if (!__atomic_exchange_n(&logged, 1, __ATOMIC_RELAXED)) hos_log("survivors: the floor keeps all %u pieces", pieces);
    return 1;
}


// ((Survivors) The terrain's detail centre. main+0xa1ba20 (from the terrain's frame task main+0x77d830; x0 the scene, w1 the
// view slot, w2 a mask, s0 the detail distance scale) copies the slot's requested centre (record +0x1c..+0x24; the records
// at scene +0x1e30, 0xf8 bytes each, their count at +0x1e28) to +0x28, then main+0xa1bbd0 and main+0xa1bd70 (x0 the
// TerrainView, x1 the scene, x2 the centre) move the terrain's centre and pick each tile's detail level, and which tiles
// stream in, by the distance from it. Each frame main+0x2120b0 requests the position of the object named "Main" (probably
// the game's camera, which stays behind Link at head height while our view looks down): tiles on our screen far from it got
// a coarse level and switched back and forth (the floor's flicker, 2026-12-03). Read in Ghidra 2026-12-03
// (notes/ghidra/terrain.md). The first build read the scene from x1 and the slot from w2 and never acted (no log line).
// Here the requested centre is Link's feet and s0 is times terrain_lod_scale; hos_sv_terrain_move writes his feet into the
// centre main+0xa1bd70 gets as well.
static volatile uint64_t terrain_calls, terrain_why[5], terrain_moves, terrain_moves_set;

// terrain_center=2 holds the centre still: x and z 0 (the scroll keeps Link within 0.75 of a tile of them) and his height
// rounded to 10 m. Why (2026-12-03): with every tile identical (one ground mix, height and baked light) the floor still
// flickered while Link moved, so the swap of a patch between a tile and its parent shows by itself; a still centre never swaps.
// TRIFORCE_SURVIVORS_UNIFORM=far,patch,tile,y: metres from the map, patch scale, tile distance scale, centre height (the split rule: notes/ghidra/terrain-detail.md)
static struct { int seen, env; double far_m, patch, tile, y; } uniform = {0, 0, 10000, 200, 75, -1};

// The patch scale for terrain_center=3, from the map's size unless TRIFORCE_SURVIVORS_UNIFORM names one: the uniform split
// at 200 needs 341 nodes on a 500 m map but 1365 on a 1000 m one (Death Mountain), over the node list's 1152, and the game
// then draws no ground at all; at 100 a 1000 m map needs 341 (wiki terrain-detail.md "Patch pool", verified with dm_v08)
static double uniform_patch(void) {
    if (uniform.env) return uniform.patch;
    static char map_was[96];
    static double patch = 200;
    const char *survivors_custom_map(void);   // survivors_custom.c
    const char *live = survivors_custom_map();
    const char *g = survivors_map_ground();   // ("survivors_ground_<map>.bin": the current map's)
    const char *m = g ? strstr(g, "survivors_ground_") : NULL;
    if (!live && !m) return patch;
    char map[96];
    snprintf(map, sizeof map, "%s", live ? live : m + 17);
    char *dot = live ? NULL : strrchr(map, '.');
    if (dot) *dot = 0;
    if (strcmp(map, map_was)) {
        float survivors_map_size(const char *map);   // survivors_editor.c
        const float side = survivors_map_size(map);
        patch = side > 0 ? 200.0 * 500.0 / side : 200;   // 341 nodes at 200 on 500 m: the same count at any side
        patch = patch > 200 ? 200 : patch < 12.5 ? 12.5 : patch;
        snprintf(map_was, sizeof map_was, "%s", map);
        hos_log("survivors: terrain_center=3: map %s is %.0f m: patch distances x %.0f", map, side, patch);
    }
    return patch;
}

static int terrain_uniform(void) {
    if (!uniform.seen) {
        const char *e = getenv("TRIFORCE_SURVIVORS_UNIFORM");
        uniform.seen = 1;
        if (e && *e) uniform.env = 1, sscanf(e, "%lf,%lf,%lf,%lf", &uniform.far_m, &uniform.patch, &uniform.tile, &uniform.y);
        hos_log("survivors: terrain_center=3 would use: centre %.0f m from the map, patch distances x %s, tile distances x %.1f, height %.1f (under 0: Link's)",
                uniform.far_m, uniform.env ? "(the variable's)" : "(by the map's size)", uniform.tile, uniform.y);
    }
    return scfg.terrain_center == 3 && (scfg.scroll_tile > 0 || survivors_map_bounded());
}

static int terrain_feet(float feet[3]) {
    feet[0] = survivors_link_pos[0], feet[1] = survivors_link_pos[1], feet[2] = survivors_link_pos[2];
    if (!(feet[0] == feet[0] && feet[1] == feet[1] && feet[2] == feet[2]) || (feet[0] == 0 && feet[1] == 0 && feet[2] == 0)) return 0;
    if (scfg.terrain_center == 2 && (scfg.scroll_tile > 0 || survivors_map_bounded())) feet[0] = 0, feet[2] = 0, feet[1] = 10.0f * floorf(feet[1] / 10.0f + 0.5f);
    if (terrain_uniform()) feet[0] = (float)uniform.far_m, feet[2] = 0, feet[1] = uniform.y >= 0 ? (float)uniform.y : 10.0f * floorf(feet[1] / 10.0f + 0.5f);
    return 1;
}

// The ground's patch part (type 0x24950135) in the TerrainView's part list (+0xf0 count, +0xf8 array) keeps one 0x60-byte entry
// per drawn patch in a pool (+0xf8 size, +0x100 array, +0x118 count, never counted down); main+0x41cf20 writes guest 0 when it is full
#define PATCH_POOLS 8
#define PATCH_TYPE 0x24950135u
static struct { uint64_t part, game_array, mine; uint32_t game_size, mine_size, told_count; } patch_pools[PATCH_POOLS];
static SRWLOCK patch_pool_lock = SRWLOCK_INIT;

static uint64_t patch_part(Ctx *c, uint64_t terrain_view) {
    if (!sv_plausible(terrain_view, 0x100)) return 0;
    const uint32_t n = recomp_load32(c, terrain_view + 0xf0);
    const uint64_t parts = recomp_load64(c, terrain_view + 0xf8);
    if (!n || n > 64 || !sv_plausible(parts, (uint64_t)n * 8)) return 0;
    for (uint32_t i = 0; i < n; i++) {
        const uint64_t p = recomp_load64(c, parts + (uint64_t)i * 8);
        if (sv_plausible(p, 0x120) && recomp_load32(c, p + 0x10) == PATCH_TYPE) return p;
    }
    return 0;
}

// TRIFORCE_SURVIVORS_PATCH_POOL=n entries (default 8192, 0: the game's), given while the pool is still empty: no patch points into the old array
static void patch_pool_grow(Ctx *c, uint64_t terrain_view) {
    static int want = -1;
    if (want < 0) {
        const char *e = getenv("TRIFORCE_SURVIVORS_PATCH_POOL");
        want = e && *e ? atoi(e) : 8192;
    }
    const uint64_t p = patch_part(c, terrain_view);
    if (!p) return;
    const uint32_t size = recomp_load32(c, p + 0xf8), count = recomp_load32(c, p + 0x118);
    const uint64_t arr = recomp_load64(c, p + 0x100);
    AcquireSRWLockExclusive(&patch_pool_lock);
    int i = 0;
    while (i < PATCH_POOLS && patch_pools[i].part && patch_pools[i].part != p) i++;
    if (i < PATCH_POOLS) {
        if (patch_pools[i].part != p) {
            patch_pools[i].part = p, patch_pools[i].told_count = count;
            hos_log("survivors: ground patch pool %llx: %u entries, %u used", (unsigned long long)p, size, count);
        }
        if (count >= patch_pools[i].told_count + 64 || (count + 8 >= size && count != patch_pools[i].told_count)) {
            patch_pools[i].told_count = count;
            hos_log("survivors: ground patch pool %llx: %u of %u used", (unsigned long long)p, count, size);
        }
        if (want > 0 && size < (uint32_t)want && count == 0 && arr && arr != patch_pools[i].mine) {
            if (patch_pools[i].mine_size < (uint32_t)want) patch_pools[i].mine = hos_sys_alloc((uint64_t)want * 0x60, 0x10), patch_pools[i].mine_size = (uint32_t)want;
            else memset(A64_PTR(patch_pools[i].mine), 0, (size_t)patch_pools[i].mine_size * 0x60);
            patch_pools[i].game_array = arr, patch_pools[i].game_size = size;
            recomp_store64(c, p + 0x100, patch_pools[i].mine);
            recomp_store32(c, p + 0xf8, (uint32_t)want);
            hos_log("survivors: ground patch pool %llx: %u -> %d entries", (unsigned long long)p, size, want);
        }
    }
    ReleaseSRWLockExclusive(&patch_pool_lock);
}

// main+0xa10ec0 frees the pool (x0 the part): the game's own array goes back before it
int hos_sv_patch_pool_free(Ctx *c) {
    const uint64_t p = c->x[0];
    AcquireSRWLockExclusive(&patch_pool_lock);
    for (int i = 0; i < PATCH_POOLS; i++) {
        if (patch_pools[i].part != p || !patch_pools[i].game_array || recomp_load64(c, p + 0x100) != patch_pools[i].mine) continue;
        recomp_store64(c, p + 0x100, patch_pools[i].game_array);
        recomp_store32(c, p + 0xf8, patch_pools[i].game_size);
        patch_pools[i].game_array = 0, patch_pools[i].part = 0;
        hos_log("survivors: ground patch pool %llx: the game's %u entries back before its free", (unsigned long long)p, patch_pools[i].game_size);
    }
    ReleaseSRWLockExclusive(&patch_pool_lock);
    return 0;
}

static uint64_t scroll_terrain_view;   // hos_sv_terrain_center: the TerrainView of its last call

// TRIFORCE_SURVIVORS_SCROLL_NODES=1: the ground patch tree (the patch part's node list +0xa0 count, +0xa8 pointers) under 81 points 10 m apart around a place
static void scroll_nodes_log(Ctx *c, const float at[3], const char *when) {
    static int on = -1, dumped;
    if (on < 0) on = getenv("TRIFORCE_SURVIVORS_SCROLL_NODES") != NULL;
    if (!on) return;
    const uint64_t tv = scroll_terrain_view, part = patch_part(c, tv);
    if (!part || !sv_plausible(part + 0xa0, 16)) return;
    const uint32_t n = recomp_load32(c, part + 0xa0);
    const uint64_t arr = recomp_load64(c, part + 0xa8);
    if (!n || n > 8192 || !sv_plausible(arr, (uint64_t)n * 8)) return;
    float side_at[81];
    for (int i = 0; i < 81; i++) side_at[i] = 1e9f;
    int by_side[8] = {0}, under[8] = {0}, none = 0;
    for (uint32_t k = 0; k < n; k++) {
        const uint64_t node = recomp_load64(c, arr + 8 * (uint64_t)k);
        if (!sv_plausible(node, 0x20)) continue;
        const float x = oot_load_float(c, node + 8), z = oot_load_float(c, node + 0xc), side = oot_load_float(c, node + 0x10);
        int lvl = 0;
        for (float t = 500; lvl < 7 && side < t * 0.75f; t *= 0.5f) lvl++;
        by_side[lvl]++;
        for (int i = 0; i < 81; i++) {
            const float px = at[0] + (float)(i % 9 - 4) * 10.0f, pz = at[2] + (float)(i / 9 - 4) * 10.0f;
            if (fabsf(px - x) <= side * 0.5f && fabsf(pz - z) <= side * 0.5f && side < side_at[i]) side_at[i] = side;
        }
    }
    for (int i = 0; i < 81; i++) {
        int lvl = 0;
        if (side_at[i] > 1e8f) { none++; continue; }
        for (float t = 500; lvl < 7 && side_at[i] < t * 0.75f; t *= 0.5f) lvl++;
        under[lvl]++;
    }
    hos_log("survivors: scroll nodes (%s, at %.1f %.1f): %u nodes (500 m %d, 250 m %d, 125 m %d, 62.5 m %d, 31.25 m %d, 15.6 m %d, 7.8 m %d, smaller %d); the smallest "
            "under the 81 points: 250 m %d, 125 m %d, 62.5 m %d, 31.25 m %d, 15.6 m %d, 7.8 m %d, smaller %d, none %d; terrain centre %.1f %.1f %.1f",
            when, at[0], at[2], n, by_side[0], by_side[1], by_side[2], by_side[3], by_side[4], by_side[5], by_side[6], by_side[7], under[1], under[2], under[3],
            under[4], under[5], under[6], under[7], none, oot_load_float(c, tv + 0xd0), oot_load_float(c, tv + 0xd4), oot_load_float(c, tv + 0xd8));
    const uint64_t set = sv_plausible(tv, 0x5a8) ? recomp_load64(c, tv + 0xe0) : 0;
    if (sv_plausible(set, 0x450)) {   // main+0xa1b500: two bit lists (the one in use: +0x448 bit 1), a u64 pair for each 64 tiles; tile count +0x10
        const uint32_t tiles = recomp_load32(c, set + 0x10);
        const uint64_t bits = recomp_load64(c, set + 8 * (uint64_t)((recomp_load8(c, set + 0x448) >> 1) & 1));
        int kept[4] = {0}, other[4] = {0};
        char hex[80] = "";
        for (uint32_t t = 0; t < tiles && t < 128 && sv_plausible(bits, 32); t++) {
            const int lvl = t < 1 ? 0 : t < 5 ? 1 : t < 21 ? 2 : 3;
            kept[lvl] += (int)(recomp_load64(c, bits + 16 * (uint64_t)(t / 64)) >> (t % 64) & 1);
            other[lvl] += (int)(recomp_load64(c, bits + 16 * (uint64_t)(t / 64) + 8) >> (t % 64) & 1);
        }
        if (sv_plausible(bits, 32))
            snprintf(hex, sizeof hex, "%016llx %016llx", (unsigned long long)recomp_load64(c, bits), (unsigned long long)recomp_load64(c, bits + 16));
        hos_log("survivors: scroll tiles (%s): %u tiles; kept: 500 m %d of 1, 250 m %d of 4, 125 m %d of 16, 62.5 m %d of 64 (bits %s); the second list: %d, %d, %d, %d; "
                "TerrainView +0x37 %d, +0x39 %d, +0xc %d, flags +0x5a0 %04x, box +0x56c %.1f %.1f %.1f %.1f",
                when, tiles, kept[0], kept[1], kept[2], kept[3], hex, other[0], other[1], other[2], other[3], (int)(int8_t)recomp_load8(c, tv + 0x37),
                (int)(int8_t)recomp_load8(c, tv + 0x39), (int)recomp_load8(c, tv + 0xc), (unsigned)recomp_load16(c, tv + 0x5a0), oot_load_float(c, tv + 0x56c),
                oot_load_float(c, tv + 0x570), oot_load_float(c, tv + 0x574), oot_load_float(c, tv + 0x578));
    }
    if (dumped++) return;
    for (uint64_t o = 0; o < 0x140 && sv_plausible(part, 0x140); o += 0x20) {
        char line[400];
        int len = 0;
        for (uint64_t q = o; q < o + 0x20; q += 4)
            len += snprintf(line + len, sizeof line - (size_t)len, " %08x (%.4g)", recomp_load32(c, part + q), (double)oot_load_float(c, part + q));
        hos_log("survivors: scroll nodes: patch part +0x%03llx:%s", (unsigned long long)o, line);
    }
    for (uint64_t o = 0x30; o < 0xb0 && sv_plausible(tv, 0x5a0); o += 0x20) {
        char line[400];
        int len = 0;
        for (uint64_t q = o; q < o + 0x20; q += 4)
            len += snprintf(line + len, sizeof line - (size_t)len, " %08x (%.4g)", recomp_load32(c, tv + q), (double)oot_load_float(c, tv + q));
        hos_log("survivors: scroll nodes: TerrainView +0x%03llx:%s", (unsigned long long)o, line);
    }
    if (sv_plausible(tv, 0x5a0))
        hos_log("survivors: scroll nodes: TerrainView +0x550: %08x %08x %08x (%.4g) %08x (%.4g) %08x (%.4g) %08x (%.4g)", recomp_load32(c, tv + 0x550),
                recomp_load32(c, tv + 0x554), recomp_load32(c, tv + 0x558), (double)oot_load_float(c, tv + 0x558), recomp_load32(c, tv + 0x55c),
                (double)oot_load_float(c, tv + 0x55c), recomp_load32(c, tv + 0x560), (double)oot_load_float(c, tv + 0x560), recomp_load32(c, tv + 0x564),
                (double)oot_load_float(c, tv + 0x564));
}

int hos_sv_terrain_center(Ctx *c) {
    static int64_t next_log;
    static float last[3];
    terrain_calls++;
    if (hos_survivors_arena() && sv_plausible(c->x[0] + 0x1e28, 16)) {
        const uint32_t views = recomp_load32(c, c->x[0] + 0x1e28), at = (uint32_t)c->x[1] < views ? (uint32_t)c->x[1] : 0;
        const uint64_t rec = views && views <= 64 ? recomp_load64(c, c->x[0] + 0x1e30) + (uint64_t)at * 0xf8 : 0;
        if (sv_plausible(rec, 0x10)) {
            scroll_terrain_view = recomp_load64(c, rec + 8);
            patch_pool_grow(c, scroll_terrain_view);
            static int watch_calls;
            const char *file = getenv("HOS_WATCH");
            const uint64_t part = getenv("TRIFORCE_SURVIVORS_NODE_WATCH") && file && *file && survivors_playing() ? patch_part(c, scroll_terrain_view) : 0;
            if (part && ++watch_calls == 300) {
                char tmp[600];
                snprintf(tmp, sizeof tmp, "%s.tmp", file);
                FILE *f = fopen(tmp, "w");
                if (f) fprintf(f, "%llx\n%llx\n", (unsigned long long)part + 0xa0, (unsigned long long)part + 0xa8), fclose(f), rename(tmp, file);
                hos_log("survivors: patch part %llx: data watch asked on the node list (+0xa0, +0xa8)", (unsigned long long)part);
            }
            if (part && watch_calls == 330) recomp_store8(c, rec + 0xc4, 1), hos_log("survivors: patch part %llx: a terrain update asked", (unsigned long long)part);
        }
    }
    const int64_t now = hos_now_ns();
    if (now >= next_log) {   // (every 2 s, so a hook that never acts still says why)
        next_log = now + 2000000000LL;
        hos_log("survivors: terrain hook calls %llu (turned away: off or not playing %llu, scene %llu, slot %llu, record %llu, "
                "feet %llu); centre moves %llu, set %llu; x0 %llx w1 %u", (unsigned long long)terrain_calls,
                (unsigned long long)terrain_why[0], (unsigned long long)terrain_why[1], (unsigned long long)terrain_why[2],
                (unsigned long long)terrain_why[3], (unsigned long long)terrain_why[4], (unsigned long long)terrain_moves,
                (unsigned long long)terrain_moves_set, (unsigned long long)c->x[0], (uint32_t)c->x[1]);
    }
    if (!survivors_playing() || !scfg.terrain_center) return terrain_why[0]++, 0;
    const uint64_t scene = c->x[0];
    uint32_t slot = (uint32_t)c->x[1];
    if (!sv_plausible(scene + 0x1e28, 16)) return terrain_why[1]++, 0;
    const uint32_t n = (uint32_t)recomp_load32(c, scene + 0x1e28);
    if (!n || n > 64) return terrain_why[2]++, 0;
    if (slot >= n) slot = 0;   // (as the game does)
    const uint64_t rec = recomp_load64(c, scene + 0x1e30) + (uint64_t)slot * 0xf8;
    if (!sv_plausible(rec, 0xf8)) return terrain_why[3]++, 0;
    float feet[3];
    if (!terrain_feet(feet)) return terrain_why[4]++, 0;
    float was[3];
    for (int k = 0; k < 3; k++) {
        was[k] = oot_load_float(c, rec + 0x1c + 4 * (uint64_t)k);
        union { float f; uint32_t u; } v = {feet[k]};
        recomp_store32(c, rec + 0x1c + 4 * (uint64_t)k, v.u);
    }
    const float dx = feet[0] - last[0], dy = feet[1] - last[1], dz = feet[2] - last[2];
    if (dx * dx + dy * dy + dz * dz > 1.0f) {   // (the terrain moves its centre only past 1 m; ask for that update)
        recomp_store8(c, rec + 0xc4, 1);
        memcpy(last, feet, sizeof last);
    }
    float scale;
    memcpy(&scale, &c->vreg[0][0], sizeof scale);
    const float game_scale = scale;
    const double lod = terrain_uniform() ? uniform_patch() : scfg.terrain_lod_scale;
    if (lod != 1.0) scale = (float)(scale * lod), memcpy(&c->vreg[0][0], &scale, sizeof scale);
    static double forced_lod = 1.0;   // the tiles were picked at load with the game's scale; a still centre never picks again
    if (lod != forced_lod) forced_lod = lod, recomp_store8(c, rec + 0xc4, 1);
    static int64_t next_centre;
    if (now >= next_centre) {
        next_centre = now + 2000000000LL;
        hos_log("survivors: terrain centre slot %u: the game's %.1f %.1f %.1f, Link %.1f %.1f %.1f, scale %.3f -> %.3f",
                slot, was[0], was[1], was[2], feet[0], feet[1], feet[2], game_scale, scale);
    }
    return 0;   // (the game's function runs, with our centre)
}

// main+0xa1bd70: x0 the TerrainView, x1 the scene, x2 the centre (3 floats), w3 a full-update flag. Link's feet go into the
// centre before it moves the terrain's centre (main+0xa1bec0, past 1 m) and picks the tiles (main+0xa1b500).
// TRIFORCE_SURVIVORS_TILE_DIST=k: times the TerrainView's base tile distance (+0x44, the tile choice's distance table at +0x4c on)
static void tile_dist_grow(Ctx *c, uint64_t tv) {
    static double env_k = -1;
    static struct { uint64_t tv; float game, mine; } grown[4];
    if (env_k < 0) {
        const char *e = getenv("TRIFORCE_SURVIVORS_TILE_DIST");
        env_k = e && *e ? atof(e) : 0;
    }
    if (!hos_survivors_arena() || !sv_plausible(tv, 0x5a0)) return;
    const double k = env_k > 0 ? env_k : terrain_uniform() && survivors_playing() ? uniform.tile : 1.0;
    int i = 0;
    while (i < 3 && grown[i].tv && grown[i].tv != tv) i++;
    const float base = oot_load_float(c, tv + 0x44);
    if (grown[i].tv != tv || base != grown[i].mine) grown[i].tv = tv, grown[i].game = base, grown[i].mine = base;
    union { float f; uint32_t u; } v = {(float)(grown[i].game * k)};
    if (v.f == base) return;
    recomp_store32(c, tv + 0x44, v.u);
    grown[i].mine = v.f, c->x[3] |= 1;
    hos_log("survivors: terrain %llx: base tile distance %.2f -> %.2f (the game's %.2f), full update", (unsigned long long)tv, base, v.f, grown[i].game);
}

int hos_sv_terrain_move(Ctx *c) {
    terrain_moves++;
    tile_dist_grow(c, c->x[0]);
    if (!survivors_playing() || !scfg.terrain_center) return 0;
    const uint64_t centre = c->x[2];
    if (!sv_plausible(centre, 12)) return 0;
    float feet[3];
    if (!terrain_feet(feet)) return 0;
    for (int k = 0; k < 3; k++) {
        union { float f; uint32_t u; } v = {feet[k]};
        recomp_store32(c, centre + 4 * (uint64_t)k, v.u);
    }
    terrain_moves_set++;
    return 0;
}
