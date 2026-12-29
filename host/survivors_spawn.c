#include "survivors.h"

/* ((Survivors) Enemies around Link in the arena, through the game's own create (f_80392a70, main+0x372a70), with the
   arguments the game's enemy spawner gives it (f_832b1660, main+0x3291660; notes: actor-spawn.md). The settings' spawn
   list taken in turn, spawn_every seconds apart, at most spawn_max (each count from a change of the settings), the first
   spawn_first seconds after Link is first seen on a map. Each on a ring ring_min to ring_max metres round Link at a
   random angle, 1 m over his feet. Each try logs "survivors: spawn". On the game's thread, from the player's update. */
#define OOT_ACTORMGR_SLOT 0x84c9f3e0ULL   /* ActorMgr, as f_80c36870 loads it */
/* the game's create (f_80392a70) for the actor name at pos, with the enemy spawner's arguments; 1 when it returned 1 */
int survivors_create(Ctx *c, const char *name, const float pos[3], float size) { return survivors_create_from(c, name, pos, size, 0, 0); }
static float create_yaw = NAN;   // survivors_create_turned: the turn about the up axis for the next create (NAN: the game's own)
int survivors_create_turned(Ctx *c, const char *name, const float pos[3], float size, float yaw) {
    create_yaw = yaw;
    const int ok = survivors_create_from(c, name, pos, size, 0, 0);
    create_yaw = NAN;
    return ok;
}
static const float *create_rot;   // survivors_create_rotated: the 3 x 3 turn for the next create (NULL: none)
int survivors_create_rotated(Ctx *c, const char *name, const float pos[3], float size, const float turn[3]) {
    const float cx = cosf(turn[0]), sx = sinf(turn[0]), cy = cosf(turn[1]), sy = sinf(turn[1]), cz = cosf(turn[2]), sz = sinf(turn[2]);
    // Rz * Ry * Rx, laid out as the yaw rows below; the order is make_dress_real.py rot_mat's, not read from the game
    const float r[9] = {cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx,
                        sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx,
                        -sy, cy * sx, cy * cx};
    create_rot = r;
    const int ok = survivors_create_from(c, name, pos, size, 0, 0);
    create_rot = NULL;
    return ok;
}
int survivors_create_from(Ctx *c, const char *name, const float pos[3], float size, uint64_t creator, uint64_t handle) {
    // it jumps between platforms its map links to it, and crashes with none
    if (!strcmp(name, "Enemy_MiddleBoss_Lizalfos")) {
        hos_log("survivors: create %s: refused, the arena has no platforms", name);
        return 0;
    }
    const uint64_t mgr = oot_singleton(c, OOT_ACTORMGR_SLOT);
    A64Fn create = a64_lookup(0x80392a70ULL);
    const uint64_t rot_at = recomp_load64(c, 0x84c9de00ULL), scale_at = recomp_load64(c, 0x84c9e0b8ULL);
    const uint64_t text_at = recomp_load64(c, 0x84c9dad0ULL);
    if (!mgr || !create || !rot_at || !scale_at || strlen(name) >= 0x40) {
        hos_log("survivors: create %s: not ready (mgr %#llx create %d rot %#llx scale %#llx)", name, (unsigned long long)mgr,
                create != 0, (unsigned long long)rot_at, (unsigned long long)scale_at);
        return 0;
    }
    float rot[9], scale[3];
    memcpy(rot, A64_PTR(rot_at), sizeof rot);
    if (create_yaw == create_yaw) {   // (a turn about y; the 3 x 3 rows as the game's identity holds them)
        const float s = sinf(create_yaw), co = cosf(create_yaw);
        const float r[9] = {co, 0, s, 0, 1, 0, -s, 0, co};
        memcpy(rot, r, sizeof r);
    }
    if (create_rot) memcpy(rot, create_rot, sizeof rot);
    memcpy(scale, A64_PTR(scale_at), sizeof scale);
    for (int k = 0; k < 3; k++) scale[k] *= size;
    const Ctx saved = *c;
    const uint64_t frame = (c->x[31] - 0x400) & ~0xfULL;
    const uint64_t status = frame + 0x40, resource = frame + 0x48, text = frame + 0x60, params = frame + 0x100;
    memset(A64_PTR(frame), 0, 0x200);
    recomp_store64_sp(c, frame + 0x20, 0x84bfee00ULL);
    recomp_store32_sp(c, status, 0xffffffffu);
    recomp_store64_sp(c, text, text + 0xc);   /* the name: its text, its buffer's size, the buffer */
    recomp_store32_sp(c, text + 8, 0x40);
    memcpy(A64_PTR(text + 0xc), name, strlen(name) + 1);
    uint8_t *p = A64_PTR(params);   /* the create parameters (actor-spawn.md "Create parameters") */
    memcpy(p + 0x00, pos, 12);
    memcpy(p + 0x0c, rot, 36);
    memcpy(p + 0x30, scale, 12);
    memcpy(p + 0x40, &text_at, 8);
    memcpy(p + 0x70, &creator, 8);   // the creator actor (notes/ghidra/actor-spawn.md +0x70); 0: none
    p[0x98] = 1;   /* (+0x48 stays 0, as the enemies' own spawner f_832b1660 (main+0x3291660) has it: f_80c36870's 0x10000 there
                      made the enemies fall through the ground and stand idle, 2026-11-30) */
    recomp_store64_sp(c, frame + 0x00, 0);          /* stack: the byte argument, */
    recomp_store64_sp(c, frame + 0x08, status);     /* the status, */
    recomp_store64_sp(c, frame + 0x10, resource);   /* the resource found */
    c->x[31] = frame;
    c->x[0] = mgr, c->x[1] = text, c->x[2] = params, c->x[3] = handle;   /* (a handle slot the game fills once the actor exists; 0 none) */
    c->x[4] = 1, c->x[5] = 0, c->x[6] = 0, c->x[7] = 0;   /* (x4 1 and no callback object: the enemy spawner's call) */
    create(c);
    const uint32_t ret = (uint32_t)c->x[0];
    *c = saved;
    // (a rupee of ours: the keeper gives it a life and counts it in the cap; the map's own rupees it leaves alone)
    if (ret == 1 && !strncmp(name, "Obj_Rupee_", 10)) survivors_actors_expect(name, pos);
    return ret == 1;
}
void oot_spawn_test(Ctx *c, uint64_t actor, int64_t now) {
    static int gen, done, nnames, in_field;
    static char names[16][0x40];
    static uint32_t rng = 0x9e3779b9u;
    char name[0x40];
    static int64_t next;
    int hos_sv_editor_on(void), survivors_editor_editing(void);   // (the level editor: no enemies while a level is edited)
    if (scfg.waves || hos_sv_editor_on() || survivors_editor_editing()) return;
    if (gen != scfg_gen) {   /* (the settings read again: the list and the count from the start) */
        gen = scfg_gen, nnames = 0, done = 0, next = 0, rng ^= (uint32_t)now;
        for (const char *p = scfg.spawn; *p && nnames < 16;) {
            while (*p == ' ') p++;
            const char *comma = strchr(p, ',');
            size_t n = comma ? (size_t)(comma - p) : strlen(p);
            while (n && p[n - 1] == ' ') n--;
            if (n && n < sizeof names[0]) memcpy(names[nnames], p, n), names[nnames][n] = 0, nnames++;
            p = comma ? comma + 1 : p + strlen(p);
        }
        if (nnames) hos_log("survivors: spawning %d kinds (%s first) every %d s, %s %d", nnames, names[0], scfg.spawn_every,
                            scfg.spawn_max ? "at most" : "no end:", scfg.spawn_max);
        in_field = 0;
    }
    if (!topdown_field || survivors_boss_room() || survivors_hub_live || survivors_hub_leaving()) {   // (a boss room: its own boss only, survivors_waves.c; the hub: none)
        in_field = 0;
        return;
    }
    if (!in_field) in_field = 1, next = now + (int64_t)scfg.spawn_first_s * 1000000000LL;   /* (into the field: the first after a while) */
    if (!nnames || (scfg.spawn_max && done >= scfg.spawn_max) || !actor || now < next || survivors_held) return;
    next = now + (int64_t)scfg.spawn_every * 1000000000LL;
    snprintf(name, sizeof name, "%s", names[done % nnames]);
    done++;
    float pos[3], link[3];
    memcpy(link, A64_PTR(actor + 0x31c), sizeof link);
    for (int tries = 0; tries < 8; tries++) {   /* (a ring round Link at a random angle, 1 m up, as the game's own enemy spawner
                                                   puts them; on the island floor its own ground, a place within reach of Link's) */
        memcpy(pos, link, sizeof pos);
        rng = rng * 1664525u + 1013904223u;
        const double angle = (rng >> 8) * (6.283185307 / 16777216.0);
        rng = rng * 1664525u + 1013904223u;
        const double radius = scfg.ring_min + (scfg.ring_max - scfg.ring_min) * (rng >> 8) / 16777216.0;
        pos[0] += (float)(radius * sin(angle)), pos[1] += 1.0f, pos[2] += (float)(radius * cos(angle));
        if (survivors_ground_place(link, pos, 1.0f)) break;
    }
    const int ok = survivors_create(c, name, pos, 1.0f);
    hos_log("survivors: spawn %d: %s at %.2f %.2f %.2f: %s", done, name, pos[0], pos[1], pos[2], ok ? "created" : "not created");
}
