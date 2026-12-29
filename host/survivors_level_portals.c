#include "survivors.h"
#include "../gpu/vk/survivors_select.h"

void rx_option_set(int id, int value);
int hos_oot_map_loading(Ctx *c);

#define LEVEL_PORTAL_REACH 1.8
#define LEVEL_PORTAL_BALL 1.15   // the walk-in ball's radius, as a multiple of the picture circle's
#define LEVEL_PORTAL_OUT 1.5   // metres outside the ball: where Link is put
#define LEVEL_PORTAL_BODY 1.2f   // metres of Link above his feet that count as inside the ball

typedef struct {
    const char *level, *actor, *music;   // music: a Sound/Resource/Stream file name without .bwav
    int layers;   // 0: music is one file; n: music_0 .. music_<n-1> mixed
    float x, floor_y, z;   // floor_y: floor_at(x, z) in make_chamber.py
    float size, yaw, up;   // written into the model each frame (the create call's scale is not used for these): yaw radians about up; up: metres over floor_y
    float mid_x, mid_z, front;   // model metres: the model point put over x, z; front: from that point to the face toward the room's middle
} LevelPortal;

static LevelPortal level_portals[] = {
    {"lostwoods", "Land_LostWood_WoodTunnel_A_05", "BGM_LostWood", 8, 18.20f, 99.931f, -10.47f, 0.72f, -1.0484f, 0.0f, -0.13f, 1.07f, 0.0f},
    {"deathmountain", "Land_FireTemple_00_Gate_A_03", "BGM_GoronCity", 0, 19.97f, 99.931f, 11.42f, 0.85f, -2.0903f, 0.0f, 0.01f, -0.05f, 1.2f},
    {"zorasdomain", "Land_Zora_GateEmblem_A_01", "BGM_ZoraDomain", 0, -0.056f, 99.931f, 23.0f, 1.4f, 1.5684f, 1.695f, 0.0f, 0.0f, 0.15f},
    {"well", "Land_Kakariko_WellParts_A_05", "BGM_BottomOfTheWell", 0, -20.42f, 99.931f, -11.63f, 0.85f, 1.0530f, 0.0f, 0.0f, -0.75f, 4.82f},
    {"colossus", "Land_SpiritTemple_Statue_B_01", "BGM_SpiritTemple_Loop", 0, -20.28f, 99.966f, 10.86f, 1.4f, 2.0625f, 0.0f, 0.0f, -0.37f, 0.9f},
    {"hyrulefield", "Land_LonLon_Gate_A_01", "BGM_SEQ_FIELDRM0", 0, -0.272f, 99.931f, -23.0f, 0.7f, 0.0118f, 0.0f, -0.48f, 0.01f, 0.33f},
};
enum { LEVEL_PORTALS = sizeof level_portals / sizeof *level_portals };

enum { PORTAL_BONES = 8 };
typedef struct {
    int themed, said;
    float at[3];   // where the actor was made
    int based[PORTAL_BONES];
    float orig[PORTAL_BONES][12], wrote[PORTAL_BONES][12];   // 3 columns then the place, 3 floats each
} PortalModel;

static volatile int made[LEVEL_PORTALS];
static PortalModel models[LEVEL_PORTALS];
static int64_t press_seen;
static int walked = -1;
static volatile int out_on;
static float out_to[2];

static void portal_store(Ctx *c, uint64_t a, float f) {
    uint32_t bits;
    memcpy(&bits, &f, 4);
    recomp_store32(c, a, bits);
}

