#include "survivors.h"
#include "../gpu/vk/survivors_select.h"

enum { PAD_A = 0, PAD_B = 1, PAD_X = 2, PAD_Y = 3, PAD_LEFT = 12, PAD_UP = 13, PAD_RIGHT = 14, PAD_DOWN = 15 };   // Matches the B_ enum in nn_hid.c

enum { UP_BOMBS, UP_BOOMERANG, UP_SLINGSHOT, UP_DIN, UP_DAMAGE, UP_REACH, UP_SPEED, UP_POWER, UP_COOLDOWN, UP_MAGNET, UP_STICK, UP_BOMBCHU, UP_HAMMER, UP_NUTS, UP_ARROWS, UP_NAYRU, UP_HOOKSHOT, UP_BOW, UP_FIRE, UP_ICE,
       UP_MOVE, UP_HEART, UP_CRIT, UP_EXECUTE, UP_BOSS, UP_GUARD, UP_STUN, UP_ROLL_CD, UP_ROLL_SPEED, UP_ROLL_CHARGES, UP_TOKENS,
       UP_SPIN_CD, UP_SPIN_DMG, UP_ROLL_DMG, UP_ROLL_PUSH, UP_DIN_WAVE, UP_N };
#define STAT_TAKES 5   // a stat card's most takes unless its max says

typedef struct {
    double cooldown, damage, size;   // seconds; damage before Power; metres (blast, range or ring)
    int count, pierce;   // pierce: enemies one boomerang cuts through in a lap
    double seconds;   // Deku Nuts: the stun; Nayru's Love: the shield's time (count is its strength, quarter hearts)
} WeaponStats;

typedef struct {
    const char *key, *name;
    int icon, weapon;
    const char *text;   // a weapon card's text
    WeaponStats base;   // a weapon's numbers before its stat cards
    int unlock;   // a PERK_* bought in a shop before the card is offered; 0 always offered; UNLOCK_ICE_FEAT the feat
    int age;   // SV_AGE_*: which Link gets the card
    const char *fmt;   // a stat card's text: '#' is step x the cards taken
    double step;
    int perk;   // a stat card's PERK_*, each card taken adds each; 0 none
    double each;
    int max;   // a stat card's most takes; 0 STAT_TAKES
    int weight;   // draw weight, 1 to 100; 0 is 100
    int needs;   // UP_* + 1 that Link must own before the card is offered; 0 none
    int count_max;   // Count cards a weapon takes at most
} Upgrade;
#define UNLOCK_ICE_FEAT -1

static const Upgrade ups[UP_N] = {
    {"bombs", "Bombs", MKWVK_SVI_BOMB, 1,
     "Throws a bomb every 4 s. 40 damage in 2.5 m.",
     {4.0, 40, 2.5, 1}, .count_max = 2},
    {"boomerang", "Boomerang", MKWVK_SVI_BOOMERANG, 1,
     "Throws 2 boomerangs. They fly out and back and cut every enemy on the way.",
     {3.5, 12, 4.5, 2, 2}, 0, SV_AGE_CHILD, .count_max = 1},
    {"slingshot", "Slingshot", MKWVK_SVI_SLINGSHOT, 1,
     "Shoots a seed at the nearest enemy every 1 s. 12 damage.",
     {1.0, 12, 12, 1}, 0, SV_AGE_CHILD, .count_max = 3},
    {"din", "Din's Fire", MKWVK_SVI_DIN, 1,
     "A short ring of fire every 6 s. 30 damage.",
     {6.0, 30, 4.5, 1}},
    {"damage", "Sword Damage", MKWVK_SVI_DAMAGE, 0, .fmt = "+#% sword damage.", .step = 20},
    {"reach", "Sword Reach", MKWVK_SVI_REACH, 0, .fmt = "+#% sword size and reach.", .step = 10},
    {"speed", "Sword Speed", MKWVK_SVI_SPEED, 0, .fmt = "Swings #% more often.", .step = 10, .weight = 50},
    {"power", "Power", MKWVK_SVI_POWER, 0, .fmt = "+#% damage for items.", .step = 15},
    {"cooldown", "Quick Hands", MKWVK_SVI_COOLDOWN, 0, .fmt = "Items come back #% sooner.", .step = 8, .weight = 50},
    {"magnet", "Magnet", MKWVK_SVI_MAGNET, 0, .fmt = "Rupees fly to you from #% farther.", .step = 30},
    {"stick", "Deku Stick", MKWVK_SVI_DEKU_STICK, 1,
     "A burning stick circles Link. 10 damage.",
     {0.6, 10, 2.2, 1}, PERK_DEKU_STICK, SV_AGE_CHILD, .count_max = 3},
    {"bombchu", "Bombchus", MKWVK_SVI_BOMBCHU, 1,
     "A bomb runs at the nearest enemy every 3.5 s.",
     {3.5, 0, 14, 1}, PERK_BOMBCHU, .count_max = 2},
    {"hammer", "Megaton Hammer", MKWVK_SVI_HAMMER, 1,
     "A hammer blow every 8 s hurts every enemy within 3 m. 60 damage.",
     {8.0, 60, 3.0, 1}, PERK_HAMMER, SV_AGE_ADULT},
    {"nuts", "Deku Nuts", MKWVK_SVI_DEKU_NUT, 1,
     "A flash every 7 s stuns every enemy within 3 m for 1 s. 8 damage.",
     {7.0, 8, 3.0, 1, 0, 1.0},
     PERK_NUTS},
    {"arrows", "Light Arrows", MKWVK_SVI_LIGHT_ARROW, 1,
     "A light arrow at the nearest enemy every 4 s cuts every enemy on its line. 25 damage.",
     {4.0, 25, 14, 1}, PERK_LIGHT_ARROWS, SV_AGE_ADULT, .count_max = 3},
    {"nayru", "Nayru's Love", MKWVK_SVI_NAYRU, 1,
     "Every 20 s a shield that takes the next 1/2 heart of damage, for 10 s.",
     {20.0, 0, 0, 2, 0, 10.0}, PERK_NAYRU},
    {"hookshot", "Hookshot", MKWVK_SVI_HOOKSHOT, 1,
     "Shoots a hookshot chain at the nearest enemy. It goes out and back fast and hits every enemy on its line. More chains fly in a fan.",
     {3.5, 12, 4.5, 1}, 0, SV_AGE_ADULT, .count_max = 4},
    {"bow", "Fairy Bow", MKWVK_SVI_BOW, 1,
     "Every 1.6 s an arrow flies 12 m through every enemy on its line. 30 damage, 20% less for each enemy it passed. More arrows fly in a cone.",
     {1.6, 30, 12, 1}, 0, SV_AGE_ADULT, .count_max = 4},
    {"fire", "Fire Arrows", MKWVK_SVI_FIRE_ARROW, 0, .unlock = PERK_DEKU_STICK, .age = SV_AGE_ADULT,
     .fmt = "Bow arrows set enemies on fire: #% of the hit's damage again over 3 s.", .step = 40, .max = 3, .needs = UP_BOW + 1},
    {"ice", "Ice Arrows", MKWVK_SVI_ICE_ARROW, 0, .unlock = UNLOCK_ICE_FEAT, .age = SV_AGE_ADULT,
     .fmt = "Bow arrows freeze enemies for 0.5 s, then slow their walk #% for 3 s.", .step = 20, .max = 3, .needs = UP_BOW + 1},
    {"move", "Pegasus Step", MKWVK_SVI_BUNNY, .fmt = "Link walks #% faster.", .step = 5, .perk = PERK_MOVE_SPEED, .each = 0.05},
    {"heart", "Heart Container", MKWVK_SVI_HEART, .fmt = "+# max hearts, and the hearts filled.", .step = 1, .weight = 90},
    {"crit", "Critical Hits", MKWVK_SVI_LENS, .fmt = "+#% chance of double damage.", .step = 4, .perk = PERK_CRIT_CHANCE, .each = 0.04, .weight = 75},
    {"execute", "Executioner", MKWVK_SVI_SCYTHE, .fmt = "+#% damage to enemies under 30% life.", .step = 15, .perk = PERK_EXECUTE, .each = 0.15, .weight = 70},
    {"boss", "Boss Slayer", MKWVK_SVI_BOSS_KEY, .fmt = "+#% damage to bosses.", .step = 10, .perk = PERK_BOSS_DAMAGE, .each = 0.10, .weight = 70},
    {"guard", "Hit Protection", MKWVK_SVI_MIRROR, .fmt = "After a hit, no hit takes life for # s more.", .step = 0.25, .perk = PERK_HIT_PROTECT, .each = 0.25, .weight = 70},
    {"stun", "Stun", MKWVK_SVI_OCARINA, .fmt = "+#% chance that a hit stops the enemy for 1 s.", .step = 5, .perk = PERK_STUN, .each = 0.05, .weight = 70},
    {"rollcd", "Quick Roll", MKWVK_SVI_GREEN_POTION, .fmt = "A roll comes back #% sooner.", .step = 8, .perk = PERK_ROLL_COOLDOWN, .each = 0.08, .weight = 50},
    {"rollspeed", "Roll Speed", MKWVK_SVI_HOVER_BOOTS, .fmt = "Link rolls #% faster.", .step = 6, .perk = PERK_ROLL_SPEED, .each = 0.06, .weight = 70},
    {"rolls", "Roll Charges", MKWVK_SVI_GORON_MASK, .fmt = "+# roll before the wait.", .step = 1, .perk = PERK_ROLL_CHARGES, .each = 1, .max = 2, .weight = 50},
    {"tokens", "Token Hunter", MKWVK_SVI_TOKEN, .fmt = "+#% tokens dropped.", .step = 15, .perk = PERK_TOKEN_DROPS, .each = 0.15, .weight = 70},
    {"spincd", "Spin Cooldown", MKWVK_SVI_FAIRY_MAGIC, .unlock = PERK_SPIN, .fmt = "The spin attack comes #% sooner.", .step = 8, .perk = PERK_SPIN_COOLDOWN, .each = 0.08, .weight = 50},
    {"spindmg", "Spin Damage", MKWVK_SVI_SPIN_BLADE, .unlock = PERK_SPIN, .fmt = "+#% spin attack damage.", .step = 15, .perk = PERK_SPIN_DAMAGE, .each = 0.15, .weight = 70},
    {"rolldmg", "Roll Damage", MKWVK_SVI_BOULDER, .unlock = PERK_ROLL_ATTACK, .fmt = "+#% roll attack damage.", .step = 15, .perk = PERK_ROLL_DAMAGE, .each = 0.15, .weight = 70},
    {"rollpush", "Roll Knockback", MKWVK_SVI_GORON_BRACELET, .unlock = PERK_ROLL_ATTACK, .fmt = "The roll pushes enemies back harder (+#).", .step = 1, .perk = PERK_ROLL_KNOCKBACK, .each = 0.5, .weight = 70},
    {"dinwave", "Din's Second Wave", MKWVK_SVI_DIN, .fmt = "Din's Fire grows on into a second, wider wave.", .max = 1, .weight = 60, .needs = UP_DIN + 1},
};

enum { LAUNCH_BOMB, LAUNCH_SEED, LAUNCH_BOOMERANG, LAUNCH_DIN, LAUNCH_BOMBCHU, LAUNCH_NUT, LAUNCH_KINDS };
static const char *const launch_name[] = {"Item_Bomb", "Shootable_DekuSeed", "Weapon_Boomerang", "ExpandFireField", "Item_Bombchu", "Item_DekuNut"};
// the name each made actor then gives itself at +0x20 (the log's "shootable update: first sight")
static const char *const actor_name[] = {"Item_Bomb", "Item_DekuSeed", "Item_Boomerang", "ExpandFireField", "Item_Bombchu", "Item_DekuNut"};
#define LAUNCH_QUEUE 16
#define LAUNCH_WAIT 16
#define FLYING 32
#define BOMB_FUSE_NS 10000000000LL   // the backup hit, if the fuse has not blown it up by then
enum { SHOOT_STATE_PREPARE = 1, SHOOT_STATE_SHOOT = 2 };   // shootable states: 0 Sleep, 1 Prepare, 2 Shoot, 3 Stationary, 4 Reflected, 5 UsedExternally
#define BOOMERANG_SPEED 16.0   // m/s
#define SEED_SPEED 14.0   // m/s

typedef struct {
    int kind;
    float at[3], v[3], range;
    int64_t made;
    uint64_t slot;   // its create handle slot (guest memory)
    uint64_t found;
    float theta;   // boomerang: the way it is thrown, radians
    int pierce;
    float turn;   // boomerang: degrees the camera is turned for its throw
    int turned;
} Launch;
#define SLOT_SIZE 0x100
#define SLOTS 64
#define LAUNCH_READY_NS 1000000000LL
#define LIGHT_NS 300000000LL
#define BOOMERANG_STUCK_S 0.6   // a boomerang still within BOOMERANG_STUCK_M of Link then is removed and thrown again
#define BOOMERANG_STUCK_M 1.5
#define BOMB_OUT 1.8   // metres from Link a bomb is made: nearer, it can rest on his head
#define DIN_FIRST_SIZE 0.5f   // the actor's scale for Din's Fire before Din's Second Wave
#define PUSH_NS 150000000LL   // the speed set again each frame this long
#define SHOT_RADIUS 1.3   // metres, flat
#define SHOT_HITS 16
#define SHOT_HEIGHT 4.5   // metres up or down from a shot to an enemy's middle
volatile int survivors_shots_live;

static SRWLOCK lv_lock = SRWLOCK_INIT;
static int lv_taken[UP_N];   // a stat card: times taken; a weapon: 1 when owned
static double lv_amt[UP_N];   // a stat card's steps taken, each tier's size added (lv_tier)
enum { WS_COUNT, WS_DAMAGE, WS_SIZE, WS_RATE, WS_TIME, WS_PIERCE, WS_N };
static double lv_ws[UP_N][WS_N];   // a weapon's stat cards: steps taken, each tier's size added
static int lv_ws_n[UP_N][WS_N];
#define CARD(u, ws) ((u) | ((ws) + 1) << 8)
#define CARD_U(card) ((card) & 0xff)
#define CARD_WS(card) (((card) >> 8) - 1)
#define POOL_MAX (UP_N * (WS_N + 1))
static double lv_next[UP_N];   // seconds until the item's next use
static double lv_whole[UP_N];   // the wait lv_next counts down from (the HUD's pie: lv_next / lv_whole)
static double lv_cd[UP_N];   // the item's cooldown when last seen, seconds (0 none): a change rescales the wait left
volatile int survivors_held;
static int menu_open, menu_n, menu_sel, menu_pick = -1, menu_card[MKWVK_SURV_CARDS], menu_rarity[MKWVK_SURV_CARDS];
static int menu_kind;   // MKWVK_SURV_PICK_*: a level up or a chest; one picker (lv_roll, survivors_levelup_pad, the HUD) for both
static int menu_extra;   // cards over the setting's count (a boss's chest)
static volatile int chest_picks;   // chests opened and not yet chosen from (survivors_chests.c)
static volatile int boss_picks;   // of those, a boss's
static int lv_banned[UP_N], rerolls_left, skips_left, banishes_left;
#define MENU_SKIP (-2)
static float stick_at[MKWVK_SURV_STICKS][3], stick_link[3];   // stick_link: Link's place when stick_at was set
static int stick_n, stick_kept;   // stick_kept: stick_n of the last lv_sticks, kept while the game is held
static double stick_turn;
static int64_t menu_at;
static uint32_t rng = 0x2545f491u;
static Launch launch_q[LAUNCH_QUEUE];
static int launch_n;
static Launch launch_wait[LAUNCH_WAIT];   // spawned, waiting for its physics body
static struct {
    uint64_t actor;
    uint32_t id;
    int kind, back;
    int64_t at, said, stepped;
    float range, v[3], pos[3], theta, wrote[3];
    int hits, pierce, lap, body_moved, own_state[8], held_n[4], query_n[3];
    float query_at[3], far_m;
    uint64_t held_by[4];
    uint64_t hit[SHOT_HITS];
} flying[FLYING];
static uint64_t slot_base;
static struct { int phase; int64_t at, owner; } thr;   // a boomerang's throw: 1 camera turning, 2 launched, 3 camera turning back
static int slot_next;
#define WATCH 16

static struct {
    uint64_t actor;
    uint32_t id;
    int kind, slept, has_start;
    int64_t from, next;
    float start[3], farthest, drop;
} watch[WATCH];

static uint32_t lv_rand(void) {
    rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
    return rng;
}
static double lv_rand01(void) { return (lv_rand() & 0xffffff) / (double)0x1000000; }

static int lv_find(const char *key, size_t n) {
    for (int i = 0; i < UP_N; i++)
        if (strlen(ups[i].key) == n && !strncmp(ups[i].key, key, n)) return i;
    return -1;
}

static int lv_perk_of(int u, int count, int range, int cooldown) {   // the PERK_* for weapon u, or -1
    if (u == UP_HOOKSHOT) u = UP_BOOMERANG;
    else if (u == UP_BOW) u = UP_SLINGSHOT;
    const int perks[][3] = {[UP_BOMBS] = {PERK_BOMB_COUNT, -1, PERK_BOMB_COOLDOWN},
                            [UP_BOOMERANG] = {PERK_BOOMERANG_COUNT, PERK_BOOMERANG_RANGE, PERK_BOOMERANG_COOLDOWN},
                            [UP_SLINGSHOT] = {PERK_SEED_COUNT, PERK_SEED_RANGE, PERK_SEED_COOLDOWN},
                            [UP_DIN] = {-1, -1, PERK_DIN_COOLDOWN}};
    if (u < 0 || u > UP_DIN) return -1;
    return count ? perks[u][0] : range ? perks[u][1] : cooldown ? perks[u][2] : -1;
}
static double lv_perk(int perk) { return perk < 0 ? 0 : survivors_perk(perk); }
static int lv_top(int u) { return ups[u].max ? ups[u].max : STAT_TAKES; }
int survivors_upgrade_n(void) { return UP_N; }
const char *survivors_upgrade_name(int u) { return u >= 0 && u < UP_N ? ups[u].name : ""; }
static int lv_weight(int u) { return ups[u].weight ? ups[u].weight : 100; }

static int lv_card_weight(int card) {   // a weapon's stat cards share about its own card's weight
    const int w = lv_weight(CARD_U(card)), ws = CARD_WS(card);
    if (ws < 0) return w;
    const int part = ws == WS_COUNT ? 10 : 35;   // percent: a Count card is about as strong as double damage
    return w * part / 100 > 1 ? w * part / 100 : 1;
}

static int lv_draw(const int *pool, int n) {   // an index into pool, by lv_card_weight
    int sum = 0;
    for (int i = 0; i < n; i++) sum += lv_card_weight(pool[i]);
    int roll = (int)(lv_rand() % (uint32_t)sum), k = 0;
    while (k + 1 < n && roll >= lv_card_weight(pool[k])) roll -= lv_card_weight(pool[k++]);
    return k;
}

