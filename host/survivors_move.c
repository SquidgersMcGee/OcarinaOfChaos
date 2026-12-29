#include "survivors.h"

/* ((Survivors) Link's state as the game names it (component 107's name at +0x244: "Wait", "Run", "Cut..."; the VR branch's
   oot_link_state_at), read from his update each frame (oot_survivors_slide). survivors_attacking: the state is a sword
   attack's ("Cut...", "Charge...", the game's own names) */
volatile int survivors_attacking;
volatile int survivors_in_slash;   // Link's state is a CutS slash (survivors_slash_at is its start)
volatile int survivors_link_rolling;
static volatile int survivors_roll_cancelable;   // a CutS slash or a Charge state: the game's own roll test is off in most of it
volatile int64_t survivors_slash_at;   // when the game's own slash (a CutS state) last began
volatile int survivors_sword_out = 1;   /* (the upper body's weapon state "CommonUpper": oot_survivors_slide) */
static int survivors_attack_state(const char *st) {
    return !strncmp(st, "Cut", 3) || !strncmp(st, "Charge", 6) || strstr(st, "Attack") != NULL;
}
/* ((Survivors) nn_hid.c, at each read of the controller, before the game gets it (any of the game's threads): in the arena R3
   switches the view; in the top-down view the right stick aims the swings (survivors_topdown_aim), and with R held (RB, R1)
   it turns the camera instead (survivors_turn_stick); the auto-attack's swing
   presses the attack (Y: y_bit) for SWING_HOLD_MS. Twin-stick: the game turns an attack to the left stick it reads, and
   stops him for it, so while the right stick aims and Link attacks (his state: survivors_attacking, or the press not yet
   taken) the game is given a centred left stick: the swing keeps the facing the aim holds (survivors_face_tick), and the
   host moves him along the player's own stick (oot_survivors_slide). Otherwise the left stick is the game's as it is */
enum { SWING_HOLD_MS = 80, MOUSE_HOLD_MS = 1000, TURN_DEAD = 7000, AIM_DEAD = 9000, BTN_RS = 5, BTN_R = 7 };   // nn_hid.c's B_RS, B_R

// x and z from Link to the nearest live enemy within survivors_foe_in_reach's reach; 0: none
static int survivors_foe_way(int64_t now, double *x, double *z) {
    const double reach = (survivors_reach > 0.3f ? survivors_reach : scfg.swing_range) + 0.75;
    double best = reach * reach;
    int found = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES; i++) {
        const SvFoe *e = &sv_foes[i];
        if (!e->d || !e->enemy || e->dead || now - e->seen > 300000000LL || fabs(e->pos[1] - survivors_link_pos[1]) > 2.5) continue;
        const double dx = e->pos[0] - survivors_link_pos[0], dz = e->pos[2] - survivors_link_pos[2], d2 = dx * dx + dz * dz;
        if (d2 <= best) best = d2, *x = dx, *z = dz, found = 1;
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    return found;
}

static void survivors_view_switch(uint64_t *buttons, int64_t now) {
    static volatile int held;
    static volatile int64_t switched;
    const int down = (int)(*buttons >> BTN_RS & 1);
    *buttons &= ~(1ULL << BTN_RS);
    if (__atomic_exchange_n(&held, down, __ATOMIC_ACQ_REL) || !down || now - switched < 300000000LL) return;
    switched = now;
    if (!survivors_third_person) {   // the mouse's motion piled up untaken in the top-down view: not a turn of the game's camera
        int hos_mouse_take(int32_t *dx, int32_t *dy);
        int32_t dx, dy;
        hos_mouse_take(&dx, &dy);
    }
    survivors_third_person = !survivors_third_person;
    __atomic_fetch_add(&survivors_view_gen, 1, __ATOMIC_ACQ_REL);
    hos_log("survivors: view %s", survivors_third_person ? "third person (the game's camera and controls)" : "top-down");
}

/* the top-down view's aim: the right stick (rx, ry: 0 while R turns the camera) past AIM_DEAD, else the mouse just moved,
   else the nearest enemy on screen, else the mouse */
