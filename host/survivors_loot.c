#include "survivors.h"

/* ((Survivors) Loot: what the game's enemies drop, and pots.
   - The game's own drops: an enemy, a pot or grass may leave a rupee, a heart, Deku nuts, seeds or a stick, a magic jar,
     arrows or a bomb. In a run only our own items should be there (survivors_loot_ours: the XP rupees, the pot drops), so
     each 0.15 s every actor of those kinds that we did not make is removed. game_drops=1 keeps
     them all. Log: survivors: loot: removed
   - Pots: about every pot_every seconds (half to one and a half times), with fewer than pot_max standing, the game's pot
     (POT_ACTOR) is made pot_ring_min to pot_ring_max metres from Link. Any of our attacks breaks it at once (1 hit): the
     host's sword swing (the same reach and arc as survivors_combat.c's hit test), a boomerang or a seed within 1.3 m, Din's
     Fire within 4 m; a bomb's blast is the game's own, and a pot whose actor is gone near Link counts as broken. A broken
     pot asks the game's own damage queue for one hit (its shatter), and is removed 0.4 s later if it still stands. It drops a
     Gold Skulltula token (pot_token of them) or a heart. Logs: survivors: pot: */

#define OURS_WINDOW_NS 3000000000LL
#define OURS_RADIUS 2.5
#define KNOWN 512
#define SCAN_MAX 2048
#define POTS 8
#define POT_ACTOR "Obj_Pot_A_01"
#define POT_FIND_TRIES 20
#define POT_SCROLL_RADIUS 70.0   // as survivors_scroll.c's SCROLL_RADIUS
#define LOOT_SPOTS 16

typedef struct {
    int live, made, tries, broken;
    float pos[3];
    uint64_t actor;
    int64_t look, broke_at, check;
} Pot;

static Pot pots[POTS];
static struct { char name[24]; float pos[3]; int64_t at; } spots[LOOT_SPOTS];   // our own items just made: claimed by the first actor seen there
static int spot_next;
static SRWLOCK spot_lock = SRWLOCK_INIT;
static struct { uint64_t a; int ours, scan; } known[KNOWN];   // drop actors seen in the last scan
static int known_n, scan_n;
static int64_t next_pot, next_item_check;   // (0: a new run)
static uint32_t loot_rng = 0x2545f491u;

static double loot_rand01(void) {
    loot_rng ^= loot_rng << 13, loot_rng ^= loot_rng >> 17, loot_rng ^= loot_rng << 5;
    return (loot_rng & 0xffffff) / (double)0x1000000;
}

static double flat_dist(const float a[3], const float b[3]) { return hypot(a[0] - b[0], a[2] - b[2]); }

/* ---- the game's own drops ---- */

void survivors_loot_ours(const char *name, const float pos[3]) {
    AcquireSRWLockExclusive(&spot_lock);
    snprintf(spots[spot_next].name, sizeof spots[spot_next].name, "%s", name);
    memcpy(spots[spot_next].pos, pos, sizeof spots[spot_next].pos);
    spots[spot_next].at = hos_now_ns();
    spot_next = (spot_next + 1) % LOOT_SPOTS;
    ReleaseSRWLockExclusive(&spot_lock);
}

// 1: a spot of ours with this name made here a moment ago (the spot is used up)
static int ours_claim(const char *name, const float at[3], int64_t now) {
    int got = 0;
    AcquireSRWLockExclusive(&spot_lock);
    for (int k = 0; k < LOOT_SPOTS && !got; k++)
        if (spots[k].at && now - spots[k].at < OURS_WINDOW_NS && !strcmp(spots[k].name, name) && flat_dist(spots[k].pos, at) < OURS_RADIUS &&
            fabs(spots[k].pos[1] - at[1]) < 4.0)
            spots[k].at = 0, got = 1;
    ReleaseSRWLockExclusive(&spot_lock);
    return got;
}

static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }

// the text of a SARC's file i, "" when out of bounds
static const char *sarc_name(const uint8_t *b, size_t n, uint32_t i, uint32_t nfiles) {
    const uint32_t attr = rd32(b + 0x20 + 16 * (size_t)i + 4);
    const size_t at = 0x20 + 16 * (size_t)nfiles + 8 + 4 * (size_t)(attr & 0xffff);
    if (!(attr >> 24) || at >= n || !memchr(b + at, 0, n - at)) return "";
    return (const char *)b + at;
}