// docs/survivors-card-odds.md "Stat cards": common 1 step, uncommon 1.2, rare 1.5
static double lv_tier(int r) { return r == 2 ? 1.5 : r == 1 ? 1.2 : 1.0; }
static const double ws_step[WS_N] = {1, 0.10, 0.08, 0.08, 0.10, 1};   // count, damage, size, rate, time: fractions; pierce: enemies
#define WS_TAKES 4   // most cards of one weapon stat
#define W(c, d, z, r, t, p) ((c) | (d) << 1 | (z) << 2 | (r) << 3 | (t) << 4 | (p) << 5)
static const unsigned char ws_mask[UP_N] = {
    [UP_BOMBS] = W(1, 1, 1, 1, 0, 0), [UP_BOOMERANG] = W(1, 1, 1, 1, 0, 1), [UP_SLINGSHOT] = W(1, 1, 1, 1, 0, 0),
    [UP_DIN] = W(0, 1, 0, 1, 0, 0), [UP_STICK] = W(1, 1, 1, 0, 0, 0), [UP_BOMBCHU] = W(1, 1, 1, 1, 0, 0),
    [UP_HAMMER] = W(0, 1, 1, 1, 0, 0), [UP_NUTS] = W(0, 1, 1, 1, 1, 0), [UP_ARROWS] = W(1, 1, 0, 1, 0, 0),
    [UP_NAYRU] = W(1, 0, 0, 1, 1, 0), [UP_HOOKSHOT] = W(1, 1, 1, 1, 0, 0), [UP_BOW] = W(1, 1, 1, 1, 0, 0)};
#undef W
static int lv_ws_whole(int ws) { return ws == WS_COUNT || ws == WS_PIERCE; }
static int lv_ws_cap(int u, int ws) {
    if (ws == WS_COUNT) return u == UP_NAYRU ? WS_TAKES : ups[u].count_max;
    return WS_TAKES;
}
static int lv_ws_ok(int u, int ws) { return ups[u].weapon && lv_taken[u] && (ws_mask[u] >> ws & 1) && lv_ws_n[u][ws] < lv_ws_cap(u, ws); }
static int lv_card_whole(int card) {   // no tiers: a whole step only
    const int u = CARD_U(card), ws = CARD_WS(card);
    if (ws >= 0) return lv_ws_whole(ws);
    return ups[u].weapon || u == UP_HEART || u == UP_ROLL_CHARGES || u == UP_DIN_WAVE;
}
static int lv_card_ok(int card) {   // still offered: not at its most
    const int u = CARD_U(card), ws = CARD_WS(card);
    if (ws >= 0) return lv_ws_ok(u, ws);
    return ups[u].weapon ? !lv_taken[u] : lv_taken[u] < lv_top(u);
}

// a weapon now: its base numbers, each stat card's steps added
static WeaponStats lv_weapon(int u) {
    WeaponStats w = ups[u].base;
    const double *a = lv_ws[u];
    w.count += lv_ws_n[u][WS_COUNT], w.pierce += lv_ws_n[u][WS_PIERCE];
    w.damage *= 1 + ws_step[WS_DAMAGE] * a[WS_DAMAGE];
    w.size *= 1 + ws_step[WS_SIZE] * a[WS_SIZE];
    w.cooldown /= 1 + ws_step[WS_RATE] * a[WS_RATE];
    w.seconds *= 1 + ws_step[WS_TIME] * a[WS_TIME];
    return w;
}

double survivors_blast_cards(void) {   // bombs, bombchus and Din's Fire hurt with the game's own blast
    return 1 + ws_step[WS_DAMAGE] * (lv_ws[UP_BOMBS][WS_DAMAGE] + lv_ws[UP_BOMBCHU][WS_DAMAGE] + lv_ws[UP_DIN][WS_DAMAGE]);
}

double survivors_run_perk(int perk) {
    double sum = 0;
    for (int u = 0; u < UP_N; u++)
        if (ups[u].each && ups[u].perk == perk) sum += lv_amt[u] * ups[u].each;
    return sum;
}

enum { RARITY_SUM = 1000 };
static int lv_rarity_odds(int r, int level) {   // of RARITY_SUM; Link's level raises the better tiers
    const int up = level > 1 ? level - 1 : 0;
    if (r == 2) return up * 10 + 30 < 200 ? up * 10 + 30 : 200;
    if (r == 1) return up * 20 + 150 < 450 ? up * 20 + 150 : 450;
    return 0;
}
static const char *const rarity_name[MKWVK_SURV_RARITIES] = {"common", "uncommon", "rare", "legendary"};
static const char *lv_rarity_name(int r) { return r < 0 ? "no rarity" : rarity_name[r]; }

static void lv_rarity(int slot) {   // the caller holds lv_lock
    const int card = menu_card[slot], u = CARD_U(card);
    if (ups[u].weapon && CARD_WS(card) < 0) {   // a new weapon: no rarity
        menu_rarity[slot] = -1;
        return;
    }
    const int level = survivors_xp_level(), roll = (int)(lv_rand() % (uint32_t)RARITY_SUM);
    const int r = roll < lv_rarity_odds(2, level) ? 2 : roll < lv_rarity_odds(2, level) + lv_rarity_odds(1, level) ? 1 : 0;
    menu_rarity[slot] = CARD_WS(card) == WS_COUNT ? 3 : lv_card_whole(card) ? 0 : r;   // docs/survivors-card-odds.md: a Count card is drawn rarer than a rare
}

static const char *const ws_count_name[UP_N] = {[UP_BOMBS] = "bomb", [UP_BOOMERANG] = "boomerang", [UP_SLINGSHOT] = "seed",
                                                [UP_STICK] = "stick", [UP_BOMBCHU] = "bombchu", [UP_ARROWS] = "arrow",
                                                [UP_HOOKSHOT] = "chain", [UP_BOW] = "arrow"};
static const char *const ws_size_name[UP_N] = {[UP_BOMBS] = "blast size", [UP_BOOMERANG] = "throw length", [UP_SLINGSHOT] = "range",
                                               [UP_STICK] = "circle size", [UP_BOMBCHU] = "range", [UP_HAMMER] = "reach",
                                               [UP_NUTS] = "reach", [UP_HOOKSHOT] = "reach", [UP_BOW] = "range"};
static const char *const ws_stat_name[WS_N] = {"Count", "Damage", "Size", "Speed", "Time", "Pierce"};

static void lv_num(char *out, size_t size, double v, int decimals);
static void lv_card_name(int card, char *out, size_t size) {
    const int u = CARD_U(card), ws = CARD_WS(card);
    if (ws < 0) snprintf(out, size, "%s", ups[u].name);
    else snprintf(out, size, "%s: %s", ups[u].name, ws == WS_TIME && u == UP_NAYRU ? "Length" : u == UP_NAYRU && ws == WS_COUNT ? "Strength" : ws_stat_name[ws]);
}

static void lv_card_text(int card, int r, char *out, size_t size) {   // r: the rarity (-1 none)
    const int u = CARD_U(card), ws = CARD_WS(card);
    char num[16];
    if (ws >= 0) {
        lv_num(num, sizeof num, 100 * ws_step[ws] * lv_tier(r), 1);
        if (ws == WS_COUNT && u == UP_NAYRU) snprintf(out, size, "The shield takes 1/4 heart more.");
        else if (ws == WS_COUNT) snprintf(out, size, "One more %s each time.", ws_count_name[u] ? ws_count_name[u] : "shot");
        else if (ws == WS_PIERCE) snprintf(out, size, "Each boomerang cuts 1 more enemy a lap.");
        else if (ws == WS_DAMAGE && (u == UP_BOMBS || u == UP_BOMBCHU || u == UP_DIN))
            snprintf(out, size, "+%s%% blast damage (bombs, bombchus and Din's Fire).", num);
        else if (ws == WS_DAMAGE) snprintf(out, size, "+%s%% damage.", num);
        else if (ws == WS_SIZE) snprintf(out, size, "+%s%% %s.", num, ws_size_name[u] ? ws_size_name[u] : "size");
        else if (ws == WS_RATE) snprintf(out, size, "Used %s%% more often.", num);
        else snprintf(out, size, "+%s%% %s.", num, u == UP_NUTS ? "stun time" : "shield time");
        return;
    }
    if (ups[u].fmt) {
        lv_num(num, sizeof num, ups[u].step * (lv_card_whole(card) ? 1 : lv_tier(r)), 2);
        size_t at = 0;
        for (const char *f = ups[u].fmt; *f && at + 1 < size; f++)
            if (*f == '#')
                for (const char *n = num; *n && at + 1 < size; n++) out[at++] = *n;
            else out[at++] = *f;
        out[at] = 0;
        return;
    }
    snprintf(out, size, "%s", ups[u].text);
}

static void lv_take(int card, int r) {   // the caller holds lv_lock
    const int u = CARD_U(card), ws = CARD_WS(card);
    const double step = r < 0 || lv_card_whole(card) ? 1 : lv_tier(r);
    if (ws >= 0) {
        lv_ws[u][ws] += step, lv_ws_n[u][ws]++;
        hos_log("survivors: levelup: took %s: %s (%s), %d of %d", ups[u].name, ws_stat_name[ws], lv_rarity_name(r), lv_ws_n[u][ws], lv_ws_cap(u, ws));
        return;
    }
    const int was = lv_taken[u];
    lv_taken[u] = ups[u].weapon ? 1 : was + 1;
    lv_amt[u] += step;
    if (u == UP_HEART) survivors_perks_add_life(4);
    if (ups[u].weapon && !was) lv_next[u] = lv_whole[u] = 0.3;
    hos_log("survivors: levelup: took %s (%s), %d taken", ups[u].name, lv_rarity_name(r), lv_taken[u]);
}

static int lv_card_top(int u, int ws) { return ws >= 0 ? lv_ws_cap(u, ws) : ups[u].weapon ? 1 : lv_top(u); }

static int lv_set(int u, int ws, int k) {   // the caller holds lv_lock; k common steps (a weapon: 1 owned); returns k clamped
    const int top = lv_card_top(u, ws);
    k = k < 0 ? 0 : k > top ? top : k;
    if (ws >= 0) {
        if (k && !lv_taken[u]) lv_taken[u] = 1, lv_amt[u] = 1;
        lv_ws_n[u][ws] = k, lv_ws[u][ws] = k;
        return k;
    }
    lv_taken[u] = k, lv_amt[u] = k;
    if (ups[u].weapon && !k) memset(lv_ws[u], 0, sizeof lv_ws[u]), memset(lv_ws_n[u], 0, sizeof lv_ws_n[u]);
    return k;
}

static int lv_offered(int i) {
    if (!survivors_age_ok(ups[i].age)) return 0;
    if (ups[i].needs && !lv_taken[ups[i].needs - 1]) return 0;
    if (ups[i].unlock == UNLOCK_ICE_FEAT) return survivors_feat_ice_arrows();
    return !ups[i].unlock || survivors_perk(ups[i].unlock) > 0;
}

static int lv_pool(int kind, int pool[POOL_MAX]);
static int lv_extra[UP_N];   // extra_count: items added to each use of a weapon, for tests

static void lv_give_extra(void) {
    memset(lv_extra, 0, sizeof lv_extra);
    for (const char *s = scfg.extra_count; *s;) {
        while (*s == ',' || *s == ' ') s++;
        const char *e = s;
        while (*e && *e != ',' && *e != ':') e++;
        const int u = lv_find(s, (size_t)(e - s));
        const int n = *e == ':' ? atoi(e + 1) : 0;
        if (u >= 0 && ups[u].weapon) lv_extra[u] = n, hos_log("survivors: levelup: %s gets %d more each use (extra_count)", ups[u].name, n);
        else if (e > s) hos_log("survivors: levelup: extra_count: %.*s is not a weapon", (int)(e - s), s);
        while (*e && *e != ',') e++;
        s = e;
    }
}

static void lv_give_start(void) {
    lv_give_extra();
    const char *s = scfg.levelup_start;
    while (*s) {
        while (*s == ',' || *s == ' ') s++;
        const char *e = s, *dot = NULL;
        while (*e && *e != ',' && *e != ':') dot = *e == '.' && !dot ? e : dot, e++;
        const int u = lv_find(s, (size_t)((dot ? dot : e) - s));
        const char *const key_end = e;
        const int has_n = *e == ':', n = has_n ? atoi(e + 1) : 1;
        while (*e && *e != ',') e++;
        static const char *const ws_key[WS_N] = {"count", "damage", "size", "rate", "time", "pierce"};
        int ws = -1;
        for (int k = 0; dot && k < WS_N && ws < 0; k++)
            if (strlen(ws_key[k]) == (size_t)(key_end - dot - 1) && !strncmp(dot + 1, ws_key[k], strlen(ws_key[k]))) ws = k;
        if (u >= 0 && ups[u].weapon && ws >= 0 && (ws_mask[u] >> ws & 1)) {
            lv_set(u, -1, 1);
            const int k = lv_set(u, ws, n);
            hos_log("survivors: levelup: start with %s: %s %d of %d", ups[u].name, ws_key[ws], k, lv_ws_cap(u, ws));
        } else if (u >= 0 && ups[u].weapon && dot) {
            hos_log("survivors: levelup: start: %.*s is not a stat card of %s", (int)(e - s), s, ups[u].name);
        } else if (u >= 0 && ups[u].weapon) {
            lv_set(u, -1, 1);
            hos_log("survivors: levelup: start with %s%s", ups[u].name, has_n ? " (its number is not used: a weapon has no level)" : "");
        } else if (u >= 0) {
            const int k = lv_set(u, -1, n < 1 ? 1 : n);
            hos_log("survivors: levelup: start with %s, %d taken", ups[u].name, k);
        }
        s = e;
    }
    survivors_perk_log();
    rerolls_left = (int)survivors_perk(PERK_REROLLS), skips_left = (int)survivors_perk(PERK_SKIPS), banishes_left = (int)survivors_perk(PERK_BANISHES);
    for (int k = (int)survivors_perk(PERK_START_WEAPONS); k > 0; k--) {
        int pool[UP_N], n = 0;
        for (int i = 0; i < UP_N; i++)
            if (ups[i].weapon && !lv_taken[i] && lv_offered(i)) pool[n++] = i;
        if (!n) break;
        const int u = pool[lv_rand() % (uint32_t)n];
        lv_set(u, -1, 1);
        hos_log("survivors: levelup: start with %s (a sage's upgrade)", ups[u].name);
    }
    for (int k = (int)survivors_perk(PERK_START_BUFFS); k > 0; k--) {
        int pool[POOL_MAX];
        const int n = lv_pool(MKWVK_SURV_PICK_LEVEL, pool);
        if (!n) break;
        lv_take(pool[lv_draw(pool, n)], 0);
    }
}

static volatile int dbg_step[UP_N][WS_N + 1];   // [u][ws + 1]: the Cheats tab's A (+1) and X (-1), kept until survivors_levelup_tick
static volatile int dbg_sel;

static int lv_dbg_walk(int at, int *card) {   // the Cheats tab's cards: each weapon and its stat cards, then the other cards; returns the cards walked
    int k = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int u = 0; u < UP_N; u++) {
            if (!ups[u].weapon != pass) continue;
            if (k++ == at) return *card = CARD(u, -1), k;
            for (int ws = 0; !pass && ws < WS_N; ws++)
                if ((ws_mask[u] >> ws & 1) && lv_ws_cap(u, ws) > 0 && k++ == at) return *card = CARD(u, ws), k;
        }
    return k;
}

void survivors_levelup_debug_pad(int dx, int dy, int step) {
    int card = -1;
    const int n = lv_dbg_walk(-1, &card), cols = SURVIVORS_SHOP_COLS;
    int sel = __atomic_load_n(&dbg_sel, __ATOMIC_ACQUIRE);
    if (dx) sel = (sel + n + dx) % n;
    if (dy < 0 && sel >= cols) sel -= cols;
    if (dy > 0 && sel / cols + 1 < (n + cols - 1) / cols) sel = sel + cols < n ? sel + cols : n - 1;
    __atomic_store_n(&dbg_sel, sel, __ATOMIC_RELEASE);
    if (!step) return;
    lv_dbg_walk(sel, &card);
    __atomic_add_fetch(&dbg_step[CARD_U(card)][CARD_WS(card) + 1], step, __ATOMIC_ACQ_REL);
}

void survivors_levelup_debug_hud(MkwVkSurvivors *f, int64_t now) {
    static int64_t t0;
    if (!t0) t0 = now;
    int card = -1;
    const int n = lv_dbg_walk(-1, &card), sel = __atomic_load_n(&dbg_sel, __ATOMIC_ACQUIRE);
    const int first = sel / MKWVK_SURV_CARDS * MKWVK_SURV_CARDS, shown = n - first < MKWVK_SURV_CARDS ? n - first : MKWVK_SURV_CARDS;
    f->shop_cols = SURVIVORS_SHOP_COLS, f->shop_first = first, f->shop_total = n;
    f->lv_open = 1, f->lv_n = shown, f->lv_sel = sel - first, f->lv_kind = MKWVK_SURV_PICK_DEBUG, f->lv_more = 0;
    f->lv_t = (float)((now - t0) * 1e-9);
    snprintf(f->shop_title, sizeof f->shop_title, "Every item (%d-%d of %d)", first + 1, first + shown, n);
    AcquireSRWLockShared(&lv_lock);
    for (int k = 0; k < shown; k++) {
        lv_dbg_walk(first + k, &card);
        const int u = CARD_U(card), ws = CARD_WS(card);
        f->lv_card[k].icon = ups[u].icon, f->lv_card[k].rarity = -1;
        f->lv_card[k].level = ws >= 0 ? lv_ws_n[u][ws] : lv_taken[u];
        f->shop_max[k] = lv_card_top(u, ws), f->shop_cost[k] = 0, f->shop_lock[k][0] = 0;
        lv_card_name(card, f->lv_card[k].name, sizeof f->lv_card[k].name);
        lv_card_text(card, -1, f->lv_card[k].text, sizeof f->lv_card[k].text);
    }
    ReleaseSRWLockShared(&lv_lock);
}

static void lv_dbg_apply(int live) {   // the caller holds lv_lock
    for (int u = 0; u < UP_N; u++)
        for (int j = 0; j <= WS_N; j++) {
            const int step = __atomic_exchange_n(&dbg_step[u][j], 0, __ATOMIC_ACQ_REL);
            if (!live || !step) continue;
            const int ws = j - 1, owned = lv_taken[u], was = ws >= 0 ? lv_ws_n[u][ws] : lv_taken[u], top = lv_card_top(u, ws);
            const int now = lv_set(u, ws, was + step);
            if (ups[u].weapon && !owned && lv_taken[u]) lv_next[u] = lv_whole[u] = 0.3, lv_cd[u] = 0;
            if (ups[u].weapon && owned && !lv_taken[u]) lv_next[u] = lv_whole[u] = 1.0, lv_cd[u] = 0;
            if (u == UP_HEART && now != was) survivors_perks_add_life(4 * (now - was));
            char name[48];
            lv_card_name(CARD(u, ws), name, sizeof name);
            hos_log("survivors: debug items: %s %d -> %d of %d", name, was, now, top);
        }
}

