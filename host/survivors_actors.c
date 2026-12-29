#include "survivors.h"
#include <stdarg.h>

/* ((Survivors) The actor keeper. Every actor the game has, counted from its slot pool on Link's update (a census every
   AK_CENSUS_NS): each actor's own 0x60-byte slot is [actor+0x1b0], the slot's +0x40 names the actor back and +0x48 holds
   its id. The walk goes both ways from Link's slot, an actor counted only when its +0x1b0 names the slot back, and stops
   AK_GAP empty slots past the farthest actor it has ever found that way. (The walks before went on from Link's slot only
   and missed every actor in the slots before his: 85 of 265 in Lost Woods, 2026-12-04.)
   Link's own item pool: the map makes 20 bombs, 20 seeds, a boomerang, a Din's Fire field and about 35 other items for
   him before Link himself (all in the slots before his, seen 2026-12-04). Those are the game's: never counted, matched to a
   launch, removed or returned by survivors_actors_named. An item-kind actor in the first census after a map load (Link's
   slot changes) or a new run (survivors_run_gen) is one of them. (The first version removed and hit them: the game made
   them again every few seconds, 40 actors a cycle, and the bomb cap was always full.)
   What the keeper looks after: the weapons' actors a launch claimed (survivors_actors_own) and the rupees our creates made
   (survivors_actors_expect: the new rupee of that name a census finds near the place); the map's own rupees are left
   alone. A removed rupee is paid nothing: the second version paid its value as XP, and with survivors_xp.c's enemy drops
   coming again at old deaths (since fixed) the levels never stopped (2026-12-04).
   One way to remove an actor: the game's own request 9 (what an item's shootable update asks to remove itself), checked
   each census and asked again, AK_TRIES times, then logged as one that would not go.
   Lives, in the arena: an owned bomb gets a backup hit at AK_BOMB_FUSE_NS (survivors_combat.c, its own damage update) and
   goes at AK_BOMB_END_NS; an owned Din's Fire field (its ring is grown by then; it never removes itself) at AK_FIRE_NS; an
   owned seed or boomerang no launch or flight holds at AK_SHOT_LOOSE_NS, any at AK_SHOT_MAX_NS; rupees past rupee_life
   seconds, and the farthest past rupee_max, never one within pickup reach (both ours only). The lives run on
   the keeper's clock, which stops while the level-up cards show (the game almost stops then).
   Reads are range checks only, no VirtualQuery: with it a census took 20 to 60 ms (oot_sprint.c saw the same).
   A census line in the log every 10 s ("survivors: actors:"). notes/ghidra/enemy-damage-actors.md "Live actors". */

#define AK_SLOT 0x60ULL
#define AK_MAX 2048   // actors a census holds
#define AK_HASH 4096   // its index by actor (a power of two, twice AK_MAX)
#define AK_GAP 256   // empty slots in a row past the farthest actor found before the walk stops
#define AK_WALK_MAX 16384   // slots the walk covers one way at most
#define AK_CENSUS_NS 100000000LL
#define AK_LOG_NS 10000000000LL
#define AK_GOING 128   // removals asked and not yet seen done
#define AK_RETRY_NS 1000000000LL
#define AK_TRIES 3
#define AK_STUCK_NS 30000000000LL   // one that would not go is asked again after this long (by whatever asked first)
#define AK_OWN 128   // claims not yet taken into a census
#define AK_BOMBS 64
#define AK_BOMB_FUSE_NS 10000000000LL   // an owned bomb not blown up by then gets a hit (survivors_bomb_fuse_done)
#define AK_BOMB_END_NS 13000000000LL   // a bombchu goes then (it runs 12 s at most, CHU_STEER_NS); a bomb goes at its blast only
#define AK_BOMB_LATE_NS 8000000000LL   // a bomb not blown up by then is logged: its blast is at ~5.2 s (Bomb_Blink frame 300)
#define AK_FIRE_NS 4000000000LL   // Din's Fire's field: its ring grows over 3 x 30 frames (1.5 s at 60 fps, 3 s at 30), then it waits for ever
#define AK_SHOT_LOOSE_NS 6000000000LL   // an owned seed or boomerang no launch or flight holds
#define AK_SHOT_MAX_NS 15000000000LL   // any owned seed or boomerang (a flight ends at 12 s)
#define AK_REMOVES 24   // removals the lives ask for in one census at most
#define AK_EXPECT 64   // rupees our creates made, not yet found in a census
#define AK_EXPECT_NS 10000000000LL   // found within this long of the create
#define AK_EXPECT_M 2.5   // and within this far of its place
#define AK_GONE_RUPEES 32   // removed rupees remembered, to see whether the game makes one again
#define AK_BACK_NS 10000000000LL
#define AK_BACK_M 1.5

#define FN_ACTOR_REQUEST 0x80d0feb0ULL   // main+0xcefeb0: (actor, request); the shootable update calls it with 9 to remove an item
#define ACTOR_REQUEST_REMOVE 9

typedef struct {
    uint64_t actor, slot, name_at;
    uint32_t id;
    int kind;   // SV_AK_*
    int pool;   // Link's item pool: the game's, never touched
    int own;    // a launch claimed it (survivors_actors_own), or our create made it (a rupee: survivors_actors_expect)
    int64_t first_ns, first_clk;   // first seen: hos_now_ns; the keeper's clock (ak_clock)
    float pos[3];
    char name[48];
} AkActor;

typedef struct {
    AkActor a[AK_MAX];
    int16_t hash[AK_HASH];   // index + 1 by actor; 0 empty
    int n, kinds[SV_AK_KINDS], owned[SV_AK_KINDS], pooled, walked, before, full;
    int64_t at, cost_ns;
} AkCensus;

