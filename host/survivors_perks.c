#include "survivors.h"
#include "survivors_progress.h"

#define LIFE_HASH 0x31ab5580u
#define MAX_LIFE_HASH 0xfbe01da1u
#define RUN_START_LIFE 20   // quarter hearts
#define SPIN_EVERY 6.0   // seconds between spins at no Spin Cooldown rank
#define SPIN_SHOW 0.45   // seconds the ring shows
#define SPIN_FX_LIFE 1.0   // seconds before the game's spin effect is told to fade
#define FREEZE_EVERY 60.0
#define FOE_TOKEN_CHANCE 0.004
#define ROLL_HIT_RANGE 1.8

int survivors_pouch_count(Ctx *c, const char *name);

static int run_on, life_was, healed, escaped, revived, max_done, token_seen = -1;
static volatile int life_more, revive_at;
static int life_watch;

void survivors_perks_add_life(int quarters) { __atomic_add_fetch(&life_more, quarters, __ATOMIC_ACQ_REL); }
static int64_t protect_until, spin_next, spin_at, freeze_next;
static float spin_r;
static uint32_t rng = 0x9e3779b9u;

static double rand01(void) {
    rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
    return (rng & 0xffffff) / (double)0x1000000;
}

static int run_live(void) { return topdown_field && hos_survivors_arena() && (!survivors_hub_live || survivors_tutorial_on()) && survivors_level_live(); }

int survivors_speed_percent(int percent) {
    if (!hos_survivors_arena()) return percent;
    double p = percent * (1 + survivors_perk(PERK_MOVE_SPEED));
    if (survivors_roll_window(hos_now_ns())) p *= 1 + survivors_perk(PERK_ROLL_SPEED);
    return p > 400 ? 400 : (int)(p + 0.5);
}

void survivors_stun(uint64_t d, double seconds) {
    const int64_t until = hos_now_ns() + (int64_t)(seconds * 1e9);
    AcquireSRWLockExclusive(&sv_foe_lock);
    for (int i = 0; i < SV_FOES; i++)
        if (sv_foes[i].d == d && sv_foes[i].stopped_until < until) sv_foes[i].stopped_until = until;
    ReleaseSRWLockExclusive(&sv_foe_lock);
}

void survivors_perks_hit(uint64_t d) {
    const double stun = survivors_perk(PERK_STUN);
    if (stun <= 0 || rand01() >= stun) return;
    survivors_stun(d, 1.0);
}

int survivors_token_found(void) {
    const SurvivorsProgress *p = survivors_progress();
    return scfg.unlock_all || (p->feats & SURVIVORS_FEAT_TOKEN) || survivors_purse_held(SURVIVORS_MEDALLIONS) > 0;
}

static void tokens_add(int n, const char *why) {
    if (n <= 0) return;
    survivors_progress()->feats |= SURVIVORS_FEAT_TOKEN;
    survivors_progress()->tokens += n;
    survivors_progress_changed();
    hos_log("survivors: tokens: +%d (%s), %d held now (t %.2f s)", n, why, survivors_purse_held(SURVIVORS_MEDALLIONS), hos_now_ns() * 1e-9);
}

// removes the picked-up token actors still standing: the nearest ones to Link within 8 m
static void tokens_clear(Ctx *c, int count) {
    uint64_t got[8];
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    const int n = survivors_actors_named(c, "Item_Token_Gold", link, 8.0f, got, 8);   // (our Obj_Token_Gold create is listed under this name)
    if (!n) {
        uint64_t all[32];
        const int m = survivors_actors_named(c, "Item_Token", NULL, 0, all, 32);
        double closest = 1e9;
        for (int i = 0; i < m; i++)
            closest = fmin(closest, hypot(oot_load_float(c, all[i] + 0x31c) - link[0], oot_load_float(c, all[i] + 0x324) - link[2]));
        hos_log("survivors: tokens: no token actor within 8 m of Link to remove; %d Item_Token* actors in the list, nearest %.1f m (t %.2f s)", m,
                m ? closest : -1.0, hos_now_ns() * 1e-9);
    }
    double d[8];
    for (int i = 0; i < n; i++)
        d[i] = hypot(oot_load_float(c, got[i] + 0x31c) - link[0], oot_load_float(c, got[i] + 0x324) - link[2]);
    for (int k = 0; k < count; k++) {
        int best = -1;
        for (int i = 0; i < n; i++)
            if (got[i] && (best < 0 || d[i] < d[best])) best = i;
        if (best < 0) break;
        hos_log("survivors: tokens: removed the picked-up token %.1f m from Link", d[best]);
        survivors_actor_remove(c, got[best], "token");
        got[best] = 0;
    }
}

