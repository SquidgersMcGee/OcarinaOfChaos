#include "survivors_progress.h"
#include "../gpu/vk/survivors_select.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

void hos_log(const char *fmt, ...);

#define PROGRESS_FILE "survivors_progress.ini"

_Static_assert(SURVIVORS_CHARACTERS <= SURVIVORS_PROGRESS_CHARACTERS, "survivors_progress.h: raise SURVIVORS_PROGRESS_CHARACTERS");
_Static_assert(SURVIVORS_DIFFICULTIES <= SURVIVORS_PROGRESS_DIFFICULTIES, "survivors_progress.h: raise SURVIVORS_PROGRESS_DIFFICULTIES");

static const char *const medallion_keys[SURVIVORS_MEDALLIONS] = {"forest", "fire", "water", "shadow", "spirit", "light"};
static const char *const stat_keys[4] = {"best", "longest", "runs", "won"};   // SurvivorsLevelStats' fields in order

static int *stat_field(SurvivorsLevelStats *s, int k) { return k == 0 ? &s->best : k == 1 ? &s->longest : k == 2 ? &s->runs : &s->won; }

static int take_stat(SurvivorsProgress *p, const char *key, long v) {
    for (int k = 0; k < 4; k++) {
        const size_t kn = strlen(stat_keys[k]);
        if (strncmp(key, stat_keys[k], kn) || key[kn] != '.') continue;
        const char *rest = key + kn + 1;
        for (int l = 0; l < SURVIVORS_LEVELS && l < SURVIVORS_PROGRESS_LEVELS; l++) {
            const size_t len = strlen(survivors_levels[l].id);
            if (strncmp(rest, survivors_levels[l].id, len) || rest[len] != '.') continue;
            char *end;
            const long d = strtol(rest + len + 1, &end, 10);
            if (*end || end == rest + len + 1 || d < 0 || d >= SURVIVORS_DIFFICULTIES) return 0;
            return *stat_field(&p->stats[l][d], k) = (int)v, 1;
        }
    }
    return 0;
}

static void file_path(const char *dir, const char *name, char *out, size_t cap) { snprintf(out, cap, "%s/%s", dir, name); }

static void fresh(SurvivorsProgress *p) {
    memset(p, 0, sizeof *p);
    p->levels_open = 1;
}

static int take(SurvivorsProgress *p, const char *key, long v) {
    if (!strcmp(key, "tokens")) return p->tokens = (int)v, 1;
    if (!strcmp(key, "levels_open")) return p->levels_open = (unsigned)v, 1;
    if (!strcmp(key, "characters")) return p->characters = (unsigned)v, 1;
    if (!strcmp(key, "feats")) return p->feats = (unsigned)v, 1;
    if (!strcmp(key, "boss_hearts")) return p->boss_hearts = (unsigned)v, 1;
    if (!strncmp(key, "medallion.", 10))
        for (int i = 0; i < SURVIVORS_MEDALLIONS; i++)
            if (!strcmp(key + 10, medallion_keys[i])) return p->medallions[i] = (int)v, 1;
    if (!strncmp(key, "beaten.", 7))
        for (int i = 0; i < SURVIVORS_LEVELS && i < SURVIVORS_PROGRESS_LEVELS; i++)
            if (!strcmp(key + 7, survivors_levels[i].id)) return p->beaten[i] = (unsigned)v, 1;
    if (!strncmp(key, "upgrade.", 8)) {
        const char *rest = key + 8;
        int who = 0;
        for (int c = 1; c < SURVIVORS_CHARACTERS; c++) {
            const size_t len = strlen(survivors_characters[c].id);
            if (!strncmp(rest, survivors_characters[c].id, len) && rest[len] == '.') {
                who = c, rest += len + 1;
                break;
            }
        }
        char *end;
        const long n = strtol(rest, &end, 10);
        if (!*end && end != rest && n >= 0 && n < SURVIVORS_UPGRADES) return p->upgrades[who][n] = (int)v, 1;
    }
    return take_stat(p, key, v);
}

int survivors_progress_load(const char *dir, SurvivorsProgress *p) {
    char path[1024], line[256];
    fresh(p);
    file_path(dir, PROGRESS_FILE, path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t kept = 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *eq = strchr(line, '=');
        if (!line[0]) continue;
        if (eq) {
            *eq = 0;
            char *end;
            const long v = strtol(eq + 1, &end, 10);
            const int known = !*end && end != eq + 1 && take(p, line, v);
            *eq = '=';
            if (known) continue;
        }
        const size_t n = strlen(line);
        if (kept + n + 2 <= sizeof p->extra) memcpy(p->extra + kept, line, n), kept += n, p->extra[kept++] = '\n', p->extra[kept] = 0;
    }
    fclose(f);
    return 1;
}

int survivors_progress_save(const char *dir, const SurvivorsProgress *p) {
    char path[1024], tmp[1040];
    file_path(dir, PROGRESS_FILE, path, sizeof path);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    fprintf(f, "tokens=%d\n", p->tokens);
    for (int i = 0; i < SURVIVORS_MEDALLIONS; i++) fprintf(f, "medallion.%s=%d\n", medallion_keys[i], p->medallions[i]);
    for (int c = 0; c < SURVIVORS_CHARACTERS; c++)
        for (int i = 0; i < SURVIVORS_UPGRADES; i++) {
            if (!p->upgrades[c][i]) continue;
            if (c) fprintf(f, "upgrade.%s.%d=%d\n", survivors_characters[c].id, i, p->upgrades[c][i]);
            else fprintf(f, "upgrade.%d=%d\n", i, p->upgrades[c][i]);
        }
    fprintf(f, "levels_open=%u\n", p->levels_open);
    for (int i = 0; i < SURVIVORS_LEVELS && i < SURVIVORS_PROGRESS_LEVELS; i++) fprintf(f, "beaten.%s=%u\n", survivors_levels[i].id, p->beaten[i]);
    fprintf(f, "characters=%u\n", p->characters);
    fprintf(f, "feats=%u\n", p->feats);
    if (p->boss_hearts) fprintf(f, "boss_hearts=%u\n", p->boss_hearts);
    for (int l = 0; l < SURVIVORS_LEVELS && l < SURVIVORS_PROGRESS_LEVELS; l++)
        for (int d = 0; d < SURVIVORS_DIFFICULTIES; d++)
            for (int k = 0; k < 4; k++) {
                SurvivorsLevelStats s = p->stats[l][d];
                const int v = *stat_field(&s, k);
                if (k == 0 ? s.won != 0 : v != 0) fprintf(f, "%s.%s.%d=%d\n", stat_keys[k], survivors_levels[l].id, d, v);
            }
    fputs(p->extra, f);
    const int wrote = !ferror(f);
    if (fclose(f) || !wrote) return 0;
#ifdef _WIN32
    return MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return rename(tmp, path) == 0;
#endif
}

static SurvivorsProgress live;
static char live_dir[1024];

void survivors_progress_use(const char *dir) {
    if (live_dir[0]) return;
    snprintf(live_dir, sizeof live_dir, "%s", dir);
    const int found = survivors_progress_load(live_dir, &live);
    hos_log("survivors: progress: %s in %s (tokens %d)", found ? "loaded" : "no file, a new one", live_dir, live.tokens);
}

SurvivorsProgress *survivors_progress(void) { return &live; }

void survivors_progress_changed(void) {
    if (live_dir[0] && !survivors_progress_save(live_dir, &live)) hos_log("survivors: progress: %s/" PROGRESS_FILE " could NOT be written", live_dir);
}
