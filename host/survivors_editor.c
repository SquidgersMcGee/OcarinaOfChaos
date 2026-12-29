#include "survivors.h"
#include <stdarg.h>

/* ((Survivors) The level editor (docs/level-editor.md; wiki notes/ghidra/level-editor.md for what it rests on).
   - Opened only from Level Select's Level Editor screens (New, Load / Edit, Import: survivors_editor_set_level), once
     the level's zone is in; its Play it button shuts it (the edits saved) and the level plays on as it now is. While on: the debug free camera drives the view (hos_main.c hos_oot_free_view), the pad, keys and mouse
     buttons are the editor's (nn_hid.c through hos_sv_editor_pad), Link is held where he is, no new enemies come.
   - The tiles: the loaded map's tile files (TerrainArc/<map>.tscb and its .hght/.mate, the mods' first) are read once
     and each tile's height plane is matched to one of the game's live 260 x 260 textures (nvn_native.c
     hos_nvn_watched_textures: the list changes when the game makes or frees one). A tile's
     heights, ground ids and weights are three block-linear 260 x 260 x 4-byte planes in a row there. Writes go to all
     the tiles that hold a point (both levels of detail), then HOS_WRITTEN, so the renderer takes them up.
   - The brush is a ring the renderer draws on the ground at the aim point, at the brush's radius (vk_aa.cpp aa_brush).
   - Models: made with survivors_create_rotated, found again by name, removed with survivors_actor_remove.
   - Save: <level>\edits\actors.txt and <tile>.planes (the level folder: survivors_editor_level_dir), or
     Hyrule Survivors\editor\<map>\ with no level open.
   Logs: survivors: editor: */

#if defined(_WIN32)
#include "../third_party/zstd/lib/zstd.h"
#include "fol_cell.h"
#include <ctype.h>

int rx_option(int id, int otherwise);
void hos_oot_live_crawl(const char *line);
int hos_oot_discord_map(char *out, size_t cap);
int hos_mods_romfs(const char *rel, char *out, size_t cap);
extern const char *hos_romfs_dir;
int hos_gpu_pools(uint64_t (*out)[2], int max);
int hos_mouse_pointer(MkwVkPointer *out);
uint8_t *hos_guest_base(void);

#define ED_W 260
#define ED_PLANE 417792u
#define ED_TILES 1024
#define ED_ACTORS 4096   // (painted forests: the dressing runs had about 4200 actors)
#define ED_LIVE 800   // models made live at most: about 1300 live actors in all locks the game up (2026-12-17)
#define ED_UNDO 24
#define ED_STEP_TILES 24
#define ED_ASSETS 8192
#define ED_IDS 24
// (as Unity's Terrain tools: Raise or Lower (Shift lowers), Set Height (Shift samples), Smooth, Paint; then models)
enum { T_RAISE, T_HEIGHT, T_SMOOTH, T_PAINT, T_PLACE, T_SELECT, T_FOLIAGE, T_LEVEL, T_DESIGN, T_N };
static const char *const tool_names[T_N] = {"Raise/Lower", "Set Height", "Smooth", "Paint", "Place", "Select", "Foliage", "Level options", "Level design"};
static void sketch_panels(void);   // survivors_sketch.inc
static void sketch_flyout(float *y, float x0, float x1);
static int sketch_over(double fx, double fy);
static void sketch_tick(int on, double fx, double fy, int ptr_ok, int lmb, int click, int over_ui);
static int sketch_act(int a);
static void sketch_undo(int back);
static int sketch_open(void);
static void sketch_close(void);
static void sketch_keys(void);
enum { G_SELECT, G_MOVE, G_ROTATE, G_SCALE };   // the Select tool's mode: Unity's Q W E R
static const char *const gizmo_names[4] = {"Select (Q)", "Move (W)", "Turn (E)", "Size (R)"};
enum { EB_A = 0, EB_B, EB_X, EB_Y, EB_LS, EB_RS, EB_L, EB_R, EB_ZL, EB_ZR, EB_PLUS, EB_MINUS, EB_LEFT, EB_UP, EB_RIGHT, EB_DOWN };   // nn_hid.c's B_*

typedef struct {
    char name[32];
    float x0, z0, size, step;   // the tile's corner (min x, min z), its side, metres a texel
    uint64_t addr;              // guest address of the heights plane; 0 not found
    uint64_t serial;            // the game's texture there (hos_nvn_watched_textures)
    uint64_t paddr, pserial;    // the ids and weights texture (ids, weights + ED_PLANE) and its serial; paddr 0 not found
    int mine_paint;             // mine holds the ids and weights too
    int paint, twin;            // paint: the ids and weights planes matched too; twin: its heights match another tile's (not edited)
    int paint_tries;            // the ids and weights not matched yet: looked at again (each 0.25 s, 40 times)
    uint8_t sig[8];             // its first 8 bytes as its file has them (a flat template marks each tile's: make_flat_zone.py)
    uint8_t *mine;              // the planes as the editor left them (edited tiles only): put back if the game loads the tile again
    float lo, hi;               // the heights the game draws it between (.tscb record +0x9c): the brush keeps inside them
} EdTile;
typedef struct {
    float pos[3], rot[3], scale, size[3];
} RecHome;
typedef struct {
    char name[64];
    float pos[3], rot[3], scale;
    uint64_t actor;
    int tries, remake;
    int64_t made_at, looked_at;
    float made_pos[3];   // where the last one was made (looked for there)
    int painted;         // put by the Foliage tool: not in Select's list or picked by a click; painted away (Shift)
    float asked[3];      // slot_move: the last place asked of the game's move-next field, and when
    int64_t asked_at;
    int chosen;          // in Select's choice (sel: the one with the handles)
    int group;           // 0 none, else 1 .. ED_ACTORS
    uint64_t hash;       // its Banc Hash (actors.txt h<hex>); 0: the Banc build makes one
    int bake;            // Bakeable in the Banc (actors.txt bake): a real map's model that keeps its light entry
    int banc;            // in the level's Banc file at this load: looked for, never made (survivors_custom.c banc_built.txt)
    uint64_t rec;        // a Banc model drawn from its record (recs_find): shown or hidden there; 0 none
    RecHome home;        // where its record draws it: where the map loaded it (the game keeps that place)
    int fixed;           // actors.txt fixed: drawn, never chosen, moved or removed (a real map's big or outer model)
} EdActor;
// an undo step: the tiles' planes before a stroke, or (models) the placed models before a change
typedef struct { int n; int16_t tile[ED_STEP_TILES]; uint8_t *data[ED_STEP_TILES], planes[ED_STEP_TILES]; EdActor *acts; int acts_n, models; uint8_t *fol; size_t fol_bytes; } EdStep;
// a model made and then given up before it was found (moved, deleted, a preview gone): removed when it turns up
typedef struct { char name[64]; float pos[3]; int64_t until; } EdOrphan;
typedef struct { float x0, y0, x1, y1; int action; } EdHit;

static SRWLOCK ed_lock = SRWLOCK_INIT;
static volatile int ed_on, ed_toggle_asked;
static int play_asked;             // Play it: once the editor is shut, the level laid again and started again (play_now)
static int64_t replay_at;          // Play it asked: the level's tiles are searched only once the restarted map serves them
static volatile uint64_t ed_pad_now;     // the pad's buttons this read (nn_hid.c), in nn_hid.c's B_* bits
static volatile int ed_typing;           // the keys are typed: 1 into the asset search box, 2 into the level's name, 3 into the Design request

static uint32_t ed_ofs[ED_W][ED_W];      // byte of texel (row z, column x) in a plane, block linear
static EdTile tiles[ED_TILES];
static int tile_n, tiles_looked;
static char ed_map[64], ed_scene[64];
static EdStep undo[ED_UNDO], redo[ED_UNDO], stroke;
static int undo_n, redo_n, stroking;
static EdActor acts[ED_ACTORS];
static int act_n, sel = -1;
static EdActor ghost;                    // Place's preview: the model picked, at the pointer, turned and sized as it will be
static float place_rot, place_scale = 1; // Place: the next model's turn (radians) and size
static int sel_top, sel_shown[ED_ACTORS * 2], sel_shown_n;   // Select's list: a model's index, or -group for a group's picture
static uint8_t grp_open[ED_ACTORS + 1];                     // a group's models listed after its picture
static int gm_first[ED_ACTORS + 1], gm_n[ED_ACTORS + 1], gm_last[ED_ACTORS + 1], gm_next[ED_ACTORS];
static uint8_t gm_match[ED_ACTORS + 1], gm_all[ED_ACTORS + 1];   // a member matches the search; each member chosen
static int g_was, g_click;                                  // G held; a click while it was held (no group made at its release)
static EdOrphan orphans[48];
static int orphan_n;
static int tmpl_ids[ED_IDS], tmpl_n;     // the zone's ground ids (its template's template.ini ids=), most used first
static float tmpl_pct[ED_IDS];
static int tool = T_RAISE, unsaved;
// Foliage: models painted many at a time (a set of up to 8, picked from the list), so many per 100 m2 under the brush,
// each turned at random and sized within the spread; and the game's ground foliage (grass, moss, stones, undergrowth),
// painted into a layer of 2 m cells that the level keeps (foliage.bin) and that a save writes into the level's own
// foliage files: it shows from the next load
#define FOL_SET 8
#define FOL_KINDS 4
#define FOL_CELL 2.0f
static char fol_set[FOL_SET][64];
static int fol_n, fol_stroking;
static float fol_density = 3, fol_spread = 0.3f, fol_gdensity = 0.6f;
static int fol_size[FOL_KINDS][2] = {{100, 100}, {100, 100}, {100, 100}, {100, 100}};   // each kind's size range in %: matches survivors_bake.c
static int fol_ground[FOL_KINDS];
static const char *const fol_ground_names[FOL_KINDS] = {"Grass", "Moss", "Stones", "Undergrowth"};
static uint8_t *fol_grid[FOL_KINDS];   // each 2 m cell's thickness (0 none .. 255 full), rows z
static uint8_t *fol_szg[FOL_KINDS];    // each 2 m cell's size range in FOL_SIZE_STEP %: w x h lo, then w x h hi (0 unset)
static float fol_x0, fol_z0;           // the layer's corner (the tiles' min x, min z)
static int fol_w, fol_h;               // its cells across and down
static int fol_edited;                 // a cell painted since the load: foliage.bin written at a save
static uint32_t fol_rng = 0x9e3779b9u;
static float fol_rand(void) {   // 0 .. 1
    fol_rng ^= fol_rng << 13, fol_rng ^= fol_rng >> 17, fol_rng ^= fol_rng << 5;
    return (fol_rng >> 8) * (1.0f / 16777216.0f);
}
static float radius = 6, strength = 4, lift;
// the brush's hardness: the share of its radius at full strength, the rest falling off as a cosine (0: all falloff, a
// smooth hill; 1: a hard edge, a cliff as steep as one texel to the next)
static float hardness = 0;
static int paint_id = 42, snap = 1;
static int ids_n, ids_list[ED_IDS], ids_count[ED_IDS];
static char (*assets)[64];
static int asset_n, asset_pick = -1, asset_top;
// the catalogue (editor_thumbs\catalog.tsv, triforce-tools make_catalog.py): each model's kind, size and the game areas
// whose maps place it; the Place list's filters. Kinds and areas in make_catalog.py's order
static int8_t *asset_kind;     // -1 not in the catalogue
static float *asset_size;      // its largest side, metres; < 0 not read
static uint64_t *asset_areas;  // bit k: AREAS[k]'s maps place it
static float (*asset_box)[6];   // its model's box in its own metres, low x y z, high x y z (catalog.tsv)
static uint64_t *asset_cells;  // a 4x4x4 grid over asset_box, bit x + 4y + 16z where the mesh reaches; 0: no box
typedef struct { float box[6]; uint8_t n[3]; const uint8_t *bits; } PickGrid;
static PickGrid *asset_grid;   // pick_cells.bin (make_catalog.py): the surface on cells of about 0.5 m, bit x + n0 (y + n1 z); n[0] 0: none
static uint8_t *asset_coll;    // 0 not known, 1 a body of its own (solid once made), 2 a shape only (solid from the next load:
                               // baked at a save), 3 nothing solid (not in Place; in Foliage when a plant or a rock: ivy, pebbles)
static int catalog_n;
static const char *const kind_names[] = {"Rocks", "Cliffs & walls", "Ramps & stairs", "Paths & floors", "Trees & plants", "Ruins & pillars",
                                         "Temple & castle", "Buildings", "Fences & gates", "Water & lava", "Graves & bones", "Lights",
                                         "Switches & devices", "Props", "Other"};
#define KIND_N ((int)(sizeof kind_names / sizeof *kind_names))
static const char *const area_names[] = {"BottomOfTheWell", "DeathMountainCrater", "DeathMountainTrail", "DesertColossus", "DodongoCavern",
                                         "DreamWorld", "FireTemple", "ForestTemple", "GanonCastle", "GerudoFortress", "GerudoTrainingGround",
                                         "GerudoValley", "GoronCity", "Graveyard", "HountedWasteland", "HyruleCastle", "HyruleField",
                                         "IceCavern", "InsideGanonCastle", "InsideJabuJabuBelly", "InsideTheDekuTree", "KakarikoVillage",
                                         "KokiriForest", "LostWood", "Market", "SacredForestMeadow", "SageRoom", "ShadowTemple",
                                         "SpiritTemple", "WaterTemple", "ZoraDomain", "ZoraFountain", "ZoraRiver"};
#define AREA_N ((int)(sizeof area_names / sizeof *area_names))
static const char *const size_names[] = {"Any", "S (under 2 m)", "M (2-10 m)", "L (10-40 m)", "XL (over 40 m)"};
static int f_zone = 1, f_kind = -1, f_size;   // Zone: 0 all, 1 this zone's areas, 2 + k area k; Kind: -1 all; Size: 0 any
static int chooser;                           // 0 the list, 1 the Zone choices, 2 Kind's, 3 Size's (over the list)
static char search[48];
static int shown[ED_ASSETS], shown_n;
static float aim[3], set_height = 100;
static int lowering, gizmo = G_MOVE;
static int sampled;   // Set Height's height was sampled (Shift + click), else the first point of a stroke
static int aim_ok;
static double V[12], p00, p11;          // the view (world to camera, rows) and the projection's two scales
static int view_ok;
static char note[96];
static int64_t note_at;
static MkwVkEditor panel;                // what the renderer draws (hos_survivors_editor)
static int panel_on;
static volatile int cover_alpha;         // 0..255: black over the game while a level opened to edit loads
static int cover_done;                   // the cover went once this level: never back
static int cover_play;                   // 1: a level played (not edited) is covered until Link is on its spawn point
static int64_t spawn_put_at;
static volatile int64_t cover_set_at;    // when the cover went up: drawn 40 s at most, whatever the tick does
static int ai_hide_panels;
static EdHit hits[768];
static int hit_n;
static char level_dir[MAX_PATH];        // the open level's folder, "" none
static char lv_name[48], name_edit[48]; // its name (level.ini name=), and the name being typed (ed_typing 2)
static int level_edit;                  // 1 the level was opened to edit (the panels), 0 to play (its edits put in, no panels)
static int from_play;                   // 1 Play it started the level: the pause menu shows Back to Editor
static int spawn_pick;                  // 1: Link follows the pointer until a click
static float spawn_back[3], spawn_moved_to[3];
void hos_oot_link_to(const float at[3]);   // hos_main.c
static void spawn_cancel(void);
static volatile int level_wait;         // a level's tiles still to find (they stream in after the load): the tick tries
static int64_t level_seen_at;           // the first tick in play since the level was set
static volatile int ground_ok;          // the tiles are found: survivors_editor_ground answers
static int scfg_waves_was = -1, scfg_spawn_max_was;

static void say(const char *fmt, ...) {
    va_list a;
    va_start(a, fmt);
    vsnprintf(note, sizeof note, fmt, a);
    va_end(a);
    note_at = hos_now_ns();
    hos_log("survivors: editor: %s", note);
}

/* ---- tiles ---- */

static void ofs_init(void) {
    static int done;
    if (done) return;
    done = 1;
    const int BH = 16, WG = (ED_W * 4 + 63) / 64;
    for (int y = 0; y < ED_W; y++)
        for (int x = 0; x < ED_W; x++) {
            const int xb = 4 * x;
            const int gob = ((xb % 64) / 32) * 256 + ((y % 8) / 4) * 128 + ((xb % 32) / 16) * 64 + ((y % 4) / 2) * 32 + (y % 2) * 16 + (xb % 16);
            ed_ofs[y][x] = (uint32_t)((((y / (8 * BH)) * WG + xb / 64) * (512 * BH) + ((y % (8 * BH)) / 8) * 512 + gob));
        }
}
static uint8_t *gptr(uint64_t a) { return hos_guest_base() + a; }
static float *hp(const EdTile *t, int z, int x) { return (float *)gptr(t->addr + ed_ofs[z][x]); }
static uint8_t *idp(const EdTile *t, int z, int x) { return gptr(t->paddr + ed_ofs[z][x]); }
static uint8_t *wtp(const EdTile *t, int z, int x) { return gptr(t->paddr + ED_PLANE + ed_ofs[z][x]); }
static uint8_t *plane(const EdTile *t, int k) { return gptr(k ? t->paddr + (uint64_t)(k - 1) * ED_PLANE : t->addr); }   // 0 heights, 1 ids, 2 weights
static int planes_n(const EdTile *t) { return t->paint ? 3 : 1; }
static void planes_get(const EdTile *t, uint8_t *to, int n) {
    for (int k = 0; k < n; k++) memcpy(to + (size_t)k * ED_PLANE, plane(t, k), ED_PLANE);
}
static void planes_set(const EdTile *t, const uint8_t *from, int n) {
    for (int k = 0; k < n; k++) memcpy(plane(t, k), from + (size_t)k * ED_PLANE, ED_PLANE);
}
// still where it was found: the game unloads tiles and loads them again elsewhere, and what was there may be something else
static int tile_live(const EdTile *t) { return t->addr && !t->twin && !memcmp(gptr(t->addr), t->sig, 8); }
static void tile_keep(EdTile *t) {   // the editor's copy of an edited tile, as it is now
    if (!tile_live(t)) return;
    if (!t->mine) t->mine = (uint8_t *)malloc(3 * (size_t)ED_PLANE);
    if (t->mine) planes_get(t, t->mine, planes_n(t)), t->mine_paint = t->paint;
}

static uint8_t *read_file(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = sz > 0 && sz < (1L << 28) ? (uint8_t *)malloc((size_t)sz) : NULL;
    if (b && fread(b, 1, (size_t)sz, f) != (size_t)sz) free(b), b = NULL;
    fclose(f);
    if (b) *n = (size_t)sz;
    return b;
}
static int romfs_path(const char *rel, char *out, size_t cap) {
    if (hos_mods_romfs(rel, out, cap)) return 1;
    snprintf(out, cap, "%s/%s", hos_romfs_dir ? hos_romfs_dir : "romfs", rel);
    return GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES;
}
static uint32_t rd32(const uint8_t *b, size_t at) { uint32_t v; memcpy(&v, b + at, 4); return v; }
static float rdf(const uint8_t *b, size_t at) { float v; memcpy(&v, b + at, 4); return v; }
// survivors_scroll.c: a terrain map's side in metres, its biggest tile's (TerrainArc/<map>.tscb as served now), 0 unread
float survivors_map_size(const char *map) {
    char rel[MAX_PATH], path[MAX_PATH];
    size_t n = 0;
    snprintf(rel, sizeof rel, "TerrainArc/%s.tscb", map);
    uint8_t *d = romfs_path(rel, path, sizeof path) ? read_file(path, &n) : NULL;
    if (!d || n < 0x80) return free(d), 0;
    const float scale = rdf(d, 0x10);
    const uint32_t areas = rd32(d, 0x38), arr = 0x78 + rd32(d, 0x78);
    float side = 0;
    for (uint32_t i = 0; i < areas && arr + 4 * i + 4 <= n; i++) {
        const uint32_t a = arr + 4 * i + rd32(d, arr + 4 * i);
        if (a + 12 <= n && rdf(d, a + 8) * scale > side) side = rdf(d, a + 8) * scale;
    }
    free(d);
    return side;
}
// A tile file (.hght, .mate): 20-byte head (sizes at +12, +16), one zstd frame
static uint8_t *tile_raw(const char *rel, size_t *n) {
    char path[MAX_PATH];
    size_t sz = 0;
    uint8_t *f = romfs_path(rel, path, sizeof path) ? read_file(path, &sz) : NULL;
    if (!f || sz < 20) return free(f), NULL;
    const uint32_t usz = rd32(f, 12), csz = rd32(f, 16);
    uint8_t *raw = usz && usz < (64u << 20) && 20 + (size_t)csz <= sz ? (uint8_t *)malloc(usz) : NULL;
    if (raw && ZSTD_decompress(raw, usz, f + 20, csz) != usz) free(raw), raw = NULL;
    free(f);
    if (raw) *n = usz;
    return raw;
}
// The map for the scene: a TerrainArc/<map>.tscb whose name less its _NN is the scene's start (DeathMountainTrail_01 for
// DeathMountainTrail_Child); the ini's editor_map= or the level's map first
static int pick_map(void) {
    if (ed_map[0]) return 1;
    if (!hos_oot_discord_map(ed_scene, sizeof ed_scene)) return 0;
    char pat[MAX_PATH], best[64] = "";
    snprintf(pat, sizeof pat, "%s/TerrainArc/*.tscb", hos_romfs_dir ? hos_romfs_dir : "romfs");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    size_t best_len = 0;
    do {
        char stem[64];
        snprintf(stem, sizeof stem, "%s", fd.cFileName);
        char *dot = strstr(stem, ".tscb");
        if (dot) *dot = 0;
        char base[64];
        snprintf(base, sizeof base, "%s", stem);
        char *us = strrchr(base, '_');
        if (us && isdigit((unsigned char)us[1])) *us = 0;
        const size_t l = strlen(base);
        if (l > best_len && !strncmp(ed_scene, base, l)) best_len = l, snprintf(best, sizeof best, "%s", stem);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    if (!best[0]) return 0;
    snprintf(ed_map, sizeof ed_map, "%s", best);
    return 1;
}
static int cmp_u64(const void *a, const void *b) {
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}
static void tmpl_ids_load(void) {   // (survivors_custom.c: the custom level's template folder)
    const char *survivors_custom_files(void);
    tmpl_n = 0;
    const char *d = survivors_custom_files();
    if (!d[0]) return;
    char path[MAX_PATH], line[512];
    snprintf(path, sizeof path, "%s\\template.ini", d);
    FILE *f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f))
        if (!strncmp(line, "ids=", 4))
            for (char *p = line + 4; *p && tmpl_n < ED_IDS;) {
                int id;
                float pct = 0;
                int used = 0;
                if (sscanf(p, "%d:%f%n", &id, &pct, &used) < 1 || !used) break;
                if (id >= 0 && id < 256) tmpl_ids[tmpl_n] = id, tmpl_pct[tmpl_n++] = pct;
                p += used;
                if (*p == ',') p++;
            }
    fclose(f);
}
static void count_ids(void) {
    static int count[256];
    memset(count, 0, sizeof count);
    for (int i = 0; i < tile_n; i++) {
        if (!tiles[i].addr || !tiles[i].paint) continue;
        for (int z = 2; z < ED_W - 2; z += 2)
            for (int x = 2; x < ED_W - 2; x += 2) count[idp(&tiles[i], z, x)[0]]++;
    }
    ids_n = 0;
    for (int k = 0; k < tmpl_n && ids_n < ED_IDS; k++) ids_list[ids_n] = tmpl_ids[k], ids_count[ids_n++] = count[tmpl_ids[k]];
    for (int k = ids_n; k < ED_IDS; k++) {
        int best = -1;
        for (int id = 0; id < 255; id++)
            if (id != 127 && count[id] && (best < 0 || count[id] > count[best])) {
                int dup = 0;
                for (int j = 0; j < ids_n; j++) dup |= ids_list[j] == id;
                if (!dup) best = id;
            }
        if (best < 0) break;
        ids_list[ids_n] = best, ids_count[ids_n++] = count[best];
    }
}
void hos_nvn_watch_textures_at(int list, uint32_t w, uint32_t h, uint64_t size);
int hos_nvn_watched_textures_at(int list, uint64_t (*out)[2], int max, uint32_t *gen);
static uint64_t ptex[2048][2];   // the live ids and weights textures (list 1) at the last match
static int ptex_n;
enum { CMP = 65536 };               // the bytes compared: the first 64 KB of the heights plane (the first 8 are the key)
static uint8_t *planes[ED_TILES];   // each tile's first CMP bytes of its heights plane, from its file
static uint32_t tex_gen;            // the texture list's count at the last match
static int tex_open;                // the game's tile textures no tile matched at the last match (their data not in yet, or another map's)
static int tex_fresh;               // the textures the last match gave a tile
static int mem_ok(uint64_t at, size_t n) {
    for (uint64_t a = at; a < at + n;) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery(gptr(a), &mi, sizeof mi) || mi.State != MEM_COMMIT || !mi.Protect || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return 0;
        a = (uint64_t)((uint8_t *)mi.BaseAddress + mi.RegionSize - hos_guest_base());
    }
    return 1;
}
static int tiles_index(void) {   // the map's tiles from its .tscb, once a map
    static char idx_map[sizeof ed_map];
    if (tile_n && !strcmp(idx_map, ed_map)) return 1;
    for (int i = 0; i < tile_n; i++) free(tiles[i].mine);
    for (int i = 0; i < ED_TILES; i++) free(planes[i]), planes[i] = NULL;
    tile_n = 0;
    char rel[MAX_PATH], path[MAX_PATH];
    snprintf(rel, sizeof rel, "TerrainArc/%s.tscb", ed_map);
    size_t n = 0;
    uint8_t *d = romfs_path(rel, path, sizeof path) ? read_file(path, &n) : NULL;
    if (!d || n < 0x80) return free(d), say("%s not read", rel), 0;
    const float scale = rdf(d, 0x10);
    const uint32_t areas = rd32(d, 0x38), arr = 0x78 + rd32(d, 0x78);
    for (uint32_t i = 0; i < areas && tile_n < ED_TILES && arr + 4 * i + 4 <= n; i++) {
        const uint32_t a = arr + 4 * i + rd32(d, arr + 4 * i);
        if (a + 0x64 > n) continue;
        const uint32_t s = a + 0x60 + rd32(d, a + 0x60);
        if (s >= n) continue;
        EdTile *t = &tiles[tile_n];
        memset(t, 0, sizeof *t);
        snprintf(t->name, sizeof t->name, "%.*s", (int)strnlen((const char *)d + s, n - s), (const char *)d + s);
        const float cx = rdf(d, a) * scale, cz = rdf(d, a + 4) * scale;
        t->size = rdf(d, a + 8) * scale, t->x0 = cx - t->size / 2, t->z0 = cz - t->size / 2, t->step = t->size / 256;
        t->lo = rdf(d, a + 0x9c) * 800, t->hi = rdf(d, a + 0xa0) * 800;
        if (!(t->hi > t->lo)) t->lo = -1e9f, t->hi = 1e9f;
        snprintf(rel, sizeof rel, "TerrainArc/%s/%s.hght", ed_map, t->name);
        size_t rn = 0;
        uint8_t *raw = tile_raw(rel, &rn);
        if (!raw || rn < 0x30) { free(raw); continue; }
        const uint32_t g = 0x2c + rd32(raw, 0x2c);
        if (g + ED_PLANE > rn) { free(raw); continue; }
        planes[tile_n] = (uint8_t *)malloc(CMP);
        memcpy(planes[tile_n], raw + g, CMP);
        memcpy(t->sig, raw + g, 8);
        free(raw);
        tile_n++;
    }
    free(d);
    snprintf(idx_map, sizeof idx_map, "%s", ed_map);
    return tile_n > 0;
}
static uint8_t *mate_raw(const EdTile *t) {   // the tile's .mate as its file has it (ids at 0x34, weights after); NULL none
    char rel[MAX_PATH];
    snprintf(rel, sizeof rel, "TerrainArc/%s/%s.mate", ed_map, t->name);
    size_t rn = 0;
    uint8_t *raw = tile_raw(rel, &rn);
    if (raw && rn < 0x34 + 2 * (size_t)ED_PLANE) free(raw), raw = NULL;
    return raw;
}
// the live ids and weights texture whose planes are the tile's .mate, not another tile's; of several, the one made
// nearest after the heights texture (serial)
static int paint_match(EdTile *t) {
    t->paddr = t->pserial = 0;
    if (t->twin) return 0;
    uint8_t *raw = mate_raw(t);
    if (!raw) return 0;
    int best = -1;
    for (int j = 0; j < ptex_n; j++) {
        const uint64_t at = ptex[j][0];
        int taken = 0;
        for (int i = 0; i < tile_n && !taken; i++) taken = &tiles[i] != t && tiles[i].paddr == at;
        if (taken || !mem_ok(at, 2 * (size_t)ED_PLANE) || memcmp(gptr(at), raw + 0x34, 4096) ||
            memcmp(gptr(at + ED_PLANE), raw + 0x34 + ED_PLANE, 4096))
            continue;
        const uint64_t d = ptex[j][1] - t->serial, bd = best < 0 ? 0 : ptex[best][1] - t->serial;
        if (best < 0 || d < bd) best = j;
    }
    free(raw);
    if (best < 0) return 0;
    t->paddr = ptex[best][0], t->pserial = ptex[best][1];
    hos_log("survivors: editor: tile %s: its ids and weights at %llx (%s, %lld textures after its heights)", t->name,
            (unsigned long long)t->paddr, t->paddr == t->addr + ED_PLANE ? "just after them" : "apart",
            (long long)(t->pserial - t->serial));
    return 1;
}
static const char *paint_why(const EdTile *t) {
    static char why[96];
    uint8_t *raw = mate_raw(t);
    if (!raw) return "no .mate";
    free(raw);
    snprintf(why, sizeof why, "none of the %d live ids and weights textures is it", ptex_n);
    return why;
}
static void tile_marked(EdTile *t);
static int paint_file_put(EdTile *t);
// each of the game's live tile textures to its tile: a tile keeps its texture while the game keeps it, a new texture is matched by its heights
static int find_tiles(void) {
    tiles_looked = 1;
    ofs_init();
    if (!pick_map()) return tile_n = 0, say("no terrain map for scene %s", ed_scene), 0;
    if (!tiles_index()) return 0;
    hos_nvn_watch_textures_at(0, ED_W, ED_W, ED_PLANE);
    hos_nvn_watch_textures_at(1, ED_W, ED_W, 2 * (uint64_t)ED_PLANE);
    ptex_n = hos_nvn_watched_textures_at(1, ptex, 2048, NULL);
    static uint64_t key[ED_TILES][2];   // first 8 bytes, tile
    for (int i = 0; i < tile_n; i++) memcpy(&key[i][0], planes[i], 8), key[i][1] = (uint64_t)i;
    qsort(key, (size_t)tile_n, sizeof key[0], cmp_u64);
    static uint64_t tex[2048][2];
    static uint8_t used[2048];
    const int tn = hos_nvn_watched_textures_at(0, tex, 2048, &tex_gen);
    memset(used, 0, sizeof used);
    int lost = 0, fresh = 0, back = 0;
    for (int i = 0; i < tile_n; i++) {
        EdTile *t = &tiles[i];
        t->twin = 0;
        if (!t->addr) continue;
        int j = 0;
        while (j < tn && (tex[j][0] != t->addr || tex[j][1] != t->serial)) j++;
        if (j < tn) used[j] = 1;
        else t->addr = 0, t->paint = 0, t->paint_tries = 0, t->paddr = 0, lost++;
        if (t->addr && t->paddr) {   // its ids and weights texture freed: looked for again
            int k = 0;
            while (k < ptex_n && (ptex[k][0] != t->paddr || ptex[k][1] != t->pserial)) k++;
            if (k == ptex_n) t->paddr = 0, t->paint = 0, t->paint_tries = 1;
        }
    }
    tex_open = 0;
    for (int j = 0; j < tn; j++) {
        if (used[j]) continue;
        const uint64_t at = tex[j][0];
        int matched = 0;
        if (mem_ok(at, CMP)) {
            uint64_t v;
            memcpy(&v, gptr(at), 8);
            uint64_t probe[2] = {v, 0};
            const uint64_t (*hit)[2] = bsearch(probe, key, (size_t)tile_n, sizeof key[0], cmp_u64);
            while (hit && hit > key && hit[-1][0] == v) hit--;
            for (; hit && hit < key + tile_n && (*hit)[0] == v; hit++) {
                EdTile *t = &tiles[(*hit)[1]];
                if (memcmp(gptr(at), planes[(*hit)[1]], CMP)) continue;
                matched = 1;
                if (t->addr) { t->twin = 1; continue; }
                t->addr = at, t->serial = tex[j][1], t->paint = -1, fresh++;
            }
        }
        tex_open += !matched;
    }
    // a texture whose heights are two tiles': twins, left alone
    for (int i = 0; i < tile_n; i++)
        for (int j = i + 1; j < tile_n; j++)
            if (tiles[i].addr && tiles[i].addr == tiles[j].addr) tiles[i].twin = tiles[j].twin = 1;
    int found = 0, painted = 0;
    for (int i = 0; i < tile_n; i++) {
        EdTile *t = &tiles[i];
        if (!t->addr) continue;
        found++;
        if (t->paint < 0) {   // a new texture: its ground ids and weights are the next two planes, checked against the .mate
            t->paint = paint_match(t);
            t->paint_tries = !t->paint && !t->twin;
            if (t->mine && !t->twin && mem_ok(t->addr, ED_PLANE)) {   // the game loaded an edited tile anew: the editor's edits put back
                planes_set(t, t->mine, t->paint && t->mine_paint ? 3 : 1);
                tile_marked(t);
                back++;
            }
        } else if (t->paint_tries) {   // (the game may write the ids and weights after the heights)
            t->paint = paint_match(t);
            if (t->paint) {
                hos_log("survivors: editor: tile %s: its ids and weights came in after %d looks", t->name, t->paint_tries);
                t->paint_tries = 0;
                if (t->mine && t->mine_paint) {
                    memcpy(plane(t, 1), t->mine + ED_PLANE, 2 * (size_t)ED_PLANE);
                    tile_marked(t);
                } else if (paint_file_put(t)) tile_keep(t);
            } else if (++t->paint_tries > 40) {
                t->paint_tries = 0;
                hos_log("survivors: editor: tile %s: its ids and weights do not match its .mate (%s): no Paint on it", t->name, paint_why(t));
            }
        }
        painted += t->paint && !t->twin;
        tex_open += t->paint_tries > 0;
    }
    if (back) hos_log("survivors: editor: %d edited tiles put back", back);
    static int said;
    tex_fresh = fresh;
    if (fresh || lost || !said) {
        said = 1, count_ids();
        say("map %s: %d tiles, %d of the game's %d tile textures matched (%d with paint; %d new, %d gone)", ed_map, tile_n, found, tn,
            painted, fresh, lost);
    }
    return found;
}
static int tile_has(const EdTile *t, double x, double z) {
    return tile_live(t) && x >= t->x0 && x <= t->x0 + t->size && z >= t->z0 && z <= t->z0 + t->size;
}
// heights at a point: the finest tile there, bilinear over its texel corners (texel i at x0 + (i - 2) * step)
static double tile_height(const EdTile *t, double x, double z) {
    const double fx = (x - t->x0) / t->step + 2, fz = (z - t->z0) / t->step + 2;
    int ix = (int)floor(fx), iz = (int)floor(fz);
    if (ix < 0) ix = 0;
    if (iz < 0) iz = 0;
    if (ix > ED_W - 2) ix = ED_W - 2;
    if (iz > ED_W - 2) iz = ED_W - 2;
    const double tx = fx - ix, tz = fz - iz;
    return 800.0 * (*hp(t, iz, ix) * (1 - tx) * (1 - tz) + *hp(t, iz, ix + 1) * tx * (1 - tz) + *hp(t, iz + 1, ix) * (1 - tx) * tz +
                    *hp(t, iz + 1, ix + 1) * tx * tz);
}
static const EdTile *finest_at(double x, double z) {
    const EdTile *best = NULL;
    for (int i = 0; i < tile_n; i++)
        if (tile_has(&tiles[i], x, z) && (!best || tiles[i].size < best->size)) best = &tiles[i];
    return best;
}
// the ground as the game draws it: the drawn mesh's corners from the finest tile (fol_cell.h FOL_DRAWN_STEP)
static int ground_at(double x, double z, float *out) {
    const double gx = floor(x / FOL_DRAWN_STEP), gz = floor(z / FOL_DRAWN_STEP), u = x / FOL_DRAWN_STEP - gx, v = z / FOL_DRAWN_STEP - gz;
    double h[2][2];
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            const double cx = (gx + i) * FOL_DRAWN_STEP, cz = (gz + j) * FOL_DRAWN_STEP;
            const EdTile *t = finest_at(cx, cz);
            if (!t) {
                const EdTile *best = finest_at(x, z);
                if (!best) return 0;
                *out = (float)tile_height(best, x, z);
                return 1;
            }
            h[j][i] = tile_height(t, cx, cz);
        }
    *out = (float)fol_drawn_tri(h[0][0], h[0][1], h[1][0], h[1][1], u, v);
    return 1;
}

