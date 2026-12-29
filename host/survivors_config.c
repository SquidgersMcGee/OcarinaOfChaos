#include "survivors.h"
#include "audio_source.h"
#include "hos_paths.h"

/* ((Survivors) The survivors mode's settings: triforce_survivors.ini beside Triforce.exe, key=value lines (# or ; begins a
   note), read again within a second of a change while the game runs (survivors_cfg_poll, from Link's update), so a value
   can be tried without a restart. With no file, the defaults below. Each read logs "survivors: settings".
     time=12           the hour the arena keeps (0 to 23; -1: the game's own clock)
     time_hold=120     set again every n seconds (0: once, when Link comes into the field)
     camera=1          the top-down camera (0: the game's own)
     camera_height=18  metres over Link's feet
     camera_back=9     metres behind him (towards the screen's bottom)
     camera_smooth=120 ms the camera takes to catch up with him (0: fixed on him)
     turn_controller=0 aiming, his physics controller turned to the aim each frame too (1), not only his pose
     camera_yaw=-1     the screen's up as a compass heading in degrees (-1: the game's camera's when he comes into the field)
     camera_turn=150   degrees a second the right stick turns the top-down camera at full tilt, with R held (R3: the game's own view)
     attack_style=0    0: the game's own slash, Y pressed, the host moves him on; 1: the host's own swing (his arm posed)
     swing_ms=450      one swing's length (the attack speed's): a wind-up, the slash, the recovery
     swing_arc=180     degrees the blade sweeps across his front (the attack's width)
     swing_windup=35   degrees the wind-up takes the blade past the arc's side (out and behind his sword hand's side)
     swing_across=25   degrees past his front the sword arm reaches across his chest; his torso turns for the rest
     swing_twist=0.15  an extra torso turn with the blade, this much of its angle
     swing_down=0      degrees below level the arm points (shoulder height at 0)
     swing_hand=L      the sword's hand (L: the game's left-handed Link; R)
     swing_scale=1     the sword's size: the blade, its trail and the hits' reach grow together (size upgrades)
     swing_blade=0.55  the blade's length past his hand at scale 1, metres (the reach: his hand's distance plus this)
     swing_range=2.5   the reach until the blade's has been measured (the first swing)
     swing_damage=20   life a hit takes off, on average
     damage_spread=0.25  each hit's damage up to this fraction above or below swing_damage
     life_scale=20     each enemy's own life times this, when it is first seen (1: the game's own life)
     damage_mode=0    0: queued as a hit (the game's own reaction and death); 1: the life request (no reaction)
     attack=1         auto-attack (0: off)
     attack_ms=900     between two swings
     attack_move=1     Link keeps moving with the left stick while he swings (the game stops him for its swing)
     attack_move_speed=4.5   metres a second, then
     attack_move_ms=650      (unused: as long as his attack state lasts)
     spawn=Enemy_Octorok,Enemy_Keese,...   the enemies spawned, in turn (empty: none)
     spawn_every=4     seconds between two
     spawn_max=30      at most this many (0: no end); counted again from 0 when the file changes
     spawn_first=5     seconds after Link is first seen in the field
     ring_min=8, ring_max=12   how far from Link (metres)
     rupee_drop=1      a dead enemy drops a rupee: green under 6 base life, blue under 12, red from 12 (0: off)
     rupee_up_from=60  seconds on the 10-minute wave table (a Heroic run's clock / 1.5, a Master run's / 2): from here a
                       drop may come one colour up (green to blue) with a chance rising to rupee_blue_top=0.5 at
                       rupee_blue_by=300, or two up (to red) with a chance rising to rupee_red_top=0.04 at rupee_red_by=480
                       (red the top)
     pause_step=0.00005 seconds of game time a frame while the pause or the cards show; the least allowed (a step
                       of 0 broke Havok's physics: notes\ghidra\crashes.md, 2026-12-10)
     din_scale=0.5     the Din's Fire flame effect's size, read once as the game loads its effect list (1: the game's own size).
                       The nearest value in that file's own value table is used. A change needs a restart.
     din_first_s=0.8   seconds a Din's Fire field lives before Din's Second Wave is owned (made at half size). Its AI
                       grows the ring to 3 m in 20 frames, keeps it 30 frames, then grows it to 7 m in 20 frames: 0.8 s
                       ends it before the second growth. With the card: 4 s, the full ring
     xp_level_base=4   XP (rupees picked up) from level 1 to 2
     xp_level_step=1   XP more for each level after (docs/survivors.md, XP balance: level 50 at 10 min)
     xp_scale_heroic=1.5   each level's XP need times this on a Heroic run (15 min: level 60 at the end)
     xp_scale_master=1.45  each level's XP need times this on a Master run (20 min: level 75 at the end)
     xp_wallet_reset=50  the wallet set back to 0 when it reaches this, so it never fills (0: never)
     pickup_range=5    metres: a rupee this near Link flies to him (0: off)
     pickup_speed=8    metres a second a rupee starts to fly at; 4 times this after 1 s of flight
     rupee_scale=2     a rupee's size, through its model's root bone (1: the game's own)
     rupee_max=40      rupees lying in the level at most: past it the farthest go (never one within pickup reach),
                       and their value is counted as XP as if picked up (0: no cap; survivors_actors.c)
     rupee_life=60     seconds a rupee lies before it goes the same way (0: for ever)
     block_camera=1    while ZL holds the shield up, the game's camera does not see ZL (no lock-on screen effect)
     block_lockon=0    1: while ZL holds the shield up, the game's lock-on check answers no (this also takes the shield pose away)
     fog_test=0        a test: one of the top view's lock-on and block changes left out (survivors_ui.c survivors_fog_test_off);
                       0 none, 1 white marker drawn, 2 red marker drawn, 3 dark edges drawn, 4 target glow drawn,
                       5 the camera sees ZL, 6 lock-on query hook off, 7 2dVolume hold off, 8 projection hold off,
                       9 ZL's strafe left on, 10 all of 1 to 9
     mute_classes=target,navi_voice,navi_sound  sound classes the mixer plays silent in the top-down arena (host/audio_source.h):
                       navi_voice, navi_sound, target, ocarina, pickup, item, fairy, ui, agony, low_health, fishing, bottle;
                       empty: none
     mute_sounds=      xlink keys (comma-separated) the game does not play in the top-down arena; the log's
                       "survivors: sound" lines name the keys played after a ZL press
     levelup=1         a level up offers upgrades and items (0: off)
     levelup_choices=4 cards to choose from at a level up (1 to 6)
     levelup_start=    upgrades given at the run's start, for tests: bombs,boomerang,slingshot,din,damage,reach,speed,
                       power,cooldown,magnet; key:n takes a stat card n times (damage:3); a weapon is given by name only (no level);
                       weapon.stat:n gives that weapon n of its stat cards (bombs.count:2; stats count damage size rate time pierce)
     extra_count=      (tests) items added to each use of a weapon, past its caps: boomerang:3,bombs:3 (6 boomerangs is the
                       game's most: 2, 1 count card, 3 Extra Boomerang ranks)
     waves=1           the 10-minute wave table and its enemy health (survivors_waves.c); 0: the spawn list above
     wave_from=0       (tests) seconds the run's clock starts at: 590 opens the 10:00 boss portal 10 s in
     boss_start=1      a boss that waits for its room's start signal (Gohma, Iron Knuckle) starts at once; 0: the game's own
                       wait (tests: the boss room's black screen). Read as a boss's pack loads: set it before the run
     ceiling_wait=45   seconds Gohma's ceiling wait lasts (after her circling and eggs, about 15 s more) before her own
                       AI ends the phase and she comes down; 0: the game's endless wait (only a hit in the eye ends it).
                       Read as her pack loads: set it before the boss room
     see_through=1     the top-down view cuts a circle round Link out of the objects in front of him, but only where the
                       place behind a pixel, at Link's height, is a place he can walk to and stand (the map's collision,
                       else the ground table) (gpu/vk/vk_sv_cut.cpp, host/survivors_see_through.c); 0: off. Models with
                       bones are never cut
     see_through_radius=4.5, see_through_edge=0.5   the circle's radius at Link, and its soft edge inside that, in metres
     see_through_floor=0.5   metres above Link's feet a pixel must be to be cut
     see_through_bones_bytes=0   0: off; else a draw with 7+ vertex inputs and a vertex c3 buffer of at least this many bytes
                       is taken as a model with bones and never cut (enemies are left whole by their places, not by this)
     see_through_loose=0     test bits: rules of the cut left out (gpu/vk/vk_sv_cut.cpp loose()); 512 cuts every draw
     room_cut=11       metres above a boss room's floor where the top-down view cuts the room away (its roof and the
                       roots and props hanging from it): the camera's near plane is moved past that height. 0: off.
                       Read while the game runs
     boss_room_start=, boss_room_arrive=   (tests) the boss room portal's start point and arrival event in place of
                       the code's (Gohma's: DefeatBoss, Dm_SY_BancChangeArrive); empty: the code's. The map's way in:
                       Entrance, Dm_SY_BancChangeArrive_InsideTheDekuTree_01
     chest_start=2     weapon chests placed at the run's start (survivors_chests.c); more only from bosses
     chest_ring_min=290, chest_ring_max=310   how far Link walks to them (metres along a path round rocks and cliffs, survivors_walk_map); a chest's actor is made within 50 m of Link
     chest_spacing=200 metres at least between two chests placed at the run's start
     chest_radius=1.8  metres from a chest's middle within which interact (the game's A) opens it
     chest_choices=3   weapons not yet owned offered by a chest (1 to 6)
     chest_boss=1      a boss or mini-boss drops a chest where it dies (0: off)
     game_drops=0      the game's own drops (from enemies, pots, grass: rupees, hearts, nuts, sticks, magic jars, arrows) are
                       removed; 1 keeps them (survivors_loot.c). Our XP rupees and pot drops are not touched
     pot_every=35      a breakable pot about every this many seconds (0: none)
     pot_max=3         pots standing at once at most
     pot_ring_min=7, pot_ring_max=16   how far from Link a pot is placed (metres)
     pot_token=0.05    the share of pots that hold a Gold Skulltula token; the rest hold a heart
     grass_heart=0.03  the share of cut grass that drops a heart (survivors_loot.c)
     grass_rupee=0.15  the share of the rest that drops a green rupee (XP)
     unlock_all=0      debug: 1 counts every one-rank shop card as bought (Spin Attack, Roll Attack, Deku Stick, Bombchus,
                       Revive, Escape, Reflect) and opens every difficulty; the progress file is not changed
     test_hearts=0     debug: 1 makes Heart Container the only level-up card until it is at its top level
     floor_keep_views=all  view kinds (0..31, comma list) in which the map's pieces are all kept (hos_sv_floor_pieces);
                       the others get the game's own test. Seen 2026-12-03: 0 and 9 the camera (9 without it shows the
                       stripped props), 1..4 165 pieces each (probably the shadow cascades), 5..7 no pieces
     floor_value=1     the 2 bits written for each piece there (0..3); 1 as before (0, 2, 3 hide the floor: tested)
     terrain_center=1  the terrain picks its tiles' detail (and streams them) around Link's feet, not the game camera's
                       "Main" object; 0: the game's own (hos_sv_terrain_center); 2: held still at the scroll's
                       origin (x, z 0), so no tile swaps its detail while Link walks; 3: one patch size and one tile
                       size over the whole map (the centre far from the map, docs/survivors.md 2026-12-15)
     terrain_lod_scale=1  times the terrain's detail distances (more: the finest tiles further from the centre)
     props=1           the level's props scattered round Link on the tiled map, the same at the same place each run
                       (survivors_props.c); 0: none
     prop_kinds=       the scattered props, name*weight, comma list (Land_Kokiri_Tree_A_01*2,...)
     prop_blockers=    the props put on the floor's wrap seams where a path or rock is cut there
     prop_seams=survivors_seams_LostWood_01.txt  the seam spots (triforce-tools survivors_tiles\make_island.py)
     ground=survivors_ground_LostWood_01.bin  the floor's height table (make_island.py): enemies, pots, chests and props
                       go on the ground under their place, and enemies, pots and chests only where it is within 3 m of
                       Link's ground; "": all at Link's height (a flat floor)
     <map>:ground=, <map>:prop_seams=, <map>:prop_kinds=, <map>:prop_blockers=  another tiled map (up to 8), named by the
                       start of its map name, with its own files and props (DeathMountainTrail:ground=
                       survivors_ground_DeathMountainTrail_01.bin); <map>:scroll_tile= its own (0: no wrap, nothing placed off
                       its ground table), <map>:arena_half=, <map>:chest_start=, <map>:events= its timed gates and chests, a line each:
                       gate <s> <x> <y> <z> <yaw> <actor> (the actor stands until s seconds of run) or chest <s> <x> <z>
     arena_half=0      the enclosed level: metres from the ground table's middle to its edge (a square, at most the
                       table's half less 2 m). Link's stick stops at the edge and a push past it puts him back; enemies,
                       pots and chests are placed inside; the chest_start chests go to opposite ends; no scroll.
                       Set it to the inner foot of the stage's own wall ring. 0: off (scroll_tile's infinite
                       scroll). <map>:arena_half= its own; a map with
                       <map>:scroll_tile=0 (its stage's own wall) has none unless it sets <map>:arena_half=
     prop_cell=10      metres a side of the grid cells that hold at most one scattered prop
     prop_chance=0.3   the share of cells with a prop
     prop_radius=45    metres from Link within which props stand (made past it, removed 12 m further)
     prop_clear=8      metres round the level's start (x, z 0) with no scattered prop
     prop_seam_fill=0.6  the share of seam spots that get a blocker (the rest are gaps to walk through)
     prop_size_spread=0.15  sizes vary by up to this share either way
     prop_seed=1       another number gives another layout; 0: a new random layout each run (the log has its seed)
     test_boxes=0      boxes (Obj_BrokenBox_A_01) made 6 m round Link at a run's start, for testing their drops
     baba_cell=25, baba_chance=0.35  the forest's Deku Babas: they stand at places the seed picks, on the ground, and are
                       never moved (a cell is this many metres a side; this share of cells has one; 0: none; survivors_props.c)
     chase=1           enemies see Link from 200 m all round, and one too far off comes back just off the screen (0: off)
     chase_walk=1      on the tiled map the enemies walk straight at Link, not by the map's old path mesh (0: off)
     chase_stuck=1     Gohma Larvae and small hands: no ground-mesh check that holds them still, and they walk
                       again 1 m past their attack reach, not 6 m (larva) or 100 m (hand) (0: off; survivors_chase.c)
     chase_far=3, chase_boss_far=2   too far: this many times the distance from Link to the edge of the screen (25 to 60 m)
     hub=0             1: a level started from the menu goes on to the Chamber of Sages (survivors_hub.c)
     hub_banc=SageRoom, hub_start=SageRoom_MeetRauru, hub_arrive=Dm_SY_BancChangeArrive   the hub's map, start point, arrival event
     hub_radius=21.5   the hub's edge, a hexagon as the platform (corners on the z axis): metres from the centre to its flat
                       sides; the platform's are at 22.2 at 3 times its size (0: no edge)
     hub_floor=100     the hub floor's height (make_chamber.py's): Link fallen 8 m under it goes back to the centre
     hub_camera_height=9, hub_camera_back=7   the top-down camera in the hub, as camera_height and camera_back: nearer, and
                       less steep (52 degrees down, a level's 63)
     hub_stone=2.835,-1.635  the hub's gossip stone (its menu: stats, upgrades, settings): x, z metres; Link starts at 0, 0; default: the Triforce's +x lower triangle
     pedestal_sword_turn=-90,0,180   the Master Sword's turn in the hub's pedestal, degrees about x, y, z (z, then y, then x
                       applied to the model: Rz Ry Rx), written into its bone each frame (survivors_pedestal.c); the default
                       stands it tip down with its guard along the pedestal's top block
     pedestal_sword_up=0  metres added to the sword's height (its bone's place)
     portal_<level id>=x,z,size,yaw,up   a hub level portal's object (survivors_level_portals.c): its spot in metres, its size, its turn
                       in degrees about up, metres over the floor; replaces the table's row while the game runs */