static void portal_stand(Ctx *c, int i) {
    const LevelPortal *p = &level_portals[i];
    PortalModel *pm = &models[i];
    uint64_t found[2];
    char name[48];
    if (survivors_actors_named(c, p->actor, pm->at, 1.0f, found, 2) < 1) return;
    const uint64_t a = found[0];
    if (!sv_plausible(a + 0x31c, 0x30) || !sv_actor_name(c, a, name) || strcmp(name, p->actor)) return;
    int bones = 0;
    const uint64_t m = sv_model_worlds(c, a, &bones);   // looked up each frame: the model may be freed before the actor
    if (!m || bones < 1 || bones > PORTAL_BONES) {
        if (!(pm->said & 1)) pm->said |= 1, hos_log("survivors: hub: level portal %s: NOT sized (bones %s, count %d)", p->level, m ? "found" : "not found", bones);
        return;
    }
    for (int k = 0; k < bones; k++) {
        const uint64_t b = m + 0x40 * (uint64_t)k;
        float cur[12];
        for (int j = 0; j < 4; j++)
            for (int n = 0; n < 3; n++) cur[3 * j + n] = oot_load_float(c, b + 16 * (uint64_t)j + 4 * (uint64_t)n);
        if (pm->based[k] && !memcmp(cur, pm->wrote[k], sizeof cur)) continue;
        if (!sv_bone_sane(c, b)) {
            pm->based[k] = 0;
            continue;
        }
        memcpy(pm->orig[k], cur, sizeof cur), pm->based[k] = 1;
        if (!k) pm->said &= ~2;
    }
    if (!pm->based[0]) return;
    if (!(pm->said & 2))
        pm->said |= 2, hos_log("survivors: hub: level portal %s: %d bones, root place %.3f %.3f %.3f, actor place %.3f %.3f %.3f: sized %.4f, turned %.4f", p->level, bones,
                              pm->orig[0][9], pm->orig[0][10], pm->orig[0][11], oot_load_float(c, a + 0x31c), oot_load_float(c, a + 0x320), oot_load_float(c, a + 0x324), p->size, p->yaw);
    const float co = cosf(p->yaw) * p->size, si = sinf(p->yaw) * p->size, *root = pm->orig[0] + 9;
    for (int k = 0; k < bones; k++) {
        if (!pm->based[k]) continue;
        const float *o = pm->orig[k];
        float *w = pm->wrote[k];
        for (int j = 0; j < 3; j++) w[3 * j] = co * o[3 * j] + si * o[3 * j + 2], w[3 * j + 1] = p->size * o[3 * j + 1], w[3 * j + 2] = co * o[3 * j + 2] - si * o[3 * j];
        const float dx = o[9] - root[0] - p->mid_x, dy = o[10] - root[1], dz = o[11] - root[2] - p->mid_z;
        w[9] = root[0] + co * dx + si * dz + p->x - pm->at[0], w[10] = root[1] + p->size * dy + p->floor_y + p->up - pm->at[1], w[11] = root[2] + co * dz - si * dx + p->z - pm->at[2];
        const uint64_t b = m + 0x40 * (uint64_t)k;
        for (int j = 0; j < 4; j++)
            for (int n = 0; n < 3; n++) portal_store(c, b + 16 * (uint64_t)j + 4 * (uint64_t)n, w[3 * j + n]);
    }
}

static int level_index(const char *id) {
    for (int l = 0; l < SURVIVORS_LEVELS; l++)
        if (!strcmp(survivors_levels[l].id, id)) return l;
    return -1;
}

typedef struct {
    float x, y, z, radius;   // model metres: the middle of the model's gap, and the circle's radius
    int32_t tint;
} PortalPicture;
static const PortalPicture portal_pictures[LEVEL_PORTALS] = {
    {0.15f, 1.75f, 0.2f, 1.35f, 0x59ff66},
    {0.1f, 1.85f, 0.0f, 1.4f, 0xff6626},
    {0.6f, -0.05f, 0.0f, 0.85f, 0x4d99ff},
    {0.0f, 1.75f, -0.45f, 1.5f, 0x9959ff},
    {0.0f, 1.2f, 1.15f, 0.8f, 0xffbf4d},
    {0.25f, 2.65f, 0.0f, 1.9f, 0xe6f299},
};

static float picture_place(int i, float at[3]) {
    const LevelPortal *p = &level_portals[i];
    const PortalPicture *g = &portal_pictures[i];
    if (!models[i].themed) {
        at[0] = p->x, at[1] = p->floor_y + 1.3f, at[2] = p->z;
        return 1.3f;
    }
    const float co = cosf(p->yaw) * p->size, si = sinf(p->yaw) * p->size, dx = g->x - p->mid_x, dz = g->z - p->mid_z;   // Matches portal_stand
    at[0] = p->x + co * dx + si * dz, at[1] = p->floor_y + p->up + p->size * g->y, at[2] = p->z + co * dz - si * dx;
    return p->size * g->radius;
}

