#include "survivors.h"

enum { P_A = 0, P_B = 1, P_X = 2, P_L = 6, P_R = 7, P_PLUS = 10, P_LEFT = 12, P_UP = 13, P_RIGHT = 14, P_DOWN = 15 };   // Matches the B_ enum in nn_hid.c
enum { PAUSE_RESUME, PAUSE_RESTART, PAUSE_OPTIONS, PAUSE_CHAMBER, PAUSE_N, PAUSE_EDITOR = PAUSE_N };   // Back to Editor: shown third, after Play it
enum { HUB_TUTORIAL, HUB_OPTIONS, HUB_QUIT, HUB_N };   // the hub's stone menu
enum { PAUSE_GUARD_MS = 300, PAUSE_STICK = 20000 };
#define PAUSE_LIFE_HASH 0x31ab5580u   // Int PlayerStatus.Life, as survivors_death.c reads it
#define PAUSE_MAX_LIFE_HASH 0xfbe01da1u   // Matches MAX_LIFE_HASH in survivors_perks.c

volatile int survivors_paused;
static SRWLOCK pause_lock = SRWLOCK_INIT;
static int pause_open, pause_sel, pause_alive, pause_focus, pause_pick, pause_max_life, pause_tab, pause_opt_sel, pause_quit_armed;
static volatile int pause_hub;
static volatile int pause_restart;
static int pause_editor;
int survivors_editor_can_go_back(void);
void survivors_editor_back_ask(void);
void survivors_editor_restarted(void);
void survivors_hub_load(void);
static int64_t pause_at;

static int pause_cols(int held) { return held > 35 ? 9 : 7; }
static int pause_entry(int sel) { return !pause_editor || sel < 2 ? sel : sel == 2 ? PAUSE_EDITOR : sel - 1; }
static int pause_held(void) { return pause_hub ? survivors_shop_bought(NULL, -1) : survivors_levelup_held(); }

static void pause_set(int on) {
    if (on == pause_open) return;
    pause_open = on, pause_sel = PAUSE_RESUME, pause_focus = 0, pause_pick = 0, pause_tab = SURVIVORS_TAB_PAUSE, pause_opt_sel = 0, pause_at = hos_now_ns();
    pause_quit_armed = 0;
    pause_editor = on && survivors_editor_can_go_back();
    if (!on) pause_hub = 0;
    hos_log("survivors: pause: %s", on ? "opened" : "closed");
}

void survivors_pause_hub_open(void) {
    AcquireSRWLockExclusive(&pause_lock);
    if (!pause_open) pause_set(1), pause_hub = 1, pause_editor = 0, hos_log("survivors: pause: the hub's stone menu");
    ReleaseSRWLockExclusive(&pause_lock);
}

int survivors_pause_hub_shown(void) { return pause_open && pause_hub; }