static AkCensus ak_buf[2];
static AkCensus *volatile ak_live = &ak_buf[0];   // swapped under ak_lock, read under it shared (the builder reads it bare)
static SRWLOCK ak_lock = SRWLOCK_INIT;
static SRWLOCK ak_build = SRWLOCK_INIT;   // the builder's (census, walk bounds, lives): taken with TryAcquire only, never waited on
static volatile int64_t ak_clock = 1000000000LL;   // ns, stopped while survivors_held
static uint64_t ak_link_slot, ak_lo, ak_hi;   // Link's slot the walk starts from; the farthest actor slots found each way
static int ak_run_gen = -1;
static int ak_loose;   // owned seeds and boomerangs past AK_SHOT_LOOSE_NS no launch held, at the last lives pass

static const char *const ak_kind_name[SV_AK_KINDS] = {"other", "link", "enemy", "rupee", "bomb", "seed", "boomerang", "fire",
                                                      "pot", "chest", "heart", "item"};

static int ak_item_kind(int k) { return k == SV_AK_BOMB || k == SV_AK_SEED || k == SV_AK_BOOMERANG || k == SV_AK_FIRE || k == SV_AK_ITEM; }

// guest memory the game has: its heap or its image (both reserved whole; a page of the heap is committed when touched)
static int ak_mem_ok(uint64_t a, uint64_t n) {
    if (a >= HOS_HEAP_BASE && a - HOS_HEAP_BASE < hos_heap_size) return n <= hos_heap_size - (a - HOS_HEAP_BASE);
    if (a >= hos_image_base && a < hos_image_end) return n <= hos_image_end - a;
    return 0;
}
static uint64_t ak_ld64(uint64_t a) { return *(const volatile uint64_t *)GP(a); }
static uint32_t ak_ld32(uint64_t a) { return *(const volatile uint32_t *)GP(a); }

static void ak_name(uint64_t p, char out[48]) {
    out[0] = 0;
    if (!ak_mem_ok(p, 48)) return;
    const volatile char *s = (const volatile char *)GP(p);
    int k = 0;
    for (; k < 47 && s[k]; k++) {
        if (s[k] < 32 || s[k] > 126) {
            out[0] = 0;
            return;
        }
        out[k] = s[k];
    }
    out[k] = 0;
    if (k < 3) out[0] = 0;
}

static int ak_kind(const char *name) {
    static const struct { const char *prefix; int kind; } k[] = {
        {"Enemy_", SV_AK_ENEMY}, {"Obj_Rupee_", SV_AK_RUPEE}, {"Item_Bomb", SV_AK_BOMB}, {"Item_DekuSeed", SV_AK_SEED},
        {"Shootable_DekuSeed", SV_AK_SEED}, {"Item_Boomerang", SV_AK_BOOMERANG}, {"Weapon_Boomerang", SV_AK_BOOMERANG},
        {"ExpandFireField", SV_AK_FIRE}, {"Obj_Pot", SV_AK_POT}, {"Obj_TBox", SV_AK_CHEST}, {"Obj_Heart", SV_AK_HEART},
        {"Item_", SV_AK_ITEM}};
    for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++)
        if (!strncmp(name, k[i].prefix, strlen(k[i].prefix))) return k[i].kind;
    return SV_AK_OTHER;
}

static unsigned ak_hash_of(uint64_t a) { return (unsigned)((a >> 3) * 0x9E3779B97F4A7C15ULL >> 52) & (AK_HASH - 1); }

static int ak_find(const AkCensus *s, uint64_t a) {
    unsigned h = ak_hash_of(a);
    for (int k = 0; k < AK_HASH; k++, h = (h + 1) & (AK_HASH - 1)) {
        const int i = s->hash[h];
        if (!i) return -1;
        if (s->a[i - 1].actor == a) return i - 1;
    }
    return -1;
}

static void ak_put(AkCensus *s, int i) {
    for (unsigned h = ak_hash_of(s->a[i].actor);; h = (h + 1) & (AK_HASH - 1))
        if (!s->hash[h]) {
            s->hash[h] = (int16_t)(i + 1);
            return;
        }
}

/* ---- claims: the actors a launch took (survivors_levelup.c), held until a census marks them ---- */

static struct { uint64_t actor, slot; uint32_t id; } ak_own[AK_OWN];
static unsigned ak_own_next;
static SRWLOCK ak_own_lock = SRWLOCK_INIT;

static int ak_where(uint64_t actor, uint64_t *slot, uint32_t *id) {   // its slot, when the slot names it back
    if (!actor || (actor & 7) || !ak_mem_ok(actor + 0x1b0, 8)) return 0;
    const uint64_t s = ak_ld64(actor + 0x1b0);
    if (!ak_mem_ok(s, AK_SLOT) || ak_ld64(s + 0x40) != actor) return 0;
    *slot = s, *id = ak_ld32(s + 0x48);
    return 1;
}

uint32_t survivors_actor_id(uint64_t actor) {
    uint64_t slot;
    uint32_t id;
    return ak_where(actor, &slot, &id) ? id : 0;
}

void survivors_actors_own(uint64_t actor) {
    uint64_t slot;
    uint32_t id;
    if (!ak_where(actor, &slot, &id)) {
        static int told;
        if (told < 20) told++, hos_log("survivors: actors: claim of %#llx failed: its slot does not name it back yet", (unsigned long long)actor);
        return;
    }
    AcquireSRWLockExclusive(&ak_own_lock);
    int known = 0;
    for (int i = 0; i < AK_OWN && !known; i++) known = ak_own[i].actor == actor && ak_own[i].slot == slot && ak_own[i].id == id;
    if (!known) {
        const unsigned i = ak_own_next++ % AK_OWN;
        ak_own[i].actor = actor, ak_own[i].slot = slot, ak_own[i].id = id;
    }
    ReleaseSRWLockExclusive(&ak_own_lock);
}

