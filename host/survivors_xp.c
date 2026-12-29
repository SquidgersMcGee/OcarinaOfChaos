#include "survivors.h"

#define SV_CURRENT_RUPEE 0xa77921d7u   // PlayerStatus.CurrentRupee
#define SV_DROPS_A_TICK 8
#define SV_DROP_SEEN_NS 2000000000LL   // a death drops only while its record was updated this lately
static SRWLOCK sv_xp_lock = SRWLOCK_INIT;
static int sv_xp, sv_level = 1, sv_into;
static int64_t sv_level_at;
volatile int survivors_level_ups;

static int sv_xp_need(int level) {
    const int run = survivors_difficulty().index;
    const double scale = run == 1 ? scfg.xp_scale_heroic : run == 2 ? scfg.xp_scale_master : 1.0;
    const int need = (int)((scfg.xp_level_base + scfg.xp_level_step * (level - 1)) * scale + 0.5);
    return need > 0 ? need : 1;
}

static void sv_xp_reset(void) {
    AcquireSRWLockExclusive(&sv_xp_lock);
    sv_xp = 0, sv_level = 1, sv_into = 0, sv_level_at = 0;
    ReleaseSRWLockExclusive(&sv_xp_lock);
    __atomic_store_n(&survivors_level_ups, 0, __ATOMIC_RELEASE);
}

static void sv_xp_add(int gain, int64_t now) {
    AcquireSRWLockExclusive(&sv_xp_lock);
    sv_xp += gain, sv_into += gain;
    while (sv_into >= sv_xp_need(sv_level)) {
        sv_into -= sv_xp_need(sv_level);
        sv_level++, sv_level_at = now;
        __atomic_add_fetch(&survivors_level_ups, 1, __ATOMIC_ACQ_REL);
        hos_log("survivors: xp: level %d (%d XP in all, %d to the next)", sv_level, sv_xp, sv_xp_need(sv_level));
    }
    ReleaseSRWLockExclusive(&sv_xp_lock);
}

int survivors_xp_level(void) {
    AcquireSRWLockShared(&sv_xp_lock);
    const int level = sv_level;
    ReleaseSRWLockShared(&sv_xp_lock);
    return level;
}

void survivors_xp_level_up(int64_t now) {
    AcquireSRWLockShared(&sv_xp_lock);
    const int gain = sv_xp_need(sv_level) - sv_into;
    ReleaseSRWLockShared(&sv_xp_lock);
    sv_xp_add(gain > 0 ? gain : 1, now);
}

static uint32_t sv_drop_rng = 0x9e3779b9u;

static double sv_drop_rand01(void) {
    sv_drop_rng ^= sv_drop_rng << 13, sv_drop_rng ^= sv_drop_rng >> 17, sv_drop_rng ^= sv_drop_rng << 5;
    return (sv_drop_rng & 0xffffff) / (double)0x1000000;
}

static double sv_ramp(double t, double from, double by) { return by <= from ? t >= by : t <= from ? 0 : t >= by ? 1 : (t - from) / (by - from); }

static const char *sv_rupee_for(int base_life, double run_s) {
    static const char *const names[3] = {"Obj_Rupee_Green", "Obj_Rupee_Blue", "Obj_Rupee_Red"};
    int step = base_life < 6 ? 0 : base_life < 12 ? 1 : 2;
    if (run_s >= 0) {
        const double stretch = survivors_difficulty().clock_stretch;
        if (stretch > 0) run_s /= stretch;
        const double r = sv_drop_rand01(), red = scfg.rupee_red_top * sv_ramp(run_s, scfg.rupee_up_from, scfg.rupee_red_by);
        step += r < red ? 2 : r < red + scfg.rupee_blue_top * sv_ramp(run_s, scfg.rupee_up_from, scfg.rupee_blue_by);
    }
    return names[step > 2 ? 2 : step];
}

/* One rupee for each enemy death, marked on its own record (SvFoe dropped). A dead enemy's record stays in sv_foes until
   its slot is used again; the list of drops before this held the last 128 for 30 s, so every old death dropped again each
   30 s, and past 128 deaths 8 a tick without end: 289 of ours in the level, 1503 removed in 10 s (2026-12-04). */
