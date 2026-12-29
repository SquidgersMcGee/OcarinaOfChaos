#include "survivors.h"

/* ((Survivors) The host's own swing (attack_style 1): Link's sword arm posed by the host while his legs keep the game's walk,
   as the VR branch poses his arms on the hand controllers (host/vr_body.c, ported in part). The bones' locals are written
   right after the late bone pass f_8030a320 (nx2/oot_patches.py patch_after_anim: hos_oot_after_anim), the last write
   before the model's world matrices are made from them. A bone's id from f_801d3620(model, &name); its local slot
   ([instance +0xf8] +0x18, 0x60 bytes a bone, the 3x4 at +0x20 column-major) and world entry ([instance +0xf8] +0x20, 64 bytes
   a bone, world turned, placed from the instance's origin); a local set with f_80e6a110(model, &id, &rows); Link's model
   f_80994de0(actor). Arm bones run along their own +X on the left, -X on the right.
   The swing over swing_ms from survivors_swing_at: the upper arm and forearm pointed along a way that sweeps swing_arc
   degrees across his front, from his sword hand's side to the other, swing_down below level, blended in over the first
   fifth and out over the last third */
typedef struct { double m[3][4]; } SvXf;
int sv_plausible(uint64_t a, uint64_t n) {
    return (a >= HOS_HEAP_BASE && a + n > a && a + n <= (uint64_t)HOS_SPACE_END) || (a >= hos_image_base && a + n > a && a + n <= hos_image_end);
}
static float sv_ld(Ctx *c, uint64_t a) {
    const uint32_t b = recomp_load32(c, a);
    float f;
    memcpy(&f, &b, 4);
    return f;
}
static void sv_load(Ctx *c, uint64_t a, SvXf *x) {   /* (a column-major 3x4) */
    for (int r = 0; r < 3; r++)
        for (int k = 0; k < 4; k++) x->m[r][k] = sv_ld(c, a + k * 16 + r * 4);
}
static uint64_t sv_call(Ctx *c, uint64_t fn, uint64_t x0, uint64_t x1, uint64_t x2, uint64_t x8) {
    const A64Fn f = a64_lookup(fn);
    if (!f) return 0;
    const Ctx saved = *c;
    c->x[0] = x0, c->x[1] = x1, c->x[2] = x2, c->x[8] = x8;
    f(c);
    const uint64_t r = c->x[0];
    *c = saved;
    return r;
}
static int sv_bone_id(Ctx *c, uint64_t model, const char *name, uint32_t *id) {
    const uint64_t sp = (c->x[31] - 128) & ~15ULL;
    const size_t n = strlen(name);
    if (n > 40) return 0;
    for (size_t i = 0; i <= n; i++) recomp_store8_sp(c, sp + 16 + i, (uint8_t)name[i]);
    recomp_store64_sp(c, sp, sp + 16);
    recomp_store64_sp(c, sp + 8, 0xffffffffffffffffULL);
    Ctx call = *c;
    call.x[31] = sp;
    sv_call(&call, 0x801d3620ULL, model, sp, 0, sp + 8);
    *id = recomp_load32(c, sp + 8);
    return *id != 0xffffffffu;
}
static uint64_t sv_instance(Ctx *c, uint64_t model, uint32_t id) {
    const int part = (int16_t)(id & 0xffff);
    if (part < 0 || part >= (int)recomp_load32(c, model + 0x20)) return 0;
    uint64_t p = recomp_load64(c, model + 0x28);
    if (!sv_plausible(p + part * 8, 8)) return 0;
    p = recomp_load64(c, p + part * 8);
    if (!sv_plausible(p, 8)) return 0;
    const uint64_t instance = recomp_load64(c, p);
    return sv_plausible(instance + 0xf8, 8) ? instance : 0;
}
static uint64_t sv_bone_table(Ctx *c, uint64_t model, uint32_t id, unsigned at, unsigned size) {   /* (0x18 locals, 0x20 worlds) */
    const int bone = (int16_t)(id >> 16);
    const uint64_t instance = sv_instance(c, model, id);
    if (!instance || bone < 0 || bone > 400) return 0;
    uint64_t p = recomp_load64(c, instance + 0xf8);
    if (!sv_plausible(p + at, 8)) return 0;
    p = recomp_load64(c, p + at);
    return sv_plausible(p + bone * size, size) ? p + bone * size : 0;
}
static void sv_bone_write(Ctx *c, uint64_t model, uint32_t id, const SvXf *x) {
    const uint64_t sp = (c->x[31] - 128) & ~15ULL;
    recomp_store32_sp(c, sp, id);
    for (int r = 0; r < 3; r++)
        for (int k = 0; k < 4; k++) {
            const float f = (float)x->m[r][k];
            uint32_t b;
            memcpy(&b, &f, 4);
            recomp_store32_sp(c, sp + 16 + (r * 4 + k) * 4, b);
        }
    Ctx call = *c;
    call.x[31] = sp;
    sv_call(&call, 0x80e6a110ULL, model, sp, sp + 16, 0);
}
typedef double SvM3[3][3];
static void sv_m3_of(const SvXf *x, SvM3 R) {
    for (int r = 0; r < 3; r++)
        for (int k = 0; k < 3; k++) R[r][k] = x->m[r][k];
}
static void sv_m3_mul(SvM3 a, SvM3 b, SvM3 o) {
    SvM3 t;
    for (int r = 0; r < 3; r++)
        for (int k = 0; k < 3; k++) t[r][k] = a[r][0] * b[0][k] + a[r][1] * b[1][k] + a[r][2] * b[2][k];
    memcpy(o, t, sizeof t);
}
static int sv_m3_inv(SvM3 m, SvM3 o) {   /* (any invertible 3x3: the worlds may carry scale) */
    const double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                       m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    if (fabs(det) < 1e-12) return 0;
    SvM3 t = {{(m[1][1] * m[2][2] - m[1][2] * m[2][1]) / det, (m[0][2] * m[2][1] - m[0][1] * m[2][2]) / det, (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / det},
              {(m[1][2] * m[2][0] - m[1][0] * m[2][2]) / det, (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / det, (m[0][2] * m[1][0] - m[0][0] * m[1][2]) / det},
              {(m[1][0] * m[2][1] - m[1][1] * m[2][0]) / det, (m[0][1] * m[2][0] - m[0][0] * m[2][1]) / det, (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / det}};
    memcpy(o, t, sizeof t);
    return 1;
}
static void sv_between(const double from[3], const double to[3], SvM3 R) {   /* (the shortest turn taking from onto to) */
    double a[3] = {from[0], from[1], from[2]}, b[3] = {to[0], to[1], to[2]};
    const double la = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), lb = sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    for (int i = 0; i < 3; i++) R[i][0] = R[i][1] = R[i][2] = 0, R[i][i] = 1;
    if (la < 1e-9 || lb < 1e-9) return;
    for (int i = 0; i < 3; i++) a[i] /= la, b[i] /= lb;
    double n[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    const double sn = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), cs = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    if (sn < 1e-9) return;   /* (parallel; opposite cannot come from a blend toward the target) */
    for (int i = 0; i < 3; i++) n[i] /= sn;
    const double ang = atan2(sn, cs), c = cos(ang), s = sin(ang), t = 1 - c;
    R[0][0] = t * n[0] * n[0] + c, R[0][1] = t * n[0] * n[1] - s * n[2], R[0][2] = t * n[0] * n[2] + s * n[1];
    R[1][0] = t * n[0] * n[1] + s * n[2], R[1][1] = t * n[1] * n[1] + c, R[1][2] = t * n[1] * n[2] - s * n[0];
    R[2][0] = t * n[0] * n[2] - s * n[1], R[2][1] = t * n[1] * n[2] + s * n[0], R[2][2] = t * n[2] * n[2] + c;
}
enum { SV_CLAV, SV_ARM1, SV_ARM2, SV_WEAPON, SV_SPINE1, SV_SPINE2, SV_WRIST, SV_N };
static struct {
    uint64_t actor, model;
    int hand;   /* (scfg.swing_hand they were found for) */
    uint32_t id[SV_N];
    uint64_t slot[SV_N], world[SV_N];
    uint64_t origin;   /* (the instance's +0x2d0: the world entries' places are from it) */
    int valid;
} sv;
volatile float survivors_reach;   /* (the blade's reach this swing, metres from his feet on the ground: the hits') */
static SRWLOCK sv_lock = SRWLOCK_INIT;
static float sv_last[SV_N][12];   /* (each slot as the hook last left it: the animation has written it again when it differs) */
static int sv_owned;
/* (from Link's update: his model's sword-arm bones, found again when his model or the hand changes; every 2 s while not found) */
void survivors_arm_find(Ctx *c, uint64_t actor) {
    const uint64_t model = sv_call(c, 0x80994de0ULL, actor, 0, 0, 0);
    static int64_t tried;
    const int64_t now = hos_now_ns();
    if (model == sv.model && actor == sv.actor && sv.hand == scfg.swing_hand && (sv.valid || now - tried < 2000000000LL)) return;
    if (!TryAcquireSRWLockExclusive(&sv_lock)) return;
    tried = now;
    sv.valid = 0, sv.actor = actor, sv.model = model, sv.hand = scfg.swing_hand, sv_owned = 0;
    const char *const names[2][SV_N] = {{"Clavicle_L", "Arm_1_L", "Arm_2_L", "Weapon_L", "Spine_1", "Spine_2", "Wrist_L"},
                                         {"Clavicle_R", "Arm_1_R", "Arm_2_R", "Weapon_R", "Spine_1", "Spine_2", "Wrist_R"}};
    int ok = model && sv_plausible(model, 0x30);
    for (int i = 0; ok && i < SV_N; i++) {
        ok = sv_bone_id(c, model, names[sv.hand][i], &sv.id[i]);
        sv.slot[i] = ok ? sv_bone_table(c, model, sv.id[i], 0x18, 0x60) : 0;
        sv.world[i] = ok ? sv_bone_table(c, model, sv.id[i], 0x20, 64) : 0;
        ok = sv.slot[i] && sv.world[i];
        if (ok) sv.origin = sv_instance(c, model, sv.id[i]) + 0x2d0;
    }
    sv.valid = ok;
    hos_log("survivors: swing: Link's model %#llx: %s", (unsigned long long)model, ok ? "the sword arm's bones found" : "bones not found");
    ReleaseSRWLockExclusive(&sv_lock);
}
/* (0..1 of the swing now, or -1 outside one) */
#define SLASH_MS 350   // the game's CutS1, 0.3 to 0.35 s (notes/ghidra/link-sword-attack.md)
int64_t survivors_swing_id(void) {
    return __atomic_load_n(scfg.attack_style ? &survivors_swing_at : &survivors_slash_at, __ATOMIC_ACQUIRE);
}
double survivors_swing_phase(void) {
    const int64_t since = hos_now_ns() - survivors_swing_id();
    const int64_t len = (int64_t)(scfg.attack_style ? scfg.swing_ms : SLASH_MS) * 1000000LL;
    return since >= 0 && since < len ? (double)since / (double)len : -1;
}
static volatile int64_t sv_cancel_id, sv_cancel_from, sv_cancel_until;
void survivors_swing_cancel(int64_t now, int64_t until, int this_one) {
    __atomic_store_n(&sv_cancel_id, this_one ? survivors_swing_id() : 0, __ATOMIC_RELEASE);
    __atomic_store_n(&sv_cancel_from, now, __ATOMIC_RELEASE);
    __atomic_store_n(&sv_cancel_until, until, __ATOMIC_RELEASE);
}
void survivors_swing_cancel_end(int64_t now) {
    __atomic_store_n(&sv_cancel_until, now, __ATOMIC_RELEASE);
}
int survivors_swing_cancelled(void) {
    const int64_t id = survivors_swing_id();
    return id && (id == __atomic_load_n(&sv_cancel_id, __ATOMIC_ACQUIRE) ||
                  (id >= __atomic_load_n(&sv_cancel_from, __ATOMIC_ACQUIRE) && id < __atomic_load_n(&sv_cancel_until, __ATOMIC_ACQUIRE)));
}
/* (the swing's curve at phase 0..1: *w the pose's weight (eased in over the wind-up, out over the recovery), *sweep the blade's
   way 0..1 across the arc (eased through the slash); 1 while the slash runs, when the blade can hit) */
int survivors_swing_curve(double phase, double *w, double *sweep) {
    const double wind = 0.25, slash_end = 0.7;
    const double a = phase < wind ? phase / wind : phase > slash_end ? (1 - phase) / (1 - slash_end) : 1;
    const double t = phase < wind ? 0 : phase > slash_end ? 1 : (phase - wind) / (slash_end - wind);
    *w = a * a * (3 - 2 * a), *sweep = t * t * (3 - 2 * t);
    return phase >= wind && phase <= slash_end;
}
/* (the blade's angle from the swing's way at sweep 0..1, radians, + toward the sword hand's side: from the wind-up,
   swing_windup past the arc's side, across to the arc's other side) */
double survivors_blade_angle(double sweep) {
    if (!scfg.attack_style) return -1e9;   // the game's own slash: the whole arc at once
    const double half = scfg.swing_arc * 0.5 * 3.14159265358979 / 180, wind = scfg.swing_windup * 3.14159265358979 / 180;
    return (half + wind) - sweep * (2 * half + wind);
}
volatile float survivors_swing_yaw;   /* (the way the swing faces: the aim, else his facing; set at its start) */
static void survivors_swing_pose(Ctx *c) {
    const double phase = survivors_swing_phase();
    if (phase < 0) return;
    {   /* (quick, for every model's pass: Link's slots as this hook left them: the animation has not been back) */
        int same = sv_owned;
        for (int i = SV_ARM1; same && i <= SV_ARM2; i++)
            for (int k = 0; same && k < 12; k++) same = sv_ld(c, sv.slot[i] + 0x20 + (k / 3) * 16 + (k % 3) * 4) == sv_last[i][k];
        if (same) return;
    }
    double w, sweep;
    survivors_swing_curve(phase, &w, &sweep);
    const double side = sv.hand ? -1 : 1;   /* (the game's left-handed Link: from his left, +1, across to his right) */
    const double sided = survivors_blade_angle(sweep), ang = side * sided;
    if (1) {   /* (his torso turned with the blade about the world's up, half at each spine bone: a bone's
           local L' = L W^-1 U W, W its world (last frame's), so its world becomes U W) */
        /* (the arm keeps within 85 degrees out to his sword side and swing_across past his front; his torso turns the rest
           of the way, winding up into the sword side and uncoiling across, plus swing_twist of the blade's angle) */
        const double out = 85 * 3.14159265358979 / 180, across = -scfg.swing_across * 3.14159265358979 / 180;
        const double arm = sided > out ? out : sided < across ? across : sided;
        const double t = side * ((sided - arm) + sided * scfg.swing_twist) * w * 0.5, cs = cos(t), sn = sin(t);
        SvM3 U = {{cs, 0, sn}, {0, 1, 0}, {-sn, 0, cs}};
        for (int b = SV_SPINE1; b <= SV_SPINE2; b++) {
            SvXf wb, lb;
            sv_load(c, sv.world[b], &wb);
            sv_load(c, sv.slot[b] + 0x20, &lb);
            SvM3 Wm, Wi, Lm, tmp, newL;
            sv_m3_of(&wb, Wm), sv_m3_of(&lb, Lm);
            if (!sv_m3_inv(Wm, Wi)) continue;
            sv_m3_mul(U, Wm, tmp);
            sv_m3_mul(Wi, tmp, tmp);
            sv_m3_mul(Lm, tmp, newL);
            for (int r = 0; r < 3; r++)
                for (int k = 0; k < 3; k++) lb.m[r][k] = newL[r][k];
            sv_bone_write(c, sv.model, sv.id[b], &lb);
        }
    }
    const double yaw = survivors_swing_yaw, down = scfg.swing_down * 3.14159265358979 / 180;
    /* his forward (sin yaw, 0, cos yaw), his left (cos yaw, 0, -sin yaw): the model's +x is his left */
    const double fwd[3] = {sin(yaw), 0, cos(yaw)}, left[3] = {cos(yaw), 0, -sin(yaw)};
    double target[3];
    for (int i = 0; i < 3; i++) target[i] = (cos(ang) * fwd[i] + sin(ang) * left[i]) * cos(down);
    target[1] = -sin(down);
    int axis[2] = {0, 0};
    double sign[2] = {1, 1};
    for (int b = 0; b < 2; b++) {   /* (the upper arm toward the forearm's joint, the forearm toward the wrist's: from the world
           entries, one frame's, so the bone's turn and its child's place agree whatever the pose) */
        SvXf wb, wc;
        sv_load(c, sv.world[b ? SV_ARM2 : SV_ARM1], &wb);
        sv_load(c, sv.world[b ? SV_WRIST : SV_ARM2], &wc);
        const double d[3] = {wc.m[0][3] - wb.m[0][3], wc.m[1][3] - wb.m[1][3], wc.m[2][3] - wb.m[2][3]};
        double best = 0;
        for (int k = 0; k < 3; k++) {
            const double cl = sqrt(wb.m[0][k] * wb.m[0][k] + wb.m[1][k] * wb.m[1][k] + wb.m[2][k] * wb.m[2][k]);
            const double dot = cl > 1e-9 ? (wb.m[0][k] * d[0] + wb.m[1][k] * d[1] + wb.m[2][k] * d[2]) / cl : 0;
            if (fabs(dot) > fabs(best)) best = dot, axis[b] = k, sign[b] = dot < 0 ? -1 : 1;
        }
        static int told;
        if (told < 2 && phase < 0.1) told++, hos_log("survivors: swing: %s along its own %c%c (%.3f m to the next joint)",
                                                     b ? "forearm" : "upper arm", sign[b] < 0 ? '-' : '+', 'X' + axis[b], fabs(best));
    }
    SvXf parent_w, l1, l2;
    sv_load(c, sv.world[SV_CLAV], &parent_w);
    sv_load(c, sv.slot[SV_ARM1] + 0x20, &l1);
    sv_load(c, sv.slot[SV_ARM2] + 0x20, &l2);
    SvM3 P, Pi, L1, L2, W1, R;
    sv_m3_of(&parent_w, P), sv_m3_of(&l1, L1), sv_m3_of(&l2, L2);
    if (!sv_m3_inv(P, Pi)) return;
    for (int bone = 0; bone < 2; bone++) {   /* (the upper arm, then the forearm under it, each pointed along the blend) */
        SvM3 L, Wb;
        memcpy(L, bone ? L2 : L1, sizeof L);
        sv_m3_mul(bone ? W1 : P, L, Wb);
        const int ax = axis[bone];
        const double now_dir[3] = {Wb[0][ax] * sign[bone], Wb[1][ax] * sign[bone], Wb[2][ax] * sign[bone]};
        const double nl = sqrt(now_dir[0] * now_dir[0] + now_dir[1] * now_dir[1] + now_dir[2] * now_dir[2]);
        if (nl < 1e-9) return;
        double want[3];
        for (int i = 0; i < 3; i++) want[i] = now_dir[i] / nl * (1 - w) + target[i] * w;
        sv_between(now_dir, want, R);
        SvM3 RW, parent_inv, newL;
        sv_m3_mul(R, Wb, RW);   /* (the bone's new world turn) */
        if (bone) {
            if (!sv_m3_inv(W1, parent_inv)) return;
        } else {
            memcpy(parent_inv, Pi, sizeof parent_inv);
        }
        sv_m3_mul(parent_inv, RW, newL);
        SvXf out = bone ? l2 : l1;
        for (int r = 0; r < 3; r++)
            for (int k = 0; k < 3; k++) out.m[r][k] = newL[r][k];
        sv_bone_write(c, sv.model, sv.id[bone ? SV_ARM2 : SV_ARM1], &out);
        if (!bone) memcpy(W1, RW, sizeof W1);
    }
    if (phase > 0.12 && phase < 0.75) {   /* (the trail: the animation's WeaponBlur hold event, type 16, on in Link's main AS
           slot while the blade sweeps: bit 16 of the hold-event mask at the slot node's +0x40, the node [entry 0 +0x58] of the
           slot table [[[[actor+0x270]+0x40]+0x18]+0x18] (entries [+0x20], 0x48 each). The AS writes the mask each frame
           before the late bone pass; set here, after it (notes/ghidra/link-sword-attack.md "Trail": the switch is a guess) */
        const uint64_t comps = recomp_load64(c, sv.actor + 0x270), c8 = sv_plausible(comps + 0x40, 8) ? recomp_load64(c, comps + 0x40) : 0;
        const uint64_t t1 = sv_plausible(c8 + 0x18, 8) ? recomp_load64(c, c8 + 0x18) : 0;
        const uint64_t table = sv_plausible(t1 + 0x18, 8) ? recomp_load64(c, t1 + 0x18) : 0;
        const uint64_t entries = sv_plausible(table + 0x20, 8) && recomp_load32(c, table + 0x18) ? recomp_load64(c, table + 0x20) : 0;
        /* (the mask itself: [entry 0 +8] +0x120, found live 2026-11-30 (slot_dump/blur_diff probes): 0x006b0000 in every CutS1
           sample, 0x00040000 idle; bit 16 WeaponBlur. The Ghidra path's [entry+0x58] held -1) */
        const uint64_t holder = sv_plausible(entries + 8, 8) ? recomp_load64(c, entries + 8) : 0, node = holder ? holder + 0x120 - 0x40 : 0;
        if (scfg.swing_trail == 2 && sv_plausible(node + 0x40, 4)) {   /* (2: the old hold-event experiment; it is not the switch) */
            const uint32_t mask = recomp_load32(c, node + 0x40);
            if ((mask & scfg.swing_trail_bits) != scfg.swing_trail_bits) recomp_store32(c, node + 0x40, mask | scfg.swing_trail_bits);
            static int told;
            if (told < 3) told++, hos_log("survivors: swing: trail bit set on the AS slot node %#llx (mask was %#x)", (unsigned long long)node, mask);
        }
    }
    if (fabs(scfg.swing_scale - 1) > 1e-3) {   /* (the sword's size: its bone scaled, so the blade and its trail grow) */
        SvXf wl;
        sv_load(c, sv.slot[SV_WEAPON] + 0x20, &wl);
        for (int r = 0; r < 3; r++)
            for (int k = 0; k < 3; k++) wl.m[r][k] *= scfg.swing_scale;
        sv_bone_write(c, sv.model, sv.id[SV_WEAPON], &wl);
    }
    {   /* (the reach: his hand's distance from his feet on the ground (its world entry, last frame's) plus the blade, the most
           this swing) */
        SvXf hw;
        sv_load(c, sv.world[SV_WEAPON], &hw);
        const double hx = hw.m[0][3] + sv_ld(c, sv.origin) - survivors_link_pos[0], hz = hw.m[2][3] + sv_ld(c, sv.origin + 8) - survivors_link_pos[2];
        const double reach = hypot(hx, hz) + scfg.swing_blade * scfg.swing_scale;
        static int64_t for_swing;
        const int64_t swing = __atomic_load_n(&survivors_swing_at, __ATOMIC_ACQUIRE);
        if (for_swing != swing) for_swing = swing, survivors_reach = 0;
        if (reach < 20 && reach > survivors_reach) survivors_reach = (float)reach;
        static int told;
        if (phase > 0.5 && told < 3 && for_swing == swing) {
            static int64_t told_for;
            if (told_for != swing) told_for = swing, told++, hos_log("survivors: swing: reach %.2f m (hand %.2f m + blade)", survivors_reach, hypot(hx, hz));
        }
    }
    for (int i = SV_ARM1; i <= SV_ARM2; i++)
        for (int k = 0; k < 12; k++) sv_last[i][k] = sv_ld(c, sv.slot[i] + 0x20 + (k / 3) * 16 + (k % 3) * 4);
    sv_owned = 1;
    static int told;
    if (!told++) hos_log("survivors: swing: the arm posed after the late bone pass");
}

/* ((Survivors) The swing's trail: the game's sword blur, started as its controller starts it (notes/ghidra/link-sword-attack.md
   "Trail", Ghidra read, 2026-11-30): the ELink key "Blur_Default" (main+0x3cc18be; its asset Wpn_Sword_Slash_00) emitted
   through f_8045fd50 (x0 an ELink component [actor+0x270]+0x68, x1 a char** of the key, x2 the 8-byte handle out, w3 0:
   the effect alone); the handle (u8 pool, s16 index at +2, u32 serial at +4) names the instance
   [[0x84c9e260]+pool*8] + [[0x84c9e268]+pool*8] * index, whose +0x20 is the serial while it lives; the controller then
   sets its flags +0x1ac |= 0x424 and fills its EventCommonArg [inst+0x1c8]: the owner through f_800dc960(arg+8, owner),
   the blur's length at +0x28, the blur slot at +0x2c. Stopped with f_807ec120(&handle). From Link's update: started when a
   swing's slash begins, stopped when it ends. Each step logged for the first swings */
static uint8_t sv_trail_handle[8];
static int sv_trail_on;
static int64_t sv_trail_swing;
uint64_t sv_guest_call(Ctx *c, uint64_t fn, uint64_t x0, uint64_t x1, uint64_t x2, uint64_t x3) {
    const A64Fn f = a64_lookup(fn);
    if (!f) return ~0ULL;
    const Ctx saved = *c;
    c->x[0] = x0, c->x[1] = x1, c->x[2] = x2, c->x[3] = x3;
    f(c);
    const uint64_t r = c->x[0];
    *c = saved;
    return r;
}
void survivors_trail_tick(Ctx *c, uint64_t actor, uint64_t components) {
    static int told;
    const double phase = survivors_swing_phase();
    double w, sweep;
    const int slash = phase >= 0 && survivors_swing_curve(phase, &w, &sweep);
    const int64_t swing = __atomic_load_n(&survivors_swing_at, __ATOMIC_ACQUIRE);
    const uint64_t sp = (c->x[31] - 0x100) & ~15ULL;
    if (sv_trail_on && (!slash || swing != sv_trail_swing)) {   /* (the slash over: stopped) */
        for (int i = 0; i < 8; i++) recomp_store8_sp(c, sp + i, sv_trail_handle[i]);
        Ctx call = *c;
        call.x[31] = sp - 0x40;
        sv_guest_call(&call, 0x807ec120ULL, sp, 0, 0, 0);
        sv_trail_on = 0;
        if (told < 12) told++, hos_log("survivors: trail: stopped");
    }
    if (!slash || !scfg.swing_trail || sv_trail_on || swing == sv_trail_swing) return;
    sv_trail_swing = swing;
    const uint64_t elink = recomp_load64(c, components + 0x68);
    if (!sv_plausible(elink, 8)) {
        if (told < 12) told++, hos_log("survivors: trail: no ELink component (%#llx)", (unsigned long long)elink);
        return;
    }
    const uint64_t key = 0x83ce18beULL;   /* (main+0x3cc18be) */
    char k[16] = "";
    for (int i = 0; i < 15; i++) k[i] = (char)recomp_load8(c, key + (uint64_t)i);
    recomp_store64_sp(c, sp, key);
    for (int i = 0; i < 8; i++) recomp_store8_sp(c, sp + 16 + i, 0xff);
    Ctx call = *c;
    call.x[31] = sp - 0x40;
    const uint64_t r = sv_guest_call(&call, 0x8045fd50ULL, elink, sp, sp + 16, 0);
    for (int i = 0; i < 8; i++) sv_trail_handle[i] = recomp_load8(c, sp + 16 + i);
    const uint8_t pool = sv_trail_handle[0];
    int16_t index;
    uint32_t serial;
    memcpy(&index, sv_trail_handle + 2, 2), memcpy(&serial, sv_trail_handle + 4, 4);
    const uint64_t bases = recomp_load64(c, 0x84c9e260ULL), strides = recomp_load64(c, 0x84c9e268ULL);
    const uint64_t base = pool != 0xff && sv_plausible(bases + pool * 8u, 8) ? recomp_load64(c, bases + pool * 8u) : 0;
    const uint64_t stride = pool != 0xff && sv_plausible(strides + pool * 8u, 8) ? recomp_load64(c, strides + pool * 8u) : 0;
    const uint64_t inst = base + stride * (uint64_t)(int64_t)index;
    const int live = base && sv_plausible(inst + 0x1d0, 8) && recomp_load32(c, inst + 0x20) == serial;
    uint64_t arg = 0;
    if (live) {
        recomp_store32(c, inst + 0x1ac, recomp_load32(c, inst + 0x1ac) | 0x424);
        arg = recomp_load64(c, inst + 0x1c8);
        if (sv_plausible(arg + 0x30, 8)) {
            Ctx call2 = *c;
            call2.x[31] = sp - 0x40;
            sv_guest_call(&call2, 0x800dc960ULL, arg + 8, actor, 0, 0);
            const float len = (float)(scfg.swing_blade * scfg.swing_scale);
            uint32_t bits;
            memcpy(&bits, &len, 4);
            recomp_store32(c, arg + 0x28, bits);
            recomp_store32(c, arg + 0x2c, 0);
        }
    }
    sv_trail_on = pool != 0xff;
    if (told < 12) {
        told++;
        hos_log("survivors: trail: key \"%s\" on ELink %#llx: emit %#llx, handle pool %u index %d serial %#x; tables %#llx %#llx, "
                "instance %#llx %s (its +0x20 %#x), arg %#llx", k, (unsigned long long)elink, (unsigned long long)r, pool, index,
                serial, (unsigned long long)bases, (unsigned long long)strides, (unsigned long long)inst, live ? "live" : "NOT live",
                base ? recomp_load32(c, inst + 0x20) : 0, (unsigned long long)arg);
    }
}

// The game's own slash: its blur's length (notes/ghidra/link-sword-attack.md "Trail") times swing_scale, set once as each starts
static volatile float sv_blade_len;
static void sv_blur_grow(Ctx *c, uint64_t blur) {
    static uint32_t grown[3];
    for (int i = 0; i < 3; i++) {
        const uint64_t h = blur + 0xd8 + (uint64_t)i * 0x18;
        const uint32_t low = recomp_load32(c, h), serial = recomp_load32(c, h + 4);
        const int8_t pool = (int8_t)(low & 0xff);
        const int16_t index = (int16_t)(low >> 16);
        if (index == -1 || pool < 0 || serial == grown[i]) continue;
        const uint64_t bases = recomp_load64(c, 0x84c9e260ULL), strides = recomp_load64(c, 0x84c9e268ULL);
        if (!sv_plausible(bases + pool * 8u, 8) || !sv_plausible(strides + pool * 8u, 8)) continue;
        const uint64_t inst = recomp_load64(c, bases + pool * 8u) + recomp_load64(c, strides + pool * 8u) * (uint64_t)(int64_t)index;
        if (!sv_plausible(inst + 0x1d0, 8) || recomp_load32(c, inst + 0x20) != serial) continue;
        const uint64_t arg = recomp_load64(c, inst + 0x1c8);
        if (!sv_plausible(arg + 0x30, 8)) continue;
        grown[i] = serial;
        const float was = sv_ld(c, arg + 0x28), len = (float)(was * scfg.swing_scale);
        if (!(was > 0.01f && was < 20)) continue;
        uint32_t bits;
        memcpy(&bits, &len, 4);
        recomp_store32(c, arg + 0x28, bits);
        sv_blade_len = len;
        static int told;
        if (told < 12) told++, hos_log("survivors: slash: the game's trail %d made %.2f m, from %.2f m", i, len, was);
    }
}
// nx2/oot_patches.py STRAFE_HOOKS: the sword-blur controller f_804da430, x0 the blur component, +0x18 its actor
int hos_sv_blur(Ctx *c) {
    static __thread int inside;
    const uint64_t blur = c->x[0];
    if (inside || scfg.attack_style || !hos_survivors_arena() || !sv_plausible(blur + 0x120, 8)) return 0;
    if (recomp_load64(c, blur + 0x18) != topdown_actor) return 0;
    const A64Fn controller = a64_lookup(0x804da430ULL);
    if (!controller) return 0;
    inside = 1;
    controller(c);
    inside = 0;
    sv_blur_grow(c, blur);
    return 1;
}
// The hits' reach: the hand's furthest from Link in the last slash, plus the trail's length
void survivors_slash_tick(Ctx *c) {
    static int64_t slash;
    static double hand;
    if (scfg.attack_style || !sv.valid || sv_blade_len <= 0) return;
    const int64_t id = survivors_swing_id();
    if (id != slash) slash = id, hand = 0;
    if (survivors_swing_phase() < 0) return;
    SvXf hw;
    sv_load(c, sv.world[SV_WEAPON], &hw);
    const double hx = hw.m[0][3] + sv_ld(c, sv.origin) - survivors_link_pos[0], hz = hw.m[2][3] + sv_ld(c, sv.origin + 8) - survivors_link_pos[2];
    const double d = hypot(hx, hz);
    if (d < 2 && d > hand) {
        hand = d;
        survivors_reach = (float)(hand + sv_blade_len);
    }
}

/* ((Survivors) nx2/oot_patches.py patch_after_anim: after every model's late bone pass (hundreds a frame): the cheapest
   checks first, then Link's sword arm posed while a swing of the host's own runs (survivors_swing_pose) */
void hos_oot_after_anim(Ctx *c) {
#if defined(_WIN32) || defined(__linux__)
    if (!scfg.attack_style || !sv.valid || survivors_swing_phase() < 0 || !hos_survivors_arena()) return;
    if (!TryAcquireSRWLockExclusive(&sv_lock)) return;
    if (sv.valid) survivors_swing_pose(c);
    ReleaseSRWLockExclusive(&sv_lock);
#else
    (void)c;
#endif
}
