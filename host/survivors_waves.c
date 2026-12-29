#include "survivors.h"

/* (Survivors) Enemy waves by zone. Each level is a zone (forest, mountain, water, desert, graveyard, field) found from
   the map's name (Sequence_CurrentBanc), or from TRIFORCE_SURVIVORS_ZONE=<id> for tests on any map. A zone gives the
   kinds for each role (ground swarm, flying swarm, mix-ins, two mini-boss groups, a boss); one 10-minute timeline of
   roles (sv_waves, sv_events) is the same for all zones. The kinds come from the enemies the game itself places in that
   zone's maps (docs/survivors-waves.md, "Zones"). The field is endless: after its 10:00 boss, waves go on from all the
   zones' kinds, harder each minute. */

enum { R_NONE, R_S0, R_S1, R_S2, R_F0, R_F1, R_F2, R_M0, R_M1, R_M2, R_M3, R_M4, R_MINI0, R_MINI1, R_BOSS };

typedef struct {
    const char *id;
    const char *maps[6];       // map name starts (Sequence_CurrentBanc)
    const char *swarm[3];      // ground swarm: early, middle, late (base life 1-2)
    const char *fly[3];        // flying swarm
    const char *mix[5];        // 1-3 at a time
    const char *mini[2][3];    // mini-boss groups at 3:30 and 7:00; [0] the leader (mini-boss life)
    const char *boss[5];       // [0] the boss (boss life), the rest its helpers
    int endless;
    const char *swarm_alt[3];  // a second ground kind for that slot: half of its spawns (none: all the first)
} SvZone;

#define E(x) "Enemy_" #x
static const SvZone sv_zones[] = {
    {"field", {"HyruleField"},
     {E(Leever), E(Gohma_Larva), E(Tektite_Blue)}, {E(Keese), E(Guay), E(Peahat_Larva)},
     {E(Peahat), E(Wolfos), E(Dodongo), E(ReDead), E(LikeLike)},
     {{E(Stalfos_Weak)}, {E(Lizalfos), E(Wolfos), E(Wolfos)}}, {E(IronKnuckle_Silver)}, 1},
    {"forest", {"LostWood", "KokiriForest", "SacredForest", "ForestTemple", "InsideTheDekuTree"},
     // (Floormaster_Little only from 4:15, too strong early (user, 2026-12-04); the Deku Babas are not waves: survivors_props.c)
     {E(Gohma_Larva), E(Keese), E(Floormaster_Little)}, {E(Bubble_Green), E(Bubble_Blue), E(Keese)},
     {E(Wolfos), E(SkullKid), E(Moblin), E(Floormaster), E(Wallmaster)},
     {{E(Stalfos_Weak), E(Stalfos_Weak)}, {E(Moblin_Club), E(Wolfos), E(Wolfos)}}, {E(Stalfos), E(Stalfos_Weak), E(Stalfos_Weak)}, 0},
    {"mountain", {"DeathMountain", "GoronCity", "DodongoCavern", "FireTemple"},
     {E(BabyDodongo), E(Tektite_Red), E(TorchSlug)}, {E(Keese_Fire), E(Bubble_Red), E(Keese)},
     {E(Dodongo), E(TorchSlug), E(LikeLike), E(Amos), E(Dodongo)},
     {{E(Lizalfos), E(Lizalfos)}, {E(Dinolfos), E(BabyDodongo), E(BabyDodongo)}}, {E(Dodongo), E(Lizalfos), E(Lizalfos)}, 0},
    {"water", {"Zora", "LakeHylia", "WaterTemple", "InsideJabuJabu", "IceCavern"},
     {E(Tektite_Blue), E(Biri), E(Spike)}, {E(Keese_Ice), E(Shabom), E(Stinger)},
     {E(ShellBlade), E(Freezard), E(Tailpasaran), E(LikeLike), E(Bari)},
     {{E(Wolfos_White), E(Wolfos_White)}, {E(LikeLike), E(Freezard), E(Freezard)}}, {E(Bari), E(Biri), E(Biri), E(Biri)}, 0},
    {"desert", {"Gerudo", "HountedWasteland", "DesertColossus", "SpiritTemple"},
     {E(Leever), E(Leever_Big)}, {E(Guay), E(Keese_Fire), E(Keese)},
     {E(Anubis), E(Amos), E(LikeLike), E(Wolfos), E(TorchSlug)},
     {{E(Lizalfos), E(Lizalfos)}, {E(Dinolfos), E(Anubis), E(Anubis)}}, {E(IronKnuckle_Silver)}, 0},
    {"graveyard", {"Graveyard", "Kakariko", "ShadowTemple", "BottomOfTheWell"},
     {E(Stalchild), E(Floormaster_Little), E(Stalchild_Big)}, {E(Keese), E(Poe), E(Keese_Fire)},
     {E(ReDead), E(Gibdo), E(FlyingPot), E(Wallmaster), E(LikeLike)},
     {{E(Gibdo), E(Gibdo)}, {E(Stalfos), E(ReDead)}}, {E(DeadHand), E(DeadHand_Hand), E(DeadHand_Hand), E(DeadHand_Hand), E(DeadHand_Hand)}, 0},
};
#define SV_NZONES (int)(sizeof sv_zones / sizeof sv_zones[0])

SvLevelOpts survivors_lvl = {-1, 0, 1, "", ""};
volatile int survivors_lvl_gen = 1;
static int sv_lvl_path(const char *level_dir, char *out, size_t cap) {
    if (!level_dir || !level_dir[0]) return 0;
    snprintf(out, cap, "%s/edits/level_options.ini", level_dir);
    return 1;
}
void survivors_lvl_load(const char *level_dir) {
    SvLevelOpts o = {-1, 0, 1, "", ""};
    char path[600], line[600];
    FILE *f = sv_lvl_path(level_dir, path, sizeof path) ? fopen(path, "r") : NULL;
    while (f && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *v = strchr(line, '=');
        if (!v || line[0] == '#') continue;
        *v++ = 0;
        if (!strcmp(line, "time")) o.time_min = atoi(v) < -1 ? -1 : atoi(v) > 1439 ? 1439 : atoi(v);
        else if (!strcmp(line, "freeze")) o.freeze = atoi(v) != 0;
        else if (!strcmp(line, "waves")) o.waves = atoi(v) != 0;
        else if (!strcmp(line, "set")) snprintf(o.set, sizeof o.set, "%s", v);
        else if (!strcmp(line, "off")) snprintf(o.off, sizeof o.off, "%s", v);
        else if (!strcmp(line, "spawn")) {
            float p[3];
            o.spawn_set = sscanf(v, "%f %f %f", &p[0], &p[1], &p[2]) == 3 && isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]) &&
                          fabsf(p[0]) < 1e5f && fabsf(p[1]) < 1e5f && fabsf(p[2]) < 1e5f;
            if (o.spawn_set) memcpy(o.spawn, p, sizeof o.spawn);
        }
    }
    if (f) fclose(f);
    survivors_lvl = o, survivors_lvl_gen++;
    if (level_dir && level_dir[0])
        hos_log("survivors: level options: time %d min, freeze %d, waves %d, set \"%s\", off \"%s\", spawn %s %.1f %.1f %.1f", o.time_min, o.freeze,
                o.waves, o.set, o.off, o.spawn_set ? "at" : "the template's", o.spawn[0], o.spawn[1], o.spawn[2]);
}
int survivors_lvl_save(const char *level_dir) {
    char path[600];
    FILE *f = sv_lvl_path(level_dir, path, sizeof path) ? fopen(path, "w") : NULL;
    if (!f) return 0;
    const SvLevelOpts *o = &survivors_lvl;
    fprintf(f, "# minutes since midnight (-1: the settings' time)\ntime=%d\nfreeze=%d\nwaves=%d\nset=%s\noff=%s\n", o->time_min, o->freeze,
            o->waves, o->set, o->off);
    if (o->spawn_set) fprintf(f, "spawn=%.3f %.3f %.3f\n", o->spawn[0], o->spawn[1], o->spawn[2]);
    fclose(f);
    return 1;
}
int survivors_lvl_time_min(void) {
    if (survivors_lvl.time_min >= 0) return survivors_lvl.time_min;
    return scfg.time_hour >= 0 ? scfg.time_hour * 60 : -1;
}
static const char *sv_off_find(const char *name) {
    const size_t n = strlen(name);
    for (const char *p = survivors_lvl.off; (p = strstr(p, name)); p += n)
        if ((p == survivors_lvl.off || p[-1] == ',') && (p[n] == ',' || !p[n])) return p;
    return NULL;
}
int survivors_lvl_kind_on(const char *name) { return name && !sv_off_find(name); }
void survivors_lvl_kind_toggle(const char *name) {
    char *off = survivors_lvl.off;
    const char *p = sv_off_find(name);
    if (p) {
        char *at = off + (p - off);
        const size_t n = strlen(name) + (at[strlen(name)] == ',');
        memmove(at, at + n, strlen(at + n) + 1);
        if (at > off && !*at && at[-1] == ',') at[-1] = 0;
    } else if (strlen(off) + strlen(name) + 2 < sizeof survivors_lvl.off)
        snprintf(off + strlen(off), sizeof survivors_lvl.off - strlen(off), "%s%s", off[0] ? "," : "", name);
    survivors_lvl_gen++;
}
int survivors_waves_set_n(void) { return SV_NZONES; }
const char *survivors_waves_set_id(int i) { return i >= 0 && i < SV_NZONES ? sv_zones[i].id : ""; }
static const SvZone *sv_zone_by_id(const char *id) {
    for (int z = 0; id && id[0] && z < SV_NZONES; z++)
        if (!strcmp(sv_zones[z].id, id)) return &sv_zones[z];
    return NULL;
}
int survivors_waves_set_kinds(const char *id, const char **out, int cap) {
    const SvZone *z = sv_zone_by_id(id);
    int n = 0;
    if (!z) return 0;
    const char *all[14] = {z->swarm[0], z->swarm[1], z->swarm[2], z->swarm_alt[0], z->swarm_alt[1], z->swarm_alt[2], z->fly[0],
                           z->fly[1], z->fly[2], z->mix[0], z->mix[1], z->mix[2], z->mix[3], z->mix[4]};
    for (int i = 0; i < 14; i++) {
        int seen = !all[i];
        for (int k = 0; k < n && !seen; k++) seen = !strcmp(out[k], all[i]);
        if (!seen && n < cap) out[n++] = all[i];
    }
    return n;
}
static const char *const sv_night_only[] = {E(Stalchild), E(Stalchild_Big)};   // vanish at once in the day (seen)

enum { EZ, MD, HD, SV_TIERS };   // a slot's tier: the family's easy, medium or hard version (sv_versions)
static const char *const sv_tier_names[SV_TIERS] = {"easy", "medium", "hard"};
typedef struct {
    int at_s;
    int roles[4];         // roles[0] the main enemy
    int tiers[4];         // each role's tier
    double main_share;    // 0: all alike
    double every_s;       // 0: no swarm
    int group, most;
} SvWave;
typedef struct {
    int at_s, role, count;   // count 0: the whole group (mini, boss)
} SvWaveEvent;

static const SvWave sv_waves[] = {
    {0, {R_S0}, {EZ}, 1.0, 3.0, 2, 8},
    {45, {R_F0, R_S0}, {EZ, EZ}, 0.7, 2.5, 3, 12},
    {90, {R_S1, R_F0, R_S0}, {EZ, EZ, MD}, 0.7, 2.5, 3, 15},
    {135, {R_S0, R_S1, R_F0}, {EZ, EZ, MD}, 0.7, 2.0, 3, 18},
    {180, {R_F1, R_F0, R_S0}, {EZ, EZ, MD}, 0.7, 2.0, 4, 20},
    {210, {R_S1, R_S0}, {EZ, MD}, 0.8, 3.0, 2, 12},   // mini-boss 1
    {255, {R_S2, R_S0, R_F0, R_S1}, {EZ, EZ, MD, MD}, 0.6, 2.0, 4, 22},
    {300, {R_F2, R_S0, R_F0, R_S0}, {EZ, EZ, MD, HD}, 0.55, 1.8, 4, 25},
    {345, {R_S1, R_S2, R_F0, R_S2}, {EZ, EZ, MD, HD}, 0.5, 1.8, 4, 28},
    {390, {R_F0, R_F1, R_F0, R_S1}, {EZ, EZ, MD, HD}, 0.5, 1.5, 5, 30},
    {420, {R_F0, R_S0}, {EZ, HD}, 0.8, 3.0, 2, 15},   // mini-boss 2
    {465, {R_S0, R_F0, R_S0, R_S2}, {EZ, MD, HD, HD}, 0.45, 1.5, 5, 35},
    {510, {R_S2, R_F0, R_S2, R_S0}, {EZ, MD, HD, HD}, 0.4, 1.2, 5, 38},
    {540, {R_S0, R_F0, R_S1, R_S2}, {EZ, MD, HD, HD}, 0, 1.0, 6, 45},   // final swarm
    {600, {R_NONE}, {EZ}, 0, 0, 0, 0},
};
#define SV_NWAVES (int)(sizeof sv_waves / sizeof sv_waves[0])
static const SvWaveEvent sv_events[] = {
    {150, R_M0, 1}, {210, R_MINI0, 0}, {300, R_M0, 2}, {345, R_M1, 2}, {420, R_MINI1, 0},
    {480, R_M2, 2}, {500, R_M3, 1},    {520, R_M4, 1}, {600, R_BOSS, 0},
};
#define SV_NEVENTS (int)(sizeof sv_events / sizeof sv_events[0])
#define SV_BOSS_AT 600
#define SV_BOSS_FALLBACK E(Stalfos_Weak)
#define SV_ENDLESS_WAVE_S 60    // endless: a new wave each minute,
#define SV_ENDLESS_MIX_S 120    // mix-ins every 2 minutes,
#define SV_ENDLESS_MINI_S 300   // a mini-boss group every 5,
#define SV_ENDLESS_BOSS_S 600   // a boss every 10

