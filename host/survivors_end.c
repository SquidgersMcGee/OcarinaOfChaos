#include "survivors.h"

enum { E_A = 0, E_UP = 13, E_DOWN = 15 };   // Matches the B_ enum in nn_hid.c
enum { END_GUARD_MS = 600, END_STICK = 20000, END_KINDS = 48 };
#define END_WIN_WAIT_NS 2000000000LL
#define END_DEATH_WAIT_NS 2500000000LL
#define END_NEAR_M 4.0   // metres: a life loss is put on the nearest enemy this close to Link

static SRWLOCK end_lock = SRWLOCK_INIT;
static int end_open, end_won, end_sel, end_quit_armed, end_pending, end_kills, end_hurt;
static int64_t end_at;
static double end_run_s = -1;
static struct { char name[40]; int kills, hurt; } end_kinds[END_KINDS];
static int end_kind_n;

static int end_entries(void) { return end_won ? 2 : 3; }

static void end_pretty(const char *in, char *out, size_t cap) {
    if (!strncmp(in, "Enemy_", 6)) in += 6;
    size_t n = 0;
    for (; *in && n + 1 < cap; in++) out[n++] = *in == '_' ? ' ' : *in;
    out[n] = 0;
}

static int end_kind(const char *name) {   // the caller holds end_lock
    char pretty[40];
    end_pretty(name, pretty, sizeof pretty);
    for (int i = 0; i < end_kind_n; i++)
        if (!strcmp(end_kinds[i].name, pretty)) return i;
    if (end_kind_n >= END_KINDS) return -1;
    memset(&end_kinds[end_kind_n], 0, sizeof end_kinds[0]);
    snprintf(end_kinds[end_kind_n].name, sizeof end_kinds[0].name, "%s", pretty);
    return end_kind_n++;
}

void survivors_end_reset(void) {
    AcquireSRWLockExclusive(&end_lock);
    end_open = end_pending = end_kills = end_hurt = end_kind_n = 0, end_run_s = -1;
    ReleaseSRWLockExclusive(&end_lock);
}

void survivors_end_kill(const char *name) {
    AcquireSRWLockExclusive(&end_lock);
    const int k = end_kind(name);
    end_kills++;
    if (k >= 0) end_kinds[k].kills++;
    ReleaseSRWLockExclusive(&end_lock);
}

void survivors_end_hurt(int quarters) {
    if (quarters <= 0) return;
    const int64_t now = hos_now_ns();
    char name[48] = "";
    double best = END_NEAR_M;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES; i++) {
        const SvFoe *f = &sv_foes[i];
        if (!f->d || !f->enemy || f->dead || now - f->seen > 500000000LL) continue;
        const double dist = hypot(f->pos[0] - survivors_link_pos[0], f->pos[2] - survivors_link_pos[2]);
        if (dist < best) best = dist, memcpy(name, f->name, sizeof name);
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    AcquireSRWLockExclusive(&end_lock);
    end_hurt += quarters;
    const int k = name[0] ? end_kind(name) : -1;
    if (k >= 0) end_kinds[k].hurt += quarters;
    ReleaseSRWLockExclusive(&end_lock);
}

static void end_ask(int won, int64_t at) {
    AcquireSRWLockExclusive(&end_lock);
    end_won = won, end_pending = 1, end_at = at, end_open = 0, end_sel = 0, end_quit_armed = 0;
    end_run_s = survivors_run_seconds();
    ReleaseSRWLockExclusive(&end_lock);
}

void survivors_run_end_won(int64_t now) {
    void survivors_level_won(void);   // survivors_levels.c: the medallions and the stats' win
    survivors_level_won();
    end_ask(1, now + END_WIN_WAIT_NS);
    hos_log("survivors: end: the run is won: the end screen in %.1f s", END_WIN_WAIT_NS * 1e-9);
}

void survivors_end_died(int64_t now) {
    end_ask(0, now + END_DEATH_WAIT_NS);
    hos_log("survivors: end: Link died: the end screen in %.1f s", END_DEATH_WAIT_NS * 1e-9);
}

void survivors_end_close(const char *why) {
    AcquireSRWLockExclusive(&end_lock);
    const int was = end_open || end_pending;
    end_open = end_pending = 0;
    ReleaseSRWLockExclusive(&end_lock);
    if (was) hos_log("survivors: end: closed (%s)", why);
}

static void end_due(int64_t now) {   // the caller holds end_lock
    if (survivors_hub_leaving()) end_open = end_pending = 0;
    if (end_pending && now >= end_at) end_pending = 0, end_open = 1, end_at = now, hos_log("survivors: end: the end screen opens (%s)", end_won ? "won" : "died");
}