int survivors_drops_pack(const uint8_t *b, size_t n, uint32_t nfiles) {
    if (scfg.game_drops) return 0;
    for (uint32_t i = 0; i < nfiles; i++) {
        const char *name = sarc_name(b, n, i, nfiles);
        if (!strncmp(name, "Actor/Enemy_", 12) || !strncmp(name, "Actor/Weapon_Poe", 16) ||
            !strncmp(name, "Actor/Obj_Pot_", 14) || !strncmp(name, "Actor/Obj_BrokenBox_", 20) || !strncmp(name, "Drop/DropSubTable/", 18))
            return 1;
    }
    return 0;
}

// The box's shape (BYML): its string Filter_CameraSight becomes Wall_NoClamber, the preset Obj_BrokenRock_A_02 has, so Link does not climb it
static int box_no_climb(const char *name, uint8_t *f, size_t fn) {
    static const char from[] = "Filter_CameraSight", to[] = "Wall_NoClamber";
    if (strcmp(name, "Phive/ShapeParam/Obj_BrokenBox_A_04__Physical.phive__ShapeParam.bgyml") || fn < 0x10 || memcmp(f, "YB", 2)) return 0;
    const uint32_t st = rd32(f + 8);
    if (!st || (size_t)st + 4 > fn || f[st] != 0xc2) return 0;
    const uint32_t count = rd32(f + st) >> 8;
    if ((size_t)st + 4 + 4 * ((size_t)count + 1) > fn) return 0;
    for (uint32_t k = 0; k < count; k++) {
        const size_t at = (size_t)st + rd32(f + st + 4 + 4 * k);
        if (at + sizeof from > fn || memcmp(f + at, from, sizeof from)) continue;
        memset(f + at, 0, sizeof from);
        memcpy(f + at, to, sizeof to);
        hos_log("survivors: box: its shape's Filter_CameraSight preset renamed Wall_NoClamber (Link does not climb it)");
        return 1;
    }
    return 0;
}

static int byml_key_is(const uint8_t *f, size_t fn, uint32_t keys, uint32_t nkeys, uint32_t key, const char *want, size_t len) {
    if (key >= nkeys) return 0;
    const size_t text = (size_t)keys + rd32(f + keys + 4 + 4 * key);
    return text + len <= fn && !memcmp(f + text, want, len);
}

static int candidate_heart(uint8_t *f, size_t fn, uint32_t keys, uint32_t nkeys, uint32_t node) {
    static const uint32_t heart = 1872319531u;   // DropTable_Obj_Heart's Type
    if ((size_t)node + 4 > fn || f[node] != 0xc1) return 0;
    const uint32_t n = rd32(f + node) >> 8, strs = rd32(f + 8);
    if ((size_t)node + 4 + 8 * (size_t)n > fn) return 0;
    uint8_t *type = NULL;
    for (uint32_t k = 0; k < n; k++) {
        uint8_t *e = f + node + 4 + 8 * k;
        const uint32_t key = rd32(e) & 0xffffff, v = rd32(e + 4);
        if (e[3] == 0xd3 && byml_key_is(f, fn, keys, nkeys, key, "Type", 5)) type = e + 4;
        if (e[3] == 0xa0 && byml_key_is(f, fn, keys, nkeys, key, "DropActorName", 14)) {
            if (!strs || (size_t)strs + 8 + 4 * (size_t)v > fn) return 0;
            const size_t text = (size_t)strs + rd32(f + strs + 4 + 4 * v);
            if (text >= fn || f[text]) return 0;
        }
    }
    if (!type || rd32(type) == heart) return 0;
    memcpy(type, &heart, 4);
    return 1;
}

