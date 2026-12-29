/* (Triforce) The System tab's Skip title screen row: the game starts on the newest save, the title screen and its file
   list pressed through.

   The way is benchmark mode's (host/hos_bench.c hos_bench_menu, which starts the game into play the same way): the game's
   start has three screens with a list, and as each gets its focused button A is pressed on it (host/oot_menu.c, at a menu
   screen's update): the title's list on Continue, the file select on the save it opens on (the newest of the playthrough),
   the save's box on Load. host/oot_autoload.h has the rules, and when a run ends.

   - Off, the default: hos_oot_autoload_wants is asked at a menu screen's update, reads the row once the renderer answers,
     and says 0 from then on for the whole run. Nothing is read of the game and nothing is pressed.
   - The newest save is the newest of all the save files (host/save_files.c: the playthroughs the file select shows). The
     game starts on the file played last; when another file was saved in later, or this one has no save yet (a first
     start, a new file), the title stays and the player chooses.
   - Nothing is written: no file of a save is opened here (the saves' times are their folders' own), and the only presses
     are A on Continue and A on Load, which the rules hold to the first entry of their lists. Not in benchmark mode,
     which has its own start. */
#include "hos.h"
#include "hos_bench.h"
#include "oot_autoload.h"
#include "../gpu/vk/vk_api.h"

int rx_option(int id, int otherwise);                 /* rx_backend.c */
int hos_save_files_newest_here(const char *own_dir);  /* save_files.c */
extern const char *hos_user_dir;                      /* nn_fs.c: the folder the game saves in */
int hos_oot_flight_shortcut_ready(void);              /* hos_main.c: Link was updated within the last quarter second */
int64_t hos_player_input_ns(void);                    /* nn_hid.c: the player's own pads and bound keys, last used */

static OotAutoload run;
static volatile char busy;
static volatile int over;   /* (the run is over, or the row is Off: nothing more is asked) */
/* ((Survivors) the title's Survivors tab: its save is pressed through to as the row does it, whatever the row says and
   however many runs came before (host/save_files.c hos_save_files_frame); pressing: that run goes on; loaded: it loaded,
   and the title coming back ends the survivors save's play (hos_survivors_end) */
static volatile int survivors_pressing, survivors_loaded;
static int64_t direct_until_ns, focus_tried_ns;
void hos_survivors_end(void);   /* save_files.c */