// a NULL tier takes the next easier version; a zone kind in a row spawns as that row's version for the slot's tier
static const char *const sv_versions[][SV_TIERS] = {
    {E(Keese), E(Keese_Fire), E(Keese_Ice)},   {E(Bubble_Green), E(Bubble_Blue), E(Bubble_Green_Big)},
    {E(Tektite_Red), NULL, E(Tektite_Blue)},   {E(Leever), NULL, E(Leever_Big)},
    {E(Floormaster_Little), NULL, E(Floormaster)}, {E(Moblin), NULL, E(Moblin_Club)},
    {E(Lizalfos), NULL, E(Dinolfos)},          {E(Stalchild), NULL, E(Stalchild_Big)},
    {E(Peahat_Larva), NULL, E(Peahat)},        {E(BabyDodongo), NULL, E(Dodongo)},
    {E(Wolfos), NULL, E(Wolfos_White)},        {E(Stalfos_Weak), NULL, E(Stalfos)},
    {E(Biri), NULL, E(Bari)},                  {E(Poe), NULL, E(Poe_Hyrule)},
};
static const struct {
    const char *name;
    int life;
} sv_health[] = {
    {E(Keese), 20},         {E(Keese_Fire), 45},    {E(Keese_Ice), 70},          {E(Guay), 20},
    {E(Guay_Flock), 20},    {E(Peahat_Larva), 20},  {E(Shabom), 20},             {E(Biri), 20},
    {E(FlyingPot), 20},     {E(BabyDodongo), 25},   {E(Bubble_Green), 25},       {E(Bubble_Blue), 60},
    {E(Bubble_Red), 60},    {E(Bubble_White), 60},  {E(Bubble_Green_Big), 220},  {E(Stinger), 25},
    {E(Dekubaba), 25},      {E(Stalchild), 30},     {E(Leever), 30},             {E(Gohma_Larva), 30},
    {E(Tektite_Red), 35},   {E(Tektite_Blue), 90},  {E(Floormaster_Little), 35}, {E(Tailpasaran), 30},
    {E(Spike), 45},         {E(Poe), 50},           {E(Poe_Hyrule), 200},        {E(ShellBlade), 100},
    {E(DeadHand_Hand), 100}, {E(TorchSlug), 100},   {E(Wolfos), 110},            {E(Wolfos_White), 400},
    {E(Moblin), 120},       {E(Moblin_Club), 450},  {E(SkullKid), 120},          {E(Freezard), 150},
    {E(Peahat), 250},       {E(Dodongo), 250},      {E(Leever_Big), 260},        {E(Stalchild_Big), 280},
    {E(Floormaster), 300},  {E(Bari), 300},         {E(LikeLike), 180},          {E(Amos), 180},
    {E(Wallmaster), 200},   {E(ReDead), 220},       {E(Gibdo), 250},             {E(Anubis), 250},
    {E(Stalfos_Weak), 140}, {E(Stalfos), 500},      {E(Lizalfos), 160},          {E(Dinolfos), 450},
};
#define SV_HEALTH_PER_MINUTE 0.12   // the clock factor's growth a minute; table lives grow by it only past the boss
#define SV_MINI_LEADER 1.5          // a mini-boss leader's life: its version's table life times this
#define SV_MINI_LIFE 600
#define SV_BOSS_LIFE 3000

static volatile int sv_run_on;
static volatile double sv_run_minutes;

/* a mini-boss leader or a boss just made: the next first sight of that name (within 15 s) gets its role's life */
#define SV_SPECIALS 8
typedef struct {
    const char *name;
    int life;
    int64_t until;
} SvSpecial;
static SvSpecial sv_special[SV_SPECIALS];
static SRWLOCK sv_special_lock = SRWLOCK_INIT;
static void sv_special_add(const char *name, int life, int64_t now) {
    AcquireSRWLockExclusive(&sv_special_lock);
    int k = 0;   // an empty or run-out slot, else the one that runs out first
    for (int i = 0; i < SV_SPECIALS; i++) {
        if (!sv_special[i].name || sv_special[i].until < now) {
            k = i;
            break;
        }
        if (sv_special[i].until < sv_special[k].until) k = i;
    }
    sv_special[k] = (SvSpecial){name, life, now + 15000000000LL};
    ReleaseSRWLockExclusive(&sv_special_lock);
}

static double sv_clock_factor(void) { return 1.0 + SV_HEALTH_PER_MINUTE * sv_run_minutes; }
static double sv_life_factor(void) { return sv_clock_factor() * survivors_difficulty().health; }
static int sv_boss_life(void) { return (int)(SV_BOSS_LIFE * survivors_difficulty().health + 0.5); }

static double sv_past_boss_factor(void) {
    const double past = sv_run_minutes - SV_BOSS_AT / 60.0 * survivors_difficulty().clock_stretch;
    return past > 0 ? 1.0 + SV_HEALTH_PER_MINUTE * past : 1.0;
}
static int sv_allowed(const char *name);
static const char *sv_version(const char *name, int tier, int *got) {   // *got: the tier of the version given
    *got = EZ;
    for (size_t i = 0; i < sizeof sv_versions / sizeof sv_versions[0]; i++)
        for (int k = 0; k < SV_TIERS; k++)
            if (name && sv_versions[i][k] && !strcmp(sv_versions[i][k], name)) {
                for (int t = tier; t >= EZ; t--)
                    if (sv_versions[i][t] && sv_allowed(sv_versions[i][t])) return *got = t, sv_versions[i][t];
                return *got = k, name;
            }
    return name;
}
static int sv_kind_life(const char *name) {   // 0: not in the table
    for (size_t i = 0; i < sizeof sv_health / sizeof sv_health[0]; i++)
        if (!strcmp(sv_health[i].name, name)) return (int)(sv_health[i].life * sv_past_boss_factor() * survivors_difficulty().health + 0.5);
    return 0;
}

int survivors_wave_life(const char *name, int base, int *boss) {
    (void)base;
    if (boss) *boss = 0;
    if (!scfg.waves || !sv_run_on) return 0;
    const int64_t now = hos_now_ns();
    int life = 0;
    AcquireSRWLockExclusive(&sv_special_lock);
    for (int i = 0; i < SV_SPECIALS; i++)
        if (sv_special[i].name && sv_special[i].until > now && !strcmp(sv_special[i].name, name)) {
            life = sv_special[i].life, sv_special[i].name = NULL;
            break;
        }
    ReleaseSRWLockExclusive(&sv_special_lock);
    if (life) {
        if (boss) *boss = 1;   // (a mini-boss leader or a boss: it drops a weapon chest, survivors_chests.c)
        return life;
    }
    if (!strcmp(name, E(IronKnuckle_Silver))) {
        if (boss) *boss = 1;
        return sv_boss_life();   // (never weaker than a boss)
    }
    return sv_kind_life(name);
}

static int sv_alive(int64_t now, const char *only) {
    int n = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES; i++) {
        const SvFoe *f = &sv_foes[i];
        if (f->d && f->enemy && !f->dead && now - f->seen < 2000000000LL && (!only || !strcmp(f->name, only)) &&
            (only || strncmp(f->name, "Enemy_Dekubaba", 14)))
            n++;
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    return n;
}

static uint32_t sv_rng = 0x2545f491u;
static double sv_rand(void) {
    sv_rng = sv_rng * 1664525u + 1013904223u;
    return (sv_rng >> 8) / 16777216.0;
}
static int sv_randi(int n) { return n > 0 ? (int)(sv_rand() * n) % n : 0; }

static int sv_daytime(void) {
    const int t = survivors_lvl_time_min();
    return t < 0 || (t >= 6 * 60 && t < 18 * 60);
}
static int sv_allowed(const char *name) {
    if (!name || !survivors_lvl_kind_on(name)) return 0;
    if (sv_daytime())
        for (size_t i = 0; i < sizeof sv_night_only / sizeof *sv_night_only; i++)
            if (!strcmp(sv_night_only[i], name)) return 0;
    return 1;
}

/* the kind for a role, else the next role that has one (a zone may leave a slot empty, or its kind may be night only) */
static const char *sv_role_kind(const SvZone *z, int role) {
    static const int order[][4] = {
        [R_S0] = {R_S0, R_S1, R_S2, R_F0}, [R_S1] = {R_S1, R_S0, R_S2, R_F0}, [R_S2] = {R_S2, R_S1, R_S0, R_F0},
        [R_F0] = {R_F0, R_F1, R_F2, R_S0}, [R_F1] = {R_F1, R_F0, R_F2, R_S0}, [R_F2] = {R_F2, R_F1, R_F0, R_S0},
    };
    if (role >= R_M0 && role <= R_M4) {
        for (int k = 0; k < 5; k++) {
            const char *n = z->mix[(role - R_M0 + k) % 5];
            if (sv_allowed(n)) return n;
        }
        return NULL;
    }
    if (role < R_S0 || role > R_F2) return NULL;
    const int first = role <= R_S2 ? R_S0 : R_F0, stepped = role - first + survivors_difficulty().swarm_step;
    role = first + (stepped > 2 ? 2 : stepped);
    for (int k = 0; k < 4; k++) {
        const int r = order[role][k];
        const char *n = r <= R_S2 ? z->swarm[r - R_S0] : z->fly[r - R_F0];
        if (!sv_allowed(n)) continue;
        const char *alt = r <= R_S2 ? z->swarm_alt[r - R_S0] : NULL;
        if (alt && sv_allowed(alt) && sv_randi(2)) return alt;
        return n;
    }
    return NULL;
}

/* the spawns waiting, one made a frame; life: 0 the table's, else a mini-boss's or boss's life for that one */
#define SV_QUEUE 64
static struct {
    const char *name;
    int life;
} sv_queue[SV_QUEUE];
static int sv_qhead, sv_qn;
static void sv_push(const char *name, int life) {
    if (!name || sv_qn >= SV_QUEUE) return;
    const int at = (sv_qhead + sv_qn++) % SV_QUEUE;
    sv_queue[at].name = name, sv_queue[at].life = life;
}

/* each kind made in this run: seen alive within 8 s of its first spawn or not (the log says which kinds work) */
#define SV_KINDS 64
static struct {
    const char *name;
    int64_t first;
    int told;
} sv_kinds[SV_KINDS];
static void sv_kind_note(const char *name, int64_t now) {
    for (int i = 0; i < SV_KINDS; i++) {
        if (sv_kinds[i].name && !strcmp(sv_kinds[i].name, name)) return;
        if (!sv_kinds[i].name) {
            sv_kinds[i].name = name, sv_kinds[i].first = now, sv_kinds[i].told = 0;
            return;
        }
    }
}
static void sv_kinds_check(int64_t now) {
    for (int i = 0; i < SV_KINDS && sv_kinds[i].name; i++) {
        if (sv_kinds[i].told) continue;
        if (sv_alive(now, sv_kinds[i].name)) sv_kinds[i].told = 1, hos_log("survivors: waves: kind %s: seen alive", sv_kinds[i].name);
        else if (now - sv_kinds[i].first > 8000000000LL)
            sv_kinds[i].told = 1, hos_log("survivors: waves: kind %s: NOT seen alive 8 s after its first spawn", sv_kinds[i].name);
    }
}

static const SvZone *sv_zone_for(const char *map) {
    const char *forced = getenv("TRIFORCE_SURVIVORS_ZONE");
    if (forced && *forced)
        for (int z = 0; z < SV_NZONES; z++)
            if (!strcmp(sv_zones[z].id, forced)) return &sv_zones[z];
    if (sv_zone_by_id(survivors_lvl.set)) return sv_zone_by_id(survivors_lvl.set);
    for (int z = 0; z < SV_NZONES; z++)
        for (int m = 0; m < 6 && sv_zones[z].maps[m]; m++)
            if (!strncmp(map, sv_zones[z].maps[m], strlen(sv_zones[z].maps[m]))) return &sv_zones[z];
    return &sv_zones[0];   // (an unknown map: the field)
}
const char *survivors_waves_set_for(const char *map) { return sv_zone_for(map ? map : "")->id; }