static int mouse_way_ok;
static int32_t mouse_way[2];   // the cursor's way from Link, as survivors_aim
static void survivors_topdown_aim(int32_t rx, int32_t ry) {
    int hos_mouse_cursor(int *x, int *y, int *w, int *h);
    extern volatile float survivors_target[3];   // survivors_hud.c: the nearest enemy on screen
    extern volatile int64_t survivors_target_at;
    static int mouse_aims, had_cursor, last_x, last_y;
    static int64_t mouse_moved_at;
    const int64_t at_ns = hos_now_ns();
    int mx, my, mw, mh;
    const int cursor = hos_mouse_cursor(&mx, &my, &mw, &mh);
    const int stick_aims = (int64_t)rx * rx + (int64_t)ry * ry > (int64_t)AIM_DEAD * AIM_DEAD;
    if (!cursor || stick_aims) mouse_aims = 0;
    else if (had_cursor && abs(mx - last_x) + abs(my - last_y) > 2) mouse_aims = 1, mouse_moved_at = at_ns;
    had_cursor = cursor, last_x = mx, last_y = my;
    const int enemy = at_ns - survivors_target_at < 300000000LL;
    const int mouse_fresh = mouse_aims && at_ns - mouse_moved_at < (int64_t)MOUSE_HOLD_MS * 1000000LL;
    const double tx = survivors_target[0] - survivors_link_pos[0], tz = survivors_target[2] - survivors_link_pos[2];
    mouse_way_ok = 0;
    if (mouse_aims) {
        const double h = survivors_camera_height(), b = survivors_camera_back();
        const double ax = mx, ay = -my * sqrt(h * h + b * b) / h;
        const double n = sqrt(ax * ax + ay * ay);
        if (n > mh * 0.02) mouse_way_ok = 1, mouse_way[0] = (int32_t)(ax / n * 32767), mouse_way[1] = (int32_t)(ay / n * 32767);
    }
    if (stick_aims) {   // (up on the stick is the camera's forward, topdown_face; right its right)
        static int said;
        if (!said++) hos_log("survivors: the right stick aims (%ld %ld)", (long)rx, (long)ry);
        survivors_aim[0] = rx, survivors_aim[1] = ry;
    } else if (survivors_auto_aim && !mouse_fresh && enemy && tx * tx + tz * tz > 0.01) {
        static int said;
        if (!said++) hos_log("survivors: auto-aim at the nearest enemy on screen (%.1f m)", sqrt(tx * tx + tz * tz));
        const double fx = topdown_face[0], fz = topdown_face[1];
        const double ay = tx * fx + tz * fz, ax = -tx * fz + tz * fx, n = sqrt(ax * ax + ay * ay);
        survivors_aim[0] = (int32_t)(ax / n * 32767), survivors_aim[1] = (int32_t)(ay / n * 32767);
    } else if (mouse_aims) {
        if (mouse_way_ok) {
            static int said;
            if (!said++) hos_log("survivors: the mouse aims (cursor %d %d in %dx%d)", mx, my, mw, mh);
            survivors_aim[0] = mouse_way[0], survivors_aim[1] = mouse_way[1];
        }
    } else {
        survivors_aim[0] = survivors_aim[1] = 0;
    }
}

volatile int32_t survivors_aim[2];
#define ARENA_STICK_STOP 1.0   // metres inside the arena's edge where the stick stops pushing Link out

static void survivors_arena_stick(int32_t stick[2]) {
    double cx, cz, half;
    if ((!stick[0] && !stick[1]) || !survivors_arena_box(&cx, &cz, &half)) return;
    const double fx = topdown_face[0], fz = topdown_face[1], sx = stick[0], sy = stick[1];
    double wx = -sx * fz + sy * fx, wz = sx * fx + sy * fz;   // up on the stick is topdown_face, right is (-fz, fx)
    const double lim = half - ARENA_STICK_STOP, dx = survivors_link_pos[0] - cx, dz = survivors_link_pos[2] - cz;
    const int cut_x = (dx >= lim && wx > 0) || (dx <= -lim && wx < 0), cut_z = (dz >= lim && wz > 0) || (dz <= -lim && wz < 0);
    if (!cut_x && !cut_z) return;
    if (cut_x) wx = 0;
    if (cut_z) wz = 0;
    const double nx = -wx * fz + wz * fx, ny = wx * fx + wz * fz;
    stick[0] = (int32_t)fmax(-32767, fmin(32767, nx)), stick[1] = (int32_t)fmax(-32767, fmin(32767, ny));
}