static void sv_drops_tick(Ctx *c, int64_t now) {
    struct { float pos[3]; int base; char name[48]; } drops[SV_DROPS_A_TICK];
    int n = 0;
    AcquireSRWLockExclusive(&sv_foe_lock);
    for (int i = 0; i < SV_FOES && n < SV_DROPS_A_TICK; i++) {
        SvFoe *f = &sv_foes[i];
        if (!f->d || !f->enemy || !f->scaled || !f->dead || f->dropped || f->max_life <= 0) continue;
        f->dropped = 1;
        if (now - f->seen > SV_DROP_SEEN_NS) continue;   // (an old death not dropped then: none now)
        memcpy(drops[n].pos, f->pos, sizeof f->pos);
        drops[n].base = f->base_life > 0 ? f->base_life : (int)(f->max_life / scfg.life_scale + 0.5);
        memcpy(drops[n].name, f->name, sizeof drops[n].name);
        n++;
    }
    ReleaseSRWLockExclusive(&sv_foe_lock);
    for (int i = 0; i < n; i++) {
        float pos[3] = {drops[i].pos[0], drops[i].pos[1] + 0.5f, drops[i].pos[2]};
        survivors_end_kill(drops[i].name);
        const double run_s = survivors_run_seconds();
        const char *rupee = sv_rupee_for(drops[i].base, run_s);
        static int minute = -1, kinds[3];
        if (run_s >= 0 && (int)(run_s / 60) != minute) {
            if (minute >= 0) hos_log("survivors: drops: minute %d-%d: green %d, blue %d, red %d", minute, minute + 1, kinds[0], kinds[1], kinds[2]);
            minute = (int)(run_s / 60), kinds[0] = kinds[1] = kinds[2] = 0;
        }
        kinds[rupee[10] == 'G' ? 0 : rupee[10] == 'B' ? 1 : 2]++;
        survivors_loot_ours(rupee, pos);
        const int ok = survivors_create(c, rupee, pos, 1.0f);
        static int told;
        if (told < 40) told++, hos_log("survivors: drop: %s (base life %d) died at %.1f %.1f %.1f: %s %s", drops[i].name,
                                       drops[i].base, pos[0], pos[1], pos[2], rupee, ok ? "created" : "not created");
    }
}

static void sv_wallet_tick(Ctx *c, int64_t now, int start) {
    static int last = -1, pending, reset_from;
    if (start) last = -1, pending = 0;
    int w;
    if (!oot_gamedata_int(c, SV_CURRENT_RUPEE, &w) || w < 0) return;
    if (last < 0) {
        last = w;
        hos_log("survivors: xp: the wallet holds %d at the start (not counted)", w);
        return;
    }
    int gain = w - last;
    if (pending && w < reset_from) gain = w, pending = 0;
    if (gain > 0) sv_xp_add(gain, now);
    last = w;
    if (!pending && scfg.xp_wallet_reset && w >= scfg.xp_wallet_reset && oot_gamedata_set_int(c, SV_CURRENT_RUPEE, 0)) {
        pending = 1, reset_from = w;
        hos_log("survivors: xp: the wallet at %d: set to 0", w);
    }
}

#define SV_ACTOR_VT 0x84b45e18ULL
#define SV_RUPEES 64
#define SV_BODY_SET_VEL 0x817d0c20ULL   // main+0x17b0c20: (world, body id, float4 *velocity)
#define SV_WORLD_VT_GOT 0x84cc1b70ULL   // main+0x4ca1b70: [it] + 0x10 is the hknpWorld vtable
#define SV_WORLD_CHAIN 0x84c9df00ULL    // main+0x4c7df00: world 1 at [[[[it]] + 0xc0] + 0xc8] + 0xe0
typedef struct { uint64_t actor, rb, handle; uint32_t id; int64_t fly_at; float fly_dist; int said, size_said; } SvRupee;
static SvRupee sv_rupees[SV_RUPEES];
static int sv_rupee_n;

static uint64_t sv_load64(Ctx *c, uint64_t a) { return a && sv_plausible(a, 8) ? recomp_load64(c, a) : 0; }

static uint64_t sv_world(Ctx *c) {
    const uint64_t g = sv_load64(c, SV_WORLD_VT_GOT), vt = g ? g + 0x10 : 0;
    const uint64_t w = sv_load64(c, sv_load64(c, sv_load64(c, sv_load64(c, sv_load64(c, SV_WORLD_CHAIN)) + 0xc0) + 0xc8) + 0xe0);
    return vt && sv_plausible(w, 0x1100) && recomp_load64(c, w) == vt ? w : 0;
}

