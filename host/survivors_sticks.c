#include "survivors.h"

#define STICK_ACTOR "Item_DekuStick"
#define STICK_MID 0.26f   // model metres along +z: the middle of Item_DekuStick (its mesh z -0.31..0.82)
#define STICK_FIND 40.0f   // metres round Link the census is searched for our sticks
#define STICK_MAKE_NS 1000000000LL   // between creates
#define STICK_MAKE_MAX 24   // creates in an arena visit with no stick found: then no more

typedef struct {
    uint64_t actor;
    int said;
    float asked[3];
} Stick;

static Stick sticks[MKWVK_SURV_STICKS];
static volatile int shown[MKWVK_SURV_STICKS];
static int64_t made_at;
static int made_n, ever_found, gave_up;

int survivors_stick_3d_shown(int k) { return k >= 0 && k < MKWVK_SURV_STICKS && __atomic_load_n(&shown[k], __ATOMIC_ACQUIRE); }

static void stick_store(Ctx *c, uint64_t a, float f) {
    uint32_t bits;
    memcpy(&bits, &f, 4);
    recomp_store32(c, a, bits);
}

// the actor's "move here next" place +0x358 and turn +0x364 (3x3 by rows), taken by its pose update main+0x136ae0
static int stick_pose(Ctx *c, Stick *s, int k, const float mid[3], const float link[3]) {
    char name[48];
    if (!sv_plausible(s->actor + 0x31c, 0x70) || !sv_actor_name(c, s->actor, name) || strcmp(name, STICK_ACTOR)) return 0;
    float ap[3], pending = oot_load_float(c, s->actor + 0x358);
    for (int i = 0; i < 3; i++) ap[i] = oot_load_float(c, s->actor + 0x31c + 4 * (uint64_t)i);
    if (!(s->said & 1)) {
        s->said |= 1;
        hos_log("survivors: deku stick %d: %#llx actor place %.3f %.3f %.3f, move-next %s", k, (unsigned long long)s->actor, ap[0], ap[1], ap[2],
                isnan(pending) ? "empty" : "set");
    } else if (!(s->said & 2)) {
        s->said |= 2;
        hos_log("survivors: deku stick %d: a frame after asking %.3f %.3f %.3f: actor place %.3f %.3f %.3f, move-next %s (%s)", k, s->asked[0], s->asked[1],
                s->asked[2], ap[0], ap[1], ap[2], isnan(pending) ? "taken" : "NOT taken",
                fabsf(ap[0] - s->asked[0]) + fabsf(ap[2] - s->asked[2]) < 0.05f ? "moved" : "NOT moved");
    }
    s->said |= 1;
    const int moved = (s->said & 1) && fabsf(ap[0] - s->asked[0]) + fabsf(ap[2] - s->asked[2]) < 0.05f;
    const double a = atan2((double)mid[0] - link[0], (double)mid[2] - link[2]);
    const double col[3][3] = {{-sin(a), 0, -cos(a)}, {0, 1, 0}, {cos(a), 0, -sin(a)}};   // model x, y, z: flat, its length along the circle
    for (int i = 0; i < 3; i++) {
        s->asked[i] = mid[i] - STICK_MID * (float)col[2][i];
        stick_store(c, s->actor + 0x358 + 4 * (uint64_t)i, s->asked[i]);
        for (int j = 0; j < 3; j++) stick_store(c, s->actor + 0x364 + 4 * (uint64_t)(3 * i + j), (float)col[j][i]);
    }
    return moved;   // 0 until the game has taken a move: the 2D stick draws meanwhile
}

static void stick_drop(Ctx *c, Stick *s, const char *why) {
    if (s->actor && !survivors_actor_leaving(s->actor)) survivors_actor_remove(c, s->actor, why);
    memset(s, 0, sizeof *s);
}

void survivors_sticks_tick(Ctx *c, int64_t now) {
    float at[MKWVK_SURV_STICKS][3];
    int fire = 0;
    const int n = hos_survivors_arena() ? survivors_stick_places(at, MKWVK_SURV_STICKS, &fire) : 0;
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    uint64_t found[16];
    int nf = 0;
    if (n > 0) {
        uint64_t got[16];
        char name[48];
        const int ng = survivors_actors_named(c, STICK_ACTOR, link, STICK_FIND, got, 16);
        for (int i = 0; i < ng; i++)
            if (sv_actor_name(c, got[i], name) && !strcmp(name, STICK_ACTOR) && !survivors_actor_leaving(got[i])) found[nf++] = got[i];
    }
    int have = 0;
    for (int k = 0; k < MKWVK_SURV_STICKS; k++) {
        Stick *s = &sticks[k];
        int listed = 0;
        for (int i = 0; i < nf && s->actor; i++)
            if (found[i] == s->actor) listed = 1, found[i] = found[--nf];
        if (s->actor && (!listed || k >= n)) {
            if (listed) stick_drop(c, s, "a Deku Stick past the weapon's count");
            else memset(s, 0, sizeof *s);
        }
        have += s->actor != 0;
    }
    for (int k = 0; k < n && nf > 0; k++) {
        Stick *s = &sticks[k];
        if (s->actor) continue;
        memset(s, 0, sizeof *s);
        s->actor = found[--nf], have++, ever_found = 1;
        static int told;
        if (told < 12) told++, hos_log("survivors: deku stick %d: actor %#llx found", k, (unsigned long long)s->actor);
    }
    for (int i = 0; i < nf; i++) survivors_actor_remove(c, found[i], "a Deku Stick past the weapon's count");
    if (!hos_survivors_arena()) made_n = ever_found = gave_up = 0;
    if (have < n && now - made_at > STICK_MAKE_NS && !gave_up) {
        if (made_n >= STICK_MAKE_MAX && !ever_found) {
            gave_up = 1;
            hos_log("survivors: deku stick: %d creates of %s and none found: no more (the 2D sticks stay)", made_n, STICK_ACTOR);
        } else {
            made_at = now;
            for (int k = 0; k < n; k++) {
                if (sticks[k].actor) continue;
                const int ok = survivors_create(c, STICK_ACTOR, at[k], 1.0f);
                made_n++;
                static int told;
                if (told < 12) told++, hos_log("survivors: deku stick %d: %s at %.1f %.1f %.1f: %s", k, STICK_ACTOR, at[k][0], at[k][1], at[k][2], ok ? "made" : "NOT made");
            }
        }
    }
    for (int k = 0; k < MKWVK_SURV_STICKS; k++) {
        Stick *s = &sticks[k];
        const int on = k < n && s->actor && stick_pose(c, s, k, at[k], link);
        __atomic_store_n(&shown[k], on, __ATOMIC_RELEASE);
    }
}
