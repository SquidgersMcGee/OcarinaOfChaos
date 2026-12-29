/* (Survivors) The Chamber of Sages as the mode's hub: test load (2026-12-03).

   Opening the title's Survivors tab asks for the hub (gpu/vk/vk_menu.cpp survivors_open, level SURVIVORS_HUB): the save
   user-survivors-chamber, whose map is written as SageRoom (triforce-tools\save_tools\make_chamber_save.sh, saved in the game there); without it, the
   first level's save. Either way, a hub run (or any level with hub=1 in triforce_survivors.ini) sends Link on to the hub's map (hub_banc, SageRoom) as
   soon as he is in play, with the same "!banc" request the boss-room portal uses (survivors_waves.c). The hub is an
   arena with a level's camera and controls, nearer (hub_camera_height, hub_camera_back), and no enemies, waves,
   auto-attack, chests, pots or XP bar: survivors_hub_live, set in oot_topdown_note from survivors_hub_holds.
   The map has one StartPos with no name (Banc/SageRoom/SageRoom_Dynamic); the game's own warps name the start
   SageRoom_MeetRauru (DoorOfTime) or <Temple>_SageOf<X>_SageRoom (Dm_SY_BancChange_EscapeDungeon). hub_start and
   hub_arrive can be changed in the file without a build. Log: "survivors: hub:". */
#include "survivors.h"
#include "../gpu/vk/survivors_select.h"
#include "hos_paths.h"

void hos_oot_live_crawl(const char *line);   // host/hos_main.c: "!banc <map> <start point> <arrival event> <age>"

static int hub_is(const char *map) { return map && map[0] && scfg.hub_banc[0] && !strcmp(map, scfg.hub_banc); }

int survivors_level_hub(void);   // survivors_levels.c: 1 this run was started as the hub (the Survivors tab opened)
static int hub_run(void) { return survivors_level_hub() || (scfg.hub && survivors_playing()); }

enum { HUB_ARRIVE_S = 30 };   // a load from a level that has not reached the Chamber by then: the !banc goes instead
static volatile int64_t hub_from_play_at;   // (the Chamber's load from a level asked; 0 none)
static int hub_waits_for_load(int64_t now) {
    const int64_t at = __atomic_load_n(&hub_from_play_at, __ATOMIC_ACQUIRE);
    return at && now - at < HUB_ARRIVE_S * 1000000000LL;
}

int survivors_hub_holds(const char *map) { return survivors_playing() && (hub_is(map) || (hub_run() && !hub_waits_for_load(hos_now_ns()))); }

volatile int survivors_hub_live;

// A sage other than Rauru stands in the Chamber once their level is won (survivors_progress.ini beaten.<level>). The
// room's map, one per set of earned sages, is from make_chamber.py (mods\survivors-chamber\sages); bit i: hub_sages[i]
static const char *const hub_sages[] = {"lostwoods", "deathmountain", "zorasdomain", "well", "colossus", "hyrulefield"};   // Saria, Darunia, Ruto, Impa, Nabooru, Rauru
enum { HUB_SKULLTULA_BIT = 6 };   // Matches EARNED in make_chamber.py
#define HUB_SAGES_MAP "Banc/SageRoom/SageRoom_Dynamic.bcett.byml.zs"

// The game opens SageRoom_Dynamic once per game start (logs of rounds 22 to 25): a sage earned later is made by the host.
static const struct { const char *actor; float at[3], yaw; } hub_sage_spots[] = {   // bit order of EARNED in make_chamber.py
    {"Npc_Kokiri_Saria_Child", {12.762f, 100.150f, -7.347f}, -1.0484f},
    {"Npc_Goron_Darunia_Adult", {13.074f, 100.155f, 7.476f}, -2.0902f},
    {"Npc_Zora_Ruto_Adult_001", {-0.036f, 100.150f, 14.823f}, 3.1392f},
    {"Npc_Hylia_Impa_Child", {-12.930f, 100.155f, -7.365f}, 1.0530f},
    {"Npc_Gerudo_Nabooru_Adult", {-12.390f, 100.150f, 6.636f}, 2.0625f},
    {"Dm_Npc_Hylia_Rauru", {-0.171f, 100.150f, -14.451f}, 0.0118f},
    {"Npc_SkullChild_001", {11.001f, 106.431f, 0.000f}, -1.5708f},
};
static volatile unsigned hub_sages_served = ~0u;   // the mask of the sage map the game holds; ~0: not ours, nothing made