/* an event's enemies into the queue; a group's leader (mini, boss) gets its role's life */
static void sv_event(const SvZone *z, int role, int count, double factor) {
    if (role == R_MINI0 || role == R_MINI1) {
        const char *const *g = z->mini[role - R_MINI0];
        const int life = sv_kind_life(g[0]), lead = life ? (int)(life * SV_MINI_LEADER + 0.5) : (int)(SV_MINI_LIFE * factor + 0.5);
        for (int i = 0; i < 3 && g[i]; i++) sv_push(g[i], i ? 0 : lead);
    } else if (role == R_BOSS) {
        for (int i = 0; i < 5 && z->boss[i]; i++) sv_push(z->boss[i], i ? 0 : (int)(SV_BOSS_LIFE * factor + 0.5));
    } else
        for (int i = 0; i < count; i++) sv_push(sv_role_kind(z, role), 0);
}

/* the field after its boss: a new wave each minute from all the zones' swarm kinds */
static SvWave sv_endless;
static const char *sv_endless_kinds[4];
static const char *sv_any_swarm(void) {
    for (int tries = 0; tries < 20; tries++) {
        const SvZone *z = &sv_zones[sv_randi(SV_NZONES)];
        const char *n = sv_randi(2) ? z->swarm[sv_randi(3)] : z->fly[sv_randi(3)];
        if (sv_allowed(n)) return n;
    }
    return E(Leever);
}
static void sv_endless_wave(int k) {   // k: endless waves so far, from 0
    for (int i = 0; i < 3; i++) sv_endless_kinds[i] = sv_any_swarm();
    sv_endless_kinds[3] = NULL;
    sv_endless.main_share = 0.6;
    sv_endless.every_s = 1.0 - 0.05 * k < 0.5 ? 0.5 : 1.0 - 0.05 * k;
    sv_endless.group = 6 + k / 2 > 10 ? 10 : 6 + k / 2;
    sv_endless.most = 45 + k > 50 ? 50 : 45 + k;
}

static const char *sv_slot(const SvZone *z, int role, int tier) {   // a harder slot of a one-version family: the zone's next family with that version
    int got;
    const char *n = sv_role_kind(z, role), *v = sv_version(n, tier, &got);
    if (got == tier) return v;
    static const int roles[] = {R_S0, R_S1, R_S2, R_F0, R_F1, R_F2};
    for (int i = 0; i < 6; i++) {
        const char *ov = sv_version(sv_role_kind(z, roles[i]), tier, &got);
        if (got == tier) return ov;
    }
    return v;
}

static const char *sv_pick(const SvZone *z, const SvWave *w, int endless) {
    const char *kinds[4] = {0};
    int k = 0;
    for (int i = 0; i < 4; i++) {
        const char *n = endless ? sv_endless_kinds[i] : (w->roles[i] ? sv_slot(z, w->roles[i], w->tiers[i]) : NULL);
        if (n) kinds[k++] = n;
    }
    if (!k) return NULL;
    if (k == 1) return kinds[0];
    if (w->main_share > 0) {
        if (sv_rand() < w->main_share) return kinds[0];
        return kinds[1 + sv_randi(k - 1)];
    }
    return kinds[sv_randi(k)];
}

/* ((Survivors) Bosses that do not finish dying. With their story death step gone (survivors_unpacked) a story boss plays
   its own death but may wait for a signal its story event would have sent (DeathReasonProcedures IsWaitForSignal), and
   stay as a shell or an invisible body. A boss (Enemy_DungeonBoss_*, Enemy_MiddleBoss_*) whose life ran out and that is
   still updating SV_REAP_AFTER_NS later is removed with the game's own remove request (survivors_actor_remove). Only
   while it still updates (its damage update seen in the last half second): an actor already gone is never touched. On
   the game's thread, from the player's update. */
#define SV_REAP_AFTER_NS 6000000000LL
static void sv_boss_reap(Ctx *c, int64_t now) {
    static struct {
        uint64_t d, actor;
        int64_t dead_at;
        int done;
    } r[16];
    uint64_t take[4];
    char names[4][48];
    int nt = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES; i++) {
        const SvFoe *f = &sv_foes[i];
        if (!f->d || !f->enemy || !f->dead || now - f->seen > 500000000LL) continue;
        if (strncmp(f->name, "Enemy_DungeonBoss_", 18) && strncmp(f->name, "Enemy_MiddleBoss_", 17)) continue;
        int k = -1, free_k = -1;
        for (int j = 0; j < 16; j++) {
            if (r[j].d == f->d && r[j].actor == f->actor) k = j;
            else if (free_k < 0 && (!r[j].d || now - r[j].dead_at > 60000000000LL)) free_k = j;
        }
        if (k < 0) {
            if (free_k >= 0) r[free_k].d = f->d, r[free_k].actor = f->actor, r[free_k].dead_at = now, r[free_k].done = 0;
            continue;
        }
        if (!r[k].done && now - r[k].dead_at > SV_REAP_AFTER_NS && nt < 4) {
            r[k].done = 1, take[nt] = f->actor;
            memcpy(names[nt], f->name, sizeof names[nt]);
            nt++;
        }
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < nt; i++) {
        hos_log("survivors: boss end: %s still in the world %lld s after its life ran out: removed", names[i],
                (long long)(SV_REAP_AFTER_NS / 1000000000LL));
        survivors_actor_remove(c, take[i], names[i]);
    }
}

/* ((Survivors) The boss room. A zone with a boss room (sv_arenas) has no boss at 10:00: the game's own blue boss-exit
   portal (Obj_WarpPoint_A_01: a model and its light only, no AI of its own) opens a few metres from Link, the last
   wave goes on, and Link stepping into it changes the map with the host's own map change (host/hos_main.c, the "!banc"
   command: the game's map-change event, as its entrance actors ask it). In that room the boss is the game's own,
   placed by its map, with all its attacks; no waves and no spawn list there (sv_in_boss_room). */
typedef struct {
    const char *zone, *banc, *start, *arrive, *boss;
    const char *out;   // the game's cutscene after the boss dies (its story death event's EventTransition); NULL: none
    float mid[3], edge;   // the room's floor middle and how far out its floor surely reaches (the ceiling waves come from there)
} SvArena;
static const SvArena sv_arenas[] = {
    // (Gohma's room: start point DefeatBoss on her floor, y 47; she stands at 18.5 60 67.8. read from the map's Banc)
    // (her ceiling: she hangs from it at y 60, its props at 61; an 18 m camera left the room: black, played 2026-12-03)
    // (the game's Boss Rush map for her, not the Deku Tree's room: a copy of her room that does not depend on the save,
    //  reached with the game's own rematch map change (wiki maps-areas.md, "Boss Rush"; the Deku Tree's room was black at
    //  DefeatBoss and showed the save's beaten room, 2026-12-04))
    // (the game's own call, read from DreamBossStage Rematch_Gohma -> SubEvent_AllBossBattle ChildBossStageEnter ->
    //  BossStageEnterBase event 249: EventReserveBancChange GohmaStage, start GohmaStage, starter DreamRematch, boot
    //  InsideTheDekuTree_BossAppear, FadePattern 1. "start@starter": host/hos_main.c passes the two apart)
    // (no eye cap now: the camera goes through the ceiling and the near plane cuts the roof away (room_cut,
    //  survivors_camera.c); the cap pulled the view down (user, 2026-12-04, in the Boss Rush room))
    // (Dm_Deku_BossOut: Get_StoneOfForest Boss_Win and Boss_Win_DreamWorld play it; wiki boss-defeat-event.md)
    {"forest", "GohmaStage", "GohmaStage@DreamRematch", "InsideTheDekuTree_BossAppear", E(DungeonBoss_Gohma), "Dm_Deku_BossOut",
     // (mid: the map's DestinationAnchor "center" and the boss-exit warp, 21.0 47.1 67.6; its floor's grass and props stand up
     //  to 21-24 m from it, the door at x -1 (22 m): edge 20. Read from DreamWorld/GohmaStage_{Static,Dynamic})
     {21.0f, 47.1f, 67.6f}, 20.0f},
};
#define SV_NARENAS (int)(sizeof sv_arenas / sizeof sv_arenas[0])
#define SV_PORTAL_REACH 1.5f   // metres from its middle, flat
#define SV_PORTAL_RING 7.0f    // metres from Link where it opens
static const SvArena *sv_arena_of_zone(const SvZone *z) {
    for (int i = 0; i < SV_NARENAS; i++)
        if (!strcmp(sv_arenas[i].zone, z->id)) return &sv_arenas[i];
    return NULL;
}
static const SvArena *sv_arena_of_map(const char *map) {
    for (int i = 0; i < SV_NARENAS; i++)
        if (!strncmp(map, sv_arenas[i].banc, strlen(sv_arenas[i].banc))) return &sv_arenas[i];
    return NULL;
}
static volatile int sv_in_boss_room;   // the map is a boss room (survivors_spawn.c leaves it alone)
static volatile float sv_room_floor = NAN;
int survivors_boss_room(void) { return sv_in_boss_room; }
double survivors_run_seconds(void) { return sv_run_on ? sv_run_minutes * 60.0 : -1; }   // (the run's clock; -1: no run)
static const SvZone *volatile sv_zone_now;
int survivors_zone_is(const char *id) { const SvZone *z = sv_zone_now; return sv_run_on && z && !strcmp(z->id, id); }
float survivors_boss_room_floor(void) { return sv_in_boss_room ? sv_room_floor : NAN; }
/* (a boss room's HUD: until her intro is over (sv_room_waves), no XP bar and no hearts; after it, both again (user,
   2026-12-04). -1 not in a boss room, 0 arrived, the intro not over, 1 the intro over) */
static volatile int sv_room_intro_over;
int survivors_boss_room_hud(void) { return sv_in_boss_room ? sv_room_intro_over : -1; }

static struct {
    const SvArena *to;
    float pos[3];
    double scroll[2];   // survivors_scrolled when pos was last moved with the floor
    uint64_t actor;
    int tries, made;
    int64_t look, sent_at;
} sv_portal;
void hos_oot_live_crawl(const char *line);   // host/hos_main.c: "!banc <map> <start point> <arrival event> keep"

/* (when Link stepped into the portal: the field's run spawns nothing more and the boss room is looked for at every tick until
   it is seen, or 30 s. Before, the room was looked for once a second: in that gap the field run saw the new map, started
   again there, caught up to 10:00 and queued wave 14 and the field's boss into Gohma's room, 2026-12-04) */
static int64_t sv_portal_taken_at;
int survivors_portal_loading(void) { return sv_portal_taken_at && hos_now_ns() - sv_portal_taken_at < 30000000000LL && !sv_in_boss_room; }
static void sv_portal_open(Ctx *c, const SvArena *to, uint64_t actor) {
    float link[3], pos[3];
    memcpy(link, A64_PTR(actor + 0x31c), sizeof link);
    for (int tries = 0; tries < 8; tries++) {   // (on ground within Link's reach, as the waves place theirs)
        const double angle = sv_rand() * 6.283185307;
        memcpy(pos, link, sizeof pos);
        pos[0] += (float)(SV_PORTAL_RING * sin(angle)), pos[2] += (float)(SV_PORTAL_RING * cos(angle));
        if (survivors_ground_place(link, pos, 0.0f)) break;
        pos[1] = link[1];   // (none found: at Link's own height)
    }
    memset(&sv_portal, 0, sizeof sv_portal);
    sv_portal.to = to;
    memcpy(sv_portal.pos, pos, sizeof pos);
    sv_portal.scroll[0] = survivors_scrolled[0], sv_portal.scroll[1] = survivors_scrolled[1];
    sv_portal.made = survivors_create(c, SV_PORTAL_ACTOR, pos, 1.0f);
    hos_log("survivors: portal: %s at %.1f %.1f %.1f (Link at %.1f %.1f %.1f): %s, to %s %s", SV_PORTAL_ACTOR, pos[0], pos[1],
            pos[2], link[0], link[1], link[2], sv_portal.made ? "made" : "NOT made (the way still opens there)", to->banc, to->start);
}