// Empties the "Items" lists of a drop sub table (BYML), as the game's own DropTable_None has it; its single candidates drop a heart
int survivors_drops_empty(const uint8_t *b, size_t n, uint32_t i, uint32_t nfiles, uint8_t *f, size_t fn) {
    if (box_no_climb(sarc_name(b, n, i, nfiles), f, fn)) return 1;
    if (strncmp(sarc_name(b, n, i, nfiles), "Drop/DropSubTable/", 18) || fn < 0x10 || memcmp(f, "YB", 2)) return 0;
    const uint32_t keys = rd32(f + 4), root = rd32(f + 12);
    if (!keys || (size_t)keys + 8 > fn || (size_t)root + 4 > fn || f[keys] != 0xc2 || f[root] != 0xc1) return 0;
    const uint32_t nkeys = rd32(f + keys) >> 8, count = rd32(f + root) >> 8;
    if ((size_t)keys + 4 + 4 * ((size_t)nkeys + 1) > fn || (size_t)root + 4 + 8 * (size_t)count > fn) return 0;
    int changed = 0;
    for (uint32_t k = 0; k < count; k++) {
        const uint8_t *e = f + root + 4 + 8 * k;
        const uint32_t key = rd32(e) & 0xffffff, at = rd32(e + 4);
        if (!byml_key_is(f, fn, keys, nkeys, key, "Items", 5)) continue;
        if (e[3] == 0xc0 && (size_t)at + 4 <= fn && f[at] == 0xc0 && rd32(f + at) >> 8) {
            memset(f + at + 1, 0, 3);   // the list's 24-bit length
            changed = 1;
        } else if (e[3] == 0xc1)
            changed |= candidate_heart(f, fn, keys, nkeys, at);
    }
    return changed;
}

static int drop_kind(const char *n) {
    static const char *const kinds[] = {"Obj_Heart", "Obj_DekuNut", "Obj_DekuSeed", "Obj_DekuStick", "Obj_MagicJar", "Obj_ArrowBundle",
                                        "Obj_Arrow_", "Obj_Bomb", "Obj_Fairy", "Obj_Rupee_", "Obj_Token_Gold"};
    if (strstr(n, "_Piece") || strstr(n, "_Container")) return 0;
    for (unsigned k = 0; k < sizeof kinds / sizeof kinds[0]; k++)
        if (!strncmp(n, kinds[k], strlen(kinds[k]))) return 1;
    return 0;
}

static void drops_tick(Ctx *c, int64_t now) {
    static int64_t next;
    if (now < next) return;
    next = now + 150000000LL;
    static uint64_t got[SCAN_MAX];
    const int n = survivors_actors_named(c, "Obj_", NULL, 0, got, SCAN_MAX);
    scan_n++;
    for (int i = 0; i < n; i++) {
        int k = 0;
        while (k < known_n && known[k].a != got[i]) k++;
        if (k < known_n) {
            known[k].scan = scan_n;
            continue;
        }
        char name[48];
        if (!sv_actor_name(c, got[i], name) || !drop_kind(name)) continue;
        const float at[3] = {oot_load_float(c, got[i] + 0x31c), oot_load_float(c, got[i] + 0x320), oot_load_float(c, got[i] + 0x324)};
        if (!isfinite(at[0]) || !isfinite(at[1]) || !isfinite(at[2]) || (at[0] == 0 && at[1] == 0 && at[2] == 0)) continue;   // (not placed yet)
        const int ours = ours_claim(name, at, now);
        if (known_n < KNOWN) known[known_n].a = got[i], known[known_n].ours = ours, known[known_n].scan = scan_n, known_n++;
        if (ours) continue;
        survivors_actor_remove(c, got[i], name);
        static int told;
        if (told < 60) told++, hos_log("survivors: loot: removed the game's drop %s at %.1f %.1f %.1f", name, at[0], at[1], at[2]);
    }
    int w = 0;   // (an actor gone from the list: its address may come back as a new actor)
    for (int k = 0; k < known_n; k++)
        if (known[k].scan == scan_n) known[w++] = known[k];
    known_n = w;
}

/* ---- grass ---- */

#define GRASS 256
#define GRASS_NEAR 12.0
#define GRASS_GONE_MAX 16

static struct { uint64_t a; float pos[3]; int scan; } grass[GRASS];   // pos less the scroll
static int grass_n, grass_scan, grass_gen = -1;

static void grass_drop(Ctx *c, const float at[3]) {
    const char *what = loot_rand01() < scfg.grass_heart ? "Obj_Heart" : loot_rand01() < scfg.grass_rupee ? "Obj_Rupee_Green" : NULL;
    if (!what) return;
    const float up[3] = {at[0], at[1] + 0.5f, at[2]};
    survivors_loot_ours(what, up);
    const int ok = survivors_create(c, what, up, 1.0f);
    static int told;
    if (told < 60) told++, hos_log("survivors: grass: drops %s at %.1f %.1f %.1f: %s", what, at[0], at[1], at[2], ok ? "made" : "NOT made");
}