static void tokens_tick(Ctx *c, int64_t now) {
    static int64_t next, next_count;
    static int seen_obj = -1, seen_item = -1;
    if (now >= next_count) {
        next_count = now + 100000000LL;
        uint64_t got[32];
        const int obj = survivors_actors_named(c, "Obj_Token", NULL, 0, got, 32), item = survivors_actors_named(c, "Item_Token", NULL, 0, got, 32);
        if (obj != seen_obj || item != seen_item)
            hos_log("survivors: tokens: %d Obj_Token* and %d Item_Token* actors in the list (t %.2f s)", obj, item, now * 1e-9);
        seen_obj = obj, seen_item = item;
    }
    if (now < next) return;
    next = now + 500000000LL;
    const int n = survivors_pouch_count(c, "Item_Token_Gold");
    if (n < 0) return;
    if (token_seen >= 0 && n > token_seen) {
        tokens_add(n - token_seen, "picked up");
        tokens_clear(c, n - token_seen);
    }
    token_seen = n;
}

static void foe_tokens(Ctx *c) {
    float at[8][3];
    int n = 0, boss[8];
    const double chance = FOE_TOKEN_CHANCE * (1 + survivors_perk(PERK_TOKEN_DROPS));
    AcquireSRWLockExclusive(&sv_foe_lock);
    for (int i = 0; i < SV_FOES && n < 8; i++) {
        SvFoe *f = &sv_foes[i];
        if (!f->d || !f->enemy || !f->dead || f->tokened) continue;
        f->tokened = 1;
        if (!f->boss_died && rand01() >= chance) continue;
        memcpy(at[n], f->pos, sizeof at[n]), boss[n] = f->boss_died, n++;
    }
    ReleaseSRWLockExclusive(&sv_foe_lock);
    for (int k = 0; k < n; k++) {
        const float p[3] = {at[k][0] + 0.8f, at[k][1] + 0.5f, at[k][2]};
        survivors_loot_ours("Obj_Token_Gold", p);
        const int made = survivors_create(c, "Obj_Token_Gold", p, 1.0f);
        hos_log("survivors: tokens: a %s dropped a token at %.1f %.1f %.1f: %s", boss[k] ? "boss" : "foe", p[0], p[1], p[2],
                made ? "made" : "NOT made, given");
        if (!made) tokens_add(1, "drop not made");
    }
}

// Link's life and most-life objects in his damage component: the life the game plays by (enemy-damage-actors.md)
static int link_life_objects(Ctx *c, uint64_t *lp, uint64_t *mp) {
    const uint64_t d = survivors_link_d;
    if (!d || !sv_plausible(d + 0x1c10, 16)) return 0;
    const uint64_t l = recomp_load64(c, d + 0x1c10), m = recomp_load64(c, d + 0x1c18);
    if (!sv_plausible(l + 8, 4) || !sv_plausible(m + 8, 4) || recomp_load64(c, d + 0x18) != topdown_actor) return 0;
    if (lp) *lp = l, *mp = m;
    return 1;
}