// the actor's rigid body and its Havok body id, as vr_physics.c owners_build finds them
static int sv_body_of(Ctx *c, uint64_t a, uint64_t *rb, uint32_t *id) {
    const uint64_t comp = sv_load64(c, sv_load64(c, sv_load64(c, a + 0x270) + 0x50) + 0x20);
    *rb = comp ? sv_load64(c, comp + 400) : 0;
    const uint64_t b = *rb ? sv_load64(c, *rb + 0x78) : 0;
    if (!b || !sv_plausible(b + 8, 4)) return 0;
    *id = recomp_load32(c, b + 8);
    return 1;
}

// the handle set_vel takes for body id in world w, when its record names rb; 0 none (as vr_physics.c takeable_by checks it)
static uint64_t sv_body_in(Ctx *c, uint64_t w, uint64_t rb, uint32_t id) {
    const uint32_t idx = id & 0xffffff;
    const uint64_t chunk = sv_load64(c, sv_load64(c, w + 0x48) + (idx / 42) * 8ULL);
    if (!chunk || !sv_plausible(chunk, 42 * 0xC0)) return 0;
    const uint64_t rec = chunk + (idx % 42) * 0xC0ULL;
    const uint32_t rid = recomp_load32(c, rec + 0x58), flags = recomp_load32(c, rec + 0x50);
    if ((rid & 0xffffff) != idx || rid >> 24 == 0 || flags & 4 || recomp_load64(c, rec + 0xB8) != rb) return 0;
    const uint64_t handle = recomp_load64(c, rec + 0xB0);
    return handle == (0x8000000000000000ULL | rid) ? handle : 0;
}

static void sv_set_vel(Ctx *c, uint64_t w, uint64_t handle, const float v[3]) {
    const A64Fn f = a64_lookup(SV_BODY_SET_VEL);
    if (!f) return;
    const Ctx saved = *c;
    const uint64_t frame = (c->x[31] - 0x400) & ~0xfULL, vec = frame + 0x200;
    const float v4[4] = {v[0], v[1], v[2], 0};
    memcpy(A64_PTR(vec), v4, sizeof v4);
    c->x[31] = frame;
    c->x[0] = w, c->x[1] = handle, c->x[2] = vec, c->x[3] = 0, c->x[4] = 0;
    f(c);
    *c = saved;
}

static int sv_is_rupee(Ctx *c, uint64_t a) {
    char name[48];
    return sv_plausible(a, 0x328) && recomp_load64(c, a) == SV_ACTOR_VT && sv_actor_name(c, a, name) && !strncmp(name, "Obj_Rupee_", 10);
}

static uint64_t sv_model_instance(Ctx *c, uint64_t actor) {
    const A64Fn model_of = a64_lookup(0x80994de0ULL);
    if (!model_of) return 0;
    const Ctx saved = *c;
    c->x[31] = (c->x[31] - 0x100) & ~0xfULL;
    c->x[0] = actor, c->x[1] = 0, c->x[2] = 0, c->x[8] = 0;
    model_of(c);
    const uint64_t model = c->x[0];
    *c = saved;
    if (!sv_plausible(model + 0x28, 8) || !recomp_load32(c, model + 0x20)) return 0;
    return sv_load64(c, sv_load64(c, sv_load64(c, model + 0x28)));
}

// the model's skeleton (+0x18 local records 0x60 each, +0x20 world matrices 0x40 each) and its bone count; 0: not found
static uint64_t sv_model_skeleton(Ctx *c, uint64_t actor, int *bones) {
    *bones = 0;
    const uint64_t instance = sv_model_instance(c, actor);
    const uint64_t skeleton = instance && sv_plausible(instance + 0xf8, 8) ? sv_load64(c, instance + 0xf8) : 0;
    const uint64_t resource = skeleton && sv_plausible(skeleton, 0x28) ? sv_load64(c, skeleton) : 0;
    *bones = resource && sv_plausible(resource + 0x38, 4) ? (int)(recomp_load32(c, resource + 0x38) & 0xffff) : 0;
    return *bones > 0 && *bones <= 64 ? skeleton : 0;
}

// the model's bone world matrices (0x40 each: 4 columns of float4) and their count
uint64_t sv_model_worlds(Ctx *c, uint64_t actor, int *bones) {
    const uint64_t skeleton = sv_model_skeleton(c, actor, bones);
    const uint64_t worlds = skeleton ? sv_load64(c, skeleton + 0x20) : 0;
    return worlds && sv_plausible(worlds, (uint64_t)*bones * 0x40) ? worlds : 0;
}

