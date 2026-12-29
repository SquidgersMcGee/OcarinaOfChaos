#include "survivors.h"
#include "../gpu/vk/survivors_select.h"

int survivors_level_start(const char *base, int choice);   // survivors_levels.c
void survivors_hub_load(void);   // survivors_hub.c

enum { T_OFF, T_WELCOME, T_AUTO, T_MOVE, T_AIM, T_VIEW, T_VIEW_KEEP, T_ENEMY, T_ATTACK, T_HIT, T_BLOCK, T_BLOCKING, T_KILL, T_RUPEE, T_PICKUP, T_CARDS,
       T_CHESTS, T_CHEST_OPEN, T_WAVE, T_PORTAL, T_GONE };
enum { PAD_A = 0, PAD_B = 1, PAD_Y = 3, PAD_ZL = 8, PAD_ZR = 9, PAD_LEFT = 12, PAD_UP = 13, PAD_RIGHT = 14, PAD_DOWN = 15 };   // Matches nn_hid.c's B_
enum { ROW_ATTACK, ROW_AIM, ROW_GO, ROWS };
#define TUT_FOE "Enemy_Stalchild"
#define TUT_TICK_NS 1200000000LL
#define TUT_MOVE_M 6.0
#define TUT_AIM_RAD 3.14159265
#define TUT_BLOCK_S 3.0
#define TUT_NEAR_M 4.0
#define TUT_FOE_M 9.0
#define TUT_WAVE_FROM 570.0   // seconds on the run's clock: 9:30
#define TUT_WAVE_TO 600.0
#define TUT_PORTAL_REACH 1.8
static const float tut_portal_at[3] = {0.0f, 99.962f, -6.0f};   // Matches hub_portal_at in survivors_hub.c
static const char *const tut_wave_kinds[] = {"Enemy_Stalchild", "Enemy_Keese", "Enemy_Stalchild", "Enemy_Gohma_Larva"};

static volatile int step = T_OFF, next_step = -1, sel, pad_confirm, zl_held, replay_asked, skip_asked, near_portal;
static volatile int64_t tick_at, guard_at, guard_fail_at;
static int done_read, done, replay_pending;
static int64_t step_at, last_ns, foe_at, rupee_wait, wave_next;
static double moved, aimed, blocked, wave_clock;
static float last_pos[3], foe_spawn[3], foe_last[3];
static double last_aim = NAN;
static uint64_t foe;
static int view_from;
static int foe_dead, wave_made, level_from, menu_seen, chests_made;

static int path(char *out, size_t cap) { return survivors_home(out, cap, "survivors_tutorial.ini"); }

static void done_load(void) {
    char p[MAX_PATH + 64], line[64];
    done_read = 1;
    if (!path(p, sizeof p)) return;
    FILE *f = fopen(p, "rb");
    if (!f) return;
    while (fgets(line, sizeof line, f))
        if (!strncmp(line, "done=", 5)) done = atoi(line + 5) != 0;
    fclose(f);
}

static void done_save(void) {
    char p[MAX_PATH + 64];
    done = 1;
    if (!path(p, sizeof p)) return;
    FILE *f = fopen(p, "wb");
    if (!f) return;
    fprintf(f, "done=1\n");
    const int ok = !fclose(f);
    hos_log("survivors: tutorial: %s written: %s", p, ok ? "done" : "FAILED");
}

static int played_before(void) {
    const SurvivorsProgress *p = survivors_progress();
    for (int l = 0; l < SURVIVORS_PROGRESS_LEVELS; l++) {
        if (p->beaten[l]) return 1;
        for (int d = 0; d < SURVIVORS_PROGRESS_DIFFICULTIES; d++)
            if (p->stats[l][d].runs > 0) return 1;
    }
    return 0;
}

static int blocking(void) { return survivors_blocking || (survivors_third_person && __atomic_load_n(&zl_held, __ATOMIC_ACQUIRE)); }

static int holds(int s) { return s == T_WELCOME || (s == T_ATTACK && !survivors_auto_attack) || s == T_BLOCK || s == T_AUTO || s == T_RUPEE; }

int survivors_tutorial_on(void) {
    const int s = __atomic_load_n(&step, __ATOMIC_ACQUIRE);
    return s >= T_WELCOME && s <= T_PORTAL;
}