// Writes Link's life (and most life when most >= 0) to his damage component and the game data copy
static int link_life_set(Ctx *c, int life, int most) {
    uint64_t lp, mp;
    if (!link_life_objects(c, &lp, &mp)) return 0;
    if (most >= 0) recomp_store32(c, mp + 8, (uint32_t)most);
    recomp_store32(c, lp + 8, (uint32_t)life);
    const int ok = (most < 0 || oot_gamedata_set_int(c, MAX_LIFE_HASH, most)) && oot_gamedata_set_int(c, LIFE_HASH, life);
    if (!ok) hos_log("survivors: perks: life %d most %d: Link's own set, game data NOT set", life, most);
    return 1;
}

// Link's damage update, at its head: a hit that would take his life to 0 leaves the Revive perk's life
void survivors_perks_link_damage(Ctx *c, uint64_t d) {
    if (!run_on || d != survivors_link_d) return;
    const int god = survivors_god || survivors_tutorial_on();
    if (!god && (revived || survivors_perk(PERK_REVIVE) <= 0)) return;
    uint64_t lp, mp;
    if (!link_life_objects(c, &lp, &mp)) return;
    const int life = (int)recomp_load32(c, lp + 8), most = (int)recomp_load32(c, mp + 8);
    const int hit = (int)recomp_load32(c, d + 0x1338 + 0x18) + (int)recomp_load32(c, d + 0x228);
    const int asked = recomp_load8(c, d + 0x2c) && (recomp_load16(c, d + 0x3c) & 1) ? (int)recomp_load32(c, d + 0x30) : 0;
    const int kill = asked < 0 ? -asked : 0;
    if (god) {
        if (life > 0 && most > 0 && (hit + kill > 0 || life < most)) {
            recomp_store32(c, lp + 8, (uint32_t)(most + hit + kill));
            oot_gamedata_set_int(c, LIFE_HASH, most);
        }
        return;
    }
    if (life <= 0 || hit + kill < life) return;
    revived = 1;
    const int back = most > 8 ? most / 2 : most;
    recomp_store32(c, lp + 8, (uint32_t)(back + hit + kill));
    oot_gamedata_set_int(c, LIFE_HASH, back);
    revive_at = 1;
    hos_log("survivors: perks: revive: a hit of %d (life request %d) on life %d: life set to %d, %d after the hit", hit, kill, life,
            back + hit + kill, back);
}

