#include "survivors.h"
#include "../gpu/vk/survivors_select.h"

enum { OPT_BOXES = 6, OPT_SKIP_S = 60 };
enum { SET_ATTACK, SET_AIM, SET_N };
enum { DBG_GOD, DBG_CHEST, DBG_LEVEL, DBG_SKIP, DBG_PORTAL, DBG_BOXES, DBG_UNLOCK, DBG_N };

volatile int survivors_auto_attack = 1, survivors_auto_aim = 1, survivors_god;
static volatile int opt_chest, opt_level, hub_unlocked;
enum { HUB_DBG_UNLOCK, HUB_DBG_N = 1 + DBG_N };
enum { DBG_SAVED_UNLOCK = 1, DBG_SAVED_GOD = 2 };
static int dbg_loaded, dbg_saved, dbg_unlock, dbg_gen;

static int dbg_path(char *out, size_t cap) { return survivors_home(out, cap, "survivors_debug.ini"); }

static void dbg_save(void) {
    char path[MAX_PATH + 64], tmp[MAX_PATH + 80];
    if (!dbg_path(path, sizeof path)) return;
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    fprintf(f, "god=%d\nunlock_all=%d\nauto_attack=%d\nauto_aim=%d\n", survivors_god ? 1 : 0, scfg.unlock_all ? 1 : 0, survivors_auto_attack ? 1 : 0,
            survivors_auto_aim ? 1 : 0);
    const int wrote = !ferror(f);
    const int ok = !fclose(f) && wrote && MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    dbg_saved = DBG_SAVED_UNLOCK | DBG_SAVED_GOD, dbg_unlock = scfg.unlock_all, dbg_gen = scfg_gen;
    hos_log("survivors: debug: saved to %s: %s", path, ok ? "done" : "FAILED");
}

void survivors_options_save(void) { dbg_save(); }

static void dbg_load(void) {
    char path[MAX_PATH + 64], line[128];
    dbg_loaded = 1;
    if (!dbg_path(path, sizeof path)) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *v = strchr(line, '=');
        if (!v) continue;
        *v++ = 0;
        if (!strcmp(line, "god")) survivors_god = atoi(v) != 0, dbg_saved |= DBG_SAVED_GOD;
        else if (!strcmp(line, "unlock_all")) dbg_unlock = atoi(v) != 0, dbg_saved |= DBG_SAVED_UNLOCK;
        else if (!strcmp(line, "auto_attack")) survivors_auto_attack = atoi(v) != 0;
        else if (!strcmp(line, "auto_aim")) survivors_auto_aim = atoi(v) != 0;
    }
    fclose(f);
    hos_log("survivors: debug: read %s: infinite health %s, unlock all %s", path, survivors_god ? "on" : "off",
            dbg_saved & DBG_SAVED_UNLOCK ? (dbg_unlock ? "on" : "off") : "as the settings file says");
}

static void dbg_keep(void) {
    if (!dbg_loaded) dbg_load(), dbg_gen = -1;
    if (!(dbg_saved & DBG_SAVED_UNLOCK) || dbg_gen == scfg_gen) return;
    dbg_gen = scfg_gen;
    if (scfg.unlock_all != dbg_unlock) hos_log("survivors: debug: unlock all %s (survivors_debug.ini)", dbg_unlock ? "on" : "off");
    scfg.unlock_all = dbg_unlock;
}

static int hub_debug(int tab) { return tab == SURVIVORS_TAB_DEBUG && survivors_pause_hub_shown(); }

static int hub_all_beaten(void) {
    const SurvivorsProgress *p = survivors_progress();
    for (int l = 0; l < SURVIVORS_LEVELS && l < SURVIVORS_PROGRESS_LEVELS; l++)
        if (!(p->beaten[l] & 2u)) return 0;
    return 1;
}

static void hub_unlock_all(void) {
    SurvivorsProgress *p = survivors_progress();
    for (int l = 0; l < SURVIVORS_LEVELS && l < SURVIVORS_PROGRESS_LEVELS; l++) p->beaten[l] |= 2u, p->levels_open |= 1u << l;   // (beaten bit 1: Normal)
    survivors_progress_changed();
    __atomic_store_n(&hub_unlocked, 1, __ATOMIC_RELEASE);
    hos_log("survivors: debug: unlock all: every level marked won on Normal and saved: levels, sages, adult Link and the level select portal open");
}

int survivors_hub_unlock_take(void) { return __atomic_exchange_n(&hub_unlocked, 0, __ATOMIC_ACQ_REL); }

int survivors_options_rows(int tab) {
    if (hub_debug(tab)) return HUB_DBG_N;
    return tab == SURVIVORS_TAB_SETTINGS ? SET_N : tab == SURVIVORS_TAB_DEBUG ? DBG_N : 0;
}