static unsigned hub_sage_mask(void) {
    const SurvivorsProgress *p = survivors_progress();
    unsigned mask = 0;
    for (int i = 0; i < (int)(sizeof hub_sages / sizeof *hub_sages); i++)
        for (int l = 0; l < SURVIVORS_LEVELS && l < SURVIVORS_PROGRESS_LEVELS; l++)
            if (!strcmp(survivors_levels[l].id, hub_sages[i]) && p->beaten[l]) mask |= 1u << i;
    if (survivors_token_found()) mask |= 1u << HUB_SKULLTULA_BIT;
    return mask;
}

static void hub_sages_make(Ctx *c) {
    const unsigned served = __atomic_load_n(&hub_sages_served, __ATOMIC_ACQUIRE);
    if (served == ~0u) return;
    const unsigned missing = hub_sage_mask() & ~served;
    for (int i = 0; i < (int)(sizeof hub_sage_spots / sizeof *hub_sage_spots); i++) {
        if (!(missing >> i & 1u)) continue;
        const int made = survivors_create_turned(c, hub_sage_spots[i].actor, hub_sage_spots[i].at, 1.0f, hub_sage_spots[i].yaw);
        hos_log("survivors: hub: sage %s earned after the map was loaded (map %02u): made by the host at %.1f %.3f %.1f: %s", hub_sage_spots[i].actor,
                served, hub_sage_spots[i].at[0], hub_sage_spots[i].at[1], hub_sage_spots[i].at[2], made ? "made" : "NOT made");
    }
}

int survivors_sages_romfs(const char *rest, char *out, size_t cap) {
    if (_stricmp(rest, HUB_SAGES_MAP) || !survivors_playing()) return 0;
    const unsigned mask = hub_sage_mask();
    char game[MAX_PATH];
    if (!hos_game_path_a(game, sizeof game)) return 0;
    char *cut = strrchr(game, '\\'), *slash = strrchr(game, '/');
    if (slash > cut) cut = slash;
    if (!cut) return 0;
    *cut = 0;
    const int r = snprintf(out, cap, "%s\\mods\\survivors-chamber\\sages\\SageRoom_Dynamic_%02u.bcett.byml.zs", game, mask);
    const int ok = r > 0 && (size_t)r < cap && GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES;
    hos_log("survivors: hub: sages earned %02u (bits: Saria, Darunia, Ruto, Impa, Nabooru, Rauru, Gold Skulltula): %s %s", mask, ok ? "the map served from" : "no map at", out);
    __atomic_store_n(&hub_sages_served, ok ? mask : ~0u, __ATOMIC_RELEASE);
    return ok;
}

void survivors_hub_clear(Ctx *c) {
    for (int i = 0; i < (int)(sizeof hub_sage_spots / sizeof *hub_sage_spots); i++) {
        uint64_t found[4];
        const int n = survivors_actors_named(c, hub_sage_spots[i].actor, NULL, 0.0f, found, 4);
        for (int k = 0; k < n; k++) survivors_actor_remove(c, found[k], "the tutorial's clear Chamber");
    }
}