static void lv_reset(void) {
    const uint64_t t = (uint64_t)hos_now_ns();
    rng = (uint32_t)(t ^ (t >> 32)) | 1u;
    memset(lv_taken, 0, sizeof lv_taken);
    memset(lv_amt, 0, sizeof lv_amt);
    memset(lv_ws, 0, sizeof lv_ws);
    memset(lv_ws_n, 0, sizeof lv_ws_n);
    for (int i = 0; i < UP_N; i++) lv_next[i] = lv_whole[i] = 1.0, lv_cd[i] = 0;
    menu_open = 0, menu_n = 0, menu_pick = -1, menu_kind = MKWVK_SURV_PICK_LEVEL, menu_extra = 0;
    __atomic_store_n(&chest_picks, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&boss_picks, 0, __ATOMIC_RELEASE);
    memset(lv_banned, 0, sizeof lv_banned);
    rerolls_left = skips_left = banishes_left = 0;
    stick_n = stick_kept = 0;
    survivors_relics_reset();
    launch_n = 0;
    memset(launch_wait, 0, sizeof launch_wait);
    memset(flying, 0, sizeof flying);
    memset(watch, 0, sizeof watch);
    survivors_shots_live = 0;
    thr.phase = 0, survivors_throw_on = 0;
}

volatile int survivors_din_full;

static uint32_t el_rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t el_rd64(const uint8_t *p) { return el_rd32(p) | (uint64_t)el_rd32(p + 4) << 32; }

static int el_find_ref(const uint8_t *b, size_t n, uint32_t rel, uint64_t *at) {
    int hits = 0;
    for (size_t i = 0; i + 4 <= n; i += 4)
        if (el_rd32(b + i) == rel) *at = i, hits++;
    return hits;
}

// one asset parameter block with Scale (bit 13, notes/ghidra/elink-effects.md "Din's Fire flame size") set to the value index
static size_t el_block_scaled(const uint8_t *src, uint32_t pick, uint8_t *out) {
    const uint64_t mask = el_rd64(src);
    uint32_t v[64];
    int m = 0, r = 0;
    for (int i = 0; i < 64; i++) {
        if (i == 13) v[m++] = pick;
        if (mask >> i & 1 && i != 13) v[m++] = el_rd32(src + 8 + 4 * (size_t)r++);
    }
    const uint64_t nmask = mask | 1ULL << 13;
    memcpy(out, &nmask, 8);
    memcpy(out + 8, v, 4 * (size_t)m);
    return 8 + 4 * (size_t)m;
}

// the effect user ExpandFireField's blocks lie as Ply_Magic_DinFire_05, its Chemical_Fire block, _07, _06; each named once
int survivors_din_elink(uint8_t *b, size_t n) {
    if (n < 0x60 || memcmp(b, "XLNK", 4) || el_rd32(b + 8) != 0x24) return 0;
    const double want = scfg.din_scale > 0 ? scfg.din_scale : 0.5;
    const uint64_t nu = el_rd32(b + 0x48), names = el_rd64(b + 0x58), params_end = el_rd64(b + 0x18);
    const uint64_t pa = (0x60 + 4 * nu + 7) & ~7ULL, pd = pa + 8 * nu;
    const uint64_t dv = el_rd64(b + 0x20) + 8 * ((uint64_t)el_rd32(b + 0x28) + el_rd32(b + 0x2c)), dv_n = el_rd32(b + 0x30);
    if (pd + 4 > n || params_end > n || names >= n || dv + 4 * dv_n > n) return 0;
    const uint64_t base = pd + el_rd32(b + pd);
    uint32_t pick = 0;
    float best = 1e9f;
    for (uint32_t i = 0; i < dv_n; i++) {
        float v;
        memcpy(&v, b + dv + 4 * i, 4);
        if (v > 0 && fabsf(v - (float)want) < fabsf(best - (float)want)) best = v, pick = i;
    }
    if (want >= 1 || best > 1e8f) {
        hos_log("survivors: Din's Fire: the flame keeps the game's own size (din_scale %.2f)", want);
        return 0;
    }
    uint64_t at[3] = {0}, prev = 0, next = 0;
    int seen = 0;
    for (uint64_t o = base; o + 8 <= params_end;) {
        const uint64_t mask = el_rd64(b + o);
        const int k = __builtin_popcountll(mask);
        if (k > 58 || o + 8 + 4 * (uint64_t)k > params_end) break;
        const uint64_t here = o;
        o += 8 + 4 * (uint64_t)k;
        if (!(mask >> 1 & 1)) continue;
        const uint32_t asset = el_rd32(b + here + 8 + 4 * (mask & 1));
        if (asset >> 24 != 1 || names + (asset & 0xffffff) + 21 > n) continue;
        const char *s = (const char *)b + names + (asset & 0xffffff);
        if (strncmp(s, "Ply_Magic_DinFire_0", 19) || s[19] < '5' || s[19] > '7' || s[20]) continue;
        const int q = s[19] == '5' ? 0 : s[19] == '7' ? 1 : 2;
        if (mask >> 13 & 1 || at[q]) break;
        at[q] = here, seen++;
        if (q == 0) prev = o;
        if (q == 2) next = o;
    }
    uint64_t ref[4] = {0};
    const uint32_t chem_size = (uint32_t)(at[1] - prev);
    if (seen != 3 || at[1] < prev || chem_size > 64 || at[2] != at[1] + 8 + 4 * (uint64_t)__builtin_popcountll(el_rd64(b + at[1])) ||
        el_find_ref(b, n, (uint32_t)(at[0] - base), &ref[0]) != 1 || el_find_ref(b, n, (uint32_t)(prev - base), &ref[1]) != 1 ||
        el_find_ref(b, n, (uint32_t)(at[1] - base), &ref[2]) != 1 || el_find_ref(b, n, (uint32_t)(at[2] - base), &ref[3]) != 1) {
        hos_log("survivors: Din's Fire: the effect list is not laid out as read (blocks %d): the flame keeps its size", seen);
        return 0;
    }
    uint8_t out[512], chem[64];
    memcpy(chem, b + prev, chem_size);
    const size_t a = el_block_scaled(b + at[0], pick, out);
    memcpy(out + a, chem, chem_size);
    const size_t c = el_block_scaled(b + at[2], pick, out + a + chem_size);
    const size_t used = a + chem_size + c, room = next - at[0];
    if (used > room) {
        hos_log("survivors: Din's Fire: no room to add a Scale value (%zu of %zu bytes): the flame keeps its size", used, room);
        return 0;
    }
    memset(b + at[0], 0, room);
    memcpy(b + at[0], out, used);
    const uint32_t r05 = (uint32_t)(at[0] - base), rchem = (uint32_t)(at[0] + a - base), r06 = (uint32_t)(at[0] + a + chem_size - base);
    memcpy(b + ref[0], &r05, 4);
    memcpy(b + ref[1], &rchem, 4);
    memcpy(b + ref[2], &r06, 4);
    memcpy(b + ref[3], &r06, 4);
    hos_log("survivors: Din's Fire: effects Ply_Magic_DinFire_05 and _06 (_07 now plays _06) Scale set to %.3f (value table %u)", best, pick);
    return 1;
}
static void lv_apply_stats(void) {
    survivors_din_full = lv_taken[UP_DIN_WAVE] > 0;
    const SurvivorsCfg *b = survivors_cfg_base();
    scfg.swing_damage = (int)(b->swing_damage * (1 + 0.2 * lv_amt[UP_DAMAGE]) * (1 + survivors_perk(PERK_SWORD_DAMAGE)) + 0.5);
    if (scfg.swing_damage < 1) scfg.swing_damage = 1;
    scfg.swing_scale = b->swing_scale * (1 + 0.1 * lv_amt[UP_REACH]) * (1 + survivors_perk(PERK_SWORD_REACH));
    const double quick = 1 + survivors_perk(PERK_SWORD_SPEED);
    const int faster = lv_taken[UP_SPEED] || quick > 1;
    scfg.swing_ms = (int)(b->swing_ms * pow(0.93, lv_amt[UP_SPEED]) / quick);
    int attack = (int)(b->attack_ms * pow(0.9, lv_amt[UP_SPEED]) / quick);
    if (faster && attack < scfg.swing_ms + 50) attack = scfg.swing_ms + 50;
    scfg.attack_ms = faster ? attack : b->attack_ms;
    scfg.pickup_range = b->pickup_range * (1 + 0.3 * lv_amt[UP_MAGNET] + survivors_perk(PERK_PICKUP_RANGE));
    const double pots = 1 + survivors_perk(PERK_POT_COUNT);
    scfg.pot_heart = fmin(0.9, b->pot_heart + survivors_perk(PERK_POT_HEART));
    scfg.pot_max = (int)(b->pot_max * pots + 0.5);
    scfg.pot_every = b->pot_every > 0 ? (int)fmax(1, b->pot_every / pots + 0.5) : b->pot_every;
    scfg.chest_start = b->chest_start + (int)survivors_perk(PERK_START_CHESTS);
    scfg.levelup_choices = b->levelup_choices + (int)survivors_perk(PERK_CARD_CHOICES);
    scfg.chest_choices = b->chest_choices + (int)survivors_perk(PERK_CARD_CHOICES);
    scfg.pot_token = fmin(1, b->pot_token * (1 + survivors_perk(PERK_TOKEN_DROPS)));
}

/* the cards a pick may offer. A level up: what Link has not maxed, but a weapon only once he owns it. A chest: the
   weapons he does not own yet. Weapons and upgrades are told apart by ups[].weapon alone, so new ones need no change here. */
static int lv_pool(int kind, int pool[POOL_MAX]) {
    int n = 0;
    if (scfg.test_hearts && kind != MKWVK_SURV_PICK_CHEST && lv_taken[UP_HEART] < lv_top(UP_HEART)) {
        pool[0] = CARD(UP_HEART, -1);
        return 1;
    }
    for (int i = 0; i < UP_N; i++) {
        if (lv_banned[i] || !lv_offered(i)) continue;
        if (kind == MKWVK_SURV_PICK_CHEST) {
            if (ups[i].weapon && !lv_taken[i]) pool[n++] = CARD(i, -1);
            continue;
        }
        if (!ups[i].weapon) {
            if (lv_card_ok(CARD(i, -1))) pool[n++] = CARD(i, -1);
            continue;
        }
        for (int ws = 0; ws < WS_N; ws++)
            if (lv_ws_ok(i, ws)) pool[n++] = CARD(i, ws);
    }
    return n;
}

static void lv_roll(int kind) {
    int pool[POOL_MAX], n = lv_pool(kind, pool);
    if (kind == MKWVK_SURV_PICK_CHEST && !n) {   // (every weapon owned: the chest offers what a level up would)
        n = lv_pool(MKWVK_SURV_PICK_LEVEL, pool);
        hos_log("survivors: levelup: chest: every weapon owned, it offers upgrades");
    }
    const int setting = (kind == MKWVK_SURV_PICK_CHEST ? scfg.chest_choices : scfg.levelup_choices) + menu_extra;
    int want = setting < 1 ? 1 : setting > MKWVK_SURV_CARDS ? MKWVK_SURV_CARDS : setting;
    menu_kind = kind;
    menu_n = 0;
    while (menu_n < want && n > 0) {
        const int k = lv_draw(pool, n);
        menu_card[menu_n] = pool[k];
        lv_rarity(menu_n++);
        pool[k] = pool[--n];
    }
    menu_sel = 0, menu_pick = -1, menu_at = hos_now_ns();
    menu_open = menu_n > 0;
    char line[256];
    int at = snprintf(line, sizeof line, "survivors: levelup: %s choices", kind == MKWVK_SURV_PICK_CHEST ? "chest" : "level up");
    for (int i = 0; i < menu_n && at < (int)sizeof line; i++) {
        char name[48];
        lv_card_name(menu_card[i], name, sizeof name);
        at += snprintf(line + at, sizeof line - at, " %s(%s)", name, lv_rarity_name(menu_rarity[i]));
    }
    hos_log("%s", line);
}

// nearest live enemy within range, on the flat; 0 when none
static int lv_nearest(const float from[3], double range, float out[3], int skip_random) {
    double best = range * range;
    int found = 0, seen = 0;
    const int64_t now = hos_now_ns();
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES; i++) {
        const SvFoe *f = &sv_foes[i];
        if (!f->d || !f->enemy || f->dead || now - f->seen > 300000000LL) continue;
        const double dx = f->pos[0] - from[0], dz = f->pos[2] - from[2], d2 = dx * dx + dz * dz;
        if (d2 >= range * range) continue;
        seen++;
        const int take = skip_random ? lv_rand() % (uint32_t)seen == 0 : d2 < best;
        if (take) best = d2, memcpy(out, f->pos, 3 * sizeof(float)), found = 1;
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    return found;
}

static double lv_cooldown_scale(void) { return pow(0.92, lv_amt[UP_COOLDOWN]); }
static volatile int64_t lv_bomb_asked_at;
static volatile long lv_bombs_asked, lv_bombs_launched, lv_bombs_lost;
static void lv_bomb_tally(const char *what) {
    hos_log("survivors: bomb tally: %s: asked %ld, launched %ld, lost %ld", what, lv_bombs_asked, lv_bombs_launched, lv_bombs_lost);
}
static volatile long lv_kind_asked[LAUNCH_KINDS], lv_kind_launched[LAUNCH_KINDS], lv_kind_lost[LAUNCH_KINDS];
static void lv_kind_tally(int kind, const char *what) {
    if (kind != LAUNCH_BOMB) hos_log("survivors: tally: %s %s: asked %ld, launched %ld, lost %ld", launch_name[kind], what, lv_kind_asked[kind], lv_kind_launched[kind], lv_kind_lost[kind]);
}
static Launch *lv_queue(int kind, const float at[3], const float v[3], double range) {
    __atomic_add_fetch(&lv_kind_asked[kind], 1, __ATOMIC_RELAXED);
    if (kind == LAUNCH_BOMB) lv_bomb_asked_at = hos_now_ns(), __atomic_add_fetch(&lv_bombs_asked, 1, __ATOMIC_RELAXED);
    if (launch_n >= LAUNCH_QUEUE) return NULL;
    Launch *l = &launch_q[launch_n++];
    l->kind = kind, l->range = (float)range, l->made = 0, l->found = 0, l->theta = 0, l->pierce = 0, l->turn = 0, l->turned = 1;
    memcpy(l->at, at, sizeof l->at), memcpy(l->v, v, sizeof l->v);
    return l;
}

/* Each weapon's actors out at once at most: the ones a launch took that are in the last census (survivors_actors.c; never
   Link's own item pool, which holds 20 bombs and 20 seeds of the game's), made and not yet found, and queued. A backstop:
   the keeper removes what outlives its weapon, and the game removes a blown-up bomb or a caught boomerang itself */
static const int launch_cap[] = {10, 10, 6, 2, 10, 3};   // LAUNCH_BOMB, LAUNCH_SEED, LAUNCH_BOOMERANG, LAUNCH_DIN, LAUNCH_BOMBCHU, LAUNCH_NUT
// (the census puts Item_Bombchu in SV_AK_BOMB by its name prefix: bombs and bombchus share one count, as when bombchus were bombs)
static const int launch_census_kind[] = {SV_AK_BOMB, SV_AK_SEED, SV_AK_BOOMERANG, SV_AK_FIRE, SV_AK_BOMB, SV_AK_ITEM};
static int lv_out(int kind) {   // the caller holds lv_lock
    int n = survivors_actors_owned(launch_census_kind[kind]);
    for (int k = 0; k < LAUNCH_WAIT; k++) n += launch_wait[k].made && launch_wait[k].kind == kind && !launch_wait[k].found;
    for (int i = 0; i < launch_n; i++) n += launch_q[i].kind == kind;
    return n;
}
static int lv_capped(int kind) {
    const int out = lv_out(kind);
    if (out < launch_cap[kind]) return 0;
    static int told[LAUNCH_KINDS];
    if (told[kind] < 10) told[kind]++, hos_log("survivors: weapon: %s held back: %d out, the cap is %d", launch_name[kind], out, launch_cap[kind]);
    return 1;
}

static double lv_wrap_deg(double d) {
    while (d > 180) d -= 360;
    while (d < -180) d += 360;
    return d;
}

static void lv_fire(int u) {
    WeaponStats boosted = lv_weapon(u);
    boosted.count += (int)lv_perk(lv_perk_of(u, 1, 0, 0)) + lv_extra[u];
    boosted.size *= 1 + lv_perk(lv_perk_of(u, 0, 1, 0));
    const WeaponStats *w = &boosted;
    const float *link = (const float *)survivors_link_pos;
    const double face = atan2(topdown_face[0], topdown_face[1]);
    float target[3];
    for (int n = 0; n < w->count; n++) {
        float at[3] = {link[0], link[1] + 1.0f, link[2]}, v[3] = {0, 0, 0};
        if (u == UP_BOMBS) {
            const double a = lv_rand01() * 6.2831853, r = 5 + 4 * lv_rand01(), up = 6.0, flight = 2 * up / 9.8;   // metres; m/s
            at[0] += (float)(BOMB_OUT * sin(a)), at[1] = link[1] + 1.4f, at[2] += (float)(BOMB_OUT * cos(a));
            const double fly = (r - BOMB_OUT) / flight;
            v[0] = (float)(fly * sin(a)), v[1] = (float)up, v[2] = (float)(fly * cos(a));
            if (lv_capped(LAUNCH_BOMB)) break;
            lv_queue(LAUNCH_BOMB, at, v, 0);
        } else if (u == UP_BOOMERANG) {
            const double attack = survivors_attack_yaw, theta = attack + n * 6.2831853 / w->count;
            at[0] += (float)sin(theta), at[2] += (float)cos(theta);
            if (lv_capped(LAUNCH_BOOMERANG)) break;
            Launch *l = lv_queue(LAUNCH_BOOMERANG, at, v, w->size);
            if (l) l->theta = (float)theta, l->pierce = w->pierce, l->turn = (float)lv_wrap_deg((theta - face) * 57.29577951308232), l->turned = n == 0;
        } else if (u == UP_SLINGSHOT) {
            const int seed = 1;
            double aim = face;
            if (lv_nearest(link, seed ? w->size : w->size + 2, target, 0)) aim = atan2(target[0] - link[0], target[2] - link[2]);
            else if (seed) return;
            aim += (n - (w->count - 1) * 0.5) * (seed ? 0.15 : 0.5);
            const double speed = seed ? SEED_SPEED : BOOMERANG_SPEED;
            at[0] += (float)(0.5 * sin(aim)), at[2] += (float)(0.5 * cos(aim));
            v[0] = (float)(speed * sin(aim)), v[1] = seed ? 0.6f : 0.0f, v[2] = (float)(speed * cos(aim));
            if (lv_capped(seed ? LAUNCH_SEED : LAUNCH_BOOMERANG)) break;
            lv_queue(seed ? LAUNCH_SEED : LAUNCH_BOOMERANG, at, v, w->size);
        } else if (u == UP_BOMBCHU) {
            if (!lv_nearest(link, w->size, target, n > 0)) break;
            const double aim = atan2(target[0] - link[0], target[2] - link[2]);
            at[0] += (float)(BOMB_OUT * sin(aim)), at[1] = link[1] + 0.5f, at[2] += (float)(BOMB_OUT * cos(aim));
            v[0] = (float)sin(aim), v[2] = (float)cos(aim);   // its way to run (a unit vector); lv_chus_run sets the speed
            if (lv_capped(LAUNCH_BOMBCHU)) break;
            lv_queue(LAUNCH_BOMBCHU, at, v, w->size);
        } else if (u == UP_DIN) {
            at[1] = link[1];
            if (lv_capped(LAUNCH_DIN)) break;
            lv_queue(LAUNCH_DIN, at, v, w->size);
            break;
        }
    }
    static int told;
    if (told < 20) told++, hos_log("survivors: weapon: %s fired (%d)", ups[u].name, w->count);
}