static int ak_claimed(const AkActor *e) {
    int on = 0;
    AcquireSRWLockShared(&ak_own_lock);
    for (int i = 0; i < AK_OWN && !on; i++) on = ak_own[i].actor == e->actor && ak_own[i].slot == e->slot && ak_own[i].id == e->id;
    ReleaseSRWLockShared(&ak_own_lock);
    return on;
}

/* ---- expected: the rupees our creates made (survivors_spawn.c), taken as ours when a census first finds them ---- */

static struct { float pos[3]; int64_t at; char name[48]; } ak_expect[AK_EXPECT];
static unsigned ak_expect_next;
static SRWLOCK ak_expect_lock = SRWLOCK_INIT;

void survivors_actors_expect(const char *name, const float pos[3]) {
    AcquireSRWLockExclusive(&ak_expect_lock);
    const unsigned i = ak_expect_next++ % AK_EXPECT;
    snprintf(ak_expect[i].name, sizeof ak_expect[i].name, "%s", name);
    memcpy(ak_expect[i].pos, pos, sizeof ak_expect[i].pos);
    ak_expect[i].at = hos_now_ns();
    ReleaseSRWLockExclusive(&ak_expect_lock);
}

static int ak_expected(const AkActor *e, int64_t now) {   // 1: a create of ours made it (the nearest such create is used up)
    int best = -1;
    double best_d2 = AK_EXPECT_M * AK_EXPECT_M;
    AcquireSRWLockExclusive(&ak_expect_lock);
    for (int i = 0; i < AK_EXPECT; i++) {
        if (!ak_expect[i].at || now - ak_expect[i].at > AK_EXPECT_NS || strcmp(ak_expect[i].name, e->name)) continue;
        const double dx = e->pos[0] - ak_expect[i].pos[0], dy = e->pos[1] - ak_expect[i].pos[1], dz = e->pos[2] - ak_expect[i].pos[2];
        const double d2 = dx * dx + dy * dy + dz * dz;
        if (d2 <= best_d2) best = i, best_d2 = d2;
    }
    if (best >= 0) ak_expect[best].at = 0;
    ReleaseSRWLockExclusive(&ak_expect_lock);
    return best >= 0;
}

static void ak_came_back(const AkActor *e, int64_t now);   // (removal, below)

/* ---- the census ---- */

// 1: the slot holds an actor that names the slot back; 0: empty or stale; -1: outside the game's memory (the walk ends)
static int ak_slot_actor(uint64_t slot, uint64_t *actor) {
    if (!ak_mem_ok(slot, AK_SLOT)) return -1;
    const uint64_t a = ak_ld64(slot + 0x40);
    if (!a || (a & 7) || !ak_mem_ok(a, 0x328) || ak_ld64(a + 0x1b0) != slot) return 0;
    *actor = a;
    return 1;
}

static void ak_add(AkCensus *n, const AkCensus *prev, uint64_t a, uint64_t slot, uint64_t link, int baseline, int64_t now) {
    if (ak_find(n, a) >= 0) return;
    if (n->n >= AK_MAX) {
        n->full++;
        return;
    }
    AkActor *e = &n->a[n->n];
    e->actor = a, e->slot = slot, e->id = ak_ld32(slot + 0x48);
    const int p = ak_find(prev, a);
    const AkActor *was = p >= 0 && prev->a[p].slot == slot && prev->a[p].id == e->id ? &prev->a[p] : NULL;
    e->first_ns = was ? was->first_ns : now, e->first_clk = was ? was->first_clk : ak_clock;
    e->name_at = ak_ld64(a + 0x20);
    // (read again while it is young: a made item names itself, Weapon_Boomerang then Item_Boomerang)
    if (was && was->name_at == e->name_at && now - was->first_ns > 2000000000LL) memcpy(e->name, was->name, sizeof e->name);
    else ak_name(e->name_at, e->name);
    e->kind = a == link ? SV_AK_LINK : ak_kind(e->name);
    memcpy(e->pos, GP(a + 0x31c), sizeof e->pos);
    const int new_rupee = !was && e->kind == SV_AK_RUPEE;
    e->own = (was && was->own) || (ak_item_kind(e->kind) && ak_claimed(e)) || (new_rupee && ak_expected(e, now));
    e->pool = !e->own && ((was && was->pool) || (baseline && ak_item_kind(e->kind)));
    if (new_rupee) ak_came_back(e, now);
    n->kinds[e->kind]++;
    n->owned[e->kind] += e->own;
    n->pooled += e->pool;
    n->before += slot < ak_link_slot;
    ak_put(n, n->n++);
}

static void ak_walk(AkCensus *n, const AkCensus *prev, int up, uint64_t link, int baseline, int64_t now) {
    int empty = 0;
    for (int i = up ? 0 : 1; i < AK_WALK_MAX; i++) {
        const uint64_t step = (uint64_t)i * AK_SLOT;
        if (!up && step > ak_link_slot) break;
        const uint64_t slot = up ? ak_link_slot + step : ak_link_slot - step;
        const int past = up ? slot > ak_hi : slot < ak_lo;
        uint64_t a = 0;
        const int got = ak_slot_actor(slot, &a);
        if (got < 0) break;
        n->walked++;
        if (!got) {
            if (++empty >= AK_GAP && past) break;
            continue;
        }
        empty = 0;
        if (slot > ak_hi) ak_hi = slot;
        if (slot < ak_lo) ak_lo = slot;
        ak_add(n, prev, a, slot, link, baseline, now);
    }
}