static void grass_tick(Ctx *c, int64_t now) {
    static int64_t next;
    if (now < next) return;
    next = now + 100000000LL;
    if (grass_gen != survivors_run_gen) grass_gen = survivors_run_gen, grass_n = 0;
    static uint64_t got[SCAN_MAX];
    const int n = survivors_actors_named(c, "Obj_Plant_Grass", NULL, 0, got, SCAN_MAX);
    if (!n) return;
    const double sx = survivors_scrolled[0], sz = survivors_scrolled[1];
    grass_scan++;
    for (int i = 0; i < n; i++) {
        const float at[3] = {oot_load_float(c, got[i] + 0x31c), oot_load_float(c, got[i] + 0x320), oot_load_float(c, got[i] + 0x324)};
        if (!isfinite(at[0]) || !isfinite(at[1]) || !isfinite(at[2]) || (at[0] == 0 && at[1] == 0 && at[2] == 0)) continue;
        int k = 0;
        while (k < grass_n && grass[k].a != got[i]) k++;
        if (k == grass_n) {
            if (grass_n == GRASS) continue;
            grass[grass_n++].a = got[i];
        }
        grass[k].pos[0] = (float)(at[0] - sx), grass[k].pos[1] = at[1], grass[k].pos[2] = (float)(at[2] - sz), grass[k].scan = grass_scan;
    }
    int gone = 0;
    for (int k = 0; k < grass_n; k++) gone += grass[k].scan != grass_scan;
    if (gone > GRASS_GONE_MAX) hos_log("survivors: grass: %d gone at once: no drops (a new list)", gone);
    int w = 0;
    for (int k = 0; k < grass_n; k++) {
        if (grass[k].scan == grass_scan) {
            grass[w++] = grass[k];
            continue;
        }
        const float at[3] = {(float)(grass[k].pos[0] + sx), grass[k].pos[1], (float)(grass[k].pos[2] + sz)};
        const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
        if (gone <= GRASS_GONE_MAX && flat_dist(at, link) < GRASS_NEAR) grass_drop(c, at);
    }
    grass_n = w;
}

/* ---- pots ---- */

static int pot_claimed(uint64_t a) {
    for (int i = 0; i < POTS; i++)
        if (pots[i].live && pots[i].actor == a) return 1;
    return 0;
}

static int pot_live_n(void) {
    int n = 0;
    for (int i = 0; i < POTS; i++) n += pots[i].live && !pots[i].broken;
    return n;
}

static void pot_place(Ctx *c, const float link[3]) {
    for (int i = 0; i < POTS; i++) {
        Pot *p = &pots[i];
        if (p->live) continue;
        memset(p, 0, sizeof *p);
        double d = 0;
        for (int tries = 0; tries < 8; tries++) {   // (on the island floor: its own ground, within reach of Link's, survivors_ground.c)
            const double ang = loot_rand01() * 2 * M_PI;
            d = scfg.pot_ring_min + loot_rand01() * (scfg.pot_ring_max - scfg.pot_ring_min);
            p->pos[0] = (float)(link[0] + sin(ang) * d), p->pos[1] = link[1], p->pos[2] = (float)(link[2] + cos(ang) * d);
            if (survivors_ground_place(link, p->pos, 0.0f)) break;
        }
        p->live = 1, p->made = 1;
        const int ok = survivors_create(c, POT_ACTOR, p->pos, 1.0f);
        hos_log("survivors: pot: %s at %.1f %.1f %.1f (%.1f m from Link): %s", POT_ACTOR, p->pos[0], p->pos[1], p->pos[2], d, ok ? "made" : "NOT made");
        if (!ok) p->live = 0;
        return;
    }
}

