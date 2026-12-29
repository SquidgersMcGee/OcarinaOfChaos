#include "survivors.h"

/* ((Survivors) The swing's hits. Every actor's damage update (f_804bd8c0, x0 its damage component D: [[actor+0x270]+0x2b8],
   D+0x18 the actor) runs on that actor's own thread each frame (nx2/oot_patches.py STRAFE_HOOKS: hos_oot_damage_entry at
   its head). While a swing of the host's own is in its slash (survivors_swing_phase 0.2 to 0.67), an Enemy_ actor within
   swing_range of Link's feet and swing_arc / 2 of the swing's way, not hit by this swing yet, is hit there, on its own
   thread: damage_mode 0 queues a hit record as the game's contacts do (f_804a58d0(D+0x1338 the hit receiver, D+0x1ca0 the
   frame's context, record): damage at +0, kind 9 a weapon's at +0x14, element mask 0x2 at +0x20, which needs no contact
   data), and the update that follows takes the life off and kills at 0; damage_mode 1 is D's life request (+0x2c 1, +0x30
   -damage, +0x3c bit 0), no reaction. notes/ghidra/enemy-damage-actors.md (Ghidra, read; not run before this). The first
   hits are logged with the life before, and that enemy's life at its next updates (a hit taken twice would show) */