static int ak_census(uint64_t link, int64_t now) {   // the caller holds ak_build
    const uint64_t ls = link && ak_mem_ok(link + 0x1b0, 8) ? ak_ld64(link + 0x1b0) : 0;
    if (!ls || !ak_mem_ok(ls, AK_SLOT) || ak_ld64(ls + 0x40) != link) return 0;
    const int run_gen = survivors_run_gen;
    const int baseline = ls != ak_link_slot || run_gen != ak_run_gen;   // (a map load or a new run: the item pool is taken again)
    if (ls != ak_link_slot) ak_link_slot = ak_lo = ak_hi = ls;
    ak_run_gen = run_gen;
    const int64_t t0 = hos_now_ns();
    AkCensus *prev = ak_live, *n = prev == &ak_buf[0] ? &ak_buf[1] : &ak_buf[0];
    memset(n->hash, 0, sizeof n->hash);
    memset(n->kinds, 0, sizeof n->kinds);
    memset(n->owned, 0, sizeof n->owned);
    n->n = n->pooled = n->walked = n->before = n->full = 0;
    ak_walk(n, prev, 1, link, baseline, now);
    ak_walk(n, prev, 0, link, baseline, now);
    n->at = now, n->cost_ns = hos_now_ns() - t0;
    AcquireSRWLockExclusive(&ak_lock);
    ak_live = n;
    ReleaseSRWLockExclusive(&ak_lock);
    if (baseline)
        hos_log("survivors: actors: a census from Link's slot %#llx: %d actors (%d in slots before his, which the old walk missed), "
                "%d of them Link's item pool (left alone), %d slots walked in %lld us", (unsigned long long)ls, n->n, n->before, n->pooled,
                n->walked, (long long)(n->cost_ns / 1000));
    return 1;
}

static void ak_fresh(void) {   // a census older than AK_CENSUS_NS built again, unless a build is running
    const int64_t now = hos_now_ns();
    if (now - ak_live->at < AK_CENSUS_NS || !TryAcquireSRWLockExclusive(&ak_build)) return;
    ak_census(topdown_actor, now);
    ReleaseSRWLockExclusive(&ak_build);
}

static int ak_still(const AkActor *e) {   // the actor still in its slot, with the same id
    return ak_ld64(e->actor + 0x1b0) == e->slot && ak_ld64(e->slot + 0x40) == e->actor && ak_ld32(e->slot + 0x48) == e->id;
}

static double ak_dist2(uint64_t a, const float c[3]) {
    float p[3];
    memcpy(p, GP(a + 0x31c), sizeof p);
    const double dx = p[0] - c[0], dy = p[1] - c[1], dz = p[2] - c[2];
    return dx * dx + dy * dy + dz * dz;
}

int survivors_actors_named(Ctx *c, const char *prefix, const float centre[3], float radius, uint64_t out[], int max) {
    (void)c;
    ak_fresh();
    const size_t plen = strlen(prefix);
    const double r2 = (double)radius * radius;
    int n = 0;
    AcquireSRWLockShared(&ak_lock);
    const AkActor *a = ak_live->a;
    const int count = ak_live->n;
    for (int i = 0; i < count && n < max; i++) {
        const AkActor *e = &a[i];
        if (e->pool || strncmp(e->name, prefix, plen) || !ak_still(e)) continue;   // any class: weapons are not the rupees'
        if (centre && ak_dist2(e->actor, centre) > r2) continue;
        out[n++] = e->actor;
    }
    ReleaseSRWLockShared(&ak_lock);
    return n;
}

int survivors_actors_people(const float centre[3], float out[][3], int max) {
    static const char *const prefix[] = {"Enemy_", "Npc_", "Dm_Npc", "Animal_"};
    float d2[64];
    int n = 0;
    if (max > 64) max = 64;
    AcquireSRWLockShared(&ak_lock);
    const AkActor *a = ak_live->a;
    const int count = ak_live->n;
    for (int i = 0; i < count; i++) {
        const AkActor *e = &a[i];
        int person = 0;
        for (unsigned k = 0; k < sizeof prefix / sizeof prefix[0] && !person; k++) person = !strncmp(e->name, prefix[k], strlen(prefix[k]));
        if (!person || e->pool || !ak_still(e)) continue;
        float p[3];
        memcpy(p, GP(e->actor + 0x31c), sizeof p);
        const float dx = p[0] - centre[0], dz = p[2] - centre[2], d = dx * dx + dz * dz;
        if (n == max && d >= d2[max - 1]) continue;
        int at = n < max ? n++ : max - 1;
        while (at > 0 && d2[at - 1] > d) d2[at] = d2[at - 1], memcpy(out[at], out[at - 1], sizeof out[0]), at--;
        d2[at] = d, memcpy(out[at], p, sizeof p);
    }
    ReleaseSRWLockShared(&ak_lock);
    return n;
}

// every actor within radius of centre, the pool's too, as "name d m (pool)" text
void survivors_actors_near_text(const float centre[3], float radius, char *buf, int len) {
    ak_fresh();
    int n = 0;
    buf[0] = 0;
    AcquireSRWLockShared(&ak_lock);
    for (int i = 0; i < ak_live->n && n < len - 80; i++) {
        const AkActor *e = &ak_live->a[i];
        const double d2 = ak_dist2(e->actor, centre);
        if (d2 > (double)radius * radius || !ak_still(e)) continue;
        n += snprintf(buf + n, len - n, "%s%s %.2f m%s", n ? ", " : "", e->name, sqrt(d2), e->pool ? " (pool)" : "");
    }
    ReleaseSRWLockShared(&ak_lock);
}