// as main+0x142aa0 marks a model whose bone world matrix it wrote: main+0x7bb80 then makes its bounding sphere again
void sv_model_bones_written(Ctx *c, uint64_t actor) {
    const uint64_t instance = sv_model_instance(c, actor);
    if (instance && sv_plausible(instance + 0x12, 2)) recomp_store16(c, instance + 0x12, (uint16_t)(recomp_load16(c, instance + 0x12) | 0x280));
}

static double sv_col_len(Ctx *c, uint64_t m, int col) {
    const double x = oot_load_float(c, m + col * 16), y = oot_load_float(c, m + col * 16 + 4), z = oot_load_float(c, m + col * 16 + 8);
    return sqrt(x * x + y * y + z * z);
}

int sv_bone_sane(Ctx *c, uint64_t m) {
    for (int col = 0; col < 3; col++) {
        const double len = sv_col_len(c, m, col);
        if (!(len > 0.01 && len < 50)) return 0;
    }
    return 1;
}

#define SV_LOCAL_SCALE_NOT_ONE 0x2000000u   // with 0x1000000 also set, the game skips the local scale (build/ghidra/decomp_bones2.c:118)
#define SV_SIZE_WRITTEN 1
#define SV_SIZE_NOT_FOUND_SAID 2

static void sv_store_float(Ctx *c, uint64_t a, float v) {
    uint32_t bits;
    memcpy(&bits, &v, 4);
    recomp_store32(c, a, bits);
}

static void sv_rupee_size(Ctx *c, SvRupee *r) {
    static int told;
    static struct { char name[48]; int state; } kinds[8];   // state 1: written, 2: read back and logged
    int bones;
    const uint64_t skeleton = sv_model_skeleton(c, r->actor, &bones);   // looked up each time: the model may be freed before the actor
    const uint64_t locals = skeleton ? sv_load64(c, skeleton + 0x18) : 0, worlds = skeleton ? sv_load64(c, skeleton + 0x20) : 0;
    if (!locals || !worlds || !sv_plausible(locals, (uint64_t)bones * 0x60) || !sv_plausible(worlds, (uint64_t)bones * 0x40) || !sv_bone_sane(c, worlds)) {
        if (!(r->size_said & SV_SIZE_NOT_FOUND_SAID) && told < 10)
            r->size_said |= SV_SIZE_NOT_FOUND_SAID, told++, hos_log("survivors: size: rupee %#llx: bones not found", (unsigned long long)r->actor);
        return;
    }
    const float s = (float)scfg.rupee_scale;
    char name[48];
    int kind = 8;
    if (sv_actor_name(c, r->actor, name))
        for (kind = 0; kind < 8 && kinds[kind].name[0] && strcmp(kinds[kind].name, name); kind++) {}
    if (kind < 8 && kinds[kind].state == 1 && r->size_said & SV_SIZE_WRITTEN) {
        kinds[kind].state = 2;
        hos_log("survivors: size: %s: root local scale written %.2f, read back a tick later %.2f %.2f %.2f, flags %#x; root world column lengths %.2f %.2f %.2f; %d bones, bone 1 flags %#x",
                name, s, oot_load_float(c, locals + 0x10), oot_load_float(c, locals + 0x14), oot_load_float(c, locals + 0x18), recomp_load32(c, locals),
                sv_col_len(c, worlds, 0), sv_col_len(c, worlds, 1), sv_col_len(c, worlds, 2), bones, bones > 1 ? recomp_load32(c, locals + 0x60) : 0);
    }
    recomp_store32(c, locals, recomp_load32(c, locals) & ~SV_LOCAL_SCALE_NOT_ONE);
    for (int k = 0; k < 3; k++) sv_store_float(c, locals + 0x10 + 4 * (uint64_t)k, s);
    // a rupee that lies still keeps its world matrices: the game makes them again only when it moves (triforce-work/logs/round2_triforce_log.txt)
    float root_t[3];
    for (int k = 0; k < 3; k++) root_t[k] = oot_load_float(c, worlds + 48 + 4 * (uint64_t)k);
    for (int b = 0; b < bones; b++) {
        const uint64_t m = worlds + (uint64_t)b * 0x40;
        const double len = sv_col_len(c, m, 0);
        if (!sv_bone_sane(c, m) || fabs(len - s) < 0.05 * s) continue;
        const double f = s / len;
        for (int k = 0; k < 12; k++)
            if (k % 4 != 3) sv_store_float(c, m + 4 * (uint64_t)k, (float)(oot_load_float(c, m + 4 * (uint64_t)k) * f));
        for (int k = 0; b && k < 3; k++)
            sv_store_float(c, m + 48 + 4 * (uint64_t)k, (float)(root_t[k] + (oot_load_float(c, m + 48 + 4 * (uint64_t)k) - root_t[k]) * f));
    }
    r->size_said |= SV_SIZE_WRITTEN;
    if (kind < 8 && !kinds[kind].name[0]) memcpy(kinds[kind].name, name, sizeof name), kinds[kind].state = 1;
}