static double ball_distance(int i, const float link[3], float *radius) {
    float at[3];
    *radius = picture_place(i, at);
    const float y = at[1] < link[1] ? link[1] : at[1] > link[1] + LEVEL_PORTAL_BODY ? link[1] + LEVEL_PORTAL_BODY : at[1];
    return sqrt((double)(link[0] - at[0]) * (link[0] - at[0]) + (double)(y - at[1]) * (y - at[1]) + (double)(link[2] - at[2]) * (link[2] - at[2]));
}

static double press_distance(int i, const float link[3]) {
    float at[3];
    picture_place(i, at);
    return hypot(link[0] - at[0], link[2] - at[2]);
}

static int nearest(const float at[3], double *d_out) {
    int best = -1;
    double best_d = HUGE_VAL;
    for (int i = 0; i < LEVEL_PORTALS; i++) {
        const double d = press_distance(i, at);
        if (__atomic_load_n(&made[i], __ATOMIC_ACQUIRE) && d <= LEVEL_PORTAL_REACH && d < best_d && fabs(at[1] - level_portals[i].floor_y) <= 3.0) best = i, best_d = d;
    }
    *d_out = best_d;
    return best;
}

int survivors_level_portal_tune(const char *level, const char *v) {
    float t[5];
    if (sscanf(v, "%f , %f , %f , %f , %f", &t[0], &t[1], &t[2], &t[3], &t[4]) != 5 || !(t[2] > 0.001f && t[2] < 20.0f)) return 0;
    for (int i = 0; i < LEVEL_PORTALS; i++)
        if (!strcmp(level_portals[i].level, level)) {
            LevelPortal *p = &level_portals[i];
            p->x = t[0], p->z = t[1], p->size = t[2], p->yaw = t[3] * 3.14159265f / 180, p->up = t[4];
            return 1;
        }
    return 0;
}

void survivors_level_portals_forget(void) {
    for (int i = 0; i < LEVEL_PORTALS; i++) __atomic_store_n(&made[i], 0, __ATOMIC_RELEASE);
}

int survivors_level_portal_keep_out(float to[3]) {
    if (!__atomic_exchange_n(&out_on, 0, __ATOMIC_ACQ_REL)) return 0;
    to[0] = out_to[0], to[2] = out_to[1];
    return 1;
}

static void walk_in(const float at[3]) {
    float radius;
    if (walked >= 0) {
        if (ball_distance(walked, at, &radius) > radius * LEVEL_PORTAL_BALL + 0.7) walked = -1;
        return;
    }
    if (survivors_shop_open()) return;
    for (int i = 0; i < LEVEL_PORTALS; i++) {
        const LevelPortal *p = &level_portals[i];
        if (!__atomic_load_n(&made[i], __ATOMIC_ACQUIRE)) continue;
        const double d = ball_distance(i, at, &radius);
        if (d > radius * LEVEL_PORTAL_BALL) continue;
        float mid[3];
        picture_place(i, mid);
        const double r = hypot(mid[0], mid[2]), out = radius * LEVEL_PORTAL_BALL + LEVEL_PORTAL_OUT, k = r > out ? 1.0 - out / r : 0.0;
        walked = i;
        out_to[0] = (float)(mid[0] * k), out_to[1] = (float)(mid[2] * k);
        __atomic_store_n(&out_on, 1, __ATOMIC_RELEASE);
        rx_option_set(HOS_OPT_SURVIVORS_PICK, 2 + level_index(p->level));
        hos_log("survivors: hub: level portal %s walked into (%.2f m from the circle's middle %.1f %.1f %.1f, ball %.2f m): its difficulty page opens, Link is put at %.1f %.1f", p->level, d,
                mid[0], mid[1], mid[2], radius * LEVEL_PORTAL_BALL, out_to[0], out_to[1]);
        return;
    }
}

int survivors_level_portal_nearer(const float at[3], double other_d) {
    double d;
    return nearest(at, &d) >= 0 && d < other_d;
}