#define FN_SHOOT_STATE 0x82ecb7d0ULL   // game offset 0x2eab7d0 + 0x80020000: (shootable, state, 0)

// the item's shootable part: [[actor+0x270]+0x3d0]
static uint64_t lv_shootable(Ctx *c, uint64_t actor) {
    const uint64_t comps = sv_plausible(actor + 0x270, 8) ? recomp_load64(c, actor + 0x270) : 0;
    const uint64_t shoot = comps && sv_plausible(comps + 0x3d0, 8) ? recomp_load64(c, comps + 0x3d0) : 0;
    return shoot && sv_plausible(shoot + 0x248, 1) ? shoot : 0;
}

// its state (+0x24, valid while bit 0 of +0x20 is set), -1 none
// Liftable [[actor+0x270]+0x2c0]: state +0x2c, valid while bit 0 of +0x28; the AI reads 8, 9 as put and 2, 3, 4, 8 as bound (main+0x2a4aeb0, main+0x2a4a600)
static int lv_lift_state(Ctx *c, uint64_t actor) {
    const uint64_t comps = sv_plausible(actor + 0x270, 8) ? recomp_load64(c, actor + 0x270) : 0;
    const uint64_t lift = comps && sv_plausible(comps + 0x2c0, 8) ? recomp_load64(c, comps + 0x2c0) : 0;
    return lift && sv_plausible(lift + 0x28, 8) && (recomp_load8(c, lift + 0x28) & 1) ? (int)recomp_load32(c, lift + 0x2c) : -1;
}

// animation slot 0: x = [[[actor+0x270]+0x40]+0x18]+0x18, its entry [[x+0x20]], frame +0x10c (QueryASGetCurrentFrame, main+0x297a830)
static float lv_anim_frame(Ctx *c, uint64_t actor) {
    uint64_t x = sv_plausible(actor + 0x270, 8) ? recomp_load64(c, actor + 0x270) : 0;
    const int at[] = {0x40, 0x18, 0x18, 0x20, 0};
    for (int i = 0; i < 5 && x; i++) x = sv_plausible(x + at[i], 8) ? recomp_load64(c, x + at[i]) : 0;
    return x && sv_plausible(x + 0x10c, 4) ? oot_load_float(c, x + 0x10c) : -1;
}

// damage component [[actor+0x270]+0x2b8], life [[d+0x1c10]+8]
static int lv_life_now(Ctx *c, uint64_t actor) {
    uint64_t x = sv_plausible(actor + 0x270, 8) ? recomp_load64(c, actor + 0x270) : 0;
    const int at[] = {0x2b8, 0x1c10};
    for (int i = 0; i < 2 && x; i++) x = sv_plausible(x + at[i], 8) ? recomp_load64(c, x + at[i]) : 0;
    return x && sv_plausible(x + 8, 4) ? (int)recomp_load32(c, x + 8) : -99;
}

static int lv_shoot_now(Ctx *c, uint64_t actor);
int survivors_bomb_blown(Ctx *c, uint64_t actor) { return lv_anim_frame(c, actor) >= 299.9f && lv_shoot_now(c, actor) == 0; }

static int lv_shoot_now(Ctx *c, uint64_t actor) {
    const uint64_t shoot = lv_shootable(c, actor);
    return shoot && (recomp_load8(c, shoot + 0x20) & 1) ? (int)recomp_load32(c, shoot + 0x24) : -1;
}

static int lv_shoot_state(Ctx *c, uint64_t actor, int state) {
    const uint64_t shoot = lv_shootable(c, actor);
    const A64Fn f = a64_lookup(FN_SHOOT_STATE);
    if (!shoot || !f) return 0;
    const Ctx saved = *c;
    c->x[31] = (c->x[31] - 0x200) & ~0xfULL;
    c->x[0] = shoot, c->x[1] = (uint64_t)(uint32_t)state, c->x[2] = 0;
    f(c);
    *c = saved;
    return 1;
}

// the shootable's shooter link: +0x78 the actor's handle entry, +0x80 its id; entries are 0x60 apart, +0x40 actor, +0x48 id
static int lv_set_shooter(Ctx *c, uint64_t item) {
    const uint64_t shoot = lv_shootable(c, item), link = topdown_actor;
    const uint64_t list = link && sv_plausible(link + 0x1b0, 8) ? recomp_load64(c, link + 0x1b0) : 0;
    for (int i = 0; shoot && list && i < 4096; i++) {
        const uint64_t entry = list + (uint64_t)i * 0x60;
        if (!sv_plausible(entry + 0x40, 12)) break;
        if (recomp_load64(c, entry + 0x40) != link) continue;
        const uint32_t id = recomp_load32(c, entry + 0x48);
        memcpy(A64_PTR(shoot + 0x78), &entry, 8);
        memcpy(A64_PTR(shoot + 0x80), &id, 4);
        return 1;
    }
    return 0;
}

static int64_t lv_watch_now;
// one line an item, no cap: how far it got from where it was first seen, and how far it fell
static void lv_watch_end(int j, const char *why) {
    static long n[LAUNCH_KINDS], close_by[LAUNCH_KINDS];
    const int k = watch[j].kind;
    n[k]++, close_by[k] += watch[j].farthest < 2.0f;
    hos_log("survivors: flight: %s %#llx: farthest %.1f m, fell %.1f m in %.1f s (%s), from t %.2f s; %ld of %ld stayed within 2 m",
            launch_name[k], (unsigned long long)watch[j].actor, watch[j].farthest, watch[j].drop, (lv_watch_now - watch[j].from) * 1e-9, why, watch[j].from * 1e-9, close_by[k], n[k]);
    watch[j].actor = 0;
}

static void lv_watch(uint64_t actor, int kind, int64_t now) {
    int slot = 0;
    for (int j = 0; j < WATCH; j++)
        if (!watch[j].actor || watch[j].from < watch[slot].from) slot = j;
    if (watch[slot].actor) lv_watch_end(slot, "a newer item took its place");
    watch[slot].actor = actor, watch[slot].id = survivors_actor_id(actor), watch[slot].kind = kind, watch[slot].from = now, watch[slot].next = now, watch[slot].slept = 0;
    watch[slot].has_start = 0, watch[slot].farthest = 0, watch[slot].drop = 0;
}

// notes/ghidra/elink-effects.md "Din's Fire's flame": f_8012dae0 starts an ELink asset's effect; entry name [[exec+0x28]]
#define DIN_FX 16
#define FX_POOLS 0x84c9e260ULL   // main+0x4c7e260: pool bases; main+0x4c7e268 their strides
static SRWLOCK din_fx_lock = SRWLOCK_INIT;
static struct { uint64_t exec, ev; int64_t at; int part, ok; uint8_t h[8]; char why[96]; } din_fx[DIN_FX];

// the executor's event (+0x18) as a handle of the event pools (pool, index, serial), the stop f_807ec120 takes; 0: not found
static int din_fx_handle(Ctx *c, uint64_t exec, uint64_t *evp, uint8_t h[8], char *why, size_t why_n) {
    const uint64_t ev = recomp_load64(c, exec + 0x18), bases = recomp_load64(c, FX_POOLS), strides = recomp_load64(c, FX_POOLS + 8);
    *evp = ev;
    if (!sv_plausible(ev, 0xb0) || !sv_plausible(bases, 8) || !sv_plausible(strides, 8)) return snprintf(why, why_n, "no event %#llx", (unsigned long long)ev), 0;
    int in_list = 0;
    const uint64_t head = ev + 0x98;
    const int32_t off = (int32_t)recomp_load32(c, ev + 0xac);
    uint64_t node = recomp_load64(c, ev + 0xa0);
    for (int i = 0; i < 32 && node != head && sv_plausible(node, 16); i++, node = recomp_load64(c, node + 8))
        if (node - (uint64_t)(int64_t)off == exec) in_list = 1;
    for (int p = 0; p < 8; p++) {
        const uint64_t base = recomp_load64(c, bases + 8 * p), stride = recomp_load64(c, strides + 8 * p);
        if (!base || !stride || ev < base || (ev - base) % stride || (ev - base) / stride > 0x7fff) continue;
        const int16_t index = (int16_t)((ev - base) / stride);
        const uint32_t serial = (uint32_t)recomp_load32(c, ev + 0x20);
        h[0] = (uint8_t)p, h[1] = 0, memcpy(h + 2, &index, 2), memcpy(h + 4, &serial, 4);
        return snprintf(why, why_n, "event %#llx pool %d index %d serial %#x, executor %sin its list at start", (unsigned long long)ev, p, index,
                        serial, in_list ? "" : "not "), 1;
    }
    return snprintf(why, why_n, "event %#llx in no pool", (unsigned long long)ev), 0;
}

int hos_sv_fx_exec(Ctx *c) {
    const uint64_t exec = c->x[0];
    if (!survivors_playing() || survivors_din_full || !sv_plausible(exec + 0x28, 8)) return 0;
    const uint64_t entry = recomp_load64(c, exec + 0x28);
    if (!sv_plausible(entry, 8)) return 0;
    const uint64_t key = recomp_load64(c, entry);
    if (!sv_plausible(key, 8)) return 0;
    // ExpandFireField's flame entries: 通常版, 軽量版, 超軽量版 (Ply_Magic_DinFire_05, _06, _07)
    static const char *const din[] = {"\xe9\x80\x9a\xe5\xb8\xb8\xe7\x89\x88", "\xe8\xbb\xbd\xe9\x87\x8f\xe7\x89\x88",
                                      "\xe8\xb6\x85\xe8\xbb\xbd\xe9\x87\x8f\xe7\x89\x88"};
    int part = -1;
    for (int d = 0; d < 3 && part < 0; d++) {
        size_t i = 0;
        while (din[d][i] && recomp_load8(c, key + i) == (uint8_t)din[d][i]) i++;
        if (!din[d][i] && !recomp_load8(c, key + i)) part = d;
    }
    if (part < 0) return 0;
    uint8_t h[8];
    uint64_t ev;
    char why[96];
    const int ok = din_fx_handle(c, exec, &ev, h, why, sizeof why);
    AcquireSRWLockExclusive(&din_fx_lock);
    int slot = 0;
    for (int i = 0; i < DIN_FX; i++)
        if (!din_fx[i].exec || din_fx[i].at < din_fx[slot].at) slot = i;
    din_fx[slot].exec = exec, din_fx[slot].ev = ev, din_fx[slot].at = hos_now_ns(), din_fx[slot].part = part, din_fx[slot].ok = ok;
    memcpy(din_fx[slot].h, h, 8), memcpy(din_fx[slot].why, why, sizeof why);
    ReleaseSRWLockExclusive(&din_fx_lock);
    return 0;
}

static void din_fx_tick(Ctx *c, int64_t now) {
    static int told;
    for (int i = 0; i < DIN_FX; i++) {
        AcquireSRWLockExclusive(&din_fx_lock);
        const uint64_t exec = din_fx[i].exec, ev = din_fx[i].ev;
        const int64_t at = din_fx[i].at;
        const int part = din_fx[i].part, ok = din_fx[i].ok;
        uint8_t h[8];
        char why[96];
        memcpy(h, din_fx[i].h, 8), memcpy(why, din_fx[i].why, sizeof why);
        const int due = exec && now - at >= (int64_t)(scfg.din_first_s * 1e9);
        if (due) din_fx[i].exec = 0;
        ReleaseSRWLockExclusive(&din_fx_lock);
        if (!due) continue;
        uint32_t serial;
        memcpy(&serial, h + 4, 4);
        const int alive = ok && (uint32_t)recomp_load32(c, ev + 0x20) == serial;
        if (alive) {
            const uint64_t sp = (c->x[31] - 0x100) & ~15ULL;
            for (int k = 0; k < 8; k++) recomp_store8_sp(c, sp + k, h[k]);
            Ctx call = *c;
            call.x[31] = sp - 0x40;
            sv_guest_call(&call, 0x807ec120ULL, sp, 0, 0, 0);
        }
        if (told < 40) told++, hos_log("survivors: weapon: Din's Fire flame %#llx (ExpandFireField entry %d, Ply_Magic_DinFire_0%d) at %.2f s: %s (%s)",
                                       (unsigned long long)exec, part, 5 + part, (now - at) * 1e-9,
                                       alive ? "stopped (f_807ec120)" : ok ? "NOT stopped: its event already ended" : "NOT stopped", why);
    }
}

// (probe) each watched item's place and shootable state, 4 times a second for 4 s
static void lv_watch_tick(Ctx *c, int64_t now) {
    static int lines;
    lv_watch_now = now;
    for (int j = 0; j < WATCH; j++) {
        const uint64_t a = watch[j].actor;
        if (!a) continue;
        if (watch[j].id && survivors_actor_id(a) != watch[j].id) {
            lv_watch_end(j, "gone");
            continue;
        }
        if (watch[j].kind == LAUNCH_DIN && !survivors_din_full && watch[j].slept < 3 && sv_plausible(a + 0x31c, 12) &&
            now - watch[j].from >= (int64_t)(scfg.din_first_s * 1e9)) {
            const int was = lv_shoot_now(c, a);
            if (was != 0) {
                lv_shoot_state(c, a, 0);
                watch[j].slept++;
                hos_log("survivors: weapon: Din's Fire %#llx at %.2f s: shoot state %d set to 0 (Sleep, the AI's own end): now %d",
                        (unsigned long long)a, (now - watch[j].from) * 1e-9, was, lv_shoot_now(c, a));
            }
        }
        if (now < watch[j].next) continue;
        if (!sv_plausible(a + 0x31c, 12)) {
            lv_watch_end(j, "gone");
            continue;
        }
        if (now - watch[j].from > (watch[j].kind == LAUNCH_BOMB ? 12000000000LL : 4000000000LL)) {
            lv_watch_end(j, "watched to its end");
            continue;
        }
        watch[j].next = now + 250000000LL;
        const float pos[3] = {oot_load_float(c, a + 0x31c), oot_load_float(c, a + 0x320), oot_load_float(c, a + 0x324)};
        if (!watch[j].has_start) memcpy(watch[j].start, pos, sizeof pos), watch[j].has_start = 1;
        const float d = hypotf(pos[0] - watch[j].start[0], pos[2] - watch[j].start[2]);
        if (d > watch[j].farthest) watch[j].farthest = d;
        if (watch[j].start[1] - pos[1] > watch[j].drop) watch[j].drop = watch[j].start[1] - pos[1];
        if (lines >= 600 && watch[j].kind != LAUNCH_DIN) continue;
        lines++;
        hos_log("survivors: probe: %s %#llx at %.2f s: %.1f %.1f %.1f, shoot state %d, lift state %d, frame %.1f, life %d", launch_name[watch[j].kind], (unsigned long long)a,
                (now - watch[j].from) * 1e-9, oot_load_float(c, a + 0x31c), oot_load_float(c, a + 0x320), oot_load_float(c, a + 0x324),
                lv_shoot_now(c, a), lv_lift_state(c, a), lv_anim_frame(c, a), lv_life_now(c, a));
    }
}

static int lv_flying_has(uint64_t actor) {
    for (int j = 0; j < FLYING; j++)
        if (flying[j].actor == actor) return 1;
    return 0;
}

static void lv_flying_add(uint64_t actor, int kind, float range, const float v[3], float theta, int pierce, int64_t now) {
    AcquireSRWLockExclusive(&lv_lock);
    int slot = 0;
    for (int j = 0; j < FLYING; j++)
        if (!flying[j].actor || now - flying[j].at < now - flying[slot].at) slot = j;
    for (int j = 0; j < FLYING; j++)
        if (!flying[j].actor) { slot = j; break; }
    memset(&flying[slot], 0, sizeof flying[slot]);
    flying[slot].actor = actor, flying[slot].id = survivors_actor_id(actor), flying[slot].kind = kind, flying[slot].back = 0, flying[slot].at = now, flying[slot].range = range;
    flying[slot].theta = theta, flying[slot].pierce = pierce;
    memcpy(flying[slot].v, v, sizeof flying[slot].v);
    ReleaseSRWLockExclusive(&lv_lock);
}

// each spawned item gets its speed once its physics body exists; the boomerang is steered out and back to Link
// the actor the game put in a create handle slot: a pointer in it to an actor of that name
static uint64_t lv_slot_actor(Ctx *c, uint64_t slot, const char *name) {
    for (int i = 0; i < SLOT_SIZE / 8; i++) {
        const uint64_t v = recomp_load64(c, slot + 8 * (uint64_t)i);
        char got[48];
        if (v && sv_plausible(v + 0x328, 8) && sv_actor_name(c, v, got) && !strcmp(got, name)) return v;
    }
    return 0;
}

// state Sleep with no shot data: the game's own shootable update (main+0x8a6d00) then deletes the actor
// weapons are not in Link's actor list: they are taken from their own shootable update (nx2/oot_patches.py)
#define SEEN 24
static struct {
    uint64_t actor;
    int kind;
    int64_t at;
} seen[SEEN];
static uint64_t used[64];
static uint32_t used_id[64];
static int used_next;
static SRWLOCK seen_lock = SRWLOCK_INIT;

// an item asked to go is not taken again while it is still updated (survivors_actor_leaving); its own lists forget it here
static void lv_forget(uint64_t actor) {
    AcquireSRWLockExclusive(&seen_lock);
    for (int i = 0; i < 64; i++)
        if (used[i] == actor) used[i] = 0;
    for (int i = 0; i < SEEN; i++)
        if (seen[i].actor == actor) seen[i].actor = 0;
    ReleaseSRWLockExclusive(&seen_lock);
}

static void lv_shot_end(Ctx *c, int j) {
    const uint64_t a = flying[j].actor;
    const int kind = flying[j].kind;
    if (kind == LAUNCH_BOOMERANG) {
        const int *o = flying[j].own_state;
        hos_log("survivors: boomerang %#llx ends after %.2f s: the game's own shoot state before our write: 0 x%d, 1 x%d, 2 x%d, 3 x%d, 4 x%d, 5 x%d, other x%d",
                (unsigned long long)a, (hos_now_ns() - flying[j].at) * 1e-9, o[0], o[1], o[2], o[3], o[4], o[5], o[6] + o[7]);
        hos_log("survivors: boomerang %#llx come-back checks said yes: touching x%d (first at %.2f s), at a hit x%d (%.2f s), valid attack x%d (%.2f s)",
                (unsigned long long)a, flying[j].query_n[0], flying[j].query_at[0], flying[j].query_n[1], flying[j].query_at[1], flying[j].query_n[2], flying[j].query_at[2]);
        for (int k = 0; k < 4 && flying[j].held_n[k]; k++)
            hos_log("survivors: boomerang %#llx set to held %d times from %#llx", (unsigned long long)a, flying[j].held_n[k], (unsigned long long)flying[j].held_by[k]);
    }
    AcquireSRWLockExclusive(&lv_lock);
    flying[j].actor = 0;
    ReleaseSRWLockExclusive(&lv_lock);
    lv_forget(a);
    survivors_actor_remove(c, a, launch_name[kind]);
}

