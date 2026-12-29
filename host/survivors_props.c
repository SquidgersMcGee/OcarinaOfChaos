#include "survivors.h"

/* ((Survivors) Props: the level's own props scattered round Link on the tiled map, and blockers on the floor's seams.
   - Scattered: the floor is cut into prop_cell metre cells in world places (Link's place less survivors_scrolled, so a
     place keeps its props across scrolls and the layout never repeats). A hash of the cell and the seed decides whether
     it holds a prop (prop_chance), which kind (prop_kinds, name*weight), where in the cell, its turn and size. None within
     prop_clear of the level's start. The seed is prop_seed, or a new one each run when prop_seed=0 (logged).
   - Seam blockers: the floor repeats a block of tiles (make_variety.py in triforce-tools\survivors_tiles); where the
     block's last column meets its first, a path or rock may be cut. That script lists those spots (prop_seams, one period
     of the floor); each copy of a spot gets a blocker (prop_blockers) when its hash is under prop_seam_fill, so the seam
     reads as a hedge with gaps.
   - Each prop is made (the game's create, turned) once its place is within prop_radius of Link and he is over 4 m from
     it, found again by name like the pots, and removed 12 m past prop_radius. A scroll moves them with the rest.
   Logs: survivors: props: */

#define PROPS 448
#define TWIN_LEAD 30.0   // metres before the scroll line that the props at Link's place after the scroll are made
#define PROP_KINDS 24
#define SEAM_SPOTS 1024
#define FIND_TRIES 12
#define MAKES_A_TICK 3

typedef struct { char name[64]; int weight; } PropKind;
typedef struct {
    int live, seam, tries, failed, life;
    int32_t a, b, c;   // field: cell i, j; seam: spot, period i, j
    float pos[3];
    float off[2];   // x, z: a twin made where the scroll will put this place; 0, 0: at its own place
    uint64_t actor;
    int64_t look, check, hit_at;
    const char *name;
} Prop;

static Prop props[PROPS];
static PropKind kinds[PROP_KINDS], blockers[PROP_KINDS];
static int nkinds, nblockers, kinds_weight, blockers_weight;
static float seam_spots[SEAM_SPOTS][2];
static int nseam;
static double seam_period;
static int gen = -1, run_gen = -1, active, test_boxes_due, kinds_map;
static volatile int test_boxes_ask;
void survivors_props_test_boxes(int n) { __atomic_store_n(&test_boxes_ask, n < 1 ? 1 : n > 16 ? 16 : n, __ATOMIC_RELEASE); }
static double seen_scroll[2];
static float floor_y = NAN;
static int64_t next_tick, next_log, scroll_wait;
static int remake_due;
static unsigned made, found, lost, removed;
static unsigned layout_seed = 1;

static uint64_t mix(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}
static uint64_t hash3(int32_t a, int32_t b, int32_t c, uint64_t salt) {
    return mix(mix(mix(salt ^ ((uint64_t)layout_seed << 32)) ^ (uint32_t)a) ^ ((uint64_t)(uint32_t)b << 20) ^ ((uint64_t)(uint32_t)c << 40));
}
static double unit(uint64_t h, int which) { return (double)((h >> (which * 16)) & 0xffff) / 65536.0; }

static int parse_kinds(const char *s, PropKind *out, int *total) {
    int n = 0;
    *total = 0;
    while (*s && n < PROP_KINDS) {
        while (*s == ' ' || *s == ',') s++;
        const char *e = s;
        while (*e && *e != ',') e++;
        char item[96];
        size_t len = (size_t)(e - s);
        if (len && len < sizeof item) {
            memcpy(item, s, len), item[len] = 0;
            char *star = strchr(item, '*');
            int w = 1;
            if (star) *star = 0, w = atoi(star + 1) < 1 ? 1 : atoi(star + 1);
            for (char *t = item + strlen(item); t > item && t[-1] == ' '; t--) t[-1] = 0;
            if (item[0] && strlen(item) < sizeof out[n].name) snprintf(out[n].name, sizeof out[n].name, "%s", item), out[n].weight = w, *total += w, n++;
        }
        s = e;
    }
    return n;
}