static void pot_drop(Ctx *c, const float at[3]) {
    const char *what = loot_rand01() < scfg.pot_token ? "Obj_Token_Gold" : "Obj_Heart";
    const float up[3] = {at[0], at[1] + 0.5f, at[2]};
    survivors_loot_ours(what, up);
    int ok = survivors_create(c, what, up, 1.0f);
    if (!ok && strcmp(what, "Obj_Heart")) {
        hos_log("survivors: pot: %s NOT made: a heart in its place", what);
        what = "Obj_Heart";
        survivors_loot_ours(what, up);
        ok = survivors_create(c, what, up, 1.0f);
    }
    hos_log("survivors: pot: drops %s at %.1f %.1f %.1f: %s", what, at[0], at[1], at[2], ok ? "made" : "NOT made");
}

void survivors_loot_token(Ctx *c, const float at[3], const char *from) {
    const float up[3] = {at[0], at[1] + 0.5f, at[2]};
    survivors_loot_ours("Obj_Token_Gold", up);
    const int ok = survivors_create(c, "Obj_Token_Gold", up, 1.0f);
    hos_log("survivors: %s: drops Obj_Token_Gold at %.1f %.1f %.1f: %s (t %.2f s)", from, at[0], at[1], at[2], ok ? "made" : "NOT made",
            hos_now_ns() * 1e-9);
}

// 1: the host's sword swing reaches this place now (as hos_oot_damage_entry's test for enemies)
static int pot_swing_hits(const float at[3]) {
    const double phase = survivors_swing_phase();
    double w, sweep;
    if (phase < 0 || !survivors_swing_curve(phase, &w, &sweep) || survivors_swing_cancelled()) return 0;
    const double dx = at[0] - survivors_link_pos[0], dy = at[1] - survivors_link_pos[1], dz = at[2] - survivors_link_pos[2];
    const double dist = hypot(dx, dz), reach = (survivors_reach > 0.3f ? survivors_reach : scfg.swing_range) + 0.3;
    if (dist > reach || fabs(dy) > 2.5) return 0;
    if (dist <= 0.3) return 1;
    const double off = remainder(atan2(dx, dz) - survivors_swing_yaw, 2 * M_PI);
    if (fabs(off) > scfg.swing_arc * 0.5 * M_PI / 180) return 0;
    const double side = scfg.swing_hand ? -1 : 1;
    return survivors_blade_angle(sweep) <= side * off;
}

static const char *pot_item_hits(Ctx *c, const float at[3]) {
    uint64_t got[4];
    if (survivors_actors_named(c, "Item_Boomerang", at, 1.3f, got, 4) > 0) return "the boomerang";
    if (survivors_actors_named(c, "Item_DekuSeed", at, 1.3f, got, 4) > 0) return "a seed";
    if (survivors_actors_named(c, "Shootable_DekuSeed", at, 1.3f, got, 4) > 0) return "a seed";
    if (survivors_actors_named(c, "ExpandFireField", at, 4.0f, got, 4) > 0) return "Din's Fire";
    return NULL;
}

static void pot_break(Ctx *c, Pot *p, const char *by, int64_t now) {
    p->broken = 1, p->broke_at = now;
    hos_log("survivors: pot: broken by %s at %.1f %.1f %.1f", by, p->pos[0], p->pos[1], p->pos[2]);
    if (p->actor && sv_plausible(p->actor + 0x270, 8)) {   // the game's own shatter: one hit through its damage update, if it has one
        const uint64_t comp = recomp_load64(c, p->actor + 0x270);
        const uint64_t d = sv_plausible(comp + 0x2b8, 8) ? recomp_load64(c, comp + 0x2b8) : 0;
        if (d && sv_plausible(d + 0x1d20, 8) && recomp_load64(c, d + 0x18) == p->actor) survivors_deal_later(d, 1);
    }
    pot_drop(c, p->pos);
}