void survivors_pause_pad(uint64_t *buttons, int32_t stick[4]) {
    static uint64_t was, swallow;
    static int updown_was, side_was;
    const uint64_t b = *buttons, fresh = b & ~was;
    was = b;
    const int updown = stick[1] > PAUSE_STICK ? -1 : stick[1] < -PAUSE_STICK ? 1 : 0, updown_fresh = updown != updown_was ? updown : 0;   // down: 1
    const int side = stick[0] > PAUSE_STICK ? 1 : stick[0] < -PAUSE_STICK ? -1 : 0, side_fresh = side != side_was ? side : 0;   // right: 1
    updown_was = updown, side_was = side;
    int chamber = 0, quit = 0, back = 0, tutorial = 0;
    AcquireSRWLockExclusive(&pause_lock);
    const int hub = pause_hub, held = pause_held(), cols = pause_cols(held), entries = hub ? HUB_N : PAUSE_N + pause_editor, tabs = hub ? SURVIVORS_HUB_TABS : SURVIVORS_TABS + 1;
    const int was_open = pause_open;
    if (was_open) {
        if (fresh >> P_PLUS & 1) {
            pause_set(0);
        } else if (hos_now_ns() - pause_at > (int64_t)PAUSE_GUARD_MS * 1000000LL) {
            const int up = (fresh >> P_UP & 1) || updown_fresh < 0, down = (fresh >> P_DOWN & 1) || updown_fresh > 0;
            const int left = (fresh >> P_LEFT & 1) || side_fresh < 0, right = (fresh >> P_RIGHT & 1) || side_fresh > 0;
            if (pause_focus && !held) pause_focus = 0;
            if (pause_pick >= held) pause_pick = held ? held - 1 : 0;
            const int tab_step = (fresh >> P_R & 1) - (fresh >> P_L & 1), on_pause = pause_tab == SURVIVORS_TAB_PAUSE && !tab_step;
            const int rows = survivors_options_rows(pause_tab);
            if (tab_step) {
                pause_tab = (pause_tab + tabs + tab_step) % tabs, pause_opt_sel = 0, pause_focus = 0;
            } else if (!on_pause) {
                if (fresh >> P_B & 1) {
                    pause_tab = SURVIVORS_TAB_PAUSE, pause_opt_sel = 0;
                } else if (!hub && pause_tab == SURVIVORS_TAB_CHEATS) {
                    survivors_levelup_debug_pad(right - left, down - up, (fresh >> P_A & 1) - (fresh >> P_X & 1));
                } else if (rows) {
                    if (up) pause_opt_sel = (pause_opt_sel + rows - 1) % rows;
                    if (down) pause_opt_sel = (pause_opt_sel + 1) % rows;
                    if (left || right) survivors_options_press(pause_tab, pause_opt_sel, right ? 1 : -1);
                    else if (fresh >> P_A & 1) survivors_options_press(pause_tab, pause_opt_sel, 0);
                }
            } else if (!pause_focus) {
                if (up) pause_sel = (pause_sel + entries - 1) % entries, pause_quit_armed = 0;
                if (down) pause_sel = (pause_sel + 1) % entries, pause_quit_armed = 0;
                if (right && held) pause_focus = 1, pause_pick = 0;
            } else if (left) {
                if (pause_pick % cols == 0) pause_focus = 0;
                else pause_pick--;
            } else if (right) {
                if (pause_pick + 1 < held && (pause_pick + 1) % cols) pause_pick++;
            } else if (up) {
                if (pause_pick >= cols) pause_pick -= cols;
            } else if (down) {
                if (pause_pick + cols < held) pause_pick += cols;
                else if (pause_pick / cols < (held - 1) / cols) pause_pick = held - 1;
            }
            if (on_pause && (fresh >> P_B & 1)) {
                pause_set(0);
            } else if (hub && on_pause && (fresh >> P_A & 1) && !pause_focus && pause_sel == HUB_TUTORIAL) {
                tutorial = 1, pause_set(0);
            } else if (hub && on_pause && (fresh >> P_A & 1) && !pause_focus && pause_sel == HUB_QUIT) {
                if (pause_quit_armed) quit = 1, pause_set(0);
                else pause_quit_armed = 1;
            } else if (on_pause && (fresh >> P_A & 1) && !pause_focus && (hub ? pause_sel == HUB_OPTIONS : pause_entry(pause_sel) == PAUSE_OPTIONS)) {
                void rx_option_set(int id, int value);
                rx_option_set(HOS_OPT_SURVIVORS_OPTIONS, 1);
                hos_log("survivors: pause: Options: the game's options open");
            } else if (on_pause && (fresh >> P_A & 1) && !pause_focus) {
                chamber = !hub && pause_entry(pause_sel) == PAUSE_CHAMBER;
                back = !hub && pause_entry(pause_sel) == PAUSE_EDITOR;
                if (chamber) hos_log("survivors: pause: quit: return to Chamber");
                if (!hub && pause_entry(pause_sel) == PAUSE_RESTART) __atomic_store_n(&pause_restart, 1, __ATOMIC_RELEASE);
                pause_set(0);
            }
        }
    } else if ((fresh >> P_PLUS & 1) && survivors_hub_live) {
        if (!survivors_held && !survivors_hub_leaving() && !survivors_shop_open())
            pause_set(1), pause_hub = 1, pause_editor = 0, hos_log("survivors: pause: Plus in the hub: the stone's menu");
    } else if ((fresh >> P_PLUS & 1) && !survivors_held && pause_alive && survivors_playing()) {
        pause_set(1);
    }
    const int taken = was_open || pause_open;
    ReleaseSRWLockExclusive(&pause_lock);
    if (chamber) survivors_stats_end(0), survivors_chamber_ask(0, "quit");
    if (back) survivors_editor_back_ask();
    if (tutorial) survivors_tutorial_menu();
    if (quit) {
        void rx_option_set(int id, int value);
        rx_option_set(HOS_OPT_SURVIVORS_OPTIONS, 2);
        hos_log("survivors: pause: the hub's Quit: the game ends");
    }
    if (taken) {
        swallow = b;
        *buttons = 0;
        stick[0] = stick[1] = stick[2] = stick[3] = 0;
        return;
    }
    swallow &= b;
    *buttons &= ~swallow;
}

