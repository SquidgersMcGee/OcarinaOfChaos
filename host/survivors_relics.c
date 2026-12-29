#include "survivors.h"

#define NEAR_MAX 48
#define RING_SHOW 0.45   // seconds a Hammer or Nuts ring shows
#define ARROW_SHOW 0.3   // seconds the arrows show
#define ARROW_HALF_WIDTH 0.7   // metres either side of an arrow's line
#define SHIELD_RADIUS 1.2   // metres, Nayru's Love ring
#define SHIELD_FADE 0.5   // seconds the ring fades at the end
#define HOOK_SHOW 0.4   // seconds a hookshot chain goes out and back
#define HOOK_HALF_WIDTH 0.6   // metres either side of a chain's line
#define HOOK_FAN 0.2618   // radians between two chains, 15 degrees
#define BOLT_SHOW 0.15   // seconds a bow or ice arrow flies
#define BOW_HALF_WIDTH 0.5   // metres either side of the bow arrow's line
#define BOW_KEPT 0.8   // the share of its damage the bow's arrow keeps after each enemy
#define BOW_CONE 0.1745   // radians between two bow arrows, 10 degrees
#define BURN_S 3.0   // seconds a Fire Arrows burn lasts
#define BURN_TICK 0.5   // seconds between two burn hits
#define ICE_FREEZE_S 0.5
#define ICE_SLOW_S 3.0
#define ELEMENTS 64

static SRWLOCK relic_lock = SRWLOCK_INIT;
static struct { int64_t at; float r; } rings[2];   // RELIC_HAMMER, RELIC_NUTS
static struct { int64_t at; int n; float from[MKWVK_SURV_ARROWS][3], to[MKWVK_SURV_ARROWS][3]; } shots;
static struct { int64_t at; int n; float range, dir[MKWVK_SURV_ARROWS][2]; } hooks;
static struct { int64_t at; int n; float from[MKWVK_SURV_ARROWS][3], to[MKWVK_SURV_ARROWS][3]; int ice[MKWVK_SURV_ARROWS]; } bolts;
static double bow_burn, bow_slow;   // Fire Arrows: share of a hit dealt again over BURN_S; Ice Arrows: share of the walk taken away
static struct { uint64_t d; double per_tick, next, left; } burns[ELEMENTS];
static struct { uint64_t d, actor; double share; int64_t until; float last[3]; int have_last, told; float frame0; int64_t frame0_at; } slows[ELEMENTS];
static double shield_left;   // seconds
static int shield_str;   // quarter hearts
static uint8_t shield_fx[8] = {0xff};   // the game's effect handle; [0] 0xff none
static int shield_fx_failed;

static int relic_damage(double damage, int life) {
    int dmg = (int)(damage + 0.5);
    if (dmg < 1) dmg = 1;
    return dmg > life ? life : dmg;
}

static int relic_ring(int relic, const char *name, double damage, double radius, double stun) {
    const int64_t now = hos_now_ns();
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    uint64_t d[NEAR_MAX], actor[NEAR_MAX];
    float pos[NEAR_MAX][3];
    int life[NEAR_MAX];
    const int n = survivors_foes_near(link, radius, now, d, actor, pos, life, NEAR_MAX);
    for (int k = 0; k < n; k++) {
        if (stun > 0) survivors_stun(d[k], stun);
        survivors_deal_later(d[k], relic_damage(damage, life[k]));
    }
    AcquireSRWLockExclusive(&relic_lock);
    rings[relic].at = now, rings[relic].r = (float)radius;
    ReleaseSRWLockExclusive(&relic_lock);
    static int told[2];
    if (told[relic] < 20) told[relic]++, hos_log("survivors: weapon: %s: %d enemies within %.1f m, %.0f damage each, stun %.1f s", name, n, radius, damage, stun);
    return 1;
}

