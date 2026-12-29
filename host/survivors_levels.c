#include "survivors.h"
#include "../gpu/vk/survivors_select.h"

enum { LEVEL_PATH = MAX_PATH + 160 };
static char run_dir[LEVEL_PATH];
static volatile int live, character, hub_run, level_now = -1, adult_save;

int survivors_level_live(void) { return __atomic_load_n(&live, __ATOMIC_ACQUIRE); }
int survivors_level_hub(void) { return survivors_level_live() && __atomic_load_n(&hub_run, __ATOMIC_ACQUIRE); }
int survivors_character(void) { return __atomic_load_n(&character, __ATOMIC_ACQUIRE); }
int survivors_character_adult(int who) { return who >= 0 && who < SURVIVORS_CHARACTERS && !strcmp(survivors_characters[who].id, "adult"); }
int survivors_level_adult_save(void) { return __atomic_load_n(&adult_save, __ATOMIC_ACQUIRE); }
int survivors_adult(void) { return survivors_character_adult(survivors_character()); }
int survivors_age_ok(int age) { return age == SV_AGE_BOTH || (age == SV_AGE_ADULT) == survivors_adult(); }
int survivors_feat_ice_arrows(void) { return (survivors_progress()->feats & SURVIVORS_FEAT_ICE_ARROWS) != 0; }

#define NOTE_NS 8000000000LL
static volatile int64_t note_at;   // the hub's first frame after a feat was earned; 0 none waiting
static volatile int note_waiting;

void survivors_feat_note(MkwVkSurvivors *f, int64_t now) {
    if (__atomic_load_n(&note_waiting, __ATOMIC_ACQUIRE)) {
        __atomic_store_n(&note_at, now, __ATOMIC_RELEASE);
        __atomic_store_n(&note_waiting, 0, __ATOMIC_RELEASE);
    }
    const int64_t at = __atomic_load_n(&note_at, __ATOMIC_ACQUIRE);
    if (!at || now - at >= NOTE_NS) return;
    snprintf(f->hub_note, sizeof f->hub_note, "Ice Arrows unlocked for adult Link");
    const double t = (now - at) * 1e-9, left = NOTE_NS * 1e-9 - t;
    f->hub_note_alpha = (float)fmin(1.0, fmin(t / 0.4, left / 0.8));
}

void survivors_character_set(int who) {
    if (who < 0 || who >= SURVIVORS_CHARACTERS) return;
    __atomic_store_n(&character, who, __ATOMIC_RELEASE);
    hos_log("survivors: character set to %s", survivors_characters[who].id);
}

// TRIFORCE_SURVIVORS_ANYWHERE=1: test runs play Survivors on any save
int survivors_playing(void) {
    static volatile int anywhere = -1;
    if (anywhere < 0) {
        const char *e = getenv("TRIFORCE_SURVIVORS_ANYWHERE");
        anywhere = e && !strcmp(e, "1");
    }
    return anywhere || survivors_level_live();
}

static int template_slot(const char *saves, const char *id, char *out, size_t cap) {
    char pat[LEVEL_PATH];
    WIN32_FIND_DATAA fd;
    if (snprintf(pat, sizeof pat, "%s\\%s\\save\\*", saves, id) >= (int)sizeof pat) return 0;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int found = 0;
    do {
        if (fd.cFileName[0] == '.' || strlen(fd.cFileName) > 40) continue;
        if (snprintf(pat, sizeof pat, "%s\\%s\\save\\%s\\slot_00\\caption.sav", saves, id, fd.cFileName) >= (int)sizeof pat) continue;
        if (GetFileAttributesA(pat) == INVALID_FILE_ATTRIBUTES) continue;
        found = snprintf(out, cap, "%s\\%s\\save\\%s\\slot_00", saves, id, fd.cFileName) < (int)cap;
    } while (!found && FindNextFileA(h, &fd));
    FindClose(h);
    return found;
}

