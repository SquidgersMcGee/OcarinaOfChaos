#include "survivors.h"

/* ((Survivors) Link's death in a level. The game's own Game Over (GameOver_00, Continue or Quit) stays; what each does is
   made the mode's:
   - Continue (the game's Retry: the map loaded again from the save) starts the level again from its start. At the death the
     run's save copy is made the level's own save again (survivors_level_again), so what the Retry loads is the level's
     start. When Link is alive again the whole run starts again: topdown_field is set to 0 for a moment, which every module
     reads as the end of a run (XP, levels, upgrades, chests, waves, pots), and oot_topdown_note sets it again within 0.5 s.
     Should the Retry put Link elsewhere than where the run started, he is put there (one second after he is back).
   - Quit goes to the title, then the Chamber of Sages: survivors_level_end (survivors_levels.c) asks for it (survivors_chamber_ask).
   Life is the game data Int PlayerStatus.Life (hash 0x31ab5580), read 5 times a second. Logs: survivors: death: */

#define SV_LIFE_HASH 0x31ab5580u

volatile int survivors_run_gen;

void survivors_death_tick(Ctx *c, uint64_t actor, uint64_t components, int64_t now) {
    static int dead, have_start, put_done, run_live;
    static float start[3];
    static int64_t next_read, died_at, back_at, run_from;
    if (!survivors_level_live() || !actor) {
        dead = have_start = run_live = 0;
        return;
    }
    if (now < next_read) return;
    next_read = now + 200000000LL;
    int life = 0;
    if (!oot_gamedata_int(c, SV_LIFE_HASH, &life)) return;
    if (!dead) {
        if (!topdown_field) return;
        if (!run_live) run_live = 1, run_from = now;
        if (!have_start && life > 0) {
            const float p[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
            if (p[0] != 0 || p[1] != 0 || p[2] != 0) {
                memcpy(start, p, sizeof start), have_start = 1;
                hos_log("survivors: death: the run starts at %.1f %.1f %.1f", p[0], p[1], p[2]);
            }
        }
        if (life > 0) return;
        dead = 1, died_at = now, back_at = 0, put_done = 0;
        const int64_t t = (now - run_from) / 1000000000LL;
        hos_log("survivors: death: Link died %d:%02d into the run: Continue starts the level again, Quit goes to the Chamber",
                (int)(t / 60), (int)(t % 60));
        survivors_level_again();
        survivors_stats_end(0);
        survivors_end_died(now);
        return;
    }
    if (life <= 0) return;
    if (!back_at) {   // (alive again: the game's Retry, the Continue)
        back_at = now;
        survivors_end_close("Link is alive again");
        __atomic_fetch_add(&survivors_run_gen, 1, __ATOMIC_ACQ_REL);
        survivors_stats_again();
        topdown_field = 0;   // (every module ends its run; oot_topdown_note sets it again within 0.5 s)
        hos_log("survivors: death: Link is back (life %d) %.1f s after the death: the run starts again", life, (now - died_at) * 1e-9);
        return;
    }
    if (now - back_at < 1000000000LL) return;
    if (have_start && !put_done) {
        put_done = 1;
        const float p[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
        const double off = hypot(p[0] - start[0], p[2] - start[2]);
        if (off > 6.0 || fabs(p[1] - start[1]) > 4.0) {
            const int ok = oot_put_link_turned(c, components, start, NAN);
            hos_log("survivors: death: Link came back at %.1f %.1f %.1f, %.1f m from the run's start: put at the start %s", p[0], p[1], p[2],
                    off, ok ? "done" : "FAILED");
        } else
            hos_log("survivors: death: Link came back at the run's start (%.1f m from it)", off);
    }
    dead = 0, run_live = 0, run_from = now;
}