int survivors_tutorial_lets(unsigned what) {
    const int s = __atomic_load_n(&step, __ATOMIC_ACQUIRE);
    if (s < T_WELCOME || s > T_PORTAL) return 0;
    if (what == SV_TUT_AUTO) return s == T_HIT || s >= T_KILL;
    if (what == SV_TUT_XP) return s >= T_RUPEE;
    return 1;
}

int survivors_tutorial_holds(void) {
    const int s = __atomic_load_n(&step, __ATOMIC_ACQUIRE);
    return holds(s) && __atomic_load_n(&next_step, __ATOMIC_ACQUIRE) < 0;
}

int survivors_tutorial_life(void) { return scfg.swing_damage * (__atomic_load_n(&step, __ATOMIC_ACQUIRE) < T_KILL ? 6 : 2); }

void survivors_tutorial_link_state(const char *st) {
    static char was[24];
    if (!survivors_tutorial_on() || !st || !strncmp(st, was, sizeof was - 1)) return;
    snprintf(was, sizeof was, "%s", st);
    if (strncmp(st, "Guard", 5)) return;
    __atomic_store_n(strcmp(st, "GuardFailHit") ? &guard_at : &guard_fail_at, hos_now_ns(), __ATOMIC_RELEASE);
    hos_log("survivors: tutorial: Link's state %s (ZL %s)", st, blocking() ? "held" : "not held");
}

void survivors_tutorial_menu(void) {
    if (survivors_tutorial_on()) __atomic_store_n(&skip_asked, 1, __ATOMIC_RELEASE), hos_log("survivors: tutorial: Skip Tutorial at the stone");
    else __atomic_store_n(&replay_asked, 1, __ATOMIC_RELEASE), hos_log("survivors: tutorial: asked again at the stone");
}

static void go(int s, int64_t now) {
    hos_log("survivors: tutorial: step %d -> %d", step, s);
    __atomic_store_n(&step, s, __ATOMIC_RELEASE);
    __atomic_store_n(&next_step, -1, __ATOMIC_RELEASE);
    __atomic_store_n(&sel, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&pad_confirm, 0, __ATOMIC_RELEASE);
    step_at = now, moved = aimed = blocked = 0, last_aim = NAN, view_from = survivors_view_gen;
}

static void passed(int s, int64_t now) {
    if (__atomic_load_n(&next_step, __ATOMIC_ACQUIRE) >= 0) return;
    __atomic_store_n(&tick_at, now, __ATOMIC_RELEASE);
    __atomic_store_n(&next_step, s, __ATOMIC_RELEASE);
}

static void link_at(float at[3]) {
    for (int k = 0; k < 3; k++) at[k] = survivors_link_pos[k];
}

static void ahead(const float link[3], double metres, double turn, float out[3]) {
    double fx = topdown_face[0], fz = topdown_face[1];
    const double n = hypot(fx, fz);
    if (n < 1e-3) fx = 0, fz = 1;
    else fx /= n, fz /= n;
    const double c = cos(turn), s = sin(turn), x = fx * c - fz * s, z = fx * s + fz * c;
    out[0] = (float)(link[0] + x * metres), out[1] = link[1], out[2] = (float)(link[2] + z * metres);
    if (hypot(out[0], out[2]) > 17.0) {
        const double r = hypot(link[0], link[2]);
        const double bx = r > 0.5 ? -link[0] / r : -x, bz = r > 0.5 ? -link[2] / r : -z;
        out[0] = (float)(link[0] + bx * metres), out[2] = (float)(link[2] + bz * metres);
    }
}

static int foe_state(Ctx *c, float pos[3], int *hit_since) {
    if (!foe) {
        uint64_t found[1];
        if (survivors_actors_new(TUT_FOE, foe_spawn, 4.0f, foe_at, found, 1) == 1) foe = found[0], hos_log("survivors: tutorial: the enemy is %#llx", (unsigned long long)foe);
        if (!foe) return 0;
    }
    int live = 0, hit = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES; i++) {
        const SvFoe *f = &sv_foes[i];
        if (f->actor != foe || !f->d) continue;
        if (f->dead) foe_dead = 1;
        live = !f->dead;
        hit = f->hit_at >= step_at;
        memcpy(pos, f->pos, sizeof f->pos);
        break;
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    (void)c;
    if (live) memcpy(foe_last, pos, sizeof foe_last);
    if (hit_since) *hit_since = hit;
    return live;
}

