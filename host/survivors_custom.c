#include "survivors.h"
#include "../gpu/vk/survivors_select.h"

/* ((Survivors) Custom levels: the menu's Custom Level and Level Editor screens (gpu/vk/vk_menu.cpp), through
   MkwVkHost.survivors_custom (API 45). docs/level-editor.md, "Screens and level files" and "Sharing levels".
   - A level is a folder Hyrule Survivors\levels\<folder>\: level.ini (name=, zone= a survivors_levels id, map= its terrain
     map, author=), edits\ (the editor's: actors.txt, <tile>.planes) and, after export_edits.py, romfs\.
   - It is played on its zone: the zone's save, waves and difficulty; its files are served over the zone's
     (Hyrule Survivors\editor_templates\<zone>\romfs, the flat zone make_flat_zone.py makes, then the level's own romfs:
     mods.c hos_mods_level_layer), and the editor puts its edits in once the tiles are in (survivors_editor.c).
   - New: a folder <zone>_<n> with a level.ini only: the flat template is the zone.
   - Sharing: a .svlevel file is level.ini and edits\ (the maker's data alone, never a game file). Import reads one
     from Hyrule Survivors\levels_inbox\ into levels\; Share (the editor's panel) writes one to levels_out\.
   Logs: survivors: custom: */

#if defined(_WIN32)
int hos_mods_level_layer(const char *const *romfs_dirs, int n);   // mods.c
void survivors_editor_set_level(const char *dir, const char *map, int edit);   // survivors_editor.c

static const struct { const char *zone, *map; } zone_maps[] = {
    // (each Survivors level's own terrain map, as the survivors-tiletest mod has them: Zora's Domain plays on Zora's River,
    // the Well on the Graveyard)
    {"lostwoods", "LostWood_01"}, {"deathmountain", "DeathMountainTrail_01"}, {"zorasdomain", "ZoraRiver"},
    {"well", "Graveyard_01"}, {"colossus", "DesertColossus"}, {"hyrulefield", "HyruleField_02"},
};
static const char *zone_map(const char *zone) {
    for (size_t i = 0; i < sizeof zone_maps / sizeof *zone_maps; i++)
        if (!strcmp(zone_maps[i].zone, zone)) return zone_maps[i].map;
    return NULL;
}
static int zone_index(const char *zone) {
    for (int i = 0; i < SURVIVORS_LEVELS; i++)
        if (!strcmp(survivors_levels[i].id, zone)) return i;
    return -1;
}

static MkwVkCustomLevels shown;   // the last list sent (the levels, or the inbox): an index the menu sends is into it
static int shown_kind = -1;       // 0 levels, 1 inbox
static SRWLOCK lock = SRWLOCK_INIT;
static struct { char dir[MAX_PATH]; char map[64]; int level, edit; int64_t at; } pending;   // asked, not started yet
static int layered;
static char live_dir[MAX_PATH], live_map[64];   // the custom level layered now (Play it lays it again: survivors_custom_relayer)
static char new_folder[48];   // new_level's folder
#include <stdarg.h>

static int safe_name(const char *s, size_t most) {   // a file or folder name from outside: letters, digits, _ - . only, no ".."
    size_t n = strlen(s);
    if (!n || n > most || s[0] == '.') return 0;
    for (size_t i = 0; i < n; i++)
        if (!isalnum((unsigned char)s[i]) && s[i] != '_' && s[i] != '-' && s[i] != '.') return 0;
    return !strstr(s, "..");
}
static void ini_get(const char *path, const char *key, char *out, size_t cap) {
    out[0] = 0;
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    const size_t kl = strlen(key);
    while (fgets(line, sizeof line, f)) {
        if (strncmp(line, key, kl) || line[kl] != '=') continue;
        line[strcspn(line, "\r\n")] = 0;
        snprintf(out, cap, "%s", line + kl + 1);
        break;
    }
    fclose(f);
}
static void note(MkwVkCustomLevels *out, const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vsnprintf(out->note, sizeof out->note, fmt, a);
    va_end(a);
    hos_log("survivors: custom: %s", out->note);
}

static void list_levels(MkwVkCustomLevels *out) {
    char root[MAX_PATH], pat[MAX_PATH], ini[MAX_PATH];
    out->n = 0;
    if (!survivors_home(root, sizeof root, "levels")) return;
    CreateDirectoryA(root, NULL);
    snprintf(pat, sizeof pat, "%s\\*", root);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !safe_name(fd.cFileName, sizeof out->item[0].folder - 1)) continue;
        snprintf(ini, sizeof ini, "%s\\%s\\level.ini", root, fd.cFileName);
        MkwVkCustomLevel *l = &out->item[out->n];
        char zone[32];
        ini_get(ini, "zone", zone, sizeof zone);
        if ((l->level = zone_index(zone)) < 0) continue;
        snprintf(l->folder, sizeof l->folder, "%s", fd.cFileName);
        ini_get(ini, "name", l->name, sizeof l->name);
        if (!l->name[0]) snprintf(l->name, sizeof l->name, "%s", fd.cFileName);
        ini_get(ini, "author", l->author, sizeof l->author);
        snprintf(l->zone, sizeof l->zone, "%s", survivors_levels[l->level].name);
        if (++out->n == MKWVK_CUSTOM_LEVELS) break;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