SurvivorsCfg scfg = {12, 120, 1, 1, 900, 4, 30, 5, 18, 9, 8, 12, 1, 650, 4.5,
                            "Enemy_Stalchild,Enemy_Gohma_Larva,Enemy_Leever,Enemy_Dekubaba,Enemy_Stalfos_Weak", 120, -1, 0,
                            1, 450, 0, 180, 0, 2.5, 20, 0, 1.0, 0.55, 1, 0.15, 35, 25, 0x10000, 20, 0.25, 1, 4, 1, 50, 5, 8, 1, 4, "", "", 2, 1,
                            .chest_start = 2, .chest_choices = 3, .chest_boss = 1, .chest_ring_min = 290, .chest_ring_max = 310, .chest_radius = 1.8, .chest_spacing = 200,
                            .game_drops = 0, .pot_every = 35, .pot_max = 3, .pot_ring_min = 7, .pot_ring_max = 16, .pot_heart = 0.45, .pot_token = 0.05, .grass_heart = 0.03, .grass_rupee = 0.15,
                            .floor_keep = 0xffffffffu, .floor_value = 1,
                            .terrain_center = 2, .terrain_lod_scale = 1.0, .arena_half = 0,
                            .props = 1,
                            /* (Obj_ props: a Land_ prop made at run time has no collision, foliage or baked light, seen 2026-12-03) */
                            .prop_kinds = "Obj_Tree_A_01*2,Obj_Tree_A_02*2,Obj_Plant_Grass_A_01*3,Obj_BrokenBox_A_01",
                            .prop_blockers = "Obj_Tree_A_01,Obj_Tree_A_02",
                            .prop_seams = "survivors_seams_LostWood_01.txt",
                            .prop_cell = 10, .prop_chance = 0.3, .prop_radius = 45, .prop_clear = 8, .prop_seam_fill = 0.6,
                            .prop_size_spread = 0.15, .prop_seed = 1, .baba_cell = 25, .baba_chance = 0.35,
                            .ground = "survivors_ground_LostWood_01.bin",
                            .chase = 1, .chase_far = 3, .chase_boss_far = 2, .chase_walk = 1, .chase_stuck = 1,
                            .hub = 0, .hub_banc = "SageRoom", .hub_start = "SageRoom_MeetRauru", .hub_arrive = "Dm_SY_BancChangeArrive",
                            .hub_radius = 21.5, .hub_floor = 100, .hub_camera_height = 9, .hub_camera_back = 7, .hub_stone = {2.835, -1.635}, .pedestal_sword_turn = {-90, 0, 180}, .pedestal_sword_up = 0, .boss_start = 1, .ceiling_wait = 45, .room_cut = 11,
                            .camera_turn = 150, .rupee_max = 40, .rupee_life = 60, .rupee_up_from = 60, .rupee_blue_by = 300, .rupee_red_by = 480,
                            .rupee_blue_top = 0.5, .rupee_red_top = 0.04, .xp_scale_heroic = 1.5, .xp_scale_master = 1.45,.din_first_s = 0.8, .din_scale = 0.5, .pause_step = 0.00005,
                            .block_camera = 1, .block_lockon = 0,
                            .see_through = 1, .see_through_radius = 4.5, .see_through_floor = 0.5, .see_through_edge = 0.5, .see_through_bones_bytes = 0,
                            .mute_classes = 1u << AUDIO_SOURCE_NAVI_VOICE | 1u << AUDIO_SOURCE_NAVI_SOUND | 1u << AUDIO_SOURCE_TARGET};