static const char *pick(const PropKind *k, int n, int total, double u) {
    if (!n) return NULL;
    int at = (int)(u * total);
    for (int i = 0; i < n; i++) {
        if (at < k[i].weight) return k[i].name;
        at -= k[i].weight;
    }
    return k[n - 1].name;
}

static void load_seams(void) {
    nseam = 0, seam_period = 0;
    if (!survivors_map_seams()[0]) return;
    char path[512];
    void survivors_map_file(const char *name, char *out, size_t cap);   // survivors_ground.c
    survivors_map_file(survivors_map_seams(), path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) {
        hos_log("survivors: props: no seam file %s (no blockers)", path);
        return;
    }
    char line[128];
    while (fgets(line, sizeof line, f)) {
        float x, z;
        double p;
        if (line[0] == '#') continue;
        if (sscanf(line, "period %lf", &p) == 1) seam_period = p;
        else if (sscanf(line, "%f %f", &x, &z) == 2 && nseam < SEAM_SPOTS) seam_spots[nseam][0] = x, seam_spots[nseam][1] = z, nseam++;
    }
    fclose(f);
    hos_log("survivors: props: %d seam spots, period %.1f m (scroll_tile %.1f)%s", nseam, seam_period, scfg.scroll_tile,
            seam_period > 0 && fabs(seam_period - scfg.scroll_tile) > 0.01 ? ": they differ, the blockers will not stay on the seams" : "");
}

static void forget_all(void) {
    memset(props, 0, sizeof props);
    floor_y = NAN;
}

static Prop *find_prop(int seam, int32_t a, int32_t b, int32_t c, const float off[2]) {
    for (int i = 0; i < PROPS; i++)
        if (props[i].live && props[i].seam == seam && props[i].a == a && props[i].b == b && props[i].c == c &&
            fabsf(props[i].off[0] - off[0]) < 1 && fabsf(props[i].off[1] - off[1]) < 1)
            return &props[i];
    return NULL;
}

static int is_twin(const Prop *p) { return p->off[0] != 0 || p->off[1] != 0; }

// the scrolls Link may make soon: x, z offsets of the places they put him, at most 3 (x, z, both)
static int twin_offsets(const float link[3], double lead, float out[3][2]) {
    const double tile = survivors_map_scroll_tile();
    if (tile <= 0) return 0;
    double survivors_scroll_line(void);   // survivors_scroll.c
    const double line = survivors_scroll_line();
    const float ox = fabs(link[0]) > line - lead ? (float)(link[0] > 0 ? -tile : tile) : 0.0f;
    const float oz = fabs(link[2]) > line - lead ? (float)(link[2] > 0 ? -tile : tile) : 0.0f;
    int n = 0;
    if (ox != 0) out[n][0] = ox, out[n][1] = 0, n++;
    if (oz != 0) out[n][0] = 0, out[n][1] = oz, n++;
    if (ox != 0 && oz != 0) out[n][0] = ox, out[n][1] = oz, n++;
    return n;
}

static int claimed(uint64_t actor) {
    for (int i = 0; i < PROPS; i++)
        if (props[i].live && props[i].actor == actor) return 1;
    return 0;
}

// one wanted prop at local place pos: made now if there is room and Link is not on it; 1 when one was made
static int want(Ctx *c, int seam, int32_t a, int32_t b, int32_t cc, const float pos[3], const char *name, float yaw, float size,
                const float link[3], int *budget, const float off[2]) {
    if (find_prop(seam, a, b, cc, off)) return 0;
    if (*budget <= 0 || hypot(pos[0] - off[0] - link[0], pos[2] - off[1] - link[2]) < (remake_due ? 1.5 : 4.0)) return 0;
    int slot = -1;
    for (int i = 0; i < PROPS && slot < 0; i++)
        if (!props[i].live) slot = i;
    if (slot < 0) return 0;
    Prop *p = &props[slot];
    memset(p, 0, sizeof *p);
    p->live = 1, p->seam = seam, p->a = a, p->b = b, p->c = cc, p->name = name;
    memcpy(p->pos, pos, sizeof p->pos);
    p->off[0] = off[0], p->off[1] = off[1];
    (*budget)--;
    if (!survivors_create_turned(c, name, pos, size, yaw)) {
        p->failed = 1;   // (kept, so the cell is not tried again each tick while Link is near)
        hos_log("survivors: props: create %s at %.1f %.1f refused", name, pos[0], pos[2]);
        return 0;
    }
    made++;
    return 1;
}