/* ---- .svlevel: "SVLEVEL1", u32 version 1, u32 files; each file: char name[64] (edits\ less, a safe name), u64 size, bytes ---- */
enum { SV_FILES = 512 };
static const uint64_t SV_MOST = 64ull << 20;   // a file's bytes at most
static int svlevel_name_ok(const char *n) {
    const size_t l = strlen(n);
    if (!safe_name(n, 63)) return 0;
    return !strcmp(n, "level.ini") || !strcmp(n, "actors.txt") || !strcmp(n, "foliage.bin") || !strcmp(n, "level_options.ini") || (l > 7 && !strcmp(n + l - 7, ".planes"));
}
static void list_inbox(MkwVkCustomLevels *out) {
    char root[MAX_PATH], pat[MAX_PATH];
    out->n = 0;
    if (!survivors_home(root, sizeof root, "levels_inbox")) return;
    CreateDirectoryA(root, NULL);
    snprintf(pat, sizeof pat, "%s\\*.svlevel", root);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || !safe_name(fd.cFileName, sizeof out->item[0].folder - 1)) continue;
        MkwVkCustomLevel *l = &out->item[out->n];
        memset(l, 0, sizeof *l);
        snprintf(l->folder, sizeof l->folder, "%s", fd.cFileName);
        snprintf(l->name, sizeof l->name, "%.*s", (int)(strlen(fd.cFileName) - 8), fd.cFileName);
        l->level = -1;
        // its level.ini, read from the file for the zone and the name
        char path[MAX_PATH];
        snprintf(path, sizeof path, "%s\\%s", root, fd.cFileName);
        FILE *f = fopen(path, "rb");
        char magic[8];
        uint32_t head[2];
        if (f && fread(magic, 1, 8, f) == 8 && !memcmp(magic, "SVLEVEL1", 8) && fread(head, 4, 2, f) == 2 && head[0] == 1)
            for (uint32_t i = 0; i < head[1] && i < SV_FILES; i++) {
                char name[64];
                uint64_t size;
                if (fread(name, 1, 64, f) != 64 || fread(&size, 8, 1, f) != 1 || size > SV_MOST) break;
                name[63] = 0;
                if (!strcmp(name, "level.ini") && size < 4096) {
                    char ini[4096];
                    if (fread(ini, 1, (size_t)size, f) != size) break;
                    ini[size] = 0;
                    for (char *line = strtok(ini, "\r\n"); line; line = strtok(NULL, "\r\n")) {
                        if (!strncmp(line, "zone=", 5)) l->level = zone_index(line + 5);
                        else if (!strncmp(line, "name=", 5)) snprintf(l->name, sizeof l->name, "%s", line + 5);
                        else if (!strncmp(line, "author=", 7)) snprintf(l->author, sizeof l->author, "%s", line + 7);
                    }
                    break;
                }
                if (_fseeki64(f, (int64_t)size, SEEK_CUR)) break;
            }
        if (f) fclose(f);
        snprintf(l->zone, sizeof l->zone, "%s", l->level >= 0 ? survivors_levels[l->level].name : "not readable");
        if (++out->n == MKWVK_CUSTOM_LEVELS) break;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}