static int relic_arrows(double damage, double range, int count) {
    const int64_t now = hos_now_ns();
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    uint64_t d[NEAR_MAX], actor[NEAR_MAX];
    float pos[NEAR_MAX][3];
    int life[NEAR_MAX], taken[NEAR_MAX] = {0};
    const int n = survivors_foes_near(link, range, now, d, actor, pos, life, NEAR_MAX);
    if (!n) return 0;
    struct { float from[3], to[3]; } made[MKWVK_SURV_ARROWS];
    int arrows = 0, hits = 0;
    for (int a = 0; a < count && a < MKWVK_SURV_ARROWS; a++) {
        int pick = -1;
        double best = 1e30;
        for (int i = 0; i < n; i++) {
            const double dx = pos[i][0] - link[0], dz = pos[i][2] - link[2], d2 = dx * dx + dz * dz;
            if (!taken[i] && d2 < best) best = d2, pick = i;
        }
        if (pick < 0) break;
        taken[pick] = 1;
        double dx = pos[pick][0] - link[0], dz = pos[pick][2] - link[2];
        const double len = hypot(dx, dz);
        if (len < 0.01) dx = 0, dz = 1;
        else dx /= len, dz /= len;
        for (int i = 0; i < n; i++) {
            const double rx = pos[i][0] - link[0], rz = pos[i][2] - link[2];
            const double along = rx * dx + rz * dz, across = fabs(rx * dz - rz * dx);
            if (along < 0 || along > range || across > ARROW_HALF_WIDTH) continue;
            survivors_deal_later(d[i], relic_damage(damage, life[i]));
            hits++;
        }
        memcpy(made[arrows].from, link, sizeof made[arrows].from);
        made[arrows].from[1] += 1.0f;
        made[arrows].to[0] = (float)(link[0] + range * dx), made[arrows].to[1] = link[1] + 1.0f, made[arrows].to[2] = (float)(link[2] + range * dz);
        arrows++;
    }
    AcquireSRWLockExclusive(&relic_lock);
    shots.at = now, shots.n = arrows;
    for (int a = 0; a < arrows; a++) memcpy(shots.from[a], made[a].from, sizeof shots.from[a]), memcpy(shots.to[a], made[a].to, sizeof shots.to[a]);
    ReleaseSRWLockExclusive(&relic_lock);
    static int told;
    if (told < 20) told++, hos_log("survivors: weapon: Light Arrows: %d arrows, %d enemies hit, %.0f damage each", arrows, hits, damage);
    return 1;
}

static int relic_nearest(const float link[3], float pos[][3], int n, int taken[]) {
    int pick = -1;
    double best = 1e30;
    for (int i = 0; i < n; i++) {
        const double dx = pos[i][0] - link[0], dz = pos[i][2] - link[2], d2 = dx * dx + dz * dz;
        if (!taken[i] && d2 < best) best = d2, pick = i;
    }
    return pick;
}

static int relic_hookshot(double damage, double range, int count) {
    const int64_t now = hos_now_ns();
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    uint64_t d[NEAR_MAX], actor[NEAR_MAX];
    float pos[NEAR_MAX][3];
    int life[NEAR_MAX], taken[NEAR_MAX] = {0}, hit[NEAR_MAX] = {0};
    const int n = survivors_foes_near(link, range, now, d, actor, pos, life, NEAR_MAX);
    if (!n) return 0;
    const int pick = relic_nearest(link, pos, n, taken);
    if (pick < 0) return 0;
    const double aim = atan2(pos[pick][0] - link[0], pos[pick][2] - link[2]);
    float dir[MKWVK_SURV_ARROWS][2];
    const int chains = count < 1 ? 1 : count > MKWVK_SURV_ARROWS ? MKWVK_SURV_ARROWS : count;
    int hits = 0;
    for (int a = 0; a < chains; a++) {
        const double turn = aim + (a - (chains - 1) * 0.5) * HOOK_FAN, dx = sin(turn), dz = cos(turn);
        for (int i = 0; i < n; i++) {
            const double rx = pos[i][0] - link[0], rz = pos[i][2] - link[2];
            const double along = rx * dx + rz * dz, across = fabs(rx * dz - rz * dx);
            if (hit[i] || along < 0 || along > range || across > HOOK_HALF_WIDTH) continue;
            hit[i] = 1;
            survivors_deal_later(d[i], relic_damage(damage, life[i]));
            hits++;
        }
        dir[a][0] = (float)dx, dir[a][1] = (float)dz;
    }
    AcquireSRWLockExclusive(&relic_lock);
    hooks.at = now, hooks.n = chains, hooks.range = (float)range;
    memcpy(hooks.dir, dir, sizeof dir);
    ReleaseSRWLockExclusive(&relic_lock);
    static int told;
    if (told < 20) told++, hos_log("survivors: weapon: Hookshot: %d chains in a fan, %d enemies hit, %.0f damage each", chains, hits, damage);
    return 1;
}

void survivors_bow_elements(double burn, double slow) {
    AcquireSRWLockExclusive(&relic_lock);
    bow_burn = burn, bow_slow = slow;
    ReleaseSRWLockExclusive(&relic_lock);
}