void hos_survivors_pad(uint64_t *buttons, int32_t stick[4], uint64_t y_bit) {
    survivors_ui_note();   // survivors_ui.c: the game's HUD and buttons cut down in the arena
    if (survivors_hub_live) survivors_pause_pad(buttons, stick);   // the stone's menu takes every button while open
    survivors_tutorial_pad(buttons, stick);
    survivors_shop_pad(buttons, stick);
    survivors_hub_pad(buttons);   // survivors_hub.c: in the hub, its A press for the talking stone; Plus for a load
    if (survivors_hub_live && !hos_survivors_arena()) {
        static const uint64_t hub_blocked = 1ULL << 3 | 1ULL << 6 | 1ULL << 7 | 1ULL << 9 | 0xfULL << 12;   // Y, L, R, ZR, the D-pad: survivors_ui.c's BLOCKED
        survivors_ui_interact(buttons, stick);
        *buttons &= ~hub_blocked;
    }
    int hos_sv_editor_on(void);
    if (!hos_survivors_arena() || hos_sv_editor_on()) {
        survivors_turn_stick = 0;
        return;
    }
    survivors_view_switch(buttons, hos_now_ns());
    const int turning = (int)(*buttons >> BTN_R & 1);   /* (R held: the right stick turns the camera; read before survivors_ui_pad takes R from the game) */
    survivors_end_pad(buttons, stick);
    survivors_levelup_pad(buttons, stick);
    if (!survivors_hub_live) survivors_pause_pad(buttons, stick);   // survivors_pause.c: Plus opens the pause menu in a level
    const int rolling = survivors_ui_interact(buttons, stick);   // (after the cards: their A is theirs alone)
    survivors_ui_pad(buttons);
    const int32_t rx = stick[2], ry = stick[3];
    survivors_arena_stick(stick);
    survivors_move[0] = stick[0], survivors_move[1] = stick[1];
    const int third = survivors_third_person;
    survivors_turn_stick = third || !turning || abs(rx) <= TURN_DEAD ? 0 : (int32_t)((rx - (rx > 0 ? TURN_DEAD : -TURN_DEAD)) * (32767.0 / (32767 - TURN_DEAD)));
    const int64_t at_ns = hos_now_ns();
    const int64_t since = at_ns - __atomic_load_n(&survivors_swing_at, __ATOMIC_ACQUIRE);
    const int roll_window = survivors_roll_window(at_ns);   /* (a roll cancels the attack: no Y, his stick his own) */
    const int pressing = since >= 0 && since <= (int64_t)SWING_HOLD_MS * 1000000LL && !scfg.attack_style && !roll_window && !survivors_blocking;
    if (third) {
        double tx, tz;
        const double fx = topdown_face[0], fz = topdown_face[1];
        if (survivors_auto_aim && (pressing || survivors_attacking) && survivors_foe_way(at_ns, &tx, &tz) && tx * tx + tz * tz > 0.01) {
            const double ay = tx * fx + tz * fz, ax = -tx * fz + tz * fx, n = sqrt(ax * ax + ay * ay);
            survivors_aim[0] = (int32_t)(ax / n * 32767), survivors_aim[1] = (int32_t)(ay / n * 32767);
        } else {
            survivors_aim[0] = survivors_aim[1] = 0;
        }
    } else {
        survivors_topdown_aim(turning ? 0 : rx, turning ? 0 : ry);
        stick[2] = stick[3] = 0;
    }
    {   // blocking: only the right stick turns him; his last way is held when it is let go
        static int32_t held[2];
        static int was_blocking;
        const int32_t bx = third || turning ? 0 : rx, by = third || turning ? 0 : ry;
        if (survivors_blocking) {
            if ((int64_t)bx * bx + (int64_t)by * by > (int64_t)AIM_DEAD * AIM_DEAD) held[0] = bx, held[1] = by;
            else if (mouse_way_ok && !third && !turning) held[0] = mouse_way[0], held[1] = mouse_way[1];
            else if (!was_blocking) held[0] = survivors_aim[0], held[1] = survivors_aim[1];
            survivors_aim[0] = held[0], survivors_aim[1] = held[1];
        }
        was_blocking = survivors_blocking;
    }
    if (pressing) *buttons |= y_bit;
    if (roll_window || survivors_blocking) *buttons &= ~y_bit;
    {   /* ((Survivors) the host's own swing needs the sword out: Y pressed once when it is away (the game draws it, and
           slashes once), at most every 3 s */
        static int64_t drew;
        const int64_t now = hos_now_ns();
        if (scfg.attack_style && !survivors_sword_out && now - drew > 3000000000LL) drew = now;
        if (!survivors_blocking && now - drew >= 0 && now - drew <= (int64_t)SWING_HOLD_MS * 1000000LL) *buttons |= y_bit;
    }
    if (!rolling && !roll_window && (survivors_aim[0] || survivors_aim[1] || !scfg.attack_style) && (pressing || survivors_attacking)) stick[0] = stick[1] = 0;
}

/* ((Survivors) Link's facing as the game keeps it (the VR branch's face_link): component 0's object (+0x60), its 3x4 matrix by
   rows at +0x1f8, the position in each row's fourth float; the game makes his rotation and physics from it each frame. s, co:
   the sine and cosine of the way he is to face (x and z). 0 when he is not upright */
static int survivors_face(Ctx *c, uint64_t actor, double s, double co) {
    const uint64_t components = recomp_load64(c, actor + 0x270), c0 = components ? recomp_load64(c, components) : 0;
    const uint64_t facing = c0 ? recomp_load64(c, c0 + 0x60) : 0;
    if (!facing) return 0;
    float t[12];
    memcpy(t, A64_PTR(facing + 0x1f8), sizeof t);
    if (fabsf(t[5] - 1.0f) > 0.01f) return 0;
    const float r[12] = {(float)co, 0, (float)s, t[3], 0, 1, 0, t[7], (float)-s, 0, (float)co, t[11]};
    for (int i = 0; i < 12; i++) {
        uint32_t bits;
        memcpy(&bits, &r[i], 4);
        recomp_store32(c, facing + 0x1f8 + 4 * (uint64_t)i, bits);
    }
    return 1;
}
/* ((Survivors) Twin-stick: while the right stick aims in the arena, Link strafes (the VR branch's first-person strafe): the
   game's strafe test (f_80819d40, main+0x7f9d40; nx2/oot_patches.py patch_strafe) answers 1 for him, and its move test
   (f_80818f30) sees ZL held (bit 2 of the byte [component 107 + 0x50] points at) for its own call, so he walks any way with
   his facing held; oot_survivors_slide turns that facing to the aim each frame. Otherwise (and for any other actor) the
   game's own tests run */