static int import_svlevel(const char *file, MkwVkCustomLevels *out) {
    char root[MAX_PATH], inbox[MAX_PATH], path[MAX_PATH], dir[MAX_PATH], stem[64];
    if (!survivors_home(root, sizeof root, "levels") || !survivors_home(inbox, sizeof inbox, "levels_inbox")) return -1;
    snprintf(path, sizeof path, "%s\\%s", inbox, file);
    FILE *f = fopen(path, "rb");
    char magic[8];
    uint32_t head[2];
    if (!f || fread(magic, 1, 8, f) != 8 || memcmp(magic, "SVLEVEL1", 8) || fread(head, 4, 2, f) != 2 || head[0] != 1 || head[1] > SV_FILES) {
        if (f) fclose(f);
        return note(out, "%s is not a level file this game reads", file), -1;
    }
    snprintf(stem, sizeof stem, "%.*s", (int)(strlen(file) - 8), file);
    for (int k = 0;; k++) {   // a folder of its own: the name, then name_2, name_3...
        snprintf(dir, sizeof dir, k ? "%s\\%s_%d" : "%s\\%s", root, stem, k + 1);
        if (GetFileAttributesA(dir) == INVALID_FILE_ATTRIBUTES) break;
        if (k > 999) return fclose(f), -1;
    }
    char edits[MAX_PATH];
    CreateDirectoryA(root, NULL), CreateDirectoryA(dir, NULL);
    snprintf(edits, sizeof edits, "%s\\edits", dir);
    CreateDirectoryA(edits, NULL);
    int level = -1, files = 0, bad = 0;
    for (uint32_t i = 0; i < head[1] && !bad; i++) {
        char name[64];
        uint64_t size;
        if (fread(name, 1, 64, f) != 64 || fread(&size, 8, 1, f) != 1 || size > SV_MOST) { bad = 1; break; }
        name[63] = 0;
        if (!svlevel_name_ok(name)) { bad = 2; break; }   // (never a path from the file)
        uint8_t *b = (uint8_t *)malloc((size_t)size + 1);
        if (!b || fread(b, 1, (size_t)size, f) != size) { free(b), bad = 1; break; }
        b[size] = 0;
        if (!strcmp(name, "level.ini")) {   // its zone must be one of ours; map= is ours, not the file's
            char zone[32] = "", nm[48] = "", au[32] = "";
            for (char *line = strtok((char *)b, "\r\n"); line; line = strtok(NULL, "\r\n")) {
                if (!strncmp(line, "zone=", 5)) snprintf(zone, sizeof zone, "%s", line + 5);
                else if (!strncmp(line, "name=", 5)) snprintf(nm, sizeof nm, "%s", line + 5);
                else if (!strncmp(line, "author=", 7)) snprintf(au, sizeof au, "%s", line + 7);
            }
            if ((level = zone_index(zone)) < 0 || !zone_map(zone)) { free(b), bad = 3; break; }
            for (char *p = nm; *p; p++) if ((unsigned char)*p < 32 || *p == '=') *p = ' ';
            for (char *p = au; *p; p++) if ((unsigned char)*p < 32 || *p == '=') *p = ' ';
            snprintf(path, sizeof path, "%s\\level.ini", dir);
            FILE *o = fopen(path, "w");
            if (o) fprintf(o, "name=%s\nzone=%s\nmap=%s\nauthor=%s\n", nm[0] ? nm : stem, zone, zone_map(zone), au), fclose(o);
        } else {
            snprintf(path, sizeof path, "%s\\%s", edits, name);
            FILE *o = fopen(path, "wb");
            if (o) fwrite(b, 1, (size_t)size, o), fclose(o);
        }
        free(b), files++;
    }
    fclose(f);
    if (bad || level < 0) {
        note(out, "%s: %s; nothing kept", file, bad == 2 ? "a file in it has a name not allowed" : bad == 3 || level < 0 ? "no zone this game has" : "cut short");
        // (what was written is left in its folder, without a level.ini the lists skip it)
        snprintf(path, sizeof path, "%s\\level.ini", dir);
        DeleteFileA(path);
        return -1;
    }
    note(out, "imported %s: %d files into %s", file, files, dir);
    return level;
}
// A level's name: level.ini's name=, else its folder's
void survivors_custom_name(const char *level_dir, char *out, size_t cap) {
    char ini[MAX_PATH];
    snprintf(ini, sizeof ini, "%s\\level.ini", level_dir);
    ini_get(ini, "name", out, cap);
    const char *folder = strrchr(level_dir, '\\');
    if (!out[0]) snprintf(out, cap, "%s", folder ? folder + 1 : level_dir);
}
// Load / Edit's pencil and the editor's Level options: level.ini's name= made name (control characters left out, the spaces
// at its ends too); 0 refused (said: why)
int survivors_custom_rename(const char *level_dir, const char *name, char *said, size_t cap) {
    char clean[48], ini[MAX_PATH], tmp[MAX_PATH], line[512];
    size_t n = 0;
    while (*name == ' ') name++;
    for (; *name && n < sizeof clean - 1; name++)
        if ((unsigned char)*name >= 0x20 && *name != 0x7f) clean[n++] = *name;
    while (n && clean[n - 1] == ' ') n--;
    clean[n] = 0;
    if (!n) return snprintf(said, cap, "A level needs a name."), 0;
    snprintf(ini, sizeof ini, "%s\\level.ini", level_dir);
    snprintf(tmp, sizeof tmp, "%s.new", ini);
    FILE *f = fopen(ini, "r"), *o = f ? fopen(tmp, "w") : NULL;
    if (!o) {
        if (f) fclose(f);
        return snprintf(said, cap, "The name could not be written."), 0;
    }
    fprintf(o, "name=%s\n", clean);
    while (fgets(line, sizeof line, f))
        if (strncmp(line, "name=", 5)) fputs(line, o);
    fclose(f);
    int ok = !ferror(o);
    ok = !fclose(o) && ok && MoveFileExA(tmp, ini, MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileA(tmp);
    hos_log("survivors: custom: %s renamed %s%s", level_dir, clean, ok ? "" : ": not written");
    if (ok) snprintf(said, cap, "Renamed: %s", clean);
    else snprintf(said, cap, "The name could not be written.");
    return ok;
}
// The editor's Share: the open level's level.ini and edits\ in one .svlevel in levels_out
int survivors_custom_share(const char *level_dir, char *said, size_t cap) {
    char out_dir[MAX_PATH], path[MAX_PATH], pat[MAX_PATH], name[64];
    if (!level_dir || !level_dir[0]) return snprintf(said, cap, "no level open to share"), 0;
    if (!survivors_home(out_dir, sizeof out_dir, "levels_out")) return 0;
    CreateDirectoryA(out_dir, NULL);
    const char *base = strrchr(level_dir, '\\');
    base = base ? base + 1 : level_dir;
    snprintf(path, sizeof path, "%s\\%s.svlevel", out_dir, base);
    FILE *o = fopen(path, "wb");
    if (!o) return snprintf(said, cap, "%s not written", path), 0;
    static char files[SV_FILES][64];
    int n = 0;
    snprintf(files[n++], 64, "level.ini");
    snprintf(pat, sizeof pat, "%s\\edits\\*", level_dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && svlevel_name_ok(fd.cFileName) && strcmp(fd.cFileName, "level.ini") && n < SV_FILES)
                snprintf(files[n++], 64, "%s", fd.cFileName);
        while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    const uint32_t head[2] = {1, (uint32_t)n};
    fwrite("SVLEVEL1", 1, 8, o), fwrite(head, 4, 2, o);
    for (int i = 0; i < n; i++) {
        char from[MAX_PATH];
        snprintf(from, sizeof from, i ? "%s\\edits\\%s" : "%s\\%s", level_dir, files[i]);
        FILE *f = fopen(from, "rb");
        uint64_t size = 0;
        if (f) _fseeki64(f, 0, SEEK_END), size = (uint64_t)_ftelli64(f), _fseeki64(f, 0, SEEK_SET);
        memset(name, 0, sizeof name);
        snprintf(name, sizeof name, "%s", files[i]);
        fwrite(name, 1, 64, o), fwrite(&size, 8, 1, o);
        char buf[65536];
        size_t got;
        while (f && (got = fread(buf, 1, sizeof buf, f)) > 0) fwrite(buf, 1, got, o);
        if (f) fclose(f);
    }
    fclose(o);
    snprintf(said, cap, "shared: %s", path);
    hos_log("survivors: custom: %d files shared in %s", n, path);
    return 1;
}

// original: the zone's real map (editor_templates\<zone>\original, make_real_level.py): its edits copied, the rest served
// from there (level_layer)
static int new_level(int zone, int original, MkwVkCustomLevels *out) {
    if (zone < 0 || zone >= SURVIVORS_LEVELS) return -1;
    const char *id = survivors_levels[zone].id, *map = zone_map(id);
    if (!map) return note(out, "%s: no terrain map known for it", survivors_levels[zone].name), -1;
    char root[MAX_PATH], tmpl[MAX_PATH], dir[MAX_PATH], path[MAX_PATH], from[MAX_PATH];
    if (!survivors_home(root, sizeof root, "levels") || !survivors_home(tmpl, sizeof tmpl, "editor_templates")) return -1;
    snprintf(path, sizeof path, "%s\\%s\\romfs", tmpl, id);
    if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES)
        return note(out, "No flat %s yet: make it with make_flat_zone.py %s", survivors_levels[zone].name, id), -1;
    snprintf(from, sizeof from, "%s\\%s\\original\\edits", tmpl, id);
    if (original && GetFileAttributesA(from) == INVALID_FILE_ATTRIBUTES)
        return note(out, "No original %s yet: make it with make_real_level.py %s", survivors_levels[zone].name, id), -1;
    CreateDirectoryA(root, NULL);
    int k = 1;
    for (; k < 1000; k++) {
        snprintf(dir, sizeof dir, "%s\\%s_%d", root, id, k);
        if (GetFileAttributesA(dir) == INVALID_FILE_ATTRIBUTES) break;
    }
    if (!CreateDirectoryA(dir, NULL)) return note(out, "%s could not be made", dir), -1;
    snprintf(path, sizeof path, "%s\\edits", dir);
    CreateDirectoryA(path, NULL);
    if (original) {
        char pat[MAX_PATH], src[MAX_PATH], dst[MAX_PATH];
        const int64_t t0 = hos_now_ns();
        int copied = 0, failed = 0;
        snprintf(pat, sizeof pat, "%s\\*", from);
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pat, &fd);
        for (int more = h != INVALID_HANDLE_VALUE; more; more = FindNextFileA(h, &fd)) {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            snprintf(src, sizeof src, "%s\\%s", from, fd.cFileName), snprintf(dst, sizeof dst, "%s\\%s", path, fd.cFileName);
            if (CopyFileA(src, dst, FALSE)) copied++;
            else failed++;
        }
        if (h != INVALID_HANDLE_VALUE) FindClose(h);
        hos_log("survivors: custom: %s from the real map: %d files copied, %d failed (%.0f ms)", dir, copied, failed, (hos_now_ns() - t0) * 1e-6);
        if (!copied || failed) return note(out, "The real map's files could not be copied"), -1;
    }
    snprintf(path, sizeof path, "%s\\level.ini", dir);
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "name=%s %s%d\nzone=%s\nmap=%s\nauthor=\n%s", survivors_levels[zone].name, original ? "original " : "", k, id, map,
            original ? "original=1\n" : "");
    fclose(f);
    snprintf(new_folder, sizeof new_folder, "%s_%d", id, k);
    note(out, "new level %s", dir);
    return zone;
}
static int set_pending(const char *folder, int edit, MkwVkCustomLevels *out) {
    char root[MAX_PATH], ini[MAX_PATH], zone[32], map[64];
    if (!safe_name(folder, 47) || !survivors_home(root, sizeof root, "levels")) return -1;
    snprintf(pending.dir, sizeof pending.dir, "%s\\%s", root, folder);
    snprintf(ini, sizeof ini, "%s\\level.ini", pending.dir);
    ini_get(ini, "zone", zone, sizeof zone);
    ini_get(ini, "map", map, sizeof map);
    const char *ours = zone_map(zone);
    if (zone_index(zone) < 0 || !ours) return note(out, "%s: no zone this game has", folder), -1;
    snprintf(pending.map, sizeof pending.map, "%s", ours);   // (ours, whatever the file says)
    pending.level = zone_index(zone), pending.edit = edit, pending.at = hos_now_ns();
    hos_log("survivors: custom: %s %s on %s (%s)", edit ? "edit" : "play", pending.dir, zone, pending.map);
    return pending.level;
}

