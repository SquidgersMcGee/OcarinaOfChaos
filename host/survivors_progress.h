#pragma once

enum { SURVIVORS_FEAT_ICE_ARROWS = 1, SURVIVORS_FEAT_TOKEN = 2 };   // adult Link won Zora's Domain; a token was picked up
enum { SURVIVORS_MEDALLIONS = 6, SURVIVORS_UPGRADES = 96, SURVIVORS_PROGRESS_LEVELS = 6, SURVIVORS_PROGRESS_EXTRA = 2048, SURVIVORS_PROGRESS_CHARACTERS = 7 };
enum { SURVIVORS_PROGRESS_DIFFICULTIES = 3 };

typedef struct { int best, longest, runs, won; } SurvivorsLevelStats;   // seconds, seconds, counts; best only when won > 0

typedef struct {
    int tokens;
    int medallions[SURVIVORS_MEDALLIONS];   // Forest, Fire, Water, Shadow, Spirit, Light
    int upgrades[SURVIVORS_PROGRESS_CHARACTERS][SURVIVORS_UPGRADES];   // rank of each upgrade, per character in survivors_characters[] order
    unsigned levels_open;                   // one bit per level, survivors_levels[] order
    unsigned beaten[SURVIVORS_PROGRESS_LEVELS];   // bit 1 Normal, bit 2 Heroic, bit 3 Master beaten
    unsigned characters;                    // one bit per character, survivors_characters[] order
    unsigned feats;                         // SURVIVORS_FEAT_* bits
    unsigned boss_hearts;                   // one bit per boss room whose heart was taken, sv_arenas order: +1 heart each
    SurvivorsLevelStats stats[SURVIVORS_PROGRESS_LEVELS][SURVIVORS_PROGRESS_DIFFICULTIES];   // survivors_levels[], survivors_difficulties[] order
    char extra[SURVIVORS_PROGRESS_EXTRA];   // lines this build does not know, written back as they were
} SurvivorsProgress;

int survivors_progress_load(const char *dir, SurvivorsProgress *p);
int survivors_progress_save(const char *dir, const SurvivorsProgress *p);

void survivors_progress_use(const char *dir);
SurvivorsProgress *survivors_progress(void);
void survivors_progress_changed(void);