static volatile int64_t survivors_strafe_at;   /* (last frame the right stick aimed in the arena: oot_survivors_slide) */
static volatile long strafe_asked, strafe_yes, strafe_link, move_asked, move_zl;   /* (counted: survivors_face_tick says) */
#define STICK_REST 0x83e60ab0ULL   // main+0x3e40ab0: the stick size the game's own strafe test must see passed
static int survivors_strafing(Ctx *c, uint64_t actor) {
    if (!actor || actor != topdown_actor || hos_now_ns() - survivors_strafe_at >= 250000000LL || survivors_roll_window(hos_now_ns())) return 0;
    const uint64_t comps = recomp_load64(c, actor + 0x270), state = comps ? recomp_load64(c, comps + 107 * 8) : 0;
    const uint64_t size = state ? recomp_load64(c, state + 0xa0) : 0;
    return size && oot_load_float(c, size) > oot_load_float(c, STICK_REST);
}
/* ((Survivors) the player's next action verb (main+0x7fb090, x0 the actor; notes/ghidra/link-sword-attack.md): the basic attack's
   selector cancels into the verb it answers. While a roll press waits and Link slashes or charges: 99, Rolling, with Link
   turned to the left stick first (the game's roll test wants the stick within an angle of his facing). Otherwise the game's own */
int hos_sv_next_verb(Ctx *c) {
    const uint64_t actor = c->x[0];
    if (!actor || actor != topdown_actor || !survivors_roll_cancelable || !hos_survivors_arena() || !survivors_roll_wanted()) return 0;
    const double fx = topdown_face[0], fz = topdown_face[1], sx = survivors_move[0], sy = survivors_move[1];
    const double wx = sy * fx + sx * -fz, wz = sy * fz + sx * fx, n = sqrt(wx * wx + wz * wz);
    const int turned = n > 1e-6 && survivors_face(c, actor, wx / n, wz / n);
    static volatile long told;
    if (__atomic_fetch_add(&told, 1, __ATOMIC_RELAXED) < 40)
        hos_log("survivors: roll cancel: next verb 99 given in a slash, %lld ms after it began (turned %d)",
                (long long)((hos_now_ns() - __atomic_load_n(&survivors_slash_at, __ATOMIC_ACQUIRE)) / 1000000), turned);
    c->x[0] = 99;
    return 1;
}
int hos_oot_strafe_yes(Ctx *c) {
    __atomic_fetch_add(&strafe_asked, 1, __ATOMIC_RELAXED);
    if (c->x[0] && c->x[0] == topdown_actor) __atomic_fetch_add(&strafe_link, 1, __ATOMIC_RELAXED);
    if (!survivors_strafing(c, c->x[0])) {
        if (!survivors_blocking || !c->x[0] || c->x[0] != topdown_actor || !hos_survivors_arena() || survivors_fog_test_off(9)) return 0;
        c->x[0] = 0;   // ZL's own lock-on strafe: off
        return 1;
    }
    __atomic_fetch_add(&strafe_yes, 1, __ATOMIC_RELAXED);
    c->x[0] = 1;
    return 1;
}
static int sv_link_blocks(void) { return survivors_blocking && topdown_actor && hos_survivors_arena(); }
int hos_sv_block_camera(Ctx *c) {
    static __thread int inside;
    if (inside || !scfg.block_camera || !sv_link_blocks() || survivors_fog_test_off(5)) return 0;
    const uint64_t comps = recomp_load64(c, topdown_actor + 0x270), state = comps ? recomp_load64(c, comps + 107 * 8) : 0;
    const uint64_t flag = state ? recomp_load64(c, state + 0x50) : 0;
    const A64Fn camera = a64_lookup(0x82ea25b0ULL);
    if (!flag || !camera) return 0;
    const uint8_t b = recomp_load8(c, flag);
    if (!(b & 4)) return 0;
    static int said;
    if (!said++) hos_log("survivors: block: the camera does not see ZL");
    recomp_store8(c, flag, b & ~4);
    inside = 1;
    camera(c);
    inside = 0;
    recomp_store8(c, flag, recomp_load8(c, flag) | 4);
    return 1;
}
int hos_sv_block_lockon(Ctx *c) {
    if (!scfg.block_lockon || !sv_link_blocks() || c->x[0] != topdown_actor) return 0;
    static int said;
    if (!said++) hos_log("survivors: block: the lock-on check answers no");
    c->x[0] = 0;
    return 1;
}
// main+0x2a06870 QueryGenericIsGameCameraLockOn: its answer is the byte at [x0 + 0x20] & ~3 (PostProcessingActor's lock-on DoF and vignetting)
int hos_sv_camera_lockon(Ctx *c) {
    if (!hos_survivors_topdown() || survivors_fog_test_off(6)) return 0;
    const uint64_t out = recomp_load64(c, c->x[0] + 0x20) & ~3ULL;
    if (!out) return 0;
    static int said;
    if (!said++) hos_log("survivors: the game camera's lock-on query answers no in the top view");
    recomp_store8(c, out, 0);
    return 1;
}
int hos_oot_move_test(Ctx *c) {
    static __thread int inside;
    if (!inside) __atomic_fetch_add(&move_asked, 1, __ATOMIC_RELAXED);
    if (inside || !survivors_strafing(c, c->x[0])) return 0;
    __atomic_fetch_add(&move_zl, 1, __ATOMIC_RELAXED);
    const uint64_t comps = recomp_load64(c, c->x[0] + 0x270), state = comps ? recomp_load64(c, comps + 107 * 8) : 0;
    const uint64_t flag = state ? recomp_load64(c, state + 0x50) : 0;
    const A64Fn test = a64_lookup(0x80818f30ULL);
    if (!flag || !test) return 0;
    const uint8_t b = recomp_load8(c, flag);
    if (b & 4) return 0;   /* (ZL held already: the game's own) */
    recomp_store8(c, flag, b | 4);
    inside = 1;
    test(c);
    inside = 0;
    const uint8_t after = recomp_load8(c, flag);
    if (after & 4) recomp_store8(c, flag, after & ~4);
    return 1;
}