// Load / Edit's bin: the level's folder moved to Hyrule Survivors\levels_deleted\ (the folder's name, then _2, _3...), from
// where it can be moved back; 0 refused (said: why)
static int delete_level(const char *folder, char *said, size_t cap) {
    char root[MAX_PATH], bin[MAX_PATH], dir[MAX_PATH], to[MAX_PATH];
    if (!survivors_home(root, sizeof root, "levels") || !survivors_home(bin, sizeof bin, "levels_deleted"))
        return snprintf(said, cap, "The level could not be deleted."), 0;
    snprintf(dir, sizeof dir, "%s\\%s", root, folder);
    if (layered && !_stricmp(live_dir, dir)) return snprintf(said, cap, "This level is loaded now: load another level first."), 0;
    CreateDirectoryA(bin, NULL);
    snprintf(to, sizeof to, "%s\\%s", bin, folder);
    for (int k = 2; k < 1000 && GetFileAttributesA(to) != INVALID_FILE_ATTRIBUTES; k++) snprintf(to, sizeof to, "%s\\%s_%d", bin, folder, k);
    if (!MoveFileExA(dir, to, 0)) {
        hos_log("survivors: custom: %s not moved to %s (error %lu)", dir, to, GetLastError());
        return snprintf(said, cap, "The level could not be deleted: a file in it is open."), 0;
    }
    hos_log("survivors: custom: deleted %s: moved to %s", dir, to);
    return snprintf(said, cap, "Deleted. It is in Hyrule Survivors\\levels_deleted."), 1;
}

