#include "survivors.h"

static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }

#define CHASE_SIGHT 200.0f    // metres
#define CHASE_HEIGHT 50.0f    // metres up and down
#define CHASE_ATTACKERS 99    // enemies that may attack at once; the game's own value on some enemies
#define CHASE_ALL_ROUND -1.0f // degrees, as most of the game's TrackAngle values

static const char *chase_sarc_name(const uint8_t *b, size_t n, uint32_t i, uint32_t nfiles) {
    const uint32_t attr = rd32(b + 0x20 + 16 * (size_t)i + 4);
    const size_t at = 0x20 + 16 * (size_t)nfiles + 8 + 4 * (size_t)(attr & 0xffff);
    if (!(attr >> 24) || at >= n || !memchr(b + at, 0, n - at)) return "";
    return (const char *)b + at;
}

typedef struct { uint8_t *f; size_t n; uint32_t keys, nkeys; } Byml;

static const char *byml_key(const Byml *y, uint32_t key) {
    if (key >= y->nkeys) return "";
    const size_t at = (size_t)y->keys + rd32(y->f + y->keys + 4 + 4 * (size_t)key);
    return at < y->n && memchr(y->f + at, 0, y->n - at) ? (const char *)y->f + at : "";
}

static uint32_t byml_dict(const Byml *y, uint32_t at) {
    if ((size_t)at + 4 > y->n || y->f[at] != 0xc1) return 0;
    const uint32_t count = rd32(y->f + at) >> 8;
    return (size_t)at + 4 + 8 * (size_t)count <= y->n ? count : 0;
}

static int byml_float(uint8_t *e, float v) {
    if (e[3] != 0xd2) return 0;
    memcpy(e + 4, &v, 4);
    return 1;
}

static int byml_false(uint8_t *e) {
    if (e[3] != 0xd0) return 0;
    memset(e + 4, 0, 4);
    return 1;
}

static int sight_patch(const Byml *y, uint32_t at) {
    static const char *const far_keys[] = {"DiscoverHorizontalRange", "TrackHorizontalRange"};
    static const char *const high_keys[] = {"DiscoverVerticalRangeMax", "DiscoverVerticalCloseRangeMax", "TrackVerticalRangeMax", "TrackVerticalCloseRangeMax"};
    static const char *const low_keys[] = {"DiscoverVerticalRangeMin", "DiscoverVerticalCloseRangeMin", "TrackVerticalRangeMin", "TrackVerticalCloseRangeMin"};
    static const char *const angle_keys[] = {"DiscoverAngle", "TrackAngle"};
    const uint32_t count = byml_dict(y, at);
    int changed = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint8_t *e = y->f + at + 4 + 8 * (size_t)i;
        const char *k = byml_key(y, rd32(e) & 0xffffff);
        for (int q = 0; q < 2; q++) {
            if (!strcmp(k, far_keys[q])) changed += byml_float(e, CHASE_SIGHT);
            if (!strcmp(k, angle_keys[q])) changed += byml_float(e, CHASE_ALL_ROUND);
        }
        for (int q = 0; q < 4; q++) {
            if (!strcmp(k, high_keys[q])) changed += byml_float(e, CHASE_HEIGHT);
            if (!strcmp(k, low_keys[q])) changed += byml_float(e, -CHASE_HEIGHT);
        }
        if (!strcmp(k, "IgnoreGrassRange")) changed += byml_float(e, CHASE_SIGHT);
        if (!strcmp(k, "IsCastRayForSightOcclusion")) changed += byml_false(e);
    }
    return changed;
}

static int byml_true(uint8_t *e) {
    if (e[3] != 0xd0) return 0;
    const uint32_t one = 1;
    memcpy(e + 4, &one, 4);
    return 1;
}