/* host/save_files.c, the Survivors tab chosen (the presenting thread): Continue, the file it opens on, Load, from now */
void hos_oot_autoload_survivors(void) {
    while (__atomic_test_and_set(&busy, __ATOMIC_ACQUIRE)) {}
    memset(&run, 0, sizeof run);
    oot_autoload_begin(&run, hos_now_ns());
    survivors_pressing = 1, survivors_loaded = 0;
    __atomic_store_n(&direct_until_ns, 0, __ATOMIC_RELEASE);
    __atomic_clear(&busy, __ATOMIC_RELEASE);
    hos_log("survivors: the level loads from the title");
}
int hos_mods_survivors(void);   /* mods.c */
int oot_select_save(Ctx *c, int slot, int *before);   /* hos_main.c */
// 0x832bb3b0, 0x5c4 bytes: OptimizeChangeBancMgr's title preload, which would hold a level's map with the game's own files
int hos_sv_title_preload(Ctx *c) {
    if (c->x[30] - 0x832bb3b0ULL >= 0x5c4 || !hos_mods_survivors()) return 0;
    c->x[0] = 0;
    return 1;
}
// The title's list asks every frame: a "no save" there makes its first entry New Game
enum { TITLE_NODES = 8 };
static uint64_t title_node[TITLE_NODES];
static int64_t title_node_ns[TITLE_NODES];
static void title_asks(uint64_t node, int64_t now) {
    int oldest = 0;
    while (__atomic_test_and_set(&busy, __ATOMIC_ACQUIRE)) {}
    for (int i = 0; i < TITLE_NODES; i++) {
        if (title_node[i] == node) { oldest = i; break; }
        if (title_node_ns[i] < title_node_ns[oldest]) oldest = i;
    }
    title_node[oldest] = node, title_node_ns[oldest] = now;
    __atomic_clear(&busy, __ATOMIC_RELEASE);
}
static int title_asked(uint64_t node) {
    int found = 0;
    while (__atomic_test_and_set(&busy, __ATOMIC_ACQUIRE)) {}
    for (int i = 0; i < TITLE_NODES; i++)
        if (title_node[i] == node && title_node_ns[i] > direct_until_ns - 20000000000LL - 1000000000LL) found = 1;
    __atomic_clear(&busy, __ATOMIC_RELEASE);
    return found;
}
/* SeqQueryIsExistSave, x0 the node. "No save" makes the served ConfirmationLoad.module load with no list */
int hos_sv_exist_save(Ctx *c) {
    const uint64_t node = c->x[0];
    const int64_t now = hos_now_ns();
    if (!survivors_pressing || now > __atomic_load_n(&direct_until_ns, __ATOMIC_ACQUIRE)) {
        title_asks(node, now);
        return 0;
    }
    if (title_asked(node)) return 0;
    uint64_t out[2];
    uint32_t flags;
    memcpy(out, GP(node + 0x20), sizeof out);
    out[0] &= ~3ULL, out[1] &= ~3ULL;
    if (!out[0] || !out[1]) return 0;
    memcpy(&flags, GP(node + 0x18), sizeof flags);
    flags = (flags & 0x3fffffffu) | 0x80000000u;
    memcpy(GP(node + 0x18), &flags, sizeof flags);
    memset(GP(out[0]), 0, 1), memset(GP(out[1]), 0, 1);
    int before = 0;
    const int selected = oot_select_save(c, 0, &before);
    if (!selected) hos_log("survivors: the level's save slot could not be selected");
    else if (before) hos_log("survivors: the level's save slot is selected (it was %d)", before);
    static volatile int said;
    if (!__atomic_exchange_n(&said, 1, __ATOMIC_ACQ_REL)) hos_log("survivors: the file select is skipped");
    return 1;
}
/* host/oot_menu.c, a menu screen's update while it has a focused button (any, the row's state aside): the title's list
   after the survivors save loaded is its play over */
volatile int hos_oot_title_up;
void hos_oot_autoload_screen(uint64_t vt) {
    if (oot_autoload_stage(vt) == OOT_AUTOLOAD_TITLE) hos_oot_title_up = 1;
    if (survivors_loaded && !survivors_pressing && oot_autoload_stage(vt) == OOT_AUTOLOAD_TITLE) survivors_loaded = 0, hos_survivors_end();
}

/* host/oot_menu.c, before it looks at a screen for us: 0 while no renderer has answered for the row, and for the whole run
   once the row is known Off or the run is over */
int hos_oot_autoload_wants(void) {
    if (survivors_pressing) return 1;
    if (over) return 0;
    if (run.state == OOT_AUTOLOAD_WAITS) {
        const int row = rx_option(HOS_OPT_SKIP_TITLE, -1);
        if (row == 0) over = 1;
        if (row <= 0) return 0;
    }
    return 1;
}

static const char *why_text(int why) {
    return why == OOT_AUTOLOAD_LOADED ? "the save is loaded" : why == OOT_AUTOLOAD_PLAYER ? "the player pressed something: the choice is theirs"
         : why == OOT_AUTOLOAD_SCREEN ? "another screen came up: left to the player"
         : why == OOT_AUTOLOAD_CURSOR ? "the cursor is not on the first entry: left to the player"
         : why == OOT_AUTOLOAD_NOT_TAKEN ? "a screen did not take the presses" : "too long after the start";
}

/* host/oot_menu.c, a menu screen's update while it has a focused button: its vtable and the focused entry's place in its
   list. 1: press A now; 2: focus the first entry */
