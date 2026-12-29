#include "survivors_progress.h"
#include "../gpu/vk/survivors_select.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void hos_log(const char *fmt, ...) { (void)fmt; }

static int failed;
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL: %s\n", what); failed = 1; } } while (0)

static void path_in(const char *dir, const char *name, char *out, size_t cap) { snprintf(out, cap, "%s/%s", dir, name); }

static void write_file(const char *dir, const char *name, const char *text) {
    char p[1024];
    path_in(dir, name, p, sizeof p);
    FILE *f = fopen(p, "wb");
    fputs(text, f);
    fclose(f);
}

static int file_has(const char *dir, const char *name, const char *line) {
    char p[1024], b[8192];
    path_in(dir, name, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    const size_t n = fread(b, 1, sizeof b - 1, f);
    fclose(f);
    b[n] = 0;
    return strstr(b, line) != NULL;
}

static void no_file_is_a_new_start(const char *dir) {
    SurvivorsProgress p;
    memset(&p, 0x5a, sizeof p);
    CHECK(survivors_progress_load(dir, &p) == 0, "a missing file reads as found");
    CHECK(p.tokens == 0 && p.medallions[0] == 0 && p.medallions[5] == 0 && p.upgrades[0][63] == 0 && p.upgrades[1][63] == 0 && p.beaten[5] == 0 && p.characters == 0,
          "a missing file does not start from zeros");
    CHECK(p.levels_open == 1, "a missing file does not open Lost Woods alone");
}

static void saved_reads_back_the_same(const char *dir) {
    SurvivorsProgress a, b;
    memset(&a, 0, sizeof a);
    a.tokens = 1234, a.medallions[0] = 3, a.medallions[5] = 7, a.upgrades[0][0] = 1, a.upgrades[0][63] = 3;
    a.levels_open = 0x13, a.beaten[0] = 0x5, a.beaten[5] = 0xf, a.characters = 0x21;
    CHECK(survivors_progress_save(dir, &a) == 1, "the save failed");
    CHECK(survivors_progress_load(dir, &b) == 1, "the saved file does not read");
    CHECK(b.tokens == 1234 && b.medallions[0] == 3 && b.medallions[5] == 7 && b.upgrades[0][0] == 1 && b.upgrades[0][63] == 3,
          "tokens, medallions or upgrades differ after a save");
    CHECK(b.levels_open == 0x13 && b.beaten[0] == 0x5 && b.beaten[5] == 0xf && b.characters == 0x21, "levels, wins or characters differ after a save");
    CHECK(file_has(dir, "survivors_progress.ini", "medallion.forest=3") && file_has(dir, "survivors_progress.ini", "beaten.hyrulefield=15"),
          "the file is not written with named keys");
}

static void a_second_character_keeps_its_own_ranks(const char *dir) {
    SurvivorsProgress a, b;
    char key[64];
    memset(&a, 0, sizeof a);
    a.upgrades[0][20] = 2, a.upgrades[1][20] = 1, a.upgrades[1][70] = 3;
    CHECK(survivors_progress_save(dir, &a) == 1, "the save failed");
    CHECK(survivors_progress_load(dir, &b) == 1, "the saved file does not read");
    CHECK(b.upgrades[0][20] == 2 && b.upgrades[0][70] == 0, "the first character's ranks changed by a second character's");
    CHECK(b.upgrades[1][20] == 1 && b.upgrades[1][70] == 3, "the second character's ranks differ after a save");
    CHECK(file_has(dir, "survivors_progress.ini", "upgrade.20=2\n"), "the first character's key is not upgrade.<n>");
    snprintf(key, sizeof key, "upgrade.%s.70=3\n", survivors_characters[1].id);
    CHECK(file_has(dir, "survivors_progress.ini", key), "the second character's key is not upgrade.<id>.<n>");
    write_file(dir, "survivors_progress.ini", "upgrade.5=4\nupgrade.nobody.5=9\n");
    CHECK(survivors_progress_load(dir, &b) == 1 && b.upgrades[0][5] == 4 && b.upgrades[1][5] == 0, "an old file does not load as the first character's");
}

static void level_stats_read_back(const char *dir) {
    SurvivorsProgress a, b;
    char key[96];
    memset(&a, 0, sizeof a);
    a.stats[0][0] = (SurvivorsLevelStats){754, 900, 7, 2};
    a.stats[5][2] = (SurvivorsLevelStats){0, 490, 3, 0};
    CHECK(survivors_progress_save(dir, &a) == 1, "the save failed");
    CHECK(survivors_progress_load(dir, &b) == 1, "the saved file does not read");
    CHECK(b.stats[0][0].best == 754 && b.stats[0][0].longest == 900 && b.stats[0][0].runs == 7 && b.stats[0][0].won == 2,
          "a level's stats differ after a save");
    CHECK(b.stats[5][2].best == 0 && b.stats[5][2].longest == 490 && b.stats[5][2].runs == 3 && b.stats[5][2].won == 0 && b.stats[1][1].runs == 0,
          "another level's or difficulty's stats differ after a save");
    snprintf(key, sizeof key, "best.%s.0=754\n", survivors_levels[0].id);
    CHECK(file_has(dir, "survivors_progress.ini", key), "the best time's key is not best.<level id>.<difficulty>");
    snprintf(key, sizeof key, "best.%s.2=", survivors_levels[5].id);
    CHECK(!file_has(dir, "survivors_progress.ini", key), "a best time is written with no win");
    write_file(dir, "survivors_progress.ini", "tokens=4\nbest.nowhere.0=5\nruns.lostwoods.9=2\n");
    CHECK(survivors_progress_load(dir, &b) == 1 && b.tokens == 4 && b.stats[0][0].runs == 0 && b.stats[0][0].won == 0,
          "an old file or an unknown stat does not load as no stat");
    CHECK(survivors_progress_save(dir, &b) == 1 && file_has(dir, "survivors_progress.ini", "best.nowhere.0=5") &&
          file_has(dir, "survivors_progress.ini", "runs.lostwoods.9=2"), "an unknown stat line is lost on the next save");
}

static void unknown_lines_stay(const char *dir) {
    SurvivorsProgress p;
    write_file(dir, "survivors_progress.ini", "tokens=5\nfoo=3\n");
    CHECK(survivors_progress_load(dir, &p) == 1 && p.tokens == 5, "a file with an unknown line does not read");
    CHECK(survivors_progress_save(dir, &p) == 1, "the save failed");
    CHECK(file_has(dir, "survivors_progress.ini", "foo=3"), "an unknown line is lost on the next save");
}

static void a_stray_tmp_is_ignored(const char *dir) {
    SurvivorsProgress p;
    write_file(dir, "survivors_progress.ini", "tokens=9\n");
    write_file(dir, "survivors_progress.ini.tmp", "tokens=777\ngarbage");
    CHECK(survivors_progress_load(dir, &p) == 1 && p.tokens == 9, "a leftover .tmp changes what is read");
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    no_file_is_a_new_start(argv[1]);
    saved_reads_back_the_same(argv[1]);
    a_second_character_keeps_its_own_ranks(argv[1]);
    level_stats_read_back(argv[1]);
    unknown_lines_stay(argv[1]);
    a_stray_tmp_is_ignored(argv[1]);
    if (!failed) printf("survivors progress: all passed\n");
    return failed;
}