/* ---- undo ---- */

static void step_free(EdStep *s) {
    for (int i = 0; i < s->n; i++) free(s->data[i]);
    s->n = 0;
    free(s->acts), s->acts = NULL, s->acts_n = 0, s->models = 0;
    free(s->fol), s->fol = NULL, s->fol_bytes = 0;
}
static int fol_snap(EdStep *s) {   // the ground foliage's 4 layers as they are, into s
    const size_t plane_bytes = (size_t)fol_w * fol_h;
    if (!fol_grid[0] || !fol_szg[0] || !plane_bytes || !(s->fol = (uint8_t *)malloc(3 * FOL_KINDS * plane_bytes))) return 0;
    for (int k = 0; k < FOL_KINDS; k++)
        memcpy(s->fol + 3 * k * plane_bytes, fol_grid[k], plane_bytes), memcpy(s->fol + (3 * k + 1) * plane_bytes, fol_szg[k], 2 * plane_bytes);
    s->fol_bytes = 3 * FOL_KINDS * plane_bytes;
    return 1;
}
static void models_restore(Ctx *c, const EdActor *src, int n);   // (below, with the models)
static int models_snap(EdStep *s) {   // the placed models as they are, into s
    s->models = 1, s->acts_n = act_n;
    s->acts = (EdActor *)malloc(sizeof(EdActor) * (size_t)(act_n ? act_n : 1));
    if (!s->acts) return s->models = 0, 0;
    memcpy(s->acts, acts, sizeof(EdActor) * (size_t)act_n);
    return 1;
}
static void step_take(EdStep *s, int ti) {   // the tile's three planes as they are, once a step
    for (int i = 0; i < s->n; i++)
        if (s->tile[i] == ti) return;
    if (s->n >= ED_STEP_TILES) return;
    uint8_t *b = (uint8_t *)malloc(3 * (size_t)ED_PLANE);
    if (!b) return;
    const int n = planes_n(&tiles[ti]);
    planes_get(&tiles[ti], b, n);
    s->tile[s->n] = (int16_t)ti, s->planes[s->n] = (uint8_t)n, s->data[s->n++] = b;
}
static void tile_marked(EdTile *t) {
    HOS_WRITTEN(gptr(t->addr), ED_PLANE);
    if (t->paint) HOS_WRITTEN(gptr(t->paddr), 2 * (size_t)ED_PLANE);
}
static void fol_live_area(float x0, float z0, float x1, float z1, int mask, int only_on);
static void fol_live_all(int only_on);
static void step_swap(Ctx *c, EdStep *from, EdStep *to) {   // puts from's planes (or models) back; to gets the ones they replace
    step_free(to);
    if (from->models || from->fol) {
        if (from->models) models_snap(to), models_restore(c, from->acts, from->acts_n);
        if (from->fol && from->fol_bytes == 3 * FOL_KINDS * (size_t)fol_w * fol_h && fol_snap(to)) {
            int x0 = fol_w, z0 = fol_h, x1 = -1, z1 = -1, mask = 0;
            for (int k = 0; k < FOL_KINDS; k++) {
                const size_t plane = (size_t)fol_w * fol_h;
                const uint8_t *was = from->fol + 3 * k * plane, *was_sz = was + plane;
                for (int z = 0; z < fol_h; z++)
                    for (int x = 0; x < fol_w; x++)
                        if (was[(size_t)z * fol_w + x] != fol_grid[k][(size_t)z * fol_w + x] || was_sz[(size_t)z * fol_w + x] != fol_szg[k][(size_t)z * fol_w + x] ||
                            was_sz[plane + (size_t)z * fol_w + x] != fol_szg[k][plane + (size_t)z * fol_w + x]) {
                            mask |= 1 << k;
                            x0 = x < x0 ? x : x0, x1 = x > x1 ? x : x1, z0 = z < z0 ? z : z0, z1 = z > z1 ? z : z1;
                        }
                memcpy(fol_grid[k], was, plane), memcpy(fol_szg[k], was_sz, 2 * plane);
            }
            fol_edited = 1;
            if (mask)
                fol_live_area(fol_x0 + x0 * FOL_CELL - 2, fol_z0 + z0 * FOL_CELL - 2, fol_x0 + (x1 + 1) * FOL_CELL + 2, fol_z0 + (z1 + 1) * FOL_CELL + 2,
                              mask, 0);
        }
        step_free(from);
        return;
    }
    for (int i = 0; i < from->n; i++) {
        EdTile *t = &tiles[from->tile[i]];
        if (!tile_live(t)) continue;
        step_take(to, from->tile[i]);
        planes_set(t, from->data[i], from->planes[i] < planes_n(t) ? from->planes[i] : planes_n(t));
        tile_marked(t), tile_keep(t);
    }
    step_free(from);
}
static void painted_to_ground(void) {
    for (int i = 0; i < act_n; i++) {
        float g;
        if (!acts[i].painted || !ground_at(acts[i].pos[0], acts[i].pos[2], &g) || fabsf(g - acts[i].pos[1]) < 0.02f) continue;
        acts[i].pos[1] = g, acts[i].remake = 1, unsaved = 1;
    }
}
static void stroke_end(void) {
    if (!stroking) return;
    stroking = 0;
    painted_to_ground();
    if (!stroke.n) return;
    for (int i = 0; i < stroke.n; i++) tile_keep(&tiles[stroke.tile[i]]);   // (the editor's copy, at the stroke's end)
    if (undo_n == ED_UNDO) {
        step_free(&undo[0]);
        memmove(&undo[0], &undo[1], sizeof undo[0] * (ED_UNDO - 1));
        memset(&undo[ED_UNDO - 1], 0, sizeof undo[0]);
        undo_n--;
    }
    undo[undo_n++] = stroke;
    memset(&stroke, 0, sizeof stroke);
    for (int i = 0; i < redo_n; i++) step_free(&redo[i]);
    redo_n = 0;
    unsaved = 1;
}
// before a change to the models and (fol) the ground foliage: one undo step holding them as they are
static void models_fol_step(int models, int fol) {
    stroke_end();
    EdStep s;
    memset(&s, 0, sizeof s);
    if (models && !models_snap(&s)) models = 0;
    if (fol && !fol_snap(&s)) fol = 0;
    if (!models && !fol) {
        step_free(&s);
        return;
    }
    if (undo_n == ED_UNDO) {
        step_free(&undo[0]);
        memmove(&undo[0], &undo[1], sizeof undo[0] * (ED_UNDO - 1));
        memset(&undo[ED_UNDO - 1], 0, sizeof undo[0]);
        undo_n--;
    }
    undo[undo_n++] = s;
    for (int i = 0; i < redo_n; i++) step_free(&redo[i]);
    redo_n = 0;
    unsaved = 1;
}
static void models_step(void) { models_fol_step(1, 0); }
static int ai_undo_pair(Ctx *c, int back);
static void do_undo(Ctx *c, int back) {
    stroke_end();
    if (ai_undo_pair(c, back)) return;
    EdStep *from = back ? undo : redo, *to = back ? redo : undo;
    int *fn = back ? &undo_n : &redo_n, *tn = back ? &redo_n : &undo_n;
    if (!*fn || *tn >= ED_UNDO) return;
    EdStep tmp;
    memset(&tmp, 0, sizeof tmp);
    step_swap(c, &from[*fn - 1], &tmp);
    memset(&from[--*fn], 0, sizeof from[0]);
    to[(*tn)++] = tmp;
    unsaved = 1;
    fol_live_all(1);   // (grass on the ground as it is again)
    painted_to_ground();
    say(back ? "undone" : "redone");
}

/* ---- the brush ---- */

// value noise 0..1 at a world point (scale in m), the same every run: the soft brushes' uneven edge
static float ed_hash(int x, int z, int seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)z * 668265263u + (uint32_t)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xffffff) / 16777216.0f;
}
static float ed_noise(double x, double z, double scale, int seed) {
    const double fx = x / scale, fz = z / scale;
    const int ix = (int)floor(fx), iz = (int)floor(fz);
    double tx = fx - ix, tz = fz - iz;
    tx = tx * tx * (3 - 2 * tx), tz = tz * tz * (3 - 2 * tz);
    const double a = ed_hash(ix, iz, seed), b = ed_hash(ix + 1, iz, seed), c = ed_hash(ix, iz + 1, seed), d = ed_hash(ix + 1, iz + 1, seed);
    return (float)((a * (1 - tx) + b * tx) * (1 - tz) + (c * (1 - tx) + d * tx) * tz);
}
// the falloff past the hard part made uneven (two octaves of noise, 3 m and 1 m): 1 inside, 0 at the edge as before,
// the edge pushed in and out by up to a third of the soft band; hardness 100 % keeps a clean edge
static double soft_edge(double f, double wx, double wz) {
    if (f >= 1.0 || hardness > 0.995f) return f;
    const double n = 0.65 * ed_noise(wx, wz, 3.0, 11) + 0.35 * ed_noise(wx, wz, 1.0, 12) - 0.5;   // (about -0.5 .. 0.5)
    const double g = f + n * 0.7 * (1 - fabs(2 * f - 1) * 0.5);
    return g < 0 ? 0 : g > 1 ? 1 : g;
}
static double texel_share(const uint8_t id[4], const uint8_t w[4], int pid) {   // (0..1)
    double sum = 0, mine = 0;
    for (int i = 0; i < 4; i++)
        if (w[i] && id[i] != 127) sum += w[i], mine += id[i] == pid ? w[i] : 0;
    return sum > 0 ? mine / sum : 0;
}
// a texel's 4 ids and weights with id mixed in by a (0..1), as the game's own tiles blend (DeathMountainTrail_01:
// weights summing to 255, the largest first, unused slots id 127 weight 0): every other id's weight x (1 - a), id's
// + 255 a; at most 4 kept (the smallest dropped), rounded to sum 255
static void texel_mix(uint8_t id[4], uint8_t w[4], int pid, double a) {
    double wt[5];
    int ids[5], n = 0;
    double sum = 0;
    for (int i = 0; i < 4; i++)
        if (w[i] && id[i] != 127) sum += w[i];
    for (int i = 0; i < 4; i++)
        if (w[i] && id[i] != 127 && id[i] != pid) ids[n] = id[i], wt[n++] = w[i] / (sum > 0 ? sum : 255) * (1 - a);
    double mine = 0;
    for (int i = 0; i < 4; i++)
        if (w[i] && id[i] == pid) mine += w[i] / (sum > 0 ? sum : 255);
    if (sum <= 0) mine = 0;
    ids[n] = pid, wt[n++] = mine * (1 - a) + a;
    for (int i = 1; i < n; i++)   // (largest first)
        for (int j = i; j > 0 && wt[j] > wt[j - 1]; j--) {
            const double t = wt[j]; wt[j] = wt[j - 1], wt[j - 1] = t;
            const int u = ids[j]; ids[j] = ids[j - 1], ids[j - 1] = u;
        }
    if (n > 4) n = 4;
    while (n > 1 && wt[n - 1] * 255 < 2) n--;   // (a weight under 2 of 255: dropped)
    double keep = 0;
    for (int i = 0; i < n; i++) keep += wt[i];
    int left = 255;
    for (int i = 0; i < 4; i++) {
        if (i < n) {
            int v = i == n - 1 ? left : (int)lround(wt[i] / keep * 255);
            if (v > left) v = left;
            id[i] = (uint8_t)ids[i], w[i] = (uint8_t)v, left -= v;
        } else id[i] = 127, w[i] = 0;
    }
}

// every coarser tile's points in the box take the finest tile's height there, so all levels of detail draw one ground
static void coarse_follow(double ax, double az, double bx, double bz) {
    for (int ti = 0; ti < tile_n; ti++) {
        EdTile *t = &tiles[ti];
        if (!tile_live(t)) continue;
        int x0 = (int)ceil((ax - t->x0) / t->step) + 2, x1 = (int)floor((bx - t->x0) / t->step) + 2;
        int z0 = (int)ceil((az - t->z0) / t->step) + 2, z1 = (int)floor((bz - t->z0) / t->step) + 2;
        if (x0 < 0) x0 = 0;
        if (z0 < 0) z0 = 0;
        if (x1 > ED_W - 1) x1 = ED_W - 1;
        if (z1 > ED_W - 1) z1 = ED_W - 1;
        int any = 0;
        for (int z = z0; z <= z1; z++)
            for (int x = x0; x <= x1; x++) {
                if (z == 0 && x <= 1) continue;   // (the tile's mark)
                const double wx = t->x0 + (x - 2) * t->step, wz = t->z0 + (z - 2) * t->step;
                const EdTile *f = finest_at(wx, wz);
                if (!f || f->size >= t->size) continue;
                double v = tile_height(f, wx, wz);
                if (v < t->lo) v = t->lo;
                if (v > t->hi) v = t->hi;
                float *h = hp(t, z, x);
                if (fabs(*h * 800.0 - v) < 0.001) continue;
                if (!any) step_take(&stroke, ti), any = 1;
                *h = (float)(v / 800);
            }
        if (any) tile_marked(t);
    }
}
// a texel's height for Smooth: from a neighbour tile where it is off this tile or on its mark
static int smooth_sample(const EdTile *t, int z, int x, double *v) {
    if (z >= 0 && z < ED_W && x >= 0 && x < ED_W && !(z == 0 && x <= 1)) return *v = *hp(t, z, x) * 800.0, 1;
    const double wx = t->x0 + (x - 2) * t->step, wz = t->z0 + (z - 2) * t->step;
    const EdTile *f = finest_at(wx, wz);
    if (!f || f == t) return 0;
    *v = tile_height(f, wx, wz);
    return 1;
}
typedef struct { int i; float g; } EdKeep;
static EdKeep *keep;
static int keep_n, keep_cap, keep_spawn;
static float keep_spawn_g;
static int ground_keep_begin(double x0, double z0, double x1, double z1) {
    keep_n = 0;
    const float *sp = survivors_lvl.spawn;
    keep_spawn = survivors_lvl.spawn_set && sp[0] >= x0 && sp[0] <= x1 && sp[2] >= z0 && sp[2] <= z1 && ground_at(sp[0], sp[2], &keep_spawn_g);
    for (int i = 0; i < act_n; i++) {
        const float *p = acts[i].pos;
        float g;
        if (p[0] < x0 || p[0] > x1 || p[2] < z0 || p[2] > z1 || !ground_at(p[0], p[2], &g)) continue;
        if (keep_n == keep_cap) {
            EdKeep *grown = (EdKeep *)realloc(keep, sizeof *keep * (size_t)(keep_cap ? keep_cap * 2 : 256));
            if (!grown) break;
            keep = grown, keep_cap = keep_cap ? keep_cap * 2 : 256;
        }
        keep[keep_n].i = i, keep[keep_n++].g = g;
    }
    return keep_n + keep_spawn;
}
static int ai_owner_of(const EdActor *e, int *solid);
static void ai_own_set(const EdActor *e, int owner, int solid);
static void ai_own_save(void);
static void ground_keep_end(void) {
    int owned = 0;
    for (int k = 0; k < keep_n; k++) {
        EdActor *e = &acts[keep[k].i];
        float g;
        if (!ground_at(e->pos[0], e->pos[2], &g) || fabsf(g - keep[k].g) < 0.001f) continue;
        int solid = 0;
        const int owner = ai_owner_of(e, &solid);
        e->pos[1] += g - keep[k].g, e->remake = 1, unsaved = 1;
        if (owner) ai_own_set(e, owner, solid), owned = 1;
    }
    if (owned) ai_own_save();
    float g;
    if (keep_spawn && ground_at(survivors_lvl.spawn[0], survivors_lvl.spawn[2], &g) && fabsf(g - keep_spawn_g) >= 0.001f)
        survivors_lvl.spawn[1] += g - keep_spawn_g, survivors_lvl_gen++, unsaved = 1;
    keep_n = 0, keep_spawn = 0;
}
static void brush(double dt) {
    if (!aim_ok || dt <= 0) return;
    if (!stroking) {
        stroking = 1, memset(&stroke, 0, sizeof stroke);
        if (!sampled) set_height = aim[1];
    }
    const double R = radius, R2 = R * R;
    static double *avg;   // (smooth: each texel's 3x3 mean, all taken before any tile changes)
    static size_t avg_cap;
    size_t avg_n = 0, avg_at = 0;
    if (tool != T_PAINT && ground_keep_begin(aim[0] - R, aim[2] - R, aim[0] + R, aim[2] + R) && !stroke.models) models_snap(&stroke);
    for (int pass = tool == T_SMOOTH ? 0 : 1; pass < 2; pass++)
    for (int ti = 0; ti < tile_n; ti++) {
        EdTile *t = &tiles[ti];
        if (!tile_live(t) || (tool == T_PAINT && !t->paint)) continue;
        int x0 = (int)floor((aim[0] - R - t->x0) / t->step) + 2, x1 = (int)ceil((aim[0] + R - t->x0) / t->step) + 2;
        int z0 = (int)floor((aim[2] - R - t->z0) / t->step) + 2, z1 = (int)ceil((aim[2] + R - t->z0) / t->step) + 2;
        if (x1 < 0 || z1 < 0 || x0 > ED_W - 1 || z0 > ED_W - 1) continue;
        if (x0 < 0) x0 = 0;
        if (z0 < 0) z0 = 0;
        if (x1 > ED_W - 1) x1 = ED_W - 1;
        if (z1 > ED_W - 1) z1 = ED_W - 1;
        if (pass) step_take(&stroke, ti);
        int any = 0;
        for (int z = z0; z <= z1; z++)
            for (int x = x0; x <= x1; x++) {
                const double wx = t->x0 + (x - 2) * t->step - aim[0], wz = t->z0 + (z - 2) * t->step - aim[2], d2 = wx * wx + wz * wz;
                if (d2 >= R2 || (z == 0 && x <= 1)) continue;   // (texels (0, 0) and (0, 1): the tile's mark, never edited)
                if (!pass) {
                    double s = 0, v;
                    int c = 0;
                    for (int dz = -1; dz <= 1; dz++)
                        for (int dx = -1; dx <= 1; dx++)
                            if (smooth_sample(t, z + dz, x + dx, &v)) s += v, c++;
                    if (avg_n == avg_cap) {
                        double *grown = (double *)realloc(avg, (avg_cap ? avg_cap * 2 : 65536) * sizeof *avg);
                        if (!grown) return;
                        avg = grown, avg_cap = avg_cap ? avg_cap * 2 : 65536;
                    }
                    avg[avg_n++] = c ? s / c : *hp(t, z, x) * 800.0;
                    continue;
                }
                const double r = sqrt(d2) / R, hard = hardness > 0.995f ? 1.0 : hardness;
                const double f = r <= hard ? 1.0 : 0.5 * (1 + cos(3.14159265 * (r - hard) / (1 - hard)));
                any = 1;
                if (tool == T_PAINT) {   // (an airbrush: the id's share rises towards the falloff, Strength the rate)
                    const double fe = soft_edge(f, wx + aim[0], wz + aim[2]);
                    if (fe <= 0.002) continue;
                    uint8_t *id = idp(t, z, x), *w = wtp(t, z, x);
                    if (hardness > 0.995f) {
                        if (fe >= 0.5) texel_mix(id, w, paint_id, 1.0);
                        continue;
                    }
                    const double have = texel_share(id, w, paint_id);
                    if (have >= fe) continue;
                    const double rise = (fe - have) * (1 - exp(-strength * 0.6 * dt)), least = 3.0 / 255;   // (texel_mix drops a share under 2 of 255)
                    if (rise < least && fol_rand() * least >= rise) continue;
                    const double want = fmin(fe, have + fmax(rise, least));
                    texel_mix(id, w, paint_id, (want - have) / (1 - have));
                    continue;
                }
                float *h = hp(t, z, x);
                double v = *h * 800.0;
                if (tool == T_RAISE) v += (lowering ? -1 : 1) * strength * f * dt;
                else if (tool == T_HEIGHT) v += (set_height - v) * fmin(1.0, f * dt * strength * 1.5);
                else if (tool == T_SMOOTH) v += (avg[avg_at++] - v) * fmin(1.0, f * dt * strength * 1.5);
                if (v < t->lo) v = t->lo;   // (out of the tile's range the game would not draw it: make_flat_zone.py widen)
                if (v > t->hi) v = t->hi;
                *h = (float)(v / 800);
            }
        if (any) tile_marked(t);
    }
    if (tool != T_PAINT) coarse_follow(aim[0] - R - 1, aim[2] - R - 1, aim[0] + R + 1, aim[2] + R + 1), ground_keep_end();
}

/* ---- the view, the aim ---- */

// From the free view's build (hos_main.c): the matrix the game draws with, and the projection's scales (as the HUD reads them)
void survivors_editor_view(Ctx *c, uint64_t view_m) {
    if (!ed_on) return;
    const uint64_t singleton = recomp_load64(c, 0x84ca6bc0ULL);
    const uint64_t manager = singleton ? recomp_load64(c, singleton) : 0;
    const uint64_t cameras = manager && recomp_load32(c, manager + 32) ? recomp_load64(c, manager + 40) : 0;
    const uint64_t camera = cameras ? recomp_load64(c, cameras) : 0;
    const uint64_t proj = camera ? recomp_load64(c, camera + 0x80) : 0;
    if (!sv_plausible(proj + 0xb0, 4)) return;
    const double tan_half = oot_load_float(c, proj + 0xac), aspect = oot_load_float(c, proj + 0xb0);
    if (!(tan_half > 0.01 && tan_half < 100 && aspect > 0.1 && aspect < 10)) return;
    AcquireSRWLockExclusive(&ed_lock);
    p11 = 1 / tan_half, p00 = p11 / aspect;
    for (int i = 0; i < 12; i++) V[i] = oot_load_float(c, view_m + 4 * (uint64_t)i);
    view_ok = 1;
    ReleaseSRWLockExclusive(&ed_lock);
}
// A screen point (-1..1, y up) to the ground: the ray from the eye, walked 0.5 m at a time, then halved down to 2 cm
static int view_ray(double nx, double ny, double eye[3], double dir[3]) {
    if (!view_ok) return 0;
    const double dc[3] = {nx / p00, ny / p11, -1};
    for (int i = 0; i < 3; i++) {
        eye[i] = -(V[i] * V[3] + V[4 + i] * V[7] + V[8 + i] * V[11]);
        dir[i] = V[i] * dc[0] + V[4 + i] * dc[1] + V[8 + i] * dc[2];
    }
    const double l = sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (l < 1e-6) return 0;
    for (int i = 0; i < 3; i++) dir[i] /= l;
    return 1;
}
// a screen point to the level plane at height y (out: x, z), at most 1500 m away
static int plane_at(double nx, double ny, double y, double out[2]) {
    double eye[3], dir[3];
    if (!view_ray(nx, ny, eye, dir) || fabs(dir[1]) < 1e-4) return 0;
    const double t = (y - eye[1]) / dir[1];
    if (t <= 0 || t > 1500) return 0;
    out[0] = eye[0] + dir[0] * t, out[1] = eye[2] + dir[2] * t;
    return 1;
}
static int aim_at(double nx, double ny, float out[3]) {
    double eye[3], dir[3];
    if (!view_ray(nx, ny, eye, dir)) return 0;
    double a = 0;
    float g;
    for (double t = 0.5; t < 1500; t += t < 100 ? 0.5 : 2) {
        const double x = eye[0] + dir[0] * t, y = eye[1] + dir[1] * t, z = eye[2] + dir[2] * t;
        if (!ground_at(x, z, &g)) { a = t; continue; }
        if (y > g) { a = t; continue; }
        double lo = a, hi = t;
        for (int k = 0; k < 12; k++) {
            const double m = (lo + hi) / 2, mx = eye[0] + dir[0] * m, my = eye[1] + dir[1] * m, mz = eye[2] + dir[2] * m;
            if (ground_at(mx, mz, &g) && my <= g) hi = m;
            else lo = m;
        }
        out[0] = (float)(eye[0] + dir[0] * hi), out[2] = (float)(eye[2] + dir[2] * hi);
        if (!ground_at(out[0], out[2], &out[1])) out[1] = (float)(eye[1] + dir[1] * hi);
        return 1;
    }
    return 0;
}
static int to_screen(const float p[3], double *sx, double *sy) {
    const double ex = V[0] * p[0] + V[1] * p[1] + V[2] * p[2] + V[3], ey = V[4] * p[0] + V[5] * p[1] + V[6] * p[2] + V[7];
    const double ez = V[8] * p[0] + V[9] * p[1] + V[10] * p[2] + V[11];
    if (ez > -0.05) return 0;
    *sx = p00 * ex / -ez, *sy = p11 * ey / -ez;
    return 1;
}

/* ---- the Select widget (Unity's): on the chosen model, Move's three arrows (x red, up green, z blue) and a centre
   square, Turn's ring on the ground, Size's handle up; laid out each frame in screen space, drawn with the panels
   (kinds 4 line, 5 dot), dragged with the left button ---- */

enum { WG_NONE, WG_X, WG_Y, WG_Z, WG_FREE, WG_RING, WG_SIZE };
enum { WG_RING_N = 24 };
static int wg_ok, wg_hover, wg_drag;
static double wg_o[2], wg_end[3][2], wg_ring[WG_RING_N][2], wg_size[2], wg_len;
static int wg_mode;   // the gizmo it was laid out for
// NDC (x right, y up, -1..1) to the panel's (0..1, y down)
static float wg_px(double x) { return (float)((x + 1) * 0.5); }
static float wg_py(double y) { return (float)((1 - y) * 0.5); }
static double seg_dist(double px, double py, const double a[2], const double b[2], double aspect) {
    const double ax = a[0] * aspect, ay = a[1], bx = b[0] * aspect, by = b[1], x = px * aspect, y = py;
    const double vx = bx - ax, vy = by - ay, l2 = vx * vx + vy * vy;
    double t = l2 > 1e-12 ? ((x - ax) * vx + (y - ay) * vy) / l2 : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    const double dx = x - ax - t * vx, dy = y - ay - t * vy;
    return sqrt(dx * dx + dy * dy);
}

/* ---- models ---- */

static int claimed(uint64_t a) {   // (one asked to go and not gone yet counts: a model made where it was must not take it)
    if (survivors_actor_leaving(a)) return 1;
    for (int i = 0; i < act_n; i++)
        if (acts[i].actor == a) return 1;
    return ghost.actor && a == ghost.actor;
}
static void orphan_add(const char *name, const float pos[3]) {
    if (orphan_n == (int)(sizeof orphans / sizeof *orphans)) memmove(&orphans[0], &orphans[1], sizeof orphans[0] * (size_t)--orphan_n);
    EdOrphan *o = &orphans[orphan_n++];
    snprintf(o->name, sizeof o->name, "%s", name);
    memcpy(o->pos, pos, sizeof o->pos);
    o->until = hos_now_ns() + 4000000000LL;
}
static void orphans_tick(Ctx *c, int64_t now) {   // every 0.2 s: what turned up of them removed; given up after 4 s
    static int64_t at;
    if (!orphan_n || now - at < 200000000LL) return;
    at = now;
    for (int i = 0; i < orphan_n;) {
        uint64_t got[8];
        const int n = survivors_actors_named(c, orphans[i].name, orphans[i].pos, 1.5f, got, 8);
        int gone = 0;
        for (int k = 0; k < n; k++)
            if (!claimed(got[k])) survivors_actor_remove(c, got[k], "editor: a model given up"), gone = 1;
        if (gone || now > orphans[i].until) memmove(&orphans[i], &orphans[i + 1], sizeof orphans[0] * (size_t)(orphan_n - i - 1)), orphan_n--;
        else i++;
    }
}
// one model's actor: looked for after it is made (0.1 s apart, up to 3 s), and made again where it is now on a remake,
// but only once the last one was found and removed (or given up): no second one made over one not yet found, the
// duplicates a drag left behind
enum { MV_BONES = 64, MV_SLOTS = 32 };
typedef struct {   // slot_bones: a model whose bones the editor writes
    const EdActor *who;
    uint64_t actor;
    int based[MV_BONES];
    float orig[MV_BONES][12], wrote[MV_BONES][12];   // 3 columns then the place, 3 floats each
    float base_pos[3], base_yaw, base_size;           // where, turned and sized as `orig` shows it
} EdMover;
static EdMover movers[MV_SLOTS];
// a record of the map's object table, 0x100 each: +0x18 place, +0x24 turn (Rz*Ry*Rx, rows), +0x48 size (0 not drawn), +0x88 Hash
static void rec_turn(const float r[3], float m[9]) {
    const float cx = cosf(r[0]), sx = sinf(r[0]), cy = cosf(r[1]), sy = sinf(r[1]), cz = cosf(r[2]), sz = sinf(r[2]);
    const float t[9] = {cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx, sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx,
                        -sy, cy * sx, cy * cx};
    memcpy(m, t, sizeof t);
}
static int rec_ok(Ctx *c, const EdActor *e) {   // still its record: the map not loaded again since
    return e->rec && e->hash && sv_plausible(e->rec, 0x100) && recomp_load64(c, e->rec + 0x88) == e->hash;
}
static int rec_matches(Ctx *c, uint64_t b, const EdActor *e) {
    if (!sv_plausible(b, 0x100) || (e->hash && recomp_load64(c, b + 0x88) != e->hash)) return 0;
    float m[9];
    rec_turn(e->rot, m);
    for (int i = 0; i < 3; i++)
        if (fabsf(oot_load_float(c, b + 0x18 + 4 * i) - e->pos[i]) > 0.002f || fabsf(oot_load_float(c, b + 0x48 + 4 * i) - e->scale) > 0.002f) return 0;
    for (int i = 0; i < 9; i++)
        if (fabsf(oot_load_float(c, b + 0x24 + 4 * i) - m[i]) > 0.002f) return 0;
    return 1;
}
static void rec_store(Ctx *c, uint64_t a, float f) {
    uint32_t bits;
    memcpy(&bits, &f, 4);
    recomp_store32(c, a, bits);
}
// a record's place and turn written later are not drawn (run 2026-12-19); its size 0 hides it
static void rec_size(Ctx *c, const EdActor *e, int shown) {
    if (oot_load_float(c, e->rec + 0x48) == (shown ? e->home.size[0] : 0)) return;
    for (int i = 0; i < 3; i++) rec_store(c, e->rec + 0x48 + 4 * i, shown ? e->home.size[i] : 0);
    survivors_view_kick();
}
static int at_home(const EdActor *e) {
    for (int i = 0; i < 3; i++)
        if (fabsf(e->pos[i] - e->home.pos[i]) > 0.001f || fabsf(e->rot[i] - e->home.rot[i]) > 0.0001f) return 0;
    return fabsf(e->scale - e->home.scale) <= 0.0001f;
}
static void actor_drop(Ctx *c, EdActor *e) {   // its actor removed, or (not found yet) removed when it turns up
    for (int i = 0; i < MV_SLOTS && e->actor; i++)
        if (movers[i].actor == e->actor) memset(&movers[i], 0, sizeof movers[i]);
    if (e->actor && sv_plausible(e->actor + 0x31c, 12)) survivors_actor_remove(c, e->actor, "editor model");
    else if (e->made_at && !(e->rec && e->banc)) orphan_add(e->name, e->made_pos);
    e->actor = 0, e->made_at = 0, e->tries = 0, e->asked_at = 0;
}
static void slot_drop(Ctx *c, EdActor *e) {   // its actor gone and its record not drawn
    if (rec_ok(c, e)) rec_size(c, e, 0);
    actor_drop(c, e);
    e->rec = 0;
}
static int make_budget;   // models still to be made this frame (actors_tick)
static int banc_budget;   // Banc models still to look for this frame (actors_tick)
static int live_n;   // models made live now (actors_tick)
static void slot_tick(Ctx *c, EdActor *e, int64_t now) {
    if (e->rec && !rec_ok(c, e)) e->rec = 0;
    if (e->rec && e->remake && at_home(e)) {   // its record shown again, the live copy gone
        actor_drop(c, e);
        rec_size(c, e, 1);
        memcpy(e->made_pos, e->pos, sizeof e->made_pos);
        e->remake = 0, e->banc = 1;
        return;
    }
    if (e->rec && e->actor) rec_size(c, e, 0);   // moved: a live copy drawn in its place
    if (e->banc && !e->remake) {
        if (e->rec || e->actor || banc_budget <= 0 || now - e->looked_at < 1000000000LL) return;
        uint64_t got[8];
        banc_budget--, e->looked_at = now;
        const int n = survivors_actors_named(c, e->name, e->made_pos, 1.0f, got, 8);
        for (int k = 0; k < n; k++)
            if (!claimed(got[k])) {
                e->actor = got[k];
                break;
            }
        return;
    }
    if (!e->actor && e->made_at && e->tries <= 30 && now - e->made_at >= 200000000LL && now - e->looked_at >= 100000000LL) {
        uint64_t got[8];
        e->tries++, e->looked_at = now;
        const int n = survivors_actors_named(c, e->name, e->made_pos, 2.5f, got, 8);
        for (int k = 0; k < n; k++)
            if (!claimed(got[k])) { e->actor = got[k], e->asked_at = 0; break; }
    }
    if (!e->remake || (!e->actor && e->made_at && e->tries <= 30)) return;
    if (make_budget <= 0 || (!e->actor && !e->made_at && live_n >= ED_LIVE)) return;   // (a paint stroke or a level's load: a few made a frame, the rest the next frames)
    make_budget--;
    actor_drop(c, e);
    e->remake = 0, e->banc = 0;
    e->made_at = survivors_create_rotated(c, e->name, e->pos, e->scale, e->rot) ? now : 0;
    live_n += e->made_at != 0;
    memcpy(e->made_pos, e->pos, sizeof e->made_pos);
    if (!e->made_at) say("%s NOT made", e->name);
}
static void fade_set(Ctx *c, uint64_t actor, float alpha);
/* a made model moved, turned and sized where it is drawn, every frame: its bones' world matrices written relative to where it
   was made, with the game's store, as the hub's level portals are placed and sized (survivors_level_portals.c,
   portal_stand). The bones' world entries are from the place it was made (the instance origin), so a bone keeps its
   place from the root and the whole is moved by `to - made_pos`. A bone the game wrote again since (it differs from
   what was written) is taken as its new base. Writing the actor's position (+0x31c) or its move-next place (+0x358)
   did not move what is drawn (seen, 2026-12-16). 0: not moved (not found yet, or no bones) */