// the props wanted round Link, each at its place moved by off (0, 0: its own place; a twin: where a scroll will put it)
static void place_all(Ctx *c, const float link[3], const float off[2], int *budget) {
    const int twin = off[0] != 0 || off[1] != 0;
    const double wx = link[0] - survivors_scrolled[0], wz = link[2] - survivors_scrolled[1];
    const double R = scfg.prop_radius, cell = scfg.prop_cell;
    if (nkinds && scfg.prop_chance > 0) {
        const int32_t i0 = (int32_t)floor((wx - R) / cell), i1 = (int32_t)floor((wx + R) / cell);
        const int32_t j0 = (int32_t)floor((wz - R) / cell), j1 = (int32_t)floor((wz + R) / cell);
        for (int32_t i = i0; i <= i1; i++)
            for (int32_t j = j0; j <= j1; j++) {
                const uint64_t h = hash3(i, j, 0, 0x70726f70ULL), h2 = mix(h);
                if (unit(h, 0) >= scfg.prop_chance) continue;
                const double px = (i + 0.15 + 0.7 * unit(h, 1)) * cell, pz = (j + 0.15 + 0.7 * unit(h, 2)) * cell;
                if (hypot(px, pz) < scfg.prop_clear || hypot(px - wx, pz - wz) > R) continue;
                float pos[3] = {(float)(px + survivors_scrolled[0]), floor_y, (float)(pz + survivors_scrolled[1])};
                if (survivors_arena_out(pos[0], pos[2], 1.5f)) continue;   // Matches ARENA_PLACE_MARGIN in survivors_ground.c
                survivors_ground_place(link, pos, 0.0f);   // (on the island floor: its own ground, cliff tops too)
                pos[0] += off[0], pos[2] += off[1];
                const float size = (float)(1.0 + scfg.prop_size_spread * (2 * unit(h2, 1) - 1));
                want(c, 0, i, j, 0, pos, pick(kinds, nkinds, kinds_weight, unit(h, 3)), (float)(unit(h2, 0) * 6.2831853), size, link, budget, off);
            }
    }
    if (!twin && scfg.baba_chance > 0 && survivors_zone_is("forest")) {
        const double bc = scfg.baba_cell;
        const int32_t i0 = (int32_t)floor((wx - R) / bc), i1 = (int32_t)floor((wx + R) / bc);
        const int32_t j0 = (int32_t)floor((wz - R) / bc), j1 = (int32_t)floor((wz + R) / bc);
        for (int32_t i = i0; i <= i1; i++)
            for (int32_t j = j0; j <= j1; j++) {
                const uint64_t h = hash3(i, j, 0, 0x62616261ULL), h2 = mix(h);
                if (unit(h, 0) >= scfg.baba_chance) continue;
                const double px = (i + 0.15 + 0.7 * unit(h, 1)) * bc, pz = (j + 0.15 + 0.7 * unit(h, 2)) * bc;
                if (hypot(px, pz) < scfg.prop_clear || hypot(px - wx, pz - wz) > R) continue;
                float pos[3] = {(float)(px + survivors_scrolled[0]), floor_y, (float)(pz + survivors_scrolled[1])};
                if (!survivors_ground_place(link, pos, 0.0f)) continue;
                want(c, 2, i, j, 0, pos, "Enemy_Dekubaba", (float)(unit(h2, 0) * 6.2831853), 1.0f, link, budget, off);
            }
    }
    if (nblockers && nseam && seam_period > 0) {
        const double P = seam_period;
        const int32_t i0 = (int32_t)floor((wx - R) / P) - 1, i1 = (int32_t)floor((wx + R) / P) + 1;
        const int32_t j0 = (int32_t)floor((wz - R) / P) - 1, j1 = (int32_t)floor((wz + R) / P) + 1;
        for (int s = 0; s < nseam; s++)
            for (int32_t i = i0; i <= i1; i++)
                for (int32_t j = j0; j <= j1; j++) {
                    const double px = seam_spots[s][0] + P * i, pz = seam_spots[s][1] + P * j;
                    if (hypot(px - wx, pz - wz) > R) continue;
                    const uint64_t h = hash3(s, i, j, 0x7365616dULL), h2 = mix(h);
                    if (unit(h, 0) >= scfg.prop_seam_fill) continue;
                    float pos[3] = {(float)(px + survivors_scrolled[0] + (unit(h, 1) - 0.5)), floor_y,
                                    (float)(pz + survivors_scrolled[1] + (unit(h, 2) - 0.5))};
                    if (survivors_arena_out(pos[0], pos[2], 1.5f)) continue;   // Matches ARENA_PLACE_MARGIN in survivors_ground.c
                    survivors_ground_place(link, pos, 0.0f);
                    pos[0] += off[0], pos[2] += off[1];
                    const float size = (float)(1.0 + scfg.prop_size_spread * (2 * unit(h2, 1) - 1));
                    want(c, 1, s, i, j, pos, pick(blockers, nblockers, blockers_weight, unit(h, 3)), (float)(unit(h2, 0) * 6.2831853), size,
                         link, budget, off);
                }
    }
}