static void sv_rupees_find(Ctx *c, uint64_t link) {
    (void)link;
    uint64_t found[SV_RUPEES], got[SV_RUPEES];
    const float *at = (const float *)survivors_link_pos;
    const float centre[3] = {at[0], at[1], at[2]};
    const int all = survivors_actors_named(c, "Obj_Rupee_", centre, 1000.0f, found, SV_RUPEES);
    int n = 0;
    for (int i = 0; i < all; i++)
        if (sv_is_rupee(c, found[i])) got[n++] = found[i];
    static int told;
    if (n != sv_rupee_n && told < 20) told++, hos_log("survivors: magnet: %d rupees among %d actors", n, survivors_actors_total());
    SvRupee next[SV_RUPEES];
    memset(next, 0, sizeof next);
    for (int i = 0; i < n; i++) {
        next[i].actor = got[i];
        for (int k = 0; k < sv_rupee_n; k++)
            if (sv_rupees[k].actor == got[i]) next[i] = sv_rupees[k];
    }
    static int gone_told;
    const int64_t now = hos_now_ns();
    for (int k = 0; k < sv_rupee_n; k++) {
        int kept = 0;
        for (int i = 0; i < n && !kept; i++) kept = got[i] == sv_rupees[k].actor;
        if (!kept && sv_rupees[k].fly_at && gone_told < 20)
            gone_told++, hos_log("survivors: magnet: a flying rupee is gone %.2f s after it set off %.1f m away (picked up?)",
                                 (now - sv_rupees[k].fly_at) * 1e-9, sv_rupees[k].fly_dist);
    }
    memcpy(sv_rupees, next, sizeof next);
    sv_rupee_n = n;
}

static void sv_magnet_tick(Ctx *c, uint64_t link, int64_t now) {
    static int64_t found_at, last;
    if (survivors_held) {
        for (int i = 0; i < sv_rupee_n; i++)
            if (sv_rupees[i].fly_at && last) sv_rupees[i].fly_at += now - last;
        last = now;
        return;
    }
    const double dt = last && now > last ? fmin((now - last) * 1e-9, 0.1) : 0;
    last = now;
    if (now - found_at > 250000000LL) found_at = now, sv_rupees_find(c, link);
    const float to[3] = {oot_load_float(c, link + 0x31c), oot_load_float(c, link + 0x320) + 0.5f, oot_load_float(c, link + 0x324)};
    const uint64_t w = sv_world(c);
    static int told;
    for (int i = 0; i < sv_rupee_n; i++) {
        SvRupee *r = &sv_rupees[i];
        if (!sv_is_rupee(c, r->actor)) continue;
        if (scfg.rupee_scale != 1) sv_rupee_size(c, r);
        float p[3];
        for (int k = 0; k < 3; k++) p[k] = oot_load_float(c, r->actor + 0x31c + 4 * (uint64_t)k);
        const double dx = to[0] - p[0], dy = to[1] - p[1], dz = to[2] - p[2], dist = sqrt(dx * dx + dy * dy + dz * dz);
        if (!r->fly_at) {
            if (hypot(dx, dz) > scfg.pickup_range) continue;
            r->fly_at = now, r->fly_dist = (float)dist;
        }
        r->handle = r->rb ? sv_body_in(c, w, r->rb, r->id) : 0;
        if (!r->handle) {
            const int found = sv_body_of(c, r->actor, &r->rb, &r->id);
            r->handle = found && w ? sv_body_in(c, w, r->rb, r->id) : 0;
            if (!r->said && told < 12) r->said = 1, told++, hos_log("survivors: magnet: rupee %#llx: body %s (rb %#llx, id %#x), world %#llx %s", (unsigned long long)r->actor,
                                           found ? "found" : "NOT found", (unsigned long long)r->rb, r->id, (unsigned long long)w,
                                           r->handle ? "holds it" : "does NOT hold it");
            if (!r->handle) {
                r->rb = 0;
                continue;
            }
        }
        const double t = (now - r->fly_at) * 1e-9, speed = fmin(scfg.pickup_speed * (1 + 3 * t), dt > 0 ? dist / dt : 0);
        const float v[3] = {(float)(dx / fmax(dist, 1e-3) * speed), (float)(dy / fmax(dist, 1e-3) * speed), (float)(dz / fmax(dist, 1e-3) * speed)};
        sv_set_vel(c, w, r->handle, v);
    }
}