static int byml_open(Byml *y, uint8_t *f, size_t n) {
    if (n < 0x10 || memcmp(f, "YB", 2)) return 0;
    *y = (Byml){f, n, rd32(f + 4), 0};
    if (!y->keys || (size_t)y->keys + 8 > n || f[y->keys] != 0xc2) return 0;
    y->nkeys = rd32(f + y->keys) >> 8;
    return (size_t)y->keys + 4 + 4 * ((size_t)y->nkeys + 1) <= n;
}

static int one_of(const char *k, const char *const *list, int n) {
    for (int i = 0; i < n; i++)
        if (!strcmp(k, list[i])) return 1;
    return 0;
}

// the enemy walks straight at its target: the tiled floor has no navigation mesh of its own
static int chase_walk(const Byml *y, uint32_t at, int depth, int tiled) {
    static const char *const path[] = {"UsePathFinding", "UsePathfinding", "IsUsePathFinding", "IsUsePathFindingAlt", "UnAttackPermissionUsePathFind", "AwayFromAlliesUsePathFind"};
    static const char *const reach[] = {"ForceAccessibleEvenIfPathFailed", "ForceAccessibleEvenIfClimb", "ForceAccessibleEvenIfSwim", "ForceAccessibleEvenIfRideOnFast"};
    if (depth > 10 || (size_t)at + 4 > y->n) return 0;
    const uint32_t count = rd32(y->f + at) >> 8;
    int changed = 0;
    if (y->f[at] == 0xc0) {
        const size_t base = (size_t)at + 4 + ((count + 3) & ~3u);
        if (base + 4 * (size_t)count > y->n) return 0;
        for (uint32_t i = 0; i < count; i++)
            if (y->f[at + 4 + i] == 0xc0 || y->f[at + 4 + i] == 0xc1) changed += chase_walk(y, rd32(y->f + base + 4 * (size_t)i), depth + 1, tiled);
        return changed;
    }
    const uint32_t entries = byml_dict(y, at);
    for (uint32_t i = 0; i < entries; i++) {
        uint8_t *e = y->f + at + 4 + 8 * (size_t)i;
        const char *k = byml_key(y, rd32(e) & 0xffffff);
        if (e[3] == 0xc0 || e[3] == 0xc1) changed += chase_walk(y, rd32(e + 4), depth + 1, tiled);
        else if (!strcmp(k, "AttackPermissionLimit") && e[3] == 0xd1 && rd32(e + 4) < CHASE_ATTACKERS) {
            const uint32_t all = CHASE_ATTACKERS;
            memcpy(e + 4, &all, 4);
            changed++;
        } else if (!tiled || scfg.chase_walk & 4) continue;
        else if (one_of(k, path, 6) && rd32(e + 4)) changed += byml_false(e);
        else if (one_of(k, reach, 4) && !rd32(e + 4)) changed += byml_true(e);
    }
    return changed;
}

#define CHASE_HOME 1.0e9f   // metres

// a scroll moves a rooted Baba off its home, and its brain has no child for the go-home verb 18 (notes/ghidra/crashes.md)
static int chase_home(const Byml *y, uint32_t at) {
    const uint32_t entries = byml_dict(y, at);
    for (uint32_t i = 0; i < entries; i++) {
        uint8_t *e = y->f + at + 4 + 8 * (size_t)i;
        if (!strcmp(byml_key(y, rd32(e) & 0xffffff), "HomeReturnDist")) return byml_float(e, CHASE_HOME);
    }
    return 0;
}

/* (chase_stuck: Gohma_Larva, Floormaster_Little) a battle step (ActionSeq_MoveToAndAttack) holds an enemy that came within
   ActionDist (plus its reach) of Link until he is MoveStartDist (plus reach) off: 6 m for the larva, 100 m for the hand,
   which then stands turned to him while he stays within that. Here it walks again 1 m past ActionDist */