// a map load (out of the hub, or the 10:00 portal to a boss room) or an event (EventMgr +104, as survivors_camera.c)
static int lv_stage_hold(Ctx *c) {
    const uint64_t events = oot_singleton(c, OOT_EVENTMGR_SLOT);
    const int event = events && sv_plausible(events + 104, 8) && recomp_load64(c, events + 104) != 0;
    const int load = survivors_hub_leaving() || survivors_portal_loading();
    static int was;
    const int now_held = event ? 1 : load ? 2 : 0;
    if (now_held != was) hos_log("survivors: weapons %s", now_held == 1 ? "held: an event plays" : now_held == 2 ? "held: a map load" : "fire again");
    was = now_held;
    return now_held != 0;
}

static void lv_clear_shots(Ctx *c) {
    int n = 0;
    for (int j = 0; j < FLYING; j++) {
        const uint64_t a = flying[j].actor;
        if (!a) continue;
        char name[48];
        if (sv_plausible(a + 0x31c, 12) && sv_actor_name(c, a, name) && !strcmp(name, actor_name[flying[j].kind]) && !survivors_actor_leaving(a)) {
            lv_shot_end(c, j);
            n++;
            continue;
        }
        AcquireSRWLockExclusive(&lv_lock);
        flying[j].actor = 0;
        ReleaseSRWLockExclusive(&lv_lock);
        lv_forget(a);
    }
    if (n) hos_log("survivors: weapons: %d of ours removed while weapons are held", n);
}

// damage for each enemy near a flying boomerang or seed, once each pass: by distance, so a flying enemy is hit too
static void lv_shot_strike(Ctx *c, int j, const float pos[3], int64_t now) {
    const int kind = flying[j].kind, u = kind == LAUNCH_SEED ? UP_SLINGSHOT : UP_BOOMERANG;
    if (!lv_taken[u]) return;
    const int cap = kind == LAUNCH_BOOMERANG && flying[j].pierce < SHOT_HITS ? flying[j].pierce : SHOT_HITS;
    const int dmg = (int)(lv_weapon(u).damage * survivors_item_power() * (1 + survivors_perk(PERK_SHOT_DAMAGE)) + 0.5);
    struct { uint64_t d, actor; int life; } touching[8];
    int n = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES && n < 8; i++) {
        const SvFoe *f = &sv_foes[i];
        if (!f->d || !f->enemy || f->dead || f->life <= 0 || now - f->seen > 300000000LL) continue;
        if (hypot(f->pos[0] - pos[0], f->pos[2] - pos[2]) > SHOT_RADIUS || fabs(f->pos[1] + 1.0 - pos[1]) > SHOT_HEIGHT) continue;
        touching[n].d = f->d, touching[n].actor = f->actor, touching[n].life = f->life, n++;
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    for (int k = 0; k < n && flying[j].hits < cap; k++) {
        int seen = 0;
        for (int i = 0; i < flying[j].hits && !seen; i++) seen = flying[j].hit[i] == touching[k].actor;
        if (seen) continue;
        flying[j].hit[flying[j].hits++] = touching[k].actor;
        survivors_deal_later(touching[k].d, dmg > touching[k].life ? touching[k].life : dmg);
        static int told;
        if (told < 24) told++, hos_log("survivors: shot hit: %s for %d, %.1f m from Link", launch_name[kind], dmg, hypot(pos[0] - survivors_link_pos[0], pos[2] - survivors_link_pos[2]));
    }
}

static void lv_shots_fly(Ctx *c, int64_t now) {
    int live = 0;
    for (int j = 0; j < FLYING; j++) {
        const int kind = flying[j].kind;
        const uint64_t a = flying[j].actor;
        if (!a || (kind != LAUNCH_BOOMERANG && kind != LAUNCH_SEED)) continue;
        if (!sv_plausible(a + 0x31c, 12)) {
            flying[j].actor = 0;
            continue;
        }
        const double age = (now - flying[j].at) * 1e-9;
        const double speed = kind == LAUNCH_SEED ? SEED_SPEED : BOOMERANG_SPEED;
        const float pos[3] = {oot_load_float(c, a + 0x31c), oot_load_float(c, a + 0x320), oot_load_float(c, a + 0x324)};
        memcpy(flying[j].pos, pos, sizeof pos);
        if (kind == LAUNCH_BOOMERANG) {
            const float out = (float)hypot(pos[0] - survivors_link_pos[0], pos[2] - survivors_link_pos[2]);
            if (out > flying[j].far_m) flying[j].far_m = out;
            if (age > BOOMERANG_STUCK_S && flying[j].far_m < BOOMERANG_STUCK_M) {
                static long stuck;
                hos_log("survivors: boomerang %#llx never left Link (%.1f m at most in %.2f s): removed, thrown again (%ld so far)", (unsigned long long)a,
                        flying[j].far_m, age, ++stuck);
                const double theta = flying[j].theta, face = atan2(topdown_face[0], topdown_face[1]);
                const float at[3] = {survivors_link_pos[0] + (float)sin(theta), survivors_link_pos[1] + 1.0f, survivors_link_pos[2] + (float)cos(theta)}, still[3] = {0, 0, 0};
                const float range = flying[j].range;
                const int pierce = flying[j].pierce;
                lv_shot_end(c, j);
                Launch *l = lv_queue(LAUNCH_BOOMERANG, at, still, range);
                if (l) l->theta = (float)theta, l->pierce = pierce, l->turn = (float)lv_wrap_deg((theta - face) * 57.29577951308232), l->turned = 0;
                continue;
            }
        }
        if (age > 12 || (kind == LAUNCH_BOOMERANG && age > 1.5 && hypot(pos[0] - survivors_link_pos[0], pos[2] - survivors_link_pos[2]) < 1.2) || (kind == LAUNCH_SEED && (age > flying[j].range / speed || flying[j].hits))) {
            static int ended;
            if (ended < 24)
                ended++, hos_log("survivors: shot: %s %#llx ends %.1f m from Link after %.2f s, %d hits in its last lap", launch_name[kind],
                                 (unsigned long long)a, hypot(pos[0] - survivors_link_pos[0], pos[2] - survivors_link_pos[2]), age, flying[j].hits);
            lv_shot_end(c, j);
            continue;
        }
        if (kind == LAUNCH_BOOMERANG) {   // the game's own AI flies it and its sensor hits; the host holds Shoot (as for bombs), and removes it
            const uint64_t shootable = lv_shootable(c, a);
            if (shootable && (recomp_load8(c, shootable + 0x20) & 1)) {
                const uint32_t own = recomp_load32(c, shootable + 0x24);
                flying[j].own_state[own < 7 ? own : 7]++;
                const uint32_t shoot_read = SHOOT_STATE_SHOOT;
                const uint16_t own_data = (uint16_t)(recomp_load16(c, shootable + 0x260) | 4);
                memcpy(A64_PTR(shootable + 0x24), &shoot_read, 4);
                memcpy(A64_PTR(shootable + 0x260), &own_data, 2);
            }
            static int told;
            if (told < 40 && now - flying[j].said > 500000000LL) {
                told++, flying[j].said = now;
                hos_log("survivors: shot: Weapon_Boomerang %#llx at %.1f %.1f %.1f, state %d (the game flies it)", (unsigned long long)a,
                        pos[0], pos[1], pos[2], lv_shoot_now(c, a));
            }
            lv_shot_strike(c, j, pos, now);
            const int window = (int)(age / 1.0);   // an enemy may be cut again each second of the flight
            if (window != flying[j].lap) {
                AcquireSRWLockExclusive(&lv_lock);
                flying[j].lap = window, flying[j].hits = 0;
                ReleaseSRWLockExclusive(&lv_lock);
            }
            live = 1;
            continue;
        }
        {   // read as shot: a seed read as asleep (state 0) is not drawn
            const uint64_t shootable = lv_shootable(c, a);
            if (shootable && (recomp_load8(c, shootable + 0x20) & 1)) {
                const uint32_t shoot_read = SHOOT_STATE_SHOOT;
                memcpy(A64_PTR(shootable + 0x24), &shoot_read, 4);
            }
        }
        lv_shot_strike(c, j, pos, now);
        float v[3] = {flying[j].v[0], 0, flying[j].v[2]};
        v[1] = (float)(4 * (survivors_link_pos[1] + 1.0 - pos[1]));
        const int pushed = survivors_body_velocity(c, a, v);
        const int body_moves = flying[j].stepped && fabsf(pos[0] - flying[j].wrote[0]) + fabsf(pos[2] - flying[j].wrote[2]) > 0.01f;
        flying[j].body_moved += body_moves;
        {   // the drawn seed follows its body; the host steps the position copy only when the body did not move it
            const double dt = flying[j].stepped ? fmin((now - flying[j].stepped) * 1e-9, 0.1) : 0;
            flying[j].stepped = now;
            const float to[3] = {pos[0] + (float)(v[0] * dt), pos[1] + (float)(v[1] * dt), pos[2] + (float)(v[2] * dt)};
            if (!body_moves) for (int k = 0; k < 3; k++) memcpy(A64_PTR(a + 0x31c + 4 * (uint64_t)k), &to[k], 4);
            memcpy(flying[j].wrote, body_moves ? pos : to, sizeof to);
        }
        static int told;
        if (told < 40 && now - flying[j].said > 500000000LL) {
            told++, flying[j].said = now;
            hos_log("survivors: shot: %s %#llx at %.1f %.1f %.1f, %s, shoot state %d, body moved it in %d frames", launch_name[kind],
                    (unsigned long long)a, pos[0], pos[1], pos[2], pushed ? "pushed" : "NO BODY", lv_shoot_now(c, a), flying[j].body_moved);
        }
        live = 1;
    }
    survivors_shots_live = live;
    static int64_t said;
    if (now - said > 5000000000LL) {
        said = now;
        int boom = 0, seed = 0, wait = 0;
        for (int j = 0; j < FLYING; j++) boom += flying[j].actor && flying[j].kind == LAUNCH_BOOMERANG, seed += flying[j].actor && flying[j].kind == LAUNCH_SEED;
        for (int k = 0; k < LAUNCH_WAIT; k++) wait += launch_wait[k].made != 0;
        if (boom || seed || wait) hos_log("survivors: shots: %d boomerangs and %d seeds flying, %d waiting, throw phase %d", boom, seed, wait, thr.phase);
    }
}

#define NUT_STATE_STATIONARY 3
#define NUT_LIFE_NS 3000000000LL   // its ShootableParam TimeKeepStationary is 2 s
#define CHU_SPEED 6.0f   // m/s: our pick, the bombchu's data has no ground speed
#define CHU_STEER_NS 12000000000LL
#define CHU_SPEED_SETTER 0x80559df0ULL   // main+0x539df0: the controller's own forward-speed setter, its vtable +0x70

// controller [[[[a+0x270]+0x50]+0x20]+0x10]; way m+0x1c0, speed m+0x1d8 of m = [[controller+8]+0x28] (notes/ghidra/bombchu.md)
static int lv_chu_steer(Ctx *c, uint64_t a, const float way[3], float speed) {
    static const uint64_t hop[] = {0x270, 0x50, 0x20, 0x10, 8};
    uint64_t p = a;
    for (int i = 0; i < 5 && p; i++) p = sv_plausible(p + hop[i], 8) ? recomp_load64(c, p + hop[i]) : 0;
    const uint64_t vt = p && sv_plausible(p, 8) ? recomp_load64(c, p) : 0;
    if (!vt || !sv_plausible(vt + 0x70, 8)) return 0;
    if (recomp_load64(c, vt + 0x70) != CHU_SPEED_SETTER) {
        static int told;
        if (told < 5) told++, hos_log("survivors: bombchu: %#llx controller setter main+%#llx, not main+0x539df0: not steered", (unsigned long long)a,
                                      (unsigned long long)(recomp_load64(c, vt + 0x70) - 0x80020000ULL));
        return 0;
    }
    const uint64_t m = sv_plausible(p + 0x28, 8) ? recomp_load64(c, p + 0x28) : 0;
    if (!m || !sv_plausible(m + 0x1c0, 0x154)) return 0;
    for (int k = 0; k < 3; k++) memcpy(A64_PTR(m + 0x1c0 + 4 * (uint64_t)k), &way[k], 4);
    memcpy(A64_PTR(m + 0x1d8), &speed, 4);
    recomp_store32(c, m + 0x20, recomp_load32(c, m + 0x20) | 2);   // as sv_cct_write (survivors_move.c) moves Link
    recomp_store32(c, m + 0x310, recomp_load32(c, m + 0x310) | 1);
    return 1;
}

// the game's AI blows a bombchu up on an actor tagged ContactExplode (enemies, RSDB Tag table)
static void lv_chus_run(Ctx *c, int64_t now) {
    for (int j = 0; j < FLYING; j++) {
        const uint64_t a = flying[j].actor;
        if (!a || flying[j].kind != LAUNCH_BOMBCHU) continue;
        char name[48];
        if (now - flying[j].at > CHU_STEER_NS || !sv_plausible(a + 0x31c, 12) || !sv_actor_name(c, a, name) || strcmp(name, actor_name[LAUNCH_BOMBCHU]) ||
            survivors_actor_leaving(a)) {
            static int ended;
            if (ended < 24) ended++, hos_log("survivors: bombchu: %#llx run ends after %.2f s", (unsigned long long)a, (now - flying[j].at) * 1e-9);
            AcquireSRWLockExclusive(&lv_lock);
            flying[j].actor = 0;
            ReleaseSRWLockExclusive(&lv_lock);
            lv_forget(a);
            continue;
        }
        const float pos[3] = {oot_load_float(c, a + 0x31c), oot_load_float(c, a + 0x320), oot_load_float(c, a + 0x324)};
        float target[3], way[3] = {flying[j].v[0], 0, flying[j].v[2]};
        const int seen = lv_nearest(pos, flying[j].range, target, 0);
        const double dx = target[0] - pos[0], dz = target[2] - pos[2], d = seen ? hypot(dx, dz) : 0;
        if (d > 0.05) way[0] = (float)(dx / d), way[2] = (float)(dz / d);
        memcpy(flying[j].v, way, sizeof way);
        memcpy(flying[j].pos, pos, sizeof pos);
        const int steered = lv_chu_steer(c, a, way, CHU_SPEED);
        static int told;
        if (told < 40 && now - flying[j].said > 500000000LL)
            told++, flying[j].said = now, hos_log("survivors: bombchu: %#llx at %.1f %.1f %.1f, enemy %s %.1f m, %s", (unsigned long long)a, pos[0], pos[1], pos[2],
                                                  seen ? "at" : "none, way kept,", d, steered ? "steered" : "NOT steered");
    }
}

#define BOMB_LIFE 1000000   // Item_Bomb.root.ainb ends its fuse by a death request, not by life: a bomb whose 1 life a blast takes stops its fuse
static void lv_bomb_first_frames(Ctx *c, uint64_t a) {
    static struct { uint64_t actor; int64_t at; int done; } fresh[16];
    static int next;
    const int64_t now = hos_now_ns();
    int k = -1;
    for (int i = 0; i < 16 && k < 0; i++)
        if (fresh[i].actor == a && now - fresh[i].at < 1500000000LL) k = i;
    if (k < 0) {
        if (now - lv_bomb_asked_at > 1500000000LL) return;
        k = next++ % 16;
        fresh[k].actor = a, fresh[k].at = now, fresh[k].done = 0;
    }
    if (fresh[k].done) return;
    const uint64_t shoot = lv_shootable(c, a);
    if (!shoot || !(recomp_load8(c, shoot + 0x20) & 1)) return;
    const int over = now - fresh[k].at > LIGHT_NS;
    const uint32_t read_as = over ? 3 : SHOOT_STATE_SHOOT;
    memcpy(A64_PTR(shoot + 0x24), &read_as, 4);
    const uint64_t comps = recomp_load64(c, a + 0x270);
    const uint64_t d = comps && sv_plausible(comps + 0x2b8, 8) ? recomp_load64(c, comps + 0x2b8) : 0;
    const uint64_t lp = d && sv_plausible(d + 0x1c10, 16) ? recomp_load64(c, d + 0x1c10) : 0;
    const uint64_t mp = d && sv_plausible(d + 0x1c18, 8) ? recomp_load64(c, d + 0x1c18) : 0;
    if (lp && mp && sv_plausible(lp + 8, 4) && sv_plausible(mp + 8, 4) && (int)recomp_load32(c, lp + 8) > 0 && recomp_load32(c, lp + 8) != BOMB_LIFE) {
        recomp_store32(c, mp + 8, BOMB_LIFE);
        recomp_store32(c, lp + 8, BOMB_LIFE);
        static int told;
        if (told < 10) told++, hos_log("survivors: bomb: %#llx life set to %d: only its own fuse ends it", (unsigned long long)a, BOMB_LIFE);
    }
    fresh[k].done = over;
}

int hos_sv_shootable(Ctx *c) {
    if (!topdown_field) return 0;
    const uint64_t comp = c->x[0];
    const uint64_t a = sv_plausible(comp + 0x18, 8) ? recomp_load64(c, comp + 0x18) : 0;
    char name[48];
    if (!a || !sv_plausible(a + 0x31c, 12) || !sv_actor_name(c, a, name)) return 0;
    AcquireSRWLockExclusive(&seen_lock);
    static char said[24][48];
    static int n_said;
    int known = 0;
    for (int i = 0; i < n_said && !known; i++) known = !strcmp(said[i], name);
    if (!known && n_said < 24) {
        snprintf(said[n_said++], 48, "%s", name);
        hos_log("survivors: shootable update: first sight of %s %#llx", name, (unsigned long long)a);
    }
    const int kind = !strcmp(name, actor_name[LAUNCH_BOOMERANG]) ? LAUNCH_BOOMERANG
                   : !strcmp(name, actor_name[LAUNCH_SEED]) ? LAUNCH_SEED : -1;
    int taken = kind < 0;
    const uint32_t id = survivors_actor_id(a);
    for (int i = 0; i < 64 && !taken; i++) taken = used[i] == a && (!id || !used_id[i] || used_id[i] == id);
    taken = taken || survivors_actor_leaving(a);
    if (!strcmp(name, actor_name[LAUNCH_BOMB])) lv_bomb_first_frames(c, a);
    if (!taken) {
        int slot = 0;
        for (int i = 0; i < SEEN; i++) {
            if (seen[i].actor == a) { slot = i; break; }
            if (seen[i].at < seen[slot].at) slot = i;
        }
        seen[slot].actor = a, seen[slot].kind = kind, seen[slot].at = hos_now_ns();
    }
    ReleaseSRWLockExclusive(&seen_lock);
    return 0;
}