static int copy_slot(const char *from, const char *to) {
    char pat[LEVEL_PATH + 8], a[LEVEL_PATH + MAX_PATH], b[LEVEL_PATH + MAX_PATH];
    WIN32_FIND_DATAA fd;
    snprintf(pat, sizeof pat, "%s\\*", to);
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            snprintf(b, sizeof b, "%s\\%s", to, fd.cFileName);
            if (!DeleteFileA(b)) {
                FindClose(h);
                return 0;
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    snprintf(pat, sizeof pat, "%s\\*", from);
    h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int ok = 1;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        snprintf(a, sizeof a, "%s\\%s", from, fd.cFileName);
        snprintf(b, sizeof b, "%s\\%s", to, fd.cFileName);
        ok = CopyFileA(a, b, FALSE);
    } while (ok && FindNextFileA(h, &fd));
    FindClose(h);
    return ok;
}

static char again_from[LEVEL_PATH], again_to[LEVEL_PATH + 16];   // (the level playing: its save and the run's copy)

// survivors_death.c, Link died: the run's copy made the level's own save again, so a Continue loads the level's start
int survivors_level_again(void) {
    if (!survivors_level_live() || !again_from[0]) return 0;
    const int ok = copy_slot(again_from, again_to);
    hos_log("survivors: death: the level's save %s copied again to %s: %s", again_from, again_to, ok ? "done" : "FAILED");
    return ok;
}

static void beaten_send(void) {
    void rx_option_set(int id, int value);
    const SurvivorsProgress *p = survivors_progress();
    int bits = 0;
    for (int l = 0; l < SURVIVORS_LEVELS && l < SURVIVORS_PROGRESS_LEVELS; l++) bits |= (int)((p->beaten[l] | (scfg.unlock_all ? 1u : 0u)) & 15u) << (4 * l);
    rx_option_set(HOS_OPT_SURVIVORS_BEATEN, bits);
}

// choice: difficulty * SURVIVORS_ASK_DIFFICULTY + character * SURVIVORS_ASK_STRIDE + level; the level's save is copied, so the original stays the same
int survivors_level_start(const char *base, int choice) {
    char from[LEVEL_PATH], to[LEVEL_PATH + 16], account[LEVEL_PATH + 16];
    // TEMP (larva test): TRIFORCE_SURVIVORS_DIRECT=1 makes the Survivors tab load the first level from the title, no hub
    const int direct = choice >= 0 && choice % SURVIVORS_ASK_STRIDE == SURVIVORS_HUB && getenv("TRIFORCE_SURVIVORS_DIRECT");
    const int level = direct ? 0 : choice % SURVIVORS_ASK_STRIDE;
    int who = choice / SURVIVORS_ASK_STRIDE % SURVIVORS_ASK_STRIDE;
    const int difficulty = choice / SURVIVORS_ASK_DIFFICULTY;
    const int hub = level == SURVIVORS_HUB;   // (the Survivors tab opened: the Chamber of Sages, survivors_hub.c)
    if (choice < 0 || (level >= SURVIVORS_LEVELS && !hub) || who >= SURVIVORS_CHARACTERS || difficulty >= SURVIVORS_DIFFICULTIES) return 0;
    const int kept = survivors_character();
    // the menu's Level Select offers only open characters (vk_menu.cpp): one set at the pedestal (open 0) stays for a level chosen in the hub
    if (!hub && survivors_level_hub() && kept != who && kept >= 0 && kept < SURVIVORS_CHARACTERS && !survivors_characters[kept].open) who = kept;
    (void)base;
    char home[LEVEL_PATH], saves[LEVEL_PATH];
    if (!survivors_home(home, sizeof home, NULL) || !survivors_home(saves, sizeof saves, "saves")) return 0;
    survivors_progress_use(home);
    beaten_send();
    survivors_stats_send();
    // the hub's own save (its map written as SageRoom: triforce-tools\save_tools\make_chamber_save.sh, saved in the game there); none: the first level's,
    // and survivors_hub_tick sends Link on to the Chamber once he is in play
    const char *id = hub ? "chamber" : survivors_levels[level].id;
    int adult = 0;
    if (survivors_character_adult(who)) {
        char adult_id[64];
        snprintf(adult_id, sizeof adult_id, "%s-adult", id);
        adult = template_slot(saves, adult_id, from, sizeof from);
        if (!adult) hos_log("survivors: level: no adult save for %s, the child save is used", id);
    }
    if (!adult && !template_slot(saves, id, from, sizeof from) && !(hub && template_slot(saves, id = survivors_levels[0].id, from, sizeof from))) {
        hos_log("survivors: level %s: no save in %s\\%s", id, saves, id);
        return 0;
    }
    if (snprintf(run_dir, sizeof run_dir, "%s\\run", saves) >= (int)sizeof run_dir) return 0;
    snprintf(to, sizeof to, "%s\\slot_00", run_dir);
    snprintf(account, sizeof account, "%s\\account.sav", run_dir);
    CreateDirectoryA(run_dir, NULL);
    CreateDirectoryA(to, NULL);
    DeleteFileA(account);
    if (!copy_slot(from, to)) {
        hos_log("survivors: level %s: %s could not be copied to %s", id, from, to);
        return 0;
    }
    snprintf(again_from, sizeof again_from, "%s", from), snprintf(again_to, sizeof again_to, "%s", to);
    __atomic_store_n(&character, who, __ATOMIC_RELEASE);
    __atomic_store_n(&adult_save, adult, __ATOMIC_RELEASE);
    survivors_difficulty_set(hub ? 0 : difficulty);
    __atomic_store_n(&hub_run, hub, __ATOMIC_RELEASE);
    __atomic_store_n(&level_now, hub ? -1 : level, __ATOMIC_RELEASE);
    __atomic_store_n(&live, 1, __ATOMIC_RELEASE);
    {   // a custom level on this zone (the menu's Custom Level or Level Editor): its files over the zone's (survivors_custom.c)
        void survivors_custom_start(int level, int hub);
        survivors_custom_start(level, hub);
    }
    if (!hub && survivors_third_person) {
        survivors_third_person = 0;
        __atomic_fetch_add(&survivors_view_gen, 1, __ATOMIC_ACQ_REL);
        hos_log("survivors: view top-down (a level starts)");
    }
    hos_log("survivors: level %s, character %s: plays a copy of %s%s in %s", hub ? "chamber (the hub)" : id, survivors_characters[who].id, from,
            adult ? " (the adult save)" : "", to);
    survivors_stats_begin(hub ? -1 : level, difficulty);
    return 1;
}