static void sv_portal_tick(Ctx *c, uint64_t actor, int64_t now) {
    if (!sv_portal.to) return;
    const double sx = survivors_scrolled[0] - sv_portal.scroll[0], sz = survivors_scrolled[1] - sv_portal.scroll[1];
    if (sx != 0 || sz != 0) {   // the floor scrolled: with no actor of its own the place moves as the actors near Link did
        sv_portal.scroll[0] = survivors_scrolled[0], sv_portal.scroll[1] = survivors_scrolled[1];
        if (!sv_portal.actor) sv_portal.pos[0] += (float)sx, sv_portal.pos[2] += (float)sz;
    }
    if (sv_portal.made && !sv_portal.actor && sv_portal.tries < 20 && now >= sv_portal.look) {
        sv_portal.look = now + 500000000LL, sv_portal.tries++;
        uint64_t found[2];
        if (survivors_actors_named(c, SV_PORTAL_ACTOR, sv_portal.pos, 4.0f, found, 2) > 0) {
            sv_portal.actor = found[0];
            hos_log("survivors: portal: actor %#llx found after %d looks", (unsigned long long)found[0], sv_portal.tries);
        } else if (sv_portal.tries == 20)
            hos_log("survivors: portal: no %s found near %.1f %.1f %.1f (the way still opens there)", SV_PORTAL_ACTOR,
                    sv_portal.pos[0], sv_portal.pos[1], sv_portal.pos[2]);
    }
    if (sv_portal.actor && sv_plausible(sv_portal.actor + 0x31c, 12)) {
        float at[3];
        memcpy(at, A64_PTR(sv_portal.actor + 0x31c), sizeof at);
        if (isfinite(at[0]) && isfinite(at[1]) && isfinite(at[2])) memcpy(sv_portal.pos, at, sizeof at);
    }
    float link[3];
    memcpy(link, A64_PTR(actor + 0x31c), sizeof link);
    if (hypot(link[0] - sv_portal.pos[0], link[2] - sv_portal.pos[2]) > SV_PORTAL_REACH || fabs(link[1] - sv_portal.pos[1]) > 2.5) return;
    if (sv_portal.sent_at && now - sv_portal.sent_at < 10000000000LL) return;   // (asked: the map change takes a few seconds)
    sv_portal.sent_at = now;
    char line[256];
    snprintf(line, sizeof line, "!banc %s %s %s keep", sv_portal.to->banc, scfg.boss_room_start[0] ? scfg.boss_room_start : sv_portal.to->start,
             scfg.boss_room_arrive[0] ? scfg.boss_room_arrive : sv_portal.to->arrive);
    hos_log("survivors: portal: Link stepped in: %s", line);
    __atomic_store_n(&survivors_keep_heading, 1, __ATOMIC_RELEASE);   // (the boss room seen as the field was)
    sv_portal_taken_at = hos_now_ns(), sv_qhead = sv_qn = 0;   // (the field run held until the room is seen: survivors_waves_tick)
    hos_oot_live_crawl(line);
}

/* ((Survivors, test) The boss room's black screen (docs/survivors-waves.md): the map arrives, Link moves, the pause menu
   runs, yet nothing of the game shows. Once a second for the first 30 s in a boss room, then on a change: whether an
   event plays (EventMgr +0x68), Link's place, and the game's screens drawn now: the UI manager M = *(*(main+0x4c7e098)),
   M+0x18 the screens' count, M+0x20 a byte each (1 drawn), M+0x10 the screens, a screen's name at +0x178 (as read for
   GameUIModule::draw2DOverlay_, 2026-12-03). A fade left on shows here as EventFade_00 or LoadingFade_00. */

static void sv_room_watch(Ctx *c, uint64_t actor, int64_t now, int arrived) {
    static int64_t since, next;
    static char last[512];
    if (arrived) since = now, next = 0, last[0] = 0;
    if (now < next) return;
    next = now + 1000000000LL;
    char drawn[400] = "";
    size_t used = 0;
    uint64_t slot = 0, m = 0, flags = 0, screens = 0;
    int32_t count = 0, nscreens = 0;
    if (sv_plausible(0x84c9e098ULL, 8)) memcpy(&slot, A64_PTR(0x84c9e098ULL), 8);
    if (slot && sv_plausible(slot, 8)) memcpy(&m, A64_PTR(slot), 8);
    if (m && sv_plausible(m, 0x28)) {
        memcpy(&nscreens, A64_PTR(m + 8), 4), memcpy(&count, A64_PTR(m + 0x18), 4);
        memcpy(&screens, A64_PTR(m + 0x10), 8), memcpy(&flags, A64_PTR(m + 0x20), 8);
    }
    const int n = count < nscreens ? count : nscreens;
    for (int i = 0; flags && screens && n > 0 && n <= 4096 && i < n && sv_plausible(flags + (uint64_t)i, 1); i++) {
        if (*(const uint8_t *)A64_PTR(flags + (uint64_t)i) != 1 || !sv_plausible(screens + 8 * (uint64_t)i, 8)) continue;
        uint64_t screen, name;
        memcpy(&screen, A64_PTR(screens + 8 * (uint64_t)i), 8);
        if (!screen || !sv_plausible(screen + 0x178, 8)) continue;
        memcpy(&name, A64_PTR(screen + 0x178), 8);
        if (!name || !sv_plausible(name, 1)) continue;
        used += (size_t)snprintf(drawn + used, sizeof drawn - used, " %.40s", (const char *)A64_PTR(name));
        if (used >= sizeof drawn - 48) break;
    }
    const uint64_t events = oot_singleton(c, OOT_EVENTMGR_SLOT);
    const int event = events && sv_plausible(events + 104, 8) && *(const uint64_t *)A64_PTR(events + 104) != 0;
    int loading = -1;   // (Sequence_IsLoadingBanc: the game still loading the map; -1 not read)
    oot_gamedata_get_bool(c, 0xef2b60c2u, &loading);
    char now_text[512];
    snprintf(now_text, sizeof now_text, "event %d, map loading %d, screens drawn:%s", event, loading, m ? (drawn[0] ? drawn : " none") : " (no UI manager)");
    if (now - since > 30000000000LL && !strcmp(now_text, last)) return;
    snprintf(last, sizeof last, "%s", now_text);
    float at[3] = {NAN, NAN, NAN};
    if (actor && sv_plausible(actor + 0x31c, 12)) memcpy(at, A64_PTR(actor + 0x31c), sizeof at);
    hos_log("survivors: boss room watch %.0f s: %s; Link at %.1f %.1f %.1f", (now - since) / 1e9, now_text, at[0], at[1], at[2]);
}

/* ((Survivors) Gohma's ceiling phase in her boss room (user, 2026-12-04). Her AI keeps her on the ceiling until a hit makes
   her react (notes/ghidra/ai-graphs.md, "Gohma's ceiling phase"): a player with no slingshot could never bring her down.
   So it is a scripted phase: while she is up (more than SV_UP_M above Link, no event playing), waves come from the zone
   and the wave the run was at when Link stepped into the portal (its kinds, group, most, and its life: the run's clock
   stops in the boss room); her own AI ends the phase after ceiling_wait (sv_ainb_gohma_ceiling). Once she is down the waves stop and the
   enemies not yet made are dropped. It may come again: each time she goes back up. */
#define SV_UP_M 5.0f
#define SV_UP_S 75   // (only a log past this: her own AI ends the phase, sv_ainb_gohma_ceiling)
static int sv_boss_find(const char *name, float pos[3], int64_t now) {
    int found = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES && !found; i++) {
        const SvFoe *f = &sv_foes[i];
        if (f->d && !f->dead && now - f->seen < 1000000000LL && !strcmp(f->name, name)) memcpy(pos, f->pos, 3 * sizeof(float)), found = 1;
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    return found;
}
static void sv_room_drop(Ctx *c, const SvArena *a, const float boss[3]) {   // (her own AI brings her down: sv_ainb_gohma_ceiling)
    (void)c;
    hos_log("survivors: boss room: %s still on the ceiling at %.1f %.1f %.1f after %d s (ceiling_wait %d s: her AI's wait not ended yet)",
            a->boss, boss[0], boss[1], boss[2], SV_UP_S, scfg.ceiling_wait);
}
static void sv_room_waves(Ctx *c, uint64_t actor, int64_t now, const SvArena *a, const SvZone *z, int wave, int arrived) {
    static int up, phases, intro;   // intro: 0 not seen yet, 1 playing, 2 over
    static int64_t up_since, next_group, dropped_at, arrived_at, quiet_since;
    if (arrived) up = 0, phases = 0, intro = 0, dropped_at = 0, arrived_at = now, quiet_since = 0, sv_qhead = sv_qn = 0;
    float boss[3], link[3];
    memcpy(link, A64_PTR(actor + 0x31c), sizeof link);
    const uint64_t events = oot_singleton(c, OOT_EVENTMGR_SLOT);
    const int event = events && recomp_load64(c, events + 104) != 0;
    if (getenv("TRIFORCE_SURVIVORS_BOSS_TRACE")) {   // (tests: where the boss is, for a test that walks Link to her)
        static int64_t next_trace;
        float at[3];
        if (now >= next_trace && sv_boss_find(a->boss, at, now))
            next_trace = now + 500000000LL, hos_log("survivors: boss trace: %s at %.1f %.1f %.1f, Link at %.1f %.1f %.1f, event %d",
                                                     a->boss, at[0], at[1], at[2], link[0], link[1], link[2], event);
    }
    /* (no phase before her intro has played and ended: she hangs 13 m up as the map loads, before the event starts, and
       the first build's waves began there, 2026-12-04. With no event within 30 s of the arrival, the fight starts anyway) */
    /* (the arrival's own event ends and her intro starts a moment later: over once no event has played for 3 s, 2026-12-04) */
    if (event) quiet_since = 0;
    else if (!quiet_since) quiet_since = now;
    if (event && intro < 2) intro = 1;
    else if (!event && ((intro == 1 && now - quiet_since > 3000000000LL) || (intro == 0 && now - arrived_at > 30000000000LL))) {
        if (intro != 2) hos_log("survivors: boss room: %s; the XP bar and the hearts shown", intro == 1 ? "the intro over: the fight starts" : "no intro within 30 s: the fight starts");
        intro = 2;
    }
    sv_room_intro_over = intro == 2;
    const int on_ceiling = intro == 2 && !event && !survivors_held && sv_boss_find(a->boss, boss, now) && boss[1] - link[1] > SV_UP_M &&
                           boss[1] - link[1] < 30.0f;   // (75 m once, Link not yet placed: not her ceiling)
    if (on_ceiling && !up) {
        up = 1, up_since = now, next_group = now, dropped_at = 0, phases++;
        hos_log("survivors: boss room: %s on the ceiling (%.1f m above Link), phase %d: %s waves (wave %d) until she comes down (ceiling_wait %d s)", a->boss,
                boss[1] - link[1], phases, z->id, wave + 1, scfg.ceiling_wait);
    } else if (!on_ceiling && up && !event && !survivors_held) {
        up = 0;
        sv_qhead = sv_qn = 0;
        hos_log("survivors: boss room: %s down after %.0f s: the waves stop (%d alive)", a->boss, (now - up_since) / 1e9, sv_alive(now, NULL));
    }
    if (!up || !scfg.waves) return;
    sv_run_on = 1;   // (the life of what is made: the run's, at the portal's time)
    if (event || survivors_held) return;   // (none made while an event plays: the first build made 133 through one)
    if (now - up_since >= (int64_t)SV_UP_S * 1000000000LL && (!dropped_at || now - dropped_at > 30000000000LL)) {
        dropped_at = now;
        sv_room_drop(c, a, boss);
    }
    const SvWave *w = &sv_waves[wave >= 0 ? wave : 0];
    if (w->every_s > 0 && now >= next_group) {
        next_group = now + (int64_t)(w->every_s * 1e9);
        const int room = survivors_difficulty_count(w->most) - sv_alive(now, NULL) - sv_qn;
        for (int i = 0; i < survivors_difficulty_count(w->group) && i < room; i++) sv_push(sv_pick(z, w, 0), 0);
    }
    if (!sv_qn) return;
    const char *name = sv_queue[sv_qhead].name;
    sv_qhead = (sv_qhead + 1) % SV_QUEUE, sv_qn--;
    /* (from the room's edge: a ring 3 m deep inside the floor's known reach around its middle, at least 8 m from Link; the
       room's own numbers, so never behind its walls wherever Link stands) */
    float pos[3];
    for (int tries = 0; tries < 12; tries++) {
        const double angle = sv_rand() * 6.283185307, radius = a->edge - 3 * sv_rand();
        pos[0] = a->mid[0] + (float)(radius * sin(angle)), pos[1] = a->mid[1] + 1.0f, pos[2] = a->mid[2] + (float)(radius * cos(angle));
        if (hypot(pos[0] - link[0], pos[2] - link[2]) >= 8.0) break;
    }
    static int told;
    if (!survivors_create(c, name, pos, 1.0f)) {
        if (told < 20) told++, hos_log("survivors: boss room: %s at %.1f %.1f %.1f: not created", name, pos[0], pos[1], pos[2]);
    } else
        sv_kind_note(name, now);
}

static volatile int sv_skip_s, sv_boss_ask;
void survivors_waves_skip(int seconds) { __atomic_add_fetch(&sv_skip_s, seconds, __ATOMIC_ACQ_REL); }
void survivors_waves_boss_now(void) { __atomic_store_n(&sv_boss_ask, 1, __ATOMIC_RELEASE); }