// The hub's edge (an invisible wall): a hexagon as the platform's (Land_SageRoom_Base_A_01, shape PillarSurf: 7.4 m to
// its flat sides on x, 8.5 m to its corners on z; 3 times that in the mod), hub_radius metres from the centre to its
// sides. Past it Link is put back on it, every frame; fallen far under the floor (hub_floor), back at the centre. The
// floor itself is the mod's collision (triforce-tools\survivors_tiles\make_chamber.py, mods\survivors-chamber).
static void hub_edge(Ctx *c, uint64_t actor, uint64_t components, int64_t now) {
    static int64_t said;
    float at[3];
    memcpy(at, A64_PTR(actor + 0x31c), sizeof at);
    if (!isfinite(at[0]) || !isfinite(at[1]) || !isfinite(at[2])) return;
    const double r = hypot(at[0], at[2]);
    float to[3] = {at[0], at[1], at[2]};
    const char *why = NULL;
    if (at[1] < scfg.hub_floor - 8.0) to[0] = 0, to[1] = (float)scfg.hub_floor + 0.5f, to[2] = 0, why = "fell under the floor";
    else if (survivors_pedestal_keep_out(to)) why = "at the pedestal";
    else if (survivors_level_portal_keep_out(to)) why = "walked into a level portal";
    if (!(at[1] < scfg.hub_floor - 8.0) && scfg.hub_radius > 1) {
        static const double n[3][2] = {{1, 0}, {0.5, 0.8660254}, {-0.5, 0.8660254}};   // (the sides' normals, x z)
        double x = to[0], z = to[2];
        for (int pass = 0; pass < 2; pass++)
            for (int k = 0; k < 3; k++) {
                const double d = x * n[k][0] + z * n[k][1];
                if (fabs(d) > scfg.hub_radius) {
                    const double over = d - (d > 0 ? scfg.hub_radius : -scfg.hub_radius);
                    x -= over * n[k][0], z -= over * n[k][1];
                }
            }
        if (x != to[0] || z != to[2]) to[0] = (float)x, to[2] = (float)z, why = "at the edge";
    }
    if (!why) return;
    const int put = oot_put_link_turned(c, components, to, NAN);
    if (now - said > 2000000000LL) {
        said = now;
        hos_log("survivors: hub: Link %s at %.1f %.1f %.1f (%.1f m out): put at %.1f %.1f %.1f: %s", why, at[0], at[1], at[2], r,
                to[0], to[1], to[2], put ? "done" : "NOT done");
    }
}

#define HUB_PORTAL SV_PORTAL_ACTOR
#define HUB_PORTAL_REACH 1.8
static const float hub_portal_at[3] = {0.0f, 99.962f, -6.0f};   // (y: floor_at in make_chamber.py)
static const float hub_portal_none[3] = {1e6f, 0.0f, 1e6f};
static volatile int hub_portal_shown;

#define HUB_STONE "Obj_GossipStone_A_01"
#define HUB_STONE_REACH 1.8
#define HUB_STONE_Y 99.962f
static volatile int hub_stone_made;

static double hub_stone_distance(const float at[3]) { return hypot(at[0] - scfg.hub_stone[0], at[2] - scfg.hub_stone[1]); }

static int hub_stone_near(const float at[3]) {
    return __atomic_load_n(&hub_stone_made, __ATOMIC_ACQUIRE) && hub_stone_distance(at) <= HUB_STONE_REACH && fabs(at[1] - HUB_STONE_Y) <= 3.0;
}

static int hub_all_open(void) {
    for (int l = 0; l < SURVIVORS_LEVELS; l++)
        if (!survivors_level_open(l)) return 0;
    return 1;
}

/* The hub room's light. A glare follows Link on the floor under the top-down camera (user, 2026-12-03). The room's env
   palette (WorldMgr/ResEnvPalette/SageRoom...bgyml in Pack/EnvPalette.pack.zs) is loaded once at boot, before
   Survivors plays: a survivors-* mod file of it is never served (seen: no "mods: Pack/EnvPalette" line), and its
   unpacked bytes are gone by the time a run starts (seen: patched then, its keys no longer there). So its values are
   changed as the pack is unpacked at boot, Survivors or not: the game's own Chamber of Sages (its cutscenes) gets the
   same light. Which value makes the glare: **guess**; all three lowered (the game's: 1, 0.4, 1). */
static uint32_t hub_rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }

// a float of the BYML's root dictionary by key: its address, or NULL
static uint8_t *palette_float(uint8_t *f, size_t n, const char *key) {
    if (n < 0x10 || memcmp(f, "YB", 2)) return NULL;
    const uint32_t kt = hub_rd32(f + 4), root = hub_rd32(f + 0xc);
    if ((size_t)kt + 4 > n || (size_t)root + 4 > n || f[kt] != 0xc2 || f[root] != 0xc1) return NULL;
    const uint32_t nk = hub_rd32(f + kt) >> 8, ne = hub_rd32(f + root) >> 8;
    const size_t kl = strlen(key) + 1;
    int idx = -1;
    for (uint32_t k = 0; k < nk && (size_t)kt + 8 + 4 * k <= n && idx < 0; k++) {
        const size_t o = kt + (size_t)hub_rd32(f + kt + 4 + 4 * k);
        if (o + kl <= n && !memcmp(f + o, key, kl)) idx = (int)k;
    }
    if (idx < 0) return NULL;
    for (uint32_t e = 0; e < ne && (size_t)root + 4 + 8 * e + 8 <= n; e++) {
        uint8_t *en = f + root + 4 + 8 * e;
        if ((hub_rd32(en) & 0xffffff) == (uint32_t)idx) return en[3] == 0xd2 ? en + 4 : NULL;   // (0xd2: a float)
    }
    return NULL;
}