// The menu's thread. op: 0 the levels, 1 the inbox (out: the list); 2 play, 3 edit (arg: an index into the levels sent),
// 4 new (arg: a survivors_levels index), 5 import (arg: an index into the inbox sent), 6 none (a built-in level is chosen),
// 7 rename (arg: an index into the levels sent, its new name in out->item[arg].name; out: the levels again),
// 8 delete (arg: an index into the levels sent; out: the levels again), 9 new from the zone's real map (arg as 4).
// 2 to 5: the zone's survivors_levels index, which the menu then asks for as any level; -1 refused (out->note says why)
int hos_survivors_custom(int op, int arg, MkwVkCustomLevels *out) {
    AcquireSRWLockExclusive(&lock);
    out->note[0] = 0;
    int r = 0;
    if (op == 0 || op == 1) {
        if (op == 0) list_levels(&shown);
        else list_inbox(&shown);
        shown_kind = op, shown.note[0] = 0;
        *out = shown, r = shown.n;
    } else if ((op == 2 || op == 3) && shown_kind == 0 && arg >= 0 && arg < shown.n) r = set_pending(shown.item[arg].folder, op == 3, out);
    else if (op == 4) {
        r = new_level(arg, 0, out);
        if (r >= 0) r = set_pending(new_folder, 1, out);
    } else if (op == 5 && shown_kind == 1 && arg >= 0 && arg < shown.n) {
        char said[96];
        r = import_svlevel(shown.item[arg].folder, out);
        snprintf(said, sizeof said, "%s", out->note);
        if (r >= 0) list_levels(&shown), shown_kind = 0;
        snprintf(out->note, sizeof out->note, "%s", said);
        r = r >= 0 ? 0 : -1;   // (imported: the menu shows Load / Edit; nothing starts)
    } else if (op == 6) pending.at = 0, r = 0;
    else if (op == 7 && shown_kind == 0 && arg >= 0 && arg < shown.n) {
        char root[MAX_PATH], dir[MAX_PATH], said[96] = "The name could not be written.";
        r = survivors_home(root, sizeof root, "levels") ? 0 : -1;
        snprintf(dir, sizeof dir, "%s\\%s", root, shown.item[arg].folder);
        if (!r && !survivors_custom_rename(dir, out->item[arg].name, said, sizeof said)) r = -1;
        list_levels(&shown);
        *out = shown;
        snprintf(out->note, sizeof out->note, "%s", said);
    } else if (op == HOS_CUSTOM_ORIGINAL) {
        r = new_level(arg, 1, out);
        if (r >= 0) r = set_pending(new_folder, 1, out);
    } else if (op == 8 && shown_kind == 0 && arg >= 0 && arg < shown.n) {
        char said[96];
        r = delete_level(shown.item[arg].folder, said, sizeof said) ? 0 : -1;
        list_levels(&shown);
        *out = shown;
        snprintf(out->note, sizeof out->note, "%s", said);
    }
    else r = -1;
    ReleaseSRWLockExclusive(&lock);
    return r;
}