static int sv_foes_clear(Ctx *c, int64_t now, const char *keep, int64_t seen_ns) {
    uint64_t take[32];
    char names[32][48];
    int n = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES && n < 32; i++) {
        const SvFoe *f = &sv_foes[i];
        if (!f->d || !f->enemy || !f->actor || now - f->seen > seen_ns || survivors_actor_leaving(f->actor)) continue;
        if (keep && !strcmp(f->name, keep)) continue;
        take[n] = f->actor, memcpy(names[n], f->name, sizeof names[n]), n++;
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < n; i++) survivors_actor_remove(c, take[i], names[i]);
    return n;
}

/* ((Survivors) After the room's boss dies: the game's own boss-out cutscene, then the run's end (wiki
   boss-defeat-event.md). Survivors cuts the boss's story death event (sv_ainb_no_story_death), so the host asks for the
   cutscene that event plays. sv_boss_out_tick returns 1 once, when the run may end. */
#define SV_OUT_ASK_NS 5000000000LL     // the request retried while the game refuses it (another event, a map load)
#define SV_OUT_START_NS 5000000000LL   // from the request to EventMgr +104 set
#define SV_OUT_CAP_NS 120000000000LL   // longest wait for it to end
static struct { int state; int64_t since; const char *name; } sv_out;   // state: 0 off, 1 asking, 2 asked, 3 playing
static int sv_event_playing(Ctx *c) {
    const uint64_t events = oot_singleton(c, OOT_EVENTMGR_SLOT);
    return events && sv_plausible(events + 104, 8) && *(const uint64_t *)A64_PTR(events + 104) != 0;
}
static void sv_boss_out_begin(const SvArena *a, int64_t now) {
    sv_out.state = a->out ? 1 : 0, sv_out.since = now, sv_out.name = a->out;
}
static int sv_boss_out_tick(Ctx *c, uint64_t actor, int64_t now) {
    if (!sv_out.state) return 0;
    const int64_t t = now - sv_out.since;
    const int playing = sv_event_playing(c);
    const char *end = NULL;
    if (sv_out.state == 1) {
        if (hos_oot_start_event(c, actor, sv_out.name)) sv_out.state = 2, sv_out.since = now, hos_log("survivors: boss room: %s asked", sv_out.name);
        else if (t > SV_OUT_ASK_NS) end = "the game refused it";
    } else if (sv_out.state == 2) {
        if (playing) sv_out.state = 3, sv_out.since = now, hos_log("survivors: boss room: %s plays", sv_out.name);
        else if (t > SV_OUT_START_NS) end = "it did not start";
    } else if (!playing) end = "it is over";
    else if (t > SV_OUT_CAP_NS) end = "still playing at the time cap";
    if (!end) return 0;
    hos_log("survivors: boss room: %s: %s after %.1f s: the run ends", sv_out.name, end, t / 1e9);
    sv_out.state = 0;
    return 1;
}