static void bow_burn_add(uint64_t d, int hit) {   // the caller holds relic_lock
    int slot = -1;
    for (int i = 0; i < ELEMENTS && slot < 0; i++)
        if (burns[i].d == d) slot = i;
    for (int i = 0; i < ELEMENTS && slot < 0; i++)
        if (!burns[i].d) slot = i;
    if (slot < 0) return;
    const double per_tick = hit * bow_burn / (BURN_S / BURN_TICK);
    if (burns[slot].d != d || burns[slot].per_tick < per_tick) burns[slot].per_tick = per_tick;
    if (burns[slot].d != d) burns[slot].next = BURN_TICK;
    burns[slot].d = d, burns[slot].left = BURN_S;
}

static void bow_slow_add(uint64_t d, uint64_t actor, int64_t now) {   // the caller holds relic_lock
    int slot = -1;
    for (int i = 0; i < ELEMENTS && slot < 0; i++)
        if (slows[i].d == d) slot = i;
    for (int i = 0; i < ELEMENTS && slot < 0; i++)
        if (!slows[i].d || slows[i].until < now) slot = i;
    if (slot < 0) return;
    if (slows[slot].d != d) memset(&slows[slot], 0, sizeof slows[slot]);
    slows[slot].d = d, slows[slot].actor = actor, slows[slot].until = now + (int64_t)((ICE_FREEZE_S + ICE_SLOW_S) * 1e9);
    if (slows[slot].share < bow_slow) slows[slot].share = bow_slow;
}

static int relic_bow(double damage, double range, int count) {
    const int64_t now = hos_now_ns();
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    uint64_t d[NEAR_MAX], actor[NEAR_MAX];
    float pos[NEAR_MAX][3];
    int life[NEAR_MAX], none[NEAR_MAX] = {0};
    const int n = survivors_foes_near(link, range, now, d, actor, pos, life, NEAR_MAX);
    if (!n) return 0;
    const int pick = relic_nearest(link, pos, n, none);
    if (pick < 0) return 0;
    const double aim = atan2(pos[pick][0] - link[0], pos[pick][2] - link[2]);
    const int arrows = count < 1 ? 1 : count > MKWVK_SURV_ARROWS ? MKWVK_SURV_ARROWS : count;
    AcquireSRWLockExclusive(&relic_lock);
    const int fire = bow_burn > 0, ice = bow_slow > 0;
    int hits = 0;
    for (int a = 0; a < arrows; a++) {
        const double turn = aim + (a - (arrows - 1) * 0.5) * BOW_CONE, dx = sin(turn), dz = cos(turn);
        int taken[NEAR_MAX] = {0};
        double dealt = damage;
        for (;;) {
            int next = -1;
            double best = 1e30;
            for (int i = 0; i < n; i++) {
                const double rx = pos[i][0] - link[0], rz = pos[i][2] - link[2];
                const double along = rx * dx + rz * dz, across = fabs(rx * dz - rz * dx);
                if (!taken[i] && along >= 0 && along <= range && across <= BOW_HALF_WIDTH && along < best) best = along, next = i;
            }
            if (next < 0) break;
            taken[next] = 1;
            const int hit = relic_damage(dealt, life[next]);
            survivors_deal_later(d[next], hit);
            if (fire) bow_burn_add(d[next], hit);
            if (ice) survivors_stun(d[next], ICE_FREEZE_S), bow_slow_add(d[next], actor[next], now);
            dealt *= BOW_KEPT;
            hits++;
        }
        bolts.from[a][0] = link[0], bolts.from[a][1] = link[1] + 1.0f, bolts.from[a][2] = link[2];
        bolts.to[a][0] = (float)(link[0] + range * dx), bolts.to[a][1] = link[1] + 1.0f, bolts.to[a][2] = (float)(link[2] + range * dz);
        bolts.ice[a] = ice ? 1 : fire ? 2 : 0;
    }
    bolts.at = now, bolts.n = arrows;
    ReleaseSRWLockExclusive(&relic_lock);
    static int told;
    if (told < 20) told++, hos_log("survivors: weapon: Fairy Bow: %d arrows in a cone, %.0f m, %d hits, %.0f damage to the first%s%s", arrows, range, hits, damage,
                                   fire ? ", burning" : "", ice ? ", freezing and slowing" : "");
    return 1;
}

