#include "survivors.h"
#include "../gpu/vk/survivors_select.h"

void hos_oot_live_crawl(const char *line);
int hos_oot_map_loading(Ctx *c);

#define PEDESTAL_ACTOR "Obj_TimeTemple_MasterSwordBase_A_01"
#define PEDESTAL_REACH 1.8
#define PEDESTAL_YAW 3.1415927f   // radians
#define PEDESTAL_FLOOR 99.931f   // floor_at(-11, 0) in make_chamber.py
#define PEDESTAL_KEEP_OUT 0.884   // metres: the top block's half diagonal 0.484, and 0.4 for Link
#define AGE_CHILDHOOD 0xcea220d3u   // Sequence_IsChildhood
enum { RELOAD_WAIT_S = 30 };
#define SWORD_ACTOR "Land_HrlCity_MasterSword"
static const float pedestal_at[3] = {-11.0f, 100.072f - 1.292f, 0.0f};   // metres: the room's water film at (-11, 0), less the model's top tier 1.262 and 0.03
static const float sword_from_pedestal[3] = {0.0f, 2.233f, 0.012f};   // metres
enum { PEDESTAL_LEVELS = 3 };   // the first levels of survivors_levels[] that must be won

static volatile int here;
static int64_t press_seen, reload_at, reload_last, reload_quiet;
static uint64_t reload_actor;
static int reload_loading, sword_said, sword_based;
static double sword_base[3];
static float sword_wrote[3];

const char *survivors_age_word(void) { return survivors_character_adult(survivors_character()) ? "adult" : "child"; }

static int pedestal_open(void) {
    if (scfg.unlock_all) return 1;
    const SurvivorsProgress *p = survivors_progress();
    for (int l = 0; l < PEDESTAL_LEVELS; l++)
        if (!p->beaten[l]) return 0;
    return 1;
}

static double pedestal_distance(const float at[3]) { return hypot(at[0] - pedestal_at[0], at[2] - pedestal_at[2]); }

int survivors_pedestal_nearer(const float at[3], double other_d) {
    const double d = pedestal_distance(at);
    return __atomic_load_n(&here, __ATOMIC_ACQUIRE) && !reload_at && d <= PEDESTAL_REACH && d < other_d;
}

int survivors_pedestal_keep_out(float to[3]) {
    if (!__atomic_load_n(&here, __ATOMIC_ACQUIRE)) return 0;
    const double dx = to[0] - pedestal_at[0], dz = to[2] - pedestal_at[2], d = hypot(dx, dz);
    if (d >= PEDESTAL_KEEP_OUT) return 0;
    const double ux = d > 1e-3 ? dx / d : 1.0, uz = d > 1e-3 ? dz / d : 0.0;
    to[0] = (float)(pedestal_at[0] + ux * PEDESTAL_KEEP_OUT), to[2] = (float)(pedestal_at[2] + uz * PEDESTAL_KEEP_OUT);
    return 1;
}

static void sword_place(float at[3]) {
    for (int k = 0; k < 3; k++) at[k] = pedestal_at[k] + sword_from_pedestal[k];
}

static void sword_turn_rows(double d[9]) {
    const double k = 3.14159265358979 / 180, x = scfg.pedestal_sword_turn[0] * k, y = scfg.pedestal_sword_turn[1] * k, z = scfg.pedestal_sword_turn[2] * k;
    const double cx = cos(x), sx = sin(x), cy = cos(y), sy = sin(y), cz = cos(z), sz = sin(z);
    const double r[9] = {cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx,
                         sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx,
                         -sy, cy * sx, cy * cx};
    memcpy(d, r, sizeof r);
}

static void sword_store(Ctx *c, uint64_t a, double v) {
    const float f = (float)v;
    uint32_t bits;
    memcpy(&bits, &f, 4);
    recomp_store32(c, a, bits);
}

