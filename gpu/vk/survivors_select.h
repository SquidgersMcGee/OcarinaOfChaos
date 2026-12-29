#pragma once

typedef struct { const char *id, *name, *about, *model, *anim_file, *anim; int open; } SurvivorsChoice;
static const SurvivorsChoice survivors_characters[] = {
    {"link", "Link", "The Hero of Time. Uses every weapon found in a run.", "Player_Child", "Player_Child_04_Animation", "Wait", 1},
    {"zelda", "Zelda", "Princess of Hyrule.", "Npc_Hylia_WU_Zelda_Adult", "Npc_Hylia_WU_Zelda_Adult_Animation", "Def_Wait", 0},
    {"sheik", "Sheik", "The last of the Sheikah.", "Npc_Hylia_WU_Sheik", "Npc_Hylia_WU_Sheik_Animation", "Act_FoldArm_Wait", 0},
    {"impa", "Impa", "Guardian of the princess.", "Npc_Hylia_WU_Impa", "Npc_Hylia_WU_Impa_Animation", "Def_Detect_Wait", 0},
    {"darunia", "Darunia", "Chief of the Gorons.", "Npc_Goron_GOU_Darunia", "Npc_Goron_GOU_Darunia_Animation", "Def_Wait", 0},
    {"ganondorf", "Ganondorf", "King of the Gerudo.", "Npc_Gerudo_GEU_Ganondorf_Adult", "Enemy_DungeonBoss_Ganondorf_Animation", "Wait", 0},
    {"adult", "Adult Link", "The Hero of Time, seven years on. Swapped at the Master Sword's pedestal.", "Player_Adult", "Player_Adult_04_Animation", "Wait", 0},
};
static const SurvivorsChoice survivors_levels[] = {
    {"lostwoods", "Lost Woods", "Dark trees on every side.", 0, 0, 0, 1},
    {"deathmountain", "Death Mountain", "Rock, heat and falling boulders.", 0, 0, 0, 1},
    {"zorasdomain", "Zora's Domain", "Cold water and slippery stone.", 0, 0, 0, 1},
    {"well", "Bottom of the Well", "Dark halls full of the restless dead.", 0, 0, 0, 1},
    {"colossus", "Desert Colossus", "Sand to the horizon, and things beneath it.", 0, 0, 0, 1},
    {"hyrulefield", "Hyrule Field", "Open grass, with nowhere to hide.", 0, 0, 0, 1},
};
typedef struct { const char *name; int boss_minutes, medallions; } SurvivorsDifficultyInfo;
static const SurvivorsDifficultyInfo survivors_difficulties[] = {
    {"Normal", 10, 2},
    {"Heroic", 15, 3},
    {"Master", 20, 5},
};
enum {
    SURVIVORS_CHARACTERS = sizeof survivors_characters / sizeof *survivors_characters,
    SURVIVORS_LEVELS = sizeof survivors_levels / sizeof *survivors_levels,
    SURVIVORS_DIFFICULTIES = sizeof survivors_difficulties / sizeof *survivors_difficulties,
    SURVIVORS_ASK_STRIDE = 16,
    SURVIVORS_HUB = SURVIVORS_ASK_STRIDE - 1,   // the level number that asks for the hub (the Chamber of Sages), not a card
    SURVIVORS_ASK_DIFFICULTY = SURVIVORS_ASK_STRIDE * SURVIVORS_ASK_STRIDE,   // the ask: difficulty * this + character * stride + level
};

// beaten: a level's bits, bit n + 1 for difficulty n beaten; bit 0 set: every difficulty open (unlock_all)
static inline int survivors_difficulty_open(unsigned beaten, int difficulty) {
    return difficulty <= 0 || (beaten & 1u) || ((beaten >> difficulty) & 1u);
}

enum { SURVIVORS_SHOP_COLS = 3 };   // a shop page's cards across; rows past the window scroll (draw_survivors_levels in vk_menu.cpp)