static void life_tick(Ctx *c, uint64_t components, int64_t now) {
    int life = 0, most = 0;
    if (!oot_gamedata_int(c, LIFE_HASH, &life) || !oot_gamedata_int(c, MAX_LIFE_HASH, &most)) return;
    if (!max_done && life > 0) {
        const int boss_hearts = __builtin_popcount(survivors_progress()->boss_hearts);
        const int to = RUN_START_LIFE + (int)survivors_perk(PERK_MAX_LIFE) + 4 * boss_hearts;
        if (!link_life_objects(c, NULL, NULL)) return;
        const int set = link_life_set(c, to, to);
        hos_log("survivors: perks: run start: life %d of %d from the save -> %d of %d quarters (%d boss hearts), filled %s", life, most, to, to,
                boss_hearts, set ? "set" : "NOT set");
        if (set) survivors_ui_hearts_max(c, most, to, to), most = to, life = to, life_watch = 20;
        max_done = 1;
        life_was = life;
        return;
    }
    const int more = life > 0 && link_life_objects(c, NULL, NULL) ? __atomic_exchange_n(&life_more, 0, __ATOMIC_ACQ_REL) : 0;
    if (more != 0) {
        uint64_t lp, mp;
        link_life_objects(c, &lp, &mp);
        const int to = most + more > 4 ? most + more : 4, fill = more > 0 || life > to ? to : life;
        const int d_life = (int)recomp_load32(c, lp + 8), d_most = (int)recomp_load32(c, mp + 8);
        recomp_store32(c, mp + 8, (uint32_t)to);
        recomp_store32(c, lp + 8, (uint32_t)fill);
        const int set = oot_gamedata_set_int(c, MAX_LIFE_HASH, to) && oot_gamedata_set_int(c, LIFE_HASH, fill);
        hos_log("survivors: perks: heart container: max life %d -> %d quarters; Link's own life %d of %d -> %d of %d; game data %s",
                most, to, d_life, d_most, fill, to, set ? "set" : "NOT set");
        survivors_ui_hearts_max(c, most, fill, to);
        most = to, life = fill, life_was = life, life_watch = 20;
    }
    if (life_watch > 0) {
        uint64_t lp, mp;
        static int seen_life = -1, seen_most = -1, seen_dl = -1, seen_dm = -1;
        const int dl = link_life_objects(c, &lp, &mp) ? (int)recomp_load32(c, lp + 8) : -1, dm = dl >= 0 ? (int)recomp_load32(c, mp + 8) : -1;
        if (life != seen_life || most != seen_most || dl != seen_dl || dm != seen_dm) {
            seen_life = life, seen_most = most, seen_dl = dl, seen_dm = dm, life_watch--;
            hos_log("survivors: perks: life after a perk: game data %d of %d, Link's own %d of %d", life, most, dl, dm);
        }
    }
    if ((survivors_god || survivors_tutorial_on()) && life > 0 && life < most && link_life_set(c, most, -1)) life = most, life_was = most;
    if (__atomic_exchange_n(&revive_at, 0, __ATOMIC_ACQ_REL)) protect_until = now + 2000000000LL, life_watch = 20;
    if (life < life_was && life > 0 && survivors_held && oot_gamedata_set_int(c, LIFE_HASH, life_was)) {
        static int told;
        if (told < 20) told++, hos_log("survivors: perks: paused: life %d put back to %d", life, life_was);
        life = life_was;
    }
    if (life < life_was && life > 0) {
        const int shield = survivors_shield_back(life_was - life);
        if (shield > 0 && oot_gamedata_set_int(c, LIFE_HASH, life + shield)) life += shield, survivors_shield_spent(shield);
    }
    if (life < life_was && life > 0) {
        if (now < protect_until) {
            if (oot_gamedata_set_int(c, LIFE_HASH, life_was)) {
                static int told;
                if (told < 20) told++, hos_log("survivors: perks: hit protection: life %d put back to %d", life, life_was);
                life = life_was;
            }
        } else {
            const double hold = survivors_perk(PERK_HIT_PROTECT);
            if (hold > 0) protect_until = now + (int64_t)(hold * 1e9);
        }
    }
    if (life > 0 && most > 0 && life <= most / 4) {
        const int heal = (int)survivors_perk(PERK_HEAL);
        if (heal > 0 && !healed) {
            healed = 1;
            const int to = life + heal > most ? most : life + heal;
            const int set = link_life_set(c, to, -1);
            hos_log("survivors: perks: emergency heal: life %d -> %d %s", life, to, set ? "set" : "NOT set");
            if (set) life = to, life_watch = 20;
        }
        if (survivors_perk(PERK_ESCAPE) > 0 && !escaped) {
            escaped = 1;
            double cx = 0, cz = 0;
            int n = 0;
            AcquireSRWLockShared(&sv_foe_lock);
            for (int i = 0; i < SV_FOES; i++) {
                const SvFoe *f = &sv_foes[i];
                if (!f->d || !f->enemy || f->dead || now - f->seen > 500000000LL) continue;
                if (hypot(f->pos[0] - survivors_link_pos[0], f->pos[2] - survivors_link_pos[2]) > 15) continue;
                cx += f->pos[0], cz += f->pos[2], n++;
            }
            ReleaseSRWLockShared(&sv_foe_lock);
            const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
            double dx = n ? link[0] - cx / n : 1, dz = n ? link[2] - cz / n : 0;
            const double len = hypot(dx, dz);
            if (len < 0.01) dx = 1, dz = 0;
            else dx /= len, dz /= len;
            const float to[3] = {(float)(link[0] + 12 * dx), link[1] + 0.5f, (float)(link[2] + 12 * dz)};
            const int ok = oot_put_link_turned(c, components, to, NAN);
            hos_log("survivors: perks: escape: %d enemies near, Link put 12 m away at %.1f %.1f %.1f %s", n, to[0], to[1], to[2],
                    ok ? "done" : "FAILED");
            if (ok) protect_until = now + 1500000000LL;
        }
    }
    if (life < life_was) survivors_end_hurt(life_was - life);
    life_was = life;
}