int survivors_relic_use(int relic, double damage, double size, int count, double seconds) {
    if (relic == RELIC_HOOKSHOT) return relic_hookshot(damage, size, count);
    if (relic == RELIC_BOW) return relic_bow(damage, size, count);
    if (relic == RELIC_HAMMER) return relic_ring(relic, "Megaton Hammer", damage, size, 0);
    if (relic == RELIC_NUTS) return relic_ring(relic, "Deku Nuts", damage, size, seconds);
    if (relic == RELIC_ARROWS) return relic_arrows(damage, size, count);
    if (relic != RELIC_NAYRU) return 0;
    AcquireSRWLockExclusive(&relic_lock);
    shield_left = seconds, shield_str = count;
    ReleaseSRWLockExclusive(&relic_lock);
    hos_log("survivors: weapon: Nayru's Love: a shield of %d quarter hearts for %.1f s", count, seconds);
    return 1;
}

int survivors_shield_back(int drop) {
    AcquireSRWLockShared(&relic_lock);
    const int back = shield_str > 0 && shield_left > 0 && drop > 0 ? (drop < shield_str ? drop : shield_str) : 0;
    ReleaseSRWLockShared(&relic_lock);
    return back;
}

void survivors_shield_spent(int back) {
    AcquireSRWLockExclusive(&relic_lock);
    shield_str -= back;
    const int str = shield_str;
    if (str <= 0) shield_str = 0, shield_left = 0;
    ReleaseSRWLockExclusive(&relic_lock);
    if (str > 0) hos_log("survivors: weapon: Nayru's Love took %d quarter hearts, %d left", back, str);
    else hos_log("survivors: weapon: Nayru's Love took %d quarter hearts and broke", back);
}

void survivors_relics_tick(double dt, int hold, int64_t now) {
    AcquireSRWLockExclusive(&relic_lock);
    int ended = 0;
    if (shield_left > 0 && !hold && (shield_left -= dt) <= 0) ended = shield_str, shield_str = 0, shield_left = 0;
    struct { uint64_t d; int dmg; } due[ELEMENTS];
    int n_due = 0;
    for (int i = 0; i < ELEMENTS && !hold; i++) {
        if (!burns[i].d) continue;
        burns[i].left -= dt;
        if ((burns[i].next -= dt) <= 0) {
            burns[i].next += BURN_TICK;
            const int dmg = burns[i].per_tick > 0 ? (int)fmax(1, burns[i].per_tick + 0.5) : 0;
            if (dmg > 0) due[n_due].d = burns[i].d, due[n_due].dmg = dmg, n_due++;
        }
        if (burns[i].left <= 0) burns[i].d = 0;
    }
    if (hold)
        for (int i = 0; i < ELEMENTS; i++)
            if (slows[i].d) slows[i].until += (int64_t)(dt * 1e9), slows[i].have_last = 0;
    ReleaseSRWLockExclusive(&relic_lock);
    for (int k = 0; k < n_due; k++) {
        int life = 0;
        AcquireSRWLockShared(&sv_foe_lock);
        for (int i = 0; i < SV_FOES; i++)
            if (sv_foes[i].d == due[k].d && sv_foes[i].enemy && !sv_foes[i].dead && now - sv_foes[i].seen < 300000000LL) life = sv_foes[i].life;
        ReleaseSRWLockShared(&sv_foe_lock);
        if (life > 0) survivors_deal_later(due[k].d, due[k].dmg < life ? due[k].dmg : life);
    }
    static int told;
    if (n_due && told < 12) told++, hos_log("survivors: weapon: Fire Arrows: %d enemies burn for %d damage", n_due, due[0].dmg);
    if (ended) hos_log("survivors: weapon: Nayru's Love timed out with %d quarter hearts left", ended);
}

// animation slot 0's entry: [[[[[actor+0x270]+0x40]+0x18]+0x18]+0x20]; +0xd4 is AS play's rate argument (asplay3_2026-12-03.c:90), +0x10c the frame
static uint64_t slow_anim_entry(Ctx *c, uint64_t actor) {
    uint64_t x = sv_plausible(actor + 0x270, 8) ? recomp_load64(c, actor + 0x270) : 0;
    const int at[] = {0x40, 0x18, 0x18, 0x20, 0};
    for (int i = 0; i < 5 && x; i++) x = sv_plausible(x + at[i], 8) ? recomp_load64(c, x + at[i]) : 0;
    return x && sv_plausible(x + 0xd4, 0x3c) ? x : 0;
}