int survivors_hub_palette_seen(uint8_t *b, size_t n) {
    static const char want[] = "WorldMgr/ResEnvPalette/SageRoom.game__wm__ResEnvPalette.bgyml", first[] = "WorldMgr/";
    static const char *const keys[3] = {"SpecularIntensity", "AddSpecLightIntensity", "FieldObjCharaLightIntensity"};
    static const float hub[3] = {0.25f, 0.0f, 0.0f};
    const uint32_t data_off = hub_rd32(b + 0xc);
    const uint16_t nfiles = (uint16_t)(b[0x1a] | b[0x1b] << 8);
    const size_t names = 0x20 + 16 * (size_t)nfiles + 8;
    if (memcmp(b + 0x14, "SFAT", 4) || names + sizeof first > n || data_off > n) return 0;
    if (memcmp(b + names, first, sizeof first - 1)) return 0;   // (the env palettes' pack starts with WorldMgr/ names)
    for (uint16_t i = 0; i < nfiles; i++) {
        const uint32_t attr = hub_rd32(b + 0x20 + 16 * i + 4), start = hub_rd32(b + 0x20 + 16 * i + 8), end = hub_rd32(b + 0x20 + 16 * i + 12);
        const size_t at = names + 4 * (size_t)(attr & 0xffff);
        if (!(attr & 0x01000000) || at + sizeof want > n || memcmp(b + at, want, sizeof want)) continue;
        if (start > end || (size_t)data_off + end > n) return 0;
        int changed = 0;
        for (int k = 0; k < 3; k++) {
            uint8_t *v = palette_float(b + data_off + start, end - start, keys[k]);
            float was = 0;
            if (v) memcpy(&was, v, 4), memcpy(v, &hub[k], 4), changed++;
            hos_log("survivors: hub: the Chamber's env palette: %s %s", keys[k], v ? "lowered" : "NOT found");
            if (v) hos_log("survivors: hub:   %s %.2f -> %.2f", keys[k], was, hub[k]);
        }
        return changed > 0;
    }
    return 0;
}

enum { HUB_LOAD_MS = 20000 };
static volatile int64_t hub_load_at;   // (when a level chosen at the portal asked for the load; 0 none)
static volatile int hub_leaving;   // a level chosen at the portal, until the map is not the hub's or the load failed

void survivors_hub_load(void) {
    __atomic_store_n(&hub_load_at, hos_now_ns(), __ATOMIC_RELEASE);
    __atomic_store_n(&hub_leaving, 1, __ATOMIC_RELEASE);
    if (survivors_level_hub()) __atomic_store_n(&hub_from_play_at, hos_now_ns(), __ATOMIC_RELEASE);
    hos_log("survivors: hub: a level chosen at the portal: the game's own Load is asked for");
}

int survivors_hub_leaving(void) { return __atomic_load_n(&hub_leaving, __ATOMIC_ACQUIRE) || hub_waits_for_load(hos_now_ns()); }

static void hub_load_over(int ok, const char *why) {
    __atomic_store_n(&hub_load_at, 0, __ATOMIC_RELEASE);
    if (!ok) __atomic_store_n(&hub_from_play_at, 0, __ATOMIC_RELEASE), __atomic_store_n(&hub_leaving, 0, __ATOMIC_RELEASE);
    hos_log("survivors: hub: %s", why);
}