static void pots_tick(Ctx *c, int64_t now) {
    static double seen_scroll[2];
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    if (link[0] == 0 && link[1] == 0 && link[2] == 0) return;
    if (!next_pot) {
        next_pot = now + (int64_t)(scfg.pot_every * (0.5 + loot_rand01()) * 1e9);
        seen_scroll[0] = survivors_scrolled[0], seen_scroll[1] = survivors_scrolled[1];
    }
    const double sx = survivors_scrolled[0] - seen_scroll[0], sz = survivors_scrolled[1] - seen_scroll[1];
    if (sx != 0 || sz != 0) {   // the floor scrolled: a pot with no actor moves as the actors near Link did
        seen_scroll[0] = survivors_scrolled[0], seen_scroll[1] = survivors_scrolled[1];
        for (int i = 0; i < POTS; i++) {
            Pot *p = &pots[i];
            if (p->live && !p->actor && hypot(p->pos[0] - (link[0] - sx), p->pos[2] - (link[2] - sz)) < POT_SCROLL_RADIUS)
                p->pos[0] += (float)sx, p->pos[2] += (float)sz;
        }
    }
    if (scfg.pot_every > 0 && now >= next_pot && !survivors_held) {
        next_pot = now + (int64_t)(scfg.pot_every * (0.5 + loot_rand01()) * 1e9);
        if (pot_live_n() < scfg.pot_max) pot_place(c, link);
    }
    for (int i = 0; i < POTS; i++) {
        Pot *p = &pots[i];
        if (!p->live) continue;
        if (p->broken) {   // the shatter asked for; still there 0.4 s later: removed
            if (now - p->broke_at > 400000000LL) {
                if (p->actor) {
                    uint64_t got[8];
                    const int n = survivors_actors_named(c, "Obj_Pot", p->pos, 3.0f, got, 8);
                    for (int k = 0; k < n; k++)
                        if (got[k] == p->actor) survivors_actor_remove(c, p->actor, "pot");
                }
                p->live = 0;
            }
            continue;
        }
        if (!p->actor && p->tries < POT_FIND_TRIES && now >= p->look) {   // the actor made at its place
            p->look = now + 300000000LL, p->tries++;
            uint64_t got[8];
            const int n = survivors_actors_named(c, "Obj_Pot", p->pos, 3.0f, got, 8);
            for (int k = 0; k < n && !p->actor; k++)
                if (!pot_claimed(got[k])) p->actor = got[k], hos_log("survivors: pot: actor %#llx found after %d looks", (unsigned long long)got[k], p->tries);
            if (!p->actor && p->tries == POT_FIND_TRIES) {
                hos_log("survivors: pot: no actor found at %.1f %.1f %.1f: forgotten", p->pos[0], p->pos[1], p->pos[2]);
                p->live = 0;
                continue;
            }
        }
        if (p->actor && now >= p->check) {   // gone from the list near Link: broken by the game (a bomb's blast)
            p->check = now + 250000000LL;
            uint64_t got[8];
            const int n = survivors_actors_named(c, "Obj_Pot", NULL, 0, got, 8);
            int there = 0;
            for (int k = 0; k < n && !there; k++) there = got[k] == p->actor;
            if (!there) {
                const double away = flat_dist(p->pos, link);
                if (away < 30) {
                    hos_log("survivors: pot: its actor is gone %.1f m from Link: broken by the game", away);
                    pot_drop(c, p->pos);
                } else
                    hos_log("survivors: pot: its actor is gone %.1f m from Link: forgotten", away);
                p->live = 0;
                continue;
            }
            const float at[3] = {oot_load_float(c, p->actor + 0x31c), oot_load_float(c, p->actor + 0x320), oot_load_float(c, p->actor + 0x324)};
            if (isfinite(at[0]) && isfinite(at[1]) && isfinite(at[2])) memcpy(p->pos, at, sizeof at);
        }
        if (survivors_held) continue;
        if (pot_swing_hits(p->pos)) pot_break(c, p, "the sword", now);
        else if (scfg.levelup && now >= next_item_check) {
            const char *by = pot_item_hits(c, p->pos);
            if (by) pot_break(c, p, by, now);
        }
    }
    if (now >= next_item_check) next_item_check = now + 100000000LL;   // (the items' places looked at 10 times a second)
}

void survivors_loot_tick(Ctx *c, uint64_t actor, int64_t now) {
    (void)actor;
    if (!topdown_field || !hos_survivors_arena() || survivors_hub_live) {   // (the hub: no pots)
        if (!topdown_field) memset(pots, 0, sizeof pots), memset(spots, 0, sizeof spots), known_n = 0, next_pot = 0, grass_n = 0;
        return;
    }
    int survivors_editor_editing(void);
    if (survivors_editor_editing()) return;   // ((level editor) no pots while a level is edited)
    if (!scfg.game_drops) drops_tick(c, now);
    grass_tick(c, now);
    pots_tick(c, now);
}