static uint64_t lv_take_seen(int kind, int64_t now) {
    uint64_t a = 0;
    AcquireSRWLockExclusive(&seen_lock);
    for (int i = 0; i < SEEN && !a; i++)
        if (seen[i].actor && seen[i].kind == kind && now - seen[i].at < 200000000LL) {
            if (lv_flying_has(seen[i].actor) || survivors_actor_leaving(seen[i].actor)) {
                static long skipped;
                hos_log("survivors: weapon: %#llx is in flight or being removed: not taken for a launch (%ld so far)", (unsigned long long)seen[i].actor, ++skipped);
                seen[i].actor = 0;
                continue;
            }
            a = seen[i].actor, seen[i].actor = 0;
            used_id[used_next % 64] = survivors_actor_id(a), used[used_next++ % 64] = a;
        }
    ReleaseSRWLockExclusive(&seen_lock);
    return a;
}

// degrees the game camera's facing is turned from the arena's heading; -1000 when it was not measured lately
static double lv_camera_turn(int64_t now) {
    if (now - survivors_game_face_at > 200000000LL) return -1000;
    const double base = atan2(topdown_face[0], topdown_face[1]), live = atan2(survivors_game_face[0], survivors_game_face[1]);
    return lv_wrap_deg((live - base) * 57.29577951308232);
}

// the rise per metre toward the nearest enemy within 30 degrees of theta (0 when none), -1 to 1
static double lv_aim_slope(double theta, int64_t now) {
    const float *link = (const float *)survivors_link_pos;
    double best = 1e9, slope = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES; i++) {
        const SvFoe *f = &sv_foes[i];
        if (!f->d || !f->enemy || f->dead || now - f->seen > 300000000LL) continue;
        const double dx = f->pos[0] - link[0], dz = f->pos[2] - link[2], dist = hypot(dx, dz);
        if (dist < 1.5 || dist > 15 || dist >= best || fabs(remainder(atan2(dx, dz) - theta, 6.2831853)) > 0.5236) continue;
        best = dist, slope = (f->pos[1] - link[1]) / dist;
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    return fmax(-1.0, fmin(1.0, slope));
}

static volatile double aim_theta, aim_slope;
static volatile int64_t aim_until;

#define AIMS 8
static struct { uint64_t step; float at[3]; int64_t until; } aims[AIMS];
static SRWLOCK aims_lock = SRWLOCK_INIT;

static void lv_aim_write(Ctx *c, const float at[3], const char *when) {
    const uint64_t p = sv_plausible(c->x[0] + 0x48, 8) ? recomp_load64(c, c->x[0] + 0x48) & ~3ULL : 0;
    if (!p || !sv_plausible(p, 12)) return;
    static int told;
    if (told < 16 || when[0] == 'a') {
        told++;
        hos_log("survivors: boomerang: aim %s %.1f %.1f %.1f over the game's %.1f %.1f %.1f (Link at %.1f %.1f %.1f), step %#llx, t %.2f s", when, at[0], at[1], at[2],
                oot_load_float(c, p), oot_load_float(c, p + 4), oot_load_float(c, p + 8), survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2],
                (unsigned long long)c->x[0], hos_now_ns() * 1e-9);
    }
    for (int k = 0; k < 3; k++) memcpy(A64_PTR(p + 4 * (uint64_t)k), &at[k], 4);
}

static int lv_boomerang_of_step(Ctx *c, uint64_t step);

// our aim for a throw step whose boomerang is ours: its own way, level at hand height (0 when the step's boomerang is not ours)
static int lv_aim_own(Ctx *c, const char *when, int64_t now) {
    const int j = lv_boomerang_of_step(c, c->x[0]);
    const uint64_t p = j >= 0 && sv_plausible(c->x[0] + 0x48, 8) ? recomp_load64(c, c->x[0] + 0x48) & ~3ULL : 0;
    if (!p || !sv_plausible(p, 12)) return 0;
    const float *link = (const float *)survivors_link_pos;
    const double theta = flying[j].theta, d = 8.0;   // metres: the game's own throw distance
    const float at[3] = {link[0] + (float)(d * sin(theta)), link[1] + 1.0f + (float)(lv_aim_slope(theta, now) * d), link[2] + (float)(d * cos(theta))};
    AcquireSRWLockExclusive(&aims_lock);
    int slot = 0;
    for (int i = 0; i < AIMS; i++)
        if (aims[i].step == c->x[0] || aims[i].until < aims[slot].until) slot = i;
    aims[slot].step = c->x[0], aims[slot].until = now + 4000000000LL;
    memcpy(aims[slot].at, at, sizeof at);
    ReleaseSRWLockExclusive(&aims_lock);
    lv_aim_write(c, at, when);
    return 1;
}

// the reticle step's start: it aims its throw at the 3D point behind its input +0x48 (notes/ghidra/ai-nodes-boomerang.md)
int hos_sv_boomerang_aim(Ctx *c) {
    const int64_t now = hos_now_ns();
    if (topdown_field && lv_aim_own(c, "at the throw, its own boomerang", now)) return 0;
    if (topdown_field && now > aim_until) {
        float at[3];
        int found = 0;
        AcquireSRWLockShared(&aims_lock);
        for (int i = 0; i < AIMS && !found; i++)
            if (aims[i].step == c->x[0] && now < aims[i].until) found = 1, memcpy(at, aims[i].at, sizeof at);
        ReleaseSRWLockShared(&aims_lock);
        static long again, late;
        if (found) {
            hos_log("survivors: boomerang: a throw step %#llx starts again: our aim again (%ld so far)", (unsigned long long)c->x[0], ++again);
            lv_aim_write(c, at, "again");
        } else
            hos_log("survivors: boomerang: a throw step %#llx starts with no aim of ours (%ld so far), t %.2f s", (unsigned long long)c->x[0], ++late, now * 1e-9);
        return 0;
    }
    if (!topdown_field) return 0;
    const uint64_t p = sv_plausible(c->x[0] + 0x48, 8) ? recomp_load64(c, c->x[0] + 0x48) & ~3ULL : 0;
    if (!p || !sv_plausible(p, 12)) return 0;
    const float *link = (const float *)survivors_link_pos;
    const double gx = oot_load_float(c, p) - link[0], gz = oot_load_float(c, p + 8) - link[2];
    const double d = hypot(gx, gz) > 1 ? hypot(gx, gz) : 8.0;   // the game's own throw distance
    const float at[3] = {link[0] + (float)(d * sin(aim_theta)), link[1] + 1.0f + (float)(aim_slope * d), link[2] + (float)(d * cos(aim_theta))};   // hand height: the game's own point is 8 m under Link in the top view
    aim_until = 0;
    AcquireSRWLockExclusive(&aims_lock);
    int slot = 0;
    for (int i = 0; i < AIMS; i++)
        if (aims[i].step == c->x[0] || aims[i].until < aims[slot].until) slot = i;
    aims[slot].step = c->x[0], aims[slot].until = now + 4000000000LL;
    memcpy(aims[slot].at, at, sizeof at);
    ReleaseSRWLockExclusive(&aims_lock);
    lv_aim_write(c, at, "at the throw");
    return 0;
}

// the same step each frame: its own aim again, for a step the start hook gave one
int hos_sv_boomerang_steer(Ctx *c) {
    const int64_t now = hos_now_ns();
    if (topdown_field && lv_aim_own(c, "in flight", now)) return 0;
    float at[3];
    int found = 0;
    AcquireSRWLockShared(&aims_lock);
    for (int i = 0; i < AIMS && !found; i++)
        if (aims[i].step == c->x[0] && now < aims[i].until) found = 1, memcpy(at, aims[i].at, sizeof at);
    ReleaseSRWLockShared(&aims_lock);
    if (found) lv_aim_write(c, at, "in flight");
    return 0;
}

// main+0x2ead480, the game's Shoot to Stationary (x0 the shootable): which code sets our boomerangs back to held (answers 0)
int hos_sv_shoot_held(Ctx *c) {
    const uint64_t comp = c->x[0];
    if (!sv_plausible(comp + 0x24, 4) || !(recomp_load8(c, comp + 0x20) & 1) || recomp_load32(c, comp + 0x24) != SHOOT_STATE_SHOOT) return 0;
    const uint64_t caller = c->x[30];
    for (int j = 0; j < FLYING; j++) {
        if (flying[j].kind != LAUNCH_BOOMERANG || !flying[j].actor || lv_shootable(c, flying[j].actor) != comp) continue;
        int k = 0;
        while (k < 3 && flying[j].held_n[k] && flying[j].held_by[k] != caller) k++;
        if (!flying[j].held_n[k])
            hos_log("survivors: boomerang %#llx (id %u) first set to held from %#llx after %.2f s; its shootable's owner link +0x70: %#llx %#llx",
                    (unsigned long long)flying[j].actor, flying[j].id, (unsigned long long)caller, (hos_now_ns() - flying[j].at) * 1e-9,
                    (unsigned long long)recomp_load64(c, comp + 0x70), (unsigned long long)recomp_load64(c, comp + 0x78));
        flying[j].held_by[k] = caller, flying[j].held_n[k]++;
        return 0;
    }
    return 0;
}

static int lv_boomerang_of_step(Ctx *c, uint64_t step) {   // flying[] slot of our boomerang whose AI runs this step, -1 none
    const uint64_t a = sv_plausible(step + 8, 8) ? recomp_load64(c, step + 8) : 0, b = a && sv_plausible(a + 8, 8) ? recomp_load64(c, a + 8) : 0;
    const uint64_t actor = b && sv_plausible(b + 0x1f0, 8) ? recomp_load64(c, b + 0x1f0) : 0;
    if (!actor) return -1;
    for (int j = 0; j < FLYING; j++)
        if (flying[j].kind == LAUNCH_BOOMERANG && flying[j].actor == actor) return j;
    return -1;
}

static void lv_query_yes(Ctx *c, int j, int which, uint64_t out) {
    if (!out || !sv_plausible(out, 1) || !(recomp_load8(c, out) & 1)) return;
    if (flying[j].query_n[which]++) return;
    flying[j].query_at[which] = (float)((hos_now_ns() - flying[j].at) * 1e-9);
    if (which) return;
    const uint64_t a = flying[j].actor;
    const float pos[3] = {oot_load_float(c, a + 0x31c), oot_load_float(c, a + 0x320), oot_load_float(c, a + 0x324)};
    char near_text[1024];
    survivors_actors_near_text(pos, 1.5f, near_text, sizeof near_text);
    hos_log("survivors: boomerang %#llx touches at %.2f s, %.2f m from Link (at %.1f %.1f %.1f); within 1.5 m: %s", (unsigned long long)a,
            flying[j].query_at[which], hypot(pos[0] - survivors_link_pos[0], pos[2] - survivors_link_pos[2]), pos[0], pos[1], pos[2], near_text);
}

// run a come-back query of the boomerang's AI, then read its answer for our boomerangs (answers 1: it ran)
static int lv_query_run(Ctx *c, uint64_t at, const int which[3], const int off[3]) {
    static __thread int inside;
    if (inside) return 0;
    const uint64_t step = c->x[0];
    const int j = lv_boomerang_of_step(c, step);
    const A64Fn fn = j < 0 ? 0 : a64_lookup(at);
    if (!fn) return 0;
    inside = 1;
    fn(c);
    inside = 0;
    for (int k = 0; k < 3 && which[k] >= 0; k++)
        if (sv_plausible(step + off[k], 8)) lv_query_yes(c, j, which[k], recomp_load64(c, step + off[k]) & ~3ULL);
    return 1;
}

// main+0x2ab7750 QueryPhysicsIsAnyHitEntityOptionImpulseAndOverlap: its Bool at [x0 + 0x58] & ~3
int hos_sv_boom_touch(Ctx *c) {
    static const int which[3] = {0, -1, -1}, off[3] = {0x58, 0, 0};
    return lv_query_run(c, 0x82ad7750ULL, which, off);
}

// main+0x29ccc90 QueryBoomerangIsValidAtHit: bools at [x0 + 0x20] and [x0 + 0x30] & ~3
int hos_sv_boom_hit(Ctx *c) {
    static const int which[3] = {1, 2, -1}, off[3] = {0x20, 0x30, 0};
    return lv_query_run(c, 0x829ecc90ULL, which, off);
}

// the game's AI throws a boomerang along the game camera's facing: the camera is turned to the boomerang's angle, one boomerang at a time
static int lv_throw_ready(const Launch *l, int64_t now) {
    static double cam_sign = 1;   // -1 when a camera yaw turn shows as the opposite turn of its facing
    if (thr.phase == 0) {
        thr.phase = 1, thr.at = now, thr.owner = (int64_t)(intptr_t)l;
        survivors_throw_turn = (float)(cam_sign * l->turn);
        __atomic_store_n(&survivors_throw_on, 1, __ATOMIC_RELEASE);
        return 0;
    }
    if (thr.owner != (int64_t)(intptr_t)l || thr.phase != 1) return 0;
    const double turned = lv_camera_turn(now), want = lv_wrap_deg(l->turn);
    const int there = turned != -1000 && fabs(lv_wrap_deg(turned - want)) < 10;
    if (!there && turned != -1000 && fabs(want) > 15 && fabs(want) < 165 && fabs(lv_wrap_deg(turned + want)) < 10) {
        cam_sign = -cam_sign, thr.at = now;
        survivors_throw_turn = (float)(cam_sign * l->turn);
        hos_log("survivors: boomerang: the camera turned the other way (%.0f deg for %.0f): turn sign now %.0f", turned, want, cam_sign);
        return 0;
    }
    if (!there && now - thr.at < 600000000LL) return 0;
    aim_theta = l->theta, aim_slope = lv_aim_slope(l->theta, now), aim_until = now + 1500000000LL;
    static int told;
    if (told < 12) told++, hos_log("survivors: boomerang: thrown with the camera turned %.0f deg (wanted %.0f, %s)", turned, l->turn, there ? "reached" : "NOT reached");
    thr.phase = 2, thr.at = now;
    return 1;
}

static void lv_throw_tick(int64_t now) {
    if (thr.phase == 1 && now - thr.at > 1500000000LL) thr.phase = 3, thr.at = now, __atomic_store_n(&survivors_throw_on, 0, __ATOMIC_RELEASE);
    if (thr.phase == 2 && now - thr.at > 200000000LL) thr.phase = 3, thr.at = now, __atomic_store_n(&survivors_throw_on, 0, __ATOMIC_RELEASE);
    if (thr.phase == 3) {
        const double turned = lv_camera_turn(now);
        if ((turned != -1000 && fabs(turned) < 8) || now - thr.at > 600000000LL) thr.phase = 0;
    }
}

/* the launch's actor from the census (survivors_actors.c: every slot, not only those after Link's): of its name, first seen
   at or after the launch was made, nearest the launch's place (any place for Din's Fire), not flying, not leaving and not
   another launch's. (The walk from Link's slot before missed bombs in the slots before his: those were never lit) */
// the game makes a new actor in a blown-up one's memory: an entry of that address launched before is the old actor's
static void lv_flying_drop_older(uint64_t actor, int64_t since) {
    int dropped = 0;
    AcquireSRWLockExclusive(&lv_lock);
    for (int j = 0; j < FLYING; j++)
        if (flying[j].actor == actor && flying[j].at < since) flying[j].actor = 0, dropped = 1;
    ReleaseSRWLockExclusive(&lv_lock);
    if (!dropped) return;
    lv_forget(actor);
    static int told;
    if (told < 20) told++, hos_log("survivors: weapon: %#llx is a new actor in an old launch's memory: the old entry dropped", (unsigned long long)actor);
}

static uint64_t lv_made_actor(Ctx *c, const Launch *l, int self) {
    uint64_t found[8];
    const int din = l->kind == LAUNCH_DIN;
    const int n = survivors_actors_new(actor_name[l->kind], din ? NULL : l->at, din ? 0.0f : 3.0f, l->made - 50000000LL, found, 8);
    for (int i = 0; i < n; i++) {
        char name[48];
        lv_flying_drop_older(found[i], l->made - 50000000LL);
        int taken = lv_flying_has(found[i]) || survivors_actor_leaving(found[i]);
        if (l->kind == LAUNCH_BOMB && !taken) taken = sv_actor_name(c, found[i], name) && !strcmp(name, actor_name[LAUNCH_BOMBCHU]);   // (the census matches by prefix)
        for (int k = 0; k < LAUNCH_WAIT && !taken; k++) taken = k != self && launch_wait[k].made && launch_wait[k].found == found[i];
        if (!taken) return found[i];
    }
    return 0;
}

// the game makes a new actor in a gone one's memory: an entry whose address now holds another id is the old actor's
static void lv_drop_reused(void) {
    uint64_t gone[FLYING];
    int n = 0;
    AcquireSRWLockExclusive(&lv_lock);
    for (int j = 0; j < FLYING; j++) {
        if (!flying[j].actor || !flying[j].id) continue;
        const uint32_t id = survivors_actor_id(flying[j].actor);
        if (id && id != flying[j].id) gone[n++] = flying[j].actor, flying[j].actor = 0;
    }
    ReleaseSRWLockExclusive(&lv_lock);
    AcquireSRWLockExclusive(&seen_lock);
    for (int i = 0; i < 64; i++)
        if (used[i] && used_id[i]) {
            const uint32_t id = survivors_actor_id(used[i]);
            if (id && id != used_id[i]) used[i] = 0;
        }
    ReleaseSRWLockExclusive(&seen_lock);
    static int told;
    for (int i = 0; i < n; i++) {
        lv_forget(gone[i]);
        if (told < 20) told++, hos_log("survivors: weapon: %#llx holds a new actor: its old launch entry dropped", (unsigned long long)gone[i]);
    }
}