static SurvivorsCfg scfg_file;
static int scfg_file_set;
const SurvivorsCfg *survivors_cfg_base(void) {
    if (!scfg_file_set) scfg_file = scfg, scfg_file_set = 1;
    return &scfg_file;
}
static SRWLOCK home_lock = SRWLOCK_INIT;
static char home[MAX_PATH + 32];

static void home_move(const char *from, const char *to) {
    if (GetFileAttributesA(from) == INVALID_FILE_ATTRIBUTES || GetFileAttributesA(to) != INVALID_FILE_ATTRIBUTES) return;
    const int ok = MoveFileExA(from, to, 0) != 0;
    hos_log("survivors: home: %s moved to %s: %s", from, to, ok ? "done" : "FAILED");
}

static void home_move_all(const char *game, const char *pattern, const char *old_prefix, const char *sub) {
    char pat[MAX_PATH + 64], from[2 * MAX_PATH], to[2 * MAX_PATH];
    snprintf(pat, sizeof pat, "%s\\%s", game, pattern);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const char *name = fd.cFileName;
        if (name[0] == '.') continue;
        const size_t cut = old_prefix && !strncmp(name, old_prefix, strlen(old_prefix)) && name[strlen(old_prefix)] ? strlen(old_prefix) : 0;
        snprintf(from, sizeof from, "%s\\%s", game, name);
        snprintf(to, sizeof to, "%s%s%s\\%s", home, sub ? "\\" : "", sub ? sub : "", name + cut);
        home_move(from, to);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

static void home_make(void) {
    char game[MAX_PATH + 8], dir[2 * MAX_PATH];
    const DWORD n = hos_game_path_a(game, MAX_PATH);
    char *cut = n && n < MAX_PATH ? strrchr(game, '\\') : NULL, *slash = n && n < MAX_PATH ? strrchr(game, '/') : NULL;
    if (slash > cut) cut = slash;
    if (cut) *cut = 0;
    else snprintf(game, sizeof game, ".");
    snprintf(home, sizeof home, "%s\\Hyrule Survivors", game);
    snprintf(dir, sizeof dir, "%s\\saves", home);
    CreateDirectoryA(home, NULL);
    CreateDirectoryA(dir, NULL);
    home_move_all(game, "triforce_survivors.ini*", NULL, NULL);
    home_move_all(game, "survivors_progress.ini*", NULL, NULL);
    home_move_all(game, "survivors_ground_*", NULL, NULL);
    home_move_all(game, "survivors_seams_*", NULL, NULL);
    home_move_all(game, "user-survivors-*", "user-survivors-", "saves");
    home_move_all(game, "user-survivors", NULL, "saves");
    snprintf(dir, sizeof dir, "%s\\survivors_maps", game);
    char maps[2 * MAX_PATH];
    snprintf(maps, sizeof maps, "%s\\maps", home);
    home_move(dir, maps);
}

int survivors_home(char *out, size_t cap, const char *sub) {
    AcquireSRWLockExclusive(&home_lock);
    if (!home[0]) home_make();
    ReleaseSRWLockExclusive(&home_lock);
    const int r = sub && sub[0] ? snprintf(out, cap, "%s\\%s", home, sub) : snprintf(out, cap, "%s", home);
    return r > 0 && (size_t)r < cap;
}

volatile int scfg_gen = 1;   /* (one more at each read: what keeps state by the settings starts again) */
void survivors_cfg_poll(int64_t now) {
    static int64_t next;
    static char path[MAX_PATH + 64];
    static FILETIME seen;
    if (now < next) return;
    next = now + 1000000000LL;
    if (!path[0] && getenv("TRIFORCE_SURVIVORS_INI")) snprintf(path, sizeof path, "%s", getenv("TRIFORCE_SURVIVORS_INI"));   // (tests: a copy)
    if (!path[0] && !survivors_home(path, sizeof path, "triforce_survivors.ini")) path[0] = 0;
    if (!path[0]) return;
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &a)) return;
    if (!CompareFileTime(&a.ftLastWriteTime, &seen)) return;
    seen = a.ftLastWriteTime;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    SurvivorsCfg c = *survivors_cfg_base();
    char line[600];
    while (fgets(line, sizeof line, f)) {
        char *hash = strpbrk(line, "#;");
        if (hash) *hash = 0;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = line, *v = eq + 1;
        while (*k == ' ' || *k == '\t') k++;
        for (char *e = k + strlen(k); e > k && (e[-1] == ' ' || e[-1] == '\t'); ) *--e = 0;
        while (*v == ' ' || *v == '\t') v++;
        for (char *e = v + strlen(v); e > v && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n'); ) *--e = 0;
        if (!strcmp(k, "time")) c.time_hour = atoi(v) < -1 ? -1 : atoi(v) > 23 ? 23 : atoi(v);
        else if (!strcmp(k, "time_hold")) c.time_hold_s = atoi(v) < 0 ? 0 : atoi(v);
        else if (!strcmp(k, "camera")) c.camera = atoi(v) != 0;
        else if (!strcmp(k, "camera_height")) c.camera_height = atof(v) > 1 ? atof(v) : c.camera_height;
        else if (!strcmp(k, "camera_back")) c.camera_back = atof(v) >= 0 ? atof(v) : c.camera_back;
        else if (!strcmp(k, "camera_smooth")) c.camera_smooth_ms = atoi(v) < 0 ? 0 : atoi(v);
        else if (!strcmp(k, "camera_yaw")) c.camera_yaw = atof(v);
        else if (!strcmp(k, "turn_controller")) c.turn_controller = atoi(v) != 0;
        else if (!strcmp(k, "attack_style")) c.attack_style = atoi(v) != 0;
        else if (!strcmp(k, "swing_ms")) c.swing_ms = atoi(v) < 60 ? 60 : atoi(v);
        else if (!strcmp(k, "swing_hand")) c.swing_hand = !strcmp(v, "R") || !strcmp(v, "r") || atoi(v) == 1;
        else if (!strcmp(k, "swing_arc")) c.swing_arc = atof(v) < 10 ? 10 : atof(v) > 300 ? 300 : atof(v);
        else if (!strcmp(k, "swing_down")) c.swing_down = atof(v);
        else if (!strcmp(k, "swing_range")) c.swing_range = atof(v) < 0.5 ? 0.5 : atof(v);
        else if (!strcmp(k, "swing_damage")) c.swing_damage = atoi(v) < 1 ? 1 : atoi(v);
        else if (!strcmp(k, "damage_mode")) c.damage_mode = atoi(v) != 0;
        else if (!strcmp(k, "life_scale")) c.life_scale = atof(v) < 1 ? 1 : atof(v) > 1000 ? 1000 : atof(v);
        else if (!strcmp(k, "damage_spread")) c.damage_spread = atof(v) < 0 ? 0 : atof(v) > 0.9 ? 0.9 : atof(v);
        else if (!strcmp(k, "swing_scale")) c.swing_scale = atof(v) < 0.2 ? 0.2 : atof(v) > 12 ? 12 : atof(v);
        else if (!strcmp(k, "swing_blade")) c.swing_blade = atof(v) < 0 ? 0 : atof(v);
        else if (!strcmp(k, "swing_trail")) c.swing_trail = atoi(v) < 0 ? 0 : atoi(v);
        else if (!strcmp(k, "swing_trail_bits")) c.swing_trail_bits = (uint32_t)strtoul(v, NULL, 0) ? (uint32_t)strtoul(v, NULL, 0) : 0x10000;
        else if (!strcmp(k, "swing_twist")) c.swing_twist = atof(v) < 0 ? 0 : atof(v) > 1 ? 1 : atof(v);
        else if (!strcmp(k, "swing_windup")) c.swing_windup = atof(v) < 0 ? 0 : atof(v) > 90 ? 90 : atof(v);
        else if (!strcmp(k, "swing_across")) c.swing_across = atof(v) < -30 ? -30 : atof(v) > 90 ? 90 : atof(v);
        else if (!strcmp(k, "attack")) c.attack = atoi(v) != 0;
        else if (!strcmp(k, "attack_ms")) c.attack_ms = atoi(v) >= 100 ? atoi(v) : 100;
        else if (!strcmp(k, "attack_move")) c.attack_move = atoi(v) != 0;
        else if (!strcmp(k, "attack_move_speed")) c.attack_move_speed = atof(v) >= 0 ? atof(v) : c.attack_move_speed;
        else if (!strcmp(k, "attack_move_ms")) c.attack_move_ms = atoi(v) >= 0 ? atoi(v) : c.attack_move_ms;
        else if (!strcmp(k, "spawn")) snprintf(c.spawn, sizeof c.spawn, "%s", v);
        else if (!strcmp(k, "spawn_every")) c.spawn_every = atoi(v) >= 1 ? atoi(v) : 1;
        else if (!strcmp(k, "spawn_max")) c.spawn_max = atoi(v) < 0 ? 0 : atoi(v);
        else if (!strcmp(k, "spawn_first")) c.spawn_first_s = atoi(v) < 0 ? 0 : atoi(v);
        else if (!strcmp(k, "ring_min")) c.ring_min = atof(v) >= 1 ? atof(v) : c.ring_min;
        else if (!strcmp(k, "ring_max")) c.ring_max = atof(v);
        else if (!strcmp(k, "rupee_drop")) c.rupee_drop = atoi(v) != 0;
        else if (!strcmp(k, "rupee_up_from")) c.rupee_up_from = atof(v) < 0 ? 0 : atof(v);
        else if (!strcmp(k, "rupee_blue_by")) c.rupee_blue_by = atof(v) < 0 ? 0 : atof(v);
        else if (!strcmp(k, "rupee_red_by")) c.rupee_red_by = atof(v) < 0 ? 0 : atof(v);
        else if (!strcmp(k, "rupee_blue_top")) c.rupee_blue_top = atof(v) < 0 ? 0 : atof(v) > 1 ? 1 : atof(v);
        else if (!strcmp(k, "pause_step")) c.pause_step = atof(v) < 0.00005 ? 0.00005 : atof(v) > 0.01 ? 0.01 : atof(v);
        else if (!strcmp(k, "din_scale")) c.din_scale = atof(v) < 0.1 ? 0.1 : atof(v) > 1 ? 1 : atof(v);
        else if (!strcmp(k, "din_first_s")) c.din_first_s = atof(v) < 0.1 ? 0.1 : atof(v) > 4 ? 4 : atof(v);
        else if (!strcmp(k, "rupee_red_top")) c.rupee_red_top = atof(v) < 0 ? 0 : atof(v) > 1 ? 1 : atof(v);
        else if (!strcmp(k, "xp_level_base")) c.xp_level_base = atoi(v) < 1 ? 1 : atoi(v);
        else if (!strcmp(k, "xp_level_step")) c.xp_level_step = atoi(v) < 0 ? 0 : atoi(v);
        else if (!strcmp(k, "xp_scale_heroic")) c.xp_scale_heroic = atof(v) < 0.1 ? 0.1 : atof(v) > 10 ? 10 : atof(v);
        else if (!strcmp(k, "xp_scale_master")) c.xp_scale_master = atof(v) < 0.1 ? 0.1 : atof(v) > 10 ? 10 : atof(v);
        else if (!strcmp(k, "xp_wallet_reset")) c.xp_wallet_reset = atoi(v) < 0 ? 0 : atoi(v);
        else if (!strcmp(k, "pickup_range")) c.pickup_range = atof(v) < 0 ? 0 : atof(v);
        else if (!strcmp(k, "scroll_tile")) c.scroll_tile = atof(v);
        else if (!strcmp(k, "arena_half")) c.arena_half = atof(v) < 0 ? 0 : atof(v);
        else if (!strcmp(k, "scroll_map")) snprintf(c.scroll_map, sizeof c.scroll_map, "%s", v);
        else if (!strcmp(k, "floor_keep_views")) {
            unsigned m = 0;
            if (strstr(v, "all")) m = 0xffffffffu;
            else for (const char *p = v; *p;) {
                char *end;
                const long n = strtol(p, &end, 10);
                if (end == p) { p++; continue; }
                if (n >= 0 && n < 32) m |= 1u << n;
                p = end;
            }
            c.floor_keep = m;
        }
        else if (!strcmp(k, "floor_value")) c.floor_value = (unsigned)strtol(v, NULL, 0) & 3;
        else if (!strcmp(k, "terrain_center")) c.terrain_center = atoi(v) < 0 ? 0 : atoi(v) > 3 ? 3 : atoi(v);
        else if (!strcmp(k, "terrain_lod_scale")) c.terrain_lod_scale = atof(v) < 0.25 ? 0.25 : atof(v) > 16 ? 16 : atof(v);
        else if (!strcmp(k, "pickup_speed")) c.pickup_speed = atof(v) < 0.5 ? 0.5 : atof(v);
        else if (!strcmp(k, "rupee_scale")) c.rupee_scale = atof(v) < 0.2 ? 0.2 : atof(v) > 6 ? 6 : atof(v);
        else if (!strcmp(k, "levelup")) c.levelup = atoi(v) != 0;
        else if (!strcmp(k, "levelup_choices")) c.levelup_choices = atoi(v) < 1 ? 1 : atoi(v) > 6 ? 6 : atoi(v);
        else if (!strcmp(k, "levelup_start")) snprintf(c.levelup_start, sizeof c.levelup_start, "%s", v);
        else if (!strcmp(k, "extra_count")) snprintf(c.extra_count, sizeof c.extra_count, "%s", v);
        else if (!strcmp(k, "waves")) c.waves = atoi(v) != 0;
        else if (!strcmp(k, "wave_from")) c.wave_from_s = atoi(v) > 0 ? atoi(v) : 0;
        else if (!strcmp(k, "boss_start")) c.boss_start = atoi(v) != 0;
        else if (!strcmp(k, "room_cut")) c.room_cut = atof(v) < 0 ? 0 : atof(v) > 50 ? 50 : atof(v);
        else if (!strcmp(k, "camera_turn")) c.camera_turn = atof(v) < 0 ? 0 : atof(v) > 720 ? 720 : atof(v);
        else if (!strcmp(k, "rupee_max")) c.rupee_max = atoi(v) < 0 ? 0 : atoi(v) > 1000 ? 1000 : atoi(v);
        else if (!strcmp(k, "rupee_life")) c.rupee_life = atof(v) < 0 ? 0 : atof(v);
        else if (!strcmp(k, "block_camera")) c.block_camera = atoi(v) != 0;
        else if (!strcmp(k, "block_lockon")) c.block_lockon = atoi(v) != 0;
        else if (!strcmp(k, "see_through")) c.see_through = atoi(v) != 0;
        else if (!strcmp(k, "see_through_radius")) c.see_through_radius = atof(v) < 0.5 ? 0.5 : atof(v) > 30 ? 30 : atof(v);
        else if (!strcmp(k, "see_through_floor")) c.see_through_floor = atof(v) < -5 ? -5 : atof(v) > 10 ? 10 : atof(v);
        else if (!strcmp(k, "see_through_edge")) c.see_through_edge = atof(v) < 0.05 ? 0.05 : atof(v) > 10 ? 10 : atof(v);
        else if (!strcmp(k, "see_through_loose")) c.see_through_loose = (int)strtol(v, NULL, 0);
        else if (!strcmp(k, "see_through_bones_bytes")) c.see_through_bones_bytes = atoi(v) < 0 ? 0 : atoi(v);
        else if (!strcmp(k, "fog_test")) c.fog_test = atoi(v) < 0 ? 0 : atoi(v) > 10 ? 10 : atoi(v);
        else if (!strcmp(k, "mute_classes")) {
            static const char *const names[AUDIO_SOURCE_CLASSES] = {"", "navi_voice", "navi_sound", "target", "ocarina", "pickup",
                                                                    "item", "fairy", "ui", "agony", "low_health", "fishing", "bottle"};
            unsigned m = 0;
            for (int i = 1; i < AUDIO_SOURCE_CLASSES; i++) {
                const size_t n = strlen(names[i]);
                for (const char *p = strstr(v, names[i]); p; p = strstr(p + 1, names[i]))
                    if ((p == v || p[-1] == ',' || p[-1] == ' ') && (!p[n] || p[n] == ',' || p[n] == ' ')) m |= 1u << i;
            }
            c.mute_classes = m;
        }
        else if (!strcmp(k, "mute_sounds")) snprintf(c.mute_sounds, sizeof c.mute_sounds, "%s", v);
        else if (!strcmp(k, "ceiling_wait")) c.ceiling_wait = atoi(v) < 0 ? 0 : atoi(v) > 600 ? 600 : atoi(v);
        else if (!strcmp(k, "boss_room_start")) snprintf(c.boss_room_start, sizeof c.boss_room_start, "%s", v);
        else if (!strcmp(k, "boss_room_arrive")) snprintf(c.boss_room_arrive, sizeof c.boss_room_arrive, "%s", v);
        else if (!strcmp(k, "chest_start")) c.chest_start = atoi(v) < 0 ? 0 : atoi(v) > 8 ? 8 : atoi(v);
        else if (!strcmp(k, "chest_choices")) c.chest_choices = atoi(v) < 1 ? 1 : atoi(v) > 6 ? 6 : atoi(v);
        else if (!strcmp(k, "chest_boss")) c.chest_boss = atoi(v) != 0;
        else if (!strcmp(k, "chest_ring_min")) c.chest_ring_min = atof(v) < 3 ? 3 : atof(v);
        else if (!strcmp(k, "chest_ring_max")) c.chest_ring_max = atof(v);
        else if (!strcmp(k, "chest_spacing")) c.chest_spacing = atof(v) < 0 ? 0 : atof(v);
        else if (!strcmp(k, "chest_radius")) c.chest_radius = atof(v) < 0.3 ? 0.3 : atof(v) > 5 ? 5 : atof(v);
        else if (!strcmp(k, "game_drops")) c.game_drops = atoi(v) != 0;
        else if (!strcmp(k, "pot_every")) c.pot_every = atoi(v) < 0 ? 0 : atoi(v);
        else if (!strcmp(k, "pot_max")) c.pot_max = atoi(v) < 0 ? 0 : atoi(v) > 8 ? 8 : atoi(v);
        else if (!strcmp(k, "pot_ring_min")) c.pot_ring_min = atof(v) < 2 ? 2 : atof(v);
        else if (!strcmp(k, "pot_ring_max")) c.pot_ring_max = atof(v);
        else if (!strcmp(k, "pot_heart")) c.pot_heart = atof(v) < 0 ? 0 : atof(v) > 1 ? 1 : atof(v);
        else if (!strcmp(k, "unlock_all")) c.unlock_all = atoi(v) != 0;
        else if (!strcmp(k, "test_hearts")) c.test_hearts = atoi(v) != 0;
        else if (!strcmp(k, "pot_token")) c.pot_token = atof(v) < 0 ? 0 : atof(v) > 1 ? 1 : atof(v);
        else if (!strcmp(k, "grass_heart")) c.grass_heart = atof(v) < 0 ? 0 : atof(v) > 1 ? 1 : atof(v);
        else if (!strcmp(k, "grass_rupee")) c.grass_rupee = atof(v) < 0 ? 0 : atof(v) > 1 ? 1 : atof(v);
        else if (!strcmp(k, "props")) c.props = atoi(v) != 0;
        else if (!strcmp(k, "prop_kinds")) snprintf(c.prop_kinds, sizeof c.prop_kinds, "%s", v);
        else if (!strcmp(k, "prop_blockers")) snprintf(c.prop_blockers, sizeof c.prop_blockers, "%s", v);
        else if (!strcmp(k, "prop_seams")) snprintf(c.prop_seams, sizeof c.prop_seams, "%s", v);
        else if (!strcmp(k, "ground")) snprintf(c.ground, sizeof c.ground, "%s", v);
        else if (!strcmp(k, "prop_cell")) c.prop_cell = atof(v) < 3 ? 3 : atof(v);
        else if (!strcmp(k, "prop_chance")) c.prop_chance = atof(v) < 0 ? 0 : atof(v) > 1 ? 1 : atof(v);
        else if (!strcmp(k, "prop_radius")) c.prop_radius = atof(v) < 10 ? 10 : atof(v) > 60 ? 60 : atof(v);
        else if (!strcmp(k, "prop_clear")) c.prop_clear = atof(v) < 0 ? 0 : atof(v);
        else if (!strcmp(k, "prop_seam_fill")) c.prop_seam_fill = atof(v) < 0 ? 0 : atof(v) > 1 ? 1 : atof(v);
        else if (!strcmp(k, "prop_size_spread")) c.prop_size_spread = atof(v) < 0 ? 0 : atof(v) > 0.5 ? 0.5 : atof(v);
        else if (!strcmp(k, "prop_seed")) c.prop_seed = (unsigned)strtoul(v, NULL, 10);
        else if (!strcmp(k, "test_boxes")) c.test_boxes = atoi(v) < 0 ? 0 : atoi(v) > 16 ? 16 : atoi(v);
        else if (!strcmp(k, "baba_cell")) c.baba_cell = atof(v) < 5 ? 5 : atof(v);
        else if (!strcmp(k, "baba_chance")) c.baba_chance = atof(v) < 0 ? 0 : atof(v) > 1 ? 1 : atof(v);
        else if (!strcmp(k, "chase")) c.chase = atoi(v) != 0;
        else if (!strcmp(k, "chase_walk")) c.chase_walk = atoi(v);
        else if (!strcmp(k, "chase_stuck")) c.chase_stuck = atoi(v) != 0;
        else if (!strcmp(k, "chase_far")) c.chase_far = atof(v) < 1.5 ? 1.5 : atof(v);
        else if (!strcmp(k, "chase_boss_far")) c.chase_boss_far = atof(v) < 1.5 ? 1.5 : atof(v);
        else if (!strcmp(k, "hub")) c.hub = atoi(v) != 0;
        else if (!strcmp(k, "hub_banc")) snprintf(c.hub_banc, sizeof c.hub_banc, "%s", v);
        else if (!strcmp(k, "hub_start")) snprintf(c.hub_start, sizeof c.hub_start, "%s", v);
        else if (!strcmp(k, "hub_arrive")) snprintf(c.hub_arrive, sizeof c.hub_arrive, "%s", v);
        else if (!strcmp(k, "navmesh_hide")) snprintf(c.navmesh_hide, sizeof c.navmesh_hide, "%s", v);   // TEMP (Survivors larva test)
        else if (!strcmp(k, "hub_radius")) c.hub_radius = atof(v) < 0 ? 0 : atof(v);
        else if (!strcmp(k, "hub_floor")) c.hub_floor = atof(v);
        else if (!strcmp(k, "hub_camera_height")) c.hub_camera_height = atof(v) > 1 ? atof(v) : c.hub_camera_height;
        else if (!strcmp(k, "hub_camera_back")) c.hub_camera_back = atof(v) >= 0 ? atof(v) : c.hub_camera_back;
        else if (!strcmp(k, "hub_stone")) {
            double t[2];
            if (sscanf(v, "%lf , %lf", &t[0], &t[1]) == 2) memcpy(c.hub_stone, t, sizeof t);
        }
        else if (!strcmp(k, "pedestal_sword_turn")) {
            double t[3];
            if (sscanf(v, "%lf , %lf , %lf", &t[0], &t[1], &t[2]) == 3) memcpy(c.pedestal_sword_turn, t, sizeof t);
        }
        else if (!strncmp(k, "portal_", 7)) survivors_level_portal_tune(k + 7, v);
        else if (!strcmp(k, "pedestal_sword_up")) c.pedestal_sword_up = atof(v) < -3 ? -3 : atof(v) > 3 ? 3 : atof(v);
        else if (strchr(k, ':')) {
            char *fld = strchr(k, ':');
            *fld++ = 0;
            int i = 0;
            while (i < c.ntiled && strcmp(c.tiled[i].map, k)) i++;
            if (i == c.ntiled && i < (int)(sizeof c.tiled / sizeof c.tiled[0])) snprintf(c.tiled[c.ntiled++].map, sizeof c.tiled[0].map, "%s", k);
            if (i < c.ntiled) {
                if (!strcmp(fld, "ground")) snprintf(c.tiled[i].ground, sizeof c.tiled[i].ground, "%s", v);
                else if (!strcmp(fld, "prop_seams")) snprintf(c.tiled[i].prop_seams, sizeof c.tiled[i].prop_seams, "%s", v);
                else if (!strcmp(fld, "prop_kinds")) snprintf(c.tiled[i].prop_kinds, sizeof c.tiled[i].prop_kinds, "%s", v);
                else if (!strcmp(fld, "prop_blockers")) snprintf(c.tiled[i].prop_blockers, sizeof c.tiled[i].prop_blockers, "%s", v);
                else if (!strcmp(fld, "events")) snprintf(c.tiled[i].events, sizeof c.tiled[i].events, "%s", v);
                else if (!strcmp(fld, "scroll_tile")) c.tiled[i].scroll_tile = atof(v) < 0 ? 0 : atof(v), c.tiled[i].has_scroll = 1;
                else if (!strcmp(fld, "arena_half")) c.tiled[i].arena_half = atof(v) < 0 ? 0 : atof(v), c.tiled[i].has_arena = 1;
                else if (!strcmp(fld, "chest_start")) c.tiled[i].chest_start = atoi(v) < 0 ? 0 : atoi(v) > 8 ? 8 : atoi(v), c.tiled[i].has_chest_start = 1;
            }
        }
    }
    if (c.pot_ring_max < c.pot_ring_min) c.pot_ring_max = c.pot_ring_min;
    fclose(f);
    if (c.ring_max < c.ring_min) c.ring_max = c.ring_min;
    if (c.chest_ring_max < c.chest_ring_min) c.chest_ring_max = c.chest_ring_min;
    if (getenv("TRIFORCE_SURVIVORS_FOG_TEST")) c.fog_test = atoi(getenv("TRIFORCE_SURVIVORS_FOG_TEST")) < 0 ? 0 : atoi(getenv("TRIFORCE_SURVIVORS_FOG_TEST")) > 10 ? 10 : atoi(getenv("TRIFORCE_SURVIVORS_FOG_TEST"));
    if (getenv("TRIFORCE_SURVIVORS_NO_ENEMIES")) c.waves = 0, c.spawn[0] = 0, c.levelup = 0;
    scfg_file = c, scfg = c, scfg_gen++;
    hos_log("survivors: settings: levelup %d, levelup_choices %d, levelup_start \"%s\", waves %d (from %d s), boss_start %d, ceiling_wait %d s, room_cut %.1f m, boss_room_start \"%s\", boss_room_arrive \"%s\"",
            c.levelup, c.levelup_choices, c.levelup_start, c.waves, c.wave_from_s, c.boss_start, c.ceiling_wait, c.room_cut, c.boss_room_start, c.boss_room_arrive);
    hos_log("survivors: settings: chest_start %d at %.0f-%.0f m, chest_radius %.1f, chest_choices %d, chest_boss %d", c.chest_start,
            c.chest_ring_min, c.chest_ring_max, c.chest_radius, c.chest_choices, c.chest_boss);
    hos_log("survivors: settings: arena_half %.1f m (0: the scroll), scroll_tile %.1f m", c.arena_half, c.scroll_tile);
    hos_log("survivors: settings: game_drops %d, pot_every %d s, pot_max %d at %.0f-%.0f m, pot_token %.2f, grass_heart %.2f, grass_rupee %.2f", c.game_drops,
            c.pot_every, c.pot_max, c.pot_ring_min, c.pot_ring_max, c.pot_token, c.grass_heart, c.grass_rupee);
    hos_log("survivors: settings: unlock_all %d, test_hearts %d", c.unlock_all, c.test_hearts);
    hos_log("survivors: settings: pedestal_sword_turn %.1f %.1f %.1f degrees, pedestal_sword_up %.3f m", c.pedestal_sword_turn[0],
            c.pedestal_sword_turn[1], c.pedestal_sword_turn[2], c.pedestal_sword_up);
    hos_log("survivors: settings: attack_move %d at %.1f m/s for %d ms", c.attack_move, c.attack_move_speed, c.attack_move_ms);
    hos_log("survivors: settings: swing_damage %d (spread %.2f), life_scale %.1f", c.swing_damage, c.damage_spread, c.life_scale);
    hos_log("survivors: settings: rupee_drop %d, xp_level_base %d, xp_level_step %d, xp_wallet_reset %d, pickup_range %.1f, pickup_speed %.1f, rupee_scale %.1f",
            c.rupee_drop, c.xp_level_base, c.xp_level_step, c.xp_wallet_reset, c.pickup_range, c.pickup_speed, c.rupee_scale);
    hos_log("survivors: settings: rupee_up_from %.0f s, rupee_blue_by %.0f s (top %.2f), rupee_red_by %.0f s (top %.2f), xp_scale_heroic %.2f, xp_scale_master %.2f",
            c.rupee_up_from, c.rupee_blue_by, c.rupee_blue_top, c.rupee_red_by, c.rupee_red_top, c.xp_scale_heroic, c.xp_scale_master);
    hos_log("survivors: settings from %s: time %d (held %d s), camera %d %.1f up %.1f back, attack %d every %d ms, spawn \"%s\" "
            "every %d s, at most %d, first after %d s, %.0f-%.0f m, camera smooth %d ms yaw %.0f", path, c.time_hour, c.time_hold_s, c.camera, c.camera_height,
            c.camera_back, c.attack, c.attack_ms, c.spawn, c.spawn_every, c.spawn_max, c.spawn_first_s, c.ring_min, c.ring_max, c.camera_smooth_ms, c.camera_yaw);
}