/* ((Survivors) Twin-stick, at the root: the game keeps Link's facing in his physics controller and makes his pose from it
   each frame (LockOnMove, the strafe, holds it still), so a facing written into his matrices afterwards was undone within
   the frame and his swings went the held way (probe 2026-11-30: the actor's rotation +0x328 written to 0 went back to the
   held 167 degrees in a frame). As the no-clip flight does: his pose is written to the aim's yaw where the game builds it
   (hos_oot_flight_pose, nx2/oot_patches.py patch_movement), and his controller's rotation where ChangePosition sets it
   (oot_put_link_turned, the flight's hos_oot_flight_rotation). 1 while the right stick aims in the arena, for Link */
int survivors_pose_yaw(uint64_t actor, float *yaw) {
    if (!actor || actor != topdown_actor || !(survivors_aim[0] || survivors_aim[1]) || !hos_survivors_arena()) return 0;
    if (survivors_roll_window(hos_now_ns())) return 0;   /* (he rolls the way he moves) */
    const double fx = topdown_face[0], fz = topdown_face[1], ax = survivors_aim[0], ay = survivors_aim[1];
    const double wx = ay * fx + ax * -fz, wz = ay * fz + ax * fx;
    if (wx * wx + wz * wz < 1e-12) return 0;
    *yaw = (float)atan2(wx, wz);
    return 1;
}

/* ((Survivors) Twin-stick facing: from the gameplay view's update (hos_oot_free_view: the camera's, after the game's player
   update, where the VR branch's turn_link turns him), while the right stick aims Link faces the aim (survivors_face) and
   strafes (survivors_strafe_at: the strafe test holds that facing as he walks any way). Its counters logged every 5 s */
void survivors_face_tick(Ctx *c) {
    static int64_t told;
    const int64_t now = hos_now_ns();
    if (now - told > 5000000000LL) {
        told = now;
        if (hos_survivors_arena())
            hos_log("survivors: strafe test asked %ld (Link %ld), yes %ld; move test asked %ld, with ZL %ld", strafe_asked, strafe_link,
                    strafe_yes, move_asked, move_zl);
        strafe_asked = strafe_link = strafe_yes = move_asked = move_zl = 0;
    }
    const uint64_t actor = topdown_actor;
    if (!actor || !hos_survivors_arena() || !(survivors_aim[0] || survivors_aim[1]) || survivors_roll_window(now)) return;
    const double fx = topdown_face[0], fz = topdown_face[1], ax = survivors_aim[0], ay = survivors_aim[1];
    const double wx = ay * fx + ax * -fz, wz = ay * fz + ax * fx, n = sqrt(wx * wx + wz * wz);
    if (n < 1e-6) return;
    survivors_strafe_at = now;
    survivors_face(c, actor, wx / n, wz / n);
}

/* ((Survivors) Twin-stick swings. While Link attacks (his state) and the right stick aims, the game has a centred left stick
   (hos_survivors_pad) and holds him still for its swing: he is moved along the player's own left stick (his character controller's move direction +0x1c0 and speed +0x1d8, as his walk main+0x9352f0 sets them: the physics step moves him with its collisions) at the speed he was
   running at before the swing (measured each frame outside it, running and strafing apart; attack_move_speed when he
   stood), so the movement goes on as it was; and for RECOVER_NS after it, while the game starts his run again from rest. Up on a stick is the still camera's forward (topdown_face), right its right. From Link's update, once a frame */