#define CHASE_RESTART 1.0f
static int chase_restart(const Byml *y, uint32_t at, int depth, float *was, float *now) {
    if (depth > 10 || (size_t)at + 4 > y->n) return 0;
    const uint32_t count = rd32(y->f + at) >> 8;
    int changed = 0;
    if (y->f[at] == 0xc0) {
        const size_t base = (size_t)at + 4 + ((count + 3) & ~3u);
        if (base + 4 * (size_t)count > y->n) return 0;
        for (uint32_t i = 0; i < count; i++)
            if (y->f[at + 4 + i] == 0xc0 || y->f[at + 4 + i] == 0xc1) changed += chase_restart(y, rd32(y->f + base + 4 * (size_t)i), depth + 1, was, now);
        return changed;
    }
    const uint32_t entries = byml_dict(y, at);
    uint8_t *act = NULL, *start = NULL;
    for (uint32_t i = 0; i < entries; i++) {
        uint8_t *e = y->f + at + 4 + 8 * (size_t)i;
        const char *k = byml_key(y, rd32(e) & 0xffffff);
        if (e[3] == 0xc0 || e[3] == 0xc1) changed += chase_restart(y, rd32(e + 4), depth + 1, was, now);
        else if (e[3] == 0xd2 && !strcmp(k, "ActionDist")) act = e;
        else if (e[3] == 0xd2 && !strcmp(k, "MoveStartDist")) start = e;
    }
    if (act && start) {
        float a, s;
        memcpy(&a, act + 4, 4), memcpy(&s, start + 4, 4);
        if (s > a + CHASE_RESTART) *was = s, *now = a + CHASE_RESTART, changed += byml_float(start, a + CHASE_RESTART);
    }
    return changed;
}

static const char *byml_string(const Byml *y, uint32_t i) {
    const uint32_t at = rd32(y->f + 8);
    if (!at || (size_t)at + 8 > y->n || y->f[at] != 0xc2 || i >= rd32(y->f + at) >> 8 || (size_t)at + 4 + 4 * ((size_t)i + 2) > y->n) return "";
    const size_t s = (size_t)at + rd32(y->f + at + 4 + 4 * (size_t)i);
    return s < y->n && memchr(y->f + s, 0, y->n - s) ? (const char *)y->f + s : "";
}

// the blackboard's start values: no slow-down or wall stop from the navigation mesh, which the tiled floor has not
static int chase_free(const Byml *y, int steps) {
    static const char *const keys[] = {"DisableDecelerationAllWhenMovingLOS", "DisableDecelerationAngleDiff", "ForceInvalidFrontWallCheck", "IsPathfindingUserNoCalc"};
    const uint32_t root = rd32(y->f + 12), n = byml_dict(y, root);
    int changed = 0;
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t *e = y->f + root + 4 + 8 * (size_t)i;
        const uint32_t at = rd32(e + 4);
        if (e[3] != 0xc0 || strcmp(byml_key(y, rd32(e) & 0xffffff), "BlackboardParamBoolArray") || (size_t)at + 4 > y->n) continue;
        const uint32_t count = rd32(y->f + at) >> 8;
        const size_t base = (size_t)at + 4 + ((count + 3) & ~3u);
        if (base + 4 * (size_t)count > y->n) continue;
        for (uint32_t k = 0; k < count; k++) {
            const uint32_t d = rd32(y->f + base + 4 * (size_t)k), fields = byml_dict(y, d);
            uint8_t *init = NULL;
            int wanted = 0;
            for (uint32_t q = 0; q < fields; q++) {
                uint8_t *fe = y->f + d + 4 + 8 * (size_t)q;
                const char *key = byml_key(y, rd32(fe) & 0xffffff);
                if (!strcmp(key, "InitVal")) init = fe;
                else if (!strcmp(key, "BBKey") && fe[3] == 0xa0)
                    for (int w = 0; w < 4; w++)
                        if (steps & (w < 3 ? 1 : 2) && !strcmp(byml_string(y, rd32(fe + 4)), keys[w])) wanted = 1;
            }
            if (wanted && init) changed += byml_true(init);
        }
    }
    return changed;
}

