#include "survivors.h"

volatile int topdown_field;
volatile int survivors_tiled_map;
/* ((Survivors) The arena's camera: on every map the gameplay view looks down on Link from above, the eye camera_height
   metres over his feet and camera_back towards the screen's bottom, along the game's own camera's facing (held still in the
   arena: oot_survivors_camera). Only the view matrix the free camera writes is changed (view + 8): the game's camera, its
   culling and its controls are its own. On while Link was updated in the last 0.3 s on any map
   (oot_topdown_note, from his update) and the settings' camera is 1 */
volatile uint64_t topdown_actor;
static volatile int64_t topdown_seen;
volatile int64_t survivors_swing_at;   /* (when the auto-attack last asked for a swing: hos_survivors_pad) */
volatile int32_t survivors_move[2];    /* (the player's own left stick, before the swing's turn: hos_survivors_pad) */
volatile double topdown_face[2] = {0, -1};   /* (the game's camera's level facing, x and z: oot_build_topdown_view) */
static volatile double topdown_zoom = 1.0;
volatile float survivors_link_pos[3];   /* (Link's feet, from his update: the swing's hits) */    /* (the + and - keys: oot_build_topdown_view) */
/* host/mouse_native.c and nn_hid.c: the arena's camera and controls are on now (Link on any map, updated in the last
   0.3 s, the settings' camera on) */
int hos_survivors_arena(void) {
    return scfg.camera && topdown_field && topdown_actor && hos_now_ns() - topdown_seen < 300000000LL;
}

/* ((Survivors) host/mouse_native.c, the player camera's update (the game's thread, before it reads its input): in the arena
   its yaw is held where it was when Link came into the field, every frame, so neither the right stick nor its following
   turns it: the top-down view stays still and follows Link. 1: held (the mouse look leaves it alone) */