static void hold_tick(Ctx *c, int64_t now) {
    uint64_t held[64];
    int n = 0;
    const double freeze = survivors_perk(PERK_FREEZE);
    const int freezing = freeze > 0 && now >= freeze_next && !survivors_held;
    if (freezing) freeze_next = now + (int64_t)(FREEZE_EVERY * 1e9);
    AcquireSRWLockExclusive(&sv_foe_lock);
    for (int i = 0; i < SV_FOES; i++) {
        SvFoe *f = &sv_foes[i];
        if (!f->d || !f->enemy || f->dead || now - f->seen > 500000000LL) continue;
        if (freezing && f->stopped_until < now + (int64_t)(freeze * 1e9)) f->stopped_until = now + (int64_t)(freeze * 1e9);
        if ((survivors_held || f->stopped_until > now) && n < 64) held[n++] = f->actor;
    }
    ReleaseSRWLockExclusive(&sv_foe_lock);
    if (freezing) hos_log("survivors: perks: freeze: every enemy stops for %.0f s", freeze);
    static const float still[3] = {0, 0, 0};
    for (int k = 0; k < n; k++) survivors_body_velocity(c, held[k], still);
}

static void pause_drift(int64_t now) {
    static uint64_t actor[SV_FOES];
    static float at[SV_FOES][3];
    static int was;
    static int64_t since;
    if (survivors_held == was) return;
    was = survivors_held;
    double most = 0;
    int n = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES; i++) {
        const SvFoe *f = &sv_foes[i];
        const int live = f->d && f->enemy && !f->dead;
        if (was) {
            actor[i] = live ? f->actor : 0;
            memcpy(at[i], f->pos, sizeof at[i]);
        } else if (live && actor[i] == f->actor) {
            const double d = sqrt(pow(f->pos[0] - at[i][0], 2) + pow(f->pos[1] - at[i][1], 2) + pow(f->pos[2] - at[i][2], 2));
            if (d > most) most = d;
            n++;
        }
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    if (was) since = now, hos_log("survivors: pause: start, enemy places kept");
    else hos_log("survivors: pause: end after %.1f s: %d enemies, the most one moved is %.3f m", (now - since) / 1e9, n, most);
}

int survivors_foes_near(const float at[3], double r, int64_t now, uint64_t d[], uint64_t actor[], float pos[][3], int life[], int max) {
    int n = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES && n < max; i++) {
        const SvFoe *f = &sv_foes[i];
        if (!f->d || !f->enemy || f->dead || f->life <= 0 || now - f->seen > 300000000LL) continue;
        if (hypot(f->pos[0] - at[0], f->pos[2] - at[2]) > r) continue;
        d[n] = f->d, actor[n] = f->actor, life[n] = f->life, memcpy(pos[n], f->pos, sizeof pos[n]), n++;
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    return n;
}

// notes/ghidra/elink-effects.md "Spin attack": the Player key that plays Ply_Attack_Rotation_00
static uint8_t spin_fx[8] = {0xff};
static int64_t spin_fx_at;

static void spin_fx_stop(Ctx *c) {
    if (spin_fx[0] == 0xff) return;
    const uint64_t sp = (c->x[31] - 0x100) & ~15ULL;
    for (int i = 0; i < 8; i++) recomp_store8_sp(c, sp + i, spin_fx[i]);
    Ctx call = *c;
    call.x[31] = sp - 0x40;
    sv_guest_call(&call, 0x807ec120ULL, sp, 0, 0, 0);
    spin_fx[0] = 0xff;
}