void survivors_props_tick(Ctx *c, uint64_t actor, int64_t now) {
    (void)actor;
    const int on = scfg.props && topdown_field && hos_survivors_arena() && survivors_tiled_map && !survivors_hub_leaving();
    if (!on || run_gen != survivors_run_gen) {   // (off the level, or the run started again: the game has dropped its actors)
        if (active) hos_log("survivors: props: off (made %u, found %u, lost %u, removed %u)", made, found, lost, removed);
        active = 0, run_gen = survivors_run_gen;
        forget_all();
        if (!on) return;
    }
    if (gen != scfg_gen || kinds_map != survivors_tiled_map) {
        gen = scfg_gen, kinds_map = survivors_tiled_map;
        nkinds = parse_kinds(survivors_map_kinds(), kinds, &kinds_weight);
        nblockers = parse_kinds(survivors_map_blockers(), blockers, &blockers_weight);
        load_seams();
        if (scfg.prop_seed) layout_seed = scfg.prop_seed;
        hos_log("survivors: props: %d kinds, %d blocker kinds, cell %.0f m, chance %.2f, radius %.0f m, seed %u", nkinds, nblockers,
                scfg.prop_cell, scfg.prop_chance, scfg.prop_radius, scfg.prop_seed);
    }
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    if (link[0] == 0 && link[1] == 0 && link[2] == 0) return;
    if (!active) {
        active = 1, seen_scroll[0] = survivors_scrolled[0], seen_scroll[1] = survivors_scrolled[1];
        made = found = lost = removed = 0;
        layout_seed = scfg.prop_seed ? scfg.prop_seed : (unsigned)mix((uint64_t)now);
        if (!layout_seed) layout_seed = 1;
        hos_log("survivors: props: layout seed %u%s", layout_seed, scfg.prop_seed ? "" : " (random: prop_seed=0)");
        hos_log("survivors: props: on, Link at %.1f %.1f %.1f", link[0], link[1], link[2]);
        test_boxes_due = scfg.test_boxes;
    }
    if (!(floor_y == floor_y) || link[1] < floor_y) floor_y = link[1];   // (the floor is flat: Link's lowest)
    static const float no_off[2] = {0, 0};
    static int64_t test_boxes_at;
    static float test_boxes_where[2], test_box_pos[16][3];
    static int test_box_n;
    const int boxes_asked = __atomic_exchange_n(&test_boxes_ask, 0, __ATOMIC_ACQ_REL);
    if (boxes_asked) test_boxes_due = boxes_asked, test_boxes_at = 0;
    if (test_boxes_due > 0 && test_boxes_at && now - test_boxes_at < 20000000000LL &&
        hypot(link[0] - test_boxes_where[0], link[2] - test_boxes_where[1]) < 10) {
        int kept = 0;
        for (int k = 0; k < test_box_n; k++) {   // the boxes are still there: watched again, found by name at their places
            if (find_prop(3, k, 0, 0, no_off)) continue;
            for (int i = 0; i < PROPS; i++) {
                if (props[i].live) continue;
                Prop *p = &props[i];
                memset(p, 0, sizeof *p);
                p->live = 1, p->seam = 3, p->a = k, p->name = "Obj_BrokenBox_A_01";
                memcpy(p->pos, test_box_pos[k], sizeof p->pos);
                kept++;
                break;
            }
        }
        hos_log("survivors: props: test boxes already made %.1f s ago here: not made again, %d watched again", (now - test_boxes_at) * 1e-9,
                kept);
        test_boxes_due = 0;
    }
    if (test_boxes_due > 0) {
        test_boxes_at = now, test_boxes_where[0] = link[0], test_boxes_where[1] = link[2];
        int budget = test_boxes_due, made_now = 0;
        test_box_n = 0;
        for (int k = 0; k < test_boxes_due; k++) {
            const double a = k * 6.2831853 / test_boxes_due;
            float pos[3] = {(float)(link[0] + 6 * sin(a)), link[1], (float)(link[2] + 6 * cos(a))};
            survivors_ground_place(link, pos, 0.0f);
            memcpy(test_box_pos[test_box_n++], pos, sizeof pos);
            made_now += want(c, 3, k, 0, 0, pos, "Obj_BrokenBox_A_01", (float)a, 1.0f, link, &budget, no_off);
        }
        hos_log("survivors: props: %d test boxes made 6 m round Link", made_now);
        test_boxes_due = 0;
    }

    // a scroll: the twins made at Link's new place take over; the props left 250 m behind go
    const float by[3] = {(float)(survivors_scrolled[0] - seen_scroll[0]), 0, (float)(survivors_scrolled[1] - seen_scroll[1])};
    if (by[0] != 0 || by[2] != 0) {
        seen_scroll[0] = survivors_scrolled[0], seen_scroll[1] = survivors_scrolled[1];
        const float by_off[2] = {by[0], by[2]};
        int moved = 0, remade = 0, retired = 0, taken = 0, dropped = 0;
        for (int i = 0; i < PROPS; i++) {
            Prop *p = &props[i];
            if (!p->live || is_twin(p)) continue;
            const int enemy = !strncmp(p->name, "Enemy_", 6);
            if (!enemy && p->seam != 3 && find_prop(p->seam, p->a, p->b, p->c, by_off)) {
                if (p->actor && sv_plausible(p->actor + 0x31c, 12)) survivors_actor_remove(c, p->actor, "prop"), removed++;
                p->live = 0, retired++;
                continue;
            }
            p->pos[0] += by[0], p->pos[2] += by[2];
            if (!p->actor || enemy || !sv_plausible(p->actor + 0x31c, 12)) continue;
            const int how = survivors_actor_shift(c, p->actor, by);
            if (p->seam != 3 && (how == 0 || !strncmp(p->name, "Obj_BrokenBox_", 14))) {   // (the drawn model stays: made again at the new place)
                survivors_actor_remove(c, p->actor, "prop"), removed++, remade++;
                p->live = 0;
            } else
                moved++;
        }
        for (int i = 0; i < PROPS; i++) {
            Prop *p = &props[i];
            if (!p->live || !is_twin(p)) continue;
            if (fabsf(p->off[0] - by[0]) < 1 && fabsf(p->off[1] - by[2]) < 1) {
                p->off[0] = 0, p->off[1] = 0, taken++;
                continue;
            }
            if (p->actor && sv_plausible(p->actor + 0x31c, 12)) survivors_actor_remove(c, p->actor, "prop"), removed++;
            p->live = 0, dropped++;
        }
        scroll_wait = now + 300000000LL;   // Link's actor holds his place before the scroll for a frame (survivors_link_pos)
        remake_due = remade > 0;
        hos_log("survivors: props: scrolled %.1f %.1f: %d twins took over, %d left behind removed, %d other twins removed; "
                "no twin: %d moved, %d to make again", by[0], by[2], taken, retired, dropped, moved, remade);
    }
    if (now < scroll_wait) return;
    if (now < next_tick || survivors_held) return;
    next_tick = now + 100000000LL;

    float offs[4][2] = {{0, 0}};
    const int noffs = 1 + twin_offsets(link, TWIN_LEAD, &offs[1]);
    int budget = remake_due ? 16 : MAKES_A_TICK;
    for (int o = 0; o < noffs; o++)
        place_all(c, link, offs[o], &budget);

    remake_due = 0;
    const double R = scfg.prop_radius;

    // find the actors made, drop the far ones
    for (int i = 0; i < PROPS; i++) {
        Prop *p = &props[i];
        if (!p->live) continue;
        const double away = hypot(p->pos[0] - p->off[0] - link[0], p->pos[2] - p->off[1] - link[2]);
        int stale = 0;
        if (is_twin(p)) {   // (a twin of a scroll Link has walked away from: 12 m past where it was made)
            float keep[3][2];
            const int nk = twin_offsets(link, TWIN_LEAD + 12, keep);
            stale = 1;
            for (int k = 0; k < nk; k++) stale &= !(fabsf(keep[k][0] - p->off[0]) < 1 && fabsf(keep[k][1] - p->off[1]) < 1);
        }
        if (away > R + 12 || stale) {
            if (p->actor) {   // (only an actor still in the list at its place: the game may have dropped it)
                uint64_t got[8];
                const int n = survivors_actors_named(c, p->name, p->pos, 3.0f, got, 8);
                for (int k = 0; k < n; k++)
                    if (got[k] == p->actor) survivors_actor_remove(c, p->actor, "prop"), removed++;
            }
            p->live = 0;
            continue;
        }
        if (p->actor && !is_twin(p) && !p->hit_at && !strncmp(p->name, "Obj_BrokenBox_", 14)) {   // life down to 0: broken, before its pieces are gone
            const uint64_t comp = sv_plausible(p->actor + 0x270, 8) ? recomp_load64(c, p->actor + 0x270) : 0;
            const uint64_t d = sv_plausible(comp + 0x2b8, 8) ? recomp_load64(c, comp + 0x2b8) : 0;   // damage component D, as pot_break
            const uint64_t l = d && sv_plausible(d + 0x1c10, 8) && recomp_load64(c, d + 0x18) == p->actor ? recomp_load64(c, d + 0x1c10) : 0;
            const int life = l && sv_plausible(l + 8, 4) ? (int)recomp_load32(c, l + 8) : -9999;
            static int told, unread;
            if (life > 0 && !p->life && told++ < 3) hos_log("survivors: props: %s life %d", p->name, life);
            if (life == -9999 && !unread++) hos_log("survivors: props: %s life not readable (D %#llx)", p->name, (unsigned long long)d);
            if (life > 0) p->life = life;
            else if (p->life && life > -9999) {
                p->hit_at = now;
                hos_log("survivors: props: %s at %.1f %.1f life %d -> %d (t %.2f s)", p->name, p->pos[0], p->pos[2], p->life, life, now * 1e-9);
                if (away < 30) survivors_loot_token(c, p->pos, "box");
            }
        }
        if (p->actor && !is_twin(p) && now >= p->check && !strncmp(p->name, "Obj_BrokenBox_", 14)) {   // gone from the list near Link: broken
            p->check = now + 100000000LL;
            static uint64_t got[256];
            const int n = survivors_actors_named(c, p->name, NULL, 0, got, 256);
            int there = 0;
            for (int k = 0; k < n && !there; k++) there = got[k] == p->actor;
            if (!there) {
                hos_log("survivors: props: %s at %.1f %.1f gone %.1f m from Link (t %.2f s)", p->name, p->pos[0], p->pos[2], away, now * 1e-9);
                if (away < 30 && !p->hit_at) survivors_loot_token(c, p->pos, "box");
                p->actor = 0, p->failed = 1;   // (the place stays held: no new box in this cell while Link is near)
                continue;
            }
        }
        if (p->failed || p->actor || p->tries >= FIND_TRIES || now < p->look) continue;
        p->look = now + 250000000LL, p->tries++;
        uint64_t got[8];
        const int n = survivors_actors_named(c, p->name, p->pos, 2.5f, got, 8);
        for (int k = 0; k < n && !p->actor; k++)
            if (!claimed(got[k])) p->actor = got[k], found++;
        if (!p->actor && p->tries == FIND_TRIES) {
            lost++;
            hos_log("survivors: props: %s at %.1f %.1f not found after %d looks", p->name, p->pos[0], p->pos[2], p->tries);
        }
    }
    if (now >= next_log) {
        next_log = now + 5000000000LL;
        int live = 0, with = 0;
        for (int i = 0; i < PROPS; i++) live += props[i].live, with += props[i].live && props[i].actor;
        hos_log("survivors: props: %d places held, %d with an actor; made %u, found %u, lost %u, removed %u", live, with, made, found,
                lost, removed);
    }
}