static void bone_store(Ctx *c, uint64_t a, float f) {
    uint32_t bits;
    memcpy(&bits, &f, 4);
    recomp_store32(c, a, bits);
}
static void ai_turn_note(Ctx *c, const EdActor *e);
// shown, shown_yaw, shown_size: how the bones show the model now (taken only when it is first taken)
static int slot_bones(Ctx *c, EdActor *e, const float to[3], float size, float yaw, const float shown[3], float shown_yaw,
                      float shown_size) {
    if (!e->actor || !sv_plausible(e->actor + 0x31c, 12)) return 0;
    EdMover *mv = NULL;
    for (int i = 0; i < MV_SLOTS && !mv; i++)
        if (movers[i].who == e) mv = &movers[i];
    for (int i = 0; i < MV_SLOTS && !mv; i++)
        if (!movers[i].who) mv = &movers[i];
    if (!mv) mv = &movers[0];
    if (mv->who != e || mv->actor != e->actor) {
        memset(mv, 0, sizeof *mv), mv->who = e, mv->actor = e->actor;
        memcpy(mv->base_pos, shown, sizeof mv->base_pos);
        mv->base_yaw = shown_yaw, mv->base_size = shown_size > 1e-4f ? shown_size : 1.0f;
    }
    int bones = 0;
    const uint64_t m = sv_model_worlds(c, e->actor, &bones);   // (looked up each frame: the model may be freed first)
    if (!m || bones < 1) return 0;
    if (bones > MV_BONES) bones = MV_BONES;
    for (int k = 0; k < bones; k++) {
        const uint64_t b = m + 0x40 * (uint64_t)k;
        float cur[12];
        for (int j = 0; j < 4; j++)
            for (int n = 0; n < 3; n++) cur[3 * j + n] = oot_load_float(c, b + 16 * (uint64_t)j + 4 * (uint64_t)n);
        if (mv->based[k] && !memcmp(cur, mv->wrote[k], sizeof cur)) continue;
        if (!sv_bone_sane(c, b)) {
            mv->based[k] = 0;
            continue;
        }
        memcpy(mv->orig[k], cur, sizeof cur), mv->based[k] = 1;
    }
    if (!mv->based[0]) return 0;
    const float s = size / mv->base_size, d = yaw - mv->base_yaw, cs = cosf(d), sn = sinf(d);
    for (int k = 0; k < bones; k++) {
        if (!mv->based[k]) continue;
        const float *o = mv->orig[k];
        float *w = mv->wrote[k];
        for (int j = 0; j < 4; j++) {
            const float *p = j == 3 ? mv->base_pos : NULL;
            const float x = o[3 * j] - (p ? p[0] : 0), y = o[3 * j + 1] - (p ? p[1] : 0), z = o[3 * j + 2] - (p ? p[2] : 0);
            w[3 * j] = s * (cs * x + sn * z) + (p ? to[0] : 0);   // (the turn of survivors_editor_ai.inc's ai_turn_one)
            w[3 * j + 1] = s * y + (p ? to[1] : 0);
            w[3 * j + 2] = s * (cs * z - sn * x) + (p ? to[2] : 0);
        }
        const uint64_t b = m + 0x40 * (uint64_t)k;
        for (int j = 0; j < 4; j++)
            for (int n = 0; n < 3; n++) bone_store(c, b + 16 * (uint64_t)j + 4 * (uint64_t)n, w[3 * j + n]);
    }
    sv_model_bones_written(c, e->actor);
    memmove(e->pos, to, sizeof e->pos);
    if (d != 0) ai_turn_note(c, e);
    return 1;
}
static int mat_name(Ctx *c, uint64_t key, char *out, int cap) {   // a ResDic key: u16 length, then the text
    if (!key || !sv_plausible(key, 2)) return 0;
    int n = (int)recomp_load16(c, key);
    if (n <= 0 || n >= cap || !sv_plausible(key + 2, (uint64_t)n)) return 0;
    for (int k = 0; k < n; k++) out[k] = (char)recomp_load8(c, key + 2 + k);
    out[n] = 0;
    return 1;
}
// writes as main+0x31cfdb0 writes p_damage_ratio; returns the materials written, *was the first one's value before
static int mat_float(Ctx *c, uint64_t actor, const char *name, float v, float *was) {
    const uint64_t comps = actor && sv_plausible(actor + 0x270, 8) ? recomp_load64(c, actor + 0x270) : 0;
    const uint64_t holder = comps && sv_plausible(comps + 8, 8) ? recomp_load64(c, comps + 8) : 0;
    if (!holder || !sv_plausible(holder, 0x20)) return 0;
    const uint64_t hv = recomp_load64(c, holder);
    if (!hv || !sv_plausible(hv + 0xf8, 8) || recomp_load64(c, hv + 0xf8) != 0x80020000ULL + 0x9d7160) return 0;
    const uint64_t list = recomp_load64(c, holder + 0x18);
    if (!list || !sv_plausible(list + 0x20, 0x10)) return 0;
    const int models = (int)recomp_load32(c, list + 0x20);
    const uint64_t arr = recomp_load64(c, list + 0x28);
    if (models <= 0 || models > 16 || !sv_plausible(arr, (uint64_t)models * 8)) return 0;
    const size_t want = strlen(name);
    int wrote = 0;
    for (int m = 0; m < models; m++) {
        const uint64_t slot = recomp_load64(c, arr + m * 8);
        const uint64_t mdl = slot && sv_plausible(slot, 8) ? recomp_load64(c, slot) : 0;
        if (!mdl || !sv_plausible(mdl, 0x118)) continue;
        const uint64_t mv = recomp_load64(c, mdl);
        if (!mv || !sv_plausible(mv + 0x128, 8) || recomp_load64(c, mv + 200) != 0x80020000ULL + 0x4f9830 ||
            recomp_load64(c, mv + 0x128) != 0x80020000ULL + 0x4f3400) continue;
        const int mats = (int)recomp_load16(c, mdl + 0xf6);
        const uint64_t ptrs = recomp_load64(c, mdl + 0x110), inl = recomp_load64(c, mdl + 0x108);
        for (int k = 0; k < mats && k < 256; k++) {
            const uint64_t mi = ptrs ? recomp_load64(c, ptrs + k * 8) : inl + (uint64_t)k * 0x80;
            const uint64_t mo = mi && sv_plausible(mi, 0x50) ? recomp_load64(c, mi) : 0;
            if (!mo || !sv_plausible(mo, 0x90)) continue;
            uint64_t p = recomp_load64(c, mo + 0x88);
            p = p && sv_plausible(p + 0x18, 8) ? recomp_load64(c, p + 0x18) : 0;
            p = p && sv_plausible(p + 0x10, 8) ? recomp_load64(c, p + 0x10) : 0;
            p = p && sv_plausible(p, 8) ? recomp_load64(c, p) : 0;
            const uint64_t dict = p && sv_plausible(p + 0x28, 8) ? recomp_load64(c, p + 0x28) : 0;
            if (!dict || !sv_plausible(dict, 8)) continue;
            const int n = (int)recomp_load32(c, dict + 4);
            if (n <= 0 || n > 512 || !sv_plausible(dict + 8, (uint64_t)(n + 1) * 0x10)) continue;
            uint64_t r = recomp_load64(c, mo + 0x10);
            r = r && sv_plausible(r, 8) ? recomp_load64(c, r) : 0;
            const uint64_t descs = r && sv_plausible(r + 0x20, 8) ? recomp_load64(c, r + 0x20) : 0;
            const uint64_t data = recomp_load64(c, mi + 0x48);
            for (int d = 1; d <= n; d++) {
                char key[64];
                if (!mat_name(c, recomp_load64(c, dict + 8 + (uint64_t)d * 0x10 + 8), key, sizeof key)) continue;
                const int idx = d - 1;
                const uint64_t desc = descs + (uint64_t)idx * 0x18;
                if (strlen(key) != want || memcmp(key, name, want) || !descs || !data || !sv_plausible(desc + 0x10, 4)) continue;
                const uint64_t f = data + recomp_load16(c, desc + 0x10);
                if (!sv_plausible(f, 4)) continue;
                if (was && !wrote) { uint32_t b = (uint32_t)recomp_load32(c, f); memcpy(was, &b, 4); }
                uint32_t bits;
                memcpy(&bits, &v, 4);
                if (recomp_load32(c, f) != bits) {
                    const uint64_t live = recomp_load64(c, mo + 0x60);
                    if (live && sv_plausible(live + idx * 4, 4) && (int32_t)recomp_load32(c, live + idx * 4) >= 0) {
                        const uint64_t set = recomp_load64(c, mi + 0x10) + (uint64_t)(idx >> 5) * 4;
                        if (sv_plausible(set, 4)) recomp_store32(c, set, (uint32_t)recomp_load32(c, set) | 1u << (idx & 31));
                        recomp_store8(c, mi + 0x2c, (uint8_t)(recomp_load8(c, mi + 0x2c) | 1));
                    }
                    const uint16_t fl = (uint16_t)recomp_load16(c, mdl + 0x14);
                    recomp_store16(c, mdl + 0x14, (uint16_t)((fl & 0xfc7f) | (~(0xffffffffu << ((fl >> 2) & 3)) << 7)));
                    recomp_store32(c, f, bits);
                }
                wrote++;
            }
        }
    }
    return wrote;
}
#define HOVER_GROW 1.06f   // the model under the pointer in Select, drawn this much bigger
#define HOVER_GLOW "p_damage_ratio"   // the material value set to 1 on the model under the pointer: the game's red hit flash
static void hover_grow(Ctx *c, int i) {   // i: the model to draw bigger and glowing (-1 none); the one before as it was
    static uint64_t grown;
    static float rest;
    const uint64_t want = i >= 0 && i < act_n && !acts[i].remake ? acts[i].actor : 0;
    if (grown && grown != want) {
        for (int k = 0; k < act_n; k++) {
            EdActor *e = &acts[k];
            if (e->actor != grown) continue;
            mat_float(c, grown, HOVER_GLOW, rest, NULL);
            slot_bones(c, e, e->pos, e->scale, e->rot[1], e->pos, e->rot[1], e->scale);
            for (int m = 0; m < MV_SLOTS; m++)
                if (movers[m].who == e) memset(&movers[m], 0, sizeof movers[m]);
            break;
        }
    }
    if (want) {
        EdActor *e = &acts[i];
        float was = 0;
        const int n = mat_float(c, want, HOVER_GLOW, 1.0f, grown != want ? &was : NULL);
        if (grown != want) rest = n ? was : 0;
        slot_bones(c, e, e->pos, e->scale * HOVER_GROW, e->rot[1], e->pos, e->rot[1], e->scale);
    }
    grown = want;
}
static int slot_move(Ctx *c, EdActor *e, const float to[3]) {
    return slot_bones(c, e, to, e->scale, e->rot[1], e->pos, e->rot[1], e->scale);
}
static int64_t recs_at;   // when recs_find looks next; 0 not asked
static int recs_tries;
// the Banc models' records: one found by its place in the heap's committed pages, then the others about it by place and turn
static void recs_find(Ctx *c, int64_t now) {
    int probe = -1, want = 0;
    for (int i = 0; i < act_n; i++)
        if (acts[i].banc && !acts[i].rec && !acts[i].actor && !acts[i].remake) want++, probe = probe < 0 ? i : probe;
    if (probe < 0) {
        recs_at = 0;
        return;
    }
    const EdActor *pe = &acts[probe];
    uint32_t key;
    memcpy(&key, &pe->pos[0], 4);
    uint64_t anchor = 0;
    const int64_t t0 = hos_now_ns();
    for (uint64_t a = HOS_HEAP_BASE; a < HOS_HEAP_BASE + hos_heap_size && !anchor;) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery(GP(a), &mi, sizeof mi)) break;
        const uint64_t end = a + (uint64_t)((uint8_t *)mi.BaseAddress + mi.RegionSize - (uint8_t *)GP(a));
        const DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE;
        if (mi.State == MEM_COMMIT && (mi.Protect & readable) && !(mi.Protect & PAGE_GUARD)) {
            const uint32_t *w = (const uint32_t *)GP(a);
            const size_t n = (size_t)((end - a) / 4);
            for (size_t i = 0; i < n && !anchor; i++)
                if (w[i] - key + 1u <= 2u && rec_matches(c, a + 4 * i - 0x18, pe)) anchor = a + 4 * i - 0x18;   // (the Banc's float from a double: 1 bit either way)
        }
        a = end;
    }
    int found = 0;
    for (int64_t k = -(ED_ACTORS + 256); anchor && k <= ED_ACTORS + 256; k++) {
        const uint64_t b = anchor + (uint64_t)(k * 0x100);
        if (!sv_plausible(b, 0x100)) continue;
        const float x = oot_load_float(c, b + 0x18), z = oot_load_float(c, b + 0x20);
        for (int i = 0; i < act_n; i++) {
            EdActor *e = &acts[i];
            if (!e->banc || e->rec || e->actor || e->remake || fabsf(e->pos[0] - x) > 0.002f || fabsf(e->pos[2] - z) > 0.002f || !rec_matches(c, b, e)) continue;
            e->rec = b, e->made_at = 0, e->tries = 0, found++;
            if (!e->hash) e->hash = recomp_load64(c, b + 0x88);
            memcpy(e->home.pos, e->pos, sizeof e->home.pos), memcpy(e->home.rot, e->rot, sizeof e->home.rot), e->home.scale = e->scale;
            for (int k = 0; k < 3; k++) e->home.size[k] = oot_load_float(c, b + 0x48 + 4 * k);
            break;
        }
    }
    const double ms = (double)(hos_now_ns() - t0) / 1e6;
    if (anchor || ++recs_tries >= 5) recs_at = 0;
    else recs_at = now + 3000000000LL;
    hos_log("survivors: editor: the Banc models' records: %d of %d found%s (table about %#llx, %.0f ms)", found, want,
            anchor ? "" : recs_at ? ", not yet: looked for again in 3 s" : ", given up", (unsigned long long)anchor, ms);
}
static void actors_tick(Ctx *c, int64_t now) {
    static int budget = -1;
    static int64_t told_at;
    if (budget < 0) budget = getenv("TRIFORCE_EDITOR_MAKE") ? atoi(getenv("TRIFORCE_EDITOR_MAKE")) : 12;
    make_budget = budget, banc_budget = 32, live_n = 0;
    for (int i = 0; i < act_n; i++) live_n += !acts[i].banc && (acts[i].actor || acts[i].made_at);
    for (int i = 0; i < act_n; i++) slot_tick(c, &acts[i], now);
    if (recs_at && now >= recs_at) recs_find(c, now);
    orphans_tick(c, now);
    if (now - told_at >= 1000000000LL) {
        int found = 0, waiting = 0, to_make = 0, banc = 0, banc_found = 0;
        for (int i = 0; i < act_n; i++) {
            found += acts[i].actor != 0, to_make += acts[i].remake;
            waiting += !acts[i].banc && !acts[i].actor && acts[i].made_at;
            banc += acts[i].banc, banc_found += acts[i].banc && acts[i].actor;
        }
        static int banc_found_was = -1;
        if (to_make || waiting || banc_found != banc_found_was)
            hos_log("survivors: editor: models %d: found %d, made and looked for %d, to make %d; from the Banc %d, found %d", act_n, found, waiting,
                    to_make, banc, banc_found);
        banc_found_was = banc_found;
        told_at = now;
    }
}
static int same_model(const EdActor *a, const EdActor *b) {
    return !strcmp(a->name, b->name) && !memcmp(a->pos, b->pos, sizeof a->pos) && !memcmp(a->rot, b->rot, sizeof a->rot) && a->scale == b->scale;
}
// undo and redo: the models as src has them; one the same as a live one keeps its actor, the rest are made again
static void models_restore(Ctx *c, const EdActor *src, int n) {
    static EdActor next[ED_ACTORS];
    static uint8_t used[ED_ACTORS];
    memset(used, 0, sizeof used);
    if (n > ED_ACTORS) n = ED_ACTORS;
    for (int i = 0; i < n; i++) {
        int k = 0;
        while (k < act_n && (used[k] || !same_model(&acts[k], &src[i]))) k++;
        if (k < act_n) next[i] = acts[k], used[k] = 1;
        else {
            memset(&next[i], 0, sizeof next[i]);
            snprintf(next[i].name, sizeof next[i].name, "%s", src[i].name);
            memcpy(next[i].pos, src[i].pos, sizeof next[i].pos), memcpy(next[i].rot, src[i].rot, sizeof next[i].rot);
            next[i].scale = src[i].scale, next[i].painted = src[i].painted, next[i].remake = 1;
            next[i].hash = src[i].hash, next[i].bake = src[i].bake, next[i].rec = src[i].rec, next[i].home = src[i].home, next[i].banc = src[i].rec != 0;
            next[i].fixed = src[i].fixed;
        }
        next[i].group = src[i].group, next[i].chosen = 0;
    }
    for (int k = 0; k < act_n; k++) {
        if (used[k]) continue;
        int kept = 0;
        for (int i = 0; i < n && acts[k].rec && !kept; i++) kept = next[i].rec == acts[k].rec;
        if (kept) actor_drop(c, &acts[k]);
        else slot_drop(c, &acts[k]);
    }
    memcpy(acts, next, sizeof acts[0] * (size_t)n);
    act_n = n, sel = -1, unsaved = 1;
}
static void actor_remove(Ctx *c, int i) {
    if (i < 0 || i >= act_n) return;
    slot_drop(c, &acts[i]);
    memmove(&acts[i], &acts[i + 1], sizeof acts[0] * (size_t)(act_n - i - 1));
    act_n--;
    if (sel == i) sel = -1;
    else if (sel > i) sel--;
    unsaved = 1;
}
static void actor_add(const char *name, const float pos[3], const float rot[3], float scale) {
    if (act_n >= ED_ACTORS) return say("%d models at most", ED_ACTORS);
    EdActor *e = &acts[act_n];
    memset(e, 0, sizeof *e);
    snprintf(e->name, sizeof e->name, "%s", name);
    memcpy(e->pos, pos, sizeof e->pos);
    memcpy(e->rot, rot, sizeof e->rot);
    e->scale = scale > 0.01f ? scale : 1, e->remake = 1;
    sel = act_n++;
    unsaved = 1;
}

static int chosen_n(void) {
    int n = 0;
    for (int i = 0; i < act_n; i++) n += acts[i].chosen != 0;
    return n;
}
static void sel_none(void) {
    for (int i = 0; i < act_n; i++) acts[i].chosen = 0;
    sel = -1;
}
static void sel_one(int i) {
    sel_none();
    if (i >= 0 && i < act_n) acts[i].chosen = 1, sel = i;
}
static void sel_sync(void) {   // other code sets sel alone: then it alone is chosen
    if (sel < 0 || sel >= act_n) sel_none();
    else if (!acts[sel].chosen) sel_one(sel);
}
static void sel_toggle(int i) {
    if (i < 0 || i >= act_n) return;
    if (!acts[i].chosen) {
        acts[i].chosen = 1, sel = i;
        return;
    }
    acts[i].chosen = 0;
    if (sel != i) return;
    sel = -1;
    for (int k = 0; k < act_n && sel < 0; k++)
        if (acts[k].chosen) sel = k;
}
static void sel_group_of(int i, int add) {
    if (i < 0 || i >= act_n) return;
    if (!add) sel_none();
    const int g = acts[i].group;
    for (int k = 0; g && k < act_n; k++)
        if (acts[k].group == g) acts[k].chosen = 1;
    acts[i].chosen = 1, sel = i;
}
static void groups_tidy(void) {
    static int count[ED_ACTORS + 1];
    memset(count, 0, sizeof count);
    for (int i = 0; i < act_n; i++) {
        if (acts[i].group < 0 || acts[i].group > ED_ACTORS) acts[i].group = 0;
        count[acts[i].group]++;
    }
    for (int i = 0; i < act_n; i++)
        if (acts[i].group && count[acts[i].group] < 2) acts[i].group = 0;
}
static int group_new_id(void) {
    static uint8_t used[ED_ACTORS + 2];
    memset(used, 0, sizeof used);
    for (int i = 0; i < act_n; i++)
        if (acts[i].group > 0 && acts[i].group <= ED_ACTORS) used[acts[i].group] = 1;
    int g = 1;
    while (g < ED_ACTORS && used[g]) g++;
    return g;
}
static void group_chosen(void) {
    const int n = chosen_n();
    if (n < 2) return say("Shift + click 2 or more models, then G groups them");
    models_step();
    const int g = group_new_id();
    for (int i = 0; i < act_n; i++)
        if (acts[i].chosen) acts[i].group = g;
    groups_tidy(), grp_open[g] = 0, unsaved = 1;
    say("%d models grouped (group %d)", n, g);
}
static void ungroup_chosen(void) {
    int n = 0;
    for (int i = 0; i < act_n; i++) n += acts[i].chosen && acts[i].group;
    if (!n) return say("no chosen model is in a group");
    models_step();
    for (int i = 0; i < act_n; i++)
        if (acts[i].chosen) acts[i].group = 0;
    groups_tidy(), unsaved = 1;
    say("%d models taken out of their group", n);
}
static void delete_chosen(Ctx *c) {
    if (sel < 0 || sel >= act_n) return;
    models_step();
    for (int i = act_n - 1; i >= 0; i--)
        if (acts[i].chosen) actor_remove(c, i);
    groups_tidy(), sel_none();
}
static void dup_chosen(void) {
    if (sel < 0 || sel >= act_n) return;
    static int from[ED_ACTORS], remap[ED_ACTORS + 1];
    int n = 0, lead = -1;
    for (int i = 0; i < act_n; i++)
        if (acts[i].chosen) from[n++] = i;
    memset(remap, 0, sizeof remap);
    models_step();
    const int first = act_n, was_sel = sel;
    for (int k = 0; k < n; k++) {
        const EdActor *e = &acts[from[k]];
        float p[3] = {e->pos[0] + 1.5f, e->pos[1], e->pos[2]};
        if (snap) ground_at(p[0], p[2], &p[1]);
        const int g = e->group, at = act_n;
        actor_add(e->name, p, e->rot, e->scale);
        if (act_n == at) break;
        if (g) {
            if (!remap[g]) remap[g] = group_new_id();
            acts[at].group = remap[g];
        }
        if (from[k] == was_sel) lead = at;
    }
    for (int i = 0; i < act_n; i++) acts[i].chosen = i >= first;
    sel = lead >= 0 ? lead : act_n > first ? first : -1;
    groups_tidy();
}

/* ---- the asset list: the game's actor packs whose names start Land_, Obj_, Npc_ or Item_ ---- */

static int cmp_str(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }
static void assets_load(void) {
    if (assets) return;
    assets = calloc(ED_ASSETS, sizeof *assets);
    if (!assets) return;
    char pat[MAX_PATH];
    snprintf(pat, sizeof pat, "%s/Pack/Actor/*.pack.zs", hos_romfs_dir ? hos_romfs_dir : "romfs");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (strncmp(fd.cFileName, "Land_", 5) && strncmp(fd.cFileName, "Obj_", 4)) continue;
        if (asset_n >= ED_ASSETS) break;
        snprintf(assets[asset_n], sizeof assets[0], "%s", fd.cFileName);
        char *dot = strstr(assets[asset_n], ".pack.zs");
        if (dot) *dot = 0;
        asset_n++;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    qsort(assets, (size_t)asset_n, sizeof assets[0], cmp_str);
    // the catalogue: what has no model in its pack (nothing to see) leaves the list
    asset_kind = (int8_t *)malloc((size_t)ED_ASSETS), asset_size = (float *)malloc(sizeof(float) * ED_ASSETS);
    asset_areas = (uint64_t *)calloc(ED_ASSETS, sizeof(uint64_t)), asset_coll = (uint8_t *)calloc(ED_ASSETS, 1);
    asset_box = calloc(ED_ASSETS, sizeof *asset_box), asset_cells = (uint64_t *)calloc(ED_ASSETS, sizeof(uint64_t));
    if (!asset_kind || !asset_size || !asset_areas || !asset_coll || !asset_box || !asset_cells) return;
    memset(asset_kind, -1, (size_t)ED_ASSETS);
    for (int i = 0; i < ED_ASSETS; i++) asset_size[i] = -1;
    static uint8_t gone[ED_ASSETS];
    memset(gone, 0, sizeof gone);
    char path[MAX_PATH], line[512];
    FILE *f = survivors_home(path, sizeof path, "editor_thumbs\\catalog.tsv") ? fopen(path, "r") : NULL;
    int dropped = 0;
    catalog_n = 0;
    while (f && fgets(line, sizeof line, f)) {
        char name[64], state[16], coll[16] = "";
        int kind;
        float size, box[6];
        unsigned long long areas, cells = 0;
        const int got = line[0] == '#' ? 0 : sscanf(line, "%63s %d %f %llx %15s %15s %f %f %f %f %f %f %llx", name, &kind, &size,
                                                    &areas, state, coll, &box[0], &box[1], &box[2], &box[3], &box[4], &box[5], &cells);
        if (got < 5) continue;
        const char (*at)[64] = bsearch(name, assets, (size_t)asset_n, sizeof assets[0], cmp_str);
        if (!at) continue;
        const int i = (int)(at - assets);
        asset_kind[i] = (int8_t)(kind >= 0 && kind < KIND_N ? kind : KIND_N - 1), asset_size[i] = size, asset_areas[i] = areas;
        if (got == 13 && cells) memcpy(asset_box[i], box, sizeof box), asset_cells[i] = cells;
        // (nothing to see: not in the lists; nothing solid but a plant or a rock: Foliage's alone; else nothing solid, an
        // effect, a background, a far model: not in the lists either)
        asset_coll[i] = !strcmp(coll, "body") ? 1 : !strcmp(coll, "shape") ? 2 : !strcmp(coll, "none") ? 3 : 0;
        gone[i] = !strcmp(state, "nomodel") || (asset_coll[i] == 3 && kind != 0 && kind != 4), catalog_n++;
    }
    if (f) fclose(f);
    int k = 0;
    for (int i = 0; i < asset_n; i++) {
        if (gone[i]) { dropped++; continue; }
        if (k != i)
            memcpy(assets[k], assets[i], sizeof assets[0]), asset_kind[k] = asset_kind[i], asset_size[k] = asset_size[i],
                asset_areas[k] = asset_areas[i], asset_coll[k] = asset_coll[i], asset_cells[k] = asset_cells[i],
                memcpy(asset_box[k], asset_box[i], sizeof asset_box[0]);
        k++;
    }
    asset_n = k;
    asset_grid = (PickGrid *)calloc(ED_ASSETS, sizeof *asset_grid);
    FILE *g = asset_grid && survivors_home(path, sizeof path, "editor_thumbs\\pick_cells.bin") ? fopen(path, "rb") : NULL;
    long size = 0;
    uint8_t *blob = NULL;
    if (g && !fseek(g, 0, SEEK_END) && (size = ftell(g)) > 8 && !fseek(g, 0, SEEK_SET) && (blob = (uint8_t *)malloc((size_t)size)) &&
        fread(blob, 1, (size_t)size, g) == (size_t)size && !memcmp(blob, "PCK1", 4)) {
        int grids = 0;
        for (long at = 8; at < size;) {
            const int len = blob[at];
            if (at + 1 + len + 27 > size) break;
            const uint8_t *e = blob + at + 1 + len;
            const long bytes = ((long)e[24] * e[25] * e[26] + 7) / 8;
            if (!bytes || at + 1 + len + 27 + bytes > size) break;
            char name[64];
            snprintf(name, sizeof name, "%.*s", len, (const char *)blob + at + 1);
            const char (*hit)[64] = len < 64 ? bsearch(name, assets, (size_t)asset_n, sizeof assets[0], cmp_str) : NULL;
            if (hit) {
                PickGrid *pg = &asset_grid[hit - assets];
                memcpy(pg->box, e, sizeof pg->box), memcpy(pg->n, e + 24, 3), pg->bits = e + 27, grids++;
            }
            at += 1 + len + 27 + bytes;
        }
        hos_log("survivors: editor: pick_cells.bin: %d models' fine grids for the Select tool", grids);
    } else free(blob);
    if (g) fclose(g);
    hos_log("survivors: editor: %d models to place (%d in the catalogue, %d with no model or nothing solid left out)", asset_n, catalog_n, dropped);
}
// this level's zone: the game areas its models come from (the map's own, its neighbours and its dungeon)
static uint64_t zone_areas(void) {
    static const struct { const char *map; const char *areas[7]; } sets[] = {
        {"DeathMountain", {"DeathMountainTrail", "DeathMountainCrater", "GoronCity", "DodongoCavern", "FireTemple"}},
        {"LostWood", {"LostWood", "KokiriForest", "SacredForestMeadow", "InsideTheDekuTree", "ForestTemple"}},
        {"DesertColossus", {"DesertColossus", "GerudoValley", "GerudoFortress", "HountedWasteland", "SpiritTemple", "GerudoTrainingGround"}},
        {"ZoraRiver", {"ZoraRiver", "ZoraDomain", "ZoraFountain", "InsideJabuJabuBelly", "WaterTemple", "IceCavern"}},
        {"Graveyard", {"Graveyard", "KakarikoVillage", "BottomOfTheWell", "ShadowTemple"}},
        {"HyruleField", {"HyruleField", "Market", "HyruleCastle"}},
    };
    uint64_t m = 0;
    for (size_t s = 0; s < sizeof sets / sizeof *sets; s++)
        if (!strncmp(ed_map, sets[s].map, strlen(sets[s].map)))
            for (int j = 0; j < 7 && sets[s].areas[j]; j++)
                for (int k = 0; k < AREA_N; k++)
                    if (!strcmp(area_names[k], sets[s].areas[j])) m |= 1ULL << k;
    for (int k = 0; !m && k < AREA_N; k++)   // (another map: the area its name starts with)
        if (!strncmp(ed_map, area_names[k], strlen(area_names[k]))) m |= 1ULL << k;
    return m;
}
static uint64_t zone_mask;   // (zone_areas, once a filter pass)
static int asset_passes(int i) {
    if (!asset_kind || asset_kind[i] < 0) return 1;   // (no catalogue: every model)
    if (asset_coll[i] == 3 && tool != T_FOLIAGE) return 0;   // (nothing solid: a painted plant or pebble, not a prop)
    if (f_kind >= 0 && asset_kind[i] != f_kind) return 0;
    if (f_size) {
        const float s = asset_size[i];
        static const float lo[] = {0, 0, 2, 10, 40}, hi[] = {0, 2, 10, 40, 1e9f};
        if (s < 0 || s < lo[f_size] || s >= hi[f_size]) return 0;
    }
    if (f_zone == 1) {
        if (zone_mask && !(asset_areas[i] & zone_mask)) return 0;
    } else if (f_zone >= 2 && !(asset_areas[i] & 1ULL << (f_zone - 2))) return 0;
    return 1;
}
static int has_text(const char *name, const char *want) {
    for (const char *p = name; *p; p++) {
        int k = 0;
        while (want[k] && tolower((unsigned char)p[k]) == tolower((unsigned char)want[k])) k++;
        if (!want[k]) return 1;
    }
    return !want[0];
}
static void assets_filter(void) {
    shown_n = 0;
    zone_mask = zone_areas();
    for (int i = 0; i < asset_n && shown_n < ED_ASSETS; i++)
        if (has_text(assets[i], search) && asset_passes(i)) shown[shown_n++] = i;
}

/* ---- save and load ---- */

/* ---- Foliage ---- */

