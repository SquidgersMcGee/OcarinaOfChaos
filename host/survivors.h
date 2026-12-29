#ifndef SURVIVORS_H
#define SURVIVORS_H
#include "hos.h"
#include "../gpu/vk/vk_api.h"
#include "survivors_progress.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

typedef struct {
    int time_hour, time_hold_s, camera, attack, attack_ms, spawn_every, spawn_max, spawn_first_s;
    double camera_height, camera_back, ring_min, ring_max;
    int attack_move, attack_move_ms;
    double attack_move_speed;
    char spawn[512];
    int camera_smooth_ms;
    double camera_yaw;
    int turn_controller;
    int attack_style;    /* (0: the game's sword, Y pressed; 1: the host's own swing, survivors_swing) */
    int swing_ms, swing_hand;
    double swing_arc, swing_down;
    double swing_range;
    int swing_damage, damage_mode;
    double swing_scale, swing_blade;
    int swing_trail;
    double swing_twist;   /* (an extra torso turn with the blade, a fraction of its angle, besides the turn the arm's limits need) */
    double swing_windup, swing_across;   /* (degrees: the wind-up past the arc's side; how far the arm reaches across his chest) */
    uint32_t swing_trail_bits;   /* (the hold events set while the blade sweeps: 0x10000 WeaponBlur; a game slash has 0x6b0000) */
    double life_scale, damage_spread;
    int rupee_drop, xp_level_base, xp_level_step, xp_wallet_reset;
    double pickup_range, pickup_speed;
    int levelup, levelup_choices;
    char levelup_start[128];
    char extra_count[128];   // weapon:n,... items added to each use of a weapon, for tests
    double rupee_scale;
    double scroll_tile;   // metres a floor tile; 0: no infinite scroll
    double arena_half;   // metres from the ground table's middle to the enclosed level's edge; 0: off (the scroll as scroll_tile says)
    char scroll_map[64];   // the start of the tiled map's name
    unsigned floor_keep;   // bit n: hos_sv_floor_pieces keeps every piece in view kind n (floor_keep_views)
    unsigned floor_value;   // the 2 bits it writes for each piece (floor_value, 0..3; 1 as before)
    int terrain_center;   // 1: the terrain's detail and streaming centre is Link's feet (hos_sv_terrain_center); 0: the game's; 2: still at x, z 0
    double terrain_lod_scale;   // times the terrain's detail distances (1: the game's; more: finer tiles further out)
    int waves;   // 1: the 10-minute wave table (survivors_waves.c) in place of the spawn list
    int wave_from_s;   // (tests) the run's clock starts here: 590 shows the 10:00 portal 10 s in
    int chest_start, chest_choices, chest_boss;   // survivors_chests.c
    double chest_ring_min, chest_ring_max, chest_radius, chest_spacing;
    int game_drops;   // 0: every drop item we did not make is removed (survivors_loot.c)
    int pot_every, pot_max;   // survivors_loot.c: a pot about every pot_every seconds (half to one and a half times), at most pot_max at once
    int test_hearts;   // debug: Heart Container is the only level-up card until its top level
    int unlock_all;   // debug: every shop card of one rank counts as bought
    double pot_ring_min, pot_ring_max, pot_heart, pot_token;   // metres from Link; pot_heart no longer read; the share of pots that drop a Gold Skulltula token
    double grass_heart, grass_rupee;   // survivors_loot.c: the share of cut grass that drops a heart; of the rest, a green rupee
    int props;   // survivors_props.c: 1 the level's props scattered around Link (on the tiled map)
    char prop_kinds[512], prop_blockers[256];   // name*weight lists: the scattered props; the wrap seams' blockers
    char prop_seams[128];   // the seam spots file (make_variety.py), in the game's folder
    double prop_cell, prop_chance, prop_radius, prop_clear, prop_seam_fill, prop_size_spread;
    unsigned prop_seed;
    int test_boxes;   // survivors_props.c: boxes made 6 m round Link at a run's start, for testing their drops
    double baba_cell, baba_chance;   // survivors_props.c: Deku Babas in the forest, by prop_seed: metres a side of a cell; the share of cells with one
    char ground[128];   // survivors_ground.c: the ground height table (make_island.py), in the game's folder; "": none
    int chase;   // survivors_chase.c: 1 enemies see Link from far, and far ones come back to just off the screen
    int chase_walk;   // bits: 1 no slow-down or wall stop, 2 no path step at all, 4 the game's own path finding kept
    int chase_stuck;   // survivors_chase.c: 1 Gohma_Larva and Floormaster_Little: no path step at all, and they walk again 1 m past their reach
    double chase_far, chase_boss_far;   // times the distance from Link to the edge of the screen
    int hub;   // survivors_hub.c: 1 a level started from the menu goes on to the hub's map (test load of the Chamber of Sages)
    char hub_banc[64], hub_start[96], hub_arrive[96];   // the hub's map, start point and arrival event
    char navmesh_hide[64];   // TEMP (Survivors larva test, 2026-12-05): "none" hides the tiled map's nav mesh, a map name serves that map's
    double hub_radius, hub_floor;   // the hub's edge, a hexagon: metres from its centre to its sides (0: none); its floor's height
    double hub_camera_height, hub_camera_back;   // survivors_camera.c: the top-down camera in the hub, as camera_height and camera_back
    double hub_stone[2];   // the hub's gossip stone: x, z metres
    double pedestal_sword_turn[3], pedestal_sword_up;   // survivors_pedestal.c: the sword's turn, degrees x, y, z (Rz Ry Rx); metres added to its height
    char boss_room_start[96], boss_room_arrive[96];   // survivors_waves.c, tests: the boss room's start point and arrival event ("": sv_arenas')
    double room_cut;   // survivors_camera.c: metres above a boss room's floor where the view is cut (near plane; 0: off)
    int ceiling_wait;   // survivors_waves.c: seconds Gohma waits on the ceiling before her AI ends that phase (0: the game's endless wait)
    int boss_start;   // survivors_waves.c: 1 a boss's wait for its room's start signal is patched to start at once; 0 the game's own
    double camera_turn;   // survivors_camera.c: degrees a second the right stick turns the top-down camera at full tilt (R held)
    int rupee_max;   // survivors_actors.c: rupees lying in the level at most (0: no cap); the farthest past it go, their value as XP
    double rupee_life;   // survivors_actors.c: seconds a rupee lies before it goes (0: for ever)
    int block_camera;   // survivors_move.c: 1 the game's camera does not see ZL while Link blocks (no lock-on screen effect)
    int block_lockon;   // survivors_move.c: 1 the game's lock-on check answers no while Link blocks
    int fog_test;   // 0-10, survivors_fog_test_off: which of the top view's lock-on and block changes is left out
    double rupee_up_from, rupee_blue_by, rupee_red_by;   // survivors_xp.c: run seconds; the blue and red chances rise from the first to their top by the others
    double rupee_blue_top, rupee_red_top;   // survivors_xp.c: a drop's chance, 0-1, to come one (blue) or two (red) colours up at the most
    double xp_scale_heroic, xp_scale_master;   // survivors_xp.c: each level's XP need times this on a Heroic (15 min) or Master (20 min) run
    double pause_step;   // host/nn_vi.c: seconds of game time a frame while paused; at least 0.00005
    double din_scale;   // survivors_levelup.c survivors_din_elink: the Din's Fire flame effect's Scale (1: the game's own)
    double din_first_s;   // survivors_actors.c: seconds a Din's Fire field lives without Din's Second Wave (its ring cut at about half its growth)
    unsigned mute_classes;   // survivors_combat.c: bits 1 << an audio_source.h class the mixer plays silent in the top-down arena
    char mute_sounds[512];   // survivors_combat.c: xlink keys, comma-separated, the game does not play in the top-down arena
    struct { char map[64], ground[128], prop_seams[128], prop_kinds[512], prop_blockers[256], events[128]; double scroll_tile, arena_half; int has_scroll, chest_start, has_chest_start, has_arena; } tiled[8];   // more tiled maps: <map>:ground= etc.
    int ntiled;
    int see_through;
    double see_through_radius, see_through_floor, see_through_edge;   // metres
    int see_through_loose, see_through_bones_bytes;
} SurvivorsCfg;
extern SurvivorsCfg scfg;
extern volatile int scfg_gen;