static int chase_sight(uint8_t *f, size_t n) {
    Byml y;
    if (!byml_open(&y, f, n)) return 0;
    const uint32_t root = rd32(f + 12), count = byml_dict(&y, root);
    int changed = 0;
    for (uint32_t i = 0; i < count; i++) {
        uint8_t *e = f + root + 4 + 8 * (size_t)i;
        const char *k = byml_key(&y, rd32(e) & 0xffffff);
        const uint32_t child = rd32(e + 4);
        if (!strcmp(k, "SightParam") && e[3] == 0xc1) changed += sight_patch(&y, child);
        else if (!strcmp(k, "CustomSightParam") && e[3] == 0xc1) {
            const uint32_t kinds = byml_dict(&y, child);
            for (uint32_t q = 0; q < kinds; q++) {
                const uint8_t *ce = f + child + 4 + 8 * (size_t)q;
                if (ce[3] == 0xc1) changed += sight_patch(&y, rd32(ce + 4));
            }
        } else if (!strcmp(k, "DisableIfInsideEnemyForbidArea") || !strcmp(k, "NoReceiveEmitInEnemyForbidArea"))
            changed += byml_false(e);
    }
    return changed;
}

static const char *ainb_str(const uint8_t *b, size_t n, uint32_t sp, uint32_t off) {
    const size_t at = (size_t)sp + off;
    return at < n && memchr(b + at, 0, n - at) ? (const char *)b + at : "";
}

// AINB layout: triforce-tools\ainb\ainb_dump.py
static int chase_no_leash(uint8_t *b, size_t n) {
    static const char *const pairs[][2] = {{"IsOutOfTerritory", "InsideTerritory"},
                                           {"IsOutOfRoom", "IsInRoom"},
                                           {"NeedToReturnToHomePosition", "NoNeedToReturnToHomePosition"}};
    if (n < 0x74) return 0;
    const uint32_t ver = rd32(b + 4);
    if (ver < 0x407 || ver > 0x408) return 0;
    const uint32_t ncmd = rd32(b + 0xc), nnode = rd32(b + 0x10), sp = rd32(b + 0x24);
    const size_t nodes = 0x74 + 0x18 * (size_t)ncmd;
    if (nnode > 4096 || nodes + 0x3c * (size_t)nnode > n || sp >= n) return 0;
    int changed = 0;
    for (uint32_t j = 0; j < nnode; j++) {
        const uint32_t body = rd32(b + nodes + 0x3c * (size_t)j + 0x14);
        if ((size_t)body + 0xa4 > n) continue;
        const uint8_t count = b[body + 0x90 + 2 * 2], base = b[body + 0x90 + 2 * 2 + 1];   // plug type 2: the children
        if ((size_t)body + 0xa4 + 4 * ((size_t)base + count) > n) continue;
        for (int p = 0; p < 3; p++) {
            uint8_t *out = NULL, *in = NULL;
            for (int q = 0; q < count; q++) {
                const uint32_t at = rd32(b + body + 0xa4 + 4 * (size_t)(base + q));
                if ((size_t)at + 8 > n) break;
                const char *label = ainb_str(b, n, sp, rd32(b + at + 4));
                if (!strcmp(label, pairs[p][0])) out = b + at;
                else if (!strcmp(label, pairs[p][1])) in = b + at;
            }
            if (out && in && memcmp(out, in, 4)) memcpy(out, in, 4), changed++;
        }
    }
    return changed;
}

// every enemy pack holds these files under the same path, and the game keeps one copy of a path
static int chase_shared(const char *name) {
    const char *base = strrchr(name, '/');
    base = base ? base + 1 : name;
    return !strncmp(name, "Component/Blackboard/BlackboardParamTable/", 42) || !strncmp(base, "EnemyBase_", 10) || !strncmp(base, "Default.", 8);
}