int hos_oot_autoload_menu(uint64_t vt, int focused_entry) {
    if (over && !survivors_pressing) return 0;
    int press = 0;
    while (__atomic_test_and_set(&busy, __ATOMIC_ACQUIRE)) {}
    const int64_t now = hos_now_ns();
    const int stage = oot_autoload_stage(vt);
    if (survivors_pressing) {   /* ((Survivors) the tab's run: the click that chose it (the left button is Y) is not the player's */
        const int menu_open = rx_option(1, 0);
        if (run.state == OOT_AUTOLOAD_RUNS && !hos_oot_flight_shortcut_ready() && focused_entry != 0 && stage >= run.stage_max &&
            now - run.begin_ns < OOT_AUTOLOAD_LATE_NS && now - run.seen_ns < OOT_AUTOLOAD_GAP_NS &&
            (stage == OOT_AUTOLOAD_TITLE || stage == OOT_AUTOLOAD_BOX)) {
            run.seen_ns = now;
            const int move = !menu_open && focused_entry > 0 && now - focus_tried_ns > 100000000LL;
            if (move) focus_tried_ns = now;
            __atomic_clear(&busy, __ATOMIC_RELEASE);
            return move ? 2 : 0;
        }
        press = run.state == OOT_AUTOLOAD_RUNS && oot_autoload_step(&run, stage, focused_entry, now, menu_open, hos_oot_flight_shortcut_ready(), 0);
        if (press && stage == OOT_AUTOLOAD_TITLE) __atomic_store_n(&direct_until_ns, now + 20000000000LL, __ATOMIC_RELEASE);
        if (press) hos_log("survivors: A pressed on %s", stage == OOT_AUTOLOAD_TITLE ? "the title" : stage == OOT_AUTOLOAD_FILES ? "the file select" : "the file's box");
        if (run.state == OOT_AUTOLOAD_OVER) {
            hos_log("survivors: the press-through is over, %s", why_text(run.why));
            /* (loaded or not, the survivors save stays the save's slots until the title's list shows again: a Load the player
               presses after a run that stopped short loads it too, and Back to the title gives the file its own) */
            survivors_loaded = 1, survivors_pressing = 0, over = 1;
        }
        __atomic_clear(&busy, __ATOMIC_RELEASE);
        return press;
    }
    if (run.state == OOT_AUTOLOAD_WAITS) {
        const int row = rx_option(HOS_OPT_SKIP_TITLE, -1);
        if (row == 0 || hos_bench_on()) {
            over = 1;   /* (Off, or benchmark mode: for the whole run) */
        } else if (row > 0) {
            if (stage != OOT_AUTOLOAD_TITLE) {
                hos_log("skip title: the first screen is not the title's list (vtable %#llx): left to the player", (unsigned long long)vt);
                over = 1;
            } else if (!hos_save_files_newest_here(hos_user_dir)) {
                hos_log("skip title: this file has no save yet, or another file was saved in later: the title stays");
                over = 1;
            } else {
                oot_autoload_begin(&run, now);
                hos_log("skip title: this file holds the newest save: Continue, the file it opens on, Load");
            }
        }   /* (row < 0: no renderer has answered yet; asked again at the next update) */
    }
    if (run.state == OOT_AUTOLOAD_RUNS) {
        press = oot_autoload_step(&run, stage, focused_entry, now, rx_option(1, 0), hos_oot_flight_shortcut_ready(), hos_player_input_ns());
        if (press) hos_log("skip title: A pressed on %s", stage == OOT_AUTOLOAD_TITLE ? "the title" : stage == OOT_AUTOLOAD_FILES ? "the file select" : "the file's box");
        if (run.state == OOT_AUTOLOAD_OVER) {
            hos_log("skip title: over, %s", why_text(run.why));
            over = 1;
        }
    }
    __atomic_clear(&busy, __ATOMIC_RELEASE);
    return press;
}