#define OOT_EVENTMGR_SLOT 0x84c9e090ULL   /* EventMgr, as SeqOneShotRequestEvent loads it */

// hos_main.c
void oot_set_time(Ctx *c, unsigned hour);
void oot_set_time_s(Ctx *c, unsigned seconds);   // seconds since midnight
uint64_t oot_world_clock(Ctx *c);   // the time of day: +40 seconds of the day, +60 the frame's tick
uint64_t oot_singleton(Ctx *c, uint64_t slot);
int oot_gamedata_string(Ctx *c, uint32_t hash, char *buf, size_t size);
float oot_load_float(Ctx *c, uint64_t addr);
int oot_put_link_turned(Ctx *c, uint64_t components, const float pos[3], float yaw);
int oot_gamedata_int(Ctx *c, uint32_t hash, int *value);
int oot_gamedata_set_int(Ctx *c, uint32_t hash, int value);
int oot_gamedata_get_bool(Ctx *c, uint32_t hash, int *value);   // hos_main.c: a GameData bool, read only
int oot_select_save(Ctx *c, int slot, int *before);

// survivors_waves.c: the open custom level's options, <level>\edits\level_options.ini
typedef struct {
    int time_min;    // minutes since midnight; -1: triforce_survivors.ini's time
    int freeze;      // 1: the clock held at time_min
    int waves;       // 0: no enemies
    char set[16];    // the enemy set: a zone id; "": the map's own
    char off[512];   // the kinds that do not spawn, comma-separated
    int spawn_set;   // 1: Link starts at spawn, not at the template's StartPos
    float spawn[3];  // Link's start, world metres (his feet)
} SvLevelOpts;
extern SvLevelOpts survivors_lvl;
extern volatile int survivors_lvl_gen;
void survivors_lvl_load(const char *level_dir);   // NULL: the defaults
int survivors_lvl_save(const char *level_dir);
int survivors_lvl_time_min(void);   // the hour the arena keeps, in minutes: the level's, else the settings'; -1 the game's
int survivors_lvl_kind_on(const char *name);
void survivors_custom_name(const char *level_dir, char *out, size_t cap);   // survivors_custom.c: level.ini's name=
int survivors_custom_rename(const char *level_dir, const char *name, char *said, size_t cap);
void survivors_lvl_kind_toggle(const char *name);
int survivors_waves_set_n(void);
const char *survivors_waves_set_id(int i);
const char *survivors_waves_set_for(const char *map);   // the set used on this map: the level's, else the map's zone
int survivors_waves_set_kinds(const char *id, const char **out, int cap);

// survivors_config.c
void survivors_cfg_poll(int64_t now);
int survivors_home(char *out, size_t cap, const char *sub);   // <game>\Hyrule Survivors[\sub]; the first call moves the old root files in
const SurvivorsCfg *survivors_cfg_base(void);   // the settings as the file gives them, before the run's upgrades