int survivors_tiled_index(const char *map) {
    if (scfg.scroll_map[0] && !strncmp(map, scfg.scroll_map, strlen(scfg.scroll_map))) return 1;
    for (int i = 0; i < scfg.ntiled; i++)
        if (scfg.tiled[i].map[0] && !strncmp(map, scfg.tiled[i].map, strlen(scfg.tiled[i].map))) return 2 + i;
    return 0;
}

static int tiled_extra(void) {
    const int t = survivors_tiled_map;
    return t >= 2 && t - 2 < scfg.ntiled ? t - 2 : -1;
}

const char *survivors_map_ground(void) { const int i = tiled_extra(); return i < 0 ? scfg.ground : scfg.tiled[i].ground; }
const char *survivors_map_seams(void) { const int i = tiled_extra(); return i < 0 ? scfg.prop_seams : scfg.tiled[i].prop_seams; }
const char *survivors_map_kinds(void) { const int i = tiled_extra(); return i < 0 ? scfg.prop_kinds : scfg.tiled[i].prop_kinds; }
const char *survivors_map_blockers(void) { const int i = tiled_extra(); return i < 0 ? scfg.prop_blockers : scfg.tiled[i].prop_blockers; }
double survivors_map_arena(void) {
    const int i = tiled_extra();
    if (!survivors_tiled_map || !survivors_map_ground()[0]) return 0;
    if (i >= 0 && scfg.tiled[i].has_arena) return scfg.tiled[i].arena_half;
    if (i >= 0 && scfg.tiled[i].has_scroll && scfg.tiled[i].scroll_tile <= 0) return 0;   // (its own wall: the stage's, at the table's edge)
    return scfg.arena_half;
}
double survivors_map_scroll_tile(void) {
    const int i = tiled_extra();
    if (survivors_map_arena() > 0) return 0;
    return i >= 0 && scfg.tiled[i].has_scroll ? scfg.tiled[i].scroll_tile : scfg.scroll_tile;
}
const char *survivors_map_events(void) { const int i = tiled_extra(); return i < 0 ? "" : scfg.tiled[i].events; }
int survivors_map_chest_start(void) { const int i = tiled_extra(); return i >= 0 && scfg.tiled[i].has_chest_start ? scfg.tiled[i].chest_start : scfg.chest_start; }
int survivors_map_bounded(void) {
    const int i = tiled_extra();
    return survivors_map_arena() > 0 || (i >= 0 && scfg.tiled[i].has_scroll && scfg.tiled[i].scroll_tile <= 0 && scfg.tiled[i].ground[0]);
}

double survivors_pause_step(void) { return scfg.pause_step; }