// A custom level's Survivors files (the ground table, its rock and floor masks, events): its template's folder, never
// the zone's own level's (that one's ground is another height: Link was put on it and fell, 2026-12-16). "" otherwise
static char files_dir[MAX_PATH];
const char *survivors_custom_files(void) { return files_dir; }
static float floor_low, floor_period;   // floor_read's square; floor_period 0: none
// the template's terrain (<dir>\\romfs\\TerrainArc\\*.tscb): its finest ground square's side and where that grid starts
static int ground_grid(const char *d, float *side, float *origin) {
    char pat[MAX_PATH];
    WIN32_FIND_DATAA f;
    snprintf(pat, sizeof pat, "%s\\romfs\\TerrainArc\\*.tscb", d);
    HANDLE h = FindFirstFileA(pat, &f);
    if (h == INVALID_HANDLE_VALUE) return 0;
    FindClose(h);
    snprintf(pat, sizeof pat, "%s\\romfs\\TerrainArc\\%s", d, f.cFileName);
    FILE *fp = fopen(pat, "rb");
    if (!fp) return 0;
    static uint8_t b[1 << 20];
    const size_t n = fread(b, 1, sizeof b, fp);
    fclose(fp);
    uint32_t u;
    float scale, best = 1e9f, x0 = 0;
    if (n < 0x80) return 0;
    memcpy(&scale, b + 0x10, 4);
    memcpy(&u, b + 0x38, 4);
    const uint32_t areas = u;
    memcpy(&u, b + 0x78, 4);
    const uint32_t arr = 0x78 + u;
    for (uint32_t i = 0; i < areas && arr + 4 * i + 4 <= n; i++) {   // (an area: centre x, z and side, in units of scale)
        memcpy(&u, b + arr + 4 * i, 4);
        const uint32_t a = arr + 4 * i + u;
        float r[3];
        if (a + 12 > n) continue;
        memcpy(r, b + a, 12);
        if (r[2] * scale > 0 && r[2] * scale < best) best = r[2] * scale, x0 = (r[0] - r[2] / 2) * scale;
    }
    if (best >= 1e9f) return 0;
    *side = best, *origin = x0 - floorf(x0 / best) * best;
    return 1;
}
// the template's floor collision pieces (<dir>\collision\<area>\*.cbase: 'CBAS' 1, origin f32[3]): the square they cover
static void floor_read(const char *d) {
    char pat[MAX_PATH];
    float xs[64], zs[64];
    int n = 0;
    WIN32_FIND_DATAA a, f;
    floor_period = 0;
    snprintf(pat, sizeof pat, "%s\\collision\\*", d);
    HANDLE ha = FindFirstFileA(pat, &a);
    if (ha == INVALID_HANDLE_VALUE) return;
    do {
        if (!(a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || a.cFileName[0] == '.') continue;
        snprintf(pat, sizeof pat, "%s\\collision\\%s\\*.cbase", d, a.cFileName);
        HANDLE hf = FindFirstFileA(pat, &f);
        if (hf == INVALID_HANDLE_VALUE) continue;
        do {
            char path[MAX_PATH], magic[4];
            uint32_t ver = 0;
            float o[3];
            snprintf(path, sizeof path, "%s\\collision\\%s\\%s", d, a.cFileName, f.cFileName);
            FILE *fp = fopen(path, "rb");
            if (fp && n < 64 && fread(magic, 1, 4, fp) == 4 && !memcmp(magic, "CBAS", 4) && fread(&ver, 4, 1, fp) == 1 && fread(o, 4, 3, fp) == 3)
                xs[n] = o[0], zs[n] = o[2], n++;
            if (fp) fclose(fp);
        } while (FindNextFileA(hf, &f));
        FindClose(hf);
    } while (FindNextFileA(ha, &a));
    FindClose(ha);
    float lo = 1e9f, hi = -1e9f, step = 1e9f;   // step: a piece's side, the nearest spacing of the origins
    for (int i = 0; i < n; i++) {
        lo = fminf(lo, fminf(xs[i], zs[i])), hi = fmaxf(hi, fmaxf(xs[i], zs[i]));
        for (int k = 0; k < n; k++) {
            if (xs[k] > xs[i]) step = fminf(step, xs[k] - xs[i]);
            if (zs[k] > zs[i]) step = fminf(step, zs[k] - zs[i]);
        }
    }
    if (step >= 1e9f) return;
    float flo = lo, fhi = hi + step, sq, g;
    if (ground_grid(d, &sq, &g)) {   // the finest ground squares wholly on the floor (survivors_scroll.c floor_outside_hide hides the rest)
        const float a0 = g + ceilf((flo - g) / sq - 1e-4f) * sq, a1 = g + floorf((fhi - g) / sq + 1e-4f) * sq;
        if (a1 - a0 >= sq) flo = a0, fhi = a1;
    }
    floor_low = flo, floor_period = fhi - flo;
    hos_log("survivors: custom: the floor pieces are %.2f .. %.2f (%d); the play area %.2f .. %.2f in x and z", lo, hi + step, n, floor_low,
            floor_low + floor_period);
}
// a custom level's floor: low .. low + period in x and z, where Link can walk; 0 none (not a custom level, or no pieces)
int survivors_custom_floor(float *low, float *period) {
    if (!files_dir[0] || floor_period <= 0) return 0;
    *low = floor_low, *period = floor_period;
    return 1;
}
// survivors_levels.c survivors_level_start: a level starts; a custom one asked for in the last minute on this zone puts its
// files over the zone's and tells the editor; any other start takes them away
// banc_built.txt: the actors.txt the Banc was built from (read by survivors_editor.c edits_load)
static void level_banc(const char *dir, const char *zone_dir, const char *area, const char *acts) {
    int survivors_banc_build(const char *zsdic_pack, const char *template_banc, const char *actors_txt, const char *out_banc, char *msg,
                             int msgn);
    extern const char *hos_romfs_dir;
    char pat[MAX_PATH], tb[MAX_PATH], ob[MAX_PATH], zs[MAX_PATH], built[MAX_PATH], msg[200] = "";
    snprintf(built, sizeof built, "%s\\banc_built.txt", dir);
    snprintf(pat, sizeof pat, "%s\\romfs\\Banc\\%s\\*_Dynamic.bcett.byml.zs", zone_dir, area);
    WIN32_FIND_DATAA fd;
    HANDLE h = hos_romfs_dir ? FindFirstFileA(pat, &fd) : INVALID_HANDLE_VALUE;
    if (h == INVALID_HANDLE_VALUE) return (void)DeleteFileA(built), hos_log("survivors: custom: banc: no %s", pat);
    FindClose(h);
    snprintf(tb, sizeof tb, "%s\\romfs\\Banc\\%s\\%s", zone_dir, area, fd.cFileName);
    snprintf(ob, sizeof ob, "%s\\romfs\\Banc\\%s\\%s", dir, area, fd.cFileName);
    snprintf(zs, sizeof zs, "%s/Pack/ZsDic.pack.zs", hos_romfs_dir);
    const int64_t t0 = hos_now_ns();
    const int n = survivors_banc_build(zs, tb, acts, ob, msg, sizeof msg);
    if (n > 0 && CopyFileA(acts, built, FALSE)) hos_log("survivors: custom: banc: %d models (%.0f ms) %s", n, (hos_now_ns() - t0) * 1e-6, msg);
    else DeleteFileA(built), hos_log("survivors: custom: banc: none written (%d) %s", n, msg);
}
// The placed models with a collision shape baked into the level's own collision tiles, and the painted ground foliage
// written as the scene's flnt files (host/survivors_bake.c), before its files are layered: at its start and at Play it,
// so a level imported from a .svlevel (models and foliage.bin, no game-made files) has them too
static void level_bake(const char *dir, const char *zone_dir, const char *map) {
    int survivors_bake_collision(const char *base_dir, const char *shapes_path, const char *actors_path, const char *level_romfs,
                                 char *msg, int msgn);
    char area[64], base[MAX_PATH], shapes[MAX_PATH], acts[MAX_PATH], romfs[MAX_PATH], msg[200];
    snprintf(area, sizeof area, "%s", map);
    char *u = strrchr(area, '_');   // (DeathMountainTrail_01: its folder DeathMountainTrail)
    if (u && u[1] >= '0' && u[1] <= '9') *u = 0;
    snprintf(base, sizeof base, "%s\\collision\\%s", zone_dir, area);
    snprintf(acts, sizeof acts, "%s\\edits\\actors.txt", dir);
    snprintf(romfs, sizeof romfs, "%s\\romfs", dir);
    level_banc(dir, zone_dir, area, acts);
    const int64_t t0 = hos_now_ns();
    if (!survivors_home(shapes, sizeof shapes, "editor_thumbs\\shapes.bin")) return;
    survivors_bake_collision(base, shapes, acts, romfs, msg, sizeof msg);
    hos_log("survivors: custom: %s (%.0f ms)", msg, (hos_now_ns() - t0) * 1e-6);
    int survivors_bake_foliage(const char *fprep_path, const char *foliage_path, const char *level_romfs, float sq_x0, float sq_z0,
                               float sq_size, char *msg, int msgn);
    char fprep[MAX_PATH], fol[MAX_PATH], gpath[MAX_PATH];
    snprintf(fprep, sizeof fprep, "%s\\foliage.fprep", zone_dir);
    snprintf(fol, sizeof fol, "%s\\edits\\foliage.bin", dir);
    // the grass reserve's square: the zone's ground table's ('SVGR', n, period, low: low .. low + period in x and z)
    float sq[2] = {0, 0};
    snprintf(gpath, sizeof gpath, "%s\\survivors_ground_%s.bin", zone_dir, map);
    FILE *gf = fopen(gpath, "rb");
    char magic[4];
    uint32_t gn = 0;
    if (!gf || fread(magic, 1, 4, gf) != 4 || memcmp(magic, "SVGR", 4) || fread(&gn, 4, 1, gf) != 1 || fread(sq, 4, 2, gf) != 2) sq[0] = 0;
    if (gf) fclose(gf);
    survivors_bake_foliage(fprep, fol, romfs, sq[1], sq[1], sq[0], msg, sizeof msg);
    hos_log("survivors: custom: %s", msg);
}
// the template's files, then (level.ini original=1) the zone's real map's (make_real_level.py), then the level's own
static int level_layer(const char *zone_dir, const char *dir) {
    char tmpl[MAX_PATH], orig[MAX_PATH], own[MAX_PATH], ini[MAX_PATH], flag[8];
    snprintf(tmpl, sizeof tmpl, "%s\\romfs", zone_dir);
    snprintf(orig, sizeof orig, "%s\\original\\romfs", zone_dir);
    snprintf(own, sizeof own, "%s\\romfs", dir);
    snprintf(ini, sizeof ini, "%s\\level.ini", dir);
    ini_get(ini, "original", flag, sizeof flag);
    const char *with[3] = {tmpl, orig, own}, *without[2] = {tmpl, own};
    return flag[0] == '1' ? hos_mods_level_layer(with, 3) : hos_mods_level_layer(without, 2);
}
void survivors_custom_start(int level, int hub) {
    AcquireSRWLockExclusive(&lock);
    const int mine = !hub && pending.at && hos_now_ns() - pending.at < 60000000000LL && pending.level == level;
    pending.at = 0;
    if (mine) {
        char zone_dir[MAX_PATH];
        survivors_home(zone_dir, sizeof zone_dir, "editor_templates");
        snprintf(zone_dir + strlen(zone_dir), sizeof zone_dir - strlen(zone_dir), "\\%s", survivors_levels[level].id);
        level_bake(pending.dir, zone_dir, pending.map);
        const int files = level_layer(zone_dir, pending.dir);
        layered = 1;
        survivors_home(files_dir, sizeof files_dir, "editor_templates");   // (its ground table: survivors_ground.c)
        snprintf(files_dir + strlen(files_dir), sizeof files_dir - strlen(files_dir), "\\%s", survivors_levels[level].id);
        floor_read(files_dir);
        hos_log("survivors: custom: %s (%s): %d files over the zone's", pending.dir, pending.edit ? "edit" : "play", files);
        snprintf(live_dir, sizeof live_dir, "%s", pending.dir), snprintf(live_map, sizeof live_map, "%s", pending.map);
        survivors_editor_set_level(pending.dir, pending.map, pending.edit);
    } else if (layered) {
        hos_mods_level_layer(NULL, 0), layered = 0, files_dir[0] = 0, live_dir[0] = 0, floor_period = 0;
        survivors_editor_set_level(NULL, NULL, 0);
        hos_log("survivors: custom: the custom level's files are off");
    }
    ReleaseSRWLockExclusive(&lock);
}
int survivors_custom_live(void) { return layered; }
const char *survivors_custom_map(void) { return layered && live_dir[0] ? live_map : NULL; }
const char *survivors_custom_dir(void) { return layered ? live_dir : ""; }
// Play it: each tile's new bake written over its loaded copy (one layout a tile: survivors_bake.c); the mesh's own +0..0x10 and +0x30 kept
#define LC_MESH_VT 0x848b3068ULL
uint8_t *hos_guest_base(void);
const char *survivors_bake_tile(int i);
static uint32_t lc_u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t lc_q(uint64_t a) {
    uint64_t v = 0;
    if (a && sv_plausible(a, 8)) memcpy(&v, hos_guest_base() + a, 8);
    return v;
}
static uint8_t *lc_unzs(const char *path, size_t *n) {   // survivors_bake.c zstd_stored: a frame of stored blocks
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *z = len > 13 ? (uint8_t *)malloc((size_t)len) : NULL, *out = NULL;
    if (z && fread(z, 1, (size_t)len, f) == (size_t)len && !memcmp(z, "\x28\xb5\x2f\xfd\xe0", 5)) {
        uint64_t size;
        memcpy(&size, z + 5, 8);
        size_t p = 13, at = 0;
        out = size < (1u << 30) ? (uint8_t *)malloc(size ? size : 1) : NULL;
        for (int last = 0; out && !last;) {
            if (p + 3 > (size_t)len) { free(out), out = NULL; break; }
            const uint32_t bh = z[p] | z[p + 1] << 8 | z[p + 2] << 16, bl = bh >> 3;
            last = bh & 1, p += 3;
            if ((bh >> 1 & 3) != 0 || p + bl > (size_t)len || at + bl > size) { free(out), out = NULL; break; }
            memcpy(out + at, z + p, bl), at += bl, p += bl;
        }
        if (out && at != size) free(out), out = NULL;
        if (out) *n = (size_t)size;
    }
    free(z), fclose(f);
    return out;
}
static size_t lc_mesh_at(const uint8_t *sh, size_t nsh) {   // the shape file's mesh: the start of its tag file's DATA
    if (nsh < 0x40) return 0;
    const uint8_t *tf = sh + 0x30;
    const size_t ntf = lc_u32(sh + 0x1c);
    if (0x30 + ntf > nsh || ntf < 16 || memcmp(tf + 4, "TAG0", 4)) return 0;
    for (size_t p = 8; p + 8 <= ntf;) {
        const uint32_t len = (uint32_t)(tf[p] << 24 | tf[p + 1] << 16 | tf[p + 2] << 8 | tf[p + 3]) & 0x3fffffff;
        if (!memcmp(tf + p + 4, "DATA", 4)) return p + 8 + 0xa0 <= ntf ? 0x30 + p + 8 : 0;
        if (len < 8) return 0;
        p += len;
    }
    return 0;
}
static int live_collision(void) {   // 1: every tile written
    uint8_t *g = hos_guest_base();
    const uint64_t wg = lc_q(0x84cc1b70ULL), w = lc_q(lc_q(lc_q(lc_q(lc_q(0x84c9df00ULL)) + 0xc0) + 0xc8) + 0xe0);   // survivors_xp.c sv_world
    if (!wg || !w || lc_q(w) != wg + 0x10) return hos_log("survivors: custom: Play it: no physics world; the new collision waits for a load"), 0;
    static uint64_t mesh[1024];
    int nm = 0;
    const uint64_t tab = lc_q(w + 0x48);
    for (int c = 0, zeros = 0; tab && c < 8192 && zeros <= 64; c++) {
        const uint64_t ch = lc_q(tab + 8ULL * (uint64_t)c);
        if (!ch || !sv_plausible(ch, 42 * 0xC0)) { zeros++; continue; }
        zeros = 0;
        for (int i = 0; i < 42 && nm < 1024; i++) {
            const uint8_t *r = g + ch + 0xC0ULL * (uint64_t)i;
            uint64_t s;
            memcpy(&s, r + 0x78, 8);
            if ((lc_u32(r + 0x58) & 0xffffff) == (uint32_t)(c * 42 + i) && lc_q(s) == LC_MESH_VT) mesh[nm++] = s;
        }
    }
    int tiles = 0, found = 0;
    for (const char *path; (path = survivors_bake_tile(tiles)) != NULL; tiles++) {
        size_t n = 0;
        uint8_t *part = lc_unzs(path, &n);
        const int no = part && n > 0x10 ? part[0xb] : 0;
        int ok = no >= 15 && 0xc + 8 * (size_t)no <= n;
        const uint32_t head = ok ? lc_u32(part + 0xc + 4 * 11) : 0;   // the places: the head is all before them
        uint32_t off[2] = {0, 0}, len[2] = {0, 0};
        size_t m[2] = {0, 0};
        ok = ok && head + 0x2c <= n;
        for (int k = 0; ok && k < 2; k++) {
            off[k] = lc_u32(part + 0xc + 4 * (12 + k)), len[k] = lc_u32(part + 0xc + 4 * (size_t)no + 4 * (12 + k));
            ok = (size_t)off[k] + len[k] <= n && (m[k] = lc_mesh_at(part + off[k], len[k])) != 0;
        }
        uint64_t base = 0;
        for (int i = 0; ok && !base && i < nm; i++)
            for (int k = 0; !base && k < 2; k++) {
                const uint64_t b = mesh[i] - off[k] - m[k];
                if (sv_plausible(b, n) && !memcmp(g + b, part, head) && !memcmp(g + b + head + 0x18, part + head + 0x18, 12)) base = b;
            }
        for (int k = 0; base && k < 2; k++) {
            const size_t ntf = lc_u32(part + off[k] + 0x1c);
            uint8_t *tf = part + off[k] + 0x30, *mm = part + off[k] + m[k];
            const uint8_t *live = g + base + off[k] + m[k];
            memcpy(mm, live, 0x10), memcpy(mm + 0x30, live + 0x30, 8);
            memcpy(g + base + off[k] + 0x30, tf, ntf);
        }
        found += base != 0;
        if (!base) hos_log("survivors: custom: Play it: %s: no loaded copy with its layout (a level baked before 2026-12-17 needs one load)", path);
        free(part);
    }
    hos_log("survivors: custom: Play it: the new collision written over %d of %d tiles (%d meshes in the world)", found, tiles, nm);
    return tiles > 0 && found == tiles;
}
// survivors_editor.c, Play it (the edits saved): baked again and layered again (its new tiles are read only from the
// index made here), and the editor told the level plays; 2: its collision written live, the level plays on; 1: the caller asks for the level's restart; 0: no custom level
int survivors_custom_relayer(void) {
    AcquireSRWLockExclusive(&lock);
    int ok = layered && live_dir[0];
    if (ok) {
        level_bake(live_dir, files_dir, live_map);   // (files_dir: editor_templates\<zone>)
        const int files = level_layer(files_dir, live_dir);
        hos_log("survivors: custom: %s laid again for Play it: %d files over the zone's", live_dir, files);
        if (live_collision()) ok = 2;
        else survivors_editor_set_level(live_dir, live_map, 0);
    }
    ReleaseSRWLockExclusive(&lock);
    return ok;
}
#else
int hos_survivors_custom(int op, int arg, MkwVkCustomLevels *out) { (void)op, (void)arg, (void)out; return -1; }
int survivors_custom_relayer(void) { return 0; }
void survivors_custom_start(int level, int hub) { (void)level, (void)hub; }
const char *survivors_custom_files(void) { return ""; }
const char *survivors_custom_map(void) { return NULL; }
const char *survivors_custom_dir(void) { return ""; }
int survivors_custom_floor(float *low, float *period) { (void)low, (void)period; return 0; }
int survivors_custom_share(const char *level_dir, char *said, size_t cap) { (void)level_dir, (void)said, (void)cap; return 0; }
void survivors_custom_name(const char *level_dir, char *out, size_t cap) { (void)level_dir; if (cap) out[0] = 0; }
int survivors_custom_rename(const char *level_dir, const char *name, char *said, size_t cap) { (void)level_dir, (void)name, (void)said, (void)cap; return 0; }
int survivors_custom_live(void) { return 0; }
#endif