void survivors_relics_slow(Ctx *c, int hold, int64_t now) {
    if (hold) return;
    static int told;
    AcquireSRWLockExclusive(&relic_lock);
    for (int i = 0; i < ELEMENTS; i++) {
        if (!slows[i].d) continue;
        const uint64_t a = slows[i].actor, entry = slow_anim_entry(c, a);
        int live = 0;
        AcquireSRWLockShared(&sv_foe_lock);
        for (int k = 0; k < SV_FOES && !live; k++) live = sv_foes[k].d == slows[i].d && sv_foes[k].actor == a && !sv_foes[k].dead;
        ReleaseSRWLockShared(&sv_foe_lock);
        if (!live || now >= slows[i].until) {
            const float one = 1.0f;
            if (live && entry) memcpy(A64_PTR(entry + 0xd4), &one, 4);
            slows[i].d = 0;
            continue;
        }
        const float rate = (float)(1 - slows[i].share);
        if (entry) {
            const float frame = oot_load_float(c, entry + 0x10c);
            if (!slows[i].frame0_at) slows[i].frame0 = frame, slows[i].frame0_at = now;
            else if (!slows[i].told && now - slows[i].frame0_at > 1000000000LL && told < 8) {
                slows[i].told = 1, told++;
                hos_log("survivors: weapon: Ice Arrows: anim rate %.2f written; slot 0 frame went %.1f -> %.1f in %.2f s (test of the rate field)", rate,
                        slows[i].frame0, frame, (now - slows[i].frame0_at) * 1e-9);
            }
            memcpy(A64_PTR(entry + 0xd4), &rate, 4);
        }
        float at[3];
        for (int k = 0; k < 3; k++) at[k] = oot_load_float(c, a + 0x31c + 4 * (uint64_t)k);
        if (slows[i].have_last) {
            const float step[3] = {at[0] - slows[i].last[0], 0, at[2] - slows[i].last[2]};
            if (hypot(step[0], step[2]) < 1.0) {
                const float back[3] = {(float)(-slows[i].share * step[0]), 0, (float)(-slows[i].share * step[2])};
                if (survivors_body_shift(c, a, back)) at[0] += back[0], at[2] += back[2];
            }
        }
        memcpy(slows[i].last, at, sizeof at), slows[i].have_last = 1;
    }
    ReleaseSRWLockExclusive(&relic_lock);
}

// notes/ghidra/elink-effects.md "Nayru's Love": the Player key that plays Chm_Magic_Item_NayruLove_00
static void shield_fx_stop(Ctx *c) {
    if (shield_fx[0] == 0xff) return;
    const uint64_t sp = (c->x[31] - 0x100) & ~15ULL;
    for (int i = 0; i < 8; i++) recomp_store8_sp(c, sp + i, shield_fx[i]);
    Ctx call = *c;
    call.x[31] = sp - 0x40;
    sv_guest_call(&call, 0x807ec120ULL, sp, 0, 0, 0);
    shield_fx[0] = 0xff;
}

static int shield_fx_play(Ctx *c, uint64_t actor) {
    static const char key[] = "NayruLove";
    static int told;
    const uint64_t components = recomp_load64(c, actor + 624), elink = sv_plausible(components, 8) ? recomp_load64(c, components + 0x68) : 0;
    if (!sv_plausible(elink, 8)) {
        if (told < 12) told++, hos_log("survivors: weapon: Nayru's Love effect: no ELink component (%#llx)", (unsigned long long)elink);
        return 0;
    }
    const uint64_t sp = (c->x[31] - 0x100) & ~15ULL;
    for (size_t i = 0; i < sizeof key; i++) recomp_store8_sp(c, sp + 0x20 + i, (uint8_t)key[i]);
    recomp_store64_sp(c, sp, sp + 0x20);
    for (int i = 0; i < 8; i++) recomp_store8_sp(c, sp + 16 + i, 0xff);
    Ctx call = *c;
    call.x[31] = sp - 0x40;
    sv_guest_call(&call, 0x8045fd50ULL, elink, sp, sp + 16, 0);
    for (int i = 0; i < 8; i++) shield_fx[i] = recomp_load8(c, sp + 16 + i);
    if (told < 12) told++, hos_log("survivors: weapon: Nayru's Love effect: key \"%s\" on ELink %#llx: handle pool %u (%s)", key,
                                   (unsigned long long)elink, shield_fx[0], shield_fx[0] != 0xff ? "played" : "NO handle, ring drawn");
    return shield_fx[0] != 0xff;
}