int survivors_actors_new(const char *prefix, const float centre[3], float radius, int64_t since, uint64_t out[], int max) {
    ak_fresh();
    const size_t plen = strlen(prefix);
    const double r2 = (double)radius * radius;
    double d[32];
    int n = 0;
    if (max > 32) max = 32;
    AcquireSRWLockShared(&ak_lock);
    const AkActor *a = ak_live->a;
    const int count = ak_live->n;
    for (int i = 0; i < count; i++) {
        const AkActor *e = &a[i];
        if (e->pool || e->own || e->first_ns < since || strncmp(e->name, prefix, plen) || !ak_still(e)) continue;
        const double d2 = centre ? ak_dist2(e->actor, centre) : 0;
        if (centre && d2 > r2) continue;
        int k = n < max ? n++ : max;   // (nearest first: the farthest drops off a full list)
        while (k > 0 && d[k - 1] > d2) {
            if (k < max) d[k] = d[k - 1], out[k] = out[k - 1];
            k--;
        }
        if (k < max) d[k] = d2, out[k] = e->actor;
    }
    ReleaseSRWLockShared(&ak_lock);
    return n;
}

void survivors_actors_tell(const char *prefix, const float centre[3], int64_t since) {
    const size_t plen = strlen(prefix);
    const int64_t now = hos_now_ns();
    int told = 0;
    AcquireSRWLockShared(&ak_lock);
    for (int i = 0; i < ak_live->n && told < 12; i++) {
        const AkActor *e = &ak_live->a[i];
        if (e->pool || (strncmp(e->name, prefix, plen) && ak_dist2(e->actor, centre) > 16)) continue;
        told++;
        hos_log("survivors: actors: %s %#llx id %u: pool %d, own %d, first seen %.2f s ago (%.2f s after the ask), %.1f m away, still %d", e->name,
                (unsigned long long)e->actor, e->id, e->pool, e->own, (now - e->first_ns) * 1e-9, (e->first_ns - since) * 1e-9,
                sqrt(ak_dist2(e->actor, centre)), ak_still(e));
    }
    ReleaseSRWLockShared(&ak_lock);
    if (!told) hos_log("survivors: actors: no %s outside Link's pool, nor any actor within 4 m", prefix);
}

int survivors_actors_owned(int kind) {
    if (kind < 0 || kind >= SV_AK_KINDS) return 0;
    AcquireSRWLockShared(&ak_lock);
    const int n = ak_live->owned[kind];
    ReleaseSRWLockShared(&ak_lock);
    return n;
}

int survivors_actor_pooled(uint64_t actor) {
    AcquireSRWLockShared(&ak_lock);
    const int i = ak_find(ak_live, actor), pool = i >= 0 && ak_live->a[i].pool;
    ReleaseSRWLockShared(&ak_lock);
    return pool;
}

int survivors_actors_total(void) {
    AcquireSRWLockShared(&ak_lock);
    const int n = ak_live->n;
    ReleaseSRWLockShared(&ak_lock);
    return n;
}

/* ---- removal ---- */

typedef struct {
    uint64_t actor, slot;
    uint32_t id;
    int tries, stuck;
    int64_t asked;
    float pos[3];   // where it was when asked
    char what[40], name[48];
} AkGoing;
static AkGoing ak_going[AK_GOING];
static SRWLOCK ak_going_lock = SRWLOCK_INIT;
static struct { int asked, gone, again, stuck, stale, back, lives[SV_AK_KINDS]; } ak_tally;   // under ak_going_lock; since the last census line
static struct { float pos[3]; int64_t at; char name[48]; } ak_gone_rupee[AK_GONE_RUPEES];   // under ak_going_lock
static unsigned ak_gone_rupee_next;

// a new rupee where one we removed was, of its colour, soon after: made again (survivors_xp.c's drops did, at old deaths)
static void ak_came_back(const AkActor *e, int64_t now) {
    static int told;
    AcquireSRWLockExclusive(&ak_going_lock);
    for (int i = 0; i < AK_GONE_RUPEES; i++) {
        const float *p = ak_gone_rupee[i].pos;
        const double dx = e->pos[0] - p[0], dy = e->pos[1] - p[1], dz = e->pos[2] - p[2], d2 = dx * dx + dy * dy + dz * dz;
        if (!ak_gone_rupee[i].at || now - ak_gone_rupee[i].at > AK_BACK_NS || strcmp(ak_gone_rupee[i].name, e->name) ||
            d2 > AK_BACK_M * AK_BACK_M)
            continue;
        ak_tally.back++;
        if (told < 20)
            told++, hos_log("survivors: actors: %s %#llx at %.1f %.1f %.1f (%s): where one was removed %.1f s ago, %.1f m off: the "
                            "rupee made again", e->name, (unsigned long long)e->actor, e->pos[0], e->pos[1], e->pos[2],
                            e->own ? "ours" : "not ours", (now - ak_gone_rupee[i].at) / 1e9, sqrt(d2));
        ak_gone_rupee[i].at = 0;
        break;
    }
    ReleaseSRWLockExclusive(&ak_going_lock);
}

static uint64_t ak_request(Ctx *c, uint64_t actor) {   // the game's answer (1: taken); ~0 when the function is not in the lift
    const A64Fn f = a64_lookup(FN_ACTOR_REQUEST);
    if (!f) return ~0ULL;
    const Ctx saved = *c;
    c->x[31] = (c->x[31] - 0x200) & ~0xfULL;
    c->x[0] = actor, c->x[1] = ACTOR_REQUEST_REMOVE;
    f(c);
    const uint64_t answer = c->x[0] & 0xff;
    *c = saved;
    return answer;
}