#define SV_HITS 128
static struct {
    int64_t swing;   /* (survivors_swing_at the list is for) */
    uint64_t actor[SV_HITS];
    int n;
} sv_hit;
static SRWLOCK sv_hit_lock = SRWLOCK_INIT;
int survivors_swing_landed(void) {
    const int64_t swing = survivors_swing_id();
    AcquireSRWLockShared(&sv_hit_lock);
    const int n = sv_hit.swing == swing ? sv_hit.n : 0;
    ReleaseSRWLockShared(&sv_hit_lock);
    return n > 0;
}
volatile uint64_t survivors_link_d;
static volatile uint64_t sv_watch_d;   /* (the last hit's D: its life logged at its next updates) */
static volatile int sv_watch_left;
#define SV_NEAR 48
static struct {
    uint64_t actor;
    int64_t swing;
    int hit, in_time;
    double dist, dy, off, facing;
    const char *why;
    char name[48];
} sv_near[SV_NEAR];
static SRWLOCK sv_near_lock = SRWLOCK_INIT;
static volatile long sv_near_n;
static volatile int64_t sv_near_swing;
static void sv_near_note(Ctx *c, uint64_t actor, double dist, double dy, double off, int in_time, const char *why) {
    const int64_t swing = survivors_swing_id();
    const uint64_t link = topdown_actor;
    const double pi = 3.14159265358979;
    double facing = 1e9;
    if (link && sv_plausible(link + 0x328 + 32, 4))
        facing = remainder(atan2(oot_load_float(c, link + 0x328 + 8), oot_load_float(c, link + 0x328 + 32)) - survivors_swing_yaw, 2 * pi) * 180 / pi;
    int slashed = 0;
    AcquireSRWLockShared(&sv_hit_lock);
    for (int i = 0; sv_hit.swing == swing && i < sv_hit.n && !slashed; i++) slashed = sv_hit.actor[i] == actor;
    ReleaseSRWLockShared(&sv_hit_lock);
    if (slashed) return;
    AcquireSRWLockExclusive(&sv_near_lock);
    int at = -1, free_at = -1;
    for (int i = 0; i < SV_NEAR && at < 0; i++) {
        if (sv_near[i].actor == actor && sv_near[i].swing == swing) at = i;
        else if (!sv_near[i].actor && free_at < 0) free_at = i;
    }
    if (at < 0 && free_at >= 0) {
        char name[48];
        if (sv_actor_name(c, actor, name) && !strncmp(name, "Enemy_", 6)) {
            at = free_at;
            memset(&sv_near[at], 0, sizeof sv_near[at]);
            sv_near[at].actor = actor, sv_near[at].swing = swing, sv_near[at].dist = 1e9;
            memcpy(sv_near[at].name, name, sizeof name);
            sv_near_n++, sv_near_swing = swing;
        }
    }
    if (at >= 0 && (in_time > sv_near[at].in_time || (in_time == sv_near[at].in_time && dist < sv_near[at].dist))) {
        sv_near[at].in_time = in_time, sv_near[at].dist = dist, sv_near[at].dy = dy;
        sv_near[at].off = off * 180 / pi, sv_near[at].facing = facing, sv_near[at].why = why;
    }
    ReleaseSRWLockExclusive(&sv_near_lock);
}
static void sv_near_hit(uint64_t actor) {
    if (!sv_near_n) return;
    const int64_t swing = survivors_swing_id();
    AcquireSRWLockExclusive(&sv_near_lock);
    for (int i = 0; i < SV_NEAR; i++)
        if (sv_near[i].actor == actor && sv_near[i].swing == swing) sv_near[i].hit = 1;
    ReleaseSRWLockExclusive(&sv_near_lock);
}
static void sv_near_flush(void) {
    if (!sv_near_n) return;
    if (sv_near_swing == survivors_swing_id() && survivors_swing_phase() >= 0) return;
    static volatile long told;
    const int64_t swing = survivors_swing_id();
    const int live = survivors_swing_phase() >= 0;
    AcquireSRWLockExclusive(&sv_near_lock);
    for (int i = 0; i < SV_NEAR; i++) {
        if (!sv_near[i].actor || (live && sv_near[i].swing == swing)) continue;
        if (!sv_near[i].hit && __atomic_fetch_add(&told, 1, __ATOMIC_RELAXED) < 400)
            hos_log("survivors: miss: %s not hit by the slash: %s; nearest %.2f m, %.1f m up, %.0f deg from the swing's way, Link faced %.0f deg from it",
                    sv_near[i].name, sv_near[i].why, sv_near[i].dist, sv_near[i].dy, sv_near[i].off, sv_near[i].facing);
        sv_near[i].actor = 0, sv_near_n--;
    }
    ReleaseSRWLockExclusive(&sv_near_lock);
}
#define SV_BLADE 32
static struct {
    uint64_t actor;
    int64_t swing;
    int drop, life, max, cancelled;
    double dist;
    const char *why;
    char name[48];
} sv_blade[SV_BLADE];
static SRWLOCK sv_blade_lock = SRWLOCK_INIT;
static volatile long sv_blade_n;
static int sv_blade_note(uint64_t actor, const char *name, int drop, int life, int max) {
    const int64_t swing = survivors_swing_id();
    int slashed = 0;
    AcquireSRWLockExclusive(&sv_hit_lock);
    if (sv_hit.swing != swing) sv_hit.swing = swing, sv_hit.n = 0;
    for (int i = 0; i < sv_hit.n && !slashed; i++) slashed = sv_hit.actor[i] == actor;
    if (!slashed && sv_hit.n < SV_HITS) sv_hit.actor[sv_hit.n++] = actor;
    ReleaseSRWLockExclusive(&sv_hit_lock);
    if (slashed) return 0;
    sv_near_hit(actor);
    AcquireSRWLockExclusive(&sv_blade_lock);
    for (int i = 0; i < SV_BLADE; i++)
        if (!sv_blade[i].actor) {
            sv_blade[i].actor = actor, sv_blade[i].swing = survivors_swing_id();
            sv_blade[i].drop = drop, sv_blade[i].life = life, sv_blade[i].max = max, sv_blade[i].cancelled = 0;
            sv_blade[i].dist = -1, sv_blade[i].why = "its damage update did not run in the swing";
            snprintf(sv_blade[i].name, sizeof sv_blade[i].name, "%s", name);
            sv_blade_n++;
            break;
        }
    ReleaseSRWLockExclusive(&sv_blade_lock);
    return 1;
}
static void sv_blade_why(uint64_t actor, const char *why, double dist) {
    if (!sv_blade_n) return;
    AcquireSRWLockExclusive(&sv_blade_lock);
    for (int i = 0; i < SV_BLADE; i++)
        if (sv_blade[i].actor == actor) {
            if (why) sv_blade[i].why = why, sv_blade[i].dist = dist;
            else sv_blade[i].actor = 0, sv_blade_n--;
        }
    ReleaseSRWLockExclusive(&sv_blade_lock);
}
static void sv_blade_flush(void) {
    if (!sv_blade_n) return;
    const int64_t swing = survivors_swing_id();
    const int over = survivors_swing_phase() < 0, cancelled = survivors_swing_cancelled();
    AcquireSRWLockExclusive(&sv_blade_lock);
    for (int i = 0; i < SV_BLADE; i++) {
        if (!sv_blade[i].actor) continue;
        if (sv_blade[i].swing == swing && !over) {
            sv_blade[i].cancelled |= cancelled;
            continue;
        }
        hos_log("survivors: hit: %s took the game's sword hit, %d off (life %d of %d), and the slash damage from it: the slash check missed it: %s at %.1f m%s",
                sv_blade[i].name, sv_blade[i].drop, sv_blade[i].life, sv_blade[i].max, sv_blade[i].why, sv_blade[i].dist,
                sv_blade[i].cancelled ? ", swing cancelled" : "");
        sv_blade[i].actor = 0, sv_blade_n--;
    }
    ReleaseSRWLockExclusive(&sv_blade_lock);
}
int sv_actor_name(Ctx *c, uint64_t actor, char out[48]) {
    out[0] = 0;
    const uint64_t p = sv_plausible(actor + 0x20, 8) ? recomp_load64(c, actor + 0x20) : 0;
    if (!sv_plausible(p, 48)) return 0;
    int n = 0;
    for (; n < 47; n++) {
        const char ch = (char)recomp_load8(c, p + n);
        if (!ch) break;
        if (ch < 32 || ch > 126) return out[0] = 0, 0;
        out[n] = ch;
    }
    out[n] = 0;
    return n >= 3;
}
static int sv_life(Ctx *c, uint64_t d) {
    const uint64_t l = sv_plausible(d + 0x1c10, 8) ? recomp_load64(c, d + 0x1c10) : 0;
    return sv_plausible(l + 8, 4) ? (int)recomp_load32(c, l + 8) : -9999;
}
static void sv_hit_note(Ctx *c, uint64_t actor, const char *why, double dist, double dy) {
    static SRWLOCK lock = SRWLOCK_INIT;
    static char said[96][72];
    static int n;
    char name[48], key[72];
    if (!sv_actor_name(c, actor, name)) snprintf(name, sizeof name, "%#llx", (unsigned long long)actor);
    snprintf(key, sizeof key, "%s|%s", name, why);
    int seen = 0;
    AcquireSRWLockExclusive(&lock);
    for (int i = 0; i < n && !seen; i++) seen = !strcmp(said[i], key);
    if (!seen && n < 96) memcpy(said[n++], key, sizeof key);
    else seen = 1;
    ReleaseSRWLockExclusive(&lock);
    if (!seen) hos_log("survivors: hit check: %s: %s (%.1f m away, %.1f m up)", name, why, dist, dy);
}
SvFoe sv_foes[SV_FOES];
SvPop sv_pops[SV_POPS];
static int sv_pop_next;
SRWLOCK sv_foe_lock = SRWLOCK_INIT;
static SvFoe *sv_foe_slot(uint64_t d, int64_t now) {
    const unsigned start = (unsigned)((d >> 4) * 0x9E3779B1u) % SV_FOES;
    SvFoe *free_slot = NULL;
    for (unsigned i = 0; i < SV_FOES; i++) {
        SvFoe *f = &sv_foes[(start + i) % SV_FOES];
        const int stale = !f->d || now - f->seen > (f->dead ? 1000000000LL : 30000000000LL);
        if (f->d == d && !stale) return f;
        if (stale && !free_slot) free_slot = f;
        if (!f->d) break;
    }
    if (free_slot) memset(free_slot, 0, sizeof *free_slot);
    return free_slot;
}
static double sv_perk_mult(const SvFoe *f) {
    double m = 1;
    if (f && f->max_life > 0 && f->life > 0 && f->life < 0.3 * f->max_life) m *= 1 + survivors_perk(PERK_EXECUTE);
    if ((f && f->chest) || survivors_boss_room()) m *= 1 + survivors_perk(PERK_BOSS_DAMAGE);
    const double crit = survivors_perk(PERK_CRIT_CHANCE);
    if (crit > 0) {
        static uint32_t s = 0x6d2b79f5u;
        s ^= s << 13, s ^= s >> 17, s ^= s << 5;
        if ((s & 0xffffff) / (double)0x1000000 < crit) m *= 2;
    }
    return m;
}
static int sv_perk_damage(uint64_t d, int dmg) {
    const unsigned start = (unsigned)((d >> 4) * 0x9E3779B1u) % SV_FOES;
    AcquireSRWLockShared(&sv_foe_lock);
    const SvFoe *found = NULL;
    for (unsigned i = 0; i < SV_FOES && !found; i++) {
        const SvFoe *f = &sv_foes[(start + i) % SV_FOES];
        if (f->d == d) found = f;
        else if (!f->d) break;
    }
    const double m = sv_perk_mult(found);
    ReleaseSRWLockShared(&sv_foe_lock);
    survivors_perks_hit(d);
    return m == 1 ? dmg : (int)(dmg * m + 0.5);
}
static int sv_foe_update(Ctx *c, uint64_t d, uint64_t actor, int64_t now, int *slash_now) {
    if (!sv_plausible(d + 0x1d20, 8)) return 0;
    const uint64_t lp = recomp_load64(c, d + 0x1c10);
    if (!sv_plausible(lp + 8, 4)) return 0;
    int extra = 0;
    int life = (int)recomp_load32(c, lp + 8);
    AcquireSRWLockExclusive(&sv_foe_lock);
    SvFoe *f = sv_foe_slot(d, now);
    if (f && (!f->d || f->actor != actor || (f->dead && life > 0))) {
        memset(f, 0, sizeof *f);
        f->d = d, f->actor = actor;
        f->enemy = sv_actor_name(c, actor, f->name) && !strncmp(f->name, "Enemy_", 6);
        if (!strncmp(f->name, "Item_Bomb", 9)) hos_log("survivors: bomb: %s has a damage update, life %d", f->name, life);
        f->max_life = life;
    }
    if (f && f->enemy) {
        if (!f->scaled && life > 0) {
            f->scaled = 1;
            f->base_life = life;
            const int want = survivors_tutorial_on() ? survivors_tutorial_life() : survivors_wave_life(f->name, life, &f->chest);
            const uint64_t mp = recomp_load64(c, d + 0x1c18);   // the most life: the game keeps life within it
            if ((want > 0 || scfg.life_scale > 1) && sv_plausible(mp + 8, 4)) {
                const int was = life, was_most = (int)recomp_load32(c, mp + 8);
                life = want > 0 ? want : (int)(life * scfg.life_scale + 0.5);
                f->scale = (double)life / was;
                if (was_most < life) recomp_store32(c, mp + 8, (uint32_t)life);
                recomp_store32(c, lp + 8, (uint32_t)life);
                static int told;
                if (told < 20) told++, f->watch = 3, hos_log("survivors: life: %s %d -> %d (most life was %d)", f->name, was, life, was_most);
            }
            f->max_life = life;
        } else if (f->watch > 0) {
            f->watch--;
            const uint64_t mp = recomp_load64(c, d + 0x1c18);
            hos_log("survivors: life: %s now %d of %d (most life %d)", f->name, life, f->max_life,
                    sv_plausible(mp + 8, 4) ? (int)recomp_load32(c, mp + 8) : -1);
        }
        if (now - f->hit_at > 1000000000LL) {
            static volatile long told;
            if (f->expect > 0 && __atomic_fetch_add(&told, 1, __ATOMIC_RELAXED) < 300)
                hos_log("survivors: hit: %s did not take %d of our damage in 1 s (life %d of %d)", f->name, f->expect, life, f->max_life);
            f->expect = 0;
        }
        if (f->life > 0 && life < f->life) {   /* (the game's own damage, a bomb's: scaled as the enemy's life was) */
            int drop = f->life - life;
            const int ours = drop < f->expect ? drop : f->expect;
            f->expect -= ours, drop -= ours;
            const double scale = f->scale > 0 ? f->scale : scfg.life_scale;
            const double from_link = hypot(f->pos[0] - survivors_link_pos[0], f->pos[2] - survivors_link_pos[2]);
            const int blade = drop > 0 && !scfg.attack_style && survivors_swing_phase() >= 0 && f->slash != survivors_swing_id() && from_link < 3;
            if (blade) f->slash = survivors_swing_id(), *slash_now = life > 0 && sv_blade_note(actor, f->name, drop, life, f->max_life);   // the real blade's own hit: our slash hit is the scaled one
            if (drop > 0 && life > 0 && scale > 1 && !blade) {
                extra = (int)(drop * (scale * survivors_item_power() * (1 + survivors_perk(PERK_BLAST_DAMAGE)) * survivors_blast_cards() * sv_perk_mult(f) - 1) + 0.5);
                if (extra > life) extra = life;
                static int told;
                if (told < 20) told++, hos_log("survivors: game damage: %s lost %d, %d more for the scale", f->name, drop, extra);
            }
        }
        if (life > f->max_life) f->max_life = life;
        if (life <= 0 && !f->dead && f->chest) f->chest = 0, f->boss_died = 1, survivors_chest_drop(f->pos);   /* (its place before this frame's read) */
        f->life = life, f->dead = life <= 0;
        for (int i = 0; i < 3; i++) f->pos[i] = oot_load_float(c, actor + 0x31c + 4 * (uint64_t)i);
    }
    if (f) f->seen = now;
    ReleaseSRWLockExclusive(&sv_foe_lock);
    return extra;
}
static void sv_foe_hit(uint64_t d, int amount, int64_t now) {
    AcquireSRWLockExclusive(&sv_foe_lock);
    SvFoe *f = sv_foe_slot(d, now);
    if (f && f->d == d) {
        f->hit_at = now, f->expect += amount;
        memcpy(sv_pops[sv_pop_next].pos, f->pos, sizeof f->pos);
        sv_pops[sv_pop_next].amount = amount, sv_pops[sv_pop_next].at = now;
        sv_pop_next = (sv_pop_next + 1) % SV_POPS;
    }
    ReleaseSRWLockExclusive(&sv_foe_lock);
}
static int sv_damage_roll(int life) {
    static uint32_t s = 0x9e3779b9u;
    s ^= s << 13, s ^= s >> 17, s ^= s << 5;
    const double r = (s & 0xffffff) / (double)0x1000000;
    int dmg = (int)(scfg.swing_damage * (1 + scfg.damage_spread * (2 * r - 1)) + 0.5);
    dmg = dmg < 1 ? 1 : dmg;
    return dmg > life ? life : dmg;
}
static void sv_queue_hit(Ctx *c, uint64_t d, int dmg);
void survivors_deal(Ctx *c, uint64_t d, int dmg) {
    sv_foe_hit(d, dmg, hos_now_ns());
    sv_queue_hit(c, d, dmg);
}
#define SV_LATER 64
static struct { uint64_t d; int dmg; int64_t at; } sv_later[SV_LATER];
static SRWLOCK sv_later_lock = SRWLOCK_INIT;
void survivors_deal_later(uint64_t d, int dmg) {
    dmg = sv_perk_damage(d, dmg);
    const int64_t now = hos_now_ns();
    sv_foe_hit(d, dmg, now);
    AcquireSRWLockExclusive(&sv_later_lock);
    int slot = -1;
    for (int i = 0; i < SV_LATER && slot < 0; i++)
        if (sv_later[i].d == d) slot = i;
    for (int i = 0; i < SV_LATER && slot < 0; i++)
        if (!sv_later[i].d || now - sv_later[i].at > 1000000000LL) slot = i, sv_later[i].dmg = 0;
    if (slot >= 0) sv_later[slot].d = d, sv_later[slot].dmg += dmg, sv_later[slot].at = now;
    ReleaseSRWLockExclusive(&sv_later_lock);
}
static int sv_later_take(uint64_t d) {
    int dmg = 0;
    AcquireSRWLockExclusive(&sv_later_lock);
    for (int i = 0; i < SV_LATER; i++)
        if (sv_later[i].d == d) dmg += sv_later[i].dmg, sv_later[i].d = 0, sv_later[i].dmg = 0;
    ReleaseSRWLockExclusive(&sv_later_lock);
    return dmg;
}
static void sv_queue_hit(Ctx *c, uint64_t d, int dmg) {
    if (scfg.damage_mode) {
        recomp_store32(c, d + 0x30, (uint32_t)-dmg);
        recomp_store32(c, d + 0x3c, recomp_load32(c, d + 0x3c) | 1);
        recomp_store8(c, d + 0x2c, 1);
        return;
    }
    const A64Fn queue = a64_lookup(0x804a58d0ULL);
    if (!queue) return;
    const Ctx saved = *c;
    const uint64_t rec = (c->x[31] - 0x80) & ~15ULL;
    for (int i = 0; i < 0x28; i += 4) recomp_store32_sp(c, rec + i, 0);
    recomp_store32_sp(c, rec + 0x00, (uint32_t)dmg);
    recomp_store32_sp(c, rec + 0x14, 9);
    recomp_store32_sp(c, rec + 0x20, 0x2);
    c->x[31] = rec - 0x40;
    c->x[0] = d + 0x1338, c->x[1] = d + 0x1ca0, c->x[2] = rec;
    queue(c);
    *c = saved;
}
int hos_oot_damage_entry(Ctx *c) {
#if defined(_WIN32) || defined(__linux__)
    const uint64_t d = c->x[0];
    if (hos_survivors_arena() && sv_plausible(d + 0x18, 8)) {
        const uint64_t who = recomp_load64(c, d + 0x18);
        if (who && who == topdown_actor) survivors_link_d = d, survivors_perks_link_damage(c, d);
        if (who && who != topdown_actor && sv_plausible(who + 0x328, 8)) {
            int slash_now = 0;
            const int extra = sv_foe_update(c, d, who, hos_now_ns(), &slash_now);
            if (extra > 0) survivors_deal(c, d, extra);
            const int left = slash_now ? sv_life(c, d) : 0;
            if (left > 0) {
                int dmg = sv_perk_damage(d, sv_damage_roll(left));
                if (dmg > left) dmg = left;
                survivors_deal(c, d, dmg);
            }
            const int later = sv_later_take(d);
            if (later > 0) {
                const int life = sv_life(c, d);
                if (life > 0) sv_queue_hit(c, d, later > life ? life : later);
                static int told;
                if (told < 12) told++, hos_log("survivors: shot damage: %d queued in the enemy's own update, life %d", later, life);
            }
        }
        if (survivors_bombs_live && who && survivors_bomb_fuse_done(who)) {   /* (any bomb, survivors_actors.c) */
            const int life = sv_life(c, d);
            sv_queue_hit(c, d, life > 1 ? life : 1);
            static int told;
            if (told < 40) told++, hos_log("survivors: bomb: %#llx hit at its fuse time (life %d)", (unsigned long long)who, life);
        }
    }
    if (sv_watch_left > 0 && d == sv_watch_d) {
        sv_watch_left--;
        hos_log("survivors: hit: after, life %d, receiver damage %d, state %u", sv_life(c, d), (int)recomp_load32(c, d + 0x1338 + 0x18),
                recomp_load32(c, d + 0x1338 + 0x34));
    }
    sv_blade_flush();
    sv_near_flush();
    const double phase = survivors_swing_phase();
    double hit_w, hit_sweep;
    if (phase < 0 || !hos_survivors_arena() || !sv_plausible(d + 0x18, 8)) return 0;
    const uint64_t actor = recomp_load64(c, d + 0x18);
    if (!actor || actor == topdown_actor || !sv_plausible(actor + 0x328, 8)) return 0;
    const double dx = oot_load_float(c, actor + 0x31c) - survivors_link_pos[0], dy = oot_load_float(c, actor + 0x320) - survivors_link_pos[1];
    const double dz = oot_load_float(c, actor + 0x324) - survivors_link_pos[2], dist = hypot(dx, dz);
    const double reach = survivors_reach > 0.3f ? survivors_reach : scfg.swing_range;   /* (the blade's, once measured) */
    const double off = remainder(atan2(dx, dz) - survivors_swing_yaw, 2 * 3.14159265358979);
    const int close = dist <= reach + 1;
    if (!survivors_swing_curve(phase, &hit_w, &hit_sweep)) return close ? sv_near_note(c, actor, dist, dy, off, 0, "outside the slash's hit time") : (void)0, 0;
    if (survivors_swing_cancelled()) return close ? sv_near_note(c, actor, dist, dy, off, 1, "swing cancelled") : (void)0, 0;
    if (dist < reach + 3) sv_hit_note(c, actor, "its damage update runs near Link", dist, dy);
    if (!sv_plausible(d + 0x1d20, 8)) return sv_hit_note(c, actor, "missed: damage component not readable", dist, dy), 0;
    if (dist > reach) return close ? sv_near_note(c, actor, dist, dy, off, 1, "farther than the slash's reach") : (void)0, sv_blade_why(actor, "farther than the slash's reach", dist), 0;
    if (fabs(dy) > 2.5) return sv_near_note(c, actor, dist, dy, off, 1, "more than 2.5 m up or down"), sv_blade_why(actor, "more than 2.5 m up or down", dist), sv_hit_note(c, actor, "missed: more than 2.5 m above or below Link", dist, dy), 0;
    if (dist > 0.3) {   /* (within the arc, and the blade past its way: nearer than 30 cm is a hit whatever its way) */
        const double half = scfg.swing_arc * 0.5 * 3.14159265358979 / 180;
        if (fabs(off) > half) return sv_near_note(c, actor, dist, dy, off, 1, "outside the slash's arc"), sv_blade_why(actor, "outside the slash's arc", dist), 0;
        const double side = scfg.swing_hand ? -1 : 1;   /* (as survivors_swing_pose sweeps) */
        if (survivors_blade_angle(hit_sweep) > side * off) return sv_near_note(c, actor, dist, dy, off, 1, "the slash's sweep had not reached it"), sv_blade_why(actor, "the slash's sweep had not reached it", dist), 0;   /* (the blade, from the wind-up across, not there yet) */
    }
    char name[48];
    if (!sv_actor_name(c, actor, name) || strncmp(name, "Enemy_", 6)) return sv_hit_note(c, actor, "missed: name is not Enemy_", dist, dy), 0;
    const int life = sv_life(c, d);
    if (life < 1) return sv_blade_why(actor, "life 0", dist), sv_hit_note(c, actor, life == -9999 ? "missed: life not readable" : "missed: life 0", dist, dy), 0;
    sv_hit_note(c, actor, "in the blade's path, hit", dist, dy);
    {   /* (once a swing) */
        const int64_t swing = survivors_swing_id();
        AcquireSRWLockExclusive(&sv_hit_lock);
        if (sv_hit.swing != swing) sv_hit.swing = swing, sv_hit.n = 0;
        int seen = 0;
        for (int i = 0; i < sv_hit.n && !seen; i++) seen = sv_hit.actor[i] == actor;
        if (!seen && sv_hit.n < SV_HITS) sv_hit.actor[sv_hit.n++] = actor;
        ReleaseSRWLockExclusive(&sv_hit_lock);
        if (seen) return 0;
    }
    sv_blade_why(actor, NULL, dist);
    sv_near_hit(actor);
    const int asked = sv_damage_roll(life);
    int dmg = sv_perk_damage(d, asked);
    if (dmg > life) dmg = life;
    survivors_deal(c, d, dmg);
    static volatile long told;
    const long nth = __atomic_fetch_add(&told, 1, __ATOMIC_RELAXED);
    if (nth >= 40 && nth < 400) hos_log("survivors: hit %s at %.1f m: life %d, %d asked, %d off", name, dist, life, asked, dmg);
    if (nth < 40) {
        hos_log("survivors: hit %s at %.1f m (mode %d): life %d, %d off; receiver damage %d, state %u", name, dist, scfg.damage_mode,
                life, dmg, (int)recomp_load32(c, d + 0x1338 + 0x18), recomp_load32(c, d + 0x1338 + 0x34));
        sv_watch_d = d, sv_watch_left = 6;
    }
#else
    (void)c;
#endif
    return 0;
}