volatile float survivors_throw_turn;
volatile float survivors_attack_yaw;
volatile int survivors_throw_on;
volatile double survivors_game_face[2];
volatile int64_t survivors_game_face_at;
volatile int survivors_third_person;
volatile int survivors_view_gen;
volatile int32_t survivors_turn_stick;
static volatile double survivors_turned;   // degrees, all told: the right stick's turns of the held yaw
int hos_survivors_topdown(void) {
    return hos_survivors_arena() && !survivors_third_person;
}
double survivors_camera_height(void) { return survivors_hub_live ? scfg.hub_camera_height : scfg.camera_height; }
double survivors_camera_back(void) { return survivors_hub_live ? scfg.hub_camera_back : scfg.camera_back; }
static void sv_hold_pitch(uint64_t cam, uint32_t state, int gen) {
    static int pitch_gen = -1, said_lockon;
    float pitch, limits[2];   // degrees, down positive (host/mouse_native.c)
    memcpy(&pitch, A64_PTR(cam + 0x18c), sizeof pitch);
    memcpy(limits, A64_PTR(cam + 0x178), sizeof limits);
    float want = (float)(atan2(survivors_camera_height(), survivors_camera_back()) * 180 / 3.14159265358979);
    if (want > limits[1] - 1) want = limits[1] - 1;
    if (want < limits[0] + 1) want = limits[0] + 1;
    if (state == 6 ? !said_lockon++ : pitch_gen != gen) {
        hos_log("survivors: game camera pitch held at %.1f deg (was %.1f, limits %.0f to %.0f, state %u)", want, pitch, limits[0], limits[1], state);
    }
    if (state != 6) pitch_gen = gen;
    memcpy(A64_PTR(cam + 0x18c), &want, sizeof want);
}
static volatile uint64_t sv_trace_cam;
static volatile int sv_cam_calls, sv_hold_held, sv_hold_settled;
static volatile double sv_game_eye_dy, sv_hold_off_dy;
static volatile uint32_t sv_trace_state;
extern volatile int64_t hos_present_count;
static volatile uint32_t sv_volume_now = 0xffffffff;
static volatile int sv_volume_calls;
static char sv_env_handle[200];
// main+0x265a074 (nx2/oot_patches.py patch_volume_kind): w8 is the camera ELink property "2dVolume kind"
void hos_sv_volume_kind(Ctx *c) {
    sv_volume_now = (uint32_t)c->x[8];
    sv_volume_calls++;
    {   // x19 is the camera effect control (main+0x2658f80); FieldEnvEffect's handle at +0x20: table index, slot, serial
        const uint64_t me = c->x[19];
        const int idx = (int8_t)recomp_load8(c, me + 0x20), slot = (int16_t)recomp_load16(c, me + 0x22);
        const uint32_t serial = (uint32_t)recomp_load32(c, me + 0x24);
        uint64_t entry = 0;
        const uint64_t strides = recomp_load64(c, 0x84c9e268ULL), bases = recomp_load64(c, 0x84c9e260ULL);
        if (slot != -1 && idx >= 0 && idx < 8 && strides && bases)
            entry = recomp_load64(c, strides + 8 * (uint64_t)idx) * (uint64_t)slot + recomp_load64(c, bases + 8 * (uint64_t)idx);
        snprintf(sv_env_handle, sizeof sv_env_handle, "env handle %d/%d/%u %s%s, words %08x %08x %08x %08x %08x %08x", idx, slot, serial,
                 !entry ? "none" : (uint32_t)recomp_load32(c, entry + 0x20) == serial ? "valid" : "stale", "",
                 entry ? (unsigned)recomp_load32(c, entry + 0x10) : 0, entry ? (unsigned)recomp_load32(c, entry + 0x14) : 0,
                 entry ? (unsigned)recomp_load32(c, entry + 0x18) : 0, entry ? (unsigned)recomp_load32(c, entry + 0x1c) : 0,
                 entry ? (unsigned)recomp_load32(c, entry + 0x28) : 0, entry ? (unsigned)recomp_load32(c, entry + 0x2c) : 0);
    }
    {   // TRIFORCE_SURVIVORS_SCROLL_FOG=1: where the camera's effect control is in the updates round a scroll
        static int on = -1, left, ring_n;
        static double seen[2];
        static char ring[3][160];
        if (on < 0) on = getenv("TRIFORCE_SURVIVORS_SCROLL_FOG") != NULL;
        const uint64_t me = c->x[19];
        if (on && hos_survivors_arena() && sv_plausible(me + 0x48, 12)) {
            char line[160];
            const int hi = (int8_t)recomp_load8(c, me + 0x20), hs = (int16_t)recomp_load16(c, me + 0x22);
            const uint64_t st = recomp_load64(c, 0x84c9e268ULL), bs = recomp_load64(c, 0x84c9e260ULL);
            const uint64_t en = hs != -1 && hi >= 0 && hi < 8 && st && bs ? recomp_load64(c, st + 8 * (uint64_t)hi) * (uint64_t)hs + recomp_load64(c, bs + 8 * (uint64_t)hi) : 0;
            snprintf(line, sizeof line, "present %lld, effect at %.1f %.1f %.1f, Link %.1f %.1f, entry matrix x %.1f / %.1f", (long long)hos_present_count,
                     oot_load_float(c, me + 0x48), oot_load_float(c, me + 0x4c), oot_load_float(c, me + 0x50), survivors_link_pos[0], survivors_link_pos[2],
                     en ? oot_load_float(c, en + 0xec) : 0, en ? oot_load_float(c, en + 0x104) : 0);
            static int watched;
            const char *file = getenv("HOS_WATCH");
            if (en && file && *file && getenv("TRIFORCE_SURVIVORS_FOG_WATCH_ENTRY") && watched++ == 150) {
                char tmp[600];
                snprintf(tmp, sizeof tmp, "%s.tmp", file);
                FILE *f = fopen(tmp, "w");
                if (f) fprintf(f, "%llx\n%llx\n", (unsigned long long)en + 0xec, (unsigned long long)en + 0x104), fclose(f), rename(tmp, file);
                hos_log("survivors: fog entry %llx: data watch asked on +0xec and +0x104", (unsigned long long)en);
            }
            if (seen[0] != survivors_scrolled[0] || seen[1] != survivors_scrolled[1]) {
                seen[0] = survivors_scrolled[0], seen[1] = survivors_scrolled[1], left = 8;
                for (int i = 0; i < ring_n; i++) hos_log("survivors: scroll fog (before): %s", ring[i]);
                ring_n = 0;
            }
            if (left > 0) left--, hos_log("survivors: scroll fog: %s", line);
            else {
                if (ring_n == 3) memmove(ring[0], ring[1], sizeof ring[0] * 2), ring_n = 2;
                memcpy(ring[ring_n++], line, sizeof line);
            }
        }
    }
    if (getenv("TRIFORCE_FOG_TRACE")) {   // the words of the effect's objects that change at a ZL change: zlfog run 8
        enum { R = 6, N = 0x100 };
        static uint32_t was[R][N], now[R][N];
        static uint64_t at[R];
        static int zl = -1, wait;
        const uint64_t me = c->x[19];
        const int idx = (int8_t)recomp_load8(c, me + 0x20), slot = (int16_t)recomp_load16(c, me + 0x22);
        const uint64_t strides = recomp_load64(c, 0x84c9e268ULL), bases = recomp_load64(c, 0x84c9e260ULL);
        uint64_t entry = 0;
        if (slot != -1 && idx >= 0 && idx < 8 && strides && bases)
            entry = recomp_load64(c, strides + 8 * (uint64_t)idx) * (uint64_t)slot + recomp_load64(c, bases + 8 * (uint64_t)idx);
        uint64_t base[R] = {me, entry, entry ? recomp_load64(c, entry + 0x10) : 0, entry ? recomp_load64(c, entry + 0x18) : 0, entry ? recomp_load64(c, entry + 0x28) : 0, sv_trace_cam};
        for (int r = 0; r < R; r++)
            for (int i = 0; i < N; i++) now[r][i] = base[r] ? (uint32_t)recomp_load32(c, base[r] + 4 * (uint64_t)i) : 0;
        const int z = survivors_blocking;
        if (zl != -1 && z != zl) wait = 20;
        if (wait && !--wait) {
            static const char *name[R] = {"control", "entry", "entry+0x10", "entry+0x18", "entry+0x28", "game camera"};
            for (int r = 0; r < R; r++) {
                char line[1000];
                int n = snprintf(line, sizeof line, "survivors: fogdiff ZL %d, %s %llx (was %llx):", z, name[r], (unsigned long long)base[r], (unsigned long long)at[r]), k = 0;
                for (int i = 0; i < N; i++) {
                    if (now[r][i] == was[r][i]) continue;
                    n += snprintf(line + n, sizeof line - n, " +%x %08x>%08x", 4 * i, was[r][i], now[r][i]), k++;
                    if (n > 900) hos_log("%s ...", line), n = snprintf(line, sizeof line, "survivors: fogdiff ZL %d, %s, more:", z, name[r]);
                }
                hos_log("%s%s", line, k ? "" : " none");
            }
        }
        if (!wait) memcpy(was, now, sizeof was), memcpy(at, base, sizeof at);
        zl = z;
    }
    static uint32_t last = 0xffffffff, kept = 0xffffffff;
    static int told;
    const uint32_t game = (uint32_t)c->x[8];
    const int block = survivors_blocking && hos_survivors_topdown() && !survivors_fog_test_off(7);
    if (game != last && told < 40) {
        told++;
        hos_log("survivors: 2dVolume kind %u -> %u (top view %d, blocking %d, kept %d)", last, game, hos_survivors_topdown(),
                survivors_blocking, (int)kept);
    }
    last = game;
    if (!block) {
        kept = game;
        return;
    }
    if (kept != 0xffffffff) c->x[8] = kept;
}
static int sv_gate(Ctx *c) {   // the byte main+0x2658f80 needs at 1: *(*(main+0x4c7e878))+0xb8
    const uint64_t obj = recomp_load64(c, recomp_load64(c, 0x84c9e878ULL));
    return obj ? (int)recomp_load8(c, obj + 0xb8) : -1;
}
// TRIFORCE_FOG_TRACE=1: the camera at each update, from 0.5 s before a ZL change to 1 s after (host/oot_fov.c)
extern volatile int64_t hos_present_count;   // display.c: the game's presents
void survivors_fog_trace(Ctx *c, uint64_t view, uint64_t projection) {
    static int on = -1, ring_n, ring_at, after, was = -1;
    static char ring[40][700];
    if (on < 0) on = getenv("TRIFORCE_FOG_TRACE") != NULL;
    if (!on || !hos_survivors_arena() || !view || !projection) return;
    float fov, v[9];
    memcpy(&fov, c->vreg[0], sizeof fov);
    for (int i = 0; i < 9; i++) v[i] = oot_load_float(c, view + 0x38 + 4 * i);
    char line[700];
    snprintf(line, sizeof line, "survivors: fogtrace %lld ms: ZL %d, near %.3f far %.1f fov %.4f, pos %.2f %.2f %.2f at %.2f %.2f %.2f up %.2f %.2f %.2f, 2dVolume %d",
             (long long)(hos_now_ns() / 1000000), survivors_blocking, oot_load_float(c, projection + 0x98), oot_load_float(c, projection + 0x9c),
             fov, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], (int)sv_volume_now);
    float cam_pitch = 0;
    if (sv_trace_cam) memcpy(&cam_pitch, A64_PTR(sv_trace_cam + 0x18c), sizeof cam_pitch);
    snprintf(line + strlen(line), sizeof line - strlen(line), ", present %lld, state %u pitch %.1f", (long long)hos_present_count, sv_trace_state, cam_pitch);
    snprintf(line + strlen(line), sizeof line - strlen(line), ", camera updates %d, game eye over look-at %.2f (held %.2f), hold %d after up %d",
             sv_cam_calls, sv_game_eye_dy, sv_hold_off_dy, sv_hold_held, sv_hold_settled);
    snprintf(line + strlen(line), sizeof line - strlen(line), ", cards %d paused %d", survivors_levelup_menu(), survivors_paused);
    if (sv_trace_cam) {
        float f[9];
        memcpy(f, A64_PTR(sv_trace_cam + 0x180), sizeof f);
        snprintf(line + strlen(line), sizeof line - strlen(line), ", camera +0x180.. %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f",
                 f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8]);
    }
    snprintf(line + strlen(line), sizeof line - strlen(line), ", calls %d, gate %u, %s", sv_volume_calls,
             sv_gate(c), sv_env_handle);
    if (survivors_blocking != was) {
        if (was >= 0)
            for (int i = 0; i < ring_n; i++) hos_log("%s (before)", ring[(ring_at - ring_n + i + 40) % 40]);
        ring_n = 0;
        after = survivors_blocking ? 400 : 60;
        was = survivors_blocking;
    }
    if (after > 0) {
        after--;
        hos_log("%s", line);
        return;
    }
    snprintf(ring[ring_at], sizeof ring[0], "%s", line);
    ring_at = (ring_at + 1) % 40;
    if (ring_n < 30) ring_n++;
}
// RX_VK_DRAW_STATS=<dir> (gpu/vk/vk_draw.cpp): a frame dump 1 s into each block and 3 s after it, 8 at most; ZL off under 0.3 s is still held
void survivors_fog_dumps(void) {
    static const char *dir;
    static int looked, dumps, held, held_done, free_done = 1;
    static int64_t on_since, off_since, zero_since;
    if (!looked) looked = 1, dir = getenv("RX_VK_DRAW_STATS");
    if (!dir || !*dir || dumps >= 8 || !hos_survivors_topdown()) return;
    const int64_t now = hos_now_ns();
    if (survivors_blocking) {
        if (!held) held = 1, on_since = now, held_done = 0;
        zero_since = 0;
    } else {
        if (!zero_since) zero_since = now;
        if (held && now - zero_since > 300000000LL) held = 0, off_since = zero_since, free_done = 0;
    }
    const int want_held = held && !held_done && now - on_since >= 1000000000LL;
    const int want_free = !held && !free_done && now - off_since >= 3000000000LL;
    if (!want_held && !want_free) return;
    if (want_held) held_done = 1;
    else free_done = 1;
    char path[1024];
    snprintf(path, sizeof path, "%s/draw_stats.now", dir);
    FILE *f = fopen(path, "wb");
    if (f) fclose(f);
    dumps++;
    hos_log("survivors: fog dump %d asked (%s, fog test %d): %s", dumps, want_held ? "ZL held 1 s" : "3 s after ZL let go", scfg.fog_test,
            f ? path : "could not write");
}
int hos_survivors_camera(uint64_t cam, uint32_t state, float *yaw) {
    static uint64_t held_cam;
    static float held_yaw;
    static int64_t last;
    static int gen;
    const int64_t now = hos_now_ns();
    if (!hos_survivors_topdown()) return 0;
    sv_trace_cam = cam, sv_trace_state = state, sv_cam_calls++;
    if (state == 6) sv_hold_pitch(cam, state, gen);
    if (state != 3 && state != 4) return 0;
    const double dt = now - last < 100000000LL ? (now - last) * 1e-9 : 0;
    if (cam != held_cam || now - last > 1000000000LL || gen != survivors_view_gen) held_cam = cam, held_yaw = *yaw, gen = survivors_view_gen;
    last = now;
    {   // a yaw turn of +d turns the view's facing atan2(x, z) by +d degrees (boomerang throw log, 2026-12-04)
        const double turn = -scfg.camera_turn * dt * survivors_turn_stick / 32767.0;
        if (turn != 0) {
            float turned = held_yaw + (float)turn;
            while (turned > 180.0f) turned -= 360.0f;
            while (turned < -180.0f) turned += 360.0f;
            held_yaw = turned;
            survivors_turned += turn;
        }
    }
    *yaw = held_yaw;
    sv_hold_pitch(cam, state, gen);
    if (__atomic_load_n(&survivors_throw_on, __ATOMIC_ACQUIRE)) {   /* (a boomerang's game AI throws along this camera's facing) */
        float turned = held_yaw + survivors_throw_turn;
        while (turned > 180.0f) turned -= 360.0f;
        while (turned < -180.0f) turned += 360.0f;
        *yaw = turned;
    }
    return 1;
}
void oot_topdown_note(Ctx *c, uint64_t actor, int64_t now) {
    static int64_t next_map;
    if (now >= next_map) {   /* (the map twice a second: Sequence_CurrentBanc) */
        char map[80] = "";
        next_map = now + 500000000LL;
        oot_gamedata_string(c, 0x1d6189dau, map, sizeof map);
        const int field = map[0] != 0 && survivors_playing();
        survivors_hub_live = field && survivors_hub_holds(map);   /* (the hub: an arena with no enemies, waves, chests, pots or XP, survivors_hub.c) */
        const int wanted = field;
        enum { EVENT_WAIT_S = 10 };
        static char ready_map[80];
        static int ready;
        static int64_t loaded_at;
        int hos_oot_map_loading(Ctx *c);   /* hos_main.c */
        const uint64_t map_events = oot_singleton(c, OOT_EVENTMGR_SLOT);
        const int loading = hos_oot_map_loading(c), event = map_events && recomp_load64(c, map_events + 104);
        if (!wanted || loading || strcmp(map, ready_map)) ready = 0, loaded_at = 0, snprintf(ready_map, sizeof ready_map, "%s", map);
        if (wanted && !loading && !ready) {
            if (!loaded_at) loaded_at = now;
            const int waited = now - loaded_at > EVENT_WAIT_S * 1000000000LL;
            if (!event || waited) ready = 1;
            if (ready) hos_log("survivors: the map %s is loaded%s: the arena starts", map, event ? ", its arrival event still plays after 10 s" : " and no event plays");
        }
        const int arena = wanted && ready;
        if (arena != topdown_field) hos_log("survivors: %s the arena (%s%s)", arena ? "in" : "out of", map[0] ? map : "no map",
                                            survivors_hub_live ? ", the hub" : "");
        topdown_field = arena;
        survivors_tiled_map = survivors_tiled_index(map);
    }
    topdown_actor = actor, topdown_seen = now;
    for (int i = 0; i < 3; i++) survivors_link_pos[i] = oot_load_float(c, actor + 0x31c + 4 * (uint64_t)i);
    {
        float yaw;   // the aim, else his facing (his rotation +0x328), as the swing takes it
        if (survivors_pose_yaw(actor, &yaw)) survivors_attack_yaw = yaw;
        else survivors_attack_yaw = atan2f(oot_load_float(c, actor + 0x328 + 8), oot_load_float(c, actor + 0x328 + 32));
    }
    {   /* ((Survivors) the arena's hour (the settings' time): set when Link comes into the field, when the settings change, and
           again every time_hold seconds (the game's clock runs on), through the Debug tab's Set time (oot_set_time) */
        static int was_field, gen, lvl_gen, told;
        static int64_t again, asked;
        int hos_sv_editor_on(void);
        extern volatile uint64_t hos_clock_held_at;
        const int minutes = survivors_lvl_time_min(), frozen = survivors_lvl.time_min >= 0 && survivors_lvl.freeze;
        const int64_t hold_ns = (int64_t)(scfg.time_hold_s ? scfg.time_hold_s : 3600) * 1000000000LL;
        if ((!topdown_field || survivors_hub_live) && !hos_sv_editor_on()) was_field = 0, hos_clock_held_at = 0;
        else if (minutes >= 0 && (!was_field || gen != scfg_gen || lvl_gen != survivors_lvl_gen || (!frozen && scfg.time_hold_s && now >= again))) {
            was_field = 1, gen = scfg_gen, lvl_gen = survivors_lvl_gen;
            again = now + hold_ns, asked = now, told = 0;
            hos_clock_held_at = 0;
            oot_set_time_s(c, (unsigned)minutes * 60);
        }
        if (!frozen || !was_field) hos_clock_held_at = 0;
        else if (!hos_clock_held_at) {
            const uint64_t clock = oot_world_clock(c);
            const unsigned have = clock ? (unsigned)recomp_load32(c, clock + 40) : 0, want = (unsigned)minutes * 60;
            const unsigned off = have > want ? have - want : want - have;
            if (clock && (off < 120 || off > 86400 - 120)) {
                hos_clock_held_at = clock + 60;
                hos_log("survivors: time frozen at %02d:%02d (the clock's tick held, %u s)", minutes / 60, minutes % 60, have);
            } else if (!told && now - asked > 1000000000LL) {
                told = 1;
                hos_log("survivors: time not frozen: the clock at world+0x510 says %u s, not %u s", have, want);
            }
        }
    }
    {   /* ((Survivors) Auto-attack: in the arena Link swings his sword by himself, the game's own attack button pressed for
           him every attack_ms (the settings): Y (the game has Tears of the Kingdom's buttons: Jump X, flight_jump.h).
           Not while an event plays (a talk, a cutscene: a press would skip its text); Link not updated (a menu, a load)
           presses nothing */
        static int64_t next;
        const uint64_t events = oot_singleton(c, OOT_EVENTMGR_SLOT);
        /* (only with a live enemy within the blade's reach (survivors_foe_in_reach) or RT held, and not in a roll: a roll press
           cancels the attack (survivors_roll_window); not while ZL holds the shield up (survivors_blocking)) */
        if (scfg.attack && topdown_field && !survivors_held && !survivors_blocking && !survivors_editor_editing() && now >= next && !(events && recomp_load64(c, events + 104)) &&
            !survivors_roll_window(now) && (survivors_attack_held || ((!survivors_hub_live || survivors_tutorial_lets(SV_TUT_AUTO)) && survivors_auto_attack && survivors_foe_in_reach(now)))) {
            next = now + (int64_t)scfg.attack_ms * 1000000LL;
            __atomic_store_n(&survivors_swing_at, now, __ATOMIC_RELEASE);   /* (the pad hook swings: hos_survivors_pad) */
            float yaw;   /* (the host's own swing faces the aim, else his facing: his rotation +0x328) */
            if (survivors_pose_yaw(actor, &yaw)) survivors_swing_yaw = yaw;
            else survivors_swing_yaw = atan2f(oot_load_float(c, actor + 0x328 + 8), oot_load_float(c, actor + 0x328 + 32));
        }
    }
}
volatile int survivors_keep_heading;   // survivors_waves.c, a portal stepped in: the locked heading lives through the load