static int ak_remove(Ctx *c, uint64_t actor, const char *what) {   // 1: asked now
    static int told[2], told_fn;
    uint64_t slot;
    uint32_t id;
    if (!what) what = "an actor";
    if (!ak_where(actor, &slot, &id)) {   // (gone already, or a stale address: nothing to ask, nothing the game is given)
        AcquireSRWLockExclusive(&ak_going_lock);
        ak_tally.stale++;
        ReleaseSRWLockExclusive(&ak_going_lock);
        return 0;
    }
    const int64_t now = hos_now_ns();
    AcquireSRWLockExclusive(&ak_going_lock);
    int at = -1, free_at = -1, oldest = 0;
    for (int i = 0; i < AK_GOING; i++) {
        const AkGoing *g = &ak_going[i];
        if (g->actor == actor && g->slot == slot && g->id == id) at = i;
        if (!g->actor && free_at < 0) free_at = i;
        if (g->asked < ak_going[oldest].asked) oldest = i;
    }
    if (at >= 0) {   // (asked already: ak_going_tick asks again when it is due)
        ReleaseSRWLockExclusive(&ak_going_lock);
        return 0;
    }
    AkGoing *g = &ak_going[free_at >= 0 ? free_at : oldest];
    memset(g, 0, sizeof *g);
    g->actor = actor, g->slot = slot, g->id = id, g->asked = now, g->tries = 1;
    snprintf(g->what, sizeof g->what, "%s", what);
    if (ak_mem_ok(actor, 0x328)) memcpy(g->pos, GP(actor + 0x31c), sizeof g->pos), ak_name(ak_ld64(actor + 0x20), g->name);
    ak_tally.asked++;
    ReleaseSRWLockExclusive(&ak_going_lock);
    const uint64_t answer = ak_request(c, actor);
    if (answer == ~0ULL) {
        if (!told_fn++) hos_log("survivors: actors: the actor request function is not in the lift");
        return 0;
    }
    const int rupee = strstr(what, "rupee") != NULL;   // (each its own 20 lines: the bombs used up the shared 40 early)
    if (told[rupee] < 20)
        told[rupee]++, hos_log("survivors: actors: %s %#llx asked to go (answer %llu)", what, (unsigned long long)actor, (unsigned long long)answer);
    return 1;
}

void survivors_actor_remove(Ctx *c, uint64_t actor, const char *what) { ak_remove(c, actor, what); }

int survivors_actor_leaving(uint64_t actor) {
    int on = 0;
    AcquireSRWLockShared(&ak_going_lock);
    for (int i = 0; i < AK_GOING && !on; i++) on = ak_going[i].actor == actor && !ak_going[i].stuck;
    ReleaseSRWLockShared(&ak_going_lock);
    return on;
}

// each removal asked: gone (a rupee's place remembered), asked again after AK_RETRY_NS, or after AK_TRIES logged as one that would not go
static void ak_going_tick(Ctx *c, int64_t now) {
    static int told_again, told_stuck;
    uint64_t again[16];
    char again_what[16][40];
    int n_again = 0;
    AcquireSRWLockExclusive(&ak_going_lock);
    for (int i = 0; i < AK_GOING; i++) {
        AkGoing *g = &ak_going[i];
        if (!g->actor) continue;
        uint64_t slot;
        uint32_t id;
        if (!ak_where(g->actor, &slot, &id) || slot != g->slot || id != g->id) {
            if (!g->stuck) ak_tally.gone++;
            if (!strncmp(g->name, "Obj_Rupee_", 10)) {
                const unsigned r = ak_gone_rupee_next++ % AK_GONE_RUPEES;
                memcpy(ak_gone_rupee[r].pos, g->pos, sizeof g->pos);
                memcpy(ak_gone_rupee[r].name, g->name, sizeof g->name);
                ak_gone_rupee[r].at = now;
            }
            g->actor = 0;
            continue;
        }
        if (g->stuck) {
            if (now - g->asked > AK_STUCK_NS) g->actor = 0;
            continue;
        }
        if (now - g->asked < AK_RETRY_NS) continue;
        if (g->tries >= AK_TRIES) {
            g->stuck = 1, g->asked = now, ak_tally.stuck++;
            if (told_stuck < 30)
                told_stuck++, hos_log("survivors: actors: %s %#llx would not go (asked %d times)", g->what, (unsigned long long)g->actor, g->tries);
            continue;
        }
        if (n_again >= 16) continue;
        g->tries++, g->asked = now, ak_tally.again++;
        again[n_again] = g->actor;
        snprintf(again_what[n_again], sizeof again_what[n_again], "%s", g->what);
        n_again++;
    }
    ReleaseSRWLockExclusive(&ak_going_lock);
    for (int i = 0; i < n_again; i++) {
        const uint64_t answer = ak_request(c, again[i]);
        if (told_again < 20)
            told_again++, hos_log("survivors: actors: %s %#llx still there 1 s on: asked again (answer %llu)", again_what[i],
                                  (unsigned long long)again[i], (unsigned long long)answer);
    }
}

/* ---- owned bombs: the backup hit at their fuse time ---- */

static struct { uint64_t actor; uint32_t id; int64_t first_clk; int hit; } ak_bombs[AK_BOMBS];
static SRWLOCK ak_bomb_lock = SRWLOCK_INIT;
volatile int survivors_bombs_live;