void survivors_xp_tick(Ctx *c, uint64_t actor, int64_t now) {
    static int in_run;
    if (!topdown_field || (survivors_hub_live && !survivors_tutorial_on())) {
        if (in_run) in_run = 0, sv_xp_reset();
        return;
    }
    if (!hos_survivors_arena()) {
        in_run = in_run ? 2 : 0;
        return;
    }
    const int start = in_run != 1;
    if (!in_run) sv_xp_reset(), survivors_end_reset(), hos_log("survivors: xp: a run starts");
    in_run = 1;
    if (scfg.rupee_drop) sv_drops_tick(c, now);
    if (actor) sv_magnet_tick(c, actor, now);
    sv_wallet_tick(c, now, start);
}

int survivors_xp_hud(MkwVkSurvivors *f, int64_t now) {
    if (!topdown_field || (survivors_hub_live && !survivors_tutorial_lets(SV_TUT_XP))) return 0;   // (the hub: no XP bar)
    if (survivors_boss_room_hud() == 0) return 0;   // (a boss room before its intro is over: none)
    AcquireSRWLockShared(&sv_xp_lock);
    const int need = sv_xp_need(sv_level);
    f->xp_level = sv_level;
    f->xp_fill = need > 0 ? (float)sv_into / (float)need : 0.0f;
    const double since = sv_level_at ? (now - sv_level_at) * 1e-9 : 99;
    f->xp_flash = since < 0.8 ? (float)(1 - since / 0.8) : 0.0f;
    ReleaseSRWLockShared(&sv_xp_lock);
    return f->xp_on = 1;
}

int survivors_body_shift(Ctx *c, uint64_t actor, const float by[3]) {
    const uint64_t w = sv_world(c);
    uint64_t rb;
    uint32_t id;
    const uint64_t handle = w && sv_body_of(c, actor, &rb, &id) ? sv_body_in(c, w, rb, id) : 0;
    const uint64_t vt = handle ? recomp_load64(c, w + 0x18) : 0;
    const A64Fn set_position = sv_plausible(vt + 0x98, 8) ? a64_lookup(recomp_load64(c, vt + 0x98)) : 0;   // setBodyPosition
    if (!set_position) return 0;
    const uint32_t idx = id & 0xffffff;
    const uint64_t rec = sv_load64(c, sv_load64(c, w + 0x48) + (idx / 42) * 8ULL) + (idx % 42) * 0xC0ULL;
    double to[4] = {0};
    for (int k = 0; k < 3; k++) to[k] = oot_load_float(c, rec + 0x30 + 4 * (uint64_t)k) + by[k];
    const Ctx saved = *c;
    const uint64_t frame = (c->x[31] - 0x400) & ~0xfULL, vec = frame + 0x200;
    memcpy(A64_PTR(vec), to, sizeof to);
    c->x[31] = frame;
    c->x[0] = w + 0x18, c->x[1] = handle, c->x[2] = vec, c->x[3] = 0;
    set_position(c);
    *c = saved;
    for (int k = 0; k < 3; k++) {
        const uint64_t at = rb + 0x8c + 16 * (uint64_t)k;   // the rigid body's own 3x4 pose
        const float v = oot_load_float(c, at) + by[k];
        memcpy(A64_PTR(at), &v, 4);
    }
    return 1;
}

int survivors_body_velocity(Ctx *c, uint64_t actor, const float v[3]) {
    const uint64_t w = sv_world(c);
    uint64_t rb;
    uint32_t id;
    const uint64_t handle = w && sv_body_of(c, actor, &rb, &id) ? sv_body_in(c, w, rb, id) : 0;
    if (handle) sv_set_vel(c, w, handle, v);
    return handle != 0;
}