/* ((Survivors) a boss room's roof cut away: the gameplay camera's near plane is moved past everything higher than room_cut
   above the floor, so the roof and what hangs from it are not drawn from above (they hid the floor, 2026-12-04). The pieces
   test (terrain.md) cannot do it: its pieces are floor cells holding the whole height. For a level plane h below the eye, a
   view pitched down by a with half FOV v, the farthest depth of the plane on screen is h (sin a + cos a / tan(a - v)) (its
   far edge, on the frustum's top plane). The view build works the near out (survivors_room_near); the camera update writes
   it into the projection (survivors_room_near_apply, from host/oot_fov.c's hook): there the game has just stored its own
   near (+0x98, at main+0x4c52e4) and the matrix is built after. A write at the view build did not hold (the update wrote
   its own again: the log said near 10.37, the roof still drawn, 2026-12-04). 0: the game's near */
static volatile float survivors_room_near;
void survivors_room_near_apply(Ctx *c, uint64_t projection) {
    static int told, bad_told;
    const float want = survivors_room_near;
    if (want <= 0 || !projection) return;
    if (recomp_load64(c, projection) != 0x84c18c70ULL) {   // (main+0x4bf8c70, the perspective projection)
        if (!bad_told) bad_told = 1, hos_log("survivors: room cut: the camera's projection is not the perspective one (vtable %llx): no cut", (unsigned long long)recomp_load64(c, projection));
        return;
    }
    const float games = oot_load_float(c, projection + 0x98);
    if (want <= games) return;
    if (!told) told = 1, hos_log("survivors: room cut: near %.2f -> %.2f (far %.1f), at the camera update", games, want, oot_load_float(c, projection + 0x9c));
    uint32_t bits;
    memcpy(&bits, &want, sizeof bits);
    recomp_store32(c, projection + 0x98, bits);
}