// survivors_levels.c
int survivors_playing(void);
int survivors_hub_holds(const char *map);   // survivors_hub.c: 1 this run is the hub's
extern volatile int survivors_hub_live;   // survivors_hub.c, set in oot_topdown_note: the arena is the hub (no enemies, waves, auto-attack, chests, pots)
void survivors_hub_tick(Ctx *c, uint64_t actor, uint64_t components, int64_t now);
int survivors_hub_load_served(void);
#define SV_PORTAL_ACTOR "Obj_WarpPoint_A_01"
// survivors_perk: what the sages' bought upgrades add up to (survivors_shop.c). Fractions are +0.1 for +10%; counts are whole
enum {
    PERK_SWORD_DAMAGE, PERK_SWORD_REACH, PERK_SWORD_SPEED,
    PERK_ITEM_DAMAGE, PERK_ITEM_COOLDOWN,
    PERK_BLAST_DAMAGE,   // bombs and Din's Fire: the game's own damage, one number for both
    PERK_SHOT_DAMAGE,    // boomerang and slingshot
    PERK_BOMB_COUNT, PERK_BOOMERANG_COUNT, PERK_SEED_COUNT,
    PERK_BOOMERANG_RANGE, PERK_SEED_RANGE,
    PERK_BOMB_COOLDOWN, PERK_BOOMERANG_COOLDOWN, PERK_SEED_COOLDOWN, PERK_DIN_COOLDOWN,
    PERK_PICKUP_RANGE,
    PERK_CRIT_CHANCE,    // chance of double damage
    PERK_EXECUTE,        // more damage to an enemy under 30% of its life
    PERK_BOSS_DAMAGE,
    PERK_POT_HEART,      // added to the chance a pot holds a heart
    PERK_POT_COUNT, PERK_POT_RUPEES,
    PERK_START_CHESTS, PERK_CARD_CHOICES, PERK_START_WEAPONS, PERK_START_BUFFS,
    PERK_MAX_LIFE,       // quarter hearts
    PERK_MOVE_SPEED, PERK_TOKEN_DROPS, PERK_REROLLS, PERK_SKIPS, PERK_BANISHES, PERK_BOMBCHU,
    PERK_ROLL_COOLDOWN, PERK_ROLL_CHARGES, PERK_ROLL_SPEED,
    PERK_SPIN, PERK_SPIN_COOLDOWN, PERK_SPIN_DAMAGE,
    PERK_ROLL_ATTACK, PERK_ROLL_DAMAGE, PERK_ROLL_KNOCKBACK,
    PERK_STUN,           // chance a hit stops the enemy for a moment
    PERK_DEKU_STICK, PERK_ESCAPE,
    PERK_HIT_PROTECT,    // seconds no hit takes life after a hit
    PERK_REVIVE,
    PERK_HEAL,           // quarter hearts given back once a run when low
    PERK_FREEZE,         // seconds every enemy stops, once a minute
    PERK_BOSS_CHEST, PERK_REFLECT,
    PERK_HAMMER, PERK_NUTS, PERK_LIGHT_ARROWS, PERK_NAYRU,   // the weapons survivors_relics.c makes cards for
    PERK_N
};
double survivors_perk(int perk);
double survivors_run_perk(int perk);   // survivors_levelup.c: what this run's stat cards add
void survivors_perks_add_life(int quarters);   // survivors_perks.c: more max life and life (less: max life only, life cut to it), at Link's next update
void survivors_perk_log(void);
void survivors_shop_tick(int64_t now);   // survivors_shop.c: the sages' upgrade pages in the hub
void survivors_shop_pad(uint64_t *buttons, int32_t stick[4]);
int survivors_shop_hud(MkwVkSurvivors *f, int64_t now);
int survivors_hub_leaving(void);   // survivors_hub.c: a load out of the hub is asked or under way
int survivors_shop_wallet(MkwVkSurvivors *f);   // the hub: the medallions held, for the HUD
int survivors_purse_held(int m);   // medallion m (SURVIVORS_MEDALLIONS: tokens) this character may still spend
int survivors_shop_near(void);
int survivors_shop_open(void);   // survivors_shop.c: 1 while a sage's or the Skulltula's page shows
int survivors_shop_bought(MkwVkSurvivors *f, int pick);   // survivors_shop.c: the bought cards into inv[] (rank as level), pick's into the tip; their count
double survivors_sage_distance(const float at[3]);   // flat metres to the shop spot within reach of at; HUGE_VAL none
void survivors_hub_pad(uint64_t *buttons);   // survivors_hub.c: the pad as the game gets it; in the hub, A pressed stamps survivors_interact_at
int survivors_hub_palette_seen(uint8_t *b, size_t n);   // survivors_hub.c: any unpacked SARC, Survivors or not: 1 the Chamber's light changed
int survivors_level_live(void);
int survivors_level_open(int level);   // survivors_levels.c: 1 the first level, or the level before it in survivors_levels[] is won
int survivors_token_found(void);   // survivors_perks.c: 1 a Gold Skulltula token was picked up in some run
int hos_oot_start_event(Ctx *c, uint64_t actor, const char *name);   // hos_main.c: an event by its name, Link its starter; 1 the request sent
int survivors_chamber_ask(int64_t at_ns, const char *why);   // save_files.c: at or after at_ns, Link goes to the Chamber of Sages; 0: a load is under way, not asked
int survivors_character(void);
void survivors_character_set(int who);   // survivors_levels.c: the pedestal's swap (survivors_pedestal.c)
int survivors_character_adult(int who);   // 1: that roster character is adult Link
int survivors_adult(void);   // 1: the character now is adult Link
enum { SV_AGE_BOTH, SV_AGE_CHILD, SV_AGE_ADULT };
int survivors_age_ok(int age);   // 1: an SV_AGE_* card is for the character now
int survivors_feat_ice_arrows(void);   // 1: adult Link has won Zora's Domain (Ice Arrows in his cards)
void survivors_feat_note(MkwVkSurvivors *f, int64_t now);   // the hub: the line of a feat just earned
int survivors_level_adult_save(void);   // 1: the run started from a user-survivors-<id>-adult save