static void foe_make(Ctx *c, int64_t now) {
    float link[3];
    link_at(link);
    ahead(link, TUT_FOE_M, 0, foe_spawn);
    foe = 0, foe_dead = 0, foe_at = now;
    const int made = survivors_create(c, TUT_FOE, foe_spawn, 1.0f);
    hos_log("survivors: tutorial: %s at %.1f %.1f %.1f: %s", TUT_FOE, foe_spawn[0], foe_spawn[1], foe_spawn[2], made ? "made" : "NOT made");
}

static void wave_make(Ctx *c, int n) {
    float link[3];
    link_at(link);
    for (int i = 0; i < n; i++) {
        float at[3];
        ahead(link, 8.0 + (i % 3), 6.283185 * (wave_made + i) / 8.0, at);
        const char *kind = tut_wave_kinds[(wave_made + i) % (int)(sizeof tut_wave_kinds / sizeof *tut_wave_kinds)];
        const int made = survivors_create(c, kind, at, 1.0f);
        hos_log("survivors: tutorial: wave %s at %.1f %.1f: %s", kind, at[0], at[2], made ? "made" : "NOT made");
    }
    wave_made += n;
}

static int rupees_near(Ctx *c, const float at[3]) {
    uint64_t found[8];
    return survivors_actors_named(c, "Obj_Rupee", at, 25.0f, found, 8);
}

static void leave_to_level(int64_t now) {
    done_save();
    go(T_GONE, now);
    const int choice = survivors_character() * SURVIVORS_ASK_STRIDE;   // difficulty 0, level 0: the Lost Woods on the easiest
    const int plays = survivors_level_start(NULL, choice);
    hos_log("survivors: tutorial: the portal: %s %s", survivors_levels[0].id, plays ? "starts" : "could NOT start");
    if (plays) survivors_hub_load();
}

static void reload(uint64_t actor, int64_t now, const char *why) {
    go(T_GONE, now);
    hos_log("survivors: tutorial: the Chamber loads again (%s): %s", why, survivors_pedestal_reload(actor, now, why) ? "asked" : "NOT asked");
}