// Main.module's choice (main+0x3303ca0, x0 the node): its BancChange plug (+0x29) runs the served ChangeBancOnMain.module
int hos_sv_main_pick(Ctx *c) {
    const int64_t at = __atomic_load_n(&hub_load_at, __ATOMIC_ACQUIRE);
    if (!at) return 0;
    if (hos_now_ns() - at > (int64_t)HUB_LOAD_MS * 1000000LL) return hub_load_over(0, "the load was NOT started in 20 s"), 0;
    const uint64_t node = c->x[0], events = oot_singleton(c, OOT_EVENTMGR_SLOT);
    if (events && recomp_load64(c, events + 104)) return 0;
    const uint8_t plug = *(const uint8_t *)GP(node + 0x29);
    const A64Fn pick = a64_lookup(0x80f89630ULL);
    int before = 0;
    if (!survivors_hub_load_served() || plug == 0xff || !pick) return hub_load_over(0, "the load can NOT run (no Load script, plug or chooser)"), 0;
    if (!oot_select_save(c, 0, &before)) return hub_load_over(0, "the load can NOT run (the save slot was not selected)"), 0;
    const Ctx saved = *c;
    c->x[0] = node, c->x[1] = plug;
    pick(c);
    *c = saved;
    *(uint8_t *)GP(node + 0x22) = 0;
    hub_load_over(1, "the game's own Load script runs");
    return 1;
}

// The A press noted before the A is taken near the portal, the stone, a sage or the pedestal: survivors_ui_interact does not see it
void survivors_hub_pad(uint64_t *buttons) {
    static int was;
    const int a = (*buttons & 1) != 0;   // (bit 0: A)
    if (survivors_hub_live && a && !was) __atomic_store_n(&survivors_interact_at, hos_now_ns(), __ATOMIC_RELEASE);
    was = a;
    // (within the portal's reach, and at the sages, A is the host's alone: the game does not get it)
    const double dx = survivors_link_pos[0] - hub_portal_at[0], dz = survivors_link_pos[2] - hub_portal_at[2];
    const int near_portal = __atomic_load_n(&hub_portal_shown, __ATOMIC_ACQUIRE) && dx * dx + dz * dz <= HUB_PORTAL_REACH * HUB_PORTAL_REACH;
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    if (survivors_hub_live && (near_portal || survivors_shop_near() || survivors_pedestal_near() || hub_stone_near(link))) *buttons &= ~1ULL;
    if (survivors_level_portal_near()) *buttons &= ~1ULL;
}