static int spin_fx_play(Ctx *c, uint64_t components) {
    static const char key[] = "RotationCut_Charge";
    static int told;
    spin_fx_stop(c);
    const uint64_t elink = recomp_load64(c, components + 0x68);
    if (!sv_plausible(elink, 8)) {
        if (told < 12) told++, hos_log("survivors: perks: spin effect: no ELink component (%#llx)", (unsigned long long)elink);
        return 0;
    }
    const uint64_t sp = (c->x[31] - 0x100) & ~15ULL;
    for (size_t i = 0; i < sizeof key; i++) recomp_store8_sp(c, sp + 0x20 + i, (uint8_t)key[i]);
    recomp_store64_sp(c, sp, sp + 0x20);
    for (int i = 0; i < 8; i++) recomp_store8_sp(c, sp + 16 + i, 0xff);
    Ctx call = *c;
    call.x[31] = sp - 0x40;
    sv_guest_call(&call, 0x8045fd50ULL, elink, sp, sp + 16, 0);
    for (int i = 0; i < 8; i++) spin_fx[i] = recomp_load8(c, sp + 16 + i);
    int16_t index;
    uint32_t serial;
    memcpy(&index, spin_fx + 2, 2), memcpy(&serial, spin_fx + 4, 4);
    if (told < 12) told++, hos_log("survivors: perks: spin effect: key \"%s\" on ELink %#llx: handle pool %u index %d serial %#x (%s)", key,
                                   (unsigned long long)elink, spin_fx[0], index, serial, spin_fx[0] != 0xff ? "played" : "NO handle, ring drawn");
    return spin_fx[0] != 0xff;
}

double survivors_spin_every(void) { return SPIN_EVERY * (1 - fmin(0.6, survivors_perk(PERK_SPIN_COOLDOWN))); }

double survivors_spin_wait(int64_t now) {
    const int64_t next = spin_next;
    if (!run_on || !next) return 0;
    return fmax(0, fmin(1, (next - now) * 1e-9 / survivors_spin_every()));
}

static void spin_tick(Ctx *c, uint64_t components, int64_t now) {
    if (spin_fx_at && now - spin_fx_at > (int64_t)(SPIN_FX_LIFE * 1e9)) spin_fx_stop(c), spin_fx_at = 0;
    if (survivors_perk(PERK_SPIN) <= 0 || survivors_held) return;
    const double every = survivors_spin_every();
    if (!spin_next) spin_next = now + (int64_t)(every * 1e9);
    if (now < spin_next) return;
    spin_next = now + (int64_t)(every * 1e9);
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    spin_r = (float)(scfg.swing_range * 1.3);
    spin_at = now;
    spin_fx_at = spin_fx_play(c, components) ? now : 0;
    uint64_t d[48], actor[48];
    float pos[48][3];
    int life[48];
    const int n = survivors_foes_near(link, spin_r, now, d, actor, pos, life, 48);
    const int dmg = (int)(scfg.swing_damage * (1 + survivors_perk(PERK_SPIN_DAMAGE)) + 0.5);
    for (int k = 0; k < n; k++) survivors_deal(c, d[k], dmg > life[k] ? life[k] : dmg);
    static int told;
    if (told < 20) told++, hos_log("survivors: perks: spin attack: %d enemies within %.1f m, %d damage each", n, spin_r, dmg);
}