static void tick(Ctx *c, uint64_t actor, int64_t now) {
    const double dt = last_ns && now > last_ns ? fmin((now - last_ns) * 1e-9, 0.1) : 0;
    last_ns = now;
    const int s = __atomic_load_n(&step, __ATOMIC_ACQUIRE), ns = __atomic_load_n(&next_step, __ATOMIC_ACQUIRE);
    if (__atomic_exchange_n(&skip_asked, 0, __ATOMIC_ACQ_REL)) {
        done_save();
        reload(actor, now, "tutorial skipped");
        return;
    }
    if (ns >= 0) {
        if (now - __atomic_load_n(&tick_at, __ATOMIC_ACQUIRE) >= TUT_TICK_NS) go(ns, now);
        return;
    }
    float link[3], pos[3];
    link_at(link);
    if (s >= T_WELCOME && now - step_at < 10000000000LL && s <= T_MOVE) {
        static int64_t cleared;
        void survivors_hub_clear(Ctx *c);
        if (now - cleared > 1000000000LL) cleared = now, survivors_hub_clear(c);
    }
    const int confirm = __atomic_exchange_n(&pad_confirm, 0, __ATOMIC_ACQ_REL);
    const int held = survivors_held;
    switch (s) {
    case T_WELCOME:
        if (!confirm) break;
        if (__atomic_load_n(&sel, __ATOMIC_ACQUIRE) == 1) {
            hos_log("survivors: tutorial: Skip at the welcome");
            done_save();
            reload(actor, now, "tutorial skipped");
        } else go(T_AUTO, now);
        break;
    case T_MOVE:
        moved += hypot(link[0] - last_pos[0], link[2] - last_pos[2]) < 2.0 ? hypot(link[0] - last_pos[0], link[2] - last_pos[2]) : 0;
        memcpy(last_pos, link, sizeof last_pos);
        if (moved >= TUT_MOVE_M) passed(survivors_auto_aim ? T_VIEW : T_AIM, now);
        break;
    case T_AIM: {
        const double wx = link[0] - last_pos[0], wz = link[2] - last_pos[2], step_m = hypot(wx, wz);
        const int walked = survivors_third_person && step_m > 0.02 && step_m < 2.0;
        if (survivors_third_person && (step_m > 0.02 || step_m >= 2.0)) memcpy(last_pos, link, sizeof last_pos);
        const double ax = survivors_aim[0], ay = survivors_aim[1];
        if (walked || (!survivors_third_person && (ax != 0 || ay != 0))) {
            const double a = walked ? atan2(wx, wz) : atan2(ax, ay);
            if (isfinite(last_aim)) {
                double d = fabs(a - last_aim);
                if (d > 3.14159265) d = 6.2831853 - d;
                aimed += d;
            }
            last_aim = a;
        }
        if (aimed >= TUT_AIM_RAD) passed(T_VIEW, now);
        break;
    }
    case T_VIEW:
        if (survivors_view_gen != view_from) passed(T_VIEW_KEEP, now);
        break;
    case T_VIEW_KEEP:
        if (survivors_view_gen != view_from || confirm) {
            hos_log("survivors: tutorial: the %s view kept", survivors_third_person ? "Classic" : "Survivors");
            passed(T_ENEMY, now);
        }
        break;
    case T_ENEMY:
        if (now - step_at < 300000000LL) break;
        if (!foe_at || (!foe && now - foe_at > 5000000000LL)) foe_make(c, now);
        if (foe_state(c, pos, NULL) && hypot(pos[0] - link[0], pos[2] - link[2]) <= TUT_NEAR_M) go(T_ATTACK, now);
        break;
    case T_ATTACK:
        if (confirm || survivors_auto_attack) go(T_HIT, now);
        break;
    case T_HIT: {
        int hit = 0;
        const int live = foe_state(c, pos, &hit);
        if (hit || foe_dead) passed(live ? T_BLOCK : T_KILL, now);
        break;
    }
    case T_BLOCK:
        if (confirm) go(T_BLOCKING, now);
        break;
    case T_BLOCKING: {
        static int64_t fail_seen;
        const int live = foe_state(c, pos, NULL);
        const int64_t fail = __atomic_load_n(&guard_fail_at, __ATOMIC_ACQUIRE);
        if (fail >= step_at && fail != fail_seen) fail_seen = fail, blocked = 0, hos_log("survivors: tutorial: GuardFailHit: the 3 s count starts again");
        if (live && blocking() && hypot(pos[0] - link[0], pos[2] - link[2]) <= TUT_NEAR_M) blocked += held ? 0 : dt;
        const int guard = __atomic_load_n(&guard_at, __ATOMIC_ACQUIRE) >= step_at && blocking();
        if (guard || blocked >= TUT_BLOCK_S || !live) {
            hos_log("survivors: tutorial: block passed (%s)", guard ? "a Guard state" : !live ? "the enemy is gone" : "held near the enemy");
            passed(T_KILL, now);
        }
        break;
    }
    case T_AUTO:
        if (confirm) {
            void survivors_options_save(void);
            survivors_options_save();
            hos_log("survivors: tutorial: auto attack %s, auto aim %s: the steps follow it", survivors_auto_attack ? "on" : "off", survivors_auto_aim ? "on" : "off");
            go(T_MOVE, now);
            memcpy(last_pos, link, sizeof last_pos);
        }
        break;
    case T_KILL:
        if (!foe_state(c, pos, NULL) && (foe_dead || !foe)) rupee_wait = now, go(T_RUPEE, now), step_at = now;
        break;
    case T_RUPEE:
        if (now - rupee_wait > 2000000000LL && !rupees_near(c, link) && rupee_wait > 0) {
            const int made = survivors_create(c, "Obj_Rupee_Green", foe_last, 1.0f);
            hos_log("survivors: tutorial: no rupee dropped: one made at the enemy's place: %s", made ? "made" : "NOT made");
            rupee_wait = 0;
        }
        if (confirm) level_from = survivors_xp_level(), go(T_PICKUP, now);
        break;
    case T_PICKUP:
        if (now - step_at > 1000000000LL && (!rupees_near(c, link) || survivors_xp_level() > level_from || now - step_at > 15000000000LL)) {
            if (survivors_xp_level() <= level_from) survivors_xp_level_up(now);
            menu_seen = 0;
            go(T_CARDS, now);
        }
        break;
    case T_CARDS:
        if (survivors_levelup_menu()) menu_seen = 1;
        else if (menu_seen) passed(T_CHESTS, now);
        else if (now - step_at > 3000000000LL && survivors_level_ups <= 0) survivors_xp_level_up(now), step_at = now;
        break;
    case T_CHESTS:
        if (!chests_made) {
            for (int i = 0; i < 2; i++) {
                float at[3];
                ahead(link, 5.0, i ? 0.9 : -0.9, at);
                survivors_chest_spawn(at);
                hos_log("survivors: tutorial: chest at %.1f %.1f", at[0], at[2]);
            }
            chests_made = 1;
        }
        if (survivors_levelup_menu()) menu_seen = 1, go(T_CHEST_OPEN, now);
        break;
    case T_CHEST_OPEN:
        if (!survivors_levelup_menu()) wave_clock = TUT_WAVE_FROM, wave_made = 0, wave_next = 0, passed(T_WAVE, now);
        break;
    case T_WAVE:
        if (!held) wave_clock += dt;
        if (wave_made < 8 && wave_clock >= TUT_WAVE_FROM + wave_next) wave_make(c, 4), wave_next += 12;
        if (wave_clock >= TUT_WAVE_TO) {
            const int made = survivors_create(c, SV_PORTAL_ACTOR, tut_portal_at, 1.0f);
            hos_log("survivors: tutorial: boss portal %s: %s", SV_PORTAL_ACTOR, made ? "made" : "NOT made");
            go(T_PORTAL, now);
        }
        break;
    case T_PORTAL:
        __atomic_store_n(&near_portal, hypot(link[0] - tut_portal_at[0], link[2] - tut_portal_at[2]) <= TUT_PORTAL_REACH, __ATOMIC_RELEASE);
        if (confirm && near_portal) leave_to_level(now);
        break;
    }
}

