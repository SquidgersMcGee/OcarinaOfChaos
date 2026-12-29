"""(Survivors) The way back to the Chamber of Sages (no game).

host/survivors_levels.c survivors_level_end, cut out by its text and compiled with stand-ins: a level's run that ends at
the title asks for the Chamber and does not open the Level Select; the hub's own run that ends there goes to the title
as before, and does not ask (no load of the Chamber again and again). Read in host/survivors_waves.c: the boss
room's win and the field boss's open the end screen, once each; an endless field does not. host/survivors_end.c, compiled
the same way: a win counts once, its end screen opens 2 s later, and its Return to Chamber asks for the Chamber once.
Read in host/survivors_hub.c: while the
Chamber's load from a level is under way, the hub's own !banc waits and the level stays an arena; a failed load
lets the !banc take Link instead.

    python -I -B tests/test_survivors_chamber.py [--cc gcc]
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "gcc"]

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <stdio.h>
#include <stdint.h>
#include <string.h>
enum { HOS_OPT_SURVIVORS_BACK = 187 };
static volatile int live, hub_run, survivors_hub_live;
static int backs, asks, failed;
static char why_asked[32];
static void hos_log(const char *fmt, ...) { (void)fmt; }
void rx_option_set(int id, int value) { if (id == HOS_OPT_SURVIVORS_BACK && value) backs++; }
int survivors_chamber_ask(int64_t at_ns, const char *why) { asks++, snprintf(why_asked, sizeof why_asked, "%s", why); (void)at_ns; return 1; }
#include "level_end.inc"
#define CHECK(c, what) do { if (!(c)) printf("FAIL: %s\n", what), failed = 1; } while (0)
int main(void) {
    live = 1, hub_run = 0;
    survivors_level_end();
    CHECK(asks == 1 && !strcmp(why_asked, "quit") && backs == 0, "a level's end does not ask for the Chamber alone");
    survivors_level_end();
    CHECK(asks == 1 && backs == 0, "a second end with no level live asks again");
    live = 1, hub_run = 1, survivors_hub_live = 1;
    survivors_level_end();
    CHECK(asks == 1 && backs == 1 && !survivors_hub_live, "the hub's own end does not go to the title as before");
    if (!failed) printf("PASS\n");
    return failed;
}
"""


END_HARNESS = r"""
#include <stdio.h>
#include <stdint.h>
#include <string.h>
enum { HOS_OPT_SURVIVORS_OPTIONS = 461 };
typedef int SRWLOCK;
#define SRWLOCK_INIT 0
static void AcquireSRWLockExclusive(SRWLOCK *l) { ++*l; }
static void ReleaseSRWLockExclusive(SRWLOCK *l) { --*l; }
static void AcquireSRWLockShared(SRWLOCK *l) { ++*l; }
static void ReleaseSRWLockShared(SRWLOCK *l) { --*l; }
static int64_t now_ns = 1000000000LL;
static int wins, stats_ended, asks, restarts, leaving, quits, failed;
static int64_t asked_at = -1;
static char why_asked[32];
static void hos_log(const char *fmt, ...) { (void)fmt; }
static int64_t hos_now_ns(void) { return now_ns; }
static double survivors_run_seconds(void) { return 600; }
static int survivors_hub_leaving(void) { return leaving; }
static void survivors_pause_restart_ask(void) { restarts++; }
static void survivors_stats_end(int won) { (void)won; stats_ended++; }
void survivors_level_won(void) { wins++; }
void rx_option_set(int id, int value) { if (id == HOS_OPT_SURVIVORS_OPTIONS && value == 2) quits++; }
static int survivors_chamber_ask(int64_t at_ns, const char *why) { asks++, asked_at = at_ns, snprintf(why_asked, sizeof why_asked, "%s", why); return 1; }
#include "end.inc"
#define CHECK(c, what) do { if (!(c)) printf("FAIL: %s\n", what), failed = 1; } while (0)
static uint64_t press(uint64_t buttons, int64_t after_ns) {
    int32_t stick[4] = {0};
    uint64_t none = 0;
    survivors_end_pad(&none, stick);
    now_ns += after_ns;
    survivors_end_pad(&buttons, stick);
    return buttons;
}
int main(void) {
    survivors_run_end_won(now_ns);
    CHECK(wins == 1 && asks == 0, "a win does not count once, or loads the Chamber before the end screen");
    CHECK(press(1, 1900000000LL) == 1 && !survivors_end_shown() && asks == 0, "the end screen opens before its 2 s");
    CHECK(press(1, 200000000LL) == 0 && survivors_end_shown() && asks == 0, "the end screen does not open 2 s after the win");
    CHECK(press(1, 700000000LL) == 0 && !survivors_end_shown(), "Return to Chamber does not close the end screen");
    CHECK(asks == 1 && asked_at == 0 && !strcmp(why_asked, "end") && stats_ended == 1, "Return to Chamber does not ask for the Chamber at once");
    CHECK(press(1, 700000000LL) == 1 && asks == 1 && wins == 1 && restarts == 0 && quits == 0, "a press after the end screen acts again");
    survivors_run_end_won(now_ns);
    leaving = 1;
    CHECK(press(1, 3000000000LL) == 1 && !survivors_end_shown() && asks == 1, "the end screen opens while the Chamber loads");
    if (!failed) printf("PASS\n");
    return failed;
}
"""