static void ak_bombs_tick(const AkCensus *s) {
    AcquireSRWLockExclusive(&ak_bomb_lock);
    struct { uint64_t actor; uint32_t id; int64_t first_clk; int hit; } next[AK_BOMBS];
    int m = 0;
    for (int i = 0; i < s->n && m < AK_BOMBS; i++) {
        const AkActor *e = &s->a[i];
        if (e->kind != SV_AK_BOMB || !e->own) continue;
        int hit = 0;
        for (int k = 0; k < AK_BOMBS && ak_bombs[k].actor && !hit; k++) hit = ak_bombs[k].actor == e->actor && ak_bombs[k].id == e->id && ak_bombs[k].hit;
        next[m].actor = e->actor, next[m].id = e->id, next[m].first_clk = e->first_clk, next[m].hit = hit;
        m++;
    }
    memset(ak_bombs, 0, sizeof ak_bombs);
    memcpy(ak_bombs, next, (size_t)m * sizeof next[0]);
    survivors_bombs_live = m > 0;
    ReleaseSRWLockExclusive(&ak_bomb_lock);
}

int survivors_bomb_fuse_done(uint64_t actor) {
    int due = 0;
    const int64_t clk = ak_clock;
    AcquireSRWLockExclusive(&ak_bomb_lock);
    for (int k = 0; k < AK_BOMBS && ak_bombs[k].actor; k++)
        if (ak_bombs[k].actor == actor && !ak_bombs[k].hit && clk - ak_bombs[k].first_clk >= AK_BOMB_FUSE_NS) ak_bombs[k].hit = 1, due = 1;
    ReleaseSRWLockExclusive(&ak_bomb_lock);
    return due;
}

/* ---- lives: owned weapons' actors and our rupees ---- */

typedef struct { uint64_t actor; int kind; int64_t age; double dist; char name[48]; } AkPick;

static void ak_lives(Ctx *c, const AkCensus *s) {   // on Link's update, under ak_build
    static AkPick pick[AK_MAX];
    static int told_cap;
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    const double keep = scfg.pickup_range + 1;   // (metres: a rupee this near is flying to Link, or about to)
    int n = 0, rupees = 0, removes = 0, loose = 0;
    for (int i = 0; i < s->n; i++) {
        const AkActor *e = &s->a[i];
        const int weapon = e->own && (e->kind == SV_AK_BOMB || e->kind == SV_AK_FIRE || e->kind == SV_AK_SEED || e->kind == SV_AK_BOOMERANG);
        // (only rupees our creates made: the map's own come back as soon as they are removed)
        if (e->pool || !(weapon || (e->own && e->kind == SV_AK_RUPEE)) || survivors_actor_leaving(e->actor)) continue;
        AkPick *p = &pick[n++];
        p->actor = e->actor, p->kind = e->kind, p->age = ak_clock - e->first_clk;
        p->dist = hypot(e->pos[0] - link[0], e->pos[2] - link[2]);
        memcpy(p->name, e->name, sizeof p->name);
        rupees += e->kind == SV_AK_RUPEE;
    }
    for (int i = 0; i < n && removes < AK_REMOVES; i++) {
        AkPick *p = &pick[i];
        const char *why = NULL;
        const int plain_bomb = p->kind == SV_AK_BOMB && !strcmp(p->name, "Item_Bomb");
        if (plain_bomb && survivors_bomb_blown(c, p->actor)) {
            static long blown;
            why = "a blown-up bomb";
            hos_log("survivors: bomb tally: blown %ld (%#llx, %.1f s after it was seen)", ++blown, (unsigned long long)p->actor, p->age * 1e-9);
        } else if (plain_bomb && p->age > AK_BOMB_LATE_NS) {
            static int told;
            if (told < 40) told++, hos_log("survivors: actors: a bomb %#llx not blown up %.1f s after it was seen: kept", (unsigned long long)p->actor, p->age * 1e-9);
        } else if (p->kind == SV_AK_BOMB && !plain_bomb && p->age > AK_BOMB_END_NS) why = "a bombchu past its run";
        else if (p->kind == SV_AK_FIRE && p->age > (survivors_din_full ? AK_FIRE_NS : (int64_t)(scfg.din_first_s * 1e9))) why = "Din's Fire's field";
        else if ((p->kind == SV_AK_SEED || p->kind == SV_AK_BOOMERANG) && p->age > AK_SHOT_LOOSE_NS) {
            const int held = survivors_weapon_held(p->actor);
            loose += !held;
            if (!held) why = p->kind == SV_AK_SEED ? "a left-behind seed" : "a left-behind boomerang";
            else if (p->age > AK_SHOT_MAX_NS) why = "a seed or boomerang 15 s in flight";
        } else if (p->kind == SV_AK_RUPEE && scfg.rupee_life > 0 && p->age > (int64_t)(scfg.rupee_life * 1e9) && p->dist > keep)
            why = "an old rupee";
        if (!why || !ak_remove(c, p->actor, why)) continue;
        removes++;
        AcquireSRWLockExclusive(&ak_going_lock);
        ak_tally.lives[p->kind]++;
        ReleaseSRWLockExclusive(&ak_going_lock);
        if (p->kind == SV_AK_RUPEE) rupees--, p->kind = -1;
    }
    ak_loose = loose;
    if (scfg.rupee_max > 0 && rupees > scfg.rupee_max) {   // (the farthest first)
        const int over = rupees - scfg.rupee_max;
        int want = over, gone = 0;
        while (want > 0 && removes < AK_REMOVES) {
            int farthest = -1;
            for (int i = 0; i < n; i++)
                if (pick[i].kind == SV_AK_RUPEE && pick[i].dist > keep && (farthest < 0 || pick[i].dist > pick[farthest].dist)) farthest = i;
            if (farthest < 0) break;
            pick[farthest].kind = -1, want--;
            if (!ak_remove(c, pick[farthest].actor, "a far rupee past the cap")) continue;
            removes++, gone++;
            AcquireSRWLockExclusive(&ak_going_lock);
            ak_tally.lives[SV_AK_RUPEE]++;
            ReleaseSRWLockExclusive(&ak_going_lock);
        }
        if (told_cap < 20 && gone)
            told_cap++, hos_log("survivors: actors: %d of our rupees lie in the level, %d over rupee_max: %d of the farthest asked to go", rupees,
                                over, gone);
    }
}