// the game camera controller's eye +0xe8 and look-at +0x110 (doubles); one-update overrides eye +0x180, look-at +0x198
void survivors_hold_game_view(Ctx *c, uint64_t controller) {
    static double off[3];
    static int have, held, settled, steady;
    double eye[3], at[3];
    (void)c;
    if (!controller || !hos_survivors_topdown()) return;
    memcpy(eye, A64_PTR(controller + 0xe8), sizeof eye);
    memcpy(at, A64_PTR(controller + 0x110), sizeof at);
    for (int i = 0; i < 3; i++)
        if (!isfinite(eye[i]) || !isfinite(at[i])) return;
    if (survivors_fog_test_off(10)) held = 0;
    sv_game_eye_dy = eye[1] - at[1];
    if (!survivors_blocking || survivors_fog_test_off(10)) {
        const int back = (sv_trace_state == 3 || sv_trace_state == 4) && eye[1] - at[1] >= off[1] - 0.25;
        steady = back ? steady + 1 : 0;
        if (held && steady < 10 && settled < 120) {
            settled++;   // the game camera after ZL up: state 0 for about 12 updates, its eye falling (zlfog cycles3)
        } else {
            if (held) hos_log("survivors: block: game camera kept looking down for %d updates and %d after ZL up, its eye now %.2f %.2f %.2f",
                              held, settled, eye[0], eye[1], eye[2]);
            held = settled = steady = 0;
            sv_hold_held = sv_hold_settled = 0;
            for (int i = 0; i < 3; i++) off[i] = eye[i] - at[i];
            have = off[1] > 0.5;
            return;
        }
    }
    if (!have) return;
    if (survivors_blocking) settled = steady = 0;
    double want[3];
    for (int i = 0; i < 3; i++) want[i] = at[i] + off[i];
    if (!settled && (!held++ || held == 30))
        hos_log("survivors: block: game camera kept looking down: its eye %.2f %.2f %.2f, look-at %.2f %.2f %.2f, eye asked %.2f %.2f %.2f",
                eye[0], eye[1], eye[2], at[0], at[1], at[2], want[0], want[1], want[2]);
    memcpy(A64_PTR(controller + 0x198), at, sizeof at);
    memcpy(A64_PTR(controller + 0x180), want, sizeof want);
    sv_hold_held = held, sv_hold_settled = settled, sv_hold_off_dy = off[1];
}
// host/oot_fov.c hos_oot_fov: near +0x98 and far +0x9c are in the projection now; s0 holds the FOV, radians, full angle
void survivors_block_projection(Ctx *c, uint64_t projection) {
    static float kept[3];
    static int have, told, held_frames;
    if (!projection || recomp_load64(c, projection) != 0x84c18c70ULL) return;
    float now[3] = {oot_load_float(c, projection + 0x98), oot_load_float(c, projection + 0x9c), 0};
    memcpy(&now[2], c->vreg[0], sizeof now[2]);
    if (!survivors_blocking || !hos_survivors_topdown() || survivors_fog_test_off(8)) {
        if (held_frames) hos_log("survivors: block: projection held for %d updates, game's now near %.3f far %.1f fov %.4f", held_frames, now[0], now[1], now[2]);
        held_frames = 0;
        memcpy(kept, now, sizeof kept);
        have = 1;
        return;
    }
    if (!have) return;
    if (told < 30 && (now[0] != kept[0] || now[1] != kept[1] || now[2] != kept[2])) {
        told++;
        hos_log("survivors: block: game's near %.3f far %.1f fov %.4f, held at %.3f %.1f %.4f (update %d)", now[0], now[1], now[2],
                kept[0], kept[1], kept[2], held_frames);
    }
    held_frames++;
    uint32_t bits;
    memcpy(&bits, &kept[0], sizeof bits);
    recomp_store32(c, projection + 0x98, bits);
    memcpy(&bits, &kept[1], sizeof bits);
    recomp_store32(c, projection + 0x9c, bits);
    memcpy(&bits, &kept[2], sizeof bits);
    a64_vset64(c->vreg[0], bits);
}