static volatile uint64_t sv_cct;     // Link's controller while a swing moves him; 0 none
static volatile float sv_cct_move[4];   // world direction x, y, z and speed in m/s
static void sv_cct_write(Ctx *c, uint64_t controller, float speed) {   // speed in m/s
    const uint64_t data = recomp_load64(c, controller + 0x28);
    if (!data) return;
    for (int i = 0; i < 3; i++) {
        uint32_t bits;
        const float v = sv_cct_move[i];
        memcpy(&bits, &v, 4);
        recomp_store32(c, data + 0x1c0 + 4 * (uint64_t)i, bits);
    }
    uint32_t bits;
    memcpy(&bits, &speed, 4);
    recomp_store32(c, data + 0x1d8, bits);
    recomp_store32(c, data + 0x20, recomp_load32(c, data + 0x20) | 2);
    recomp_store32(c, data + 0x310, recomp_load32(c, data + 0x310) | 1);
}
int survivors_cct_speed(Ctx *c, uint64_t controller, int per_second) {
    if (!controller || controller != sv_cct) return 0;
    const float want = sv_cct_move[3];
    float given;
    memcpy(&given, &c->vreg[0][0], sizeof given);
    const float scale = per_second ? 1.0f : 1.0f / 60.0f;   // s0 in m/frame when per_second is 0
    if (isnan(given)) return 1;
    const float s0 = want * scale;
    memcpy(&c->vreg[0][0], &s0, sizeof s0);
    sv_cct_write(c, controller, want);
    return 1;
}
static uint64_t sv_cct_left;   // the controller last written by the swing move; 0 none
static void sv_cct_release(Ctx *c) {   // the swing move's speed set to 0 if the game has not written its own since
    const uint64_t controller = sv_cct_left;
    sv_cct_left = 0;
    const uint64_t data = controller ? recomp_load64(c, controller + 0x28) : 0;
    if (!data) return;
    for (int i = 0; i < 4; i++) {
        const uint32_t bits = recomp_load32(c, data + (i < 3 ? 0x1c0 + 4 * (uint64_t)i : 0x1d8));
        float v;
        memcpy(&v, &bits, 4);
        if (v != sv_cct_move[i]) return;
    }
    recomp_store32(c, data + 0x1d8, 0);
    recomp_store32(c, data + 0x20, recomp_load32(c, data + 0x20) | 2);
    recomp_store32(c, data + 0x310, recomp_load32(c, data + 0x310) | 1);
}
static uint64_t sv_link_cct(Ctx *c, uint64_t components) {
    static const unsigned offsets[] = {80, 32, 16, 8};
    uint64_t controller = components;
    for (unsigned i = 0; controller && i < sizeof offsets / sizeof offsets[0]; i++) controller = recomp_load64(c, controller + offsets[i]);
    return controller && recomp_load64(c, controller) == 0x84c54f10ULL ? controller : 0;
}

static void sv_move_trace(Ctx *c, uint64_t actor, uint64_t components, int64_t now) {   // RT held and 3 s after: one line a frame, 1500 at most
    static int64_t until, t0, prev;
    static int held, lines;
    static float at[3];
    if (survivors_attack_held) until = now + 3000000000LL;
    if (survivors_attack_held && !held) t0 = now;
    if (held && !survivors_attack_held) hos_log("svtrace: RT let go at %lld ms", (long long)((now - t0) / 1000000));
    held = survivors_attack_held;
    float pos[3];
    for (int i = 0; i < 3; i++) pos[i] = oot_load_float(c, actor + 0x31c + 4 * (uint64_t)i);
    const double dt = (now - prev) * 1e-9;
    const float vx = dt > 0 && dt < 0.1 ? (float)((pos[0] - at[0]) / dt) : 0, vz = dt > 0 && dt < 0.1 ? (float)((pos[2] - at[2]) / dt) : 0;
    memcpy(at, pos, sizeof at), prev = now;
    if (now > until || lines >= 1500 || !hos_survivors_arena()) return;
    lines++;
    char st[24] = "";
    const uint64_t c107 = recomp_load64(c, components + 107 * 8);
    if (c107) memcpy(st, A64_PTR(c107 + 0x244), 23);
    for (int i = 0; st[i]; i++)
        if ((unsigned char)st[i] < 32 || (unsigned char)st[i] > 126) { st[i] = 0; break; }
    const uint64_t controller = sv_link_cct(c, components), data = controller ? recomp_load64(c, controller + 0x28) : 0;
    float cd[4] = {0};
    for (int i = 0; data && i < 4; i++) cd[i] = oot_load_float(c, data + (i < 3 ? 0x1c0 + 4 * (uint64_t)i : 0x1d8));
    hos_log("svtrace: %lld ms %s rt %d atk %d stick %d %d aim %d %d | ctrl dir %.2f %.2f speed %.2f | ours %s %.2f %.2f %.2f | moved %.2f %.2f m/s",
            (long long)((now - t0) / 1000000), st, survivors_attack_held, survivors_attacking, survivors_move[0], survivors_move[1],
            survivors_aim[0], survivors_aim[1], cd[0], cd[2], cd[3], sv_cct_left ? "set" : "-", sv_cct_move[0], sv_cct_move[2],
            sv_cct_move[3], vx, vz);
}