int survivors_end_shown(void) {
    AcquireSRWLockShared(&end_lock);
    const int open = end_open;
    ReleaseSRWLockShared(&end_lock);
    return open;
}

void survivors_end_pad(uint64_t *buttons, int32_t stick[4]) {
    static uint64_t was;
    static int updown_was;
    const uint64_t b = *buttons, fresh = b & ~was;
    was = b;
    const int updown = stick[1] > END_STICK ? -1 : stick[1] < -END_STICK ? 1 : 0, updown_fresh = updown != updown_was ? updown : 0;
    updown_was = updown;
    const int64_t now = hos_now_ns();
    int act = -1;
    AcquireSRWLockExclusive(&end_lock);
    end_due(now);
    const int open = end_open, won = end_won;
    if (open && now - end_at > (int64_t)END_GUARD_MS * 1000000LL) {
        const int n = end_entries();
        if ((fresh >> E_UP & 1) || updown_fresh < 0) end_sel = (end_sel + n - 1) % n, end_quit_armed = 0;
        if ((fresh >> E_DOWN & 1) || updown_fresh > 0) end_sel = (end_sel + 1) % n, end_quit_armed = 0;
        if (fresh >> E_A & 1) {
            act = won ? end_sel + 1 : end_sel;   // 0 Retry, 1 Return to Chamber, 2 Quit Game
            if (act == 2 && !end_quit_armed) end_quit_armed = 1, act = -1;
            else if (act >= 0) end_open = 0;
        }
    }
    ReleaseSRWLockExclusive(&end_lock);
    if (act == 0) hos_log("survivors: end: Retry"), survivors_pause_restart_ask();
    if (act == 1) hos_log("survivors: end: Return to Chamber"), survivors_stats_end(0), survivors_chamber_ask(0, "end");
    if (act == 2) {
        void rx_option_set(int id, int value);
        hos_log("survivors: end: Quit Game: the game ends");
        rx_option_set(HOS_OPT_SURVIVORS_OPTIONS, 2);
    }
    if (open) {
        *buttons = 0;
        stick[0] = stick[1] = stick[2] = stick[3] = 0;
    }
}

static void end_stat(MkwVkSurvivors *f, const char *name, const char *value) {
    if (f->end_stat_n >= MKWVK_SURV_END_STATS) return;
    snprintf(f->end_stat[f->end_stat_n].name, sizeof f->end_stat[0].name, "%s", name);
    snprintf(f->end_stat[f->end_stat_n].value, sizeof f->end_stat[0].value, "%s", value);
    f->end_stat_n++;
}

int survivors_end_hud(MkwVkSurvivors *f) {
    AcquireSRWLockExclusive(&end_lock);
    end_due(hos_now_ns());
    f->end_open = end_open, f->end_won = end_won, f->end_sel = end_sel, f->end_quit_armed = end_quit_armed, f->end_stat_n = 0;
    if (!end_open) {
        ReleaseSRWLockExclusive(&end_lock);
        return 0;
    }
    snprintf(f->end_title, sizeof f->end_title, "%s", end_won ? "Victory!" : "Link has fallen");
    char v[32];
    const int s = end_run_s > 0 ? (int)end_run_s : 0;
    snprintf(v, sizeof v, "%d:%02d", s / 60, s % 60), end_stat(f, "Time", v);
    snprintf(v, sizeof v, "%d", survivors_xp_level()), end_stat(f, "Level", v);
    snprintf(v, sizeof v, "%d", end_kills), end_stat(f, "Enemies defeated", v);
    snprintf(v, sizeof v, "%.2g hearts", end_hurt / 4.0), end_stat(f, "Damage taken", v);
    int worst = -1;
    for (int i = 0; i < end_kind_n; i++)
        if (end_kinds[i].hurt > 0 && (worst < 0 || end_kinds[i].hurt > end_kinds[worst].hurt)) worst = i;
    if (worst >= 0) {
        char line[40];
        snprintf(line, sizeof line, "%.31s", end_kinds[worst].name);
        end_stat(f, "Hurt Link most", line);
    }
    int order[END_KINDS], n = 0;
    for (int i = 0; i < end_kind_n; i++)
        if (end_kinds[i].kills > 0) order[n++] = i;
    for (int i = 1; i < n; i++)
        for (int k = i; k > 0 && end_kinds[order[k]].kills > end_kinds[order[k - 1]].kills; k--) {
            const int t = order[k];
            order[k] = order[k - 1], order[k - 1] = t;
        }
    for (int i = 0; i < n; i++) snprintf(v, sizeof v, "%d", end_kinds[order[i]].kills), end_stat(f, end_kinds[order[i]].name, v);
    ReleaseSRWLockExclusive(&end_lock);
    return 1;
}