// survivors_pedestal.c: the Master Sword pedestal in the hub, which swaps Link and adult Link
void survivors_pedestal_tick(Ctx *c, uint64_t actor, int64_t now, int arrived_now, const float portal[3]);   // from hub_portal, each frame in the hub
int survivors_pedestal_nearer(const float at[3], double other_d);   // 1: the pedestal takes the press, not the portal or shop that far
int survivors_pedestal_keep_out(float to[3]);   // 1: to was inside the pedestal's keep-out circle and is moved to its edge (x, z)
int survivors_pedestal_reload(uint64_t actor, int64_t now, const char *why);   // survivors_pedestal.c: the Chamber loads again, watched as the pedestal's swap
int survivors_pedestal_near(void);   // the pad's thread: Link within the pedestal's reach (A kept from the game)
int survivors_pedestal_reloaded(Ctx *c, uint64_t actor, int64_t now);   // 1 once: the map change the pedestal asked for is over
const char *survivors_age_word(void);   // "adult" or "child": the current character's, for the hub's !banc
void survivors_level_portals_tick(Ctx *c, int arrived_now, const float portal[3]);   // survivors_level_portals.c: from hub_portal
int survivors_level_portal_nearer(const float at[3], double other_d);   // 1: a level portal takes the press, not the shop that far
int survivors_level_portal_keep_out(float to[3]);   // 1: Link walked into a level portal; to is set to a place in front of it
int survivors_level_portal_picture(MkwVkSurvivors *f);   // 1: f's portal_ fields say where a level portal's save picture is
int survivors_level_portal_near(void);   // the pad's thread: Link within a level portal's reach (A kept from the game)

// survivors_difficulty.c: survivors_difficulty is the run's, latched at its start; set is the Level Select's choice
typedef struct {
    int index;
    const char *name;
    int medallions_for_win;
    double clock_stretch;   // 1: the 10-minute timeline
    double health, count;
    int swarm_step;
} SurvivorsDifficulty;
SurvivorsDifficulty survivors_difficulty(void);
void survivors_difficulty_set(int index);
void survivors_difficulty_latch(void);
int survivors_difficulty_count(int n);   // n times the count, rounded up
void survivors_difficulty_log(void);

// survivors_spawn.c
void oot_spawn_test(Ctx *c, uint64_t actor, int64_t now);
int survivors_create(Ctx *c, const char *name, const float pos[3], float size);
int survivors_create_from(Ctx *c, const char *name, const float pos[3], float size, uint64_t creator, uint64_t handle);
int survivors_create_turned(Ctx *c, const char *name, const float pos[3], float size, float yaw);   // yaw radians about up
int survivors_create_rotated(Ctx *c, const char *name, const float pos[3], float size, const float turn[3]);   // radians x, y, z as a Banc's Rotate

// survivors_camera.c
extern volatile int topdown_field;
extern volatile uint64_t topdown_actor;
void survivors_perks_link_damage(Ctx *c, uint64_t d);   // survivors_perks.c: Revive, before a hit is taken off
extern volatile uint64_t survivors_link_d;   // Link's damage component, from his own damage update (0 not seen)
extern volatile int64_t survivors_swing_at;
extern volatile int32_t survivors_move[2];
extern volatile double topdown_face[2];
extern volatile float survivors_link_pos[3];
int hos_survivors_arena(void);
int survivors_editor_editing(void);   // survivors_editor.c: a level is open to edit, until Play it
void oot_topdown_note(Ctx *c, uint64_t actor, int64_t now);
void oot_build_topdown_view(Ctx *c, uint64_t view, uint64_t out);

// survivors_scroll.c
extern volatile int survivors_tiled_map;   // survivors_camera.c: the map has the repeated floor: 1 scroll_map, 2 + i scfg.tiled[i]
int survivors_tiled_index(const char *map);   // survivors_config.c: what survivors_tiled_map is on this map (0: not tiled)
const char *survivors_map_ground(void);   // survivors_config.c: the current tiled map's ground, prop_seams, prop_kinds, prop_blockers
const char *survivors_map_seams(void);
const char *survivors_map_kinds(void);
const char *survivors_map_blockers(void);
double survivors_map_scroll_tile(void);   // survivors_config.c: the tiled map's own scroll_tile if set, else the shared one
const char *survivors_map_events(void);   // the tiled map's timed gates and chests file ("": none)
int survivors_map_chest_start(void);
int survivors_map_bounded(void);   // 1: the tiled map does not wrap (its scroll_tile 0, or an arena, with a ground table): nothing goes off the table
double survivors_map_arena(void);   // survivors_config.c: the tiled map's arena_half, 0 with none (no ground table, or arena_half 0)
int survivors_arena_box(double *cx, double *cz, double *half);   // survivors_ground.c: 1 with an enclosed level: its middle and half side in metres
int survivors_arena_out(float x, float z, float margin);   // 1: x, z is past the arena's edge less margin metres (0 with no arena)
int survivors_arena_clamp(float pos[3], float margin);   // pos x, z moved inside the arena's edge less margin metres; 1: it was moved
extern volatile double survivors_scrolled[2];
void survivors_scroll_tick(Ctx *c, uint64_t actor, uint64_t components, int64_t now);
void survivors_view_kick(void);   // the map's static objects drawn again from their records within ~0.1 s (else at the game's next look, up to ~5 s)
int survivors_actor_shift(Ctx *c, uint64_t actor, const float by[3]);   // moved as the scroll moves the actors near Link: 0 position only, 1 controller, 2 body

// survivors_props.c
void survivors_props_tick(Ctx *c, uint64_t actor, int64_t now);