static void fol_live_area(float x0, float z0, float x1, float z1, int mask, int only_on);   // (live grass, below)
static void fol_live_all(int only_on);
static int fol_layer(void) {   // the ground foliage layer over the tiles found; 0 none yet
    if (fol_grid[0]) return 1;
    float x0 = 1e9f, z0 = 1e9f, x1 = -1e9f, z1 = -1e9f;
    for (int i = 0; i < tile_n; i++)
        if (tiles[i].addr) x0 = fminf(x0, tiles[i].x0), z0 = fminf(z0, tiles[i].z0), x1 = fmaxf(x1, tiles[i].x0 + tiles[i].size),
                           z1 = fmaxf(z1, tiles[i].z0 + tiles[i].size);
    if (x1 <= x0 || z1 <= z0 || x1 - x0 > 4096 || z1 - z0 > 4096) return 0;
    fol_x0 = x0, fol_z0 = z0, fol_w = (int)ceilf((x1 - x0) / FOL_CELL), fol_h = (int)ceilf((z1 - z0) / FOL_CELL);
    for (int k = 0; k < FOL_KINDS; k++)
        if (!(fol_grid[k] = (uint8_t *)calloc((size_t)fol_w * fol_h, 1)) || !(fol_szg[k] = (uint8_t *)calloc((size_t)fol_w * fol_h, 2))) return 0;
    return 1;
}
static int in_set(const char *name) {
    for (int i = 0; i < fol_n; i++)
        if (!strcmp(fol_set[i], name)) return 1;
    return 0;
}
static void set_toggle(const char *name) {
    for (int i = 0; i < fol_n; i++)
        if (!strcmp(fol_set[i], name)) {
            memmove(fol_set[i], fol_set[i + 1], sizeof fol_set[0] * (size_t)(fol_n - i - 1));
            fol_n--;
            return;
        }
    if (fol_n == FOL_SET) return say("%d kinds at most: take one out first", FOL_SET);
    snprintf(fol_set[fol_n++], sizeof fol_set[0], "%s", name);
}
// one brush step: models of the set added up to the density (spaced, at random) or, erase, taken away; the ground
// foliage kinds switched on set (erase: cleared) in the cells under the brush
static void foliage_paint(Ctx *c, int erase) {
    static int64_t at;
    const int64_t now = hos_now_ns();
    if (!aim_ok || now - at < 50000000LL) return;
    at = now;
    if (!fol_stroking) {
        fol_stroking = 1;
        int ground_kinds = 0;
        for (int k = 0; k < FOL_KINDS; k++) ground_kinds |= fol_ground[k];
        const int fol = ground_kinds && fol_layer();
        if (fol_n || erase || fol) models_fol_step(fol_n || erase, fol);
    }
    const float R = radius, R2 = R * R;
    if (erase) {   // (every painted model under the brush, of the set or not; placed ones stay)
        for (int i = act_n - 1; i >= 0; i--) {
            const float dx = acts[i].pos[0] - aim[0], dz = acts[i].pos[2] - aim[2];
            if (dx * dx + dz * dz < R2 && acts[i].painted) actor_remove(c, i);
        }
    } else if (fol_n) {
        const float spacing = 0.6f * sqrtf(100.0f / fol_density), sp2 = spacing * spacing;
        int have = 0;
        for (int i = 0; i < act_n; i++) {
            const float dx = acts[i].pos[0] - aim[0], dz = acts[i].pos[2] - aim[2];
            have += dx * dx + dz * dz < R2 && in_set(acts[i].name);
        }
        int want = (int)(fol_density * 3.14159265f * R2 / 100.0f + 0.5f) - have;
        if (want > 4) want = 4;
        for (int added = 0, tries = 0; added < want && tries < 24 && act_n < ED_ACTORS; tries++) {
            const float a = fol_rand() * 6.2831853f, d = sqrtf(fol_rand()) * R;
            float p[3] = {aim[0] + cosf(a) * d, 0, aim[2] + sinf(a) * d};
            if (!ground_at(p[0], p[2], &p[1])) continue;
            int close_by = 0;
            for (int i = 0; i < act_n && !close_by; i++) {
                const float dx = acts[i].pos[0] - p[0], dz = acts[i].pos[2] - p[2];
                close_by = dx * dx + dz * dz < sp2 && in_set(acts[i].name);
            }
            if (close_by) continue;
            const float rot[3] = {0, fol_rand() * 6.2831853f, 0};
            actor_add(fol_set[(int)(fol_rand() * fol_n) % fol_n], p, rot, fmaxf(0.05f, 1 + fol_spread * (2 * fol_rand() - 1)));
            if (sel >= 0) acts[sel].painted = 1;
            added++;
        }
        sel = -1;
    }
    int any_kind = 0;
    for (int k = 0; k < FOL_KINDS; k++) any_kind |= fol_ground[k];
    if (any_kind && fol_layer()) {
        const double vmax = fol_gdensity * 255.0, hard = hardness > 0.995f ? 1.0 : hardness;
        const int cx0 = (int)floorf((aim[0] - R - fol_x0) / FOL_CELL), cx1 = (int)ceilf((aim[0] + R - fol_x0) / FOL_CELL);
        const int cz0 = (int)floorf((aim[2] - R - fol_z0) / FOL_CELL), cz1 = (int)ceilf((aim[2] + R - fol_z0) / FOL_CELL);
        for (int z = cz0 < 0 ? 0 : cz0; z <= cz1 && z < fol_h; z++)
            for (int x = cx0 < 0 ? 0 : cx0; x <= cx1 && x < fol_w; x++) {
                const float dx = fol_x0 + (x + 0.5f) * FOL_CELL - aim[0], dz = fol_z0 + (z + 0.5f) * FOL_CELL - aim[2];
                if (dx * dx + dz * dz >= R2) continue;
                // the brush's falloff and its uneven edge (as the ground paint's): painting only adds up to the
                // thickness, erasing takes away by the falloff
                const double rr = sqrt((double)dx * dx + (double)dz * dz) / R;
                double f = rr <= hard ? 1.0 : 0.5 * (1 + cos(3.14159265 * (rr - hard) / (1 - hard)));
                f = soft_edge(f, dx + aim[0], dz + aim[2]);
                if (f <= 0.02) continue;
                for (int k = 0; k < FOL_KINDS; k++) {
                    if (!fol_ground[k]) continue;
                    uint8_t *g = &fol_grid[k][(size_t)z * fol_w + x];
                    const double want = erase ? *g * (1 - f) : fmax(*g, vmax * f);
                    *g = (uint8_t)(want < 0 ? 0 : want > 255 ? 255 : want + 0.5);
                    if (!erase) {
                        fol_szg[k][(size_t)z * fol_w + x] = (uint8_t)(fol_size[k][0] / FOL_SIZE_STEP);
                        fol_szg[k][(size_t)fol_w * fol_h + (size_t)z * fol_w + x] = (uint8_t)(fol_size[k][1] / FOL_SIZE_STEP);
                    }
                }
            }
        fol_edited = 1, unsaved = 1;
        int mask = 0;
        for (int k = 0; k < FOL_KINDS; k++) mask |= fol_ground[k] << k;
        fol_live_area(aim[0] - R - 2, aim[2] - R - 2, aim[0] + R + 2, aim[2] + R + 2, mask, 0);   // (seen at once)
    }
}

/* ---- live ground foliage (2026-12-16): the level's grass files are a reserve (survivors_bake.c: 4 m cells over the
   level's square, listed z, x, layer; a cell's y byte 0 is a layer off), found in the GPU pools at the level's start and
   written as the brush paints, as the tiles are: the game draws the change on the next frame (seen, wiki
   level-editor.md). A layer goes on where the cell's mean thickness x layers / 255 > layer + 0.3 (the bake's rule), its
   places put on the ground as it is now; the terrain brush and undo lift the grass that is on with the ground. ---- */
typedef struct {
    uint64_t addr[4];   // the copies found in the pools (guest addresses)
    int n_addr;
    uint8_t *raw;       // the file as the bake wrote it, unpacked; its cells and rows kept as written since
    size_t n;
    uint32_t listings, m, L, gw, gh, rows_at;
    int gx0, gz0;
    uint8_t tails[512][9];   // look bytes of places in listings off (as the bake made them): a place on again takes one
    int ntails;
} FolLive;
static FolLive fol_live[FOL_KINDS];
static int fol_live_tries;
static int64_t fol_live_at;
static const char *const fol_live_kind[FOL_KINDS] = {"Turf", "Moss", "Stone", "Undergrowth4"};
static void fol_live_free(void) {
    for (int k = 0; k < FOL_KINDS; k++) free(fol_live[k].raw);
    memset(fol_live, 0, sizeof fol_live);
    fol_live_tries = 0, fol_live_at = 0;
}
static int fol_live_found(void) {
    int n = 0;
    for (int k = 0; k < FOL_KINDS; k++) n += fol_live[k].n_addr > 0;
    return n;
}
// <level>\romfs\Foliage\Placement\Scene\<area>\<anything>.<Kind>.flnt.zs (the bake's), its path in out
static int fol_live_path(const char *kind, char *out, size_t cap) {
    char pat[MAX_PATH];
    wchar_t wpat[MAX_PATH];
    WIN32_FIND_DATAW fd, fd2;
    snprintf(pat, sizeof pat, "%s\\romfs\\Foliage\\Placement\\Scene\\*", level_dir);
    if (!MultiByteToWideChar(CP_UTF8, 0, pat, -1, wpat, MAX_PATH)) return 0;
    HANDLE h = FindFirstFileW(wpat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int got = 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        char area[MAX_PATH], pat2[MAX_PATH];
        wchar_t wpat2[MAX_PATH];
        if (!WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, area, sizeof area, NULL, NULL)) continue;
        snprintf(pat2, sizeof pat2, "%s\\romfs\\Foliage\\Placement\\Scene\\%s\\*.%s.flnt.zs", level_dir, area, kind);
        if (!MultiByteToWideChar(CP_UTF8, 0, pat2, -1, wpat2, MAX_PATH)) continue;
        HANDLE h2 = FindFirstFileW(wpat2, &fd2);
        if (h2 == INVALID_HANDLE_VALUE) continue;
        char name[MAX_PATH];
        if (WideCharToMultiByte(CP_UTF8, 0, fd2.cFileName, -1, name, sizeof name, NULL, NULL))
            snprintf(out, cap, "%s\\romfs\\Foliage\\Placement\\Scene\\%s\\%s", level_dir, area, name), got = 1;
        FindClose(h2);
    } while (!got && FindNextFileW(h, &fd));
    FindClose(h);
    return got;
}
// read each kind's file, then look for it in the GPU pools (16-byte steps: its head, then its counts, which tell the
// kinds apart); returns the kinds found
static int fol_live_find(void) {
    for (int k = 0; k < FOL_KINDS; k++) {
        FolLive *f = &fol_live[k];
        f->n_addr = 0;
        if (f->raw) continue;
        char path[MAX_PATH];
        size_t zn = 0;
        uint8_t *z = level_dir[0] && fol_live_path(fol_live_kind[k], path, sizeof path) ? read_file(path, &zn) : NULL;
        const unsigned long long rn = z ? ZSTD_getFrameContentSize(z, zn) : 0;
        if (z && rn > 0x40 && rn < (1ull << 30) && (f->raw = (uint8_t *)malloc((size_t)rn)) &&
            ZSTD_decompress(f->raw, (size_t)rn, z, zn) == rn) f->n = (size_t)rn;
        else free(f->raw), f->raw = NULL;
        free(z);
        if (!f->raw) continue;
        const uint8_t *r = f->raw;
        f->listings = rd32(r, 4);
        const uint32_t counts = 0x20 + 4 * f->listings;
        f->rows_at = counts + 4 * (f->listings + 1);
        if (rd32(r, 0) != 4 || !f->listings || f->rows_at > f->n) { free(f->raw), f->raw = NULL; continue; }
        f->m = rd32(r, counts + 4);
        f->L = 1;
        while (f->L < f->listings && r[0x20 + 4 * f->L] == r[0x20] && r[0x22 + 4 * f->L] == r[0x22]) f->L++;
        f->gw = 0;
        while (f->gw * f->L < f->listings && r[0x22 + 4 * f->gw * f->L] == r[0x22]) f->gw++;
        f->gh = f->gw && f->L ? f->listings / (f->gw * f->L) : 0;
        f->gx0 = r[0x20] - 127, f->gz0 = r[0x22] - 127;
        if (!f->m || f->L > 16 || f->gw * f->gh * f->L != f->listings || f->rows_at + (size_t)12 * f->m * f->listings != f->n) {
            hos_log("survivors: editor: %s: not the bake's reserve (live grass off for it)", path);
            free(f->raw), f->raw = NULL;
            continue;
        }
        f->ntails = 0;
        for (uint32_t c = 0, step = f->listings / 64 ? f->listings / 64 : 1; c < f->listings && f->ntails < 512; c += step)
            if (!r[0x20 + 4 * c + 1])
                for (uint32_t i = 0; i < f->m && i < 8 && f->ntails < 512; i++) memcpy(f->tails[f->ntails++], r + f->rows_at + (size_t)12 * (c * f->m + i) + 3, 9);
    }
    static uint64_t pools[8192][2];
    const int pn = hos_gpu_pools(pools, 8192);
    const int64_t t0 = hos_now_ns();
    for (int i = 0; i < pn; i++) {
        const uint64_t g0 = (pools[i][0] + 15) & ~15ull, g1 = pools[i][0] + pools[i][1];
        const uint8_t *base = gptr(0);
        for (uint64_t g = g0; g + 0x40 <= g1; g += 16) {
            const uint64_t w = *(const uint64_t *)(base + g);
            if ((uint32_t)w != 4) continue;
            for (int k = 0; k < FOL_KINDS; k++) {
                FolLive *f = &fol_live[k];
                if (!f->raw || f->n_addr >= 4 || w != *(const uint64_t *)f->raw || g + f->n > g1) continue;
                if (memcmp(base + g, f->raw, 0x20) || memcmp(base + g + f->rows_at - 4 * (f->listings + 1), f->raw + f->rows_at - 4 * (f->listings + 1),
                                                          4 * (f->listings + 1))) continue;
                f->addr[f->n_addr++] = g;
            }
        }
    }
    int found = 0;
    for (int k = 0; k < FOL_KINDS; k++)
        if (fol_live[k].raw) {
            found += fol_live[k].n_addr > 0;
            hos_log("survivors: editor: live grass %s: %u listings (%u x %u cells, %u layers, %u places each): %d copies in the pools",
                    fol_live_kind[k], fol_live[k].listings, fol_live[k].gw, fol_live[k].gh, fol_live[k].L, fol_live[k].m, fol_live[k].n_addr);
        }
    hos_log("survivors: editor: live grass: %d kinds found (%.0f ms)", found, (hos_now_ns() - t0) * 1e-6);
    return found;
}
static int fol_ground_at(void *ctx, double x, double z, double *y) {
    (void)ctx;
    float f;
    return ground_at(x, z, &f) ? (*y = f, 1) : 0;
}
// one 4 m cell of kind k as fol_grid has it now: its layers on or off, the places of those on set on the ground
static void fol_live_cell(int k, int cx, int cz, int only_on) {
    FolLive *f = &fol_live[k];
    if (!f->n_addr || cx < 0 || cz < 0 || cx >= (int)f->gw || cz >= (int)f->gh) return;
    const size_t first = ((size_t)cz * f->gw + cx) * f->L;
    uint8_t *cells = f->raw + 0x20 + 4 * first, *rows = f->raw + f->rows_at + (size_t)12 * f->m * first;
    if (only_on) {
        int any = 0;
        for (uint32_t l = 0; l < f->L; l++) any |= cells[4 * l + 1] != 0;
        if (!any) return;
    }
    const double wx = (f->gx0 + cx) * 4.0, wz = (f->gz0 + cz) * 4.0;
    const uint32_t places = f->L * f->m < FOL_CELL_MAX ? f->L * f->m : FOL_CELL_MAX;
    static uint8_t on_at[FOL_CELL_MAX], old_rows[12 * FOL_CELL_MAX], band_byte[16];
    for (uint32_t i = 0; i < places; i++) {
        uint8_t sx, sz;
        fol_place_spot(f->gx0 + cx, f->gz0 + cz, k, (int)i, &sx, &sz);
        const double v = fol_grid_at(fol_grid[k], fol_w, fol_h, fol_x0, fol_z0, FOL_CELL, wx + sx / 64.0, wz + sz / 64.0);
        on_at[i] = v / 255.0 > fol_place_draw(f->gx0 + cx, f->gz0 + cz, (int)i);
    }
    uint8_t old_cells[64];
    memcpy(old_cells, cells, 4 * f->L);
    memcpy(old_rows, rows, (size_t)12 * places);
    float head[6];
    memcpy(head, f->raw + 8, sizeof head);
    int size_lo = fol_size_byte(k, fol_size[k][0], head), size_hi = fol_size_byte(k, fol_size[k][1], head);
    if (size_lo > size_hi) size_lo = size_hi;
    uint8_t byte_of[FOL_SIZE_STEPS + 1];
    fol_size_bytes(k, head, byte_of);
    const FolPaint paint = {fol_grid[k], fol_w, fol_h, fol_x0, fol_z0, FOL_CELL, fol_szg[k], fol_szg[k] ? fol_szg[k] + (size_t)fol_w * fol_h : NULL, byte_of};
    fol_cell_lay((int)f->L, (int)f->m, on_at, f->gx0 + cx, f->gz0 + cz, wx, wz, fol_ground_at, NULL, &paint, k, f->ntails ? &f->tails[0][0] : NULL,
                 (uint32_t)f->ntails, FOL_SIZE_AT[k], size_lo, size_hi, rows, band_byte);
    for (uint32_t l = 0; l < f->L; l++) cells[4 * l + 1] = band_byte[l];
    const int rows_changed = memcmp(old_rows, rows, (size_t)12 * places) != 0;
    const int cells_changed = memcmp(old_cells, cells, 4 * f->L) != 0;
    for (int a = 0; a < f->n_addr; a++) {
        if (rows_changed) {   // (rows first: a cell turned on has its places on the ground already)
            uint8_t *dst = gptr(f->addr[a] + f->rows_at + (size_t)12 * f->m * first);
            memcpy(dst, rows, (size_t)12 * places), HOS_WRITTEN(dst, (size_t)12 * places);
        }
        if (cells_changed) {
            uint8_t *dst = gptr(f->addr[a] + 0x20 + 4 * first);
            memcpy(dst, cells, 4 * f->L), HOS_WRITTEN(dst, 4 * f->L);
        }
    }
}
// the cells under a square of the world (kinds in mask): only_on, the cells with a layer on (the ground moved)
static void fol_live_area(float x0, float z0, float x1, float z1, int mask, int only_on) {
    for (int k = 0; k < FOL_KINDS; k++) {
        const FolLive *f = &fol_live[k];
        if (!(mask >> k & 1) || !f->n_addr) continue;
        const int cx0 = (int)floorf(x0 / 4) - f->gx0, cx1 = (int)floorf(x1 / 4) - f->gx0;
        const int cz0 = (int)floorf(z0 / 4) - f->gz0, cz1 = (int)floorf(z1 / 4) - f->gz0;
        for (int cz = cz0; cz <= cz1; cz++)
            for (int cx = cx0; cx <= cx1; cx++) fol_live_cell(k, cx, cz, only_on);
    }
}
static void fol_live_all(int only_on) {   // (undo, redo, a load: every cell)
    for (int k = 0; k < FOL_KINDS; k++) {
        const FolLive *f = &fol_live[k];
        for (uint32_t cz = 0; f->n_addr && cz < f->gh; cz++)
            for (uint32_t cx = 0; cx < f->gw; cx++) fol_live_cell(k, (int)cx, (int)cz, only_on);
    }
}

static int edits_dir(char *out, size_t cap) {
    char d[MAX_PATH];
    if (level_dir[0]) snprintf(out, cap, "%s\\edits", level_dir);
    else {
        if (!survivors_home(d, sizeof d, "editor")) return 0;
        CreateDirectoryA(d, NULL);
        snprintf(out, cap, "%s\\%s", d, ed_map[0] ? ed_map : "map");
    }
    CreateDirectoryA(out, NULL);
    return 1;
}
static void edits_save(void) {
    char dir[MAX_PATH], path[MAX_PATH];
    if (!edits_dir(dir, sizeof dir)) return say("no folder to save in");
    snprintf(path, sizeof path, "%s\\actors.txt", dir);
    FILE *f = fopen(path, "w");
    if (!f) return say("%s not written", path);
    fprintf(f, "# name x y z rx ry rz scale [painted] [g<group>] [h<hash>] [bake] [fixed] (map %s)\n", ed_map);
    if (level_dir[0] && !survivors_lvl_save(level_dir)) say("level options not written");
    for (int i = 0; i < act_n; i++) {
        char gtag[16] = "", htag[24] = "";
        if (acts[i].group) snprintf(gtag, sizeof gtag, " g%d", acts[i].group);
        if (acts[i].hash) snprintf(htag, sizeof htag, " h%016llx", (unsigned long long)acts[i].hash);
        fprintf(f, "%s %.3f %.3f %.3f %.5f %.5f %.5f %.4f%s%s%s%s%s\n", acts[i].name, acts[i].pos[0], acts[i].pos[1], acts[i].pos[2], acts[i].rot[0],
                acts[i].rot[1], acts[i].rot[2], acts[i].scale, acts[i].painted ? " painted" : "", gtag, htag, acts[i].bake ? " bake" : "",
                acts[i].fixed ? " fixed" : "");
    }
    fclose(f);
    int tiles_saved = 0;
    for (int i = 0; i < tile_n; i++) {
        const EdTile *t = &tiles[i];
        if (!tile_live(t) || !t->mine) continue;   // (the tiles edited: the rest are the template's)
        snprintf(path, sizeof path, "%s\\%s.planes", dir, t->name);
        const uint8_t *paint = NULL;   // (its ids and weights: live, else the editor's copy, else the file's: paint not found is not paint erased)
        uint8_t *old = NULL;
        if (t->paint) {
            paint = plane(t, 1);
        } else if (t->mine && t->mine_paint) {
            paint = t->mine + ED_PLANE;
        } else {
            size_t on = 0;
            old = read_file(path, &on);
            uint32_t oh[4] = {0};
            if (old && on >= 16) memcpy(oh, old, 16);
            if (old && oh[0] == 0x534c4e50u && oh[2] && oh[3] == ED_PLANE && on >= 16 + 3 * (size_t)ED_PLANE) paint = old + 16 + ED_PLANE;
        }
        f = fopen(path, "wb");
        if (!f) { free(old); continue; }
        const uint32_t head[4] = {0x534c4e50u /* PNLS */, 1, paint ? 1u : 0u, ED_PLANE};
        fwrite(head, sizeof head, 1, f);
        const int io = hos_guest_io_begin(plane(t, 0), ED_PLANE);
        fwrite(plane(t, 0), 1, ED_PLANE, f);
        hos_guest_io_end(io);
        const int paint_io = t->paint ? hos_guest_io_begin(paint, 2 * (uint64_t)ED_PLANE) : 0;
        if (paint) fwrite(paint, 1, 2 * (size_t)ED_PLANE, f);
        hos_guest_io_end(paint_io);
        fclose(f);
        free(old);
        tiles_saved++;
    }
    if (fol_grid[0]) {   // (the ground foliage layer: FOLG 2, size, corner, cell, each kind's cells, then the ground's
                         // height at each cell corner by a painted cell (else 0), for the grass files: survivors_bake.c)
        snprintf(path, sizeof path, "%s\\foliage.bin", dir);
        if ((f = fopen(path, "wb"))) {
            const uint32_t head[4] = {0x474c4f46u /* FOLG */, 2, (uint32_t)fol_w, (uint32_t)fol_h};
            const float where[3] = {fol_x0, fol_z0, FOL_CELL};
            fwrite(head, sizeof head, 1, f), fwrite(where, sizeof where, 1, f);
            for (int k = 0; k < FOL_KINDS; k++) fwrite(fol_grid[k], 1, (size_t)fol_w * fol_h, f);
            const int cw = fol_w + 1;
            float *hy = (float *)calloc((size_t)cw * (fol_h + 1), sizeof(float));
            for (int z = 0; hy && z <= fol_h; z++)
                for (int x = 0; x <= fol_w; x++) {
                    int painted = 0;
                    for (int k = 0; k < FOL_KINDS && !painted; k++)
                        for (int dz = -1; dz <= 0 && !painted; dz++)
                            for (int dx = -1; dx <= 0; dx++) {
                                const int cz = z + dz, cx = x + dx;
                                if (cz >= 0 && cz < fol_h && cx >= 0 && cx < fol_w && fol_grid[k][(size_t)cz * fol_w + cx]) { painted = 1; break; }
                            }
                    if (painted) ground_at(fol_x0 + x * FOL_CELL, fol_z0 + z * FOL_CELL, &hy[(size_t)z * cw + x]);
                }
            if (hy) fwrite(hy, sizeof(float), (size_t)cw * (fol_h + 1), f), free(hy);
            uint16_t sizes[4][2];
            for (int k = 0; k < FOL_KINDS; k++) sizes[k][0] = (uint16_t)fol_size[k][0], sizes[k][1] = (uint16_t)fol_size[k][1];
            fwrite("FSZ2", 4, 1, f), fwrite(sizes, sizeof sizes, 1, f);
            const float dx0 = (float)(floor(fol_x0 / FOL_DRAWN_STEP) * FOL_DRAWN_STEP), dz0 = (float)(floor(fol_z0 / FOL_DRAWN_STEP) * FOL_DRAWN_STEP);
            const uint32_t dw = (uint32_t)ceil((fol_x0 + fol_w * FOL_CELL - dx0) / FOL_DRAWN_STEP) + 2,
                           dh = (uint32_t)ceil((fol_z0 + fol_h * FOL_CELL - dz0) / FOL_DRAWN_STEP) + 2;
            float *dy = (float *)calloc((size_t)dw * dh, sizeof(float));
            for (uint32_t z = 0; dy && z < dh; z++)
                for (uint32_t x = 0; x < dw; x++) {
                    const double wx = dx0 + x * FOL_DRAWN_STEP, wz = dz0 + z * FOL_DRAWN_STEP;
                    const int cx = (int)floor((wx - fol_x0) / FOL_CELL), cz = (int)floor((wz - fol_z0) / FOL_CELL);
                    int painted = 0;
                    for (int k = 0; k < FOL_KINDS && !painted; k++)
                        for (int dz = -2; dz <= 1 && !painted; dz++)
                            for (int dx = -2; dx <= 1; dx++) {
                                const int qz = cz + dz, qx = cx + dx;
                                if (qz >= 0 && qz < fol_h && qx >= 0 && qx < fol_w && fol_grid[k][(size_t)qz * fol_w + qx]) { painted = 1; break; }
                            }
                    const EdTile *t = painted ? finest_at(wx, wz) : NULL;
                    if (t) dy[(size_t)z * dw + x] = (float)tile_height(t, wx, wz);
                }
            if (dy) {
                const float dwhere[3] = {dx0, dz0, (float)FOL_DRAWN_STEP};
                const uint32_t dsize[2] = {dw, dh};
                fwrite("DRWN", 4, 1, f), fwrite(dwhere, sizeof dwhere, 1, f), fwrite(dsize, sizeof dsize, 1, f);
                fwrite(dy, sizeof(float), (size_t)dw * dh, f), free(dy);
            }
            if (dy && fol_szg[0]) {
                fwrite("FSZC", 4, 1, f);
                for (int k = 0; k < FOL_KINDS; k++) fwrite(fol_szg[k], 1, 2 * (size_t)fol_w * fol_h, f);
            }
            fclose(f);
        }
    }
    unsaved = 0, fol_edited = 0;
    say("saved %d models and %d tiles to %s", act_n, tiles_saved, dir);
}
// the saved heights (and paint) put in the tiles found in memory; fresh: only those with no edits held yet (a tile that
// streamed in after the level's start: find_tiles again)
static int planes_put(int fresh) {
    char dir[MAX_PATH], path[MAX_PATH];
    if (!edits_dir(dir, sizeof dir)) return 0;
    int tiles_put = 0;
    for (int i = 0; i < tile_n; i++) {
        EdTile *t = &tiles[i];
        if (!tile_live(t) || (fresh && t->mine)) continue;
        snprintf(path, sizeof path, "%s\\%s.planes", dir, t->name);
        size_t n = 0;
        uint8_t *b = read_file(path, &n);
        if (!b) continue;
        uint32_t head[4];
        if (n >= 16) memcpy(head, b, 16);
        const size_t planes = n >= 16 && head[0] == 0x534c4e50u && head[3] == ED_PLANE ? (head[2] ? 3 : 1) : 0;
        if (planes && n >= 16 + planes * ED_PLANE) {
            planes_set(t, b + 16, planes == 3 && t->paint ? 3 : 1);
            memcpy(gptr(t->addr), t->sig, 8);   // (the mark stays the file's, whatever the saved planes say)
            tile_marked(t), tile_keep(t), tiles_put++;
        }
        free(b);
    }
    return tiles_put;
}
// a tile's saved ids and weights put in it, its paint texture found after its heights were put; 1 put
static int paint_file_put(EdTile *t) {
    char dir[MAX_PATH], path[MAX_PATH];
    if (!t->paint || !edits_dir(dir, sizeof dir)) return 0;
    snprintf(path, sizeof path, "%s\\%s.planes", dir, t->name);
    size_t n = 0;
    uint8_t *b = read_file(path, &n);
    if (!b) return 0;
    uint32_t head[4] = {0};
    if (n >= 16) memcpy(head, b, 16);
    const int ok = head[0] == 0x534c4e50u && head[2] && head[3] == ED_PLANE && n >= 16 + 3 * (size_t)ED_PLANE;
    if (ok) {
        memcpy(plane(t, 1), b + 16 + ED_PLANE, 2 * (size_t)ED_PLANE);
        tile_marked(t);
        hos_log("survivors: editor: tile %s: its saved paint put back", t->name);
    }
    free(b);
    return ok;
}
typedef struct {   // a model the level's Banc put in the game
    char key[160], name[64];
    uint64_t actor, rec, hash;
    int64_t made_at;
    float made_pos[3];
    RecHome home;
} BancHeld;
static void banc_key(const char *name, const float p[3], const float r[3], float s, char *key, size_t cap) {
    snprintf(key, cap, "%s %.3f %.3f %.3f %.5f %.5f %.5f %.4f", name, p[0], p[1], p[2], r[0], r[1], r[2], s);
}
static int banc_line(const char *line, char name[64], float p[3], float r[3], float *s, int *used) {
    return line[0] != '#' && sscanf(line, "%63s %f %f %f %f %f %f %f%n", name, &p[0], &p[1], &p[2], &r[0], &r[1], &r[2], s, used) >= 8;
}
// fresh: the map has just loaded, with the models of banc_built.txt (survivors_custom.c level_banc); else the ones found so far
static int banc_held(int fresh, BancHeld *h, int64_t now) {
    int n = 0;
    if (!fresh) {
        for (int i = 0; i < act_n; i++) {
            EdActor *e = &acts[i];
            if (!e->banc || e->remake || (!e->actor && !e->made_at && !e->rec)) continue;
            banc_key(e->name, e->pos, e->rot, e->scale, h[n].key, sizeof h[n].key);
            snprintf(h[n].name, sizeof h[n].name, "%s", e->name);
            h[n].actor = e->actor, h[n].made_at = e->made_at, memcpy(h[n].made_pos, e->made_pos, sizeof h[n].made_pos);
            h[n].rec = e->rec, h[n].hash = e->hash, h[n].home = e->home, e->rec = 0, n++;
            for (int k = 0; k < MV_SLOTS && e->actor; k++)
                if (movers[k].actor == e->actor) memset(&movers[k], 0, sizeof movers[k]);
            e->actor = 0, e->made_at = 0;
        }
        return n;
    }
    char path[MAX_PATH], line[256];
    if (!level_dir[0] || snprintf(path, sizeof path, "%s\\banc_built.txt", level_dir) >= (int)sizeof path) return 0;
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    while (n < ED_ACTORS && fgets(line, sizeof line, f)) {
        float p[3], r[3], s;
        int used = 0;
        if (!banc_line(line, h[n].name, p, r, &s, &used)) continue;
        banc_key(h[n].name, p, r, s, h[n].key, sizeof h[n].key);
        h[n].actor = 0, h[n].rec = 0, h[n].hash = 0, h[n].made_at = now, memcpy(h[n].made_pos, p, sizeof p), n++;
    }
    fclose(f);
    return n;
}
static void edits_load(Ctx *c, int fresh) {
    char dir[MAX_PATH], path[MAX_PATH], line[256], key[160];
    if (!edits_dir(dir, sizeof dir)) return;
    sketch_close();
    const int tiles_put = planes_put(0);
    const int64_t now = hos_now_ns();
    BancHeld *held = (BancHeld *)malloc(sizeof *held * ED_ACTORS);
    const int held_n = held ? banc_held(fresh, held, now) : 0;
    for (int i = act_n - 1; i >= 0; i--) actor_remove(c, i);
    int from_banc = 0, gone = 0;
    snprintf(path, sizeof path, "%s\\actors.txt", dir);
    FILE *f = fopen(path, "r");
    if (f) {
        while (fgets(line, sizeof line, f)) {
            char name[64];
            float p[3], r[3], s;
            int used = 0, painted = 0, group = 0, bake = 0, fixed = 0;
            uint64_t hash = 0;
            if (!banc_line(line, name, p, r, &s, &used)) continue;
            for (const char *t = line + used; *t;) {
                while (*t == ' ' || *t == '\t') t++;
                if (!strncmp(t, "painted", 7)) painted = 1;
                else if (t[0] == 'g' && t[1] >= '0' && t[1] <= '9') group = atoi(t + 1);
                else if (t[0] == 'h' && isxdigit((unsigned char)t[1])) hash = strtoull(t + 1, NULL, 16);
                else if (!strncmp(t, "bake", 4)) bake = 1;
                else if (!strncmp(t, "fixed", 5)) fixed = 1;
                while (*t && *t != ' ' && *t != '\t') t++;
            }
            const int at = act_n;
            actor_add(name, p, r, s);
            if (act_n == at) continue;
            EdActor *e = &acts[at];
            e->painted = painted, e->group = group > 0 && group <= ED_ACTORS ? group : 0, e->hash = hash, e->bake = bake, e->fixed = fixed;
            banc_key(e->name, e->pos, e->rot, e->scale, key, sizeof key);
            for (int k = 0; k < held_n; k++)
                if (held[k].key[0] && !strcmp(held[k].key, key)) {
                    e->banc = 1, e->remake = 0, e->actor = held[k].actor, e->made_at = held[k].made_at, from_banc++;
                    e->rec = held[k].rec, e->hash = e->hash ? e->hash : held[k].hash, e->home = held[k].home;
                    memcpy(e->made_pos, held[k].made_pos, sizeof e->made_pos);
                    held[k].key[0] = 0;
                    break;
                }
        }
        groups_tidy();
        fclose(f);
    }
    for (int k = 0; k < held_n; k++) {
        if (!held[k].key[0]) continue;
        EdActor was = {.rec = held[k].rec, .hash = held[k].hash, .home = held[k].home};
        if (rec_ok(c, &was)) rec_size(c, &was, 0);
        if (held[k].actor && sv_plausible(held[k].actor + 0x31c, 12)) survivors_actor_remove(c, held[k].actor, "editor: a Banc model not in actors.txt");
        else if (!was.rec) orphan_add(held[k].name, held[k].made_pos);
        gone++;
    }
    free(held);
    if (fresh && held_n) recs_at = now + 4000000000LL, recs_tries = 0;
    if (held_n) hos_log("survivors: editor: the level's Banc: %d models, %d of them in actors.txt (found, not made), %d removed", held_n, from_banc, gone);
    snprintf(path, sizeof path, "%s\\foliage.bin", dir);
    if ((f = fopen(path, "rb"))) {
        uint32_t head[4];
        float where[3];
        if (fread(head, sizeof head, 1, f) == 1 && fread(where, sizeof where, 1, f) == 1 && head[0] == 0x474c4f46u && (head[1] == 1 || head[1] == 2) &&
            head[2] && head[3] && head[2] * head[3] <= 4096u * 4096u) {
            for (int k = 0; k < FOL_KINDS; k++) free(fol_grid[k]), fol_grid[k] = NULL, free(fol_szg[k]), fol_szg[k] = NULL;
            fol_w = (int)head[2], fol_h = (int)head[3], fol_x0 = where[0], fol_z0 = where[1];
            for (int k = 0; k < FOL_KINDS; k++)
                if ((fol_grid[k] = (uint8_t *)malloc((size_t)fol_w * fol_h)) && fread(fol_grid[k], 1, (size_t)fol_w * fol_h, f) != (size_t)fol_w * fol_h)
                    memset(fol_grid[k], 0, (size_t)fol_w * fol_h);
            for (int k = 0; k < FOL_KINDS; k++) fol_szg[k] = (uint8_t *)calloc((size_t)fol_w * fol_h, 2);
            if (!fol_grid[FOL_KINDS - 1] || !fol_szg[FOL_KINDS - 1])
                for (int k = 0; k < FOL_KINDS; k++) free(fol_grid[k]), fol_grid[k] = NULL, free(fol_szg[k]), fol_szg[k] = NULL;
            char tag[4] = {0};
            uint16_t sizes[4][2];
            if (head[1] == 2 && !fseek(f, (long)(sizeof(float) * (head[2] + 1) * (head[3] + 1)), SEEK_CUR) && fread(tag, 4, 1, f) == 1 &&
                !memcmp(tag, "FSZ2", 4) && fread(sizes, sizeof sizes, 1, f) == 1)
                for (int k = 0; k < FOL_KINDS; k++)
                    if (sizes[k][0] >= FOL_SIZE_MIN && sizes[k][0] <= sizes[k][1] && sizes[k][1] <= FOL_SIZE_TOP[k]) fol_size[k][0] = sizes[k][0], fol_size[k][1] = sizes[k][1];
            uint32_t dsize[2];
            int cell_sizes = 0;
            if (fol_szg[0] && head[1] == 2 && !memcmp(tag, "FSZ2", 4) && fread(tag, 4, 1, f) == 1 && !memcmp(tag, "DRWN", 4) && !fseek(f, 12, SEEK_CUR) &&
                fread(dsize, sizeof dsize, 1, f) == 1 && (uint64_t)dsize[0] * dsize[1] <= 8192u * 8192u &&
                !fseek(f, (long)(sizeof(float) * dsize[0] * dsize[1]), SEEK_CUR) && fread(tag, 4, 1, f) == 1 && !memcmp(tag, "FSZC", 4)) {
                cell_sizes = 1;
                for (int k = 0; k < FOL_KINDS; k++)
                    if (fread(fol_szg[k], 1, 2 * (size_t)fol_w * fol_h, f) != 2 * (size_t)fol_w * fol_h) cell_sizes = 0;
            }
            for (int k = 0; fol_szg[0] && !cell_sizes && k < FOL_KINDS; k++)   // (saved before each cell kept its sizes: the level's range)
                for (size_t i = 0; i < (size_t)fol_w * fol_h; i++)
                    fol_szg[k][i] = fol_grid[k][i] ? (uint8_t)(fol_size[k][0] / FOL_SIZE_STEP) : 0,
                    fol_szg[k][(size_t)fol_w * fol_h + i] = fol_grid[k][i] ? (uint8_t)(fol_size[k][1] / FOL_SIZE_STEP) : 0;
        }
        fclose(f);
    }
    sel_none(), unsaved = 0, fol_edited = 0;
    say("loaded %d models and %d tiles from %s", act_n, tiles_put, dir);
}