static void roll_attack_tick(Ctx *c, int64_t now) {
    static int64_t roll_done;
    if (survivors_perk(PERK_ROLL_ATTACK) <= 0 || !survivors_roll_window(now)) return;
    const int64_t at = __atomic_load_n(&survivors_roll_at, __ATOMIC_ACQUIRE);
    static uint64_t hit[32];
    static int hit_n;
    if (at != roll_done) roll_done = at, hit_n = 0;
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    uint64_t d[32], actor[32];
    float pos[32][3];
    int life[32];
    const int n = survivors_foes_near(link, ROLL_HIT_RANGE, now, d, actor, pos, life, 32);
    const int dmg = (int)(scfg.swing_damage * 0.5 * (1 + survivors_perk(PERK_ROLL_DAMAGE)) + 0.5);
    const double push = 4.0 * survivors_perk(PERK_ROLL_KNOCKBACK);   // m/s
    for (int k = 0; k < n; k++) {
        int done = 0;
        for (int i = 0; i < hit_n && !done; i++) done = hit[i] == d[k];
        if (done || hit_n >= 32) continue;
        hit[hit_n++] = d[k];
        survivors_deal(c, d[k], dmg > life[k] ? life[k] : dmg);
        if (push > 0) {
            double dx = pos[k][0] - link[0], dz = pos[k][2] - link[2];
            const double len = hypot(dx, dz);
            if (len > 0.01) dx /= len, dz /= len;
            const float v[3] = {(float)(push * dx), 1.5f, (float)(push * dz)};
            survivors_body_velocity(c, actor[k], v);
        }
        static int told;
        if (told < 20) told++, hos_log("survivors: perks: roll attack: hit for %d, pushed at %.1f m/s", dmg, push);
    }
}

void survivors_perks_tick(Ctx *c, uint64_t actor, uint64_t components, int64_t now) {
    (void)actor;
    const int live = run_live();
    if (live != run_on) {
        run_on = live;
        life_was = life_watch = 0, healed = escaped = revived = max_done = 0, protect_until = 0, spin_next = 0, spin_at = 0, spin_fx_at = 0, token_seen = -1;
        spin_fx[0] = 0xff;
        freeze_next = now + (int64_t)(FREEZE_EVERY * 1e9);
        rng ^= (uint32_t)now;
        if (live) hos_log("survivors: perks: run start: spin %d, roll attack %d, revive %d, escape %d, freeze %.0f s, stun %.2f",
                          (int)survivors_perk(PERK_SPIN), (int)survivors_perk(PERK_ROLL_ATTACK), (int)survivors_perk(PERK_REVIVE),
                          (int)survivors_perk(PERK_ESCAPE), survivors_perk(PERK_FREEZE), survivors_perk(PERK_STUN));
    }
    if (!live) return;
    tokens_tick(c, now);
    life_tick(c, components, now);
    pause_drift(now);
    if (survivors_held) {
        hold_tick(c, now);
        return;
    }
    foe_tokens(c);
    hold_tick(c, now);
    if (survivors_editor_editing()) spin_fx_stop(c), spin_fx_at = spin_next = spin_at = 0;
    else spin_tick(c, components, now), roll_attack_tick(c, now);
    survivors_levelup_reflect(c, actor);
}

int survivors_ring_points(float r, float out[MKWVK_SURV_RING][2]) {
    for (int k = 0; k < MKWVK_SURV_RING; k++) {
        const double a = k * 6.283185307 / MKWVK_SURV_RING;
        const float p[3] = {(float)(survivors_link_pos[0] + r * sin(a)), survivors_link_pos[1] + 0.5f, (float)(survivors_link_pos[2] + r * cos(a))};
        if (!survivors_ndc(p, 0.0, out[k])) return 0;
    }
    return 1;
}

void survivors_perks_hud(MkwVkSurvivors *f, int64_t now) {
    f->spin_alpha = 0;
    if (run_on && spin_at && !spin_fx_at && now - spin_at < (int64_t)(SPIN_SHOW * 1e9)) {
        const float t = (float)((now - spin_at) * 1e-9 / SPIN_SHOW);
        if (survivors_ring_points(spin_r * (0.6f + 0.4f * t), f->spin_ring)) f->spin_alpha = 1 - t;
    }
    f->roll_n = f->roll_max = 0, f->roll_fill = 0;
    if (run_on) survivors_roll_state(&f->roll_n, &f->roll_max, &f->roll_fill);
}