// survivors_ground.c
#define SV_GROUND_REACH 3.0f   // metres of height from Link's ground a spawn place may differ (more: on a cliff top or down a drop)
int survivors_ground_at(float x, float z, float *y);   // 0: no table (not the tiled map, or no ground= setting)
int survivors_ground_place(const float link[3], float pos[3], float up);   // pos[1] = its ground + up; 0: out of Link's reach (SV_GROUND_REACH), under a rock, or past the arena's edge (then pos is moved inside it)
int survivors_on_rock(float x, float z);   // 1: a rock wall's raised floor (the .rocks.bin beside the ground table) stands over the ground here
int survivors_clear_of_rock(float pos[3]);   // moves pos x, z to the nearest place within 20 m not under a rock; 0: none
#define SV_WALK_SLOPE 0.7f   // metres of height per metre across that a walking path may climb or drop (not measured from the game)
float *survivors_walk_map(const float from[3], double radius, double cell, int *side);   // walking metres to each cell of a side x side grid centred on from, INFINITY: not reached in radius; NULL: no ground table; free() it

// survivors_move.c
extern volatile int survivors_attacking;
extern volatile int survivors_blocking;   // survivors_ui.c: ZL (the game's shield) held in the arena: no auto-attack
extern volatile int survivors_attack_held;   // survivors_ui.c: ZR (RT) held in the top-down view: the auto-attack swings with no enemy in reach too
extern volatile int64_t survivors_slash_at;
extern volatile int survivors_sword_out;
extern volatile int32_t survivors_aim[2];
int survivors_pose_yaw(uint64_t actor, float *yaw);
void survivors_face_tick(Ctx *c);
void oot_survivors_slide(Ctx *c, uint64_t actor, uint64_t components, int64_t now);
int survivors_cct_speed(Ctx *c, uint64_t controller, int per_second);   // survivors_move.c: from hos_oot_cct_speed; 1 when it set s0

// survivors_xp.c
uint64_t sv_model_worlds(Ctx *c, uint64_t actor, int *bones);   // the actor's model's bone world matrices (0x40 each, 4 columns of float4); 0: not found
void sv_model_bones_written(Ctx *c, uint64_t actor);   // after a write to its bone world matrices: the game makes its bounds again
int sv_bone_sane(Ctx *c, uint64_t m);   // 1: each of the matrix's 3 columns is 0.01 to 50 long

// survivors_swing.c
int sv_plausible(uint64_t a, uint64_t n);
uint64_t sv_guest_call(Ctx *c, uint64_t fn, uint64_t x0, uint64_t x1, uint64_t x2, uint64_t x3);
extern volatile float survivors_reach;
extern volatile float survivors_swing_yaw;
double survivors_swing_phase(void);
int64_t survivors_swing_id(void);
void survivors_swing_cancel(int64_t now, int64_t until, int this_one);   // no hits from this swing (this_one) or one begun before until
void survivors_swing_cancel_end(int64_t now);
int survivors_swing_cancelled(void);
int survivors_swing_landed(void);   // survivors_combat.c: the swing now has hit an enemy
void survivors_slash_tick(Ctx *c);
int survivors_swing_curve(double phase, double *w, double *sweep);
double survivors_blade_angle(double sweep);
void survivors_arm_find(Ctx *c, uint64_t actor);
void survivors_trail_tick(Ctx *c, uint64_t actor, uint64_t components);

// survivors_combat.c
#define SV_FOES 512
#define SV_POPS 64
typedef struct {
    uint64_t d, actor;
    int enemy, scaled, dead, life, max_life, watch;
    float pos[3];
    int64_t seen, hit_at;
    char name[48];
    int expect;   // our own queued damage not yet seen taken off its life
    int base_life;   // the game's own life, before ours
    double scale;    // our life over the game's; 0 not set
    int64_t slash;   // the slash whose own game damage was taken
    int chest;       // a boss or mini-boss: drops a weapon chest when it dies
    int dropped;     // its rupee was dropped (survivors_xp.c): once a death; cleared with the record (a new life, a new actor)
    int tokened;     // its token chance was rolled (survivors_perks.c)
    int boss_died;   // it died with its chest (chest is cleared on that frame): its token is sure
    int64_t stopped_until;   // stunned or frozen: its body held still until then (survivors_perks.c)
} SvFoe;
typedef struct {
    float pos[3];
    int amount;
    int64_t at;
} SvPop;
extern SvFoe sv_foes[SV_FOES];
extern SvPop sv_pops[SV_POPS];
extern SRWLOCK sv_foe_lock;
int sv_actor_name(Ctx *c, uint64_t actor, char out[48]);

// survivors_hud.c
void survivors_hud_tick(Ctx *c, uint64_t view_m);
void survivors_see_through_hud(MkwVkSurvivors *f);   // survivors_see_through.c
void survivors_scroll_finish(Ctx *c);   // survivors_scroll.c: the rest of a scroll asked this frame, after the frame's view
int survivors_ndc(const float pos[3], double up, float out[2]);   // only inside survivors_hud_tick

// survivors_xp.c
extern volatile int survivors_level_ups;   // levels gained and not yet spent on an upgrade
void survivors_xp_tick(Ctx *c, uint64_t actor, int64_t now);
int survivors_xp_hud(MkwVkSurvivors *f, int64_t now);
int survivors_body_shift(Ctx *c, uint64_t actor, const float by[3]);
int survivors_body_velocity(Ctx *c, uint64_t actor, const float v[3]);   // m/s through its Havok body (world 1); 0 no body found

// survivors_combat.c
void survivors_deal(Ctx *c, uint64_t d, int dmg);
void survivors_deal_later(uint64_t d, int dmg);

