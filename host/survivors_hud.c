#include "survivors.h"

static SRWLOCK hud_lock = SRWLOCK_INIT;
static MkwVkSurvivors hud_now;
static int hud_on;
static int64_t hud_at;
int hos_survivors_hud(MkwVkSurvivors *out) {
    AcquireSRWLockShared(&hud_lock);
    *out = hud_now;
    const int on = hud_on;
    const int64_t at = hud_at;
    ReleaseSRWLockShared(&hud_lock);
    if (hos_now_ns() - at >= 1000000000LL) out->cut_on = 0;
    return on && hos_now_ns() - at < 100000000LL;
}
#if defined(_WIN32) || defined(__linux__)
typedef struct {
    float V[12];
    double p00, p11, x0, y0, z0, yaw;
} SvPlane;
// r along the direction yaw + o, s across it; metres
static int sv_plane_ndc(const SvPlane *p, double o, double r, double s, float out[2]) {
    const double a = p->yaw + o, ux = sin(a), uz = cos(a);
    const double x = p->x0 + r * ux + s * uz, y = p->y0, z = p->z0 + r * uz - s * ux;
    const float *V = p->V;
    const double ex = V[0] * x + V[1] * y + V[2] * z + V[3], ey = V[4] * x + V[5] * y + V[6] * z + V[7];
    const double ez = V[8] * x + V[9] * y + V[10] * z + V[11];
    if (ez > -0.05) return 0;
    out[0] = (float)(p->p00 * ex / -ez), out[1] = (float)(p->p11 * ey / -ez);
    return 1;
}
static int sv_point_ndc(SvPlane *p, const float pos[3], double up, float out[2]) {
    p->x0 = pos[0], p->y0 = pos[1] + up, p->z0 = pos[2];
    return sv_plane_ndc(p, 0, 0, 0, out);
}
static int sv_shape(const SvPlane *p, double o, double R, const double (*k)[2], int n, float (*out)[2]) {
    for (int i = 0; i < n; i++)
        if (!sv_plane_ndc(p, o, k[i][0] * R, k[i][1] * R, out[i])) return 0;
    return 1;
}
static int sv_camera(Ctx *c, uint64_t view_m, SvPlane *p) {
    const uint64_t singleton = recomp_load64(c, 0x84ca6bc0ULL);
    const uint64_t manager = singleton ? recomp_load64(c, singleton) : 0;
    const uint64_t cameras = manager && recomp_load32(c, manager + 32) ? recomp_load64(c, manager + 40) : 0;
    const uint64_t camera = cameras ? recomp_load64(c, cameras) : 0;
    const uint64_t proj = camera ? recomp_load64(c, camera + 0x80) : 0;   // notes/ghidra/camera-view-render.md: camera +0x80
    if (!sv_plausible(proj + 0xb0, 4)) return 0;
    const double tan_half = oot_load_float(c, proj + 0xac), aspect = oot_load_float(c, proj + 0xb0);
    if (!(tan_half > 0.01 && tan_half < 100 && aspect > 0.1 && aspect < 10)) return 0;
    p->p11 = 1 / tan_half, p->p00 = p->p11 / aspect;
    for (int i = 0; i < 12; i++) p->V[i] = oot_load_float(c, view_m + 4 * (uint64_t)i);
    return 1;
}
static int sv_token_last = -1;
static void sv_token_pop(MkwVkSurvivors *f, int64_t now) {
    static int64_t at;
    const int n = survivors_purse_held(SURVIVORS_MEDALLIONS);
    if (sv_token_last >= 0 && n > sv_token_last) at = now;
    sv_token_last = n;
    const double t = at ? (now - at) * 1e-9 : 99;
    if (t >= 2.5) return;
    f->token_pop_alpha = (float)(t < 0.2 ? t / 0.2 : t > 2.0 ? (2.5 - t) / 0.5 : 1.0);
    f->token_pop_count = n;
}
static int survivors_sword_build(SvPlane p, double phase, MkwVkSurvivors *f) {
    p.x0 = survivors_link_pos[0], p.y0 = survivors_link_pos[1] + 0.6, p.z0 = survivors_link_pos[2], p.yaw = survivors_swing_yaw;
    double w, sweep;
    survivors_swing_curve(phase, &w, &sweep);
    const double pi = 3.14159265358979, half = scfg.swing_arc * 0.5 * pi / 180, wind = scfg.swing_windup * pi / 180;
    const double side = scfg.swing_hand ? -1 : 1, R = survivors_reach > 0.3f ? survivors_reach : scfg.swing_range;   // as hos_oot_damage_entry
    const double b = survivors_blade_angle(sweep), o = side * b;
    static const double blade[5][2] = {{0.19, -0.035}, {0.88, -0.035}, {1.0, 0}, {0.88, 0.035}, {0.19, 0.035}};   // fractions of the reach
    static const double guard[4][2] = {{0.16, -0.08}, {0.19, -0.08}, {0.19, 0.08}, {0.16, 0.08}};
    static const double grip[4][2] = {{0.04, -0.02}, {0.16, -0.02}, {0.16, 0.02}, {0.04, 0.02}};
    if (!sv_shape(&p, o, R, blade, 5, f->blade) || !sv_shape(&p, o, R, guard, 4, f->guard) || !sv_shape(&p, o, R, grip, 4, f->grip)) return 0;
    f->alpha = (float)w;
    const double back = fmin(75 * pi / 180, half + wind - b);   // radians of trail behind the blade
    if (back > 0.01) {
        const int n = MKWVK_SWORD_TRAIL;
        for (int i = 0; i < n; i++) {
            const double t = (double)i / (n - 1), oi = side * (b + back * t);
            if (!sv_plane_ndc(&p, oi, 0.3 * R, 0, f->trail_in[i]) || !sv_plane_ndc(&p, oi, R, 0, f->trail_out[i])) return 0;
            f->trail_alpha[i] = (float)(0.8 * w * pow(1 - t, 1.5));
        }
        f->trail_n = n;
    }
    return 1;
}
static void survivors_marks_build(SvPlane p, int64_t now, MkwVkSurvivors *f) {
    int hurt = 0, pops = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES && f->bar_n < MKWVK_SURV_BARS; i++) {
        const SvFoe *e = &sv_foes[i];
        if (!e->d || !e->enemy || e->dead || e->life >= e->max_life || e->max_life <= 0 || now - e->seen > 300000000LL) continue;
        hurt++;
        if (!sv_point_ndc(&p, e->pos, 2.2, f->bar[f->bar_n].at)) continue;
        const double since = (now - e->hit_at) * 1e-9;
        f->bar[f->bar_n].fill = (float)e->life / (float)e->max_life;
        f->bar[f->bar_n].flash = e->hit_at && since < 0.3 ? (float)(1 - since / 0.3) : 0.0f;
        f->bar_n++;
    }
    for (int i = 0; i < SV_POPS && f->pop_n < MKWVK_SURV_POPS; i++) {
        const double t = (now - sv_pops[i].at) * 1e-9 / 0.9;
        if (!sv_pops[i].at || t < 0 || t >= 1) continue;
        pops++;
        if (!sv_point_ndc(&p, sv_pops[i].pos, 2.6 + 1.2 * t, f->pop[f->pop_n].at)) continue;
        const double secs = t * 0.9;
        f->pop[f->pop_n].alpha = (float)(1 - t * t);
        f->pop[f->pop_n].amount = sv_pops[i].amount;
        f->pop[f->pop_n].burst = secs < 0.18 ? (float)(1 - secs / 0.18) : 0.0f;
        if (!sv_point_ndc(&p, sv_pops[i].pos, 1.0, f->pop[f->pop_n].burst_at)) f->pop[f->pop_n].burst = 0;
        f->pop_n++;
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    static int64_t told_at;
    static int told;
    if ((hurt || pops) && told < 30 && now - told_at > 2000000000LL) {
        told++, told_at = now;
        hos_log("survivors: marks: %d hurt enemies, %d bars (first at %.2f %.2f); %d damage numbers, %d drawn (first at %.2f %.2f)", hurt,
                f->bar_n, f->bar_n ? f->bar[0].at[0] : 0.0f, f->bar_n ? f->bar[0].at[1] : 0.0f, pops, f->pop_n,
                f->pop_n ? f->pop[0].at[0] : 0.0f, f->pop_n ? f->pop[0].at[1] : 0.0f);
    }
}
volatile float survivors_target[3];
volatile int64_t survivors_target_at;
static void survivors_target_find(SvPlane p, int64_t now) {
    double best = 1e30;
    float at[3], ndc[2];
    int found = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES; i++) {
        const SvFoe *e = &sv_foes[i];
        if (!e->d || !e->enemy || e->dead || now - e->seen > 300000000LL) continue;
        if (!sv_point_ndc(&p, e->pos, 1.0, ndc) || fabsf(ndc[0]) > 1 || fabsf(ndc[1]) > 1) continue;
        const double dx = e->pos[0] - survivors_link_pos[0], dz = e->pos[2] - survivors_link_pos[2], d2 = dx * dx + dz * dz;
        if (d2 < best) best = d2, memcpy(at, e->pos, sizeof at), found = 1;
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    if (!found) return;
    for (int i = 0; i < 3; i++) survivors_target[i] = at[i];
    survivors_target_at = now;
}
static const SvPlane *sv_hud_plane;
int survivors_ndc(const float pos[3], double up, float out[2]) {
    if (!sv_hud_plane) return 0;
    SvPlane p = *sv_hud_plane;
    return sv_point_ndc(&p, pos, up, out);
}
void survivors_hud_tick(Ctx *c, uint64_t view_m) {
    MkwVkSurvivors f;
    memset(&f, 0, sizeof f);
    SvPlane p;
    memset(&p, 0, sizeof p);
    int on = 0;
    if (!hos_survivors_arena()) sv_token_last = -1;
    if (hos_survivors_arena() && (!survivors_hub_live || survivors_tutorial_on()) && sv_camera(c, view_m, &p)) {
        const double phase = survivors_swing_phase();
        f.sword = scfg.attack_style && phase >= 0 && survivors_sword_build(p, phase, &f);
        survivors_marks_build(p, hos_now_ns(), &f);
        survivors_target_find(p, hos_now_ns());
        survivors_xp_hud(&f, hos_now_ns());
        const double run_s = survivors_run_seconds();
        if (run_s >= 0 && survivors_boss_room_hud() != 0) f.clock_on = 1, f.clock_s = (float)run_s;
        sv_hud_plane = &p;
        survivors_levelup_hud(&f, hos_now_ns());
        survivors_chests_hud(&f);
        survivors_stick_hud(&f);
        survivors_perks_hud(&f, hos_now_ns());
        survivors_relics_hud(&f, hos_now_ns());
        sv_token_pop(&f, hos_now_ns());
        survivors_chase_hud();
        sv_hud_plane = NULL;
        survivors_pause_hud(&f);
        survivors_end_hud(&f);
        survivors_tutorial_hud(&f, hos_now_ns());
        on = f.tut_open || f.end_open || f.pause_open || f.sword || f.bar_n || f.pop_n || f.xp_on || f.lv_open || f.inv_n || f.chest_n || f.clock_on || f.stick_n || f.spin_alpha > 0 ||
             f.roll_max > 0 || f.token_pop_alpha > 0;
        int survivors_editor_editing(void);   // ((level editor) no Survivors HUD while a level is edited)
        if (survivors_editor_editing()) on = 0;
    } else if (survivors_hub_live) {
        int hos_oot_map_loading(Ctx *c);
        if (hos_survivors_arena() && sv_camera(c, view_m, &p)) {
            const double phase = survivors_swing_phase();
            f.sword = scfg.attack_style && phase >= 0 && survivors_sword_build(p, phase, &f);
            on |= f.sword;
        }
        if (!hos_oot_map_loading(c)) on |= survivors_shop_wallet(&f);
        on |= survivors_shop_hud(&f, hos_now_ns());
        if (!hos_oot_map_loading(c)) survivors_feat_note(&f, hos_now_ns());
        on |= f.hub_note[0] != 0;
        if (!hos_oot_map_loading(c)) on |= survivors_level_portal_picture(&f);
        on |= survivors_pause_hud(&f);
    }
    survivors_interact_hud(&f);
    on |= f.act_on;
    survivors_see_through_hud(&f);
    AcquireSRWLockExclusive(&hud_lock);
    hud_now = f, hud_on = on, hud_at = hos_now_ns();
    ReleaseSRWLockExclusive(&hud_lock);
}
#endif
