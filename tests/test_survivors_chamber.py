"""(Survivors) The way back to the Chamber of Sages (no game).

host/survivors_levels.c survivors_level_end, cut out by its text and compiled with stand-ins: a level's run that ends at
the title asks for the Chamber and does not open the Level Select; the hub's own run that ends there goes to the title
as before, and does not ask (no load of the Chamber again and again). Read in host/survivors_waves.c: the boss
room's win and the field boss's ask for the Chamber 5 s later, once each; an endless field does not. Read in host/survivors_hub.c: while the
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
static volatile int live, hub_run;
static int backs, asks, failed;
static char why_asked[32];
static void hos_log(const char *fmt, ...) { (void)fmt; }
void rx_option_set(int id, int value) { if (id == HOS_OPT_SURVIVORS_BACK && value) backs++; }
void survivors_chamber_ask(int64_t at_ns, const char *why) { asks++, snprintf(why_asked, sizeof why_asked, "%s", why); (void)at_ns; }
#include "level_end.inc"
#define CHECK(c, what) do { if (!(c)) printf("FAIL: %s\n", what), failed = 1; } while (0)
int main(void) {
    live = 1, hub_run = 0;
    survivors_level_end();
    CHECK(asks == 1 && !strcmp(why_asked, "quit") && backs == 0, "a level's end does not ask for the Chamber alone");
    survivors_level_end();
    CHECK(asks == 1 && backs == 0, "a second end with no level live asks again");
    live = 1, hub_run = 1;
    survivors_level_end();
    CHECK(asks == 1 && backs == 1, "the hub's own end does not go to the title as before");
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
    win = 'survivors_chamber_ask(now + 5000000000LL, "won");'
    room = waves[waves.index("if (a && !room_won) {"):][:400]
    field = waves[waves.index("if (boss_at && !won) {"):][:700]
    if win not in room or win not in field or waves.count(win) != 2:
        raise SystemExit("FAIL: a win (the boss room's, the field boss's) does not ask for the Chamber in 5 s, once each")
    if "if (!zone->endless) " + win not in field:
        raise SystemExit("FAIL: an endless field asks for the Chamber when its boss falls")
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
        exe = str(t / "level_end.exe")
        build = subprocess.run([a.cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-I" + tmp, str(t / "harness.c"), "-o", exe],
                               creationflags=flags, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if build.returncode:
            raise SystemExit("FAIL: compile:\n" + build.stdout + build.stderr)
        result = subprocess.run([exe], creationflags=flags, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if result.returncode or "PASS" not in result.stdout:
            raise SystemExit("FAIL:\n" + result.stdout + result.stderr)
    print("survivors chamber: OK")


if __name__ == "__main__":
    main()
