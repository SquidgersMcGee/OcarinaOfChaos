#include "survivors.h"
#include "../gpu/vk/survivors_select.h"

enum { STAT_VALUE_MAX = (1 << 22) - 1 };   // Matches the packing of HOS_OPT_SURVIVORS_STAT in vk_api.h
_Static_assert(SURVIVORS_LEVELS <= 16 && SURVIVORS_DIFFICULTIES <= 4, "HOS_OPT_SURVIVORS_STAT has 4 bits of level, 2 of difficulty");

static SRWLOCK stats_lock = SRWLOCK_INIT;
static int run_level = -1, run_difficulty, run_open;
static double run_s;

void survivors_stats_send(void) {
    void rx_option_set(int id, int value);
    const SurvivorsProgress *p = survivors_progress();
    for (int l = 0; l < SURVIVORS_LEVELS && l < SURVIVORS_PROGRESS_LEVELS; l++)
        for (int d = 0; d < SURVIVORS_DIFFICULTIES; d++) {
            const SurvivorsLevelStats s = p->stats[l][d];
            const int v[4] = {[HOS_SURVIVORS_STAT_BEST] = s.best, [HOS_SURVIVORS_STAT_LONGEST] = s.longest, [HOS_SURVIVORS_STAT_RUNS] = s.runs,
                              [HOS_SURVIVORS_STAT_WON] = s.won};
            for (int k = 0; k < 4; k++)
                rx_option_set(HOS_OPT_SURVIVORS_STAT, l << 26 | d << 24 | k << 22 | (v[k] < 0 ? 0 : v[k] > STAT_VALUE_MAX ? STAT_VALUE_MAX : v[k]));
        }
}

static int run_close(int won) {
    if (!run_open) return 0;
    run_open = 0;
    SurvivorsLevelStats *s = &survivors_progress()->stats[run_level][run_difficulty];
    const int t = (int)run_s;
    if (t > s->longest) s->longest = t;
    if (won && (!s->won || t < s->best)) s->best = t;
    if (won) s->won++;
    hos_log("survivors: stats: %s on %s %s at %d:%02d (best %d s, longest %d s, %d runs, %d won)", survivors_levels[run_level].id,
            survivors_difficulties[run_difficulty].name, won ? "won" : "ended", t / 60, t % 60, s->best, s->longest, s->runs, s->won);
    return 1;
}

static void run_open_at(int level, int difficulty) {
    int changed = run_close(0);
    run_level = level >= 0 && level < SURVIVORS_LEVELS && level < SURVIVORS_PROGRESS_LEVELS && difficulty >= 0 && difficulty < SURVIVORS_DIFFICULTIES ? level : -1;
    run_difficulty = run_level < 0 ? 0 : difficulty;
    if (run_level >= 0) run_open = 1, run_s = 0, survivors_progress()->stats[run_level][run_difficulty].runs++, changed = 1;
    if (changed) survivors_progress_changed();
}

void survivors_stats_begin(int level, int difficulty) {
    AcquireSRWLockExclusive(&stats_lock);
    run_open_at(level, difficulty);
    ReleaseSRWLockExclusive(&stats_lock);
    survivors_stats_send();
}

void survivors_stats_again(void) {
    AcquireSRWLockExclusive(&stats_lock);
    run_open_at(run_level, run_difficulty);
    ReleaseSRWLockExclusive(&stats_lock);
    survivors_stats_send();
}

void survivors_stats_end(int won) {
    AcquireSRWLockExclusive(&stats_lock);
    const int closed = run_close(won);
    if (closed) survivors_progress_changed();
    ReleaseSRWLockExclusive(&stats_lock);
    if (closed) survivors_stats_send();
}

void survivors_stats_tick(void) {
    const double s = survivors_run_seconds();
    if (s < 0) return;
    AcquireSRWLockExclusive(&stats_lock);
    if (run_open) run_s = s;
    ReleaseSRWLockExclusive(&stats_lock);
}