int survivors_tutorial_room(Ctx *c, uint64_t actor, int64_t now, int arrived_now) {
    if (!done_read) done_load();
    if (arrived_now) {
        const int again = replay_pending;
        replay_pending = 0;
        if (again || (!done && !played_before())) {
            hos_log("survivors: tutorial: %s", again ? "asked again at the stone" : "the first visit: the welcome shows");
            foe = 0, foe_at = 0, foe_dead = 0, chests_made = 0, wave_made = 0, menu_seen = 0;
            go(T_WELCOME, now);
            return 1;
        }
        go(T_OFF, now);
        return 0;
    }
    const int s = __atomic_load_n(&step, __ATOMIC_ACQUIRE);
    if (s == T_OFF) {
        if (__atomic_exchange_n(&replay_asked, 0, __ATOMIC_ACQ_REL)) {
            replay_pending = 1;
            reload(actor, now, "tutorial");
            return 1;
        }
        return 0;
    }
    if (s == T_GONE) return 1;
    tick(c, actor, now);
    return 1;
}

void survivors_tutorial_pad(uint64_t *buttons, int32_t stick[4]) {
    static uint64_t was;
    static int ud_was, side_was;
    const uint64_t b = *buttons, fresh = b & ~was;
    was = b;
    __atomic_store_n(&zl_held, (int)(b >> PAD_ZL & 1), __ATOMIC_RELEASE);
    const int s = __atomic_load_n(&step, __ATOMIC_ACQUIRE);
    const int ud = stick[1] > 20000 ? -1 : stick[1] < -20000 ? 1 : 0, ud_fresh = ud != ud_was ? ud : 0;
    const int side = stick[0] > 20000 ? 1 : stick[0] < -20000 ? -1 : 0, side_fresh = side != side_was ? side : 0;
    ud_was = ud, side_was = side;
    if (s < T_WELCOME || s > T_PORTAL || __atomic_load_n(&next_step, __ATOMIC_ACQUIRE) >= 0) return;
    const int a = (int)(fresh >> PAD_A & 1);
    const int left = (fresh >> PAD_LEFT & 1) || side_fresh < 0, right = (fresh >> PAD_RIGHT & 1) || side_fresh > 0;
    const int up = (fresh >> PAD_UP & 1) || ud_fresh < 0, down = (fresh >> PAD_DOWN & 1) || ud_fresh > 0;
    switch (s) {
    case T_WELCOME:
        if (left || right) __atomic_store_n(&sel, !sel, __ATOMIC_RELEASE);
        if (a) __atomic_store_n(&pad_confirm, 1, __ATOMIC_RELEASE);
        break;
    case T_AUTO: {
        int r = __atomic_load_n(&sel, __ATOMIC_ACQUIRE);
        if (up) r = (r + ROWS - 1) % ROWS;
        if (down) r = (r + 1) % ROWS;
        __atomic_store_n(&sel, r, __ATOMIC_RELEASE);
        if ((a || left || right) && r == ROW_ATTACK) survivors_auto_attack = !survivors_auto_attack, hos_log("survivors: tutorial: auto attack %s", survivors_auto_attack ? "on" : "off");
        if ((a || left || right) && r == ROW_AIM) survivors_auto_aim = !survivors_auto_aim, hos_log("survivors: tutorial: auto aim %s", survivors_auto_aim ? "on" : "off");
        if (a && r == ROW_GO) __atomic_store_n(&pad_confirm, 1, __ATOMIC_RELEASE);
        break;
    }
    case T_RUPEE:
    case T_VIEW_KEEP:
        if (a) __atomic_store_n(&pad_confirm, 1, __ATOMIC_RELEASE);
        break;
    case T_ATTACK:
        if ((fresh >> PAD_ZR & 1) || (fresh >> PAD_Y & 1)) __atomic_store_n(&pad_confirm, 1, __ATOMIC_RELEASE);
        break;
    case T_BLOCK:
        if (fresh >> PAD_ZL & 1) __atomic_store_n(&pad_confirm, 1, __ATOMIC_RELEASE);
        break;
    case T_PORTAL:
        if (a && __atomic_load_n(&near_portal, __ATOMIC_ACQUIRE)) __atomic_store_n(&pad_confirm, 1, __ATOMIC_RELEASE), *buttons &= ~(1ULL << PAD_A);
        break;
    }
    if (!holds(s)) return;
    *buttons &= s == T_ATTACK ? 1ULL << PAD_ZR | 1ULL << PAD_Y : s == T_BLOCK ? 1ULL << PAD_ZL : 0;
    stick[0] = stick[1] = stick[2] = stick[3] = 0;
}