// survivors_levelup.c
extern volatile int survivors_held;   // 1 while the cards or the pause menu show: game time almost stops (host/nn_vi.c)
void survivors_levelup_tick(Ctx *c, uint64_t actor, int64_t now);
void survivors_levelup_pad(uint64_t *buttons, int32_t stick[4]);
void survivors_ui_note(void);   // survivors_ui.c: the game's HUD and buttons cut down in the arena
int survivors_ui_hearts_max(Ctx *c, int old_most, int life, int most);   // survivors_ui.c: the heart gauge given a new max
void survivors_ui_hearts_tick(Ctx *c, int64_t now);   // survivors_ui.c: a shut PlayerStatus_00 opened in the arena
void survivors_ui_pad(uint64_t *buttons);
int survivors_fog_test_off(int n);   // survivors_ui.c: 1 when fog_test is n or 10
void survivors_fog_dumps(void);   // survivors_camera.c
/* (survivors_ui.c: when roll was last pressed; for ROLL_WINDOW_MS after it Link rolls, no auto-attack, his stick is his own) */
extern volatile int64_t survivors_roll_at;
int survivors_roll_window(int64_t now);
int survivors_roll_wanted(void);   // survivors_ui.c: a roll press waits for the game to roll
int survivors_foe_in_reach(int64_t now);   // survivors_combat.c: a live enemy within the blade's reach (auto-attack swings only then)
int survivors_ui_interact(uint64_t *buttons, int32_t stick[4]);   // survivors_ui.c: the game's A interact, its B roll; the Space key B, X (jump) blocked
extern volatile int64_t survivors_interact_at;   // survivors_ui.c: when interact (A) was last pressed
extern volatile int survivors_chest_near;   // survivors_chests.c: a closed chest within chest_radius: the press opens it
double survivors_item_power(void);
double survivors_blast_cards(void);   // survivors_levelup.c: the bombs, bombchus and Din's Fire damage cards
int survivors_weapon_held(uint64_t actor);   // 1: a launch or a flight of this file's holds the actor (any thread)
int survivors_levelup_hud(MkwVkSurvivors *f, int64_t now);
int survivors_levelup_menu(void);   // 1 while the level-up or chest cards show
int survivors_levelup_held(void);   // the upgrades and weapons Link has, as inv_n counts them
void survivors_levelup_pause(MkwVkSurvivors *f, int pick, int max_life);   // the pause menu's stats, and inv[pick]'s lines (-1 none); max_life: quarters, 0 unknown

// survivors_pause.c: the pause menu in a level's arena (Resume, Return to Chamber); survivors_held is 1 while it shows
extern volatile int survivors_paused;
void survivors_pause_pad(uint64_t *buttons, int32_t stick[4]);   // after survivors_levelup_pad: Plus opens it, takes every button while open
void survivors_pause_hub_open(void);   // survivors_hub.c: the gossip stone pressed: the same menu in the hub (Options, Quit; a Controls tab)
int survivors_pause_hub_shown(void);
int survivors_hub_unlock_take(void);   // survivors_options.c: 1 once after the hub's Unlock All saved: the Chamber loads again
int survivors_pause_tick(Ctx *c, int run_live, int cards, int64_t now);   // Link's update: closes it when the run ends, Link dies or the cards show; 1 while open
int survivors_pause_hud(MkwVkSurvivors *f);   // only inside survivors_hud_tick
void survivors_levelup_chest(int boss);   // a chest opened (boss: a boss's): the cards offer weapons not yet owned
void survivors_levelup_reflect(Ctx *c, uint64_t link);   // the Mirror Shield: enemy shots near Link turned back
int survivors_stick_hud(MkwVkSurvivors *f);   // only inside survivors_hud_tick
int survivors_stick_places(float at[][3], int max, int *fire);   // the sticks' places now; 0: no stick weapon
// survivors_sticks.c: the Deku Sticks as the game's Item_DekuStick actors, after the scroll each frame
void survivors_sticks_tick(Ctx *c, int64_t now);
int survivors_stick_3d_shown(int k);   // 1: stick k drew as a game model last frame (no 2D picture for it)

// survivors_perks.c: the shops' upgrades that are not a number in the settings
void survivors_perks_tick(Ctx *c, uint64_t actor, uint64_t components, int64_t now);
void survivors_perks_hud(MkwVkSurvivors *f, int64_t now);   // only inside survivors_hud_tick
double survivors_spin_every(void);   // seconds between spin attacks
double survivors_spin_wait(int64_t now);   // the spin attack's part of its cooldown still to wait, 1 just spun to 0
void survivors_perks_hit(uint64_t d);   // a hit of ours on this enemy (the Stun chance)
void survivors_stun(uint64_t d, double seconds);   // survivors_perks.c: this enemy's body held still for that long
int survivors_foes_near(const float at[3], double r, int64_t now, uint64_t d[], uint64_t actor[], float pos[][3], int life[], int max);   // live enemies within r on the flat
int survivors_ring_points(float r, float out[MKWVK_SURV_RING][2]);   // only inside survivors_hud_tick: a ring round Link on screen; 0 when a point is off the picture

// survivors_relics.c: the Megaton Hammer, Deku Nuts, Light Arrows, Nayru's Love, Hookshot, Fairy Bow and Ice Arrows weapons (host effects, no actor)
enum { RELIC_HAMMER, RELIC_NUTS, RELIC_ARROWS, RELIC_NAYRU, RELIC_HOOKSHOT, RELIC_BOW };
void survivors_bow_elements(double burn, double slow);   // Fire Arrows' burn share of a hit, Ice Arrows' slow share, for the next bow shots
void survivors_relics_slow(Ctx *c, int hold, int64_t now);   // each frame: Ice Arrows' slowed enemies walk and animate slower
int survivors_relic_use(int relic, double damage, double size, int count, double seconds);   // 0: nothing done (no enemy for an arrow)
void survivors_relics_fx(Ctx *c, uint64_t actor);   // survivors_relics.c: the game's Nayru's Love effect while the shield stands
void survivors_relics_tick(double dt, int hold, int64_t now);   // each frame: Nayru's Love's shield time runs down; it stands while hold
int survivors_shield_back(int drop);   // quarter hearts of a drop of Link's life the shield puts back (0 none)
void survivors_shield_spent(int back);   // those quarter hearts were put back: they come off the shield
void survivors_relics_reset(void);
void survivors_relics_hud(MkwVkSurvivors *f, int64_t now);   // only inside survivors_hud_tick
int survivors_speed_percent(int percent);   // hos_main.c oot_player_speed: Move Speed and Roll Speed
int survivors_roll_take(int64_t now);   // survivors_ui.c: 1 a roll is ready, and it is used
void survivors_roll_state(int *ready, int *most, float *fill);