int survivors_level_open(int level) {
    if (level < 0 || level >= SURVIVORS_LEVELS || level > SURVIVORS_PROGRESS_LEVELS) return 0;
    return level == 0 || scfg.unlock_all || survivors_progress()->beaten[level - 1] != 0;
}

void survivors_level_won(void) {
    const SurvivorsDifficulty d = survivors_difficulty();
    const unsigned bit = 1u << (d.index + 1);   // (beaten: bit 1 Normal, 2 Heroic, 3 Master)
    const int level = __atomic_load_n(&level_now, __ATOMIC_ACQUIRE);
    if (level < 0 || level >= SURVIVORS_LEVELS || level >= SURVIVORS_PROGRESS_LEVELS) return;
    SurvivorsProgress *p = survivors_progress();
    static const int medallion[SURVIVORS_LEVELS] = {0, 1, 2, 3, 4, 5};   // survivors_levels[] order to Forest, Fire, Water, Shadow, Spirit, Light
    static const char *const medallion_name[SURVIVORS_MEDALLIONS] = {"Forest", "Fire", "Water", "Shadow", "Spirit", "Light"};
    const int first = !(p->beaten[level] & bit), earned = d.medallions_for_win + first;
    p->beaten[level] |= bit;
    p->medallions[medallion[level]] += earned;
    if (survivors_adult() && !strcmp(survivors_levels[level].id, "zorasdomain") && !(p->feats & SURVIVORS_FEAT_ICE_ARROWS)) {
        p->feats |= SURVIVORS_FEAT_ICE_ARROWS;
        __atomic_store_n(&note_waiting, 1, __ATOMIC_RELEASE);
        hos_log("survivors: feat: adult Link won Zora's Domain: Ice Arrows unlocked");
    }
    survivors_progress_changed();
    beaten_send();
    survivors_stats_end(1);
    hos_log("survivors: progress: %s won on %s%s: +%d %s medallions, %d held", survivors_levels[level].id, d.name,
            first ? " for the first time" : "", earned, medallion_name[medallion[level]], p->medallions[medallion[level]]);
}