/* ---- input ---- */

static int key(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
static int in_front(void) {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
static uint8_t key_was[256];
static int pressed(int vk) {   // went down since the last tick
    const int d = key(vk), was = key_was[vk];
    key_was[vk] = (uint8_t)d;
    return d && !was;
}

// nn_hid.c, the pad's thread: while the editor is on the game is given no buttons or sticks; the editor keeps the pad's
// (a stick the keyboard makes, W A S D or the arrows and I J K L, is left out: the editor reads those keys itself)
static volatile int32_t ed_stick[4];
int hos_sv_editor_on(void) { return ed_on; }
// a level opened to edit, from its first frame until Play it (the editor itself opens once the tiles are found, a few
// seconds in): no waves, test spawns, chests or gates, no Survivors HUD or game HUD (survivors_waves.c,
// survivors_spawn.c, survivors_chests.c, survivors_chase.c, survivors_hud.c, survivors_ui.c ask)
int survivors_editor_editing(void) { return level_dir[0] && level_edit && (level_wait || ed_on); }
void hos_sv_editor_pad(uint64_t *buttons, uint64_t pads, int32_t stick[4]) {
    if (!ed_on) return;
    __atomic_store_n(&ed_pad_now, pads, __ATOMIC_RELAXED);   // (a gamepad's alone: the keys' and mouse's presses are not)
    const int left_keys = key('W') || key('A') || key('S') || key('D');
    const int right_keys = key(VK_UP) || key(VK_DOWN) || key(VK_LEFT) || key(VK_RIGHT) || key('I') || key('J') || key('K') || key('L');
    for (int i = 0; i < 4; i++) ed_stick[i] = (i < 2 ? left_keys : right_keys) || ed_typing ? 0 : stick[i];
    stick[0] = stick[1] = stick[2] = stick[3] = 0;
    *buttons = 0;
}

/* ---- the camera: Unity's Scene view (survivors_editor_camera writes the game's view from it) ----
   right button held: look, W A S D move, Q down, E up, Shift faster, the wheel the speed; middle button: pan; Alt + left:
   orbit round the point at the screen's middle; Alt + right: dolly; the wheel: towards the point under the pointer;
   F: frame the model chosen, or the brush. A pad: left stick move, right stick look, L down, R up */
static double cam_eye[3], cam_yaw, cam_pitch, fly_speed = 12, pivot[3], pivot_dist = 20;
static volatile int cam_ready;   // cam_* hold the view (taken from the game's at the editor's first frame)
static int cam_framed;           // the first view of a level opened to edit: over its spawn
// the eye a tenth of a millimetre up and down each frame while the brush or a model follows the pointer: what the editor
// writes into a model's bones showed only when the view moved (2026-12-16); whether this is why is not verified
static volatile int cam_jitter;
static void cam_axes(double ax[3][3]) {   // rows: right, up, back (the camera looks down -back)
    const double sy = sin(cam_yaw), cy = cos(cam_yaw), sp = sin(cam_pitch), cp = cos(cam_pitch);
    const double a[3][3] = {{cy, 0, -sy}, {-sp * sy, cp, -sp * cy}, {cp * sy, sp, cp * cy}};
    memcpy(ax, a, sizeof a);
}
static void cam_look_from(const double target[3], double dist) {   // the eye on the line back from target
    double ax[3][3];
    cam_axes(ax);
    for (int i = 0; i < 3; i++) cam_eye[i] = target[i] + ax[2][i] * dist;
}
static void frame_spawn(float ground) {   // the first view: 20 m over the level's spawn point (else Link), looking down at it as the Survivors camera does
    const int set = survivors_lvl.spawn_set;
    const float l[3] = {set ? survivors_lvl.spawn[0] : survivors_link_pos[0], set ? survivors_lvl.spawn[1] : survivors_link_pos[1],
                        set ? survivors_lvl.spawn[2] : survivors_link_pos[2]};
    const int have = set || l[0] != 0 || l[1] != 0 || l[2] != 0;
    const double t[3] = {have ? l[0] : cam_eye[0], have ? l[1] : ground, have ? l[2] : cam_eye[2]};
    cam_pitch = atan2(2.0, 1.0);
    cam_look_from(t, 20.0 / sin(cam_pitch));
    hos_log("survivors: editor: the first view: 20 m over %s %.1f %.1f %.1f", set ? "the level's spawn point" : have ? "Link" : "the ground",
            t[0], t[1], t[2]);
}
// hos_main.c hos_oot_free_view, while the editor is on: the game's view matrix from the editor's camera
void survivors_editor_camera(Ctx *c, uint64_t view, uint64_t out) {
    if (!cam_ready) {   // (as the free camera starts: the game's eye and target, doubles at +96 and +120)
        double eye[3], target[3];
        memcpy(eye, hos_guest_base() + view + 96, sizeof eye);
        memcpy(target, hos_guest_base() + view + 120, sizeof target);
        const double x = eye[0] - target[0], y = eye[1] - target[1], z = eye[2] - target[2];
        if (!isfinite(x + y + z) || x * x + y * y + z * z < 1e-6) return;
        memcpy(cam_eye, eye, sizeof eye), cam_yaw = atan2(x, z), cam_pitch = atan2(y, hypot(x, z));
        cam_ready = 1;
        hos_log("survivors: editor: camera at %.1f %.1f %.1f", eye[0], eye[1], eye[2]);
    }
    double ax[3][3];
    cam_axes(ax);
    static int flip;
    flip ^= 1;
    const double eye[3] = {cam_eye[0], cam_eye[1] + (cam_jitter ? (flip ? 1e-4 : -1e-4) : 0), cam_eye[2]};
    for (int row = 0; row < 3; row++) {
        const float v[4] = {(float)ax[row][0], (float)ax[row][1], (float)ax[row][2],
                            (float)-(ax[row][0] * eye[0] + ax[row][1] * eye[1] + ax[row][2] * eye[2])};
        for (int col = 0; col < 4; col++) {
            uint32_t bits;
            memcpy(&bits, &v[col], 4);
            recomp_store32(c, out + (uint64_t)(row * 4 + col) * 4, bits);
        }
    }
}
void hos_mouse_editor(int on);   // display.c: 1 the mouse free and shown, 2 free and hidden (flying), 0 the game's
static int mouse_held_in_view;   // the right or middle button went down over the game, not the panel: the camera has it
static double fly_travel;        // pixels the mouse moved, plus keys and wheel, since the right button went down
static void camera_tick(double dt, int front, int over_panel, int wheel, uint64_t pad) {
    static POINT last, anchor;
    static int rmb_was, mmb_was, orbit_was, dolly_was;
    POINT p;
    GetCursorPos(&p);
    double dx = p.x - last.x, dy = p.y - last.y;
    last = p;
    if (!cam_ready) return;
    const int alt = front && key(VK_MENU), rmb = front && key(VK_RBUTTON), mmb = front && key(VK_MBUTTON), lmb = front && key(VK_LBUTTON);
    const int shift = front && key(VK_SHIFT);
    if (((rmb && !rmb_was) || (mmb && !mmb_was) || (alt && lmb && !orbit_was)) ) mouse_held_in_view = !over_panel;
    if (!rmb && !mmb && !(alt && lmb)) mouse_held_in_view = 0;
    double ax[3][3];
    cam_axes(ax);
    const double look = 0.0035;
    const int fly = rmb && !alt && mouse_held_in_view, orbit = alt && lmb && mouse_held_in_view, dolly = alt && rmb && mouse_held_in_view;
    if ((orbit && !orbit_was) || (dolly && !dolly_was)) {   // the point turned round: the ground at the screen's middle
        float g[3];
        if (aim_at(0, 0, g)) for (int i = 0; i < 3; i++) pivot[i] = g[i];
        else for (int i = 0; i < 3; i++) pivot[i] = cam_eye[i] - ax[2][i] * 20;
        pivot_dist = sqrt((cam_eye[0] - pivot[0]) * (cam_eye[0] - pivot[0]) + (cam_eye[1] - pivot[1]) * (cam_eye[1] - pivot[1]) +
                          (cam_eye[2] - pivot[2]) * (cam_eye[2] - pivot[2]));
    }
    if (fly) {   // (the pointer held where the button went down, as Unity hides it)
        if (!rmb_was) anchor = p, dx = dy = 0;
        cam_yaw -= dx * look, cam_pitch += dy * look;   // (the mouse moved back, towards the player: the view down)
        SetCursorPos(anchor.x, anchor.y), last = anchor;
        if (wheel) fly_speed = fmin(300, fmax(0.5, fly_speed * pow(1.25, wheel)));
        const double v = dt * fly_speed * (shift ? 3 : 1);
        const double f = key('W') - key('S'), r = key('D') - key('A'), u = key('E') - key('Q');
        if (!rmb_was) fly_travel = 0;
        fly_travel += fabs(dx) + fabs(dy) + (f || r || u || wheel ? 100 : 0);
        for (int i = 0; i < 3; i++) cam_eye[i] += v * (r * ax[0][i] - f * ax[2][i]) + v * u * (i == 1);
    } else if (orbit) {
        cam_yaw -= dx * look, cam_pitch += dy * look;
        cam_pitch = fmax(-1.55, fmin(1.55, cam_pitch));
        cam_look_from(pivot, pivot_dist);
    } else if (dolly) {
        pivot_dist = fmax(1, pivot_dist * exp((dx + dy) * 0.005));
        cam_look_from(pivot, pivot_dist);
    } else if (mmb && mouse_held_in_view) {   // pan: the scene follows the pointer, faster when far
        const double away = aim_ok ? sqrt((aim[0] - cam_eye[0]) * (aim[0] - cam_eye[0]) + (aim[1] - cam_eye[1]) * (aim[1] - cam_eye[1]) +
                                         (aim[2] - cam_eye[2]) * (aim[2] - cam_eye[2])) : 20;
        const double k = fmax(away, 2) * 0.0015;
        for (int i = 0; i < 3; i++) cam_eye[i] += (-dx * ax[0][i] + dy * ax[1][i]) * k;
    } else if (wheel && !over_panel && !key(VK_CONTROL)) {   // zoom towards the point under the pointer
        if (aim_ok) {
            const double t = fmax(-0.6, fmin(0.4, 0.15 * wheel));
            for (int i = 0; i < 3; i++) cam_eye[i] += (aim[i] - cam_eye[i]) * t;
        } else
            for (int i = 0; i < 3; i++) cam_eye[i] -= ax[2][i] * wheel * 3;
    }
    cam_pitch = fmax(-1.55, fmin(1.55, cam_pitch));
    // the pad
    const double sx = ed_stick[0] / 32767.0, sy = ed_stick[1] / 32767.0, lx = ed_stick[2] / 32767.0, ly = ed_stick[3] / 32767.0;
    const double dead = 0.15;
    cam_yaw -= (fabs(lx) > dead ? lx : 0) * 1.8 * dt, cam_pitch -= (fabs(ly) > dead ? ly : 0) * 1.3 * dt;
    cam_pitch = fmax(-1.55, fmin(1.55, cam_pitch));
    const double v = dt * fly_speed;
    const double pf = fabs(sy) > dead ? sy : 0, pr = fabs(sx) > dead ? sx : 0;
    const double pu = !!(pad & (1ULL << EB_R)) - !!(pad & (1ULL << EB_L));
    cam_axes(ax);
    for (int i = 0; i < 3; i++) cam_eye[i] += v * (pr * ax[0][i] - pf * ax[2][i]) + v * pu * (i == 1);
    hos_mouse_editor(fly ? 2 : 1);   // (the cursor hidden while flying; posts only on a change)
    rmb_was = rmb, mmb_was = mmb, orbit_was = orbit, dolly_was = dolly;
}
static int frame_far, frame_sel = -2;   // F again on the same model, the camera not moved since: from 2.5 times as far
static double frame_eye[3];
static double model_side(const EdActor *e, double unknown) {   // its largest side as placed, metres
    const char (*found)[64] = asset_n ? bsearch(e->name, assets, (size_t)asset_n, sizeof assets[0], cmp_str) : NULL;
    return (found && asset_size[found - assets] > 0 ? asset_size[found - assets] : unknown) * e->scale;
}
// the model's box on screen (NDC x0 y0 x1 y1): a cube of its largest side standing on its place, at least 3 % of the height
static int act_rect(const EdActor *e, double r[4]) {
    const double s = model_side(e, 2), h = s / 2;
    r[0] = r[1] = 1e9, r[2] = r[3] = -1e9;
    for (int k = 0; k < 8; k++) {
        const float p[3] = {e->pos[0] + (float)(k & 1 ? h : -h), e->pos[1] + (float)(k & 2 ? s : 0), e->pos[2] + (float)(k & 4 ? h : -h)};
        double sx, sy;
        if (!to_screen(p, &sx, &sy)) return 0;
        r[0] = fmin(r[0], sx), r[1] = fmin(r[1], sy), r[2] = fmax(r[2], sx), r[3] = fmax(r[3], sy);
    }
    for (int a = 0; a < 2; a++)
        if (r[a + 2] - r[a] < 0.03) {
            const double m = (r[a] + r[a + 2]) / 2;
            r[a] = m - 0.015, r[a + 2] = m + 0.015;
        }
    return r[2] > -1 && r[0] < 1 && r[3] > -1 && r[1] < 1;
}
static int hover_act = -1;
static void camera_frame(void) {   // F: the model chosen, else the point under the pointer, in front of the camera
    double t[3], dist;
    const int still = fabs(cam_eye[0] - frame_eye[0]) + fabs(cam_eye[1] - frame_eye[1]) + fabs(cam_eye[2] - frame_eye[2]) < 1e-3;
    frame_far = still && frame_sel == sel ? !frame_far : 0;
    if (sel >= 0 && sel < act_n) {
        const EdActor *e = &acts[sel];
        const double side = model_side(e, 4);
        t[0] = e->pos[0], t[1] = e->pos[1] + side * 0.4, t[2] = e->pos[2], dist = fmax(8, side * 1.6 + 4);
    } else if (aim_ok) t[0] = aim[0], t[1] = aim[1], t[2] = aim[2], dist = fmax(20, radius * 3);
    else return;
    if (frame_far) dist *= 2.5;
    cam_look_from(t, dist);
    memcpy(frame_eye, cam_eye, sizeof frame_eye), frame_sel = sel;
}

/* ---- the panels (laid out here, drawn by the renderer: gpu/vk/vk_editor.h) ---- */

static void it(int kind, float x0, float y0, float x1, float y1, uint32_t col, const char *text) {
    if (panel.n >= MKWVK_EDIT_ITEMS) return;
    MkwVkEditItem *e = &panel.item[panel.n++];
    e->x0 = x0, e->y0 = y0, e->x1 = x1, e->y1 = y1, e->color = col, e->kind = kind;
    snprintf(e->text, sizeof e->text, "%s", text ? text : "");
}
#define COL(r, g, b, a) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | (uint32_t)(a) << 24)
static const uint32_t c_bg = COL(16, 12, 8, 215), c_edge = COL(176, 140, 82, 255), c_text = COL(235, 225, 205, 255), c_dim = COL(160, 150, 130, 255),
                      c_gold = COL(255, 220, 120, 255), c_on = COL(90, 70, 38, 240), c_btn = COL(40, 30, 20, 235), c_bad = COL(230, 90, 80, 255),
                      c_grp = COL(110, 170, 240, 255);
static float row_h = 0.026f, text_h = 0.021f;
static void text(float x, float y, uint32_t col, const char *fmt, ...) {
    char b[64];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    it(2, x, y, x, y + text_h, col, b);
}
static float scr_aspect = 16.0f / 9;   // the window's width over its height (a square picture's width: its height / this)
static void ctext(float x0, float y0, float x1, float y1, uint32_t col, const char *s) {   // centered in the box, made smaller to fit
    const float m = (y0 + y1) / 2;
    it(6, x0 + 0.002f, m - text_h / 2, x1 - 0.002f, m + text_h / 2, col, s);
}
static void hit(float x0, float y0, float x1, float y1, int action) {
    if (hit_n < (int)(sizeof hits / sizeof *hits)) hits[hit_n++] = (EdHit){x0, y0, x1, y1, action};
}
// a picture button: the picture (kind 3: <pic_dir>\<stem>.png, made by make_thumbs.py) over a plain box, a label on a dark
// band at its foot, the edge gold when chosen
static void pic_button(float x0, float y0, float x1, float y1, int on, int action, const char *stem, const char *label) {
    it(0, x0, y0, x1, y1, c_btn, NULL);
    it(3, x0, y0, x1, y1, COL(255, 255, 255, 255), stem);
    if (label && label[0]) {
        it(0, x0, y1 - text_h - 0.004f, x1, y1, COL(0, 0, 0, 150), NULL);
        ctext(x0, y1 - text_h - 0.004f, x1, y1, on ? c_gold : c_text, label);
    }
    it(1, x0, y0, x1, y1, on ? c_gold : c_edge, NULL);
    if (on) it(1, x0 + 0.002f, y0 + 0.003f, x1 - 0.002f, y1 - 0.003f, c_gold, NULL);
    hit(x0, y0, x1, y1, action);
}
static void pic_cell(float x0, float y0, float x1, float y1, int on, int action, const char *stem) {   // a picture alone
    it(0, x0, y0, x1, y1, on ? c_on : c_btn, NULL);
    it(3, x0 + 0.002f, y0 + 0.003f, x1 - 0.002f, y1 - 0.003f, COL(255, 255, 255, 255), stem);
    it(1, x0, y0, x1, y1, on ? c_gold : c_edge, NULL);
    if (on) it(1, x0 + 0.002f, y0 + 0.003f, x1 - 0.002f, y1 - 0.003f, c_gold, NULL);
    hit(x0, y0, x1, y1, action);
}
static void button(float x0, float y0, float x1, float y1, int on, int action, const char *label) {
    it(0, x0, y0, x1, y1, on ? c_on : c_btn, NULL);
    it(1, x0, y0, x1, y1, on ? c_gold : c_edge, NULL);
    ctext(x0, y0, x1, y1, on ? c_gold : c_text, label);
    hit(x0, y0, x1, y1, action);
}
static void pencil_button(float x0, float y0, float x1, float y1, int on, int action) {   // a pencil at 45 degrees, its tip at the lower left
    static const float seg[7][4] = {{0.15f, 0.85f, 0.24f, 0.56f}, {0.24f, 0.56f, 0.72f, 0.08f}, {0.72f, 0.08f, 0.92f, 0.28f},
                                    {0.92f, 0.28f, 0.44f, 0.76f}, {0.44f, 0.76f, 0.15f, 0.85f}, {0.24f, 0.56f, 0.44f, 0.76f},
                                    {0.62f, 0.18f, 0.82f, 0.38f}};
    it(0, x0, y0, x1, y1, on ? c_on : c_btn, NULL);
    it(1, x0, y0, x1, y1, on ? c_gold : c_edge, NULL);
    const float w = (x1 - x0) * 0.7f, h = (y1 - y0) * 0.7f, ix = x0 + (x1 - x0) * 0.15f, iy = y0 + (y1 - y0) * 0.15f;
    for (int i = 0; i < 7; i++)
        it(4, ix + w * seg[i][0], iy + h * seg[i][1], ix + w * seg[i][2], iy + h * seg[i][3], on ? c_gold : c_text, NULL);
    hit(x0, y0, x1, y1, action);
}
enum { A_TOOL = 100, A_ID = 200, A_ASSET = 300, A_SIZE_DN = 1, A_SIZE_UP, A_STR_DN, A_STR_UP, A_SNAP, A_SEARCH, A_SAVE, A_LOAD, A_UNDO, A_REDO,
       A_DELETE, A_DUP, A_CLOSE, A_LIST_UP, A_LIST_DN, A_SHARE, A_HARD_DN, A_HARD_UP, A_PTURN_DN, A_PTURN_UP, A_PSIZE_DN, A_PSIZE_UP,
       A_FZONE, A_FKIND, A_FSIZE, A_FDENS_DN, A_FDENS_UP, A_FSPR_DN, A_FSPR_UP, A_FGD_DN, A_FGD_UP, A_GIZMO = 400, A_CHOICE = 500,
       A_FSET = 600, A_FGROUND = 620, A_FSZ = 640, A_LV_CLOCK = 700, A_LV_PRESET, A_LV_T_DN = A_LV_PRESET + 4, A_LV_T_UP, A_LV_FREEZE, A_LV_WAVES,
       A_LV_SET_DN, A_LV_SET_UP, A_LV_SPAWN, A_LV_SPAWN_CLEAR, A_LV_NAME, A_LV_KIND = 720, A_PIN = 800, A_HELP, A_PK_MOVE, A_PK_SIZE, A_PK_BAR, A_GROUP, A_UNGROUP, A_SLIDER = 900, A_GRID = 1000 };
enum { LV_KINDS = 16 };
static const int lv_presets[4] = {6 * 60, 12 * 60, 18 * 60, 0};   // minutes since midnight

// a slider as the game's Options draw a scale (vk_menu.cpp slider_cell): the value in the middle, a fine line under it
enum { S_SIZE, S_STR, S_HARD, S_PTURN, S_PSIZE, S_FDENS, S_TIME, S_THUMB, S_FSZ, S_N = S_FSZ + FOL_KINDS };
#define SL_IN 0.008f   // the line's inset from the box's sides
static int slider_drag = -1, slider_end;   // the slider held with the left button (-1 none) and, a range's, its end
static float sl_x0, sl_x1;                 // the held slider's line
static float frac_log(float lo, float hi, float v) { return logf(v / lo) / logf(hi / lo); }
static int slider_range(int id) { return id >= S_FSZ; }
static float pk_thumb = 0.07f;   // the picker's pictures' height, in the window's heights
static float slider_frac(int id, int end) {   // (0..1)
    switch (id) {
    case S_SIZE: return frac_log(0.5f, 120, radius);
    case S_STR: return frac_log(0.25f, 60, strength);
    case S_HARD: return hardness;
    case S_PTURN: {
        float d = fmodf(place_rot * 57.29578f, 360);
        return (d < 0 ? d + 360 : d) / 360;
    }
    case S_PSIZE: return frac_log(0.05f, 50, place_scale);
    case S_FDENS: return (fol_gdensity - 0.1f) / 0.9f;
    case S_TIME: {
        const int t = survivors_lvl_time_min();
        return t < 0 ? 0.5f : t / 1440.0f;
    }
    case S_THUMB: return (pk_thumb - 0.035f) / (0.16f - 0.035f);
    default: {
        const int k = id - S_FSZ;
        return (float)(fol_size[k][end] - FOL_SIZE_MIN) / (float)(FOL_SIZE_TOP[k] - FOL_SIZE_MIN);
    }
    }
}
static float slider_step(int id) {   // a wheel notch's or a pad press's share of the line
    switch (id) {
    case S_HARD: return 0.05f;
    case S_PTURN: return 1 / 24.0f;
    case S_FDENS: return 1 / 9.0f;
    case S_TIME: return 1 / 48.0f;
    case S_SIZE: case S_STR: case S_PSIZE: case S_THUMB: return 0.025f;
    default: return (float)FOL_SIZE_STEP / (float)(FOL_SIZE_TOP[id - S_FSZ] - FOL_SIZE_MIN);
    }
}
static void slider(float x0, float y0, float x1, float y1, int id, const char *label) {
    const int held = slider_drag == id;
    it(0, x0, y0, x1, y1, held ? c_on : c_btn, NULL);
    it(1, x0, y0, x1, y1, held ? c_gold : c_edge, NULL);
    ctext(x0, y0, x1, y1 - 0.003f, held ? c_gold : c_text, label);
    const float lx0 = x0 + SL_IN, lx1 = x1 - SL_IN, ly = y1 - 0.0055f, lw = lx1 - lx0;
    float f0 = 0, f1 = fminf(1, fmaxf(0, slider_frac(id, 0)));
    if (slider_range(id)) f0 = f1, f1 = fminf(1, fmaxf(0, slider_frac(id, 1)));
    it(0, lx0, ly - 0.001f, lx1, ly + 0.001f, COL(90, 70, 38, 220), NULL);
    it(0, lx0 + lw * f0, ly - 0.0012f, lx0 + lw * f1 + 0.001f, ly + 0.0012f, c_gold, NULL);
    if (slider_range(id))
        for (int e = 0; e < 2; e++) {
            const float x = lx0 + lw * (e ? f1 : f0);
            it(0, x - 0.001f, ly - 0.003f, x + 0.001f, ly + 0.003f, c_gold, NULL);
        }
    hit(x0, y0, x1, y1, A_SLIDER + id);
}

// the settings show while the pointer is over the rail or them (and 0.4 s after), pinned, or the pad has them
typedef struct { float x0, y0, x1, y1; int on; } EdRect;
static EdRect r_rail, r_fly, r_pick, r_bar;
static float pk_ty0, pk_ty1;   // the picture window's scroll bar's track (top, bottom)
static int ui_pinned, ui_open, pad_panel, pad_focus = -1, pad_end;
static int64_t ui_over_at;
static float ptr_x = -1, ptr_y = -1;   // the mouse in 0..1 of the window (-1: the pad's or not over it)
static float pk_x0 = 0.266f, pk_y0 = 0.02f, pk_w = 0.24f, pk_h = 0.56f;
static int pk_placed;   // 1 once the picture window is moved or sized
static int pk_cols = 1, pk_rows = 1, pk_total_rows, pk_drag;   // pk_drag: 1 moved by its title, 2 sized by its corner
static float pk_grab[2];
static int in_rect(const EdRect *r, double x, double y) { return r->on && x >= r->x0 && x <= r->x1 && y >= r->y0 && y <= r->y1; }
static const EdHit *hit_at(double x, double y) {   // the last laid out is the one on top
    for (int i = hit_n - 1; i >= 0; i--)
        if (x >= hits[i].x0 && x <= hits[i].x1 && y >= hits[i].y0 && y <= hits[i].y1) return &hits[i];
    return NULL;
}
static const EdHit *hit_find(int action) {
    for (int i = 0; i < hit_n; i++)
        if (hits[i].action == action) return &hits[i];
    return NULL;
}
static int *grid_top(void) { return tool == T_SELECT ? &sel_top : &asset_top; }   // the grid's first row shown
static const char *grid_name(int cell) {   // the model in the grid's cell (A_GRID + cell), NULL none
    const int idx = *grid_top() * pk_cols + cell;
    if (tool == T_SELECT) {
        if (idx < 0 || idx >= sel_shown_n) return NULL;
        const int e = sel_shown[idx];
        if (e >= 0) return e < act_n ? acts[e].name : NULL;
        static char gname[48];
        snprintf(gname, sizeof gname, "Group %d: %d models", -e, gm_n[-e]);
        return gname;
    }
    return idx >= 0 && idx < shown_n ? assets[shown[idx]] : NULL;
}
static void tip(float px, float py, const char *const *lines, int n) {   // a box of lines beside the point
    float w = 0;
    for (int i = 0; i < n; i++) w = fmaxf(w, 0.5f * text_h * (float)strlen(lines[i]) / scr_aspect);
    w += 0.014f;
    const float hh = (float)n * row_h + 0.008f;
    float x = px + 0.012f, y = py + 0.025f;
    if (x + w > 0.995f) x = 0.995f - w;
    if (y + hh > 0.995f) y = py - hh - 0.01f;
    it(0, x, y, x + w, y + hh, COL(16, 12, 8, 240), NULL);
    it(1, x, y, x + w, y + hh, c_edge, NULL);
    for (int i = 0; i < n; i++) text(x + 0.007f, y + 0.004f + (float)i * row_h, i ? c_text : c_gold, "%s", lines[i]);
}
static const char *const tool_short[T_N] = {"Raise", "Height", "Smooth", "Paint", "Place", "Select", "Foliage", "Level", "Design"};
static const float RX0 = 0.006f, RX1 = 0.058f, FX0 = 0.062f, FX1 = 0.262f;
// a custom level's floor (survivors_custom.c): 1 inside it, or when there is none
static int floor_in(float x, float z) {
    float lo, per;
    int survivors_custom_floor(float *low, float *period);
    return !survivors_custom_floor(&lo, &per) || (x >= lo && x <= lo + per && z >= lo && z <= lo + per);
}
static void floor_clamp(float p[3]) {
    float lo, per;
    int survivors_custom_floor(float *low, float *period);
    if (!survivors_custom_floor(&lo, &per)) return;
    p[0] = fminf(lo + per, fmaxf(lo, p[0])), p[2] = fminf(lo + per, fmaxf(lo, p[2]));
}
static void act_outline(const EdActor *e, uint32_t col) {   // its catalogue box turned and sized as placed, else its box on screen
    const char (*found)[64] = asset_n ? bsearch(e->name, assets, (size_t)asset_n, sizeof assets[0], cmp_str) : NULL;
    const float *bx = found ? asset_box[found - assets] : NULL;
    double r[4];
    if (!bx || bx[3] <= bx[0]) {
        if (act_rect(e, r)) it(1, wg_px(r[0]), wg_py(r[1]), wg_px(r[2]), wg_py(r[3]), col, NULL);
        return;
    }
    float m[9];
    double sx[8], sy[8];
    int seen = 0;
    rec_turn(e->rot, m);
    for (int k = 0; k < 8; k++) {
        const float l[3] = {bx[k & 1 ? 3 : 0] * e->scale, bx[k & 2 ? 4 : 1] * e->scale, bx[k & 4 ? 5 : 2] * e->scale};
        float p[3];
        for (int i = 0; i < 3; i++) p[i] = e->pos[i] + m[3 * i] * l[0] + m[3 * i + 1] * l[1] + m[3 * i + 2] * l[2];
        if (to_screen(p, &sx[k], &sy[k])) seen |= 1 << k;
    }
    for (int k = 0; k < 8; k++)
        for (int b = 1; b < 8; b <<= 1)
            if (!(k & b) && (seen >> k & 1) && (seen >> (k | b) & 1)) it(4, wg_px(sx[k]), wg_py(sy[k]), wg_px(sx[k | b]), wg_py(sy[k | b]), col, NULL);
}
static void panels_build(void) {
    panel.n = 0, hit_n = 0;
    static int dir_set;
    if (!dir_set) dir_set = survivors_home(panel.pic_dir, sizeof panel.pic_dir, "editor_thumbs") ? 1 : 0;
    if (tool == T_DESIGN) sketch_panels();
    if (wg_ok) {   // (the widget first: the panel goes over it)
        const uint32_t hot = c_gold, cx = COL(230, 70, 60, 255), cy = COL(90, 210, 90, 255), cz = COL(70, 130, 240, 255);
        const int on = wg_drag ? wg_drag : wg_hover;
        if (wg_mode == G_ROTATE) {
            for (int k = 0; k < WG_RING_N; k++) {
                const double *a = wg_ring[k], *b = wg_ring[(k + 1) % WG_RING_N];
                it(4, wg_px(a[0]), wg_py(a[1]), wg_px(b[0]), wg_py(b[1]), on == WG_RING ? hot : COL(240, 200, 90, 230), NULL);
            }
        } else if (wg_mode == G_SCALE) {
            it(4, wg_px(wg_o[0]), wg_py(wg_o[1]), wg_px(wg_size[0]), wg_py(wg_size[1]), on == WG_SIZE ? hot : cy, NULL);
            it(5, wg_px(wg_size[0]), wg_py(wg_size[1]), 0.011f, 0, on == WG_SIZE ? hot : cy, NULL);
        } else {
            const uint32_t col[3] = {cx, cy, cz};
            const int id[3] = {WG_X, WG_Y, WG_Z};
            for (int k = 0; k < 3; k++) {
                const uint32_t c = on == id[k] ? hot : col[k];
                it(4, wg_px(wg_o[0]), wg_py(wg_o[1]), wg_px(wg_end[k][0]), wg_py(wg_end[k][1]), c, NULL);
                it(5, wg_px(wg_end[k][0]), wg_py(wg_end[k][1]), 0.008f, 0, c, NULL);
            }
            it(5, wg_px(wg_o[0]), wg_py(wg_o[1]), 0.009f, 0, on == WG_FREE ? hot : COL(240, 240, 240, 230), NULL);
        }
    }
    const float h = row_h, hs = 0.032f;
    int found = 0, painted = 0;
    for (int i = 0; i < tile_n; i++) found += tiles[i].addr && !tiles[i].twin, painted += tiles[i].paint;
    int placed_n = 0, listed_n = 0;
    sel_shown_n = 0;   // (Select: the models placed in the level, as the search has it; a group as one picture)
    memset(gm_n, 0, sizeof gm_n);
    for (int i = 0; i < act_n; i++) {
        if (acts[i].painted || acts[i].fixed) continue;
        const int g = acts[i].group, m = has_text(acts[i].name, search);
        placed_n++, listed_n += m, gm_next[i] = -1;
        if (!g) continue;
        if (!gm_n[g]) gm_first[g] = i, gm_match[g] = 0, gm_all[g] = 1;
        else gm_next[gm_last[g]] = i;
        gm_last[g] = i, gm_n[g]++, gm_match[g] |= m, gm_all[g] &= acts[i].chosen != 0;
    }
    for (int i = 0; i < act_n; i++) {
        if (acts[i].painted || acts[i].fixed) continue;
        const int g = acts[i].group;
        if (!g) {
            if (has_text(acts[i].name, search)) sel_shown[sel_shown_n++] = i;
        } else if (gm_first[g] == i && gm_match[g]) {
            sel_shown[sel_shown_n++] = -g;
            for (int j = i; grp_open[g] && j >= 0; j = gm_next[j])
                if (has_text(acts[j].name, search)) sel_shown[sel_shown_n++] = j;
        }
    }
    if (tool == T_SELECT && view_ok)   // a dot on each chosen model
        for (int i = 0, dots = 0; i < act_n && dots < 128; i++) {
            if (!acts[i].chosen || acts[i].painted) continue;
            const float p[3] = {acts[i].pos[0], acts[i].pos[1] + 0.1f, acts[i].pos[2]};
            double sx, sy;
            if (to_screen(p, &sx, &sy)) it(5, wg_px(sx), wg_py(sy), 0.007f, 0, c_gold, NULL), dots++;
        }
    if (tool == T_SELECT && view_ok && hover_act >= 0 && hover_act < act_n && !acts[hover_act].actor)   // (no actor to glow)
        act_outline(&acts[hover_act], c_gold);
    char l[64];

    {   // the rail
        float y = 0.02f;
        const int bg = panel.n;
        it(0, RX0, y, RX1, y, c_bg, NULL);
        it(1, RX0, y, RX1, y, c_edge, NULL);
        y += 0.005f;
        ctext(RX0, y, RX1, y + h, c_gold, unsaved ? "EDIT *" : "EDIT"), y += h + 0.002f;
        const float bx0 = RX0 + 0.004f, bx1 = RX1 - 0.004f, bh = 0.036f;
        for (int i = 0; i < T_N; i++) button(bx0, y, bx1, y + bh, tool == i, A_TOOL + i, tool_short[i]), y += bh + 0.003f;
        y += 0.002f;
        panel.item[bg].y1 = panel.item[bg + 1].y1 = y;
        r_rail = (EdRect){RX0, 0.02f, RX1, y, 1};
    }
    {   // the bar along the bottom: the file's buttons; the last note over it
        const int nb = level_dir[0] ? 7 : 6;
        const float bw = 0.058f, gap = 0.004f, bh = h + 0.004f, w = (float)nb * (bw + gap) - gap + 0.012f;
        const float x0 = 0.5f - w / 2, y1 = 0.985f, y0 = y1 - bh - 0.012f;
        it(0, x0, y0, x0 + w, y1, c_bg, NULL);
        it(1, x0, y0, x0 + w, y1, c_edge, NULL);
        r_bar = (EdRect){x0, y0, x0 + w, y1, 1};
        float x = x0 + 0.006f;
        const float by = y0 + 0.006f;
        button(x, by, x + bw, by + bh, 0, A_UNDO, "Undo"), x += bw + gap;
        button(x, by, x + bw, by + bh, 0, A_REDO, "Redo"), x += bw + gap;
        button(x, by, x + bw, by + bh, unsaved, A_SAVE, unsaved ? "Save *" : "Save"), x += bw + gap;
        button(x, by, x + bw, by + bh, 0, A_LOAD, "Load"), x += bw + gap;
        if (level_dir[0]) button(x, by, x + bw, by + bh, 0, A_SHARE, "Share"), x += bw + gap;
        button(x, by, x + bw, by + bh, 0, A_CLOSE, level_dir[0] ? "Play it" : "Close"), x += bw + gap;
        button(x, by, x + bw, by + bh, 0, A_HELP, "?");
        if (note[0] && hos_now_ns() - note_at < 6000000000LL) {
            const float nw = fminf(0.6f, 0.5f * text_h * (float)strlen(note) / scr_aspect + 0.02f);
            it(0, 0.5f - nw / 2, y0 - h - 0.010f, 0.5f + nw / 2, y0 - 0.004f, c_bg, NULL);
            it(1, 0.5f - nw / 2, y0 - h - 0.010f, 0.5f + nw / 2, y0 - 0.004f, c_edge, NULL);
            ctext(0.5f - nw / 2, y0 - h - 0.010f, 0.5f + nw / 2, y0 - 0.004f, c_gold, note);
        }
    }
    r_fly.on = r_pick.on = 0;
    float pk_auto_y = 0.5f;
    if (ui_open) {   // the tool's settings
        float y = 0.02f, rest = 0;
        const int bg = panel.n;
        it(0, FX0, y, FX1, y, c_bg, NULL);
        it(1, FX0, y, FX1, y, c_edge, NULL);
        y += 0.006f;
        const float X0 = FX0 + 0.006f, X1 = FX1 - 0.006f, W = X1 - X0;
        text(X0, y + (h - text_h) / 2, c_gold, "%s", tool_names[tool]);
        button(X1 - 0.055f, y, X1, y + h, ui_pinned, A_PIN, ui_pinned ? "Pinned" : "Pin");
        y += h + 0.004f;
        static const char *const how[T_N] = {"Click raise, Shift + click lower", "Shift + click: take the height", "Click: smooth the ground",
                                             "Click: paint the ground id", "Click: place it, right click: drop it", "Click a model, Shift + click more",
                                             "Click paint, Shift + click erase", "Time of day and enemies",
                                             "Draw the plan for the AI"};
        ctext(X0, y, X1, y + h, c_dim, how[tool]), y += h + 0.002f;
        if (tool == T_HEIGHT) {
            snprintf(l, sizeof l, "Height %.1f m%s", set_height, sampled ? "" : " (where you start)");
            ctext(X0, y, X1, y + h, c_text, l), y += h + 0.002f;
        }
        if (tool <= T_PAINT || tool == T_FOLIAGE) snprintf(l, sizeof l, "Size %.1f m", radius), slider(X0, y, X1, y + hs, S_SIZE, l), y += hs + 0.004f;
        if (tool <= T_PAINT) {
            snprintf(l, sizeof l, tool == T_PAINT ? "Flow %.1f" : "Strength %.1f", strength), slider(X0, y, X1, y + hs, S_STR, l), y += hs + 0.004f;
            snprintf(l, sizeof l, "Hardness %.0f%%%s", hardness * 100, hardness > 0.995f ? " (cliff)" : hardness < 0.005f ? " (smooth)" : "");
            slider(X0, y, X1, y + hs, S_HARD, l), y += hs + 0.004f;
        }
        if (tool == T_PAINT) {
            ctext(X0, y, X1, y + h, c_dim, "Ground id (the zone's, most used first)"), y += h;
            const float bw = W / 4, side = (bw - 0.003f) * scr_aspect;   // (square tiles: the texture, the id)
            for (int i = 0; i < ids_n; i++) {
                char stem[24];
                int k = 0;
                while (k < tmpl_n && tmpl_ids[k] != ids_list[i]) k++;
                if (k < tmpl_n && tmpl_pct[k] >= 1) snprintf(l, sizeof l, "%d  %.0f%%", ids_list[i], tmpl_pct[k]);
                else snprintf(l, sizeof l, "%d", ids_list[i]);
                snprintf(stem, sizeof stem, "ground_%d", ids_list[i]);
                const int bad = ids_list[i] == 170 || ids_list[i] == 174;
                const float x0 = X0 + (float)(i % 4) * bw, y0 = y + (float)(i / 4) * (side + 0.004f);
                pic_button(x0, y0, x0 + bw - 0.003f, y0 + side, paint_id == ids_list[i], A_ID + i, stem, l);
                if (bad) it(1, x0, y0, x0 + bw - 0.003f, y0 + side, c_bad, NULL);
            }
            y += (float)((ids_n + 3) / 4) * (side + 0.004f) + 0.002f;
            if (!ids_n) ctext(X0, y, X1, y + h, c_bad, "no tile with paint found"), y += h;
        }
        if (tool == T_FOLIAGE) {
            ctext(X0, y, X1, y + h, fol_live_found() ? c_dim : c_bad,
                  fol_live_found() ? "Ground foliage (shows as you paint)" : "Ground foliage (shows after Play it)"), y += h;
            const float gw = W / 4;
            for (int k = 0; k < FOL_KINDS; k++) button(X0 + (float)k * gw, y, X0 + (float)(k + 1) * gw - 0.003f, y + h, fol_ground[k], A_FGROUND + k, fol_ground_names[k]);
            y += h + 0.004f;
            if (fol_live_found()) {
                char none[96] = "";
                for (int k = 0; k < FOL_KINDS; k++)
                    if (!fol_live[k].n_addr) snprintf(none + strlen(none), sizeof none - strlen(none), "%s%s", none[0] ? ", " : "", fol_ground_names[k]);
                if (none[0]) snprintf(l, sizeof l, "Not in this zone: %s", none), ctext(X0, y, X1, y + h, c_bad, l), y += h;
            }
            snprintf(l, sizeof l, "Density %.0f%%", fol_gdensity * 100), slider(X0, y, X1, y + hs, S_FDENS, l), y += hs + 0.004f;
            for (int k = 0; k < FOL_KINDS; k++) {
                if (!fol_ground[k]) continue;
                snprintf(l, sizeof l, "%s size %d-%d%%", fol_ground_names[k], fol_size[k][0], fol_size[k][1]);
                slider(X0, y, X1, y + hs, S_FSZ + k, l), y += hs + 0.004f;
            }
        }
        if (tool == T_PLACE) {
            snprintf(l, sizeof l, "Turn %.0f deg", slider_frac(S_PTURN, 0) * 360), slider(X0, y, X1, y + hs, S_PTURN, l), y += hs + 0.004f;
            snprintf(l, sizeof l, "Size %.2f", place_scale), slider(X0, y, X1, y + hs, S_PSIZE, l), y += hs + 0.004f;
            button(X0, y, X0 + W / 2 - 0.002f, y + h, snap, A_SNAP, snap ? "Snap to ground" : "Lift (U/J)");
            if (!snap) snprintf(l, sizeof l, "%+.1f m", lift), ctext(X0 + W / 2, y, X1, y + h, c_text, l);
            y += h + 0.004f;
            ctext(X0, y, X1, y + h, asset_pick >= 0 ? c_gold : c_dim, asset_pick >= 0 && asset_pick < asset_n ? assets[asset_pick] : "Pick a model in the window"), y += h;
        }
        if (tool == T_SELECT) {
            if (sel >= 0 && sel < act_n) {   // (the chosen model: its name, place, and three rows of buttons)
                const EdActor *e = &acts[sel];
                const float bw = W / 3;
                const int many = chosen_n();
                if (many > 1) snprintf(l, sizeof l, "%d models chosen", many), ctext(X0, y, X1, y + h, c_gold, l);
                else ctext(X0, y, X1, y + h, c_gold, e->name);
                y += h;
                if (many > 1) snprintf(l, sizeof l, "handles on %.48s", e->name);
                else snprintf(l, sizeof l, "%.1f %.1f %.1f  turn %.0f  size %.2f%s", e->pos[0], e->pos[1], e->pos[2], e->rot[1] * 57.29578f, e->scale,
                              e->actor ? "" : " (making)");
                ctext(X0, y, X1, y + h, c_dim, l), y += h + 0.002f;
                if (e->group) snprintf(l, sizeof l, "in group %d (%d models)", e->group, gm_n[e->group]);
                else snprintf(l, sizeof l, "not in a group");
                ctext(X0, y, X1, y + h, c_dim, l), y += h + 0.002f;
                for (int g = G_MOVE; g <= G_SCALE; g++) {
                    const float x0 = X0 + (float)(g - G_MOVE) * bw;
                    button(x0, y, x0 + bw - 0.003f, y + h, gizmo == g || (g == G_MOVE && gizmo == G_SELECT), A_GIZMO + g, gizmo_names[g]);
                }
                y += h + 0.004f;
                button(X0, y, X0 + bw - 0.003f, y + h, snap, A_SNAP, snap ? "Snap" : "Free");
                button(X0 + bw, y, X0 + 2 * bw - 0.003f, y + h, 0, A_DUP, "Duplicate");
                button(X0 + 2 * bw, y, X1, y + h, 0, A_DELETE, "Delete");
                y += h + 0.004f;
                button(X0, y, X0 + W / 2 - 0.003f, y + h, 0, A_GROUP, "Group (G)");
                button(X0 + W / 2, y, X1, y + h, 0, A_UNGROUP, "Ungroup (Ctrl+G)");
                y += h + 0.004f;
                ctext(X0, y, X1, y + h, c_dim, "drag the handles; F frames it"), y += h;
                ctext(X0, y, X1, y + h, c_dim, "Shift + click: add; G + click: its group"), y += h;
            } else ctext(X0, y, X1, y + h, c_dim, "or pick one in the window"), y += h, rest = 7 * h + 0.016f;   // the rows a chosen model adds
        }
        if (tool == T_LEVEL) {
            static const char *const pre_names[4] = {"Dawn", "Noon", "Dusk", "Night"};
            const float bw = W / 4, half = W / 2;
            const int minutes = survivors_lvl_time_min();
            ctext(X0, y, X1, y + h, c_gold, "Spawn point"), y += h;
            button(X0, y, X0 + half - 0.003f, y + h, spawn_pick, A_LV_SPAWN, spawn_pick ? "Click the ground" : "Set Spawn Point");
            button(X0 + half, y, X1, y + h, !survivors_lvl.spawn_set, A_LV_SPAWN_CLEAR, "Template's start");
            y += h + 0.004f;
            if (spawn_pick) snprintf(l, sizeof l, "Link follows the pointer. Esc: cancel");
            else if (survivors_lvl.spawn_set) snprintf(l, sizeof l, "Start %.1f %.1f %.1f", survivors_lvl.spawn[0], survivors_lvl.spawn[1], survivors_lvl.spawn[2]);
            else snprintf(l, sizeof l, "Start: the template's StartPos");
            ctext(X0, y, X1, y + h, c_dim, l), y += h + 0.010f;
            ctext(X0, y, X1, y + h, c_gold, "Time of day"), y += h;
            if (minutes < 0) snprintf(l, sizeof l, "Time: the game's own clock");
            else snprintf(l, sizeof l, "Time %02d:%02d%s", minutes / 60, minutes % 60, survivors_lvl.time_min < 0 ? " (the settings')" : "");
            slider(X0, y, X1, y + hs, S_TIME, l), y += hs + 0.004f;
            for (int k = 0; k < 4; k++) {
                const float x0 = X0 + (float)k * bw;
                button(x0, y, x0 + bw - 0.003f, y + h, survivors_lvl.time_min == lv_presets[k], A_LV_PRESET + k, pre_names[k]);
            }
            y += h + 0.004f;
            const int frozen = survivors_lvl.time_min >= 0 && survivors_lvl.freeze;
            button(X0, y, X0 + half - 0.003f, y + h, frozen, A_LV_FREEZE, frozen ? "Time frozen" : "Time runs");
            button(X0 + half, y, X1, y + h, survivors_lvl.time_min < 0, A_LV_CLOCK, "Settings' time");
            y += h + 0.010f;
            ctext(X0, y, X1, y + h, c_gold, "Enemies"), y += h;
            button(X0, y, X1, y + h, survivors_lvl.waves, A_LV_WAVES, survivors_lvl.waves ? "Waves on" : "Waves off (no enemies)");
            y += h + 0.004f;
            const char *set = survivors_lvl.set[0] ? survivors_lvl.set : survivors_waves_set_for(ed_map);
            button(X0, y, X0 + 0.026f, y + h, 0, A_LV_SET_DN, "<");
            snprintf(l, sizeof l, "Set: %s%s", set, survivors_lvl.set[0] ? "" : " (the map's)");
            ctext(X0 + 0.028f, y, X1 - 0.028f, y + h, c_text, l);
            button(X1 - 0.026f, y, X1, y + h, 0, A_LV_SET_UP, ">");
            y += h + 0.004f;
            const char *kinds[LV_KINDS];
            const int kn = survivors_waves_set_kinds(set, kinds, LV_KINDS);
            for (int i = 0; i < kn; i++) {
                const float x0 = X0 + (float)(i % 2) * half, y0 = y + (float)(i / 2) * (h + 0.003f);
                const int on = survivors_lvl_kind_on(kinds[i]);
                snprintf(l, sizeof l, "%s%s", on ? "" : "off: ", strncmp(kinds[i], "Enemy_", 6) ? kinds[i] : kinds[i] + 6);
                button(x0, y0, x0 + half - 0.003f, y0 + h, on, A_LV_KIND + i, l);
            }
            y += (float)((kn + 1) / 2) * (h + 0.003f) + 0.002f;
            ctext(X0, y, X1, y + h, c_dim, "Click a kind to turn it off. Bosses always come."), y += h;
            if (!level_dir[0]) ctext(X0, y, X1, y + h, c_bad, "Not a custom level: these are not saved"), y += h;
        }
        if (tool == T_DESIGN) sketch_flyout(&y, X0, X1);
        y += 0.006f;   // the foot: the level's name (Level options), the map
        if (tool == T_LEVEL && level_dir[0]) {
            const int naming = ed_typing == 2;
            const float pw = h / scr_aspect;   // (a square)
            snprintf(l, sizeof l, "%s%s", naming ? name_edit : lv_name, naming ? "_" : "");
            button(X0, y, X1 - pw - 0.003f, y + h, naming, A_LV_NAME, l);
            pencil_button(X1 - pw, y, X1, y + h, naming, A_LV_NAME);
            y += h + 0.002f;
            if (naming) ctext(X0, y, X1, y + h, c_dim, "Type the name. Enter: save. Esc: cancel"), y += h;
        }
        snprintf(l, sizeof l, "%s  fly %.0f m/s", ed_map, fly_speed), ctext(X0, y, X1, y + h, c_dim, l), y += h;
        if (!found) ctext(X0, y, X1, y + h, c_bad, "the level's tiles are not found yet"), y += h;
        y += 0.004f;
        panel.item[bg].y1 = panel.item[bg + 1].y1 = y;
        r_fly = (EdRect){FX0, 0.02f, FX1, y, 1};
        pk_auto_y = y + rest + 0.008f;
    }
    if (ui_open && (tool == T_PLACE || tool == T_SELECT)) {   // the picture window
        if (!pk_placed) pk_x0 = FX0, pk_y0 = pk_auto_y, pk_w = FX1 - FX0, pk_h = 0.975f - pk_auto_y;
        pk_w = fminf(0.9f, fmaxf(0.12f, pk_w)), pk_h = fminf(0.96f, fmaxf(0.2f, pk_h));
        pk_x0 = fminf(1 - pk_w, fmaxf(0, pk_x0)), pk_y0 = fminf(1 - pk_h, fmaxf(0, pk_y0));
        const float x0 = pk_x0, y0 = pk_y0, x1 = pk_x0 + pk_w, y1 = pk_y0 + pk_h;
        it(0, x0, y0, x1, y1, c_bg, NULL);
        it(1, x0, y0, x1, y1, c_edge, NULL);
        r_pick = (EdRect){x0, y0, x1, y1, 1};
        float y = y0 + 0.005f;
        const float sw = fminf(0.09f, pk_w * 0.4f);
        if (tool == T_PLACE) snprintf(l, sizeof l, "Models  %d of %d", shown_n, asset_n);
        else snprintf(l, sizeof l, "Placed  %d of %d", listed_n, placed_n);
        text(x0 + 0.008f, y + (h - text_h) / 2, c_gold, "%s", l);
        hit(x0, y0, x1 - 0.010f - sw, y + h, A_PK_MOVE);
        slider(x1 - 0.006f - sw, y, x1 - 0.006f, y + h + 0.004f, S_THUMB, "Pictures");
        y += h + 0.008f;
        button(x0 + 0.006f, y, x1 - 0.006f, y + h, ed_typing == 1, A_SEARCH, search[0] || ed_typing == 1 ? search : "Search models (click, type)");
        y += h + 0.004f;
        const float gx0 = x0 + 0.006f, gx1 = x1 - 0.026f, gy1 = y1 - 0.018f;
        if (tool == T_PLACE) {   // (the filters: each opens its choices over the pictures)
            const float bw = (x1 - x0 - 0.012f) / 3;
            snprintf(l, sizeof l, "Zone: %s", f_zone == 0 ? "All" : f_zone == 1 ? "This one" : area_names[f_zone - 2]);
            button(x0 + 0.006f, y, x0 + 0.006f + bw - 0.003f, y + h, chooser == 1 || f_zone != 0, A_FZONE, l);
            snprintf(l, sizeof l, "Kind: %s", f_kind < 0 ? "All" : kind_names[f_kind]);
            button(x0 + 0.006f + bw, y, x0 + 0.006f + 2 * bw - 0.003f, y + h, chooser == 2 || f_kind >= 0, A_FKIND, l);
            snprintf(l, sizeof l, "Size: %.12s", size_names[f_size]);
            button(x0 + 0.006f + 2 * bw, y, x1 - 0.006f, y + h, chooser == 3 || f_size, A_FSIZE, l);
            y += h + 0.004f;
        }
        const float gy0 = y;
        if (tool == T_PLACE && chooser) {   // (a filter's choices, two columns, where the pictures are)
            const int n = chooser == 1 ? AREA_N + 2 : chooser == 2 ? KIND_N + 1 : 5;
            const float cw = (x1 - x0 - 0.012f) / 2, ch = fminf(h, (gy1 - gy0) / (float)((n + 1) / 2));
            for (int i = 0; i < n; i++) {
                const char *c = chooser == 1 ? (i == 0 ? "All zones" : i == 1 ? "This zone" : area_names[i - 2])
                              : chooser == 2 ? (i == 0 ? "All kinds" : kind_names[i - 1]) : size_names[i];
                const int on = chooser == 1 ? f_zone == i : chooser == 2 ? f_kind == i - 1 : f_size == i;
                const float cx0 = x0 + 0.006f + (float)(i % 2) * cw, cy0 = gy0 + (float)(i / 2) * ch;
                button(cx0, cy0, cx0 + cw - 0.003f, cy0 + ch - 0.002f, on, A_CHOICE + i, c);
            }
        } else {
            const float ch = pk_thumb, cw = ch / scr_aspect;
            pk_cols = (int)((gx1 - gx0) / cw), pk_rows = (int)((gy1 - gy0) / ch);
            if (pk_cols < 1) pk_cols = 1;
            if (pk_rows < 1) pk_rows = 1;
            const int budget = (MKWVK_EDIT_ITEMS - panel.n - 80) / 4;   // (a picture is up to 4 items; the rest for what follows)
            while (pk_rows > 1 && pk_rows * pk_cols > budget) pk_rows--;
            const int n = tool == T_SELECT ? sel_shown_n : shown_n;
            pk_total_rows = (n + pk_cols - 1) / pk_cols;
            int *top = grid_top();
            if (*top > pk_total_rows - pk_rows) *top = pk_total_rows - pk_rows;
            if (*top < 0) *top = 0;
            const float ox = gx0 + (gx1 - gx0 - (float)pk_cols * cw) / 2;
            for (int r = 0; r < pk_rows; r++)
                for (int c = 0; c < pk_cols; c++) {
                    const int idx = (*top + r) * pk_cols + c;
                    if (idx >= n) break;
                    const float cx0 = ox + (float)c * cw, cy0 = gy0 + (float)r * ch, cx1 = cx0 + cw - 0.002f, cy1 = cy0 + ch - 0.003f;
                    const int a = A_GRID + r * pk_cols + c;
                    if (tool != T_SELECT) {
                        pic_cell(cx0, cy0, cx1, cy1, shown[idx] == asset_pick, a, assets[shown[idx]]);
                        continue;
                    }
                    const int e = sel_shown[idx];
                    if (e < 0) {
                        snprintf(l, sizeof l, "%s Group %d: %d", grp_open[-e] ? "-" : "+", -e, gm_n[-e]);
                        pic_button(cx0, cy0, cx1, cy1, gm_all[-e], a, acts[gm_first[-e]].name, l);
                        it(1, cx0 - 0.001f, cy0 - 0.0015f, cx1 + 0.001f, cy1 + 0.0015f, c_grp, NULL);
                        continue;
                    }
                    pic_cell(cx0, cy0, cx1, cy1, acts[e].chosen, a, acts[e].name);
                    if (acts[e].group) it(1, cx0 - 0.001f, cy0 - 0.0015f, cx1 + 0.001f, cy1 + 0.0015f, c_grp, NULL);
                }
            if (!n) ctext(gx0, gy0, gx1, gy0 + h, c_dim, tool == T_SELECT ? "no models placed yet" : "no model matches");
            const float sx0 = x1 - 0.022f, sx1 = x1 - 0.006f, ty0 = gy0 + h + 0.004f, ty1 = gy1 - h - 0.004f;
            button(sx0, gy0, sx1, gy0 + h, 0, A_LIST_UP, "^");
            button(sx0, gy1 - h, sx1, gy1, 0, A_LIST_DN, "v");
            const float mx = (sx0 + sx1) / 2;
            it(0, mx - 0.001f, ty0, mx + 0.001f, ty1, COL(90, 70, 38, 220), NULL);
            pk_ty0 = ty0, pk_ty1 = ty1;
            if (pk_total_rows > pk_rows) {
                const float a = (float)*top / (float)pk_total_rows, b = (float)(*top + pk_rows) / (float)pk_total_rows;
                it(0, mx - 0.003f, ty0 + (ty1 - ty0) * a, mx + 0.003f, ty0 + (ty1 - ty0) * b, pk_drag == 3 ? c_text : c_gold, NULL);
                hit(sx0, ty0, sx1, ty1, A_PK_BAR);
            }
        }
        it(4, x1 - 0.004f, y1 - 0.014f, x1 - 0.004f - 0.010f / scr_aspect * 1.8f, y1 - 0.004f, c_edge, NULL);   // the corner's grip
        it(4, x1 - 0.004f, y1 - 0.008f, x1 - 0.004f - 0.004f / scr_aspect * 1.8f, y1 - 0.004f, c_edge, NULL);
        hit(x1 - 0.014f, y1 - 0.016f, x1, y1, A_PK_SIZE);
    }
    // the name of the picture under the pointer (or the pad's), the help, the pad's choice
    const EdHit *hv = pad_panel ? hit_find(pad_focus) : ptr_x >= 0 ? hit_at(ptr_x, ptr_y) : NULL;
    const float tx = pad_panel && hv ? hv->x1 : ptr_x, ty = pad_panel && hv ? hv->y0 : ptr_y;
    if (pad_panel && hv) {
        it(1, hv->x0 - 0.002f, hv->y0 - 0.003f, hv->x1 + 0.002f, hv->y1 + 0.003f, c_gold, NULL);
        it(1, hv->x0 - 0.003f, hv->y0 - 0.005f, hv->x1 + 0.003f, hv->y1 + 0.005f, c_gold, NULL);
    }
    if (hv && hv->action >= A_GRID) {
        const char *name = grid_name(hv->action - A_GRID);
        if (name) tip(tx, ty, &name, 1);
    } else if (hv && hv->action == A_HELP) {
        char t[2][64], a[64];
        snprintf(t[0], sizeof t[0], "tiles %d of %d (%d paint), undo %d", found, tile_n, painted, undo_n);
        if (aim_ok) snprintf(a, sizeof a, "aim %.1f %.1f %.1f", aim[0], aim[1], aim[2]);
        else snprintf(a, sizeof a, "aim: no ground");
        snprintf(t[1], sizeof t[1], "%s", a);
        const char *lines[] = {"Keys", "Right button + W A S D, Q E: fly; wheel: speed", "Middle button: pan   Alt + left: orbit   F: frame",
                               "Ctrl + wheel: brush size (Shift: strength)", "1 to 8: tools   Ctrl + Z / Y: undo, redo",
                               "Select: Shift + click adds   G: group   Ctrl + G: ungroup   G + click: a group",
                               "Pad: A the panel, B back, Y next tool, ZR use", t[0], t[1]};
        tip(tx, ty, lines, (int)(sizeof lines / sizeof *lines));
    }
}
int hos_survivors_editor(MkwVkEditor *out) {   // the renderer's thread
    AcquireSRWLockShared(&ed_lock);
    const int on = panel_on;
    if (on) *out = panel;
    ReleaseSRWLockShared(&ed_lock);
    const int cover = __atomic_load_n(&cover_alpha, __ATOMIC_RELAXED);
    if (!cover || hos_now_ns() - cover_set_at > 40000000000LL) return on;
    if (!on) out->n = 0, out->brush_radius = 0;
    if (out->n > MKWVK_EDIT_ITEMS - 2) out->n = MKWVK_EDIT_ITEMS - 2;
    MkwVkEditItem *e = &out->item[out->n++];
    e->x0 = -0.01f, e->y0 = -0.01f, e->x1 = 1.01f, e->y1 = 1.01f, e->color = COL(0, 0, 0, cover), e->kind = 0, e->text[0] = 0;
    if (cover == 255) {
        e = &out->item[out->n++];
        e->x0 = e->x1 = 0.45f, e->y0 = 0.48f, e->y1 = 0.48f + text_h, e->color = c_dim, e->kind = 2;
        snprintf(e->text, sizeof e->text, "Loading level...");
    }
    return 1;
}

/* ---- on and off ---- */

static uint64_t served_hash[2048];   // (tentative: survivors_editor_tile_served, below)
static volatile LONG served_lock;
const char *survivors_editor_level_dir(void) { return level_dir; }
// survivors_custom.c, a level starts: a custom level's folder and map (edit 1: the editor opens in it), or none (NULL)
void survivors_editor_set_level(const char *dir, const char *map, int edit) {
    AcquireSRWLockExclusive(&ed_lock);
    snprintf(level_dir, sizeof level_dir, "%s", dir ? dir : "");
    snprintf(ed_map, sizeof ed_map, "%s", map ? map : "");
    level_edit = dir && edit;
    cover_done = 0, cover_set_at = hos_now_ns(), __atomic_store_n(&cover_alpha, level_edit ? 255 : 0, __ATOMIC_RELAXED);
    from_play = 0, cam_framed = 0;
    ground_ok = 0, tiles_looked = 0, tile_n = 0, act_n = 0, sel = -1, unsaved = 0;
    memset(movers, 0, sizeof movers);
    level_wait = dir != NULL, level_seen_at = 0;
    fol_live_free();   // (the level's grass files looked for again: a new bake, or another level)
    while (InterlockedExchange(&served_lock, 1)) YieldProcessor();
    memset(served_hash, 0, sizeof served_hash);   // (a new level: every tile new again)
    InterlockedExchange(&served_lock, 0);
    tmpl_ids_load();   // (the zone's ground ids, for Paint)
    survivors_lvl_load(dir);
    if (dir) survivors_custom_name(dir, lv_name, sizeof lv_name);
    else lv_name[0] = 0;
    cover_play = dir && !level_edit && survivors_lvl.spawn_set, spawn_put_at = 0;
    if (cover_play) __atomic_store_n(&cover_alpha, 255, __ATOMIC_RELAXED);
    if (!dir && ed_on) ed_toggle_asked = 1;   // (another level: the editor shuts)
    ReleaseSRWLockExclusive(&ed_lock);
}
// mods.c, any thread: a tile's heights were served from the level's files (the game streams tiles in as the camera
// moves): the tick searches memory again a second after the last one (find_tiles keeps the tiles found and their edits)
// (the game asks for the same files again and again: only a tile not served before counts, by its name's hash)
static volatile int64_t tile_served_at;
void survivors_editor_tile_served(const char *key) {
    uint64_t h = 1469598103934665603ULL;
    for (const char *p = key; *p; p++) h = (h ^ (uint8_t)*p) * 1099511628211ULL;
    if (!h) h = 1;
    while (InterlockedExchange(&served_lock, 1)) YieldProcessor();
    int fresh = 0;
    for (unsigned i = (unsigned)h & 2047, k = 0; k < 2048; i = (i + 1) & 2047, k++) {
        if (served_hash[i] == h) break;
        if (!served_hash[i]) { served_hash[i] = h, fresh = 1; break; }
    }
    InterlockedExchange(&served_lock, 0);
    if (fresh) __atomic_store_n(&tile_served_at, hos_now_ns(), __ATOMIC_RELAXED);
}
// survivors_ground.c: in a custom level, the ground's height is the tiles' own, as they are now (the editor's edits too)
int survivors_editor_ground(float x, float z, float *y) {
    if (!ground_ok) return 0;
    AcquireSRWLockShared(&ed_lock);
    const int ok = ground_ok && ground_at(x, z, y);
    ReleaseSRWLockShared(&ed_lock);
    return ok;
}
// While a level is edited: the game's HUD hidden, and any enemy near removed once a second (the waves' first ones are
// made before the editor knows, and the map's own may stream in)
// an actor's two fade alphas (the game's own, as when its camera is close: Link's, an NPC's), where it has them: -1 hidden,
// 0.5 see-through, 1 as drawn
static void fade_set(Ctx *c, uint64_t actor, float alpha) {
    static const struct { uint32_t slot; uint64_t vtable; uint32_t field; } fades[] = {
        {0x260, 0x80020000ULL + 0x4b4a5a0, 0x118}, {0x278, 0x80020000ULL + 0x4b4b4a8, 0x130}};
    const uint64_t comps = actor && sv_plausible(actor + 0x270, 8) ? recomp_load64(c, actor + 0x270) : 0;
    if (!comps || !sv_plausible(comps, 0x280)) return;
    uint32_t bits;
    memcpy(&bits, &alpha, 4);
    for (int i = 0; i < 2; i++) {
        const uint64_t o = recomp_load64(c, comps + fades[i].slot);
        if (o && sv_plausible(o, fades[i].field + 4) && recomp_load64(c, o) == fades[i].vtable) recomp_store32(c, o + fades[i].field, bits);
    }
}
static void ghost_gone(Ctx *c) {
    if (ghost.name[0]) slot_drop(c, &ghost);
    memset(&ghost, 0, sizeof ghost);
}
// Place's preview: the model picked at the pointer (follow: the pointer is over the game), turned and sized as it will be
// placed; made again where the pointer is once the last one is found (a few times a second), see-through where the
// model has the game's fades
static void ghost_tick(Ctx *c, int64_t now, int show, int follow) {
    if (!show || asset_pick < 0 || (!aim_ok && !ghost.name[0])) {
        if (ghost.name[0]) ghost_gone(c);
        return;
    }
    const char *name = assets[asset_pick];
    if (strcmp(ghost.name, name)) ghost_gone(c), snprintf(ghost.name, sizeof ghost.name, "%s", name), follow = 1;
    if (follow && aim_ok) {
        const float p[3] = {aim[0], aim[1] + (snap ? 0 : lift), aim[2]};
        const float dx = p[0] - ghost.pos[0], dy = p[1] - ghost.pos[1], dz = p[2] - ghost.pos[2];
        if (!ghost.made_at || ghost.rot[1] != place_rot || ghost.scale != place_scale) {
            memcpy(ghost.pos, p, sizeof ghost.pos);
            ghost.rot[0] = ghost.rot[2] = 0, ghost.rot[1] = place_rot, ghost.scale = place_scale, ghost.remake = 1;
        } else if (!ghost.remake && dx * dx + dy * dy + dz * dz > 1e-4f && !slot_move(c, &ghost, p) && dx * dx + dy * dy + dz * dz > 0.0625f)
            memcpy(ghost.pos, p, sizeof ghost.pos), ghost.remake = 1;   // (not found yet: made again where the pointer is)
    }
    slot_tick(c, &ghost, now);
    if (ghost.actor) fade_set(c, ghost.actor, 0.5f);
}
static void editing_tick(Ctx *c, uint64_t actor, int64_t now) {
    extern uint32_t hos_gameplay_hud_hidden;   // (hos_wide_ui.c; put back as it was when the editing ends)
    static int hud_held, hud_was;
    if (!hud_held) hud_was = (int)__atomic_load_n(&hos_gameplay_hud_hidden, __ATOMIC_RELAXED), hud_held = 1;
    __atomic_store_n(&hos_gameplay_hud_hidden, 1u, __ATOMIC_RELAXED);
    static int64_t swept;
    if (now - swept >= 1000000000LL) {
        swept = now;
        float at[3] = {0, 0, 0};
        if (actor && sv_plausible(actor + 0x31c, 12)) for (int i = 0; i < 3; i++) at[i] = oot_load_float(c, actor + 0x31c + 4 * (uint64_t)i);
        uint64_t foes[64];
        const int n = survivors_actors_named(c, "Enemy_", at, 400, foes, 64);
        for (int i = 0; i < n; i++) survivors_actor_remove(c, foes[i], "editor: no enemies while editing");
        uint64_t pots[16];
        const int np = survivors_actors_named(c, "Obj_Pot_", at, 400, pots, 16);
        for (int i = 0; i < np; i++) survivors_actor_remove(c, pots[i], "editor: no pots while editing");
        if (n || np) hos_log("survivors: editor: %d enemies, %d pots removed (editing)", n, np);
    }
    (void)hud_was;
}
static void editing_end(void) {   // (the HUD as it was)
    extern uint32_t hos_gameplay_hud_hidden;
    __atomic_store_n(&hos_gameplay_hud_hidden, 0u, __ATOMIC_RELAXED);
}
static void open_editor(Ctx *c) {
    cam_ready = 0;   // (the camera starts where the game's is)
    ed_on = 1;
    void hos_mouse_editor(int on);   // (display.c: the mouse free, its cursor shown, as over a menu)
    hos_mouse_editor(1);
    hos_oot_live_crawl("!hold 1");
    if (scfg_waves_was < 0) scfg_waves_was = scfg.waves, scfg_spawn_max_was = scfg.spawn_max;
    scfg.waves = 0, scfg.spawn_max = 0;
    assets_load(), assets_filter();
    if (!tiles_looked) find_tiles();
    say("on");
}
// Play it: the edits saved (close_editor), the level baked and laid again (survivors_custom_relayer: the collision of the
// models placed written into the loaded tiles) and played from where Link stands, or started again as the pause menu's Restart does; the pause menu's
// Back to Editor opens the editor again
static int replay_loading;
static volatile int back_asked;
int survivors_editor_can_go_back(void) { return from_play && level_dir[0] && !ed_on; }
void survivors_editor_back_ask(void) { back_asked = 1; }
static void play_now(void) {
    int survivors_custom_relayer(void);
    void survivors_pause_restart_ask(void);
    play_asked = 0;
    if (unsaved) edits_save();
    const int laid = survivors_custom_relayer();
    if (!laid) return say("Play it: no custom level laid (the level plays on)");
    from_play = 1, replay_loading = 0;
    if (laid == 2) {   // the collision written live: the run starts again where Link stands, as survivors_death.c's Continue
        __atomic_fetch_add(&survivors_run_gen, 1, __ATOMIC_ACQ_REL);
        survivors_stats_again();
        topdown_field = 0;
        return say("Play it: saved; the level plays from here with its new collision");
    }
    replay_at = hos_now_ns();
    survivors_pause_restart_ask();
    say("Play it: saved; the level starts again with its models solid");
}
// survivors_pause.c: the pause menu's Restart or the end screen's Retry loads the level again
void survivors_editor_restarted(void) {
    if (!level_dir[0] || ed_on || replay_at) return;
    char dir[MAX_PATH], map[64];
    snprintf(dir, sizeof dir, "%s", level_dir), snprintf(map, sizeof map, "%s", ed_map);
    const int was_from_play = from_play;
    survivors_editor_set_level(dir, map, 0);
    from_play = was_from_play, replay_loading = 0, replay_at = hos_now_ns();
    hos_log("survivors: editor: the level starts again: its edits and spawn point wait for the new load");
}
static void close_editor(Ctx *c) {
    stroke_end();
    spawn_cancel();
    if (level_dir[0] && unsaved) edits_save();   // (a level's edits are kept on close)
    ghost_gone(c);
    hover_grow(c, -1);
    ed_on = 0, ed_typing = 0;
    void hos_mouse_editor(int on);
    hos_mouse_editor(0);
    hos_oot_live_crawl("!hold 0");
    if (scfg_waves_was >= 0) scfg.waves = scfg_waves_was, scfg.spawn_max = scfg_spawn_max_was, scfg_waves_was = -1;
    AcquireSRWLockExclusive(&ed_lock);
    panel_on = 0;
    ReleaseSRWLockExclusive(&ed_lock);
    if (!survivors_editor_editing()) editing_end();
    hos_log("survivors: editor: off%s", unsaved ? " (unsaved edits)" : "");
}

static void type_keys(void) {   // the search box: letters, digits, _ and Backspace; Enter or Esc leaves it
    for (int vk = 'A'; vk <= 'Z'; vk++)
        if (pressed(vk) && strlen(search) < sizeof search - 1) search[strlen(search)] = (char)tolower(vk);
    for (int vk = '0'; vk <= '9'; vk++)
        if (pressed(vk) && strlen(search) < sizeof search - 1) search[strlen(search)] = (char)vk;
    if (pressed(VK_OEM_MINUS) && key(VK_SHIFT) && strlen(search) < sizeof search - 1) search[strlen(search)] = '_';
    if (pressed(VK_BACK) && search[0]) search[strlen(search) - 1] = 0;
    if (pressed(VK_RETURN) | pressed(VK_ESCAPE)) ed_typing = 0;
    assets_filter();
}
static void name_save(void) {
    char said[96];
    if (survivors_custom_rename(level_dir, name_edit, said, sizeof said)) survivors_custom_name(level_dir, lv_name, sizeof lv_name);
    say("%s", said);
}
static void name_keys(void) {   // the level's name: letters (Shift: capitals), digits, space, - and _, Backspace; Enter saves it, Esc leaves it
    size_t n = strlen(name_edit);
    const int shift = key(VK_SHIFT);
    for (int vk = 'A'; vk <= 'Z'; vk++)
        if (pressed(vk) && n < sizeof name_edit - 1) name_edit[n++] = (char)(shift ? vk : tolower(vk));
    for (int vk = '0'; vk <= '9'; vk++)
        if (pressed(vk) && n < sizeof name_edit - 1) name_edit[n++] = (char)vk;
    if (pressed(VK_SPACE) && n < sizeof name_edit - 1) name_edit[n++] = ' ';
    if (pressed(VK_OEM_MINUS) && n < sizeof name_edit - 1) name_edit[n++] = shift ? '_' : '-';
    if (pressed(VK_BACK) && n) n--;
    name_edit[n] = 0;
    const int save = pressed(VK_RETURN), cancel = pressed(VK_ESCAPE);
    if (save) name_save();
    if (save || cancel) ed_typing = 0;
}
static void spawn_cancel(void) {
    if (!spawn_pick) return;
    spawn_pick = 0;
    hos_oot_link_to(spawn_back);
    say("spawn point not changed");
}
static void lv_changed(Ctx *c) {   // a level option changed: the hour set now, so the sun moves at once
    survivors_lvl_gen++, unsaved = 1;
    const int t = survivors_lvl_time_min();
    if (t >= 0) oot_set_time_s(c, (unsigned)t * 60);
}
static void slider_set(Ctx *c, int id, int end, float f) {
    f = fminf(1, fmaxf(0, f));
    switch (id) {
    case S_SIZE: radius = 0.5f * powf(240, f); break;
    case S_STR: strength = 0.25f * powf(240, f); break;
    case S_HARD: hardness = roundf(f * 20) / 20; break;
    case S_PTURN: place_rot = roundf(f * 24) / 24 * 6.2831853f; break;
    case S_PSIZE: place_scale = 0.05f * powf(1000, f); break;
    case S_FDENS: fol_gdensity = 0.1f + roundf(f * 9) / 9 * 0.9f; break;
    case S_TIME: {
        const int t = ((int)roundf(f * 96) * 15) % 1440;
        if (t != survivors_lvl.time_min) survivors_lvl.time_min = t, lv_changed(c);
        break;
    }
    case S_THUMB: pk_thumb = 0.035f + f * (0.16f - 0.035f); break;
    default: {
        const int k = id - S_FSZ, st = FOL_SIZE_STEP;
        int v = FOL_SIZE_MIN + (int)roundf(f * (float)(FOL_SIZE_TOP[k] - FOL_SIZE_MIN) / (float)st) * st;
        v = end ? (v < fol_size[k][0] ? fol_size[k][0] : v) : (v > fol_size[k][1] ? fol_size[k][1] : v);
        fol_size[k][end] = v;
    }
    }
}
static void slider_nudge(Ctx *c, int id, int end, int dir) { slider_set(c, id, end, slider_frac(id, end) + (float)dir * slider_step(id) * 1.0001f); }
static int grid_scroll(int rows) {   // 1 when the grid's first row moved
    int *top = grid_top();
    const int was = *top;
    *top += rows;
    if (*top > pk_total_rows - pk_rows) *top = pk_total_rows - pk_rows;
    if (*top < 0) *top = 0;
    return *top != was;
}
static void act(Ctx *c, int a);
// A on a range slider: its other end
static void pad_nav(Ctx *c, uint64_t down) {
    const EdHit *f = hit_find(pad_focus);
    if (!f && (f = hit_find(A_TOOL + tool)) == NULL) return;
    pad_focus = f->action;
    const int a = f->action, is_sl = a >= A_SLIDER && a < A_SLIDER + S_N;
    const int dx = !!(down & (1ULL << EB_RIGHT)) - !!(down & (1ULL << EB_LEFT)), dy = !!(down & (1ULL << EB_DOWN)) - !!(down & (1ULL << EB_UP));
    if (down & (1ULL << EB_A)) {
        if (!is_sl) act(c, a);
        else if (slider_range(a - A_SLIDER)) pad_end = !pad_end;
        return;
    }
    if (is_sl && dx) {
        slider_nudge(c, a - A_SLIDER, slider_range(a - A_SLIDER) ? pad_end : 0, dx);
        return;
    }
    if (!dx && !dy) return;
    if (a >= A_GRID && dy) {
        const int row = (a - A_GRID) / pk_cols;
        if (((dy < 0 && row == 0) || (dy > 0 && row == pk_rows - 1)) && grid_scroll(dy)) return;
    }
    const float cx = (f->x0 + f->x1) / 2, cy = (f->y0 + f->y1) / 2;
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < hit_n; i++) {
        const int b = hits[i].action;
        if (b == a || b == A_PK_MOVE || b == A_PK_SIZE || b == A_PK_BAR) continue;
        const float ax = ((hits[i].x0 + hits[i].x1) / 2 - cx) * scr_aspect, ay = (hits[i].y0 + hits[i].y1) / 2 - cy;   // (in heights)
        const float along = dx ? ax * (float)dx : ay * (float)dy, side = dx ? fabsf(ay) : fabsf(ax);
        if (along <= 0.002f) continue;
        const float d = along + 2.5f * side;
        if (d < bd) bd = d, best = i;
    }
    if (best >= 0) pad_focus = hits[best].action, pad_end = 0;
}
static void act(Ctx *c, int a) {
    if (tool == T_DESIGN && sketch_act(a)) return;
    if (a >= A_TOOL && a < A_TOOL + T_N) {
        tool = a - A_TOOL, ed_typing = 0, chooser = 0;
    }
    else if (a >= A_FSET && a < A_FSET + FOL_SET) { if (a - A_FSET < fol_n) set_toggle(fol_set[a - A_FSET]); }
    else if (a >= A_FGROUND && a < A_FGROUND + FOL_KINDS) fol_ground[a - A_FGROUND] = !fol_ground[a - A_FGROUND];
    else if (a >= A_ID && a < A_ID + ED_IDS) paint_id = ids_list[a - A_ID];
    else if (a >= A_GRID) {
        const int idx = *grid_top() * pk_cols + a - A_GRID;
        if (tool == T_SELECT && idx < sel_shown_n) {   // (a group's picture: its models listed or not, and all chosen)
            const int e = sel_shown[idx], add = key(VK_SHIFT), g_held = key('G');
            g_click |= g_held;
            if (e < 0) {
                if (!add) grp_open[-e] = !grp_open[-e];
                sel_group_of(gm_first[-e], add);
            } else if (g_held) sel_group_of(e, add);
            else if (add) sel_toggle(e);
            else sel_one(e);
        }
        else if (tool == T_PLACE && idx < shown_n) asset_pick = shown[idx];
    }
    else if (a == A_PIN) ui_pinned = !ui_pinned;
    else if (a == A_FZONE) chooser = chooser == 1 ? 0 : 1;
    else if (a == A_FKIND) chooser = chooser == 2 ? 0 : 2;
    else if (a == A_FSIZE) chooser = chooser == 3 ? 0 : 3;
    else if (a >= A_CHOICE && a < A_CHOICE + 64) {
        const int i = a - A_CHOICE;
        if (chooser == 1) f_zone = i;
        else if (chooser == 2) f_kind = i - 1;
        else if (chooser == 3) f_size = i;
        chooser = 0, asset_top = 0, assets_filter();
    }
    else if (a == A_SNAP) snap = !snap;
    else if (a == A_SEARCH) ed_typing = ed_typing == 1 ? 0 : 1;
    else if (a == A_LV_NAME && ed_typing == 2) name_save(), ed_typing = 0;
    else if (a == A_LV_NAME) snprintf(name_edit, sizeof name_edit, "%s", lv_name), ed_typing = 2;
    else if (a == A_SAVE) edits_save();
    else if (a == A_LOAD) edits_load(c, 0);
    else if (a == A_UNDO) do_undo(c, 1);
    else if (a == A_REDO) do_undo(c, 0);
    else if (a == A_DELETE) delete_chosen(c);
    else if (a == A_DUP) dup_chosen();   // (beside them, as Ctrl + D)
    else if (a == A_GROUP) group_chosen();
    else if (a == A_UNGROUP) ungroup_chosen();
    else if (a == A_LV_CLOCK) survivors_lvl.time_min = -1, survivors_lvl.freeze = 0, lv_changed(c);
    else if (a >= A_LV_PRESET && a < A_LV_PRESET + 4) survivors_lvl.time_min = lv_presets[a - A_LV_PRESET], lv_changed(c);
    else if (a == A_LV_FREEZE) {
        if (survivors_lvl.time_min < 0) survivors_lvl.time_min = survivors_lvl_time_min() < 0 ? 12 * 60 : survivors_lvl_time_min(), survivors_lvl.freeze = 0;
        survivors_lvl.freeze = !survivors_lvl.freeze, lv_changed(c);
    }
    else if (a == A_LV_WAVES) survivors_lvl.waves = !survivors_lvl.waves, lv_changed(c);
    else if (a == A_LV_SPAWN) {
        if (spawn_pick) spawn_cancel();
        else {
            for (int i = 0; i < 3; i++) spawn_back[i] = spawn_moved_to[i] = survivors_link_pos[i];
            spawn_pick = 1;
        }
    }
    else if (a == A_LV_SPAWN_CLEAR) {
        if (spawn_pick) spawn_cancel();
        if (survivors_lvl.spawn_set) survivors_lvl.spawn_set = 0, survivors_lvl_gen++, unsaved = 1, say("spawn point: the template's start (from the next start)");
    }
    else if (a == A_LV_SET_DN || a == A_LV_SET_UP) {   // (-1: the map's own set)
        const int n = survivors_waves_set_n();
        int i = -1;
        for (int k = 0; k < n; k++)
            if (!strcmp(survivors_lvl.set, survivors_waves_set_id(k))) i = k;
        i = (i + 1 + (a == A_LV_SET_UP ? 1 : n)) % (n + 1) - 1;
        snprintf(survivors_lvl.set, sizeof survivors_lvl.set, "%s", i < 0 ? "" : survivors_waves_set_id(i)), lv_changed(c);
    }
    else if (a >= A_LV_KIND && a < A_LV_KIND + LV_KINDS) {
        const char *kinds[LV_KINDS];
        const int kn = survivors_waves_set_kinds(survivors_lvl.set[0] ? survivors_lvl.set : survivors_waves_set_for(ed_map), kinds, LV_KINDS);
        if (a - A_LV_KIND < kn) survivors_lvl_kind_toggle(kinds[a - A_LV_KIND]), lv_changed(c);
    }
    else if (a == A_CLOSE) ed_toggle_asked = 1, level_edit = 0, play_asked = level_dir[0] != 0;   // (Play it: saved, then started again)
    else if (a == A_SHARE) {
        int survivors_custom_share(const char *level_dir, char *said, size_t cap);   // survivors_custom.c
        if (unsaved) edits_save();
        char said[96];
        survivors_custom_share(level_dir, said, sizeof said);
        say("%s", said);
    }
    else if (a >= A_GIZMO && a < A_GIZMO + 4) gizmo = a - A_GIZMO, tool = T_SELECT;
    else if (a == A_LIST_UP) grid_scroll(-pk_rows);
    else if (a == A_LIST_DN) grid_scroll(pk_rows);
}
// the placed model under the screen point: of the boxes it is in, the one it is nearest the middle of (by the box's
// size); a model too near the camera for a box: within ~5 % of the height of a point 1 m over its place
// the pointer's ray through the model's box, then the box's grid cells: the distance along the ray to the first cell
// with mesh in it (-1: no box in the catalogue, 0: missed)
static double act_hit(const EdActor *e, const double eye[3], const double dir[3], double *cell) {
    const char (*found)[64] = asset_n && asset_cells ? bsearch(e->name, assets, (size_t)asset_n, sizeof assets[0], cmp_str) : NULL;
    if (!found || !asset_cells[found - assets] || e->scale < 1e-4f) return -1;
    const uint64_t coarse = asset_cells[found - assets];
    PickGrid g = {{0}, {4, 4, 4}, (const uint8_t *)&coarse};   // (the catalogue's 4x4x4 in the same bit order, its bytes low first)
    memcpy(g.box, asset_box[found - assets], sizeof g.box);
    if (asset_grid && asset_grid[found - assets].n[0]) g = asset_grid[found - assets];
    const float *bx = g.box;
    float m[9];
    rec_turn(e->rot, m);
    const double k = 1.0 / e->scale, w[3] = {eye[0] - e->pos[0], eye[1] - e->pos[1], eye[2] - e->pos[2]};
    double o[3], d[3];
    for (int j = 0; j < 3; j++)   // into the model's own metres: its turn's rows transposed, then its size
        o[j] = (m[j] * w[0] + m[3 + j] * w[1] + m[6 + j] * w[2]) * k, d[j] = (m[j] * dir[0] + m[3 + j] * dir[1] + m[6 + j] * dir[2]) * k;
    double cw[3];
    for (int a = 0; a < 3; a++) cw[a] = fmax(bx[a + 3] - bx[a], 1e-3) / g.n[a];
    if (cell) *cell = e->scale * (cw[0] + cw[1] + cw[2]) / 3;   // a grid cell's mean side, metres
    double lo[3], span[3], t0 = 0, t1 = 1e9;
    for (int a = 0; a < 3; a++) {
        span[a] = fmax(bx[a + 3] - bx[a], 0.1);
        lo[a] = (bx[a] + bx[a + 3]) / 2 - span[a] / 2;   // (a thin box hit as 10 cm thick)
        if (fabs(d[a]) < 1e-12) {
            if (o[a] < lo[a] || o[a] > lo[a] + span[a]) return 0;
            continue;
        }
        double ta = (lo[a] - o[a]) / d[a], tb = (lo[a] + span[a] - o[a]) / d[a];
        if (ta > tb) { const double t = ta; ta = tb, tb = t; }
        t0 = fmax(t0, ta), t1 = fmin(t1, tb);
        if (t0 > t1) return 0;
    }
    double t = t0, tmax[3], tdelta[3];
    int c[3], step[3];
    for (int a = 0; a < 3; a++) {   // the cells walked one by one along the ray (Amanatides and Woo)
        const double p = o[a] + d[a] * t;
        c[a] = (int)floor((p - bx[a]) / cw[a]), c[a] = c[a] < 0 ? 0 : c[a] >= g.n[a] ? g.n[a] - 1 : c[a];
        step[a] = d[a] > 0 ? 1 : -1;
        tmax[a] = fabs(d[a]) < 1e-12 ? 1e30 : t + (bx[a] + (c[a] + (d[a] > 0)) * cw[a] - p) / d[a];
        tdelta[a] = fabs(d[a]) < 1e-12 ? 1e30 : cw[a] / fabs(d[a]);
    }
    int outside = t0 > 0;   // a camera in a filled cell of a model's grid: no hit until the ray leaves it
    for (int k = 0; k < 512 && t <= t1; k++) {
        const int i = c[0] + g.n[0] * (c[1] + g.n[1] * c[2]);
        if (!(g.bits[i >> 3] >> (i & 7) & 1)) outside = 1;
        else if (outside) return fmax(t, 1e-6);
        const int a = tmax[0] < tmax[1] ? (tmax[0] < tmax[2] ? 0 : 2) : (tmax[1] < tmax[2] ? 1 : 2);
        t = tmax[a], c[a] += step[a], tmax[a] += tdelta[a];
        if (c[a] < 0 || c[a] >= g.n[a]) break;
    }
    return 0;
}
static int pick_actor(double nx, double ny, double aspect) {
    int best = -1;
    double eye[3] = {0}, dir[3] = {0}, bt = 1e18, tg = 1e18;
    float gp[3];
    if (view_ray(nx, ny, eye, dir)) {
        if (aim_at(nx, ny, gp)) tg = sqrt((gp[0] - eye[0]) * (gp[0] - eye[0]) + (gp[1] - eye[1]) * (gp[1] - eye[1]) + (gp[2] - eye[2]) * (gp[2] - eye[2]));
        for (int i = 0; i < act_n; i++) {
            if (acts[i].painted || acts[i].fixed) continue;   // (painted away with the Foliage tool)
            double cell = 0;
            const double t = act_hit(&acts[i], eye, dir, &cell);
            if (t > 0 && t < tg && t + cell / 2 < bt) bt = t + cell / 2, best = i;   // (its mesh is somewhere in the cell met: half a cell on)
        }
    }
    if (best >= 0) return best;
    double bd = 1e9, pd = 0.1 * 0.1;
    for (int i = 0; i < act_n; i++) {
        if (acts[i].painted || acts[i].fixed || act_hit(&acts[i], eye, dir, NULL) >= 0) continue;
        double r[4];
        if (act_rect(&acts[i], r)) {
            if (nx < r[0] || nx > r[2] || ny < r[1] || ny > r[3]) continue;
            const double dx = (nx - (r[0] + r[2]) / 2) / (r[2] - r[0]), dy = (ny - (r[1] + r[3]) / 2) / (r[3] - r[1]), d = dx * dx + dy * dy;
            if (d < bd) bd = d, best = i;
            continue;
        }
        double sx, sy;
        float p[3] = {acts[i].pos[0], acts[i].pos[1] + 1.0f, acts[i].pos[2]};
        if (bd < 1e9 || !to_screen(p, &sx, &sy)) continue;
        const double dx = (sx - nx) * aspect, dy = sy - ny, d = dx * dx + dy * dy;
        if (d < pd) pd = d, best = i;
    }
    return best;
}

// a drag of many chosen models: the others keep their place to the one with the handles, turned about it and sized from it
static float dm_p0[ED_ACTORS][3], dm_r0[ED_ACTORS], dm_s0[ED_ACTORS], dm_yaw[ED_ACTORS];   // dm_yaw: a turn put in at the release
static uint64_t dm_actor[ED_ACTORS];
static uint8_t dm_live[ED_ACTORS];   // 1 moved by its bones, 2 made again at the release
static int dm_n;
static void drag_members_begin(void) {
    memset(dm_live, 0, sizeof dm_live);
    dm_n = 0;
    for (int i = 0; i < act_n; i++) {
        if (!acts[i].chosen) continue;
        memcpy(dm_p0[i], acts[i].pos, sizeof dm_p0[i]);
        dm_r0[i] = acts[i].rot[1], dm_s0[i] = acts[i].scale, dm_actor[i] = acts[i].actor, dm_n++;
    }
}
static int slot_room(const EdActor *e) {
    for (int i = 0; i < MV_SLOTS; i++)
        if (movers[i].who == e || !movers[i].who) return 1;
    return 0;
}
static void members_follow(Ctx *c, int lead, const float p0[3], float r0, float s0) {
    const EdActor *e = &acts[lead];
    const float d = e->rot[1] - r0, k = e->scale / (s0 > 1e-4f ? s0 : 1), cs = cosf(d), sn = sinf(d);
    for (int i = 0; i < act_n; i++) {
        if (i == lead || !acts[i].chosen || acts[i].painted) continue;
        EdActor *m = &acts[i];
        const float ox = dm_p0[i][0] - p0[0], oy = dm_p0[i][1] - p0[1], oz = dm_p0[i][2] - p0[2];
        const float to[3] = {e->pos[0] + k * (cs * ox + sn * oz), e->pos[1] + k * oy, e->pos[2] + k * (cs * oz - sn * ox)};   // (slot_bones' turn)
        const float yaw = dm_r0[i] + d, size = fminf(50, fmaxf(0.05f, dm_s0[i] * k));
        if (!memcmp(to, m->pos, sizeof to) && yaw == (dm_live[i] == 2 ? dm_yaw[i] : m->rot[1]) && size == m->scale) continue;
        const float yaw_was = m->rot[1];
        m->rot[1] = yaw;   // (before slot_bones: its ai_turn_note keeps e->rot, else ai_turn_one turns the bones again)
        const int live = dm_live[i] != 2 && m->actor && !m->remake && m->actor == dm_actor[i] && slot_room(m) &&
                         slot_bones(c, m, to, size, yaw, dm_p0[i], dm_r0[i], dm_s0[i]);
        if (!live) m->rot[1] = yaw_was, dm_yaw[i] = yaw;
        memcpy(m->pos, to, sizeof to), m->scale = size;
        dm_live[i] = live ? 1 : 2;
    }
    unsaved = 1;
}
static void members_end(void) {   // their bones stay as written; their slots go for the next drag
    for (int i = 0; dm_n > 1 && i < act_n; i++) {
        if (dm_live[i] == 2) acts[i].rot[1] = dm_yaw[i], acts[i].remake = 1;
        for (int k = 0; dm_live[i] && k < MV_SLOTS; k++)
            if (movers[k].who == &acts[i]) memset(&movers[k], 0, sizeof movers[k]);
    }
    dm_n = 0;
}

// Hyrule Survivors' tick (hos_main.c), the game's thread, each frame while Link plays
/* test (TRIFORCE_SURVIVORS_EDITOR_MOVETEST=1, 2026-12-16): the boss portal and a water disc made 6 m from Link, then
   moved by slot_bones between 4 spots round him every 2 s (x+, z+, x-, z-), sized 1, 2, 3, 1.5; each step logged, so a
   shot a second into a step shows whether what is drawn followed */
static void move_test(Ctx *c, uint64_t link, int64_t now) {
    static int on = -1, step = -1;
    static int64_t t0;
    static float home[3];
    static EdActor m[2];
    if (on < 0) on = getenv("TRIFORCE_SURVIVORS_EDITOR_MOVETEST") != NULL;
    if (!on || !link || !sv_plausible(link + 0x31c, 12)) return;
    if (!t0) {
        memcpy(home, A64_PTR(link + 0x31c), sizeof home);
        t0 = now;
        const char *names[2] = {SV_PORTAL_ACTOR, "Obj_WaterPlaneCircle_A_01"};
        for (int i = 0; i < 2; i++) {
            snprintf(m[i].name, sizeof m[i].name, "%s", names[i]);
            m[i].pos[0] = home[0] + 6, m[i].pos[1] = home[1] + 0.05f, m[i].pos[2] = home[2] + (i ? 3.0f : -3.0f);
            m[i].scale = 1, m[i].remake = 1;
        }
        hos_log("survivors: editor: move test: Link at %.1f %.1f %.1f", home[0], home[1], home[2]);
    }
    const int s = (int)((now - t0) / 2000000000LL) - 2;   // (2 s to make and find them, then a step every 2 s)
    static const float dx[4] = {6, 0, -6, 0}, dz[4] = {0, 6, 0, -6}, sz[4] = {1, 2, 3, 1.5f};
    for (int i = 0; i < 2; i++) {
        make_budget = 1;
        slot_tick(c, &m[i], now);
        if (s < 0 || !m[i].actor) continue;
        const int k = s % 4;
        const float to[3] = {home[0] + dx[k], home[1] + 0.05f, home[2] + dz[k] + (i ? 3.0f : -3.0f)};
        const int ok = slot_bones(c, &m[i], to, sz[k], 0, m[i].made_pos, 0, m[i].scale);
        if (s != step || i) {
            if (s != step || (i && s == step)) {
                int bones = 0;
                const uint64_t w = sv_model_worlds(c, m[i].actor, &bones);
                float b0[3] = {0, 0, 0};
                if (w) for (int n = 0; n < 3; n++) b0[n] = oot_load_float(c, w + 48 + 4 * (uint64_t)n);
                static int told_step[2] = {-1, -1};
                if (told_step[i] != s)
                    told_step[i] = s, hos_log("survivors: editor: move test: step %d: %s to %.1f %.1f %.1f size %.1f: %s (bones %d, root at %.2f %.2f %.2f)", s,
                                              m[i].name, to[0], to[1], to[2], sz[k], ok ? "written" : "NOT written", bones, b0[0], b0[1], b0[2]);
            }
        }
    }
    step = s;
}
void survivors_editor_ai_tick(Ctx *c, int64_t now);
void survivors_editor_tick(Ctx *c, uint64_t actor, int64_t now) {
    survivors_editor_ai_tick(c, now);
    move_test(c, actor, now);
    const int front = in_front();
    // a custom level: once in play its tiles are searched for (they stream in: tried at 2, 4, 6... s, up to 20 s), then
    // its edits put in; to edit, the editor opens
    if (level_wait && replay_at) {   // (Play it: wait for the restarted map's load; the old map is still in memory a moment)
        int hos_oot_map_loading(Ctx *c);
        static int64_t loaded_at;
        if (hos_oot_map_loading(c)) replay_loading = 1, loaded_at = 0;
        else if (replay_loading && !loaded_at) loaded_at = now;
        // the game may keep the map's files from the last load and read none again: its load's end is enough
        const int served = __atomic_load_n(&tile_served_at, __ATOMIC_RELAXED) > replay_at + 2000000000LL;
        if (served || (loaded_at && now - loaded_at > 1000000000LL) || now - replay_at > 60000000000LL) {
            hos_log("survivors: editor: Play it: the map is loaded again (%s): its edits are looked for",
                    served ? "a tile read" : loaded_at ? "the load ended" : "60 s");
            replay_at = 0, replay_loading = 0, loaded_at = 0;
        }
        level_seen_at = 0;
    }
    if (back_asked) {
        back_asked = 0;
        if (from_play && level_dir[0] && !ed_on) {
            hos_log("survivors: editor: Back to Editor");
            level_edit = 1;
            if (!level_wait) open_editor(c);
        }
    }
    if (level_wait && !replay_at) {
        if (!level_seen_at) level_seen_at = now;
        const int64_t since = now - level_seen_at;
        static int64_t tried_at;
        static int tried_last;   // the last tick searched: the 2 s to the next search start at this tick, after that search's own time
        if (tried_last) tried_at = now, tried_last = 0;
        if (since >= 2000000000LL && now - tried_at >= 2000000000LL) {
            tried_last = 1;
            AcquireSRWLockExclusive(&ed_lock);
            const int found = find_tiles();
            ground_ok = found > 0;
            ReleaseSRWLockExclusive(&ed_lock);
            static int found_was;
            if (since < 2100000000LL) found_was = -1;
            const int settled = found > 0 && found == found_was;   // (none came in since the last try)
            found_was = found;
            if (settled || since > 20000000000LL) {
                level_wait = 0;
                if (found) edits_load(c, 1);
                else say("the level's tiles were not found in memory: its edits are not in");
                if (level_edit && !ed_on) open_editor(c);
                if (survivors_lvl.spawn_set) {   // after open_editor, so its "!hold 1" is read with this put
                    hos_oot_link_to(survivors_lvl.spawn);
                    spawn_put_at = now;
                    hos_log("survivors: editor: Link put at the level's spawn point %.1f %.1f %.1f", survivors_lvl.spawn[0], survivors_lvl.spawn[1],
                            survivors_lvl.spawn[2]);
                }
            }
        }
    }
    // the game made or freed a tile texture, or one has no tile yet (its data not in): matched again
    static int64_t checked_at;
    uint32_t gen = tex_gen;
    if (tiles_looked) hos_nvn_watched_textures_at(0, NULL, 0, &gen);
    if (level_dir[0] && !level_wait && tiles_looked && (gen != tex_gen || tex_open) && now - checked_at >= 250000000LL) {
        checked_at = now;
        if (gen != tex_gen) stroke_end();
        AcquireSRWLockExclusive(&ed_lock);
        const int found = find_tiles();
        ground_ok = found > 0;
        const int put = tex_fresh ? planes_put(1) : 0;
        ReleaseSRWLockExclusive(&ed_lock);
        if (put) hos_log("survivors: editor: %d tiles' saved edits put in as they came in", put);
    }
    if (ed_toggle_asked) {
        ed_toggle_asked = 0;
        if (ed_on) close_editor(c);   // (a level's edits saved)
        if (play_asked) play_now();
    }
    {   // the camera taken from the game's may start under a custom level's ground (the zone's own camera, before Link
        // was put on the template's ground: seen 2026-12-16 at 12 m under): once the ground is found, lifted over it
        static int cam_checked;
        if (!ed_on || !cam_ready) cam_checked = 0;
        else if (!cam_checked && ground_ok) {
            float g;
            AcquireSRWLockShared(&ed_lock);
            const int got = ground_at(cam_eye[0], cam_eye[2], &g);
            ReleaseSRWLockShared(&ed_lock);
            if (got && !cam_framed && level_edit) {
                cam_checked = cam_framed = 1;
                frame_spawn(g);
            } else if (got) {
                cam_checked = 1;
                if (cam_eye[1] < g + 2) {
                    hos_log("survivors: editor: the camera was %.1f m under the ground: lifted to 18 m over it", g - cam_eye[1]);
                    cam_eye[1] = g + 18, cam_pitch = atan2(2.0, 1.0);   // (looking down, as the Survivors camera does)
                }
            }
        }
    }
    if (!level_wait && ground_ok && level_dir[0] && !fol_live_found() && fol_live_tries < 6 &&
        now - fol_live_at > 5000000000LL) {   // live grass: the level's grass files in the pools (a few tries: the game may load them late)
        fol_live_tries++, fol_live_at = now;
        AcquireSRWLockShared(&ed_lock);
        // a restart (Play it) keeps the grass of the first load: every cell written from foliage.bin
        if (fol_live_find() && fol_grid[0]) fol_live_all(0);
        ReleaseSRWLockShared(&ed_lock);
    }
    if (survivors_editor_editing()) editing_tick(c, actor, now);
    {   // the cover: off once the editor is on, its camera taken and the level's models made (30 s at most), then 0.3 s to fade
        static int64_t cover_from, ready_at;
        int a = 0;
        if (level_dir[0] && (level_edit || cover_play) && !cover_done) {
            int waiting = level_wait || (level_edit && (!ed_on || !cam_ready));
            if (!level_edit && !waiting) {   // (0.3 s after the put: Link's place is read from his next update)
                const float dx = survivors_link_pos[0] - survivors_lvl.spawn[0], dz = survivors_link_pos[2] - survivors_lvl.spawn[2];
                waiting = !spawn_put_at || now - spawn_put_at < 300000000LL || dx * dx + dz * dz > 2.25f;
            }
            for (int i = 0; !waiting && i < act_n; i++) waiting = acts[i].remake || (!acts[i].banc && !acts[i].actor && acts[i].made_at);
            if (!cover_from) cover_from = now;
            if (waiting && now - cover_from < 30000000000LL) ready_at = 0, a = 255;
            else {
                if (!ready_at) {
                    ready_at = now;
                    hos_log("survivors: editor: ready after %.1f s%s", (now - cover_from) * 1e-9, waiting ? " (30 s: shown anyway)" : "");
                }
                a = 255 - (int)((now - ready_at) * 255 / 300000000LL);
                if (a <= 0) a = 0, cover_done = 1;
            }
        }
        if (!a) cover_from = 0, ready_at = 0;
        __atomic_store_n(&cover_alpha, a, __ATOMIC_RELAXED);
    }
    if (!ed_on) {
        actors_tick(c, now);   // (a level played: its models are made)
        return;
    }
    static int64_t last;
    const double dt = last && now - last < 200000000LL ? (now - last) * 1e-9 : 0;
    last = now;
    AcquireSRWLockShared(&ed_lock);
    const int have_view = view_ok;
    ReleaseSRWLockShared(&ed_lock);

    // the pointer: over the window, the mouse; else (or a pad's use) the screen's middle
    MkwVkPointer mp;
    const int mouse_in = hos_mouse_pointer(&mp);
    const double aspect = mouse_in && mp.height ? (double)mp.width / mp.height : 16.0 / 9;
    if (mouse_in && mp.height) scr_aspect = (float)aspect;
    const double fx = mouse_in ? (double)mp.x / mp.width : 0.5, fy = mouse_in ? (double)mp.y / mp.height : 0.5;
    const uint64_t pad = __atomic_load_n(&ed_pad_now, __ATOMIC_RELAXED);
    static uint64_t pad_was;
    const uint64_t pad_down = pad & ~pad_was;
    pad_was = pad;
    static int pad_mode;
    if (pad_down) pad_mode = 1;
    if (mouse_in && (mp.pressed || mp.wheel)) pad_mode = 0;
    const double nx = pad_mode ? 0 : fx * 2 - 1, ny = pad_mode ? 0 : 1 - fy * 2;
    ptr_x = mouse_in && !pad_mode ? (float)fx : -1, ptr_y = mouse_in && !pad_mode ? (float)fy : -1;
    const int over_side = mouse_in && !pad_mode && (in_rect(&r_rail, fx, fy) || in_rect(&r_fly, fx, fy) || in_rect(&r_pick, fx, fy));
    const int over_ui = over_side || (mouse_in && !pad_mode && (in_rect(&r_bar, fx, fy) || (tool == T_DESIGN && sketch_over(fx, fy))));
    if (over_side) ui_over_at = now;
    ui_open = ui_pinned || pad_panel || ed_typing || slider_drag >= 0 || pk_drag || chooser || tool == T_DESIGN || (ui_over_at && now - ui_over_at < 400000000LL);
    const int over_panel = over_ui || slider_drag >= 0 || pk_drag;
    aim_ok = have_view && aim_at(nx, ny, aim) && floor_in(aim[0], aim[2]);

    sel_sync();
    const int ctrl = front && key(VK_CONTROL), shift = front && key(VK_SHIFT), alt = front && key(VK_MENU);
    const int rmb = front && key(VK_RBUTTON);
    const int wheel = mouse_in ? mp.wheel : 0;
    // the wheel: over the list it scrolls; Ctrl + wheel the brush (Shift: its strength); else the camera's
    int cam_wheel = wheel, wheel_left = wheel;
    if (wheel && over_panel) {   // over a slider it moves it; over the pictures it scrolls them (Ctrl: sizes them)
        const EdHit *hv = hit_at(fx, fy);
        if (hv && hv->action >= A_SLIDER && hv->action < A_SLIDER + S_N && !slider_range(hv->action - A_SLIDER))
            slider_nudge(c, hv->action - A_SLIDER, 0, wheel > 0 ? 1 : -1);
        else if (in_rect(&r_pick, fx, fy)) {
            if (ctrl) pk_thumb = fminf(0.16f, fmaxf(0.035f, pk_thumb * powf(1.1f, (float)wheel)));
            else grid_scroll(-wheel);
        }
        cam_wheel = 0, wheel_left = 0;
    }
    static int tool_was = -1;   // (Place and Foliage show different models: the list filtered again on a change)
    if (tool != tool_was) tool_was = tool, assets_filter();
    else if (wheel_left && ctrl && !rmb && tool == T_PLACE) {   // (the next model: Ctrl turns it 15 degrees a notch, Ctrl + Shift sizes it)
        if (shift) place_scale = fminf(50, fmaxf(0.05f, place_scale * powf(1.1f, (float)wheel)));
        else place_rot += 0.2617994f * (float)wheel;
        cam_wheel = 0;
    } else if (wheel_left && ctrl && !rmb) {
        if (shift) strength = fminf(60, fmaxf(0.25f, strength * powf(1.25f, (float)wheel)));
        else radius = fminf(120, fmaxf(0.5f, radius * powf(1.25f, (float)wheel)));
        cam_wheel = 0;
    }
    camera_tick(dt, front, over_panel, cam_wheel, pad);
    static int rmb_was, rmb_in_view;   // Place: a short right click over the game, with no look, drops the model picked
    static int64_t rmb_at;
    if (rmb && !rmb_was) rmb_at = now, rmb_in_view = !over_panel && !alt;
    if (!rmb && rmb_was && rmb_in_view && tool == T_PLACE && asset_pick >= 0 && fly_travel < 6 && now - rmb_at < 400000000LL)
        asset_pick = -1, say("model cleared");
    rmb_was = rmb;

    // keys (in front, not flying: W A S D Q E are the camera's while the right button is held)
    const int lmb = front && key(VK_LBUTTON) && !alt;
    static int lmb_was;
    const int click = lmb && !lmb_was;
    lmb_was = lmb;
    if (front && ed_typing == 2) name_keys();
    else if (front && ed_typing == 3) sketch_keys();
    else if (front && ed_typing) type_keys();
    else if (front && !rmb) {
        for (int i = 0; i < T_N; i++)
            if (pressed('1' + i)) tool = i;
        if (ctrl && pressed('Z')) tool == T_DESIGN && sketch_open() ? sketch_undo(!shift) : do_undo(c, !shift);   // (Ctrl + Shift + Z redoes, as Ctrl + Y)
        if (ctrl && pressed('Y')) tool == T_DESIGN && sketch_open() ? sketch_undo(0) : do_undo(c, 0);
        if (ctrl && pressed('S')) edits_save();
        if (ctrl && pressed('D')) dup_chosen();   // (Unity: the copies beside the first, chosen)
        if (!ctrl) {
            if (pressed('Q')) tool = T_SELECT, gizmo = G_SELECT;
            if (pressed('W')) tool = T_SELECT, gizmo = G_MOVE;
            if (pressed('E')) tool = T_SELECT, gizmo = G_ROTATE;
            if (pressed('R')) tool = T_SELECT, gizmo = G_SCALE;
            if (pressed('F')) camera_frame();
        }
        if (pressed(VK_DELETE)) delete_chosen(c);
        if (pressed(VK_ESCAPE)) {
            sel_none(), spawn_cancel();
            if (tool == T_DESIGN) sketch_close();
        }
        if (tool == T_PLACE) {   // (Place: [ ] the next model's size, , . its turn)
            if (pressed(VK_OEM_4)) place_scale = fmaxf(0.05f, place_scale / 1.1f);
            if (pressed(VK_OEM_6)) place_scale = fminf(50, place_scale * 1.1f);
            if (pressed(VK_OEM_COMMA)) place_rot -= 0.2617994f;
            if (pressed(VK_OEM_PERIOD)) place_rot += 0.2617994f;
        }
        if (tool != T_PLACE && pressed(VK_OEM_4)) radius = fmaxf(0.5f, radius / 1.2f);      // [ ]
        if (tool != T_PLACE && pressed(VK_OEM_6)) radius = fminf(120, radius * 1.2f);
        if (pressed(VK_OEM_MINUS)) strength = fmaxf(0.25f, strength / 1.25f);   // - =
        if (pressed(VK_OEM_PLUS)) strength = fminf(60, strength * 1.25f);
        if (tool != T_PLACE && pressed(VK_OEM_COMMA)) hardness = fmaxf(0, hardness - 0.1f);   // , . hardness
        if (tool != T_PLACE && pressed(VK_OEM_PERIOD)) hardness = fminf(1, hardness + 0.1f);
        if (pressed(VK_PRIOR)) lift += 0.5f;   // (Page Up / Down: a model's lift off the ground, with snap off)
        if (pressed(VK_NEXT)) lift -= 0.5f;
    } else
        for (int vk = 0; vk < 256; vk++) key_was[vk] = (uint8_t)key(vk);   // (flying: no key counts as pressed after)
    // the pad: Y the next tool, d-pad size and strength (in Place: the list), ZR apply (B held: as Shift), X delete,
    // minus undo, plus redo, ZL + d-pad left/right turns the model chosen
    if (pad_panel) {
        if (pad_down & (1ULL << EB_B)) pad_panel = 0;
        else pad_nav(c, pad_down);
    } else if (pad_down & (1ULL << EB_A)) pad_panel = 1, pad_focus = A_TOOL + tool, pad_end = 0;
    else {
    if (pad_down & (1ULL << EB_Y)) tool = (tool + 1) % T_N;
    if (pad_down & (1ULL << EB_MINUS)) do_undo(c, 1);
    if (pad_down & (1ULL << EB_PLUS)) do_undo(c, 0);
    if (pad_down & (1ULL << EB_X)) delete_chosen(c);
    const int zl = (pad & (1ULL << EB_ZL)) != 0;
    if (zl && tool == T_PLACE) {   // (ZL + d-pad: the next model's turn and size)
        if (pad_down & (1ULL << EB_RIGHT)) place_rot += 0.2617994f;
        if (pad_down & (1ULL << EB_LEFT)) place_rot -= 0.2617994f;
        if (pad_down & (1ULL << EB_UP)) place_scale = fminf(50, place_scale * 1.1f);
        if (pad_down & (1ULL << EB_DOWN)) place_scale = fmaxf(0.05f, place_scale / 1.1f);
    } else if (sel >= 0 && sel < act_n && zl) {
        if (pad_down & ((1ULL << EB_RIGHT) | (1ULL << EB_LEFT))) models_step();
        if (pad_down & (1ULL << EB_RIGHT)) acts[sel].rot[1] += 0.2617994f, acts[sel].remake = 1, unsaved = 1;
        if (pad_down & (1ULL << EB_LEFT)) acts[sel].rot[1] -= 0.2617994f, acts[sel].remake = 1, unsaved = 1;
    } else if (tool == T_PLACE && shown_n && (pad_down & ((1ULL << EB_DOWN) | (1ULL << EB_UP)))) {   // (the next or last model)
        int k = 0;
        while (k < shown_n && shown[k] != asset_pick) k++;
        k = k == shown_n ? 0 : k + ((pad_down & (1ULL << EB_DOWN)) ? 1 : -1);
        k = k < 0 ? 0 : k >= shown_n ? shown_n - 1 : k;
        asset_pick = shown[k];
        if (k / pk_cols < asset_top) asset_top = k / pk_cols;
        else if (k / pk_cols >= asset_top + pk_rows) asset_top = k / pk_cols - pk_rows + 1;
    } else {
        if (pad_down & (1ULL << EB_RIGHT)) radius = fminf(120, radius * 1.25f);
        if (pad_down & (1ULL << EB_LEFT)) radius = fmaxf(0.5f, radius / 1.25f);
        if (pad_down & (1ULL << EB_UP)) strength = fminf(60, strength * 1.25f);
        if (pad_down & (1ULL << EB_DOWN)) strength = fmaxf(0.25f, strength / 1.25f);
    }
    }
    const int modifier = shift || (!pad_panel && (pad & (1ULL << EB_B)));   // (Shift, or B on a pad)
    // G groups the choice when it is let go, unless a click chose a group while it was held; Ctrl + G takes the choice out of its groups
    const int g_now = front && key('G'), g_down = g_now && !g_was, g_up = !g_now && g_was;
    const int keys_ours = front && !ed_typing && !rmb && tool == T_SELECT;
    g_was = g_now;
    if (g_down) g_click = !keys_ours || ctrl;
    if (!keys_ours) g_click |= g_now;
    if (keys_ours && g_down && ctrl) ungroup_chosen();
    else if (keys_ours && g_up && !g_click) group_chosen();

    {   // (ZR acts as the left button in Design)
        const int zr = (pad & (1ULL << EB_ZR)) != 0, zr_down = (pad_down & (1ULL << EB_ZR)) != 0;
        sketch_tick(tool == T_DESIGN, fx, fy, mouse_in, (lmb || zr) && !rmb, (click || zr_down) && !rmb, over_ui);
    }
    // a click on the panel is the panel's; elsewhere (or ZR) the tool's
    if (click && over_panel) {
        const EdHit *hv = hit_at(fx, fy);
        const int a = hv ? hv->action : -1;
        if (a >= A_SLIDER && a < A_SLIDER + S_N) {
            const int id = a - A_SLIDER;
            slider_drag = id, sl_x0 = hv->x0 + SL_IN, sl_x1 = hv->x1 - SL_IN;
            const float f = ((float)fx - sl_x0) / (sl_x1 - sl_x0), f0 = slider_frac(id, 0), f1 = slider_range(id) ? slider_frac(id, 1) : f0;
            slider_end = slider_range(id) && (f0 == f1 ? f > f1 : fabsf(f - f1) < fabsf(f - f0));
        } else if (a == A_PK_MOVE) pk_drag = 1, pk_placed = 1, pk_grab[0] = (float)fx - pk_x0, pk_grab[1] = (float)fy - pk_y0;
        else if (a == A_PK_SIZE) pk_drag = 2, pk_placed = 1, pk_grab[0] = (float)fx - (pk_x0 + pk_w), pk_grab[1] = (float)fy - (pk_y0 + pk_h);
        else if (a == A_PK_BAR) {   // (on the gold part: dragged from where it was taken; elsewhere its middle jumps to the pointer)
            const float len = pk_ty1 - pk_ty0, t0 = pk_ty0 + len * (float)*grid_top() / (float)pk_total_rows,
                        t1 = pk_ty0 + len * (float)(*grid_top() + pk_rows) / (float)pk_total_rows;
            pk_drag = 3, pk_grab[0] = (float)fy >= t0 && (float)fy <= t1 ? (float)fy - t0 : (t1 - t0) / 2;
        }
        else if (hv) {
            static int64_t last_at;
            static int last_a = -1;
            act(c, a);
            if (a >= A_GRID && tool == T_SELECT && a == last_a && now - last_at < 400000000LL) camera_frame(), last_a = -1;   // a double click
            else last_a = a, last_at = now;
        }
    }
    if (slider_drag >= 0) {
        if (lmb) slider_set(c, slider_drag, slider_end, ((float)fx - sl_x0) / (sl_x1 - sl_x0));
        else slider_drag = -1;
    }
    if (pk_drag == 1 && lmb) pk_x0 = (float)fx - pk_grab[0], pk_y0 = (float)fy - pk_grab[1];
    else if (pk_drag == 2 && lmb) pk_w = (float)fx - pk_grab[0] - pk_x0, pk_h = (float)fy - pk_grab[1] - pk_y0;
    else if (pk_drag == 3 && lmb && pk_ty1 > pk_ty0)
        grid_scroll((int)lroundf(((float)fy - pk_grab[0] - pk_ty0) / (pk_ty1 - pk_ty0) * (float)pk_total_rows) - *grid_top());
    else pk_drag = 0;
    static int stroke_in_view;   // the button went down over the game: a drag onto the panel goes on painting
    if (click || (pad_down & (1ULL << EB_ZR))) stroke_in_view = !over_panel || pad_mode;
    const int apply = ((lmb && stroke_in_view) || (pad & (1ULL << EB_ZR))) && !rmb;
    const int apply_down = (click && !over_panel) || (pad_down & (1ULL << EB_ZR));
    lowering = modifier;
    if (tool == T_HEIGHT && modifier && apply_down && aim_ok) set_height = aim[1], sampled = 1, say("height %.1f m taken", set_height);
    else if (tool <= T_PAINT && apply && tile_n && !(tool == T_HEIGHT && modifier)) {
        brush(dt);
        if (tool != T_PAINT && aim_ok) fol_live_area(aim[0] - radius, aim[2] - radius, aim[0] + radius, aim[2] + radius, 15, 1);   // (grass on the moved ground)
    }
    else if (tool == T_FOLIAGE && apply) foliage_paint(c, modifier);
    else stroke_end();
    if (!(tool == T_FOLIAGE && apply)) fol_stroking = 0;
    if (tool == T_PLACE && apply_down && aim_ok) {
        if (asset_pick < 0) say("pick a model in the list first");
        else {
            float p[3] = {aim[0], aim[1] + (snap ? 0 : lift), aim[2]}, r[3] = {0, place_rot, 0};
            models_step();
            // a model of its own, never the preview: the preview's fade set back to 1 kept it see-through (seen
            // 2026-12-16); the preview goes and is made again at the pointer
            const float dx = p[0] - ghost.pos[0], dz = p[2] - ghost.pos[2];
            if (ghost.name[0] && !strcmp(ghost.name, assets[asset_pick]) && dx * dx + dz * dz < 0.0625f)
                actor_add(ghost.name, ghost.pos, ghost.rot, ghost.scale);
            else actor_add(assets[asset_pick], p, r, place_scale);
            ghost_gone(c);
        }
    }
    if (spawn_pick && tool != T_LEVEL) spawn_cancel();
    if (spawn_pick && aim_ok && (!over_panel || pad_mode)) {
        const float dx = aim[0] - spawn_moved_to[0], dy = aim[1] - spawn_moved_to[1], dz = aim[2] - spawn_moved_to[2];
        if (dx * dx + dy * dy + dz * dz > 0.0025f) memcpy(spawn_moved_to, aim, sizeof spawn_moved_to), hos_oot_link_to(aim);
        if (apply_down) {
            memcpy(survivors_lvl.spawn, aim, sizeof survivors_lvl.spawn);
            survivors_lvl.spawn_set = 1, survivors_lvl_gen++, unsaved = 1, spawn_pick = 0;
            hos_oot_link_to(aim);
            say("spawn point set at %.1f %.1f %.1f", aim[0], aim[1], aim[2]);
        }
    }
    // Select: a click chooses (nothing there: none); then a drag moves it on the ground (W), turns it (E) or sizes it (R),
    // its bones written each frame (made again every 0.25 s while not found, and at the release if never written)
    static int dragging, drag_stepped, drag_live, drag_wait;   // drag_wait: a click on the model, not moved far enough yet to drag
    static int keep_one = -1;                                  // a chosen model clicked among others: it alone chosen if not dragged
    static double drag_x0, drag_y0, drag_ang0, drag_grab[2];
    static int drag_grab_ok;
    static float drag_rot0, drag_scale0, drag_pos0[3], drag_aim0[3];
    static uint64_t drag_actor;
    static int64_t drag_made;
    // the widget: laid out on the chosen model (not a painted one), the handle under the pointer found
    wg_ok = 0, wg_hover = WG_NONE;
    if (tool == T_SELECT && sel >= 0 && sel < act_n && !acts[sel].painted && have_view) {
        const EdActor *e = &acts[sel];
        const double ddx = e->pos[0] - cam_eye[0], ddy = e->pos[1] - cam_eye[1], ddz = e->pos[2] - cam_eye[2];
        const double L = fmin(60, fmax(0.5, 0.13 * sqrt(ddx * ddx + ddy * ddy + ddz * ddz)));
        const float O[3] = {e->pos[0], e->pos[1] + 0.1f, e->pos[2]};
        double sx, sy;
        wg_mode = gizmo, wg_len = L;
        if (to_screen(O, &sx, &sy)) {
            wg_ok = 1, wg_o[0] = sx, wg_o[1] = sy;
            const float ends[3][3] = {{O[0] + (float)L, O[1], O[2]}, {O[0], O[1] + (float)L, O[2]}, {O[0], O[1], O[2] + (float)L}};
            for (int k = 0; k < 3 && wg_ok; k++) wg_ok = to_screen(ends[k], &wg_end[k][0], &wg_end[k][1]);
            for (int k = 0; k < WG_RING_N && wg_ok; k++) {
                const double a = 6.2831853 * k / WG_RING_N;
                const float q[3] = {O[0] + (float)(cos(a) * L * 0.9), O[1], O[2] + (float)(sin(a) * L * 0.9)};
                wg_ok = to_screen(q, &wg_ring[k][0], &wg_ring[k][1]);
            }
            const float top[3] = {O[0], O[1] + (float)(L * 1.1), O[2]};
            if (wg_ok) wg_ok = to_screen(top, &wg_size[0], &wg_size[1]);
        }
        if (wg_ok && !over_panel && !pad_mode) {
            const double hit_r = 0.03;   // (NDC: 1.5 % of the screen height)
            double best = hit_r;
            if (gizmo == G_ROTATE) {
                for (int k = 0; k < WG_RING_N; k++) {
                    const double d = seg_dist(nx, ny, wg_ring[k], wg_ring[(k + 1) % WG_RING_N], aspect);
                    if (d < best) best = d, wg_hover = WG_RING;
                }
            } else if (gizmo == G_SCALE) {
                if (seg_dist(nx, ny, wg_o, wg_size, aspect) < best) wg_hover = WG_SIZE;
            } else {
                const int id[3] = {WG_X, WG_Y, WG_Z};
                for (int k = 0; k < 3; k++) {
                    const double d = seg_dist(nx, ny, wg_o, wg_end[k], aspect);
                    if (d < best) best = d, wg_hover = id[k];
                }
                if (seg_dist(nx, ny, wg_o, wg_o, aspect) < 0.035) wg_hover = WG_FREE;
            }
        }
    }
    if (tool == T_SELECT && apply_down) {
        if (wg_hover) {   // a handle: dragged along it
            EdActor *e = &acts[sel];
            wg_drag = wg_hover, dragging = 1, drag_stepped = 0, drag_live = 0, drag_made = now, drag_actor = e->actor;
            drag_x0 = fx, drag_y0 = fy, drag_rot0 = e->rot[1], drag_scale0 = e->scale;
            memcpy(drag_pos0, e->pos, sizeof drag_pos0), memcpy(drag_aim0, aim_ok ? aim : e->pos, sizeof drag_aim0);
            drag_ang0 = atan2(drag_aim0[2] - e->pos[2], drag_aim0[0] - e->pos[0]);
            drag_wait = 0, drag_grab_ok = plane_at(nx, ny, drag_pos0[1], drag_grab);
            drag_members_begin();
        } else {          // else a click chooses (nothing there: none); a drag on the model moves it (and the rest chosen) on the ground
            const int hit = pick_actor(nx, ny, aspect);
            int drag = 1;
            keep_one = -1, g_click |= g_now;
            if (hit < 0) {
                drag = 0;
                if (!modifier) sel_none();
            }
            else if (g_now) sel_group_of(hit, modifier), drag = !modifier;
            else if (modifier) sel_toggle(hit), drag = 0;
            else if (acts[hit].chosen && chosen_n() > 1) sel = hit, keep_one = hit;
            else sel_one(hit);
            wg_drag = WG_NONE;
            dragging = drag && sel >= 0 && (gizmo == G_MOVE || gizmo == G_SELECT);
            if (dragging) {
                drag_members_begin();
                wg_drag = WG_FREE, drag_made = now, drag_stepped = 0, drag_live = 0, drag_actor = acts[sel].actor;
                drag_x0 = fx, drag_y0 = fy, drag_wait = !pad_mode;
                drag_rot0 = acts[sel].rot[1], drag_scale0 = acts[sel].scale;
                memcpy(drag_pos0, acts[sel].pos, sizeof drag_pos0), memcpy(drag_aim0, aim_ok ? aim : acts[sel].pos, sizeof drag_aim0);
                drag_grab_ok = plane_at(nx, ny, drag_pos0[1], drag_grab);
            }
        }
    }
    if (dragging && drag_wait && fabs(fx - drag_x0) * aspect + fabs(fy - drag_y0) > 0.008) drag_wait = 0;   // (window heights)
    if (dragging && sel >= 0 && sel < act_n) {
        EdActor *e = &acts[sel];
        float np[3];
        memcpy(np, e->pos, sizeof np);
        float nrot = e->rot[1], nscale = e->scale;
        double gp[2];
        const int grab = (wg_drag == WG_FREE || wg_drag == WG_X || wg_drag == WG_Z) && !drag_wait && drag_grab_ok &&
                         plane_at(nx, ny, drag_pos0[1], gp);
        if (grab) {   // (the point taken on the plane at its height moved as the pointer is)
            if (wg_drag != WG_Z) np[0] = drag_pos0[0] + (float)(gp[0] - drag_grab[0]);
            if (wg_drag != WG_X) np[2] = drag_pos0[2] + (float)(gp[1] - drag_grab[1]);
            floor_clamp(np);
            float g, g0;
            if (snap && ground_at(np[0], np[2], &g)) np[1] = g;
            else if (!snap && wg_drag == WG_FREE && ground_at(np[0], np[2], &g) && ground_at(drag_pos0[0], drag_pos0[2], &g0))
                np[1] = drag_pos0[1] + (g - g0);   // (Free: its height over the ground kept)
        } else if (wg_drag == WG_Y) {
            np[1] = drag_pos0[1] + (float)((drag_y0 - fy) * wg_len * 4);
            if (snap) snap = 0;   // (lifted by hand: off the ground until Snap again)
        } else if (wg_drag == WG_RING && aim_ok) {
            double da = atan2(aim[2] - e->pos[2], aim[0] - e->pos[0]) - drag_ang0;
            nrot = drag_rot0 - (float)da;   // (a turn about up moves x towards -z: the angle in x, z the other way)
        } else if (wg_drag == WG_SIZE) {
            nscale = fminf(50, fmaxf(0.05f, drag_scale0 * (float)exp((drag_y0 - fy) * 4)));
        }
        const int moves = memcmp(np, e->pos, sizeof np) || nrot != e->rot[1] || nscale != e->scale;
        if (moves && !drag_stepped) models_step(), drag_stepped = 1;
        if (moves) memcpy(e->pos, np, sizeof np), e->rot[1] = nrot, e->scale = nscale;
        if (moves && dm_n > 1) members_follow(c, sel, drag_pos0, drag_rot0, drag_scale0);
        const int pos_only = wg_drag == WG_X || wg_drag == WG_Y || wg_drag == WG_Z || wg_drag == WG_FREE;
        if (moves && e->actor && !e->remake) {
            const float to[3] = {e->pos[0], e->pos[1], e->pos[2]};
            const int same = e->actor == drag_actor;   // (else made again since the drag began: its bones as made)
            unsaved = 1;
            if (slot_bones(c, e, to, e->scale, e->rot[1], same ? drag_pos0 : e->made_pos, same ? drag_rot0 : e->rot[1],
                           same ? drag_scale0 : e->scale))
                drag_live = 1;
            else if (pos_only && now - drag_made > 250000000LL) e->remake = 1, drag_made = now;
        }
        if (drag_stepped && !apply && !drag_live && !(pos_only && e->actor))   // (never written: made at the release)
            e->remake = 1, drag_made = now, unsaved = 1;
        if (!apply) {
            if (drag_wait && keep_one >= 0) sel_one(keep_one);
            members_end();
            keep_one = -1, dragging = 0, wg_drag = WG_NONE;
        }
    } else members_end(), dragging = 0, wg_drag = WG_NONE;
    hover_act = -1;
    if (tool == T_SELECT && have_view && (mouse_in || pad_mode) && !over_panel && !wg_hover && !dragging)
        hover_act = pick_actor(nx, ny, aspect);
    hover_grow(c, hover_act >= 0 && hover_act != sel ? hover_act : -1);
    ghost_tick(c, now, tool == T_PLACE, !over_panel);
    cam_jitter = tool <= T_PAINT || tool == T_FOLIAGE || ghost.name[0] || dragging;

    actors_tick(c, now);

    sel_sync();
    AcquireSRWLockExclusive(&ed_lock);
    panels_build();
    panel.brush_radius = (tool <= T_PAINT || tool == T_FOLIAGE) && aim_ok && !over_panel ? radius : spawn_pick && aim_ok && !over_panel ? 0.8f : 0;
    memcpy(panel.brush_at, aim, sizeof panel.brush_at), panel.brush_hardness = hardness > 0.995f ? 1 : hardness;
    panel_on = !ai_hide_panels;
    ReleaseSRWLockExclusive(&ed_lock);
}
#else
int hos_sv_editor_on(void) { return 0; }
int survivors_editor_editing(void) { return 0; }
float survivors_map_size(const char *map) { (void)map; return 0; }
void hos_sv_editor_pad(uint64_t *buttons, uint64_t pads, int32_t stick[4]) { (void)buttons, (void)pads, (void)stick; }
void survivors_editor_tile_served(const char *key) { (void)key; }
int hos_survivors_editor(MkwVkEditor *out) { (void)out; return 0; }
void survivors_editor_view(Ctx *c, uint64_t view_m) { (void)c, (void)view_m; }
void survivors_editor_camera(Ctx *c, uint64_t view, uint64_t out) { (void)c, (void)view, (void)out; }
void survivors_editor_tick(Ctx *c, uint64_t actor, int64_t now) { (void)c, (void)actor, (void)now; }
const char *survivors_editor_level_dir(void) { return ""; }
void survivors_editor_set_level(const char *dir, const char *map, int edit) { (void)dir, (void)map, (void)edit; }
void survivors_editor_restarted(void) {}
int survivors_editor_can_go_back(void) { return 0; }
void survivors_editor_back_ask(void) {}
int survivors_editor_ground(float x, float z, float *y) { (void)x, (void)z, (void)y; return 0; }
#endif
#include "survivors_editor_ai.inc"
#include "survivors_sketch.inc"