// The room's map has its own hidden Obj_WarpPoint_A_01 at its middle; only the portal made here ends the run
#define SV_HEART_ACTOR "Obj_Heart_Container"
#define SV_HEART_AWAY_M 3.0f    // metres from Link, to the room's middle
#define SV_EXIT_AWAY_M 6.0f     // metres from Link, to the room's middle
#define SV_HEART_REACH_M 1.0    // flat metres from the heart's middle
#define SV_EXIT_REACH_M 1.2     // flat metres from the portal's middle
#define SV_END_CLEAR_NS 5000000000LL   // the other enemies are taken away for this long after the cutscene
static struct {
    int on, heart_made, heart_taken, heart_looks, waited, cleared;
    const SvArena *a;
    float heart[3], exit[3];
    uint64_t heart_actor;
    int64_t since, next_look, touched;
} sv_end;
static void sv_end_place(const float link[3], const SvArena *a, float dist, float side, float out[3]) {
    double dx = a->mid[0] - link[0], dz = a->mid[2] - link[2], len = hypot(dx, dz);
    if (len < 0.5) dx = 1, dz = 0, len = 1;
    dx /= len, dz /= len;
    memcpy(out, link, 3 * sizeof(float));
    out[0] += (float)(dx * dist - dz * side), out[2] += (float)(dz * dist + dx * side);
    if (!survivors_ground_place(link, out, 0.0f)) out[1] = link[1];
}
static void sv_end_begin(Ctx *c, const SvArena *a, int64_t now) {
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    const unsigned bit = 1u << (unsigned)(a - sv_arenas);
    memset(&sv_end, 0, sizeof sv_end);
    sv_end.on = 1, sv_end.a = a, sv_end.since = now;
    sv_qhead = sv_qn = 0;
    sv_end_place(link, a, SV_HEART_AWAY_M, 0.0f, sv_end.heart);
    sv_end_place(link, a, SV_EXIT_AWAY_M, 2.5f, sv_end.exit);
    if (survivors_progress()->boss_hearts & bit) {
        hos_log("survivors: boss end: %s's heart was taken in an earlier run: no heart now", a->boss);
    } else {
        sv_end.heart_made = survivors_create(c, SV_HEART_ACTOR, sv_end.heart, 1.0f);
        hos_log("survivors: boss end: %s at %.1f %.1f %.1f (Link at %.1f %.1f %.1f): %s", SV_HEART_ACTOR, sv_end.heart[0], sv_end.heart[1],
                sv_end.heart[2], link[0], link[1], link[2], sv_end.heart_made ? "made" : "NOT made");
    }
    const int exit_made = survivors_create(c, SV_PORTAL_ACTOR, sv_end.exit, 1.0f);
    hos_log("survivors: boss end: %s at %.1f %.1f %.1f: %s (the end screen opens when Link steps in)", SV_PORTAL_ACTOR, sv_end.exit[0],
            sv_end.exit[1], sv_end.exit[2], exit_made ? "made" : "NOT made (the way still opens there)");
}
static void sv_end_heart_take(const char *how) {
    const unsigned bit = 1u << (unsigned)(sv_end.a - sv_arenas);
    SurvivorsProgress *p = survivors_progress();
    p->boss_hearts |= bit;
    survivors_progress_changed();
    sv_end.heart_taken = 1;
    hos_log("survivors: boss end: the heart taken (%s): +1 heart for good, %d boss hearts now (boss_hearts=%u saved)", how,
            __builtin_popcount(p->boss_hearts), p->boss_hearts);
}
static int sv_end_tick(Ctx *c, int64_t now) {
    if (!sv_end.on) return 0;
    if (!sv_in_boss_room) {
        hos_log("survivors: boss end: left the room before the portal: the end screen now");
        sv_end.on = 0;
        return 1;
    }
    if (now - sv_end.since < SV_END_CLEAR_NS) sv_end.cleared += sv_foes_clear(c, now, sv_end.a->boss, SV_END_CLEAR_NS);
    else if (sv_end.cleared >= 0) hos_log("survivors: boss end: %d other enemies taken away", sv_end.cleared), sv_end.cleared = -1;
    if (now < sv_end.next_look) return 0;
    sv_end.next_look = now + 100000000LL;
    const float link[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    if (sv_end.heart_made && !sv_end.heart_taken) {
        uint64_t found[2];
        const int n = survivors_actors_named(c, SV_HEART_ACTOR, sv_end.heart, 3.0f, found, 2);
        if (n > 0 && !sv_end.heart_actor) sv_end.heart_actor = found[0], hos_log("survivors: boss end: the heart's actor %#llx found", (unsigned long long)found[0]);
        if (n > 0 && sv_plausible(found[0] + 0x31c, 12)) {
            float at[3];
            memcpy(at, A64_PTR(found[0] + 0x31c), sizeof at);
            if (isfinite(at[0]) && isfinite(at[1]) && isfinite(at[2])) memcpy(sv_end.heart, at, sizeof at);
        }
        if (!n && sv_end.heart_actor) sv_end_heart_take("its actor is gone");
        else if (!n && ++sv_end.heart_looks == 50) hos_log("survivors: boss end: the heart's actor not found in 5 s: Link takes it at its place");
        const double away = hypot(link[0] - sv_end.heart[0], link[2] - sv_end.heart[2]);
        if (!sv_end.heart_taken && away <= SV_HEART_REACH_M && fabs(link[1] - sv_end.heart[1]) < 2.0) {
            sv_end.touched = now;
            sv_end_heart_take("Link touched it");
        }
    }
    if (sv_end.heart_taken && sv_end.heart_actor && sv_end.touched && now - sv_end.touched > 2000000000LL) {
        uint64_t found[2];
        if (survivors_actors_named(c, SV_HEART_ACTOR, sv_end.heart, 3.0f, found, 2) > 0) survivors_actor_remove(c, found[0], SV_HEART_ACTOR);
        else hos_log("survivors: boss end: the heart's actor went by itself");
        sv_end.touched = 0;
    }
    const double away = hypot(link[0] - sv_end.exit[0], link[2] - sv_end.exit[2]);
    if (away > SV_EXIT_REACH_M || fabs(link[1] - sv_end.exit[1]) > 2.5) return 0;
    if (sv_end.heart_made && !sv_end.heart_taken) {
        if (!sv_end.waited++) hos_log("survivors: boss end: Link at the portal before the heart is taken: the portal waits");
        return 0;
    }
    hos_log("survivors: boss end: Link stepped into the portal (%.1f m): the end screen", away);
    sv_end.on = 0;
    return 1;
}

void survivors_waves_tick(Ctx *c, uint64_t actor, uint64_t components, int64_t now) {
    static int in_field, wave, next_event, boss_seen, won, fails, fallback, endless_k;
    static int cleared;
    int survivors_editor_editing(void);   // ((level editor) a level edited: no waves until Play it, survivors_editor.c)
    if (survivors_editor_editing()) return;
    if (survivors_hub_leaving()) {
        sv_qhead = sv_qn = 0;
        if (in_field) hos_log("survivors: waves: run over (the Chamber loads)");
        in_field = 0, sv_run_on = 0;
        const int n = sv_foes_clear(c, now, NULL, 2000000000LL);
        if (n) cleared += n;
        else if (cleared) hos_log("survivors: waves: %d enemies asked to go before the Chamber loads", cleared), cleared = 0;
        return;
    }
    if (cleared) hos_log("survivors: waves: %d enemies asked to go before the Chamber loads", cleared), cleared = 0;
    static int64_t last, clock, start_at, next_group, boss_at, boss_gone_at, next_map;
    static const char *boss;
    static const SvZone *zone;
    static char run_map[80];
    static int64_t next_room;
    static int room_seen, room_won;
    double stretch = survivors_difficulty().clock_stretch, boss_s = SV_BOSS_AT * stretch;   // real seconds
    if (topdown_field && !sv_in_boss_room) sv_boss_reap(c, now);   // (with waves off too: the spawn list's bosses; a room's boss goes with its cutscene)
    const int portal_taken = sv_portal_taken_at && now - sv_portal_taken_at < 30000000000LL && !sv_in_boss_room;
    if (!topdown_field) sv_in_boss_room = 0, room_seen = room_won = 0;
    else if (now >= next_room || portal_taken) {   // (a boss room: its own boss only, with waves on or off)
        char map[80] = "";
        next_room = now + 1000000000LL;
        oot_gamedata_string(c, 0x1d6189dau, map, sizeof map);
        const SvArena *a = map[0] ? sv_arena_of_map(map) : NULL;
        if (!!a != sv_in_boss_room) {
            hos_log("survivors: %s boss room (%s)%s", a ? "in a" : "out of the", map, a ? ": its own boss only, no waves, no spawn list" : "");
            room_seen = room_won = 0, sv_room_intro_over = 0;
        }
        sv_room_floor = a ? a->mid[1] : NAN;
        sv_in_boss_room = a != NULL;
        if (a) sv_portal_taken_at = 0;
        if (a && !room_won) {
            if (sv_alive(now, a->boss)) room_seen = 1;
            else if (room_seen) {
                room_won = 1, hos_log("survivors: boss room: %s down: run won, %s", a->boss, a->out ? a->out : "the end screen");
                if (a->out) sv_boss_out_begin(a, now);
                else survivors_run_end_won(now);
            }
        }
    }
    if (!sv_in_boss_room) sv_out.state = 0;
    if (sv_boss_out_tick(c, actor, now)) {
        const SvArena *a = NULL;
        char map[80] = "";
        oot_gamedata_string(c, 0x1d6189dau, map, sizeof map);
        if (map[0] && sv_in_boss_room) a = sv_arena_of_map(map);
        if (a) sv_end_begin(c, a, now);
        else hos_log("survivors: boss end: the room's map (%s) not known: the end screen now", map), survivors_run_end_won(now);
    }
    if (sv_end_tick(c, now)) survivors_run_end_won(now);
    static int watched;   // (sv_room_watch: a new arrival starts its 30 s again)
    if (!sv_in_boss_room) watched = 0;
    if (sv_in_boss_room) {
        const int arrived = !watched;
        sv_room_watch(c, actor, now, arrived);
        watched = 1;
        if (in_field) hos_log("survivors: waves: run over (the boss room)");
        in_field = 0, sv_run_on = 0;
        memset(&sv_portal, 0, sizeof sv_portal);
        {   /* (the zone and wave the run was at when Link stepped in; a load straight into the room: the arena's zone, the last wave) */
            char map[80] = "";
            oot_gamedata_string(c, 0x1d6189dau, map, sizeof map);
            const SvArena *a = sv_arena_of_map(map);
            const SvZone *z = zone;
            if (!z || sv_arena_of_zone(z) != a) {
                z = NULL;
                for (int i = 0; i < SV_NZONES && a && !z; i++)
                    if (!strcmp(sv_zones[i].id, a->zone)) z = &sv_zones[i];
                if (arrived) wave = SV_NWAVES - 2;
            }
            if (a && z && actor) sv_room_waves(c, actor, now, a, z, wave, arrived);
        }
        return;
    }
    if (portal_taken) return;   // (on the way to the boss room: the run as it was, nothing made)
    if (!scfg.waves || !survivors_lvl.waves || !topdown_field || survivors_hub_live || !actor) {   // (the hub: no waves)
        if (in_field) hos_log("survivors: waves: run over at %d:%02d (left the field)", (int)(clock / 60000000000LL),
                              (int)(clock / 1000000000LL % 60));
        in_field = 0, sv_run_on = 0;
        return;
    }
    if (in_field && now >= next_map) {   // (another map: a new run, with that map's zone)
        char map[80] = "";
        next_map = now + 2000000000LL;
        oot_gamedata_string(c, 0x1d6189dau, map, sizeof map);
        if (map[0] && strcmp(map, run_map)) {
            hos_log("survivors: waves: map %s now (was %s): a new run", map, run_map);
            in_field = 0;
        }
    }
    if (!in_field) {
        run_map[0] = 0;
        oot_gamedata_string(c, 0x1d6189dau, run_map, sizeof run_map);
        zone = sv_zone_for(run_map);
        sv_zone_now = zone;
        in_field = 1, sv_run_on = 1, sv_run_minutes = 0;
        survivors_difficulty_latch();
        stretch = survivors_difficulty().clock_stretch, boss_s = SV_BOSS_AT * stretch;
        memset(&sv_portal, 0, sizeof sv_portal);
        sv_boss_ask = 0;
        wave = -1, next_event = 0, boss_seen = 0, won = 0, fails = 0, fallback = 0, endless_k = -1;
        while (next_event < SV_NEVENTS && sv_events[next_event].at_s * stretch < scfg.wave_from_s) next_event++;   // (wave_from: the ones before it skipped)
        clock = (int64_t)scfg.wave_from_s * 1000000000LL, last = now, next_group = 0, boss_at = 0, boss_gone_at = 0, boss = zone->boss[0], next_map = now + 2000000000LL;
        start_at = now + (int64_t)scfg.spawn_first_s * 1000000000LL;
        sv_qhead = sv_qn = 0, sv_rng ^= (uint32_t)now;
        memset(sv_kinds, 0, sizeof sv_kinds);
        hos_log("survivors: waves: run starts in %d s: map %s, zone %s%s (%s), boss %s at %d:%02d%s", scfg.spawn_first_s,
                run_map[0] ? run_map : "unknown", zone->id, getenv("TRIFORCE_SURVIVORS_ZONE") ? " (TRIFORCE_SURVIVORS_ZONE)" : "",
                sv_daytime() ? "day" : "night", zone->boss[0], (int)boss_s / 60, (int)boss_s % 60, zone->endless ? ", then endless" : "");
        survivors_difficulty_log();
    }
    if (now < start_at) {
        last = now;
        return;
    }
    const int64_t dt = now - last;
    last = now;
    if (dt > 0 && dt < 500000000LL && !survivors_held) clock += dt;   /* a longer gap is the game paused: not counted */
    clock += (int64_t)__atomic_exchange_n(&sv_skip_s, 0, __ATOMIC_ACQ_REL) * 1000000000LL;
    if (__atomic_exchange_n(&sv_boss_ask, 0, __ATOMIC_ACQ_REL)) {
        const SvArena *to = !zone->endless ? sv_arena_of_zone(zone) : NULL;
        if (to) {
            hos_log("survivors: waves: debug: the portal to %s's room opens", to->boss);
            sv_portal_open(c, to, actor);
        } else {
            sv_event(zone, R_BOSS, 0, sv_life_factor());
            boss_at = now;
            hos_log("survivors: waves: debug: boss %s", zone->boss[0]);
        }
    }
    const double t = clock / 1e9, timeline = t / stretch;   // (timeline: seconds on the 10-minute table; health by the minute counts t)
    sv_run_minutes = t / 60.0;
    const int mm = (int)t / 60, ss = (int)t % 60;

    while (wave + 1 < SV_NWAVES && timeline >= sv_waves[wave + 1].at_s) {
        if (!zone->endless && sv_arena_of_zone(zone) && sv_waves[wave + 1].every_s <= 0) break;   // (a boss room's zone: the last wave goes on by the portal)
        const SvWave *w = &sv_waves[++wave];
        next_group = now;
        char kinds[256] = "";
        for (int i = 0, at = 0; i < 4 && w->roles[i] && at < (int)sizeof kinds; i++) {
            const char *n = sv_slot(zone, w->roles[i], w->tiers[i]);
            at += snprintf(kinds + at, sizeof kinds - at, "%s%s (%s, life %d)", i ? ", " : "", n ? n : "none", sv_tier_names[w->tiers[i]],
                           n ? sv_kind_life(n) : 0);
        }
        hos_log("survivors: waves: %d:%02d %s wave %d: %s, every %.1f s, group %d, most %d (%d alive)", mm, ss, zone->id, wave + 1,
                kinds[0] ? kinds : "no swarm", w->every_s, w->group, w->most, sv_alive(now, NULL));
    }
    while (next_event < SV_NEVENTS && timeline >= sv_events[next_event].at_s) {
        const SvWaveEvent *e = &sv_events[next_event++];
        if (e->role == R_BOSS && !zone->endless && sv_arena_of_zone(zone)) {   // (the boss waits in its own room)
            hos_log("survivors: waves: %d:%02d %s: the portal to %s's room opens", mm, ss, zone->id, sv_arena_of_zone(zone)->boss);
            sv_portal_open(c, sv_arena_of_zone(zone), actor);
            continue;
        }
        sv_event(zone, e->role, e->count, sv_life_factor());
        if (e->role == R_BOSS) boss_at = now;
        const char *what = e->role == R_BOSS ? zone->boss[0] : e->role == R_MINI0 ? zone->mini[0][0]
                         : e->role == R_MINI1                 ? zone->mini[1][0]
                                                              : sv_role_kind(zone, e->role);
        hos_log("survivors: waves: %d:%02d %s %s: %s (%d queued)", mm, ss, zone->id,
                e->role == R_BOSS ? "boss" : e->role >= R_MINI0 ? "mini-boss group" : "mix-in", what ? what : "none", sv_qn);
    }
    if (zone->endless && t >= boss_s + SV_ENDLESS_WAVE_S) {   // (the field goes on: harder each minute, all the zones' kinds)
        const int k = (int)((t - boss_s - SV_ENDLESS_WAVE_S) / SV_ENDLESS_WAVE_S);
        if (k != endless_k) {
            endless_k = k;
            sv_endless_wave(k);
            next_group = now;
            hos_log("survivors: waves: %d:%02d endless wave %d: %s, %s, %s, every %.2f s, group %d, most %d (%d alive)", mm, ss, k + 1,
                    sv_endless_kinds[0], sv_endless_kinds[1], sv_endless_kinds[2], sv_endless.every_s, sv_endless.group, sv_endless.most,
                    sv_alive(now, NULL));
            const int s = (k + 1) * SV_ENDLESS_WAVE_S;   // seconds past the first boss
            const SvZone *z = &sv_zones[sv_randi(SV_NZONES)];
            if (s % SV_ENDLESS_BOSS_S == 0) {
                sv_event(z, R_BOSS, 0, (1.0 + SV_HEALTH_PER_MINUTE * (sv_run_minutes - boss_s / 60.0)) * survivors_difficulty().health);
                hos_log("survivors: waves: endless boss: %s (from %s)", z->boss[0], z->id);
            } else if (s % SV_ENDLESS_MINI_S == 0) {
                sv_event(z, sv_randi(2) ? R_MINI1 : R_MINI0, 0, sv_life_factor());
                hos_log("survivors: waves: endless mini-boss group: %s (from %s)", z->mini[0][0], z->id);
            } else if (s % SV_ENDLESS_MIX_S == 0) {
                const int role = R_M0 + sv_randi(5);
                sv_event(z, role, 1 + k / 4, 0);
                hos_log("survivors: waves: endless mix-in: %d %s (from %s)", 1 + k / 4, sv_role_kind(z, role), z->id);
            }
        }
    }
    if (boss_at && !won) {
        if (sv_alive(now, boss)) boss_seen = 1, boss_gone_at = 0;
        else if (boss_seen) {
            if (!boss_gone_at) boss_gone_at = now;
            else if (now - boss_gone_at > 2000000000LL) {
                won = 1;
                hos_log("survivors: waves: %d:%02d %s down: %s", mm, ss, boss, zone->endless ? "the field goes on" : "run won, the end screen");
                if (!zone->endless) survivors_run_end_won(now);
            }
        } else if (!fallback && now - boss_at > 10000000000LL) {
            boss = SV_BOSS_FALLBACK, boss_at = now, fallback = 1;
            sv_push(SV_BOSS_FALLBACK, sv_boss_life() / 2), sv_push(SV_BOSS_FALLBACK, sv_boss_life() / 2);
            hos_log("survivors: waves: %s not seen 10 s after its spawn: 2 %s instead", zone->boss[0], SV_BOSS_FALLBACK);
        }
    }
    sv_kinds_check(now);
    if (!survivors_held) sv_portal_tick(c, actor, now);
    if (survivors_held) return;

    const int endless = zone->endless && endless_k >= 0;
    const SvWave *w = endless ? &sv_endless : wave >= 0 ? &sv_waves[wave] : NULL;
    if (w && w->every_s > 0 && (!won || endless) && now >= next_group) {
        next_group = now + (int64_t)(w->every_s * 1e9);
        const int room = survivors_difficulty_count(w->most) - sv_alive(now, NULL) - sv_qn;
        for (int i = 0; i < survivors_difficulty_count(w->group) && i < room; i++) sv_push(sv_pick(zone, w, endless), 0);
    }
    if (!sv_qn) return;
    const char *name = sv_queue[sv_qhead].name;
    const int life = sv_queue[sv_qhead].life;
    sv_qhead = (sv_qhead + 1) % SV_QUEUE, sv_qn--;
    float pos[3], link[3];
    memcpy(link, A64_PTR(actor + 0x31c), sizeof link);
    for (int tries = 0; tries < 8; tries++) {   // (on the island floor: its own ground, a place within reach of Link's, survivors_ground.c)
        memcpy(pos, link, sizeof pos);
        const double angle = sv_rand() * 6.283185307;
        const double radius = scfg.ring_min + (scfg.ring_max - scfg.ring_min) * sv_rand();
        pos[0] += (float)(radius * sin(angle)), pos[1] += 1.0f, pos[2] += (float)(radius * cos(angle));
        if (survivors_ground_place(link, pos, 1.0f)) break;
    }
    if (life) sv_special_add(name, life, now);   // (before the create: its first damage update may come soon after)
    if (!survivors_create(c, name, pos, 1.0f)) {
        if (fails < 20) fails++, hos_log("survivors: waves: %d:%02d %s at %.2f %.2f %.2f: not created", mm, ss, name, pos[0], pos[1], pos[2]);
    } else
        sv_kind_note(name, now);
}

/* ((Survivors) Bosses that wait for their room. A boss placed in its own room waits for a signal of that room's map
   logic before it fights: Iron Knuckle (Nabooru) the logic plug "IsStartBattle" (it sits on its throne, in its brain and
   its action AI), Gohma "EntryBossRoom" (Link entered the boss room). Our arena has no room logic, so they wait for ever,
   and a death in that waiting state is never finished. While a Survivors level plays, each pack the host decodes
   (host/hos_zstd.c) has its AI graphs (AINB) changed in place: every BoolSelector or SelectorGenericMultiBool whose bool
   input comes from QueryLogicGetBool with one of those plug names takes its True child for its False child too. Other
   logic plugs (Meg's IsLeaveBattleArea, ...) are left alone. AINB layout: triforce-tools\ainb\ainb_dump.py (versions
   0x407, 0x408); docs/survivors-enemies.md, "Boss events". Returns 1 when the buffer was changed. On the game's file
   loading threads. */
static uint32_t sv_rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static int16_t sv_rd16(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }
static const char *sv_ainb_str(const uint8_t *b, size_t n, uint32_t sp, uint32_t o) {
    o &= 0x3fffffff;
    if ((size_t)sp + o >= n || !memchr(b + sp + o, 0, n - sp - o)) return "";
    return (const char *)b + sp + o;
}
static int sv_ainb_start_signals(uint8_t *b, size_t n, const char **file) {
    static const char *const plugs[] = {"IsStartBattle", "EntryBossRoom"};
    if (n < 0x74 || memcmp(b, "AIB ", 4)) return 0;
    const uint32_t ver = sv_rd32(b + 4);
    if (ver < 0x407 || ver > 0x408) return 0;
    const uint32_t ncmd = sv_rd32(b + 0xc), nnode = sv_rd32(b + 0x10), sp = sv_rd32(b + 0x24), trans = sv_rd32(b + 0x30);
    const uint32_t io = sv_rd32(b + 0x34), multi = sv_rd32(b + 0x38);
    const size_t nodes = 0x74 + 0x18 * (size_t)ncmd;
    if (nnode > 4096 || nodes + 0x3c * (size_t)nnode > n || io + 0x30 > n || sp >= n || multi > trans || trans > n) return 0;
    *file = sv_ainb_str(b, n, sp, sv_rd32(b + 8));
    const uint32_t bool_in = sv_rd32(b + io + 8), string_in = sv_rd32(b + io + 24);
    uint8_t marked[4096];   // (on the stack: several loading threads decode at once)
    int any = 0;
    for (uint32_t i = 0; i < nnode; i++) {
        const uint8_t *nd = b + nodes + 0x3c * i;
        marked[i] = 0;
        if (strcmp(sv_ainb_str(b, n, sp, sv_rd32(nd + 8)), "QueryLogicGetBool")) continue;
        const uint32_t body = sv_rd32(nd + 0x14);
        if ((size_t)body + 0xa4 > n) continue;
        const uint32_t ib = sv_rd32(b + body + 0x30 + 16 * 3), ic = sv_rd32(b + body + 0x30 + 16 * 3 + 4);
        for (uint32_t k = 0; k < ic && k < 8; k++) {
            const size_t e = string_in + 0x10 * (size_t)(ib + k);
            if (e + 0x10 > n) break;
            const char *plug = sv_ainb_str(b, n, sp, sv_rd32(b + e + 0xc));
            for (size_t q = 0; q < sizeof plugs / sizeof *plugs; q++)
                if (!strcmp(plug, plugs[q])) marked[i] = 1, any = 1;
        }
    }
    if (!any) return 0;
    int changed = 0;
    for (uint32_t j = 0; j < nnode; j++) {
        const uint8_t *nd = b + nodes + 0x3c * j;
        const uint16_t type = (uint16_t)sv_rd16(nd);
        if (type != 7 && strcmp(sv_ainb_str(b, n, sp, sv_rd32(nd + 8)), "SelectorGenericMultiBool")) continue;
        const uint32_t body = sv_rd32(nd + 0x14);
        if ((size_t)body + 0xa4 > n) continue;
        const uint32_t ib = sv_rd32(b + body + 0x30 + 16 * 1), ic = sv_rd32(b + body + 0x30 + 16 * 1 + 4);
        int hit = 0;
        for (uint32_t k = 0; k < ic && k < 8 && !hit; k++) {
            const size_t e = bool_in + 0x10 * (size_t)(ib + k);
            if (e + 0x10 > n) break;
            const int16_t src = sv_rd16(b + e + 4), slot = sv_rd16(b + e + 6);
            if (src >= 0 && (uint32_t)src < nnode && slot >= 0) hit = marked[src];
            else if (src <= -100)   // (a list of sources: multi[-100 - src], slot of them)
                for (int m = 0; m < slot && m < 16 && !hit; m++) {
                    const size_t me = multi + 8 * (size_t)(-100 - src + m);
                    if (me + 8 > trans) break;
                    const int16_t ms = sv_rd16(b + me), mslot = sv_rd16(b + me + 2);
                    if (ms >= 0 && (uint32_t)ms < nnode && mslot >= 0) hit = marked[ms];
                }
        }
        if (!hit) continue;
        const uint8_t count = b[body + 0x90 + 2 * 2], base = b[body + 0x90 + 2 * 2 + 1];   // (plug type 2: the children)
        uint8_t *yes = NULL, *no = NULL;
        for (int q = 0; q < count; q++) {
            const uint32_t at = sv_rd32(b + body + 0xa4 + 4 * (base + q));
            if ((size_t)at + 8 > n) break;
            const char *label = sv_ainb_str(b, n, sp, sv_rd32(b + at + 4));
            if (!strcmp(label, "True")) yes = b + at;
            else if (!strcmp(label, "False")) no = b + at;
        }
        if (yes && no && memcmp(no, yes, 4)) memcpy(no, yes, 4), changed++;   // (the child's node index, s32)
    }
    return changed;
}

/* ((Survivors) No story cutscene when a boss dies. Each story boss's brain starts its room's story event for its death
   (BossCommon.StartEvent.module with EventParamKey "Die"; the Gerudo Thief's "Death"): Iron Knuckle (Nabooru)'s death
   played the whole Sage of Spirit cutscene (user, 2026-12-03). The parent of that step is pointed at one of the brain's
   own ExecuteGenericDummyAction steps instead; the rest of the brain and the boss's data stay as they are (renaming the
   data's EventStartParameters key stopped Iron Knuckle's start: its start step reads it). Returns the children changed. */
static int sv_ainb_no_story_death(uint8_t *b, size_t n, const char **file) {
    if (n < 0x74 || memcmp(b, "AIB ", 4)) return 0;
    const uint32_t ver = sv_rd32(b + 4);
    if (ver < 0x407 || ver > 0x408) return 0;
    const uint32_t ncmd = sv_rd32(b + 0xc), nnode = sv_rd32(b + 0x10), sp = sv_rd32(b + 0x24), prop = sv_rd32(b + 0x2c);
    const size_t nodes = 0x74 + 0x18 * (size_t)ncmd;
    if (nnode > 4096 || nodes + 0x3c * (size_t)nnode > n || (size_t)prop + 0x18 > n || sp >= n) return 0;
    *file = sv_ainb_str(b, n, sp, sv_rd32(b + 8));
    const uint32_t string_props = sv_rd32(b + prop + 4 * 3);   // (the property types: int, bool, float, string, ...)
    uint8_t death[4096];
    int any = 0, dummy = -1;
    for (uint32_t i = 0; i < nnode; i++) {
        const uint8_t *nd = b + nodes + 0x3c * i;
        const char *name = sv_ainb_str(b, n, sp, sv_rd32(nd + 8));
        death[i] = 0;
        if (dummy < 0 && !strcmp(name, "ExecuteGenericDummyAction")) dummy = (int)i;
        if (strcmp(name, "BossCommon.StartEvent.module")) continue;
        const uint32_t body = sv_rd32(nd + 0x14);
        if ((size_t)body + 0xa4 > n) continue;
        const uint32_t pb = sv_rd32(b + body + 8 * 3), pc = sv_rd32(b + body + 8 * 3 + 4);
        for (uint32_t k = 0; k < pc && k < 8; k++) {
            const size_t e = string_props + 0xc * (size_t)(pb + k);
            if (e + 0xc > n) break;
            const char *key = sv_ainb_str(b, n, sp, sv_rd32(b + e)), *value = sv_ainb_str(b, n, sp, sv_rd32(b + e + 8));
            if (!strcmp(key, "EventParamKey") && (!strcmp(value, "Die") || !strcmp(value, "Death"))) death[i] = 1, any = 1;
        }
    }
    if (!any || dummy < 0) return 0;
    int changed = 0;
    for (uint32_t j = 0; j < nnode; j++) {
        const uint32_t body = sv_rd32(b + nodes + 0x3c * j + 0x14);
        if ((size_t)body + 0xa4 > n) continue;
        const uint8_t count = b[body + 0x90 + 2 * 2], base = b[body + 0x90 + 2 * 2 + 1];   // (plug type 2: the children)
        for (int q = 0; q < count; q++) {
            const uint32_t at = sv_rd32(b + body + 0xa4 + 4 * (base + q));
            if ((size_t)at + 8 > n) break;
            const int32_t child = (int32_t)sv_rd32(b + at);
            if (child >= 0 && (uint32_t)child < nnode && death[child]) memcpy(b + at, &dummy, 4), changed++;
        }
    }
    return changed;
}

/* ((Survivors) No guts. King Dodongo, Gohma and Phantom Ganon keep "guts" (Life/HealParameters/DungeonBossCommon, key
   EnableGutsBlackboardKeys): their life stops at 1 while the blackboard key DungeonBossCommon_IsEnableGuts is on, which
   their AI turns off only in their "chance time" (a swallowed bomb, a stun) and their story death event at the end. The key
   is renamed in the BYML key table (last letter to X: the same length, the same place in the sorted table), so the game
   finds no guts and they die at 0 life. Returns 1 when renamed. */
static int sv_byml_no_guts(uint8_t *f, size_t n) {
    static const char key[] = "EnableGutsBlackboardKeys";   // (with its 0: a whole key of the table)
    if (n < 0x10 || memcmp(f, "YB", 2)) return 0;
    int renamed = 0;
    for (size_t at = 1; at + sizeof key <= n; at++)
        if (f[at - 1] == 0 && f[at] == 'E' && !memcmp(f + at, key, sizeof key)) f[at + sizeof key - 2] = 'X', renamed = 1;
    return renamed;
}

// Obj_Token_Gold's PouchContentParam: PlayGetEventManyTimes true -> false, so its get box plays once, as a rupee's
static int sv_byml_token_once(uint8_t *f, size_t n) {
    static const char key[] = "PlayGetEventManyTimes", tag[] = "Item_PickedUp_Token_Gold";
    if (n != 740 || memcmp(f, "YB", 2)) return 0;
    size_t t = 0;
    while (t + sizeof tag <= n && memcmp(f + t, tag, sizeof tag)) t++;
    if (t + sizeof tag > n) return 0;
    const uint32_t kt = sv_rd32(f + 4), root = sv_rd32(f + 12);
    if ((size_t)kt + 4 > n || (size_t)root + 4 > n || f[root] != 0xc1) return 0;
    const uint32_t nkeys = sv_rd32(f + kt) >> 8, nroot = sv_rd32(f + root) >> 8;
    for (uint32_t k = 0; k < nkeys && (size_t)kt + 8 + 4 * k <= n; k++) {
        const size_t at = (size_t)kt + sv_rd32(f + kt + 4 + 4 * k);
        if (at + sizeof key > n || memcmp(f + at, key, sizeof key)) continue;
        for (uint32_t i = 0; i < nroot && (size_t)root + 12 + 8 * i <= n; i++) {
            uint8_t *e = f + root + 4 + 8 * i;
            if ((sv_rd32(e) & 0xffffff) == k && e[3] == 0xd0 && sv_rd32(e + 4) == 1) return memset(e + 4, 0, 4), 1;
        }
        return 0;
    }
    return 0;
}

/* ((Survivors) Gohma's ceiling phase ends by her own AI (user, 2026-12-04: her own jump-off, not a hit). Her ceiling
   sequence (DungeonBossGohma_CircleMoveAndSummonLarva.actionseq.root) circles, lays eggs, then loops for ever (a
   Sequential with IsLoop and NumLoop 0: turn to Link with a 300-frame counter, verb 37); the hanging brain leaves the
   ceiling (brain verb 12) when that sequence ends. Her blackboard flag DungeonBossGohma_IsJumpOffImmediately does just
   that: every step skips and the sequence ends (notes/ghidra/ai-graphs.md). Here, as her pack loads: the endless loop
   runs once, and its counter (ExecuteGenericCounter, BaseFrameTime 300) lasts ceiling_wait seconds (30 frames a second,
   the AI's frame: a guess, the log's "on the ceiling ... down after" shows the real time). Same end as the flag, timed.
   AINB properties: the table at header +0x2c (6 type offsets: int, bool, float, ...), entries 0xc (name, flags, value);
   a node's body +8*type: (first, count) of its own. Returns the changes made */
static int sv_ainb_prop(const uint8_t *b, size_t n, uint32_t sp, uint32_t body, int type, const char *name, uint8_t **value) {
    const uint32_t table = sv_rd32(b + 0x2c);
    if ((size_t)table + 24 > n || (size_t)body + 48 > n) return 0;
    const uint32_t first = sv_rd32(b + body + 8 * type), count = sv_rd32(b + body + 8 * type + 4);
    const uint32_t at0 = sv_rd32(b + table + 4 * type);
    for (uint32_t k = 0; k < count && k < 32; k++) {
        const size_t at = at0 + 0xc * (size_t)(first + k);
        if (at + 0xc > n) return 0;
        if (!strcmp(sv_ainb_str(b, n, sp, sv_rd32(b + at)), name)) {
            if (sv_rd32(b + at + 4)) return 0;   // (flags: taken from elsewhere, not a value of its own)
            *value = (uint8_t *)b + at + 8;
            return 1;
        }
    }
    return 0;
}
static int sv_ainb_child_plugs(const uint8_t *b, size_t n, size_t nodes, uint32_t j, uint8_t **plug) {   // (plug type 2: the children)
    const uint32_t body = sv_rd32(b + nodes + 0x3c * j + 0x14);
    if ((size_t)body + 0xa4 > n) return 0;
    const uint8_t count = b[body + 0x90 + 2 * 2], base = b[body + 0x90 + 2 * 2 + 1];
    int k = 0;
    for (int q = 0; q < count && k < 16; q++) {
        const uint32_t at = sv_rd32(b + body + 0xa4 + 4 * (base + q));
        if ((size_t)at + 8 > n) break;
        plug[k++] = (uint8_t *)b + at;   // (the child's node index, s32)
    }
    return k;
}
static int sv_ainb_parent(const uint8_t *b, size_t n, size_t nodes, uint32_t nnode, int child) {
    uint8_t *plug[16];
    for (uint32_t j = 0; j < nnode; j++) {
        const int k = sv_ainb_child_plugs(b, n, nodes, j, plug);
        for (int q = 0; q < k; q++)
            if ((int32_t)sv_rd32(plug[q]) == child) return (int)j;
    }
    return -1;
}
static int sv_ainb_redirect(uint8_t *b, size_t n, size_t nodes, uint32_t nnode, int from, int to) {
    uint8_t *plug[16];
    int changed = 0;
    for (uint32_t j = 0; j < nnode; j++) {
        const int k = sv_ainb_child_plugs(b, n, nodes, j, plug);
        for (int q = 0; q < k; q++)
            if ((int32_t)sv_rd32(plug[q]) == from) memcpy(plug[q], &to, 4), changed++;
    }
    return changed;
}
static int sv_ainb_gohma_ceiling(uint8_t *b, size_t n, const char **file) {
    if (!scfg.ceiling_wait || n < 0x74 || memcmp(b, "AIB ", 4)) return 0;
    const uint32_t ver = sv_rd32(b + 4);
    if (ver < 0x407 || ver > 0x408) return 0;
    const uint32_t ncmd = sv_rd32(b + 0xc), nnode = sv_rd32(b + 0x10), sp = sv_rd32(b + 0x24);
    const size_t nodes = 0x74 + 0x18 * (size_t)ncmd;
    if (nnode > 4096 || nodes + 0x3c * (size_t)nnode > n || sp >= n) return 0;
    *file = sv_ainb_str(b, n, sp, sv_rd32(b + 8));
    if (strncmp(*file, "DungeonBossGohma_CircleMoveAndSummonLarva", 41)) return 0;
    int changed = 0, endless = -1;
    for (uint32_t i = 0; i < nnode; i++) {
        const uint8_t *nd = b + nodes + 0x3c * i;
        const uint16_t type = (uint16_t)sv_rd16(nd);
        const uint32_t body = sv_rd32(nd + 0x14);
        uint8_t *loop = NULL, *count = NULL, *frames = NULL;
        if (type == 2 && sv_ainb_prop(b, n, sp, body, 1, "IsLoop", &loop) && sv_ainb_prop(b, n, sp, body, 0, "NumLoop", &count) &&
            sv_rd32(loop) && !sv_rd32(count)) {   // (the endless loop: once)
            memset(loop, 0, 4), changed++, endless = (int)i;
        } else if (type == 0 && !strcmp(sv_ainb_str(b, n, sp, sv_rd32(nd + 8)), "ExecuteGenericCounter") &&
                   sv_ainb_prop(b, n, sp, body, 2, "BaseFrameTime", &frames)) {
            float f;
            memcpy(&f, frames, 4);
            if (f == 300.0f) f = (float)(scfg.ceiling_wait * 30), memcpy(frames, &f, 4), changed++;   // (the loop's counter only: the circling's is 240)
        }
    }
    // the loop's parent replaces its Simultaneous, whose "sees Link" child stays busy (wiki ai-graphs.md, "Gohma's ceiling phase")
    const int wait = endless >= 0 ? sv_ainb_parent(b, n, nodes, nnode, endless) : -1;
    const int group = wait >= 0 ? sv_ainb_parent(b, n, nodes, nnode, wait) : -1;
    if (group >= 0) changed += sv_ainb_redirect(b, n, nodes, nnode, group, wait);
    return changed;
}
// (no big Floormaster sends the reply: the grow step after a grab waits, immune, for ever; wiki ai-graphs.md, "Floormaster_Little")
static int sv_ainb_hand_no_grow(uint8_t *b, size_t n, const char **file) {
    if (n < 0x74 || memcmp(b, "AIB ", 4)) return 0;
    const uint32_t ver = sv_rd32(b + 4);
    if (ver < 0x407 || ver > 0x408) return 0;
    const uint32_t ncmd = sv_rd32(b + 0xc), nnode = sv_rd32(b + 0x10), sp = sv_rd32(b + 0x24);
    const size_t nodes = 0x74 + 0x18 * (size_t)ncmd;
    if (nnode > 4096 || nodes + 0x3c * (size_t)nnode > n || sp >= n) return 0;
    *file = sv_ainb_str(b, n, sp, sv_rd32(b + 8));
    if (strcmp(*file, "Floormaster_Little.action.basicattack.module")) return 0;
    int send = -1;
    for (uint32_t i = 0; i < nnode && send < 0; i++) {
        const uint8_t *nd = b + nodes + 0x3c * i;
        if (!sv_rd16(nd) && !strcmp(sv_ainb_str(b, n, sp, sv_rd32(nd + 8)), "OneShotSendFloormasterLittleEnlargementMessage")) send = (int)i;
    }
    const int split = send >= 0 ? sv_ainb_parent(b, n, nodes, nnode, send) : -1;
    const int grow = split >= 0 ? sv_ainb_parent(b, n, nodes, nnode, split) : -1;
    const int seq = grow >= 0 ? sv_ainb_parent(b, n, nodes, nnode, grow) : -1;
    const int group = seq >= 0 ? sv_ainb_parent(b, n, nodes, nnode, seq) : -1;
    if (group < 0) return 0;
    uint8_t *plug[16];
    const int k = sv_ainb_child_plugs(b, n, nodes, (uint32_t)seq, plug);
    int q = 0;
    while (q < k && (int32_t)sv_rd32(plug[q]) != grow) q++;
    if (q >= k) return 0;
    for (; q + 1 < k; q++) memcpy(plug[q], plug[q + 1], 4);
    b[sv_rd32(b + nodes + 0x3c * (size_t)seq + 0x14) + 0x90 + 2 * 2]--;   // (the children's count: sv_ainb_child_plugs)
    return 1 + sv_ainb_redirect(b, n, nodes, nnode, group, seq);   // (the grab's Simultaneous held ExecuteInvincible beside it)
}

// a BYML's root bool named key, from -> to (0: not found or not from)
static int sv_byml_root_bool(uint8_t *f, size_t n, const char *key, uint32_t from, uint32_t to) {
    if (n < 0x10 || memcmp(f, "YB", 2)) return 0;
    const size_t klen = strlen(key) + 1;
    const uint32_t kt = sv_rd32(f + 4), root = sv_rd32(f + 12);
    if ((size_t)kt + 4 > n || (size_t)root + 4 > n || f[root] != 0xc1) return 0;
    const uint32_t nkeys = sv_rd32(f + kt) >> 8, nroot = sv_rd32(f + root) >> 8;
    for (uint32_t k = 0; k < nkeys && (size_t)kt + 8 + 4 * k <= n; k++) {
        const size_t at = (size_t)kt + sv_rd32(f + kt + 4 + 4 * k);
        if (at + klen > n || memcmp(f + at, key, klen)) continue;
        for (uint32_t i = 0; i < nroot && (size_t)root + 12 + 8 * i <= n; i++) {
            uint8_t *e = f + root + 4 + 8 * i;
            if ((sv_rd32(e) & 0xffffff) == k && e[3] == 0xd0 && sv_rd32(e + 4) == from) return memcpy(e + 4, &to, 4), 1;
        }
        return 0;
    }
    return 0;
}

// Din's Fire's pack (it holds Component/ChemicalParam/ExpandFireField): its attack's SensorHitParam ExplosionActorCommon gets
// IsThroughSameAffiliation true, so the field's fire attack passes Link and his Deku Shield; its chemical fire is not changed
static int sv_din_pack_through(uint8_t *b, size_t n, uint16_t nfiles) {
    static const char din[] = "Component/ChemicalParam/ExpandFireField.", hit[] = "Component/SensorHitParam/ExplosionActorCommon.";
    const uint32_t data_off = sv_rd32(b + 0xc);
    const size_t names = 0x20 + 16 * (size_t)nfiles + 8;
    uint8_t *target = NULL;
    size_t tn = 0;
    int is_din = 0;
    for (uint16_t i = 0; i < nfiles; i++) {
        const uint32_t attr = sv_rd32(b + 0x20 + 16 * i + 4), start = sv_rd32(b + 0x20 + 16 * i + 8), end = sv_rd32(b + 0x20 + 16 * i + 12);
        const size_t at = names + 4 * (size_t)(attr & 0xffff);
        if (!(attr & 0x01000000) || at + sizeof hit > n || start > end || (size_t)data_off + end > n) continue;
        if (!memcmp(b + at, din, sizeof din - 1)) is_din = 1;
        if (!memcmp(b + at, hit, sizeof hit - 1)) target = b + data_off + start, tn = end - start;
    }
    return is_din && target && sv_byml_root_bool(target, tn, "IsThroughSameAffiliation", 0, 1);
}

int survivors_unpacked(void *data, size_t n) {
    static volatile LONG told;
    int survivors_din_elink(uint8_t *b, size_t n);   // survivors_levelup.c
    if (n >= 0x60 && !memcmp(data, "XLNK", 4)) return survivors_din_elink(data, n);
    if (n >= 0x40 && !memcmp(data, "SARC", 4) && survivors_hub_palette_seen(data, n)) return 1;   // (at boot: the env palettes' pack)
    if (n < 0x40 || memcmp(data, "SARC", 4) || !survivors_playing()) return 0;
    uint8_t *b = data;
    const uint32_t data_off = sv_rd32(b + 0xc);
    const uint16_t nfiles = (uint16_t)sv_rd16(b + 0x1a);
    if (memcmp(b + 0x14, "SFAT", 4) || 0x20 + 16 * (size_t)nfiles > n || data_off > n) return 0;
    int changed = 0, drops = 0;
    const int no_drops = survivors_drops_pack(b, n, nfiles);
    for (uint16_t i = 0; i < nfiles; i++) {
        const uint32_t start = sv_rd32(b + 0x20 + 16 * i + 8), end = sv_rd32(b + 0x20 + 16 * i + 12);
        if (start > end || (size_t)data_off + end > n || end - start < 4) continue;
        uint8_t *f = b + data_off + start;
        if (!memcmp(f, "AIB ", 4)) {
            const char *file = "";
            const int c = scfg.boss_start ? sv_ainb_start_signals(f, end - start, &file) : 0;
            if (c && InterlockedIncrement(&told) <= 40)
                hos_log("survivors: boss start: %s: %d choice%s that wait for the room's start signal take their True child", file,
                        c, c == 1 ? "" : "s");
            changed += c;
            const int d = sv_ainb_no_story_death(f, end - start, &file);
            if (d && InterlockedIncrement(&told) <= 40)
                hos_log("survivors: boss death: %s: its story death event step replaced by a step that does nothing", file);
            changed += d;
            const int g = sv_ainb_gohma_ceiling(f, end - start, &file);
            if (g && InterlockedIncrement(&told) <= 40)
                hos_log("survivors: boss ceiling: %s: %d change%s: the endless ceiling wait runs once, %d s", file, g, g == 1 ? "" : "s", scfg.ceiling_wait);
            changed += g;
            const int h = sv_ainb_hand_no_grow(f, end - start, &file);
            if (h && InterlockedIncrement(&told) <= 40)
                hos_log("survivors: hand: %s: %d change%s: after a grab no grow step and no lasting immunity", file, h, h == 1 ? "" : "s");
            changed += h;
        } else if (no_drops && survivors_drops_empty(b, n, i, nfiles, f, end - start)) {
            drops++, changed++;
        } else if (scfg.levelup && survivors_chest_no_open(f, end - start)) {
            if (InterlockedIncrement(&told) <= 60) hos_log("survivors: chest: the game's open action taken out of a chest's pack");
            changed++;
        } else if (sv_byml_no_guts(f, end - start)) {
            if (InterlockedIncrement(&told) <= 40) hos_log("survivors: boss guts: a pack's EnableGutsBlackboardKeys renamed (no guts in Survivors)");
            changed++;
        } else if (sv_byml_token_once(f, end - start)) {
            if (InterlockedIncrement(&told) <= 40) hos_log("survivors: token: Obj_Token_Gold's PlayGetEventManyTimes turned off (no get box)");
            changed++;
        }
    }
    if (drops && InterlockedIncrement(&told) <= 40) hos_log("survivors: loot: %d drop tables of an enemy or a pot emptied", drops);
    if (sv_din_pack_through(b, n, nfiles)) {
        hos_log("survivors: din: the Din's Fire field's attack passes Link's side (IsThroughSameAffiliation true); its chemical fire is kept");
        changed++;
    }
    changed += survivors_chase_unpacked(b, n, nfiles);
    return changed > 0;
}