int survivors_chamber_choice(void) { return survivors_character() * SURVIVORS_ASK_STRIDE + SURVIVORS_HUB; }

void survivors_level_end(void) {
    const int was_hub = __atomic_load_n(&hub_run, __ATOMIC_ACQUIRE);
    survivors_hub_live = 0;
    if (__atomic_exchange_n(&live, 0, __ATOMIC_ACQ_REL)) {
        if (!was_hub) {
            hos_log("survivors: back at the title from a level: the Chamber of Sages loads");
            survivors_chamber_ask(0, "quit");
            return;
        }
        void rx_option_set(int id, int value);
        hos_log("survivors: back at the title: the normal saves are used again; the menu opens the Level Select");
        rx_option_set(HOS_OPT_SURVIVORS_BACK, 1);   // (Quit at the game over, or back to the title: the Survivors tab's Level Select)
    }
}

// rest: a path under the save mount; path: its normal host path, replaced while a level plays
int survivors_save_path(const char *rest, char *path, size_t cap) {
    if (!survivors_level_live()) return 1;
    if (!strncmp(rest, "slot_", 5) && (rest[5] == '-' || rest[5] >= '0') && rest[5] <= '9' && rest[6] >= '0' && rest[6] <= '9' && (!rest[7] || rest[7] == '/'))
        return (size_t)snprintf(path, cap, "%s\\slot_00%s", run_dir, rest + 7) < cap;
    if (!strcmp(rest, "account.sav")) {
        char own[LEVEL_PATH + 16];
        snprintf(own, sizeof own, "%s\\account.sav", run_dir);
        if (GetFileAttributesA(own) == INVALID_FILE_ATTRIBUTES) CopyFileA(path, own, TRUE);
        return (size_t)snprintf(path, cap, "%s", own) < cap;
    }
    return 1;
}

static char list_skip_path[LEVEL_PATH + 32];

// the copy of the player's own Sequence file has one changed plug: its "no save" way goes to its success exit
static void skip_lists_make(const char *romfs) {
    enum { SIZE = 9405, PLUG = 0x908 };
    static unsigned char b[SIZE + 1];
    char from[LEVEL_PATH + 64], to[LEVEL_PATH + 32];
    snprintf(from, sizeof from, "%s\\Sequence\\ConfirmationLoad.module.ainb", romfs);
    FILE *f = fopen(from, "rb");
    if (!f) return;
    const size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    if (n != SIZE || b[PLUG] != 10 || b[0xb3c] != 5) {
        hos_log("survivors: ConfirmationLoad.module differs: the file select stays");
        return;
    }
    b[PLUG] = 5;
    if (!survivors_home(to, sizeof to, "saves\\run")) return;
    CreateDirectoryA(to, NULL);
    if (!survivors_home(to, sizeof to, "saves\\run\\direct.ainb")) return;
    f = fopen(to, "wb");
    if (!f) return;
    const int ok = fwrite(b, 1, n, f) == n;
    if (fclose(f) || !ok) return;
    snprintf(list_skip_path, sizeof list_skip_path, "%s", to);
}

static char hub_load_path[LEVEL_PATH + 32];
static volatile int hub_load_opened;
#define HUB_LOAD_FILE "Sequence/ChangeBancOnMain.module.ainb"
int survivors_hub_load_served(void) { return __atomic_load_n(&hub_load_opened, __ATOMIC_ACQUIRE); }