// survivors_actors.c: the actor keeper. Every actor in the game's slot pool, counted on Link's update; the one way an
// actor is removed; lives and caps for the weapons' actors and the rupees (notes/ghidra/enemy-damage-actors.md "Live actors")
enum { SV_AK_OTHER, SV_AK_LINK, SV_AK_ENEMY, SV_AK_RUPEE, SV_AK_BOMB, SV_AK_SEED, SV_AK_BOOMERANG, SV_AK_FIRE, SV_AK_POT,
       SV_AK_CHEST, SV_AK_HEART, SV_AK_ITEM, SV_AK_KINDS };
void survivors_actors_tick(Ctx *c, uint64_t link, int64_t now);   // the census, the heap scan, the removals' checks, the lives
int survivors_actors_named(Ctx *c, const char *prefix, const float centre[3], float radius, uint64_t out[], int max);
int survivors_actors_people(const float centre[3], float out[][3], int max);   // the enemies, people and animals of the last census nearest centre (x, z), their places now; max 64   // centre NULL: any distance
// the same, only actors first seen at or after since (hos_now_ns time) that no launch took yet; nearest to centre first
int survivors_actors_new(const char *prefix, const float centre[3], float radius, int64_t since, uint64_t out[], int max);
void survivors_actors_own(uint64_t actor);   // a launch took this actor: the keeper looks after it (its lives, the caps)
// our create made this actor here (survivors_spawn.c, rupees): the new one a census finds there is ours (its life, the cap)
void survivors_actors_expect(const char *name, const float pos[3]);
int survivors_actors_owned(int kind);   // SV_AK_*: actors of that kind a launch took, in the last census (any thread)
int survivors_actor_pooled(uint64_t actor);   // 1: one of Link's own item pool (the game's: never taken or removed)
int survivors_actors_total(void);   // every actor in the last census
void survivors_actor_remove(Ctx *c, uint64_t actor, const char *what);   // the game's request 9; checked and asked again until gone
int survivors_actor_leaving(uint64_t actor);   // 1: asked to go and not gone yet (any thread)
int survivors_bomb_fuse_done(uint64_t actor);
int survivors_bomb_blown(Ctx *c, uint64_t actor);
uint32_t survivors_actor_id(uint64_t actor);
void survivors_actors_near_text(const float centre[3], float radius, char *buf, int len);   // survivors_actors.c: the id its slot gives it, 0 when its slot does not name it   // survivors_levelup.c: its Bomb_Blink at its end (frame 300) and its shoot state 0
void survivors_actors_tell(const char *prefix, const float centre[3], int64_t since);   // survivors_actors.c: logs the census' actors of a name   // 1 once for a bomb whose fuse time is up (any thread: its own damage update)
extern volatile int survivors_bombs_live;   // a bomb in the last census

// survivors_chests.c
void survivors_chests_tick(Ctx *c, uint64_t actor, int64_t now);
int survivors_chest_no_open(uint8_t *f, size_t fn);   // a decoded pack's file: 1 when a chest's open action was taken out of it
void survivors_chests_hud(MkwVkSurvivors *f);   // only inside survivors_hud_tick
void survivors_chest_drop(const float pos[3]);   // a boss or mini-boss died here

// survivors_chase.c
int survivors_chase_unpacked(uint8_t *b, size_t n, uint32_t nfiles);   // an enemy's decoded pack: 1 when changed
void survivors_chase_hud(void);   // only inside survivors_hud_tick
void survivors_chase_tick(Ctx *c, uint64_t actor, int64_t now);

// survivors_waves.c
int survivors_boss_room(void);   // 1 in a boss room reached by the 10:00 portal: its own boss only
int survivors_portal_loading(void);   // survivors_waves.c: Link took the 10:00 portal and the boss room is not seen yet (30 s at most)
double survivors_run_seconds(void);   // survivors_waves.c: the run's clock in seconds (-1: no run)
int survivors_zone_is(const char *id);   // survivors_waves.c: 1 when the run now is in that zone ("forest", "field", ...)
int survivors_boss_room_hud(void);   // -1 not in a boss room; 0 its intro not over (no XP bar, no hearts); 1 over (both again)
float survivors_boss_room_floor(void);   // a boss room's floor height (the roof is cut room_cut above it); NAN: not in one
void survivors_waves_tick(Ctx *c, uint64_t actor, uint64_t components, int64_t now);
extern volatile int survivors_keep_heading;   // survivors_camera.c: 1 the top-down heading is kept through the next map change
int survivors_wave_life(const char *name, int base, int *boss);   // the run's life for this enemy now; 0: not in the table. *boss 1: a boss or mini-boss

// survivors_death.c
extern volatile int survivors_run_gen;   // one more at each run started again (a Continue after Link died)
void survivors_death_tick(Ctx *c, uint64_t actor, uint64_t components, int64_t now);

// survivors_loot.c
void survivors_loot_tick(Ctx *c, uint64_t actor, int64_t now);
void survivors_loot_ours(const char *name, const float pos[3]);   // before our own create of a drop item: that actor is not removed as the game's
int survivors_drops_pack(const uint8_t *b, size_t n, uint32_t nfiles);   // 1: an enemy's, a pot's or a box's decoded pack, whose drops are to go
void survivors_loot_token(Ctx *c, const float at[3], const char *from);   // a Gold Skulltula token at this place, as ours
int survivors_drops_empty(const uint8_t *b, size_t n, uint32_t i, uint32_t nfiles, uint8_t *f, size_t fn);   // file i of it: 1 when changed