/* ---- the census line ---- */

static void ak_say(char *line, size_t size, int *at, const char *fmt, ...) {
    if (*at >= (int)size - 1) return;
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(line + *at, size - (size_t)*at, fmt, ap);
    va_end(ap);
    if (n > 0) *at += n;
}

// the most common names of one kind in the census, with how many of each (any thread holding nothing: s is ak_live)
static void ak_log_names(const AkCensus *s, int kind) {
    enum { NAMES = 48, TOP = 6 };
    struct { const char *name; int n; } c[NAMES];
    int m = 0, rest = 0;
    for (int i = 0; i < s->n; i++) {
        const AkActor *e = &s->a[i];
        if (e->kind != kind) continue;
        int k = 0;
        while (k < m && strcmp(c[k].name, e->name)) k++;
        if (k < m) c[k].n++;
        else if (m < NAMES) c[m].name = e->name, c[m].n = 1, m++;
        else rest++;
    }
    if (!m) return;
    char line[600];
    int at = 0;
    ak_say(line, sizeof line, &at, "survivors: actors: most common %s names:", ak_kind_name[kind]);
    for (int t = 0; t < TOP; t++) {
        int best = -1;
        for (int k = 0; k < m; k++)
            if (c[k].n > 0 && (best < 0 || c[k].n > c[best].n)) best = k;
        if (best < 0) break;
        ak_say(line, sizeof line, &at, "%s %s %d", t ? "," : "", c[best].name[0] ? c[best].name : "(no name)", c[best].n);
        c[best].n = -c[best].n;
    }
    if (m > TOP || rest) ak_say(line, sizeof line, &at, "; %d names in all%s", m, rest ? " and more" : "");
    hos_log("%s", line);
}

static void ak_log(void) {
    const AkCensus *s = ak_live;
    char line[1000];
    int at = 0;
    ak_say(line, sizeof line, &at, "survivors: actors: %d (%d slots walked, %lld us; %d before Link's slot; %d his item pool)", s->n,
           s->walked, (long long)(s->cost_ns / 1000), s->before, s->pooled);
    for (int k = 0; k < SV_AK_KINDS; k++) {
        if (!s->kinds[k]) continue;
        ak_say(line, sizeof line, &at, ", %s %d", ak_kind_name[k], s->kinds[k]);
        if (s->owned[k]) ak_say(line, sizeof line, &at, " (%d ours)", s->owned[k]);
    }
    AcquireSRWLockExclusive(&ak_going_lock);
    const int asked = ak_tally.asked, gone = ak_tally.gone, again = ak_tally.again, stuck = ak_tally.stuck, stale = ak_tally.stale,
              back = ak_tally.back;
    int lives[SV_AK_KINDS];
    memcpy(lives, ak_tally.lives, sizeof lives);
    memset(&ak_tally, 0, sizeof ak_tally);
    int going = 0;
    for (int i = 0; i < AK_GOING; i++) going += ak_going[i].actor && !ak_going[i].stuck;
    ReleaseSRWLockExclusive(&ak_going_lock);
    ak_say(line, sizeof line, &at, "; in 10 s %d asked to go (", asked);
    int any = 0;
    for (int k = 0; k < SV_AK_KINDS; k++)
        if (lives[k]) ak_say(line, sizeof line, &at, "%s%s %d", any++ ? ", " : "", ak_kind_name[k], lives[k]);
    ak_say(line, sizeof line, &at, "%sby their lives), %d gone, %d asked again, %d would not go, %d gone before asked; %d going; "
           "%d loose shots; %d removed rupees made again", any ? " " : "none ", gone, again, stuck, stale, going, ak_loose, back);
    if (s->full) ak_say(line, sizeof line, &at, "; %d NOT COUNTED (the census is full)", s->full);
    hos_log("%s", line);
    ak_log_names(s, SV_AK_ENEMY);   // (a desert run's census held 231 enemies while the waves counted 5 to 17 alive, 2026-12-05)
    ak_log_names(s, SV_AK_OTHER);
}

void survivors_actors_tick(Ctx *c, uint64_t link, int64_t now) {
    static int64_t last, next_lives, next_log;
    const int64_t dt = last && now > last ? (now - last < 250000000LL ? now - last : 250000000LL) : 0;
    last = now;
    if (!survivors_held) ak_clock += dt;
    if (!topdown_field || !link || !TryAcquireSRWLockExclusive(&ak_build)) return;
    if (now - ak_live->at >= AK_CENSUS_NS || survivors_run_gen != ak_run_gen) ak_census(link, now);
    if (now >= next_lives && ak_live->at) {
        next_lives = now + AK_CENSUS_NS;
        ak_bombs_tick(ak_live);
        ak_going_tick(c, now);
        if (hos_survivors_arena() && !survivors_hub_live && !survivors_held) ak_lives(c, ak_live);
    }
    if (now >= next_log && ak_live->at) next_log = now + AK_LOG_NS, ak_log();
    ReleaseSRWLockExclusive(&ak_build);
}