// the menu's Load script, named as the module Main.module has on its BancChange plug (which the game never picks)
static void hub_load_make(const char *romfs) {
    enum { SIZE = 7076, TRANSITIONS = 0x592, IDS = 0x1620, NAME = 0x1638, COMMAND = 0x1662 };
    static const unsigned char ids[8] = {0x89, 0xe9, 0xa7, 0x52, 0x70, 0x53, 0xcb, 0x3a}, main_ids[8] = {0x2e, 0x0f, 0x85, 0x4c};
    static const char name[] = "_LocalModule_bde133631675.module", main_name[sizeof name] = "ChangeBancOnMain.module";
    static const char command[] = "Start", main_command[sizeof command] = "Root";
    static unsigned char b[SIZE + 1];
    char from[LEVEL_PATH + 64], to[LEVEL_PATH + 32];
    snprintf(from, sizeof from, "%s\\Sequence\\_LocalModule_bde133631675.module.ainb", romfs);
    FILE *f = fopen(from, "rb");
    if (!f) return;
    const size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    if (n != SIZE || b[TRANSITIONS] != 1 || b[TRANSITIONS + 1] != 4 || memcmp(b + IDS, ids, sizeof ids) || memcmp(b + NAME, name, sizeof name) ||
        memcmp(b + COMMAND, command, sizeof command)) {
        hos_log("survivors: hub: the menu's Load script differs: the stone can NOT load a level");
        return;
    }
    b[TRANSITIONS] = 0;
    memcpy(b + IDS, main_ids, sizeof main_ids);
    memcpy(b + NAME, main_name, sizeof main_name);
    memcpy(b + COMMAND, main_command, sizeof main_command);
    if (!survivors_home(to, sizeof to, "saves\\run")) return;
    CreateDirectoryA(to, NULL);
    if (!survivors_home(to, sizeof to, "saves\\run\\hubload.ainb")) return;
    f = fopen(to, "wb");
    if (!f) return;
    const int ok = fwrite(b, 1, n, f) == n;
    if (fclose(f) || !ok) return;
    snprintf(hub_load_path, sizeof hub_load_path, "%s", to);
}

// mods.c hos_mods_table_size: the size table's figure is for the game's own, smaller file
uint64_t survivors_table_size(uint64_t size, const char *rel) {
    enum { LOAD_BYTES = 8192 };   // (the table's figure for the menu's Load script is 7480)
    if (_stricmp(rel, HUB_LOAD_FILE) || (uint32_t)size >= LOAD_BYTES) return size;
    hos_log("survivors: hub: %s gets %d bytes to load in (the size table's %u)", rel, LOAD_BYTES, (unsigned)size);
    return LOAD_BYTES;
}

int survivors_romfs(const char *rest, char *out, size_t cap) {
    extern const char *hos_romfs_dir, *hos_user_dir;
    if (!hos_romfs_dir || !hos_user_dir) return 0;
    if (!_stricmp(rest, HUB_LOAD_FILE)) {
        if (!hub_load_path[0]) hub_load_make(hos_romfs_dir);
        if (!hub_load_path[0] || (size_t)snprintf(out, cap, "%s", hub_load_path) >= cap) return 0;
        if (!__atomic_exchange_n(&hub_load_opened, 1, __ATOMIC_ACQ_REL)) hos_log("survivors: hub: the menu's Load script is served");
        return 1;
    }
    {   /* TEMP (Survivors larva test, 2026-12-05): the tiled map's nav mesh (the old map's, under the new floor) hidden or
           swapped (settings navmesh_hide: "none", or a map whose mesh is served). Remove after */
        static const char pre[] = "Phive/NavMesh/", post[] = ".Nin_Ounce_NVN2.bphnm.zs";
        const size_t np = sizeof pre - 1, nq = sizeof post - 1, n = strlen(rest);
        if (scfg.navmesh_hide[0] && scfg.scroll_map[0] && survivors_playing() && n > np + nq && !_strnicmp(rest, pre, np) &&
            !_stricmp(rest + n - nq, post) && !_strnicmp(rest + np, scfg.scroll_map, strlen(scfg.scroll_map))) {
            const int none = !_stricmp(scfg.navmesh_hide, "none");
            const int r = none ? snprintf(out, cap, "%s/%s__hidden_by_survivors", hos_romfs_dir, rest)
                               : snprintf(out, cap, "%s/%s%s%s", hos_romfs_dir, pre, scfg.navmesh_hide, post);
            hos_log("survivors: TEMP: nav mesh %s %s", rest, none ? "hidden (not found)" : "swapped for");
            if (!none) hos_log("survivors: TEMP:   %s", out);
            return r > 0 && (size_t)r < cap;
        }
    }
    if (_stricmp(rest, "Sequence/ConfirmationLoad.module.ainb")) return 0;
    if (!list_skip_path[0]) skip_lists_make(hos_romfs_dir);
    if (!list_skip_path[0]) return 0;
    hos_log("survivors: the direct load file is served");
    return (size_t)snprintf(out, cap, "%s", list_skip_path) < cap;
}