static void sword_stand(Ctx *c) {
    if (!__atomic_load_n(&here, __ATOMIC_ACQUIRE) || reload_at || hos_oot_map_loading(c)) return;
    float at[3];
    sword_place(at);
    uint64_t found[2];
    char name[48];
    if (survivors_actors_named(c, SWORD_ACTOR, at, 1.0f, found, 2) < 1) return;
    const uint64_t a = found[0];
    if (!sv_plausible(a + 0x31c, 0x30) || !sv_actor_name(c, a, name) || strcmp(name, SWORD_ACTOR)) return;
    int bones = 0;
    const uint64_t m = sv_model_worlds(c, a, &bones);   // looked up each frame: the model may be freed before the actor
    if (!m || bones != 1 || !sv_bone_sane(c, m)) {
        if (sword_said < 2) sword_said = 2, hos_log("survivors: hub: pedestal: sword %#llx: NOT turned (bones %s, count %d)", (unsigned long long)a, m ? "found" : "not found", bones);
        return;
    }
    float place[3];
    for (int i = 0; i < 3; i++) place[i] = oot_load_float(c, m + 48 + 4 * (uint64_t)i);
    if (!sword_based || memcmp(place, sword_wrote, sizeof place)) {   // the game wrote the bone's place again
        sword_based = 1;
        for (int i = 0; i < 3; i++) sword_base[i] = place[i];
    }
    double r[9], d[9], b[3][3];
    int upright = 1;
    for (int i = 0; i < 9; i++) r[i] = oot_load_float(c, a + 0x328 + 4 * (uint64_t)i);
    for (int i = 0; i < 3; i++) {
        const double len = sqrt(r[3 * i] * r[3 * i] + r[3 * i + 1] * r[3 * i + 1] + r[3 * i + 2] * r[3 * i + 2]);
        if (!(len > 0.9 && len < 1.1)) upright = 0;
    }
    if (!upright)
        for (int i = 0; i < 9; i++) r[i] = i % 4 == 0;
    sword_turn_rows(d);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) b[i][j] = r[i] * d[j] + r[3 + i] * d[3 + j] + r[6 + i] * d[6 + j];
    if (sword_said == 0) {
        sword_said = 1;
        hos_log("survivors: hub: pedestal: sword %#llx before the turn: bone columns x %.3f %.3f %.3f, y %.3f %.3f %.3f, z %.3f %.3f %.3f, place %.3f %.3f %.3f; "
                "the actor's rotation rows %.3f %.3f %.3f / %.3f %.3f %.3f / %.3f %.3f %.3f (%s), place %.3f %.3f %.3f",
                (unsigned long long)a, oot_load_float(c, m), oot_load_float(c, m + 4), oot_load_float(c, m + 8), oot_load_float(c, m + 16),
                oot_load_float(c, m + 20), oot_load_float(c, m + 24), oot_load_float(c, m + 32), oot_load_float(c, m + 36), oot_load_float(c, m + 40),
                oot_load_float(c, m + 48), oot_load_float(c, m + 52), oot_load_float(c, m + 56), r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8],
                upright ? "used" : "not a rotation: identity used", oot_load_float(c, a + 0x31c), oot_load_float(c, a + 0x320), oot_load_float(c, a + 0x324));
    } else if (sword_said == 1) {
        sword_said = 2;
        hos_log("survivors: hub: pedestal: sword %#llx a frame after the turn: bone column z %.3f %.3f %.3f (written %.3f %.3f %.3f), place %.3f %.3f %.3f",
                (unsigned long long)a, oot_load_float(c, m + 32), oot_load_float(c, m + 36), oot_load_float(c, m + 40), b[0][2], b[1][2], b[2][2],
                oot_load_float(c, m + 48), oot_load_float(c, m + 52), oot_load_float(c, m + 56));
    }
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) sword_store(c, m + 16 * (uint64_t)j + 4 * (uint64_t)i, b[i][j]);
    for (int i = 0; i < 3; i++) sword_wrote[i] = (float)(sword_base[i] + r[3 + i] * scfg.pedestal_sword_up), sword_store(c, m + 48 + 4 * (uint64_t)i, sword_wrote[i]);
}