// the two enemy tables that packs of other actors hold too: Npc_SkullChild_*, Npc_SkullDad, a Hylian, Twinrova's fields
static int chase_base_table(const char *name) {
    if (strncmp(name, "Component/Blackboard/BlackboardParamTable/", 42)) return 0;
    return !strncmp(name + 42, "EnemyBase_BSA.", 14) || !strncmp(name + 42, "PathFindingUserEnemyBase.", 25);
}

int survivors_chase_unpacked(uint8_t *b, size_t n, uint32_t nfiles) {
    static volatile LONG told;
    if (!scfg.chase) return 0;
    const char *enemy = NULL, *actor = NULL;
    for (uint32_t i = 0; i < nfiles && !enemy; i++) {
        const char *name = chase_sarc_name(b, n, i, nfiles);
        if (!strncmp(name, "Actor/Enemy_", 12)) enemy = name + 6;
        else if (!actor && !strncmp(name, "Actor/", 6)) actor = name + 6;
    }
    const uint32_t data_off = rd32(b + 0xc);
    int sight = 0, leash = 0, walk = 0, stuck_fix = 0, base = 0;
    float start_was = 0, start_now = 0;
    const int stuck = enemy && scfg.chase_stuck && (!strncmp(enemy, "Enemy_Gohma_Larva.", 18) || !strncmp(enemy, "Enemy_Floormaster_Little.", 25));
    // IsPathfindingUserNoCalc skips the path step whose ground-mesh check forces verb 40 (stand) when it fails
    const int base_steps = (scfg.scroll_map[0] ? scfg.chase_walk : 0) | (scfg.chase_stuck ? 2 : 0);
    for (uint32_t i = 0; i < nfiles; i++) {
        const uint32_t start = rd32(b + 0x20 + 16 * (size_t)i + 8), end = rd32(b + 0x20 + 16 * (size_t)i + 12);
        if (start > end || (size_t)data_off + end > n || end - start < 4) continue;
        uint8_t *f = b + data_off + start;
        const char *name = chase_sarc_name(b, n, i, nfiles);
        Byml y;
        if (chase_base_table(name)) {
            if (byml_open(&y, f, end - start)) base += chase_free(&y, base_steps);
        } else if (!enemy) continue;
        else if (!memcmp(f, "AIB ", 4)) leash += chase_no_leash(f, end - start);
        else {
            const int tiled = chase_shared(name) ? scfg.scroll_map[0] != 0 : survivors_tiled_map;
            if (!strncmp(name, "Component/PerceptionReceiverParam/", 34)) sight += chase_sight(f, end - start);
            else if ((tiled || stuck) && !strncmp(name, "Component/Blackboard/BlackboardParamTable/", 42)) {
                if (byml_open(&y, f, end - start)) {
                    if (tiled) walk += chase_free(&y, scfg.chase_walk);
                    if (stuck && !(tiled && scfg.chase_walk & 2)) stuck_fix += chase_free(&y, 2);
                }
            } else if ((!strncmp(name, "Game/BSA/ActionSeqContainer/", 28) || !strncmp(name, "Game/BSA/ActionVerbContainerSelector/", 37) ||
                                             strstr(name, "EnemyCommonParam")) && byml_open(&y, f, end - start)) {
                walk += chase_walk(&y, rd32(f + 12), 0, tiled);
                if (strstr(name, "EnemyCommonParam/Enemy_Dekubaba")) leash += chase_home(&y, rd32(f + 12));
                if (stuck && !strncmp(name, "Game/BSA/ActionSeqContainer/", 28)) stuck_fix += chase_restart(&y, rd32(f + 12), 0, &start_was, &start_now);
            }
        }
    }
    if (!enemy) {
        if (base && InterlockedIncrement(&told) <= 60)
            hos_log("survivors: chase: %s: %d values changed in the enemy tables this pack holds too", actor ? actor : "a pack with no actor file", base);
        return base > 0;
    }
    if ((sight || leash || walk || base) && InterlockedIncrement(&told) <= 60)
        hos_log("survivors: chase: %s: %d sight values, %d territory, room or home choices, %d path values changed (%d of them in the two tables every enemy shares)",
                enemy, sight, leash, walk + base, base);
    static volatile LONG told_stuck;
    if (stuck && InterlockedIncrement(&told_stuck) <= 20)
        hos_log("survivors: chase: %s: stuck fix, %d values changed (walks again past reach + %.1f m, was %.1f)", enemy, stuck_fix, start_now, start_was);
    return sight + leash + walk + stuck_fix + base > 0;
}