#define PORTAL_PICTURE_FULL 4.5   // metres from the circle's middle, flat: the picture shows whole
#define PORTAL_PICTURE_NONE 9.0
int survivors_level_portal_picture(MkwVkSurvivors *f) {
    const float at[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    int best = -1;
    double best_d = PORTAL_PICTURE_NONE;
    for (int i = 0; i < LEVEL_PORTALS; i++) {
        const double d = press_distance(i, at);
        if (__atomic_load_n(&made[i], __ATOMIC_ACQUIRE) && models[i].themed && d < best_d && fabs(at[1] - level_portals[i].floor_y) <= 3.0) best = i, best_d = d;
    }
    if (best < 0) return 0;
    const LevelPortal *p = &level_portals[best];
    const PortalPicture *g = &portal_pictures[best];
    f->portal_radius = picture_place(best, f->portal_at);
    const double k = (PORTAL_PICTURE_NONE - best_d) / (PORTAL_PICTURE_NONE - PORTAL_PICTURE_FULL);
    f->portal_alpha = (float)(k > 1 ? 1 : k);
    f->portal_level = level_index(p->level), f->portal_tint = g->tint;
    return f->portal_alpha > 0 && f->portal_level >= 0;
}

#define PORTAL_MUSIC_START 15.0   // metres from the portal's spot, flat: the music begins
#define PORTAL_MUSIC_FULL 3.0   // metres: the music is at its full level
int survivors_level_portal_count(void) { return LEVEL_PORTALS; }

const char *survivors_level_portal_music(int i, int *layers) {
    *layers = level_portals[i].layers;
    return level_portals[i].music;
}

float survivors_level_portal_music_want(int i) {
    const LevelPortal *p = &level_portals[i];
    if (!survivors_hub_live || !p->music || !__atomic_load_n(&made[i], __ATOMIC_ACQUIRE)) return 0.0f;
    const float at[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    if (fabs(at[1] - p->floor_y) > 3.0) return 0.0f;
    const double t = (PORTAL_MUSIC_START - hypot(at[0] - p->x, at[2] - p->z)) / (PORTAL_MUSIC_START - PORTAL_MUSIC_FULL);
    return t <= 0 ? 0.0f : t >= 1 ? 1.0f : (float)(t * t);
}

int survivors_level_portal_near(void) {
    const float at[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    double d;
    return survivors_hub_live && nearest(at, &d) >= 0;
}

void survivors_level_portals_tick(Ctx *c, int arrived_now, const float portal[3]) {
    const int64_t pressed = __atomic_load_n(&survivors_interact_at, __ATOMIC_ACQUIRE);
    if (arrived_now) {
        press_seen = pressed, walked = -1;
        __atomic_store_n(&out_on, 0, __ATOMIC_RELEASE);
        for (int i = 0; i < LEVEL_PORTALS; i++) {
            const LevelPortal *p = &level_portals[i];
            const float at[3] = {p->x, p->floor_y + p->up, p->z};
            const int listed = level_index(p->level) >= 0, known = listed && survivors_level_open(level_index(p->level));
            int ok = known && survivors_create(c, p->actor, at, 1.0f);
            memset(&models[i], 0, sizeof models[i]);
            models[i].themed = ok;
            memcpy(models[i].at, at, sizeof at);
            hos_log("survivors: hub: level portal %s (%s) at %.3f %.3f %.3f: %s", p->level, p->actor, at[0], at[1], at[2],
                    ok ? "made" : listed && !known ? "locked, not made (the level before it is not won)" : "NOT made");
            if (known && !ok) {
                const float spot[3] = {p->x, p->floor_y, p->z};
                ok = survivors_create(c, SV_PORTAL_ACTOR, spot, 1.0f);
                hos_log("survivors: hub: level portal %s (%s, in place of %s) at %.3f %.3f %.3f: %s", p->level, SV_PORTAL_ACTOR, p->actor, spot[0], spot[1], spot[2], ok ? "made" : "NOT made");
            }
            __atomic_store_n(&made[i], ok, __ATOMIC_RELEASE);
        }
        return;
    }
    if (!hos_oot_map_loading(c))
        for (int i = 0; i < LEVEL_PORTALS; i++)
            if (models[i].themed && __atomic_load_n(&made[i], __ATOMIC_ACQUIRE)) portal_stand(c, i);
    const float at[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    walk_in(at);
    if (pressed == press_seen) return;
    press_seen = pressed;
    if (survivors_shop_open() || walked >= 0) return;
    double d;
    const int i = nearest(at, &d);
    if (i < 0) return;
    if (d >= survivors_sage_distance(at) || d >= hypot(at[0] - portal[0], at[2] - portal[2]) || survivors_pedestal_nearer(at, d)) return;
    rx_option_set(HOS_OPT_SURVIVORS_PICK, 2 + level_index(level_portals[i].level));
    hos_log("survivors: hub: level portal %s pressed (Link %.1f m from it): its difficulty page opens", level_portals[i].level, d);
}