#define BLOCK_PUSH_M 1.0   // metres
#define BLOCK_PUSH_MAX 7.5f   // m/s
static void sv_cct_speed_set(Ctx *c, uint64_t data, float speed) {   // m/s
    uint32_t bits;
    memcpy(&bits, &speed, 4);
    recomp_store32(c, data + 0x1d8, bits);
    recomp_store32(c, data + 0x20, recomp_load32(c, data + 0x20) | 2);
    recomp_store32(c, data + 0x310, recomp_load32(c, data + 0x310) | 1);
}
static void sv_block_push(Ctx *c, uint64_t components, const char *st, const char *before, float pos[3], int64_t now) {
    static int on, frames, rises, capped, puts, zl, told;
    static float from[3], first, top, last;
    static double farthest;
    static int64_t began;
    static char name[24], end[24], after[24];
    const int push = !strncmp(st, "Guard", 5) || !strncmp(st, "WallHit", 7) || !strncmp(st, "Slide", 5);
    double dx = pos[0] - from[0], dz = pos[2] - from[2], dist = on ? sqrt(dx * dx + dz * dz) : 0;
    if (on && !push) {
        on = 0;
        if (told++ < 200)
            hos_log("survivors: knock push %s..%s after %s%s: %d frames, %lld ms, speed first %.2f top %.2f m/s, %d speed rises, went %.2f m, "
                    "ended %.2f m%s, put back %d times", name, end, after, zl ? " (ZL held)" : "", frames, (long long)((now - began) / 1000000),
                    first, top, rises, farthest, dist, capped ? ", stopped at the cap" : "", puts);
        return;
    }
    if (!push) return;
    const uint64_t controller = sv_link_cct(c, components), data = controller ? recomp_load64(c, controller + 0x28) : 0;
    const float speed = data ? oot_load_float(c, data + 0x1d8) : 0;
    if (!on) {
        on = 1, frames = rises = capped = puts = 0, began = now, first = top = last = speed, farthest = 0, zl = survivors_blocking;
        memcpy(from, pos, sizeof from);
        snprintf(name, sizeof name, "%s", st);
        snprintf(after, sizeof after, "%s", before);
    }
    snprintf(end, sizeof end, "%s", st);
    frames++;
    if (speed > last + 0.5f) rises++;
    if (speed > top) top = speed;
    if (dist > farthest) farthest = dist;
    last = speed;
    if (dist > BLOCK_PUSH_M) {
        const float to[3] = {(float)(from[0] + dx * BLOCK_PUSH_M / dist), pos[1], (float)(from[2] + dz * BLOCK_PUSH_M / dist)};
        if (oot_put_link_turned(c, components, to, NAN)) memcpy(pos, to, sizeof to), puts++;
    }
    if (!data) return;
    if (dist >= BLOCK_PUSH_M) {
        capped = 1;
        if (speed != 0) sv_cct_speed_set(c, data, 0);
    } else if (speed > BLOCK_PUSH_MAX) {
        sv_cct_speed_set(c, data, BLOCK_PUSH_MAX);
    }
}