#define CHASE_ANGLES 32
#define CHASE_TAU 6.283185307
static float chase_edge[CHASE_ANGLES];   // metres from Link to just off the screen, by angle (atan2(x, z))
static volatile int64_t chase_edge_at;

static int off_screen(const float pos[3]) {
    float ndc[2];
    for (int up = 0; up <= 2; up += 2)
        if (survivors_ndc(pos, up, ndc) && fabsf(ndc[0]) < 1.1f && fabsf(ndc[1]) < 1.1f) return 0;
    return 1;
}

void survivors_chase_hud(void) {
    if (!scfg.chase) return;
    for (int i = 0; i < CHASE_ANGLES; i++) {
        const double a = CHASE_TAU * i / CHASE_ANGLES;
        float r = 8;
        for (; r < 45; r += 1.5f) {
            const float pos[3] = {survivors_link_pos[0] + r * (float)sin(a), survivors_link_pos[1], survivors_link_pos[2] + r * (float)cos(a)};
            if (off_screen(pos)) break;
        }
        chase_edge[i] = r;
    }
    chase_edge_at = hos_now_ns();
}

static double edge_at(double angle) {
    const int i = (int)floor(angle / CHASE_TAU * CHASE_ANGLES + 0.5);
    return chase_edge[((i % CHASE_ANGLES) + CHASE_ANGLES) % CHASE_ANGLES];
}

static double rand01(void) {
    static uint32_t s = 0x7f4a7c15u;
    s ^= s << 13, s ^= s >> 17, s ^= s << 5;
    return (s & 0xffffff) / (double)0x1000000;
}

// (test) every 2 s: each live enemy's place, distance from Link and 2 s move; a line a kind with how many stood
#define DIAG_EVERY_NS 2000000000LL
#define DIAG_SLOTS 256
static struct { uint64_t actor; float pos[3]; } diag_last[DIAG_SLOTS];

#define CHASE_WATCH 64
#define CHASE_EVERY_NS 250000000LL
#define CHASE_AWAY_NS 1000000000LL
#define CHASE_MOVES 4    // a check
#define CHASE_TRIES 3    // moves that did not bring it near, then a normal enemy is removed
#define CHASE_FAR_MIN 25.0
#define CHASE_FAR_MAX 60.0   // under SCROLL_RADIUS in survivors_scroll.c
static struct { uint64_t actor; int64_t away, seen; int tries; } watch[CHASE_WATCH];

#define CHASE_HOME_PLACE 5000.0f   // metres: a home farther off is not a place
// the home the game's getter main+0xd6dfe0 reads: actor +0x2ec, or a room's or nest's when bit 1 of +0x519 is set
static void chase_home_on_link(uint64_t a, const char *name, const float link[3], const float pos[3]) {
    static char told[32][48];
    static int ntold;
    if (!sv_plausible(a + 0x2ec, 12) || !sv_plausible(a + 0x519, 1)) return;
    float home[3];
    memcpy(home, A64_PTR(a + 0x2ec), sizeof home);
    int place = 1;
    for (int k = 0; k < 3; k++) place &= isfinite(home[k]) && fabsf(home[k]) < CHASE_HOME_PLACE;
    const int elsewhere = *(const uint8_t *)A64_PTR(a + 0x519) >> 1 & 1;
    int k = 0;
    while (k < ntold && strcmp(told[k], name)) k++;
    if (k == ntold && ntold < 32) {
        memcpy(told[ntold++], name, sizeof told[0]);
        hos_log("survivors: chase: home of %s %#llx was %.1f %.1f %.1f, it stood at %.1f %.1f %.1f: %s", name, (unsigned long long)a,
                home[0], home[1], home[2], pos[0], pos[1], pos[2],
                elsewhere ? "kept by a room or nest (+0x519 bit 1), left" : place ? "put on Link from now on" : "not a place, left");
    }
    if (place && !elsewhere) memcpy(A64_PTR(a + 0x2ec), link, sizeof home);
}