static void lv_launch_tick(Ctx *c, int64_t now) {
    static int told[LAUNCH_KINDS], told_slot;
    lv_drop_reused();
    lv_throw_tick(now);
    for (int k = 0; k < LAUNCH_WAIT; k++) {
        Launch *l = &launch_wait[k];
        if (!l->made) continue;
        uint64_t a = l->found ? l->found : l->slot ? lv_slot_actor(c, l->slot, launch_name[l->kind]) : 0;
        if (a && survivors_actor_leaving(a)) {
            static long dropped;
            hos_log("survivors: weapon: %s %#llx was taken for a launch but is being removed: another taken (%ld so far)", launch_name[l->kind], (unsigned long long)a, ++dropped);
            a = l->found = 0;
        }
        const int weapon = l->kind == LAUNCH_BOOMERANG || l->kind == LAUNCH_SEED;
        if (!a && weapon) a = lv_take_seen(l->kind, now);
        if (a && !l->found && survivors_actor_pooled(a)) a = 0;   // (a seed of Link's own pool updating: the game's, not ours)
        if (!a) a = lv_made_actor(c, l, k);
        if (a) survivors_actors_own(a);   // (the keeper looks after it from now: its life, the caps)
        l->found = a;
        const int state = a ? lv_shoot_now(c, a) : -2;
        if (now - l->made > (l->kind == LAUNCH_BOOMERANG ? 4 * LAUNCH_READY_NS : LAUNCH_READY_NS)) {   // a boomerang waits its turn for the camera
            if (told_slot < 12 && l->slot) {
                told_slot++;
                hos_log("survivors: weapon: %s slot %llx: %llx %llx %llx %llx %llx %llx", launch_name[l->kind], (unsigned long long)l->slot,
                        (unsigned long long)recomp_load64(c, l->slot), (unsigned long long)recomp_load64(c, l->slot + 8),
                        (unsigned long long)recomp_load64(c, l->slot + 16), (unsigned long long)recomp_load64(c, l->slot + 24),
                        (unsigned long long)recomp_load64(c, l->slot + 32), (unsigned long long)recomp_load64(c, l->slot + 40));
            }
            if (l->kind == LAUNCH_BOOMERANG) hos_log("survivors: boomerang: given up after %.1f s (turn %.0f, phase %d)", (now - l->made) * 1e-9, l->turn, thr.phase);
            if (l->kind == LAUNCH_BOMB) __atomic_add_fetch(&lv_bombs_lost, 1, __ATOMIC_RELAXED), lv_bomb_tally("lost");
            __atomic_add_fetch(&lv_kind_lost[l->kind], 1, __ATOMIC_RELAXED), lv_kind_tally(l->kind, "lost");
            if (told[l->kind] < 15) told[l->kind]++, hos_log("survivors: weapon: %s not launched in 1 s (actor %#llx, shoot state %d)",
                                                             launch_name[l->kind], (unsigned long long)a, state);
            if (!a && l->kind == LAUNCH_BOMB) survivors_actors_tell(actor_name[LAUNCH_BOMB], l->at, l->made - 50000000LL);
            if (a && !lv_flying_has(a)) lv_watch(a, l->kind, now);
            l->made = 0;
            continue;
        }
        if (!a || lv_flying_has(a)) continue;
        if (l->kind == LAUNCH_NUT) {   // its AI plays the flash (XLink Chemical_Light) in state Stationary (Item_DekuNut.root.ainb)
            if (state < 0) continue;
            const uint64_t shootable = lv_shootable(c, a);
            if (shootable) {
                const uint16_t own_data = (uint16_t)(recomp_load16(c, shootable + 0x260) | 4);
                memcpy(A64_PTR(shootable + 0x260), &own_data, 2);
            }
            if (state != NUT_STATE_STATIONARY) lv_shoot_state(c, a, NUT_STATE_STATIONARY);
            lv_watch(a, l->kind, now);
            lv_flying_add(a, l->kind, 0, l->v, 0, 0, now);
            __atomic_add_fetch(&lv_kind_launched[l->kind], 1, __ATOMIC_RELAXED), lv_kind_tally(l->kind, "launched");
            if (told[l->kind] < 15) told[l->kind]++, hos_log("survivors: weapon: Item_DekuNut %#llx at %.1f %.1f %.1f: state was %d, now %d", (unsigned long long)a,
                                                             l->at[0], l->at[1], l->at[2], state, lv_shoot_now(c, a));
            l->made = 0;
            continue;
        }
        if (l->kind == LAUNCH_BOMBCHU) {   // (no shootable part: it starts once its controller takes a way)
            if (!lv_chu_steer(c, a, l->v, CHU_SPEED)) continue;
            lv_watch(a, l->kind, now);
            lv_flying_add(a, l->kind, l->range, l->v, 0, 0, now);
            __atomic_add_fetch(&lv_kind_launched[l->kind], 1, __ATOMIC_RELAXED), lv_kind_tally(l->kind, "launched");
            if (told[l->kind] < 15) told[l->kind]++, hos_log("survivors: weapon: Item_Bombchu %#llx runs at %.0f m/s, way %.2f %.2f", (unsigned long long)a,
                                                             CHU_SPEED, l->v[0], l->v[2]);
            l->made = 0;
            continue;
        }
        if (state < 0 && now - l->made < LAUNCH_READY_NS / 2) continue;
        if (l->kind == LAUNCH_BOOMERANG && !lv_throw_ready(l, now)) continue;
   /* (its shootable not made yet: the game would set its own start state over ours) */
        const int shooter = lv_set_shooter(c, a);
        const int pushed = l->kind == LAUNCH_DIN || l->kind == LAUNCH_BOOMERANG || survivors_body_velocity(c, a, l->v);
        if (!pushed && now - l->made < LAUNCH_READY_NS * 3 / 4) continue;   // no physics body yet
        // the game's boomerang AI reads the shot data through the shootable's flag 4 at +0x260 (else it reads a null pointer, 2026-12-02 crash)
        const uint64_t shootable = lv_shootable(c, a);
        if ((l->kind == LAUNCH_BOOMERANG || l->kind == LAUNCH_SEED) && shootable) {
            const uint16_t own_data = (uint16_t)(recomp_load16(c, shootable + 0x260) | 4);
            memcpy(A64_PTR(shootable + 0x260), &own_data, 2);
        }
        if (l->kind == LAUNCH_SEED && state < SHOOT_STATE_SHOOT) lv_shoot_state(c, a, SHOOT_STATE_SHOOT);   // (the seed is hidden outside Shoot: IsPrepareVisibleOff; a boomerang is read as shot by the host each frame)
        /* Din's Fire's flame: the field's effect user (elink2, user ExpandFireField) plays its asset DinFire on the action
           ShootableState = Prepare. A field we make starts in Stationary (3) and its AI puts it to Sleep (0) at about 1.3 s,
           so it never passed Prepare and showed nothing (2026-12-04 logs). */
        if (l->kind == LAUNCH_DIN && state != SHOOT_STATE_PREPARE) lv_shoot_state(c, a, SHOOT_STATE_PREPARE);
        if (l->kind == LAUNCH_SEED && shootable) {
            static int told_states;
            if (told_states < 3) {
                told_states++;
                char line[400];
                int n = snprintf(line, sizeof line, "survivors: seed: shoot state now %d; state objects' vtables (main+):", lv_shoot_now(c, a));
                for (int s = 0; s < 6 && n < (int)sizeof line - 24; s++) {
                    const uint64_t obj = recomp_load64(c, shootable + 0x38 + 8 * (uint64_t)s);
                    const uint64_t vt = obj && sv_plausible(obj, 8) ? recomp_load64(c, obj) : 0;
                    n += snprintf(line + n, sizeof line - n, " %d:%#llx", s, (unsigned long long)(vt ? vt - 0x80020000ULL : 0));
                }
                hos_log("%s", line);
            }
        }
        if (told[l->kind] < 15) hos_log("survivors: weapon: %s shooter %s", launch_name[l->kind], shooter ? "set to Link" : "NOT set");
        if (l->kind == LAUNCH_DIN) {
            static int shield_told;
            uint64_t sh[4];
            if (shield_told < 60) shield_told++, hos_log("survivors: din: cast: Weapon_Shield_Deku actors %d", survivors_actors_named(c, "Weapon_Shield_Deku", NULL, 0, sh, 4));
        }
        lv_watch(a, l->kind, now);
        lv_flying_add(a, l->kind, l->range, l->v, l->theta, l->pierce, now);
        if (l->kind == LAUNCH_BOMB) __atomic_add_fetch(&lv_bombs_launched, 1, __ATOMIC_RELAXED), lv_bomb_tally("launched");
        __atomic_add_fetch(&lv_kind_launched[l->kind], 1, __ATOMIC_RELAXED), lv_kind_tally(l->kind, "launched");
        if (told[l->kind] < 15) told[l->kind]++, hos_log("survivors: weapon: %s %#llx launched (%s) at %.1f %.1f %.1f m/s, shoot state was %d, body %s",
                                                         launch_name[l->kind], (unsigned long long)a, l->slot && a == lv_slot_actor(c, l->slot, launch_name[l->kind]) ? "from its slot" : "from Link's list",
                                                         l->v[0], l->v[1], l->v[2], state, pushed ? "pushed" : "not found");
        l->made = 0;
    }
    // the bomb's AI lights its fuse when it reads state Shoot (Item_Bomb.root.ainb), so only the read value is changed
    for (int j = 0; j < FLYING; j++) {
        if (!flying[j].actor || flying[j].kind != LAUNCH_BOMB || flying[j].back) continue;
        const uint64_t shoot = sv_plausible(flying[j].actor + 0x31c, 12) ? lv_shootable(c, flying[j].actor) : 0;
        if (!shoot || !(recomp_load8(c, shoot + 0x20) & 1)) continue;
        const int lit = now - flying[j].at > LIGHT_NS;
        const uint32_t read_as = lit ? 3 : SHOOT_STATE_SHOOT;
        memcpy(A64_PTR(shoot + 0x24), &read_as, 4);
        flying[j].back = lit;
    }
    for (int j = 0; j < FLYING; j++) {   /* (the speed again for a few frames: a body just made may not keep the first) */
        if (!flying[j].actor || flying[j].kind != LAUNCH_BOMB || now - flying[j].at > PUSH_NS) continue;
        if (sv_plausible(flying[j].actor + 0x31c, 12)) survivors_body_velocity(c, flying[j].actor, flying[j].v);
    }
    lv_shots_fly(c, now);
    lv_chus_run(c, now);
    for (int j = 0; j < FLYING; j++) {
        if (!flying[j].actor || flying[j].kind != LAUNCH_NUT || now - flying[j].at < NUT_LIFE_NS) continue;
        char name[48];
        const uint64_t a = flying[j].actor;
        const int ours = sv_plausible(a + 0x31c, 12) && sv_actor_name(c, a, name) && !strcmp(name, actor_name[LAUNCH_NUT]) && !survivors_actor_leaving(a);
        if (ours) {
            lv_shot_end(c, j);
            continue;
        }
        AcquireSRWLockExclusive(&lv_lock);
        flying[j].actor = 0;
        ReleaseSRWLockExclusive(&lv_lock);
        lv_forget(a);
    }
}

static void lv_banish(void) {   // the caller holds lv_lock
    const int u = CARD_U(menu_card[menu_sel]);
    lv_banned[u] = 1, banishes_left--;
    int pool[POOL_MAX], n = lv_pool(menu_kind, pool), k = 0;
    while (k < n) {
        int shown = 0;
        for (int i = 0; i < menu_n && !shown; i++) shown = menu_card[i] == pool[k];
        if (shown) pool[k] = pool[--n];
        else k++;
    }
    if (n) menu_card[menu_sel] = pool[lv_draw(pool, n)], lv_rarity(menu_sel);
    else {
        for (int i = menu_sel; i + 1 < menu_n; i++)
            menu_card[i] = menu_card[i + 1], menu_rarity[i] = menu_rarity[i + 1];
        if (--menu_n <= 0) menu_pick = MENU_SKIP;
        if (menu_sel >= menu_n) menu_sel = menu_n > 0 ? menu_n - 1 : 0;
    }
    hos_log("survivors: levelup: %s banished for the run (%d banishes left)", ups[u].name, banishes_left);
}

static void lv_sticks(double dt, int64_t now) {   // the caller holds lv_lock
    static struct { uint64_t d; int64_t at; } recent[64];
    const WeaponStats w0 = lv_weapon(UP_STICK), *w = &w0;
    stick_turn = fmod(stick_turn + dt * 3.0, 6.283185307);   // radians a second
    const float *link = (const float *)survivors_link_pos;
    const int dmg = (int)(w->damage * survivors_item_power() + 0.5);
    stick_n = stick_kept = w->count < MKWVK_SURV_STICKS ? w->count : MKWVK_SURV_STICKS;
    for (int i = 0; i < 3; i++) stick_link[i] = link[i];
    for (int k = 0; k < stick_n; k++) {
        const double a = stick_turn + k * 6.283185307 / stick_n;
        stick_at[k][0] = (float)(link[0] + w->size * sin(a)), stick_at[k][1] = link[1] + 1.0f, stick_at[k][2] = (float)(link[2] + w->size * cos(a));
    }
    struct { uint64_t d; int life; } hit[16];
    int n = 0;
    AcquireSRWLockShared(&sv_foe_lock);
    for (int i = 0; i < SV_FOES && n < 16; i++) {
        const SvFoe *f = &sv_foes[i];
        if (!f->d || !f->enemy || f->dead || f->life <= 0 || now - f->seen > 300000000LL) continue;
        for (int k = 0; k < stick_n; k++)
            if (hypot(f->pos[0] - stick_at[k][0], f->pos[2] - stick_at[k][2]) < 1.1) {
                hit[n].d = f->d, hit[n].life = f->life, n++;
                break;
            }
    }
    ReleaseSRWLockShared(&sv_foe_lock);
    for (int k = 0; k < n; k++) {
        int slot = -1, oldest = 0;
        for (int i = 0; i < 64 && slot < 0; i++)
            if (recent[i].d == hit[k].d) slot = i;
        if (slot >= 0 && now - recent[slot].at < (int64_t)(w->cooldown * 1e9)) continue;
        if (slot < 0) {
            for (int i = 1; i < 64; i++)
                if (recent[i].at < recent[oldest].at) oldest = i;
            slot = oldest;
        }
        recent[slot].d = hit[k].d, recent[slot].at = now;
        survivors_deal_later(hit[k].d, dmg > hit[k].life ? hit[k].life : dmg);
        static int told;
        if (told < 12) told++, hos_log("survivors: deku stick: hit for %d", dmg);
    }
}

int survivors_stick_hud(MkwVkSurvivors *f) {
    AcquireSRWLockShared(&lv_lock);
    f->stick_n = 0;
    f->stick_fire = 0;
    const float *link = (const float *)survivors_link_pos;
    float lp[2];
    const int have_link = survivors_ndc(link, 1.0, lp);
    for (int k = 0; k < stick_n; k++) {
        float p[2];
        if (survivors_stick_3d_shown(k) || !survivors_ndc(stick_at[k], 0.0, p)) continue;
        const int i = f->stick_n++;
        f->stick[i][0] = p[0], f->stick[i][1] = p[1];
        f->stick_turn[i] = have_link ? (float)atan2(-(p[1] - lp[1]), p[0] - lp[0]) : 0.0f;
    }
    ReleaseSRWLockShared(&lv_lock);
    return f->stick_n > 0;
}

int survivors_stick_places(float at[][3], int max, int *fire) {
    AcquireSRWLockShared(&lv_lock);
    int n = lv_taken[UP_STICK] ? stick_kept : 0;
    if (n > max) n = max;
    for (int k = 0; k < n; k++)
        for (int i = 0; i < 3; i++) at[k][i] = stick_at[k][i] - stick_link[i] + survivors_link_pos[i];
    *fire = 0;
    ReleaseSRWLockShared(&lv_lock);
    return n;
}