void survivors_pause_restart_ask(void) { __atomic_store_n(&pause_restart, 1, __ATOMIC_RELEASE); }

static void pause_restart_run(void) {
    const int copied = survivors_level_again();
    if (copied) {
        __atomic_fetch_add(&survivors_run_gen, 1, __ATOMIC_ACQ_REL);
        survivors_stats_again();
        topdown_field = 0;   // every module ends its run, as at the death screen's Continue
        survivors_hub_load();
        survivors_editor_restarted();
    }
    hos_log("survivors: pause: restart: %s", copied ? "the level's save is copied again and its load is asked for" : "NOT done: the level's save was not copied");
}

int survivors_pause_tick(Ctx *c, int run_live, int cards, int64_t now) {
    static int64_t next_read;
    int life = 0;
    if (__atomic_exchange_n(&pause_restart, 0, __ATOMIC_ACQ_REL) && run_live) pause_restart_run();
    if (!run_live) {
        AcquireSRWLockExclusive(&pause_lock);
        pause_alive = 0;
        ReleaseSRWLockExclusive(&pause_lock);
    } else if (now >= next_read) {
        next_read = now + 200000000LL;
        int most = 0;
        const int have_most = oot_gamedata_int(c, PAUSE_MAX_LIFE_HASH, &most);
        if (oot_gamedata_int(c, PAUSE_LIFE_HASH, &life)) {
            AcquireSRWLockExclusive(&pause_lock);
            pause_alive = life > 0;
            if (have_most) pause_max_life = most;
            ReleaseSRWLockExclusive(&pause_lock);
        }
    }
    AcquireSRWLockExclusive(&pause_lock);
    if (pause_open && (pause_hub ? !survivors_hub_live || survivors_hub_leaving() : !run_live || cards || !pause_alive || !survivors_playing() || survivors_hub_live)) pause_set(0);
    const int open = pause_open;
    ReleaseSRWLockExclusive(&pause_lock);
    survivors_paused = open;
    return open;
}

int survivors_pause_hud(MkwVkSurvivors *f) {
    AcquireSRWLockShared(&pause_lock);
    f->pause_open = pause_open, f->pause_sel = pause_sel, f->pause_focus = pause_focus, f->pause_pick = pause_pick;
    f->pause_tab = pause_tab, f->pause_opt_sel = pause_opt_sel, f->pause_hub = pause_hub, f->pause_quit_armed = pause_quit_armed;
    f->pause_editor = pause_editor;
    const int most = pause_max_life;
    ReleaseSRWLockShared(&pause_lock);
    if (f->pause_open) {
        const double s = survivors_run_seconds();
        f->pause_time = s > 0 ? (float)s : 0;
        snprintf(f->pause_difficulty, sizeof f->pause_difficulty, "%s", survivors_difficulty().name);
        f->pause_tokens_held = survivors_purse_held(SURVIVORS_MEDALLIONS);
        for (int m = 0; m < SURVIVORS_MEDALLIONS; m++) f->hub_medallions[m] = survivors_purse_held(m);
        f->pause_cols = pause_cols(pause_held());
        survivors_levelup_pause(f, f->pause_focus && !f->pause_hub ? f->pause_pick : -1, f->pause_hub ? 0 : most);
        if (f->pause_hub) survivors_shop_bought(f, f->pause_focus ? f->pause_pick : -1);
        f->pause_items = !f->pause_hub;
        if (f->pause_items && f->pause_tab == SURVIVORS_TAB_CHEATS) survivors_levelup_debug_hud(f, hos_now_ns());
        const int rows = survivors_options_rows(f->pause_tab);
        f->pause_opt_n = rows < MKWVK_SURV_OPTS ? rows : MKWVK_SURV_OPTS;
        for (int i = 0; i < f->pause_opt_n; i++)
            survivors_options_text(f->pause_tab, i, f->pause_opt[i].label, sizeof f->pause_opt[i].label, f->pause_opt[i].value,
                                   sizeof f->pause_opt[i].value);
    }
    return f->pause_open;
}