void survivors_chase_tick(Ctx *c, uint64_t actor, int64_t now) {
    int survivors_editor_editing(void);   // ((level editor) nothing to chase while a level is edited)
    if (survivors_editor_editing()) return;
    static int64_t next;
    static double last[2], heading;
    static int told, moving;
    if (now < next) return;
    next = now + CHASE_EVERY_NS;
    if (!scfg.chase || !actor || survivors_held || survivors_boss_room() || !hos_survivors_arena() || !survivors_playing() ||
        now - chase_edge_at > 500000000LL)
        return;
    const uint64_t events = oot_singleton(c, OOT_EVENTMGR_SLOT);
    if (events && recomp_load64(c, events + 104)) return;
    float link[3];
    for (int k = 0; k < 3; k++) link[k] = oot_load_float(c, actor + 0x31c + 4 * (uint64_t)k);
    const double lx = link[0] - survivors_scrolled[0], lz = link[2] - survivors_scrolled[1];
    const double dx = lx - last[0], dz = lz - last[1], step = hypot(dx, dz);
    last[0] = lx, last[1] = lz;
    moving = step > 0.3 && step < 10;
    if (moving) heading = atan2(dx, dz);

    uint64_t got[256];
    const int n = survivors_actors_named(c, "Enemy_", NULL, 0, got, 256);
    int moves = 0, traced = 0;
    static int64_t trace_next;
    static int traces;
    const int trace = now >= trace_next && traces < 400;
    if (trace) trace_next = now + 1000000000LL;
    static int64_t diag_next;
    const int diag = now >= diag_next;
    const double run_s = survivors_run_seconds();
    const int mm = run_s < 0 ? 0 : (int)run_s / 60, ss = run_s < 0 ? 0 : (int)run_s % 60;
    char kinds[16][48];
    int kind_n[16], kind_still[16], nkinds = 0;
    if (diag) diag_next = now + DIAG_EVERY_NS;
    for (int i = 0; i < n; i++) {
        int alive = 0, boss = 0;
        char name[48] = "";
        AcquireSRWLockShared(&sv_foe_lock);
        int64_t newest = 0;
        for (int k = 0; k < SV_FOES; k++) {
            const SvFoe *f = &sv_foes[k];
            if (f->actor != got[i] || !f->enemy || f->seen <= newest) continue;
            newest = f->seen, alive = !f->dead, boss = f->chest;
            memcpy(name, f->name, sizeof name);
        }
        ReleaseSRWLockShared(&sv_foe_lock);
        char real[48];
        if (!alive || !sv_actor_name(c, got[i], real) || strcmp(real, name)) continue;
        float pos[3];
        for (int k = 0; k < 3; k++) pos[k] = oot_load_float(c, got[i] + 0x31c + 4 * (uint64_t)k);
        const double ex = pos[0] - link[0], ez = pos[2] - link[2], dist = hypot(ex, ez);
        if (diag) {
            int s = -1, free_s = -1;
            for (int k = 0; k < DIAG_SLOTS && s < 0; k++) {
                if (diag_last[k].actor == got[i]) s = k;
                else if (free_s < 0 && !diag_last[k].actor) free_s = k;
            }
            double moved = -1;
            if (s >= 0) moved = hypot(pos[0] - diag_last[s].pos[0], pos[2] - diag_last[s].pos[2]);
            else s = free_s >= 0 ? free_s : (int)(got[i] >> 4) % DIAG_SLOTS;
            diag_last[s].actor = got[i];
            memcpy(diag_last[s].pos, pos, sizeof pos);
            hos_log("survivors: chase: diag %02d:%02d %s %#llx at %.1f %.1f %.1f, %.1f m from Link, moved %.1f m", mm, ss, name,
                    (unsigned long long)got[i], pos[0], pos[1], pos[2], dist, moved);
            int k = 0;
            while (k < nkinds && strcmp(kinds[k], name)) k++;
            if (k == nkinds && nkinds < 16) memcpy(kinds[nkinds], name, sizeof kinds[0]), kind_n[nkinds] = kind_still[nkinds] = 0, nkinds++;
            if (k < nkinds) kind_n[k]++, kind_still[k] += moved >= 0 && moved < 0.5 && dist > 4;
        }
        if (trace && traced < 8) {
            traced++, traces++;
            hos_log("survivors: chase: trace %s %#llx at %.1f %.1f %.1f, %.1f m from Link", name, (unsigned long long)got[i], pos[0], pos[1], pos[2], dist);
        }
        if (!strncmp(name, "Enemy_Dekubaba", 14)) continue;   // rooted: survivors_props.c puts them, nothing moves or removes them
        chase_home_on_link(got[i], name, link, pos);
        double limit = edge_at(atan2(ex, ez)) * (boss ? scfg.chase_boss_far : scfg.chase_far);
        limit = limit < CHASE_FAR_MIN ? CHASE_FAR_MIN : limit > CHASE_FAR_MAX ? CHASE_FAR_MAX : limit;
        int w = -1, spare = 0;
        for (int k = 0; k < CHASE_WATCH; k++) {
            if (watch[k].actor == got[i]) w = k;
            if (watch[k].seen < watch[spare].seen) spare = k;
        }
        if (dist <= limit) {
            if (w >= 0) memset(&watch[w], 0, sizeof watch[w]);
            continue;
        }
        if (w < 0 || now - watch[w].seen > 2000000000LL) {
            if (w < 0) w = spare;
            watch[w].actor = got[i], watch[w].away = now, watch[w].tries = 0;
        }
        watch[w].seen = now;
        if (now - watch[w].away < CHASE_AWAY_NS || moves >= CHASE_MOVES) continue;
        moves++;
        watch[w].away = now;
        if (watch[w].tries >= CHASE_TRIES && !boss) {
            survivors_actor_remove(c, got[i], name);
            watch[w].tries = 0;
            if (told++ < 60) hos_log("survivors: chase: %s stayed %.0f m away after %d moves: removed", name, dist, CHASE_TRIES);
            continue;
        }
        float to[3];
        int found = 0;
        for (int t = 0; t < 8 && !found; t++) {
            const double a = moving && t < 6 ? heading + (rand01() - 0.5) * 2.4 : rand01() * CHASE_TAU;
            const double r = edge_at(a) + 1 + 3 * rand01();
            to[0] = link[0] + (float)(r * sin(a)), to[1] = link[1] + 1.0f, to[2] = link[2] + (float)(r * cos(a));
            found = survivors_ground_place(link, to, 1.0f);
        }
        if (!found) continue;
        watch[w].tries++;
        const float by[3] = {to[0] - pos[0], to[1] - pos[1], to[2] - pos[2]};
        survivors_actor_shift(c, got[i], by);
        if (told++ < 60)
            hos_log("survivors: chase: %s%s was %.0f m away (limit %.0f): put %.0f m from Link", name, boss ? " (boss)" : "", dist, limit,
                    hypot(to[0] - link[0], to[2] - link[2]));
    }
    for (int k = 0; diag && k < nkinds; k++)
        hos_log("survivors: chase: diag %02d:%02d kind %s: %d alive, %d stood still over 4 m from Link", mm, ss, kinds[k], kind_n[k], kind_still[k]);
}