// shoot state 4 is the game's Reflected
void survivors_levelup_reflect(Ctx *c, uint64_t link) {
    if (survivors_perk(PERK_REFLECT) <= 0 || !hos_survivors_arena()) return;
    uint64_t shots[8];
    const float at[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
    const int n = survivors_actors_named(c, "Shootable_", at, 3.0f, shots, 8);
    for (int i = 0; i < n; i++) {
        const uint64_t a = shots[i];
        if (a == link || survivors_weapon_held(a) || survivors_actor_pooled(a)) continue;
        const int state = lv_shoot_now(c, a);
        if (state < 0 || state == 4) continue;
        lv_shoot_state(c, a, 4);
        char name[48];
        sv_actor_name(c, a, name);
        static int told;
        if (told < 20) told++, hos_log("survivors: reflect: %s (state %d) turned back, state now %d", name, state, lv_shoot_now(c, a));
    }
}

void survivors_levelup_tick(Ctx *c, uint64_t actor, int64_t now) {
    static int64_t last;
    static int started;
    const double dt = last && now > last ? fmin((now - last) * 1e-9, 0.1) : 0;
    last = now;
    AcquireSRWLockExclusive(&lv_lock);
    if (!topdown_field || !scfg.levelup || (survivors_hub_live && !survivors_tutorial_on())) {
        if (started) lv_reset(), started = 0, hos_log("survivors: levelup: the run's upgrades start again");
        lv_dbg_apply(0);
        survivors_held = survivors_pause_tick(c, 0, 0, now) || survivors_tutorial_holds();
        lv_apply_stats();
        ReleaseSRWLockExclusive(&lv_lock);
        return;
    }
    if (!started) started = 1, lv_reset(), lv_give_start();
    lv_dbg_apply(1);
    if (menu_open && menu_pick == MENU_SKIP) {
        hos_log("survivors: levelup: the %s cards skipped (%d skips left)", menu_kind == MKWVK_SURV_PICK_CHEST ? "chest" : "level-up", skips_left);
        menu_open = 0, menu_pick = -1;
        __atomic_sub_fetch(menu_kind == MKWVK_SURV_PICK_CHEST ? &chest_picks : &survivors_level_ups, 1, __ATOMIC_ACQ_REL);
    }
    if (menu_open && menu_pick >= 0) {
        lv_take(menu_card[menu_pick], menu_rarity[menu_pick]);
        menu_open = 0, menu_pick = -1;
        __atomic_sub_fetch(menu_kind == MKWVK_SURV_PICK_CHEST ? &chest_picks : &survivors_level_ups, 1, __ATOMIC_ACQ_REL);
    }
    const int paused = survivors_pause_tick(c, 1, menu_open, now) || survivors_end_shown();
    if (!menu_open && !paused && __atomic_load_n(&chest_picks, __ATOMIC_ACQUIRE) > 0) {   // (a chest first: it was walked to)
        menu_extra = 0;
        if (__atomic_load_n(&boss_picks, __ATOMIC_ACQUIRE) > 0) __atomic_sub_fetch(&boss_picks, 1, __ATOMIC_ACQ_REL), menu_extra = (int)survivors_perk(PERK_BOSS_CHEST);
        lv_roll(MKWVK_SURV_PICK_CHEST);
        if (!menu_open) __atomic_store_n(&chest_picks, 0, __ATOMIC_RELEASE);
    }
    if (!menu_open && !paused && __atomic_load_n(&survivors_level_ups, __ATOMIC_ACQUIRE) > 0) {
        menu_extra = 0;
        lv_roll(MKWVK_SURV_PICK_LEVEL);
        if (!menu_open) __atomic_store_n(&survivors_level_ups, 0, __ATOMIC_RELEASE);
    }
    lv_apply_stats();
    const int hold = menu_open || paused || survivors_tutorial_holds();
    survivors_held = hold;
    const int stage_hold = lv_stage_hold(c);
    if (hos_survivors_arena() && !hold && !stage_hold && !survivors_editor_editing()) {
        for (int u = 0; u < UP_N; u++) {
            if (!ups[u].weapon || !lv_taken[u] || u == UP_STICK) continue;
            const double period = lv_weapon(u).cooldown * lv_cooldown_scale() *
                                  fmax(0.25, 1 - survivors_perk(PERK_ITEM_COOLDOWN) - lv_perk(lv_perk_of(u, 0, 0, 1)));
            /* a stat card or Quick Hands changed the cooldown: the wait left keeps its part of the whole (the HUD's pie) */
            if (lv_cd[u] > 0 && period != lv_cd[u]) lv_next[u] *= period / lv_cd[u], lv_whole[u] *= period / lv_cd[u];
            lv_cd[u] = period;
            lv_next[u] -= dt;
            if (lv_next[u] > 0) continue;
            if (u >= UP_HAMMER) {
                WeaponStats r = lv_weapon(u);
                r.count += (int)lv_perk(lv_perk_of(u, 1, 0, 0)) + lv_extra[u];
                r.size *= 1 + lv_perk(lv_perk_of(u, 0, 1, 0));
                const double shot = u == UP_HOOKSHOT || u == UP_BOW ? 1 + survivors_perk(PERK_SHOT_DAMAGE) : 1;
                if (u == UP_BOW) survivors_bow_elements(0.40 * lv_amt[UP_FIRE], fmin(0.75, 0.20 * lv_amt[UP_ICE]));
                const int used = survivors_relic_use(u - UP_HAMMER, r.damage * survivors_item_power() * shot, r.size, r.count, r.seconds);
                if (u == UP_NUTS && used && !lv_capped(LAUNCH_NUT)) {
                    const float at[3] = {survivors_link_pos[0], survivors_link_pos[1] + 1.0f, survivors_link_pos[2]}, still[3] = {0, 0, 0};
                    lv_queue(LAUNCH_NUT, at, still, 0);
                }
                lv_next[u] = used ? period : 0, lv_whole[u] = period;
                continue;
            }
            lv_next[u] = lv_whole[u] = period;
            lv_fire(u);
        }
    }
    survivors_relics_tick(dt, hold || stage_hold, now);
    survivors_relics_fx(c, actor);
    survivors_relics_slow(c, hold || stage_hold, now);
    stick_n = 0;
    if (hos_survivors_arena() && !hold && !stage_hold && lv_taken[UP_STICK]) lv_sticks(dt, now);
    if (stage_hold) launch_n = 0;
    Launch q[LAUNCH_QUEUE];
    const int nq = launch_n;
    memcpy(q, launch_q, sizeof q);
    launch_n = 0;
    ReleaseSRWLockExclusive(&lv_lock);
    if (stage_hold) lv_clear_shots(c);
    if (!slot_base) slot_base = hos_region_alloc(SLOT_SIZE * SLOTS, 0x10000);
    for (int i = 0; i < nq; i++) {
        q[i].slot = slot_base ? slot_base + SLOT_SIZE * (uint64_t)(slot_next++ % SLOTS) : 0;
        if (q[i].slot) memset(A64_PTR(q[i].slot), 0, SLOT_SIZE);
        const float size = q[i].kind == LAUNCH_DIN && !survivors_din_full ? DIN_FIRST_SIZE : 1.0f;
        const int ok = survivors_create_from(c, launch_name[q[i].kind], q[i].at, size, actor, 0);   /* (a handle slot leaves the actor unstarted: 2026-12-01) */
        static int told[LAUNCH_KINDS];
        if (told[q[i].kind] < 15) told[q[i].kind]++, hos_log("survivors: weapon: %s at %.1f %.1f %.1f, size %.2f: %s", launch_name[q[i].kind], q[i].at[0], q[i].at[1], q[i].at[2],
                                       size, ok ? "made" : "not made");
        if (!ok) continue;
        for (int k = 0; k < LAUNCH_WAIT; k++)
            if (!launch_wait[k].made) {
                launch_wait[k] = q[i], launch_wait[k].made = now;
                break;
            }
    }
    lv_launch_tick(c, now);
    lv_watch_tick(c, now);
    din_fx_tick(c, now);
}

int survivors_weapon_held(uint64_t actor) {
    int held = 0;
    AcquireSRWLockShared(&lv_lock);
    for (int j = 0; j < FLYING && !held; j++) held = flying[j].actor == actor;
    for (int k = 0; k < LAUNCH_WAIT && !held; k++) held = launch_wait[k].made && launch_wait[k].found == actor;
    ReleaseSRWLockShared(&lv_lock);
    return held;
}

void survivors_levelup_chest(int boss) {
    if (boss) __atomic_add_fetch(&boss_picks, 1, __ATOMIC_ACQ_REL);
    __atomic_add_fetch(&chest_picks, 1, __ATOMIC_ACQ_REL);
}

double survivors_item_power(void) { return (1 + 0.15 * lv_amt[UP_POWER]) * (1 + survivors_perk(PERK_ITEM_DAMAGE)); }

void survivors_levelup_pad(uint64_t *buttons, int32_t stick[4]) {
    static uint64_t was;
    static int rs_was;
    const uint64_t b = *buttons, fresh = b & ~was;
    was = b;
    const int rs = stick[0] > 20000 ? 1 : stick[0] < -20000 ? -1 : 0, rs_fresh = rs != rs_was ? rs : 0;
    rs_was = rs;
    AcquireSRWLockExclusive(&lv_lock);
    const int open = menu_open && menu_pick < 0;
    if (open && hos_now_ns() - menu_at > 400000000LL && menu_n > 0) {
        if ((fresh >> PAD_LEFT & 1) || (fresh >> PAD_UP & 1) || rs_fresh < 0) menu_sel = (menu_sel + menu_n - 1) % menu_n;
        if ((fresh >> PAD_RIGHT & 1) || (fresh >> PAD_DOWN & 1) || rs_fresh > 0) menu_sel = (menu_sel + 1) % menu_n;
        if (fresh >> PAD_A & 1) menu_pick = menu_sel;
        else if ((fresh >> PAD_Y & 1) && skips_left > 0) skips_left--, menu_pick = MENU_SKIP;
        else if ((fresh >> PAD_X & 1) && rerolls_left > 0) {
            rerolls_left--;
            lv_roll(menu_kind);
            hos_log("survivors: levelup: rerolled (%d rerolls left)", rerolls_left);
        } else if ((fresh >> PAD_B & 1) && banishes_left > 0) lv_banish();
    }
    ReleaseSRWLockExclusive(&lv_lock);
    if (!open) return;
    *buttons &= ~(1ULL << PAD_A | 1ULL << PAD_B | 1ULL << PAD_X | 1ULL << PAD_Y | 1ULL << PAD_LEFT | 1ULL << PAD_UP | 1ULL << PAD_RIGHT | 1ULL << PAD_DOWN);
    stick[0] = stick[1] = stick[2] = stick[3] = 0;
}

int survivors_levelup_hud(MkwVkSurvivors *f, int64_t now) {
    AcquireSRWLockShared(&lv_lock);
    if (menu_open) {
        f->lv_open = 1, f->lv_n = menu_n, f->lv_sel = menu_sel, f->lv_kind = menu_kind;
        f->lv_more = __atomic_load_n(&survivors_level_ups, __ATOMIC_ACQUIRE) + __atomic_load_n(&chest_picks, __ATOMIC_ACQUIRE) - 1;
        f->lv_t = (float)((now - menu_at) * 1e-9);
        f->lv_rerolls = rerolls_left, f->lv_skips = skips_left, f->lv_banishes = banishes_left;
        for (int i = 0; i < menu_n; i++) {
            const int card = menu_card[i];
            f->lv_card[i].icon = ups[CARD_U(card)].icon, f->lv_card[i].level = 0;
            f->lv_card[i].rarity = menu_rarity[i];
            lv_card_name(card, f->lv_card[i].name, sizeof f->lv_card[i].name);
            lv_card_text(card, menu_rarity[i], f->lv_card[i].text, sizeof f->lv_card[i].text);
        }
    }
    for (int u = 0; u < UP_N && f->inv_n < MKWVK_SURV_INV; u++)
        if (lv_taken[u]) {
            int taken = ups[u].weapon ? 0 : lv_taken[u];
            for (int ws = 0; ws < WS_N && ups[u].weapon; ws++) taken += lv_ws_n[u][ws];
            if (u == UP_BOMBS) taken = lv_weapon(u).count;
            f->inv[f->inv_n].icon = ups[u].icon, f->inv[f->inv_n].level = taken;
            f->inv_wait[f->inv_n] = ups[u].weapon && u != UP_STICK && lv_whole[u] > 0 ? (float)fmax(0, fmin(1, lv_next[u] / lv_whole[u])) : 0;
            f->inv_n++;
        }
    if (survivors_perk(PERK_SPIN) > 0 && f->inv_n < MKWVK_SURV_INV) {
        f->inv[f->inv_n].icon = MKWVK_SVI_SPIN_BLADE, f->inv[f->inv_n].level = 0;
        f->inv_wait[f->inv_n] = (float)survivors_spin_wait(now);
        f->inv_n++;
    }
    ReleaseSRWLockShared(&lv_lock);
    return f->lv_open || f->inv_n;
}

int survivors_levelup_menu(void) { return menu_open; }
int survivors_levelup_held(void) {
    int n = 0;
    AcquireSRWLockShared(&lv_lock);
    for (int u = 0; u < UP_N; u++) n += lv_taken[u] > 0;
    ReleaseSRWLockShared(&lv_lock);
    n += survivors_perk(PERK_SPIN) > 0;
    return n < MKWVK_SURV_INV ? n : MKWVK_SURV_INV;
}

static void lv_num(char *out, size_t size, double v, int decimals) {
    snprintf(out, size, "%.*f", decimals, v);
    char *dot = strchr(out, '.');
    if (!dot) return;
    char *end = out + strlen(out) - 1;
    while (end > dot && *end == '0') *end-- = 0;
    if (end == dot) *end = 0;
}

static void lv_stat(MkwVkSurvivors *f, const char *name, double value, double base, const char *unit, int decimals, int lower) {
    if (f->pause_stat_n >= MKWVK_SURV_STATS) return;
    const double step = pow(10, -decimals) * 0.5;
    const int boosted = lower ? value < base - step : value > base + step;
    char v[16], d[16];
    lv_num(v, sizeof v, value, decimals);
    lv_num(d, sizeof d, fabs(value - base), decimals);
    const int i = f->pause_stat_n++;
    snprintf(f->pause_stat[i].name, sizeof f->pause_stat[i].name, "%s", name);
    if (boosted) snprintf(f->pause_stat[i].value, sizeof f->pause_stat[i].value, "%s%s (%c%s%s)", v, unit, value < base ? '-' : '+', d, unit);
    else snprintf(f->pause_stat[i].value, sizeof f->pause_stat[i].value, "%s%s", v, unit);
    f->pause_stat[i].boosted = boosted;
}

static void lv_tip_line(MkwVkSurvivors *f, const char *fmt, ...) {
    const size_t at = strlen(f->pause_tip);
    if (at + 2 >= sizeof f->pause_tip) return;
    if (at) f->pause_tip[at] = '\n', f->pause_tip[at + 1] = 0;
    const size_t from = strlen(f->pause_tip);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(f->pause_tip + from, sizeof f->pause_tip - from, fmt, ap);
    va_end(ap);
}

static void lv_tip_weapon(MkwVkSurvivors *f, int u) {
    WeaponStats w = lv_weapon(u);
    w.count += (int)lv_perk(lv_perk_of(u, 1, 0, 0)) + lv_extra[u];
    w.size *= 1 + lv_perk(lv_perk_of(u, 0, 1, 0));
    char n[16];
    if (u != UP_STICK) {
        lv_num(n, sizeof n, w.cooldown * lv_cooldown_scale() * fmax(0.25, 1 - survivors_perk(PERK_ITEM_COOLDOWN) - lv_perk(lv_perk_of(u, 0, 0, 1))), 2);
        lv_tip_line(f, "Every %s s", n);
    }
    if (u == UP_BOMBS || u == UP_DIN || u == UP_BOMBCHU) {
        const double more = survivors_item_power() * (1 + survivors_perk(PERK_BLAST_DAMAGE)) * survivors_blast_cards() - 1;
        if (more > 0.005) lv_tip_line(f, "Blast damage: the game's own, +%.0f%%", more * 100);
        else lv_tip_line(f, "Blast damage: the game's own");
    } else if (u != UP_NAYRU) {
        const int shot = u == UP_BOOMERANG || u == UP_SLINGSHOT || u == UP_HOOKSHOT || u == UP_BOW;
        lv_tip_line(f, "Damage %d", (int)(w.damage * survivors_item_power() * (shot ? 1 + survivors_perk(PERK_SHOT_DAMAGE) : 1) + 0.5));
    }
    static const char *const counts[UP_N] = {[UP_BOMBS] = "Bombs", [UP_BOOMERANG] = "Boomerangs", [UP_SLINGSHOT] = "Seeds", [UP_STICK] = "Sticks",
                                             [UP_BOMBCHU] = "Bombchus", [UP_ARROWS] = "Arrows", [UP_HOOKSHOT] = "Chains", [UP_BOW] = "Arrows"};
    static const char *const sizes[UP_N] = {[UP_BOMBS] = "Blast", [UP_BOOMERANG] = "Throw", [UP_SLINGSHOT] = "Range", [UP_DIN] = "Ring",
                                            [UP_STICK] = "Circle", [UP_BOMBCHU] = "Range", [UP_HAMMER] = "Reach", [UP_NUTS] = "Reach",
                                            [UP_ARROWS] = "Range", [UP_HOOKSHOT] = "Reach", [UP_BOW] = "Range"};
    if (counts[u]) lv_tip_line(f, "%s: %d", counts[u], w.count);
    if (u == UP_NAYRU) {
        lv_num(n, sizeof n, w.count / 4.0, 2);
        lv_tip_line(f, "Shield: %s hearts", n);
    }
    if (sizes[u]) {
        lv_num(n, sizeof n, w.size, 1);
        lv_tip_line(f, "%s: %s m", sizes[u], n);
    }
    if (u == UP_BOOMERANG && w.pierce) lv_tip_line(f, "Cuts %d enemies a lap", w.pierce);
    if (w.seconds > 0) {
        lv_num(n, sizeof n, w.seconds, 1);
        lv_tip_line(f, "%s: %s s", u == UP_NUTS ? "Stun" : "Lasts", n);
    }
}

void survivors_levelup_pause(MkwVkSurvivors *f, int pick, int max_life) {
    const SurvivorsCfg *b = survivors_cfg_base();
    f->pause_stat_n = 0, f->pause_tip_name[0] = 0, f->pause_tip[0] = 0;
    AcquireSRWLockShared(&lv_lock);
    const double power = survivors_item_power();
    lv_stat(f, "Sword damage", scfg.swing_damage, b->swing_damage, "", 0, 0);
    lv_stat(f, "Attack speed", scfg.attack_ms > 0 ? 100.0 * b->attack_ms / scfg.attack_ms : 100, 100, "%", 0, 0);
    lv_stat(f, "Sword reach", b->swing_scale > 0 ? 100 * scfg.swing_scale / b->swing_scale : 100, 100, "%", 0, 0);
    lv_stat(f, "Move speed", 100 * (1 + survivors_perk(PERK_MOVE_SPEED)), 100, "%", 0, 0);
    lv_stat(f, "Item damage", 100 * power, 100, "%", 0, 0);
    lv_stat(f, "Area damage", 100 * power * (1 + survivors_perk(PERK_BLAST_DAMAGE)) * survivors_blast_cards(), 100, "%", 0, 0);
    lv_stat(f, "Shot damage", 100 * power * (1 + survivors_perk(PERK_SHOT_DAMAGE)), 100, "%", 0, 0);
    lv_stat(f, "Item cooldown", 100 * lv_cooldown_scale() * fmax(0.25, 1 - survivors_perk(PERK_ITEM_COOLDOWN)), 100, "%", 0, 1);
    lv_stat(f, "Pickup range", scfg.pickup_range, b->pickup_range, " m", 1, 0);
    const double more_hearts = (survivors_perk(PERK_MAX_LIFE) + 4 * lv_taken[UP_HEART]) / 4;
    if (max_life > 0) lv_stat(f, "Max hearts", max_life / 4.0, max_life / 4.0 - more_hearts, "", 2, 0);
    else lv_stat(f, "Max hearts bonus", more_hearts, 0, "", 2, 0);
    lv_stat(f, "Crit chance", 100 * survivors_perk(PERK_CRIT_CHANCE), 0, "%", 0, 0);
    lv_stat(f, "Execute damage", 100 * (1 + survivors_perk(PERK_EXECUTE)), 100, "%", 0, 0);
    lv_stat(f, "Boss damage", 100 * (1 + survivors_perk(PERK_BOSS_DAMAGE)), 100, "%", 0, 0);
    lv_stat(f, "Stun chance", 100 * survivors_perk(PERK_STUN), 0, "%", 0, 0);
    lv_stat(f, "Hit protection", survivors_perk(PERK_HIT_PROTECT), 0, " s", 2, 0);
    lv_stat(f, "Rolls", 1 + survivors_perk(PERK_ROLL_CHARGES), 1, "", 0, 0);
    lv_stat(f, "Roll cooldown", 100 * (1 - fmin(0.6, survivors_perk(PERK_ROLL_COOLDOWN))), 100, "%", 0, 1);
    lv_stat(f, "Roll speed", 100 * (1 + survivors_perk(PERK_ROLL_SPEED)), 100, "%", 0, 0);
    lv_stat(f, "Token drops", 100 * (1 + survivors_perk(PERK_TOKEN_DROPS)), 100, "%", 0, 0);
    if (survivors_perk(PERK_SPIN) > 0) {
        lv_stat(f, "Spin damage", (int)(scfg.swing_damage * (1 + survivors_perk(PERK_SPIN_DAMAGE)) + 0.5), b->swing_damage, "", 0, 0);
        lv_stat(f, "Spin cooldown", 100 * (1 - fmin(0.6, survivors_perk(PERK_SPIN_COOLDOWN))), 100, "%", 0, 1);
    }
    if (survivors_perk(PERK_ROLL_ATTACK) > 0) {
        lv_stat(f, "Roll attack damage", (int)(scfg.swing_damage * 0.5 * (1 + survivors_perk(PERK_ROLL_DAMAGE)) + 0.5), (int)(b->swing_damage * 0.5 + 0.5), "", 0, 0);
        lv_stat(f, "Roll knockback", 4.0 * survivors_perk(PERK_ROLL_KNOCKBACK), 0, " m/s", 1, 0);
    }
    int cards = 0;
    for (int u = 0; u < UP_N; u++) cards += lv_taken[u] > 0;
    if (pick == cards && survivors_perk(PERK_SPIN) > 0) {
        snprintf(f->pause_tip_name, sizeof f->pause_tip_name, "Spin Attack");
        lv_tip_line(f, "The sword spins all the way round every %.1f s.", survivors_spin_every());
        lv_tip_line(f, "Damage %d to each enemy within %.1f m.", (int)(scfg.swing_damage * (1 + survivors_perk(PERK_SPIN_DAMAGE)) + 0.5),
                    scfg.swing_range * 1.3);
    }
    for (int u = 0, k = 0; u < UP_N && pick >= 0; u++) {
        if (!lv_taken[u] || k++ != pick) continue;
        snprintf(f->pause_tip_name, sizeof f->pause_tip_name, "%s", ups[u].name);
        if (ups[u].weapon) {
            lv_tip_weapon(f, u);
        } else if (ups[u].fmt) {
            char num[16];
            lv_num(num, sizeof num, ups[u].step * lv_amt[u], 2);
            char line[256];
            size_t at = 0;
            for (const char *p = ups[u].fmt; *p && at + 1 < sizeof line; p++)
                if (*p == '#')
                    for (const char *q = num; *q && at + 1 < sizeof line; q++) line[at++] = *q;
                else line[at++] = *p;
            line[at] = 0;
            lv_tip_line(f, "In all: %s", line);
        }
        break;
    }
    ReleaseSRWLockShared(&lv_lock);
}