const char *survivors_hub_interact(void) {
    const float at[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    const int shown = __atomic_load_n(&hub_portal_shown, __ATOMIC_ACQUIRE);
    const double portal_d = hypot(at[0] - hub_portal_at[0], at[2] - hub_portal_at[2]);
    if (!survivors_hub_live || survivors_shop_open()) return NULL;
    if (hub_stone_near(at) && (!shown || hub_stone_distance(at) < portal_d)) return "Menu";
    if (shown && portal_d <= HUB_PORTAL_REACH && fabs(at[1] - hub_portal_at[1]) <= 3.0 && !survivors_pedestal_nearer(at, portal_d)) return "Choose level";
    return NULL;
}

static void hub_portal(Ctx *c, uint64_t actor, int64_t now, int arrived_now) {
    static int made;
    static int64_t press_seen;
    if (survivors_tutorial_room(c, actor, now, arrived_now)) {
        if (arrived_now) __atomic_store_n(&hub_portal_shown, 0, __ATOMIC_RELEASE), __atomic_store_n(&hub_stone_made, 0, __ATOMIC_RELEASE), survivors_level_portals_forget();
        return;
    }
    if (arrived_now) __atomic_store_n(&hub_portal_shown, hub_all_open(), __ATOMIC_RELEASE);
    const int shown = __atomic_load_n(&hub_portal_shown, __ATOMIC_ACQUIRE);
    const float *portal = shown ? hub_portal_at : hub_portal_none;
    survivors_pedestal_tick(c, actor, now, arrived_now, portal);
    survivors_level_portals_tick(c, arrived_now, portal);
    if (arrived_now) {
        const float stone[3] = {(float)scfg.hub_stone[0], HUB_STONE_Y, (float)scfg.hub_stone[1]};
        const int stone_made = survivors_create(c, HUB_STONE, stone, 1.0f);
        __atomic_store_n(&hub_stone_made, stone_made, __ATOMIC_RELEASE);
        hos_log("survivors: hub: gossip stone %s at %.1f %.3f %.1f: %s", HUB_STONE, stone[0], stone[1], stone[2], stone_made ? "made" : "NOT made");
        hub_sages_make(c);
        made = shown && survivors_create(c, HUB_PORTAL, hub_portal_at, 1.0f);
        press_seen = __atomic_load_n(&survivors_interact_at, __ATOMIC_ACQUIRE);
        hos_log("survivors: hub: portal %s at %.1f %.1f %.1f: %s", HUB_PORTAL, hub_portal_at[0], hub_portal_at[1], hub_portal_at[2],
                !shown ? "not made (a level is still locked)" : made ? "made" : "NOT made");
    }
    const int64_t pressed = __atomic_load_n(&survivors_interact_at, __ATOMIC_ACQUIRE);
    if (pressed == press_seen) return;
    press_seen = pressed;
    float at[3];
    memcpy(at, A64_PTR(actor + 0x31c), sizeof at);
    const double portal_d = hypot(at[0] - hub_portal_at[0], at[2] - hub_portal_at[2]);
    if (hub_stone_near(at) && !survivors_shop_open() && (!shown || hub_stone_distance(at) < portal_d)) {
        survivors_pause_hub_open();
        hos_log("survivors: hub: the gossip stone pressed (Link %.1f m from it): its menu opens", hub_stone_distance(at));
        return;
    }
    if (!shown) return;
    if (portal_d > HUB_PORTAL_REACH || fabs(at[1] - hub_portal_at[1]) > 3.0 || survivors_pedestal_nearer(at, portal_d)) return;
    void rx_option_set(int id, int value);
    rx_option_set(HOS_OPT_SURVIVORS_PICK, 1);
    hos_log("survivors: hub: the portal pressed (Link %.1f m from it): the Level Select opens", portal_d);
    (void)now;
}

void survivors_hub_tick(Ctx *c, uint64_t actor, uint64_t components, int64_t now) {
    static int sent, arrived, in_hub, gen = -1;
    static int64_t first, next_look;
    if (!hub_run()) {
        sent = arrived = in_hub = 0, first = 0;
        if (__atomic_load_n(&hub_leaving, __ATOMIC_ACQUIRE) && now >= next_look) {
            next_look = now + 500000000LL;
            char map[80] = "";
            oot_gamedata_string(c, 0x1d6189dau, map, sizeof map);   // Sequence_CurrentBanc
            if (map[0] && !hub_is(map)) __atomic_store_n(&hub_leaving, 0, __ATOMIC_RELEASE);
        }
        return;
    }
    if (gen != survivors_run_gen) gen = survivors_run_gen, sent = arrived = in_hub = 0, first = 0;   // (a new run, or a Continue)
    if (!first) first = now;
    if (survivors_pedestal_reloaded(c, actor, now)) arrived = 0;
    if (in_hub && survivors_hub_unlock_take()) hos_log("survivors: hub: unlock all: the Chamber loads again: %s", survivors_pedestal_reload(actor, now, "unlock") ? "asked" : "NOT asked (a load is under way)");
    if (in_hub) hub_edge(c, actor, components, now), hub_portal(c, actor, now, 0);
    survivors_shop_tick(now);
    if (now < next_look) return;
    next_look = now + 500000000LL;
    char map[80] = "";
    oot_gamedata_string(c, 0x1d6189dau, map, sizeof map);   // Sequence_CurrentBanc
    in_hub = hub_is(map);
    if (map[0] && !in_hub) __atomic_store_n(&hub_leaving, 0, __ATOMIC_RELEASE);
    if (in_hub) __atomic_store_n(&hub_from_play_at, 0, __ATOMIC_RELEASE);
    if (in_hub) {
        if (!arrived) {
            hos_log("survivors: hub: in %s, %.1f s after the run started", map, (now - first) / 1e9), arrived = 1;
            __atomic_store_n(&hub_leaving, 0, __ATOMIC_RELEASE);
            hub_portal(c, actor, now, 1);
        }
        return;
    }
    if (sent || !map[0] || now - first < 1500000000LL) return;   // (asked once a run; the crawl asks again until taken)
    if (hub_waits_for_load(now)) return;
    sent = 1;
    char line[320];
    snprintf(line, sizeof line, "!banc %s %s %s %s", scfg.hub_banc, scfg.hub_start, scfg.hub_arrive, survivors_age_word());
    hos_log("survivors: hub: from %s: %s", map, line);
    hos_oot_live_crawl(line);
}