void survivors_relics_fx(Ctx *c, uint64_t actor) {
    AcquireSRWLockShared(&relic_lock);
    const int on = shield_left > 0 && shield_str > 0;
    ReleaseSRWLockShared(&relic_lock);
    if (!on) {
        shield_fx_stop(c), shield_fx_failed = 0;
        return;
    }
    if (shield_fx[0] == 0xff && !shield_fx_failed) shield_fx_failed = !shield_fx_play(c, actor);
}

void survivors_relics_reset(void) {
    AcquireSRWLockExclusive(&relic_lock);
    memset(rings, 0, sizeof rings);
    memset(&shots, 0, sizeof shots);
    memset(&hooks, 0, sizeof hooks);
    memset(&bolts, 0, sizeof bolts);
    memset(burns, 0, sizeof burns);
    memset(slows, 0, sizeof slows);
    bow_burn = bow_slow = 0;
    shield_left = 0, shield_str = 0;
    ReleaseSRWLockExclusive(&relic_lock);
}

void survivors_relics_hud(MkwVkSurvivors *f, int64_t now) {
    AcquireSRWLockShared(&relic_lock);
    for (int i = 0; i < 2; i++) {
        if (!rings[i].at) continue;
        const float t = (float)((now - rings[i].at) * 1e-9 / RING_SHOW);
        float pts[MKWVK_SURV_RING][2];
        if (t >= 1 || 1 - t <= f->spin_alpha || !survivors_ring_points(rings[i].r * (0.6f + 0.4f * t), pts)) continue;
        memcpy(f->spin_ring, pts, sizeof pts);
        f->spin_alpha = 1 - t;
    }
    f->relic_arrow_n = 0, f->relic_arrow_alpha = 0;
    if (shots.at && now - shots.at < (int64_t)(ARROW_SHOW * 1e9)) {
        for (int a = 0; a < shots.n && a < MKWVK_SURV_ARROWS; a++) {
            float *out = f->relic_arrow[f->relic_arrow_n];
            if (survivors_ndc(shots.from[a], 0.0, out) && survivors_ndc(shots.to[a], 0.0, out + 2)) f->relic_arrow_n++;
        }
        f->relic_arrow_alpha = 1 - (float)((now - shots.at) * 1e-9 / ARROW_SHOW);
    }
    f->relic_hook_n = 0, f->relic_hook_alpha = 0;
    if (hooks.at && now - hooks.at < (int64_t)(HOOK_SHOW * 1e9)) {
        const double t = (now - hooks.at) * 1e-9 / HOOK_SHOW, out = hooks.range * (t < 0.5 ? 2 * t : 2 * (1 - t));
        const float from[3] = {survivors_link_pos[0], survivors_link_pos[1] + 1.0f, survivors_link_pos[2]};
        for (int a = 0; a < hooks.n && a < MKWVK_SURV_ARROWS; a++) {
            const float tip[3] = {(float)(from[0] + out * hooks.dir[a][0]), from[1], (float)(from[2] + out * hooks.dir[a][1])};
            float *o = f->relic_hook[f->relic_hook_n];
            if (survivors_ndc(from, 0.0, o) && survivors_ndc(tip, 0.0, o + 2)) f->relic_hook_n++;
        }
        f->relic_hook_alpha = 1;
    }
    f->relic_bolt_n = 0;
    if (bolts.at && now - bolts.at < (int64_t)(BOLT_SHOW * 1e9)) {
        const float t = (float)((now - bolts.at) * 1e-9 / BOLT_SHOW), back = t > 0.35f ? t - 0.35f : 0;
        for (int a = 0; a < bolts.n && a < MKWVK_SURV_ARROWS; a++) {
            float tail[3], head[3];
            for (int k = 0; k < 3; k++)
                tail[k] = bolts.from[a][k] + (bolts.to[a][k] - bolts.from[a][k]) * back, head[k] = bolts.from[a][k] + (bolts.to[a][k] - bolts.from[a][k]) * t;
            float *o = f->relic_bolt[f->relic_bolt_n];
            if (survivors_ndc(tail, 0.0, o) && survivors_ndc(head, 0.0, o + 2)) f->relic_bolt_ice[f->relic_bolt_n++] = bolts.ice[a];
        }
    }
    f->relic_shield_alpha = 0;
    if (shield_left > 0 && shield_str > 0 && survivors_ring_points(SHIELD_RADIUS, f->relic_shield))
        f->relic_shield_alpha = (0.7f + 0.3f * (float)sin(now * 6e-9)) * (float)fmin(1.0, shield_left / SHIELD_FADE);
    ReleaseSRWLockShared(&relic_lock);
}