def block(text, marker):
    start = text.index(marker)
    end = text.index("{", start) + 1
    depth = 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="gcc")
    a = parser.parse_args()
    levels = (ROOT / "host" / "survivors_levels.c").read_text(encoding="utf-8")
    waves = (ROOT / "host" / "survivors_waves.c").read_text(encoding="utf-8")
    win = "survivors_run_end_won(now);"
    room = block(waves, "if (a && !room_won) {")
    field = block(waves, "if (boss_at && !won) {")
    if room.count(win) != 1 or "room_won = 1" not in room or field.count(win) != 1 or "won = 1;" not in field:
        raise SystemExit("FAIL: a win (the boss room's, the field boss's) does not open the end screen, once each")
    if "if (a->out) sv_boss_out_begin(a, now);" not in room or "if (sv_end_tick(c, now)) " + win not in waves or waves.count(win) != 4:
        raise SystemExit("FAIL: a boss room with a way out of its own does not open the end screen after it")
    if "if (!zone->endless) " + win not in field:
        raise SystemExit("FAIL: an endless field opens the end screen when its boss falls")
    if "survivors_chamber_ask(" in waves:
        raise SystemExit("FAIL: a win asks for the Chamber past the end screen")
    end = (ROOT / "host" / "survivors_end.c").read_text(encoding="utf-8")
    end_parts = end[end.index("enum { E_A = 0"):end.index("static void end_pretty(")] + "\n".join(block(end, f) for f in (
        "static void end_ask(int won, int64_t at) {", "void survivors_run_end_won(int64_t now) {", "static void end_due(int64_t now) {",
        "int survivors_end_shown(void) {", "void survivors_end_pad(uint64_t *buttons, int32_t stick[4]) {")) + "\n"
    hub = (ROOT / "host" / "survivors_hub.c").read_text(encoding="utf-8")
    tick = block(hub, "void survivors_hub_tick(")
    if "if (hub_waits_for_load(now)) return;" not in tick or tick.index("hub_waits_for_load(now)") > tick.index("sent = 1;"):
        raise SystemExit("FAIL: the hub's own !banc is sent while the Chamber's load from a level is under way")
    if "hub_is(map) || (hub_run() && !hub_waits_for_load(hos_now_ns()))" not in block(hub, "int survivors_hub_holds("):
        raise SystemExit("FAIL: the level turns into the hub before the Chamber's load has arrived")
    if hub.count('hub_load_over(0, "') != 3 or hub.count('hub_load_over(1, "') != 1:
        raise SystemExit("FAIL: a failed load does not let the hub's !banc take Link to the Chamber instead")
    flags = (subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS) if os.name == "nt" else 0
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        (t / "level_end.inc").write_text(block(levels, "void survivors_level_end(void) {") + "\n", encoding="utf-8")
        (t / "harness.c").write_text(HARNESS, encoding="utf-8")
        (t / "end.inc").write_text(end_parts, encoding="utf-8")
        (t / "end_harness.c").write_text(END_HARNESS, encoding="utf-8")
        for source, extra in (("harness", []), ("end_harness", ["-Wno-unused-variable"])):
            exe = str(t / (source + ".exe"))
            build = subprocess.run([a.cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", *extra, "-I" + tmp,
                                    str(t / (source + ".c")), "-o", exe],
                                   creationflags=flags, capture_output=True, text=True, encoding="utf-8", errors="replace")
            if build.returncode:
                raise SystemExit("FAIL: compile:\n" + build.stdout + build.stderr)
            result = subprocess.run([exe], creationflags=flags, capture_output=True, text=True, encoding="utf-8", errors="replace")
            if result.returncode or "PASS" not in result.stdout:
                raise SystemExit("FAIL:\n" + result.stdout + result.stderr)
    print("survivors chamber: OK")


if __name__ == "__main__":
    main()