/* ((Survivors) research: nx2/oot_patches.py SV_TRACE, at the head of each listed game function: while Link is in a game
   slash (survivors_attacking) in the arena, each call is logged once per caller and argument pattern, at most 400 lines:
   the function, its caller (x30), x0..x3, and for each argument that points at text (a char*, or a sead string: a vtable
   then a char* at +8) the text. For finding the call that starts the sword trail, to make it from the host's swing */
static void sv_text(Ctx *c, uint64_t a, char out[40]) {
    out[0] = 0;
    for (int tries = 0; tries < 2 && !out[0]; tries++) {
        const uint64_t p = tries ? (sv_plausible(a + 8, 8) ? recomp_load64(c, a + 8) : 0) : a;
        if (!sv_plausible(p, 40)) continue;
        int n = 0;
        for (; n < 39; n++) {
            const char ch = (char)recomp_load8(c, p + n);
            if (!ch) break;
            if (ch < 32 || ch > 126) { n = -1; break; }
            out[n] = ch;
        }
        if (n >= 4) out[n] = 0;
        else out[0] = 0;
    }
}
int survivors_sound_classes_wanted(void) { return scfg.mute_classes != 0; }
int survivors_sound_muted(int cls) {
    return cls > 0 && cls < 32 && (scfg.mute_classes >> cls & 1) && !survivors_third_person && hos_survivors_arena();
}
static int sv_muted(const char *key) {
    const char *list = scfg.mute_sounds;
    const size_t n = strlen(key);
    for (const char *p = list; *p;) {
        while (*p == ',' || *p == ' ') p++;
        const char *end = p;
        while (*end && *end != ',') end++;
        const char *last = end;
        while (last > p && last[-1] == ' ') last--;
        if ((size_t)(last - p) == n && n && !memcmp(p, key, n)) return 1;
        p = end;
    }
    return 0;
}
static int sv_sound(Ctx *c) {
    static int64_t zl_at;
    static int zl_was;
    const int64_t now = hos_now_ns();
    if (survivors_blocking && !zl_was) zl_at = now;
    zl_was = survivors_blocking;
    char key[40];
    sv_text(c, c->x[1], key);
    if (!key[0]) return 0;
    if (sv_muted(key)) {
        if (c->x[2]) {   // the "no handle" value the game's own emit sets before the call (main+0x43fbd0)
            recomp_store8(c, c->x[2], 0xff);
            recomp_store16(c, c->x[2] + 2, 0xffff);
            recomp_store32(c, c->x[2] + 4, 0);
        }
        c->x[0] = 0;
        return 1;
    }
    if (!zl_at || now - zl_at > 2000000000LL) return 0;
    static SRWLOCK lk = SRWLOCK_INIT;
    static struct { char key[40]; uint64_t caller; } seen[128];
    static int n_seen;
    AcquireSRWLockExclusive(&lk);
    int known = 0;
    for (int i = 0; i < n_seen && !known; i++) known = seen[i].caller == c->x[30] && !strcmp(seen[i].key, key);
    const int say = !known && n_seen < 128;
    if (say) memcpy(seen[n_seen].key, key, sizeof key), seen[n_seen].caller = c->x[30], n_seen++;
    ReleaseSRWLockExclusive(&lk);
    if (say)
        hos_log("survivors: sound %s from %#llx, %.2f s after ZL down (instance %#llx)", key, (unsigned long long)c->x[30],
                (now - zl_at) / 1e9, (unsigned long long)c->x[0]);
    return 0;
}
int hos_sv_trace(Ctx *c, uint64_t at) {
#if defined(_WIN32) || defined(__linux__)
    if (at == 0x80460170ULL && hos_survivors_arena() && !survivors_third_person && sv_sound(c)) return 1;
    if (!survivors_attacking || !hos_survivors_arena()) return 0;
    static SRWLOCK lk = SRWLOCK_INIT;
    static struct { uint64_t at, caller; } seen[256];
    static int n_seen, lines;
    AcquireSRWLockExclusive(&lk);
    int known = 0;
    for (int i = 0; i < n_seen && !known; i++) known = seen[i].at == at && seen[i].caller == c->x[30];
    if (!known && n_seen < 256) seen[n_seen].at = at, seen[n_seen].caller = c->x[30], n_seen++;
    const int say = !known && lines < 400;
    if (say) lines++;
    ReleaseSRWLockExclusive(&lk);
    if (!say) return 0;
    char t[4][40];
    for (int i = 0; i < 4; i++) sv_text(c, c->x[i], t[i]);
    hos_log("survivors: trace f_%llx from %#llx: x0 %#llx x1 %#llx x2 %#llx x3 %#llx [%s|%s|%s|%s]", (unsigned long long)at,
            (unsigned long long)c->x[30], (unsigned long long)c->x[0], (unsigned long long)c->x[1], (unsigned long long)c->x[2],
            (unsigned long long)c->x[3], t[0], t[1], t[2], t[3]);
#else
    (void)c, (void)at;
#endif
    return 0;
}


/* ((Survivors) the auto-attack swings only when a live enemy is within the blade's reach (the hits' own: survivors_reach,
   else swing_range) plus ATTACK_MARGIN (he and it move during the wind-up), and within 2.5 m up or down as the hits
   ask. From survivors_camera.c's auto-attack, Link's update */
int survivors_foe_in_reach(int64_t now) {
    const double ATTACK_MARGIN = 0.75;
    const double reach = (survivors_reach > 0.3f ? survivors_reach : scfg.swing_range) + ATTACK_MARGIN;
    int found = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES && !found; i++) {
        const SvFoe *e = &sv_foes[i];
        if (!e->d || !e->enemy || e->dead || now - e->seen > 300000000LL) continue;
        const double dx = e->pos[0] - survivors_link_pos[0], dz = e->pos[2] - survivors_link_pos[2];
        found = dx * dx + dz * dz <= reach * reach && fabs(e->pos[1] - survivors_link_pos[1]) <= 2.5;
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    return found;
}