int survivors_pedestal_near(void) {
    const float at[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    return survivors_hub_live && __atomic_load_n(&here, __ATOMIC_ACQUIRE) && pedestal_distance(at) <= PEDESTAL_REACH;
}

int survivors_pedestal_reloaded(Ctx *c, uint64_t actor, int64_t now) {
    if (!reload_at) return 0;
    const int loading = hos_oot_map_loading(c);
    if (loading || actor != reload_actor || now - reload_last > 250000000LL) reload_loading = 1, reload_quiet = now, reload_actor = actor;   // ns: Link is not updated during a load
    reload_last = now;
    if (reload_loading && now - reload_quiet > 1500000000LL) {   // ns of Link's updates with no gap and no load
        reload_at = 0;
        hos_log("survivors: hub: pedestal: the load is over: the Chamber is arrived in again");
        return 1;
    }
    if (now - reload_at > RELOAD_WAIT_S * 1000000000LL) {
        reload_at = 0;
        hos_log("survivors: hub: pedestal: the load was NOT seen in %d s", RELOAD_WAIT_S);
    }
    return 0;
}

int survivors_pedestal_reload(uint64_t actor, int64_t now, const char *why) {
    if (!survivors_chamber_ask(0, why)) return 0;
    __atomic_store_n(&here, 0, __ATOMIC_RELEASE);
    reload_at = reload_last = now, reload_actor = actor, reload_loading = 0;
    return 1;
}

static void pedestal_age(Ctx *c) {
    const int adult = survivors_character_adult(survivors_character());
    int child = 1;
    const int known = oot_gamedata_get_bool(c, AGE_CHILDHOOD, &child);
    hos_log("survivors: hub: age: the character is %s; the game's: %s%s", adult ? "adult" : "child", known ? (child ? "child" : "adult") : "not read",
            known && adult == (child != 0) ? ": WRONG (is user-survivors-chamber-adult there?)" : "");
}

static void pedestal_swap(uint64_t actor, int64_t now, double d) {
    int adult_who = -1;
    for (int i = 0; i < SURVIVORS_CHARACTERS; i++)
        if (survivors_character_adult(i)) adult_who = i;
    if (adult_who < 0) {
        hos_log("survivors: hub: pedestal: no adult character in the roster");
        return;
    }
    const int from = survivors_character(), to = survivors_character_adult(from) ? 0 : adult_who;
    survivors_character_set(to);
    if (!survivors_pedestal_reload(actor, now, "swap")) {
        survivors_character_set(from);
        return;
    }
    hos_log("survivors: hub: pedestal: swap to %s (%s), Link %.1f m from it: the Chamber's save loads", survivors_characters[to].name,
            survivors_character_adult(to) ? "adult" : "child", d);
}

void survivors_pedestal_tick(Ctx *c, uint64_t actor, int64_t now, int arrived_now, const float portal[3]) {
    const int64_t pressed = __atomic_load_n(&survivors_interact_at, __ATOMIC_ACQUIRE);
    if (arrived_now) {
        press_seen = pressed, sword_said = sword_based = 0;
        const int open = pedestal_open();
        const int made = open && survivors_create_turned(c, PEDESTAL_ACTOR, pedestal_at, 1.0f, PEDESTAL_YAW);
        __atomic_store_n(&here, made, __ATOMIC_RELEASE);
        if (open) hos_log("survivors: hub: pedestal %s at %.1f %.3f %.1f: %s", PEDESTAL_ACTOR, pedestal_at[0], pedestal_at[1], pedestal_at[2],
                          made ? "made" : "NOT made");
        else hos_log("survivors: hub: pedestal not here: Lost Woods, Death Mountain and Zora's Domain are not all won");
        if (made && !survivors_character_adult(survivors_character())) {
            float sword_at[3];
            sword_place(sword_at);
            const int sword = survivors_create(c, SWORD_ACTOR, sword_at, 1.0f);
            hos_log("survivors: hub: pedestal: sword %s at %.3f %.3f %.3f: %s", SWORD_ACTOR, sword_at[0], sword_at[1], sword_at[2], sword ? "made" : "NOT made");
        }
        pedestal_age(c);
        return;
    }
    sword_stand(c);
    if (pressed == press_seen) return;
    press_seen = pressed;
    if (!__atomic_load_n(&here, __ATOMIC_ACQUIRE) || reload_at || survivors_shop_open()) return;
    const float at[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    const double d = pedestal_distance(at);
    if (d > PEDESTAL_REACH || d >= hypot(at[0] - portal[0], at[2] - portal[2]) || d >= survivors_sage_distance(at)) return;
    pedestal_swap(actor, now, d);
}