static void text(MkwVkSurvivors *f, const char *title, int control, const char *body) {
    snprintf(f->tut_title, sizeof f->tut_title, "%s", title);
    snprintf(f->tut_text, sizeof f->tut_text, "%s", body);
    f->tut_control = control;
}

int survivors_tutorial_portal_near(void) { return step == T_PORTAL && __atomic_load_n(&near_portal, __ATOMIC_ACQUIRE); }

void survivors_tutorial_hud(MkwVkSurvivors *f, int64_t now) {
    const int s = __atomic_load_n(&step, __ATOMIC_ACQUIRE), ns = __atomic_load_n(&next_step, __ATOMIC_ACQUIRE);
    f->tut_on = s >= T_WELCOME && s <= T_PORTAL;
    if (!f->tut_on) return;
    f->tut_open = 1, f->tut_kind = MKWVK_TUT_STEP, f->tut_sel = __atomic_load_n(&sel, __ATOMIC_ACQUIRE);
    f->tut_wait = holds(s) && ns < 0;
    int hos_input_last(void);
    f->tut_pad = hos_input_last() == 2;
    f->tut_auto_attack = survivors_auto_attack, f->tut_auto_aim = survivors_auto_aim;
    const double since = (now - __atomic_load_n(&tick_at, __ATOMIC_ACQUIRE)) * 1e-9;
    f->tut_tick = ns >= 0 ? (float)fmax(0.0, 1.0 - since / (TUT_TICK_NS * 1e-9)) : 0.0f;
    switch (s) {
    case T_WELCOME:
        f->tut_kind = MKWVK_TUT_WELCOME;
        text(f, "Welcome to Hyrule Survivors: Ocarina of Chaos!", MKWVK_TUT_NONE,
             "If this is your first time playing a survivors game, we recommend the tutorial.\n"
             "The gossip stone in the Chamber has your stats, the settings and the controls. You can play the tutorial again from there.");
        break;
    case T_MOVE: text(f, "Move", MKWVK_TUT_MOVE, "Walk around the Chamber."); break;
    case T_AIM:
        if (survivors_third_person)
            text(f, "Aim", MKWVK_TUT_MOVE, "In the Classic view the mouse turns the camera. Link faces the way you walk, and swings that way. Walk Link all the way round.");
        else
            text(f, "Aim", MKWVK_TUT_AIM, "Aim all the way around. Link swings his sword the way you aim.");
        break;
    case T_VIEW:
        text(f, "Camera", MKWVK_TUT_VIEW, survivors_third_person ? "Switch to the Survivors view: the camera looks down on Link from above."
                                                                 : "Switch to the Classic view: the game's own camera behind Link.");
        break;
    case T_VIEW_KEEP:
        f->tut_prompt = 1;
        text(f, survivors_third_person ? "Classic view" : "Survivors view", MKWVK_TUT_VIEW,
             survivors_third_person ? "This is the Classic view. The mouse turns the camera. Link faces the way you walk, and swings that way.\nSwitch back to the Survivors view, or keep this one. The tutorial works in both."
                                    : "This is the Survivors view. Switch to the Classic view, or keep this one. The tutorial works in both.");
        break;
    case T_ENEMY: text(f, "An enemy!", MKWVK_TUT_NONE, "An enemy comes for you. Let it come close."); break;
    case T_ATTACK: text(f, "Attack", MKWVK_TUT_ATTACK, "Press attack to swing your sword."); break;
    case T_HIT:
        if (survivors_auto_attack) text(f, "Attack", MKWVK_TUT_MOVE, "Auto Attack is on. Walk close to the enemy, and Link swings his sword by himself.");
        else text(f, "Attack", MKWVK_TUT_ATTACK, "Hit the enemy with your sword.");
        break;
    case T_BLOCK: text(f, "Block", MKWVK_TUT_BLOCK, "Hold block to put up your shield. It stops the enemy's attacks."); break;
    case T_BLOCKING: text(f, "Block", MKWVK_TUT_BLOCK, now - __atomic_load_n(&guard_fail_at, __ATOMIC_ACQUIRE) < 2000000000LL ? "That hit was not blocked. Turn your shield to the enemy and keep it up." : "Keep your shield up while the enemy attacks."); break;
    case T_AUTO:
        f->tut_kind = MKWVK_TUT_OPTIONS;
        text(f, "Auto Attack and Auto Aim", MKWVK_TUT_NONE,
             "Auto Attack: Link swings by himself when an enemy is close.\n"
             "Auto Aim: when you do not aim, Link aims at the nearest enemy.\n"
             "The tutorial follows what you pick. You can change these later at the gossip stone, on the Settings tab.");
        break;
    case T_KILL:
        if (survivors_auto_attack) text(f, "Defeat the enemy", MKWVK_TUT_MOVE, "Stay close to the enemy. Link hits it until it falls.");
        else text(f, "Defeat the enemy", MKWVK_TUT_ATTACK, "Hit the enemy until it falls.");
        break;
    case T_RUPEE:
        f->xp_flash = (float)(0.5 + 0.5 * sin(now * 1e-9 * 8.0));
        text(f, "Rupees and levels", MKWVK_TUT_NONE,
             "Enemies drop rupees. Walk near a rupee and it flies to you.\n"
             "Rupees fill the XP bar at the top. When the bar is full, you level up.");
        break;
    case T_PICKUP: text(f, "Pick up the rupee", MKWVK_TUT_MOVE, "Walk to the rupee."); break;
    case T_CARDS: f->tut_open = 0; break;
    case T_CHESTS: text(f, "Chests", MKWVK_TUT_INTERACT, "Chests hold weapons. Walk to a chest and press interact to open it."); break;
    case T_CHEST_OPEN:
        f->tut_top = 1;
        text(f, "Weapons", MKWVK_TUT_NONE, "A chest gives you a new weapon. Weapons attack by themselves. Level-up cards make them stronger.");
        break;
    case T_WAVE:
        f->clock_on = 1, f->clock_s = (float)wave_clock;
        text(f, "A wave of enemies", MKWVK_TUT_NONE,
             "Enemies come in waves. The timer at the top counts the run. Your weapons fight with you: keep moving.");
        break;
    case T_PORTAL:
        f->clock_on = 1, f->clock_s = (float)TUT_WAVE_TO;
        text(f, "The boss portal", MKWVK_TUT_INTERACT,
             "In a level, the boss portal opens at 10:00. Go to the portal and press interact.\n"
             "This portal takes you to your first level: the Lost Woods.");
        break;
    }
}