void survivors_options_press(int tab, int row, int dir) {
    if (tab == SURVIVORS_TAB_SETTINGS) {
        volatile int *on = row == SET_ATTACK ? &survivors_auto_attack : row == SET_AIM ? &survivors_auto_aim : NULL;
        if (!on) return;
        *on = !*on;
        hos_log("survivors: options: %s %s", row == SET_ATTACK ? "auto attack" : "auto aim", *on ? "on" : "off");
        dbg_save();
        return;
    }
    if (tab != SURVIVORS_TAB_DEBUG) return;
    if (hub_debug(tab)) {
        if (row == HUB_DBG_UNLOCK) {
            if (!dir) hub_unlock_all();
            return;
        }
        row--;
        if (row != DBG_GOD && row != DBG_UNLOCK) return;
    }
    switch (row) {
    case DBG_GOD:
        survivors_god = !survivors_god;
        hos_log("survivors: debug: infinite health %s", survivors_god ? "on" : "off");
        break;
    case DBG_CHEST:
        if (!dir) __atomic_store_n(&opt_chest, 1, __ATOMIC_RELEASE), hos_log("survivors: debug: spawn a chest");
        break;
    case DBG_LEVEL:
        if (!dir) __atomic_add_fetch(&opt_level, 1, __ATOMIC_ACQ_REL), hos_log("survivors: debug: level up");
        break;
    case DBG_SKIP:
        if (!dir) survivors_waves_skip(OPT_SKIP_S), hos_log("survivors: debug: skip %d s", OPT_SKIP_S);
        break;
    case DBG_PORTAL:
        if (!dir) survivors_waves_boss_now(), hos_log("survivors: debug: boss portal");
        break;
    case DBG_BOXES:
        if (!dir) survivors_props_test_boxes(OPT_BOXES), hos_log("survivors: debug: %d test boxes", OPT_BOXES);
        break;
    case DBG_UNLOCK:
        scfg.unlock_all = !scfg.unlock_all;
        hos_log("survivors: debug: unlock all %s", scfg.unlock_all ? "on" : "off");
        break;
    }
    if (row == DBG_GOD || row == DBG_UNLOCK) dbg_save();
}

void survivors_options_text(int tab, int row, char *label, size_t ln, char *value, size_t vn) {
    static const char *const set_names[SET_N] = {"Auto Attack", "Auto Aim"};
    static const char *const dbg_names[DBG_N] = {"Infinite Health", "Spawn Chest", "Level Up", "Skip Time", "Open Boss Portal",
                                                 "Spawn Test Boxes", "Unlock All"};
    label[0] = value[0] = 0;
    const int hub = hub_debug(tab);
    if (hub) {
        if (row == HUB_DBG_UNLOCK) {
            snprintf(label, ln, "Unlock All"), snprintf(value, vn, "%s", hub_all_beaten() ? "Done" : "A");
            return;
        }
        row--;
    }
    if (tab == SURVIVORS_TAB_SETTINGS && row >= 0 && row < SET_N) {
        snprintf(label, ln, "%s", set_names[row]);
        snprintf(value, vn, "%s", (row == SET_ATTACK ? survivors_auto_attack : survivors_auto_aim) ? "On" : "Off");
    } else if (tab == SURVIVORS_TAB_DEBUG && row >= 0 && row < DBG_N) {
        snprintf(label, ln, "%s", hub && row == DBG_UNLOCK ? "Unlock All (Test)" : dbg_names[row]);
        if (hub && row != DBG_GOD && row != DBG_UNLOCK) snprintf(value, vn, "In a Level");
        else if (row == DBG_GOD) snprintf(value, vn, "%s", survivors_god ? "On" : "Off");
        else if (row == DBG_UNLOCK) snprintf(value, vn, "%s", scfg.unlock_all ? "On" : "Off");
        else if (row == DBG_SKIP) snprintf(value, vn, "+%d:%02d", OPT_SKIP_S / 60, OPT_SKIP_S % 60);
        else snprintf(value, vn, "A");
    }
}

void survivors_options_tick(Ctx *c, int64_t now) {
    (void)now;
    dbg_keep();
    if (!topdown_field || survivors_hub_live || !hos_survivors_arena()) {
        __atomic_store_n(&opt_chest, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&opt_level, 0, __ATOMIC_RELEASE);
        return;
    }
    if (__atomic_exchange_n(&opt_chest, 0, __ATOMIC_ACQ_REL)) {
        const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
        float pos[3] = {link[0] + (float)(3 * topdown_face[0]), link[1], link[2] + (float)(3 * topdown_face[1])};
        survivors_ground_place(link, pos, 0.0f);
        survivors_chest_spawn(pos);
    }
    for (int n = __atomic_exchange_n(&opt_level, 0, __ATOMIC_ACQ_REL); n > 0; n--) survivors_xp_level_up(hos_now_ns());
}