static double sv_room_half_fov(Ctx *c) {   // (the gameplay projection's vertical half FOV; 0.4 rad when not read)
    const uint64_t singleton = recomp_load64(c, 0x84ca6bc0ULL);
    const uint64_t manager = singleton ? recomp_load64(c, singleton) : 0;
    const uint64_t cameras = manager && recomp_load32(c, manager + 32) ? recomp_load64(c, manager + 40) : 0;
    const uint64_t camera = cameras ? recomp_load64(c, cameras) : 0;
    const uint64_t proj = camera ? recomp_load64(c, camera + 0x80) : 0;
    const double fov = proj && recomp_load64(c, proj) == 0x84c18c70ULL ? oot_load_float(c, proj + 0xa0) : 0;
    return fov > 0.1 && fov < 3.0 ? fov / 2 : 0.4;
}

void oot_build_topdown_view(Ctx *c, uint64_t view, uint64_t out) {
    {   /* ((Survivors) + and - (main keys or the number pad) zoom while held, the game's window in front; the lengths are
           logged when a key is let go, for the settings' camera_height and camera_back */
        static int64_t last;
        static int zooming;
        const int64_t now = hos_now_ns();
        const double dt = last && now - last < 100000000LL ? (now - last) * 1e-9 : 0;
        last = now;
        DWORD foreground = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &foreground);
        int dir = 0;
        if (foreground == GetCurrentProcessId()) {
            dir += (GetAsyncKeyState(VK_OEM_MINUS) < 0 || GetAsyncKeyState(VK_SUBTRACT) < 0);   /* (- : out) */
            dir -= (GetAsyncKeyState(VK_OEM_PLUS) < 0 || GetAsyncKeyState(VK_ADD) < 0);         /* (+ : in) */
        }
        if (dir) {
            double z = topdown_zoom * exp(dir * 0.9 * dt);
            topdown_zoom = z < 0.25 ? 0.25 : z > 5 ? 5 : z;
            zooming = 1;
        } else if (zooming) {
            zooming = 0;
            hos_log("survivors: camera zoom %.2f: %s=%.1f %s=%.1f", topdown_zoom,
                    survivors_hub_live ? "hub_camera_height" : "camera_height", survivors_camera_height() * topdown_zoom,
                    survivors_hub_live ? "hub_camera_back" : "camera_back", survivors_camera_back() * topdown_zoom);
        }
    }
    double height = survivors_camera_height() * topdown_zoom, back = survivors_camera_back() * topdown_zoom;
    const uint64_t actor = topdown_actor;
    if (!scfg.camera || !topdown_field || !actor || hos_now_ns() - topdown_seen > 300000000LL) {
        survivors_room_near = 0;
        return;
    }
    /* The heading is locked: taken once (camera_yaw, or the game's camera's level facing when Link comes into the field, or
       after the view went unbuilt for a second) and kept, so the view never turns with the game's camera (it trails Link and
       turns as he strafes and swings: the whole world wobbled, 2026-11-30). The followed point eases to his feet over
       camera_smooth ms (his swing-time steps would jolt it), snapping when he is far (a teleport, a load) */
    static int64_t built;
    static int locked, yaw_gen;
    static double fx = 0, fz = -1, follow[3];
    const int64_t now = hos_now_ns();
    const double dt = built && now - built < 1000000000LL ? (now - built) * 1e-9 : 0;
    built = now;
    if (yaw_gen != scfg_gen) locked = 0;
    else if (!dt) {   // (the view unbuilt a second or more: a new heading, unless a portal's map change asked to keep it)
        if (__atomic_exchange_n(&survivors_keep_heading, 0, __ATOMIC_ACQ_REL)) hos_log("survivors: camera heading kept through the map change");
        else locked = 0;
    }
    static int view_gen;
    if (view_gen != survivors_view_gen) view_gen = survivors_view_gen, locked = 0;
    {   /* (an event playing (EventMgr +104) in a boss room: the game's own camera, so its cutscene shows (a boss's intro,
           2026-12-04, played unseen behind the top-down view). The heading stays locked: the view comes back as it was when the event ends) */
        static int was_event, was_shown;
        const uint64_t events = oot_singleton(c, OOT_EVENTMGR_SLOT);
        const int event = events && recomp_load64(c, events + 104) != 0;
        const int shown = event && survivors_boss_room();
        if (shown != was_shown) hos_log("survivors: camera %s", shown ? "the game's while an event plays" : "top-down again, the event over");
        if (was_event && !event) {   /* (the HUD's panes made again, so survivors_ui.c hides the ones the event brought back) */
            extern volatile uint32_t hos_wide_ui_force;
            hos_wide_ui_force = 3;
        }
        was_event = event, was_shown = shown;
        if (shown) {
            survivors_room_near = 0;   // (the cutscene's camera with the game's near)
            return;
        }
    }
    double feet[3];
    for (int i = 0; i < 3; i++) feet[i] = oot_load_float(c, actor + 0x31c + 4 * (uint64_t)i);
    {   /* (the game camera's own facing now: a boomerang's throw follows it) */
        double ge[3], gt[3];
        memcpy(ge, A64_PTR(view + 96), sizeof ge);
        memcpy(gt, A64_PTR(view + 120), sizeof gt);
        const double gx = gt[0] - ge[0], gz = gt[2] - ge[2], gn = hypot(gx, gz);
        if (gn > 1e-4) survivors_game_face[0] = gx / gn, survivors_game_face[1] = gz / gn, survivors_game_face_at = now;
        if (survivors_third_person) {
            survivors_room_near = 0;
            if (gn > 1e-4) topdown_face[0] = gx / gn, topdown_face[1] = gz / gn;
            return;
        }
    }
    static double turned_seen;
    const double turned_now = survivors_turned;
    if (!locked) {
        locked = 1, yaw_gen = scfg_gen;
        if (scfg.camera_yaw >= 0) {
            fx = sin(scfg.camera_yaw * 3.14159265358979 / 180), fz = cos(scfg.camera_yaw * 3.14159265358979 / 180);
        } else {
            double game_eye[3], game_target[3];
            memcpy(game_eye, A64_PTR(view + 96), sizeof game_eye);
            memcpy(game_target, A64_PTR(view + 120), sizeof game_target);
            fx = game_target[0] - game_eye[0], fz = game_target[2] - game_eye[2];
            const double fn = hypot(fx, fz);
            if (fn > 1e-4) fx /= fn, fz /= fn;
            else fx = 0, fz = -1;
        }
        hos_log("survivors: camera heading locked at %.0f deg", atan2(fx, fz) * 180 / 3.14159265358979);
        turned_seen = turned_now;
    } else if (turned_now != turned_seen) {
        const double d = (turned_now - turned_seen) * 3.14159265358979 / 180, s = sin(d), co = cos(d);
        const double x = fx * co + fz * s, z = fz * co - fx * s;
        turned_seen = turned_now;
        fx = x, fz = z;
    }
    topdown_face[0] = fx, topdown_face[1] = fz;
    static double scrolled[2], last_by[2];
    static int64_t scroll_at;
    static int scroll_count, scroll_frames;
    if (survivors_scrolled[0] != scrolled[0] || survivors_scrolled[1] != scrolled[1]) {
        last_by[0] = survivors_scrolled[0] - scrolled[0], last_by[1] = survivors_scrolled[1] - scrolled[1];
        scroll_at = now, scroll_frames = scroll_count++ < 8 ? 20 : 0;
    }
    follow[0] += survivors_scrolled[0] - scrolled[0], follow[2] += survivors_scrolled[1] - scrolled[1];
    scrolled[0] = survivors_scrolled[0], scrolled[1] = survivors_scrolled[1];
    const double raw[3] = {feet[0], feet[1], feet[2]};
    const int behind = now - scroll_at < 500000000LL && fabs(feet[0] + last_by[0] - follow[0]) < 5 && fabs(feet[2] + last_by[1] - follow[2]) < 5 &&
                       (last_by[0] != 0 || last_by[1] != 0);   // (Link's actor still at his place before the scroll)
    static int hold = -1;
    if (hold < 0) hold = getenv("TRIFORCE_SURVIVORS_SCROLL_NO_HOLD") == NULL;
    if (behind && hold) feet[0] += last_by[0], feet[2] += last_by[1];
    const double gap = sqrt((feet[0] - follow[0]) * (feet[0] - follow[0]) + (feet[1] - follow[1]) * (feet[1] - follow[1]) +
                            (feet[2] - follow[2]) * (feet[2] - follow[2]));
    if (scroll_frames > 0) {
        scroll_frames--;
        hos_log("survivors: scroll view %d.%02d +%.1f ms: Link's actor %.1f %.1f, follow %.1f %.1f%s%s", scroll_count, 19 - scroll_frames,
                (now - scroll_at) / 1e6, raw[0], raw[2], follow[0], follow[2], behind ? ", BEHIND by one scroll" : "", behind && hold ? " (held)" : "");
    }
    if (!dt || !scfg.camera_smooth_ms || gap > 10) {
        memcpy(follow, feet, sizeof follow);
    } else {
        const double tau = scfg.camera_smooth_ms * 1e-3;
        const double k = 1 - exp(-dt / tau), ky = 1 - exp(-dt / (tau * 2));   /* (up and down slower: hops and slopes) */
        follow[0] += (feet[0] - follow[0]) * k, follow[2] += (feet[2] - follow[2]) * k, follow[1] += (feet[1] - follow[1]) * ky;
    }
    memcpy(feet, follow, sizeof feet);
    const double eye[3] = {feet[0] - fx * back, feet[1] + height, feet[2] - fz * back};
    {   /* ((Survivors) a boss room's roof cut away (survivors_room_near_apply): the near plane just past the level room_cut above its floor,
           and never past 3 m short of Link's feet */
        const double floor_y = survivors_boss_room_floor();
        double want = 0;
        if (!isnan(floor_y) && scfg.room_cut > 0) {
            const double h = eye[1] - (floor_y + scfg.room_cut), a = atan2(height, back);
            const double v = sv_room_half_fov(c), av = a - v;
            if (h > 0) {
                want = h * (sin(a) + (av > 0.05 ? cos(a) / tan(av) : cos(a) / tan(0.05))) + 0.3;
                const double feet_depth = sqrt(height * height + back * back) - 3;
                if (want > feet_depth) want = feet_depth;
            }
        }
        survivors_room_near = (float)want;
    }
    double bk[3] = {eye[0] - feet[0], eye[1] - feet[1], eye[2] - feet[2]};   /* (the view's back axis: target to eye) */
    const double bn = sqrt(bk[0] * bk[0] + bk[1] * bk[1] + bk[2] * bk[2]);
    for (int i = 0; i < 3; i++) bk[i] /= bn;
    double rt[3] = {bk[2], 0, -bk[0]};   /* (world up x back) */
    const double rn = hypot(rt[0], rt[2]);
    rt[0] /= rn, rt[2] /= rn;
    const double up[3] = {bk[1] * rt[2] - bk[2] * rt[1], bk[2] * rt[0] - bk[0] * rt[2], bk[0] * rt[1] - bk[1] * rt[0]};
    const double *axes[3] = {rt, up, bk};
    for (int row = 0; row < 3; row++) {
        const double *axis = axes[row];
        const float values[4] = {(float)axis[0], (float)axis[1], (float)axis[2],
            (float)-(axis[0] * eye[0] + axis[1] * eye[1] + axis[2] * eye[2])};
        for (int col = 0; col < 4; col++) {
            uint32_t bits;
            memcpy(&bits, &values[col], sizeof bits);
            recomp_store32(c, out + (row * 4 + col) * 4, bits);
        }
    }
}