void oot_survivors_slide(Ctx *c, uint64_t actor, uint64_t components, int64_t now) {
    sv_move_trace(c, actor, components, now);
    sv_cct = 0;
    sv_cct_release(c);
    static int64_t last;
    static float was[3];
    /* (his own full-tilt speed, m/s, outside the swings: [0] running, [1] strafing while aimed. A peak: it rises fast and
       falls slowly, as the game starts him from rest after each swing and the slow frames must not pull it down) */
    static double speeds[2];
    static int64_t swung;
    static int on_feet;
    /* (after a swing the game starts his run again from rest (0.5-1.2 m/s for a moment): the host makes up the rest
       until RECOVER_NS after the swing, so the attacks never slow him) */
    const int64_t RECOVER_NS = 600000000LL;
    const double dt = last && now - last < 50000000LL && !survivors_held ? (now - last) * 1e-9 : 0;
    last = now;
    float pos[3];
    for (int i = 0; i < 3; i++) pos[i] = oot_load_float(c, actor + 0x31c + 4 * (uint64_t)i);
    const float moved[2] = {pos[0] - was[0], pos[2] - was[2]};
    memcpy(was, pos, sizeof was);
    {   /* (his state: survivors_attacking; each change logged, the first 200, with the time and his facing) */
        static char was_state[48];
        static int told;
        char st[48] = "";
        const uint64_t c107 = recomp_load64(c, components + 107 * 8);
        if (c107) memcpy(st, A64_PTR(c107 + 0x244), 47), st[47] = 0;
        for (int i = 0; st[i]; i++)
            if ((unsigned char)st[i] < 32 || (unsigned char)st[i] > 126) { st[i] = 0; break; }
        survivors_attacking = survivors_attack_state(st);
        survivors_in_slash = !strncmp(st, "CutS", 4);
        survivors_link_rolling = !strcmp(st, "Rolling");
        survivors_roll_cancelable = !strncmp(st, "CutS", 4) || !strncmp(st, "Charge", 6);
        on_feet = !st[0] || strstr(st, "Move") || strstr(st, "Run") || strstr(st, "Walk") || strstr(st, "Wait");
        if (!strncmp(st, "CutS", 4) && strcmp(st, was_state)) {
            survivors_swing_yaw = survivors_attack_yaw;
            __atomic_store_n(&survivors_slash_at, now, __ATOMIC_RELEASE);
        }
        {
            char up[16] = "";
            if (c107) memcpy(up, A64_PTR(c107 + 0x31c), 15), up[15] = 0;
            survivors_sword_out = !strncmp(up, "CommonUpper", 11);
        }
        if (strcmp(st, was_state) && hos_survivors_arena() && told < 200) {
            told++;
            hos_log("survivors: state %s -> %s (attack %d, aim %d)", was_state, st, survivors_attacking,
                    survivors_aim[0] || survivors_aim[1]);
        }
        if (hos_survivors_arena()) sv_block_push(c, components, st, was_state, pos, now);
        survivors_tutorial_link_state(st);
        memcpy(was_state, st, sizeof was_state);
    }
    if (!dt || !hos_survivors_arena()) return;
    if (survivors_roll_window(now)) {   /* (a roll: the game moves him; the next swing's top-up starts from it) */
        swung = 0;
        return;
    }
    const double fx = topdown_face[0], fz = topdown_face[1];
    if (survivors_attacking) swung = now;
    const int64_t pressed = now - __atomic_load_n(&survivors_swing_at, __ATOMIC_ACQUIRE);
    const int pressing = !scfg.attack_style && pressed >= 0 && pressed <= (int64_t)SWING_HOLD_MS * 1000000LL;
    const int swinging = survivors_attacking || (on_feet && (pressing || now - swung < RECOVER_NS));
    double sx = survivors_move[0] / 32767.0, sy = survivors_move[1] / 32767.0;
    const double m = sqrt(sx * sx + sy * sy);
    float aim_yaw;
    const int aiming = survivors_pose_yaw(actor, &aim_yaw);
    double *const speed = &speeds[aiming != 0];
    if (!survivors_attacking && !pressing && on_feet && m > 0.5) {   /* (the game's own speed, for the swings: moved is his own, was is reset after the host's step) */
        const double v = sqrt((double)moved[0] * moved[0] + (double)moved[1] * moved[1]) / dt / (m > 1 ? 1 : m);
        if (v < 20) *speed += (v - *speed) * (v > *speed ? dt / (dt + 0.08) : dt / (dt + 3.0));
    }
    {
        static int64_t told;
        if (now - told > 5000000000LL) told = now, hos_log("survivors: move speed run %.2f, strafe %.2f m/s", speeds[0], speeds[1]);
    }
    if (!swinging || !survivors_attacking) {   // outside Cut and Charge states the direction +0x1c0 is not a world direction (svtrace, 2026-12-05)
        if (aiming && scfg.turn_controller) oot_put_link_turned(c, components, pos, aim_yaw);   /* (where he is, turned) */
        return;
    }
    if (!scfg.attack_move) {
        if (aiming && scfg.turn_controller) oot_put_link_turned(c, components, pos, aim_yaw);
        return;
    }
    if (m < 0.2) {   /* (the stick at rest: he stands and swings) */
        if (aiming && scfg.turn_controller) oot_put_link_turned(c, components, pos, aim_yaw);
        return;
    }
    if (aiming && scfg.turn_controller) oot_put_link_turned(c, components, pos, aim_yaw);
    const uint64_t controller = sv_link_cct(c, components);
    if (!controller) return;
    if (m > 1) sx /= m, sy /= m;
    const double run = *speed > 0.5 ? *speed : scfg.attack_move_speed;
    const double wx = sy * fx + sx * -fz, wz = sy * fz + sx * fx, n = sqrt(wx * wx + wz * wz);
    if (n < 1e-6) return;
    sv_cct_move[0] = (float)(wx / n), sv_cct_move[1] = 0, sv_cct_move[2] = (float)(wz / n);
    sv_cct_move[3] = (float)(run * (m > 1 ? 1 : m));
    sv_cct = sv_cct_left = controller;
    sv_cct_write(c, controller, sv_cct_move[3]);
}