// survivors_levels.c
int survivors_level_again(void);   // the level's save copied again over the run's, as at its start

int survivors_level_portal_tune(const char *level, const char *v);   // survivors_level_portals.c: "x,z,size,yaw degrees,up" for one level id; 0: not taken

// survivors_stats.c
void survivors_stats_send(void);
void survivors_stats_begin(int level, int difficulty);   // level -1: the hub, no run counted
void survivors_stats_again(void);
void survivors_stats_end(int won);
void survivors_stats_tick(void);

extern volatile int survivors_shots_live;
extern volatile float survivors_attack_yaw;   // radians, atan2(x, z): the aim, else Link's facing, each frame
extern volatile float survivors_throw_turn;   // degrees the game camera is turned for a boomerang's throw
extern volatile int survivors_throw_on;   // 1: the camera is held turned
extern volatile double survivors_game_face[2];   // the game camera's level facing now (x, z)
extern volatile int64_t survivors_game_face_at;
extern volatile int survivors_third_person;   // survivors_camera.c: 1 the game's own camera and controls, the run going on (R3: survivors_move.c)
extern volatile int survivors_view_gen;   // one more at each switch of view: the held yaw and the top-down heading are taken again
extern volatile int32_t survivors_turn_stick;   // the right stick's x in the top-down view while R is held: it turns the camera
int hos_survivors_topdown(void);   // the arena, seen from the top-down camera (not the third-person view)
double survivors_camera_height(void);   // camera_height, or hub_camera_height in the hub
double survivors_camera_back(void);     // camera_back, or hub_camera_back in the hub

// survivors_options.c: the pause menu's Settings and Debug tabs
enum { SURVIVORS_TAB_PAUSE, SURVIVORS_TAB_SETTINGS, SURVIVORS_TAB_DEBUG, SURVIVORS_TABS, SURVIVORS_TAB_CONTROLS = SURVIVORS_TABS, SURVIVORS_HUB_TABS,
       SURVIVORS_TAB_CHEATS = SURVIVORS_TABS };   // CONTROLS: the hub's stone menu only; CHEATS: a level's only
extern volatile int survivors_auto_attack, survivors_auto_aim, survivors_god;
int survivors_options_rows(int tab);
void survivors_options_press(int tab, int row, int dir);   // dir 0: A; -1, 1: left, right
void survivors_options_text(int tab, int row, char *label, size_t ln, char *value, size_t vn);
void survivors_options_tick(Ctx *c, int64_t now);
void survivors_chest_spawn(const float pos[3]);   // survivors_chests.c
int survivors_events_start(float xz[2]);   // survivors_chests.c: 1 and the map's start x, z when its events file has a start line
void survivors_xp_level_up(int64_t now);   // survivors_xp.c
int survivors_xp_level(void);   // survivors_xp.c
void survivors_pause_restart_ask(void);   // survivors_pause.c: the pause menu's Restart, done at its next tick
// survivors_end.c: the run's end screen (a win or a death): stats, then Retry, Return to Chamber, Quit Game
void survivors_end_reset(void);
void survivors_end_kill(const char *name);
void survivors_end_hurt(int quarters);
void survivors_run_end_won(int64_t now);
void survivors_end_died(int64_t now);
void survivors_end_close(const char *why);
int survivors_end_shown(void);
void survivors_end_pad(uint64_t *buttons, int32_t stick[4]);
int survivors_end_hud(MkwVkSurvivors *f);
extern volatile int survivors_din_full;   // survivors_levelup.c: Din's Second Wave owned, the field grows to its full ring
void survivors_props_test_boxes(int n);   // survivors_props.c
void survivors_waves_skip(int seconds);   // survivors_waves.c
void survivors_waves_boss_now(void);
int survivors_upgrade_n(void);   // survivors_levelup.c
const char *survivors_upgrade_name(int u);
void survivors_levelup_debug_pad(int dx, int dy, int step);   // the Cheats tab: dx, dy move the cursor on its grid; step +1 (A) or -1 (X) the card chosen
void survivors_levelup_debug_hud(MkwVkSurvivors *f, int64_t now);   // the Cheats tab's cards: each weapon, its stat cards, then the other cards

// survivors_tutorial.c: the tutorial in the Chamber (the first visit, or the stone's Tutorial)
enum { SV_TUT_AUTO = 1, SV_TUT_XP = 2 };
int survivors_tutorial_on(void);
int survivors_tutorial_lets(unsigned what);   // SV_TUT_*: 1 the tutorial runs and has reached the step that turns it on
int survivors_tutorial_holds(void);   // 1: a tutorial box waits for a press, game time held
int survivors_tutorial_life(void);   // an enemy's life in the tutorial
void survivors_tutorial_link_state(const char *st);
void survivors_tutorial_menu(void);   // the stone menu's Tutorial or Skip Tutorial
int survivors_tutorial_room(Ctx *c, uint64_t actor, int64_t now, int arrived_now);   // survivors_hub.c hub_portal: 1 the tutorial holds the Chamber
void survivors_tutorial_pad(uint64_t *buttons, int32_t stick[4]);
void survivors_tutorial_hud(MkwVkSurvivors *f, int64_t now);
int survivors_tutorial_portal_near(void);   // 1: Link at the tutorial's portal
const char *survivors_hub_interact(void);   // survivors_hub.c: "Menu" at the stone, "Choose level" at the portal, NULL away
void survivors_interact_hud(MkwVkSurvivors *f);   // survivors_interact.c: the interaction prompt
void survivors_level_portals_forget(void);
void survivors_options_save(void);   // survivors_options.c: Auto Attack, Auto Aim and the debug rows, to survivors_debug.ini

#endif
