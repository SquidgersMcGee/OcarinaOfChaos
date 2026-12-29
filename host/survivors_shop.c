#include "survivors.h"
#include "../gpu/vk/survivors_select.h"

enum { PAD_A = 0, PAD_B = 1, PAD_X = 2, PAD_Y = 3, PAD_LEFT = 12, PAD_UP = 13, PAD_RIGHT = 14, PAD_DOWN = 15 };   // Matches the B_ enum in nn_hid.c
enum { M_FOREST, M_FIRE, M_WATER, M_SHADOW, M_SPIRIT, M_LIGHT, SKULL, SHOPS };   // survivors_progress.h medallions[] order, then the token shop
#define SHOP_REACH 1.8   // metres from the shopkeeper's spot
#define SHOP_SLOT(m, i) (16 + (m) * 8 + (i))   // upgrades[] index of a sage's card
#define TOKEN_SLOT(i) (64 + (i))   // upgrades[] index of a token card
#define SHOP_PAGE MKWVK_SURV_CARDS
#define SHOP_CARDS 20

typedef struct {
    const char *name, *text;
    int icon, max;   // max: ranks to buy, 0 no limit
    struct { int perk; double each; } fx[2];   // each: added per rank bought (survivors.h PERK_*); each 0: unused
    int needs;   // a PERK_* bought first (the card shows only then); 0 none
    int age;   // SV_AGE_*: which Link sees the card
    int price;   // medallions or tokens: rank n costs n * price (docs/survivors-shop-costs.md)
} ShopUp;

typedef struct {
    const char *sage, *medallion, *level;   // level: the survivors_levels id whose win puts the sage in the room; NULL the Gold Skulltula
    float at[2];   // x, z: make_chamber.py PEOPLE times CHAMBER_SCALE (3)
    ShopUp up[SHOP_CARDS];
} Shop;

static const Shop shops[SHOPS] = {
    [M_FOREST] = {"Saria", "Forest", "lostwoods", {12.762f, -7.347f},
                  {{"Extra Seed", "+1 slingshot seed each shot a rank.", MKWVK_SVI_BULLET_BAG, 3, {{PERK_SEED_COUNT, 1}}, .price = 3},
                   {"Extra Boomerang", "+1 boomerang each throw, and 15% farther, a rank.", MKWVK_SVI_BOOMERANG, 3,
                    {{PERK_BOOMERANG_COUNT, 1}, {PERK_BOOMERANG_RANGE, 0.15}}, .price = 3},
                   {"Shot Damage", "+15% boomerang and slingshot damage a rank.", MKWVK_SVI_DEKU_SEED, 0, {{PERK_SHOT_DAMAGE, 0.15}}, .price = 1},
                   {"Stun", "+10% chance a rank that a hit stops the enemy for 1 s.", MKWVK_SVI_OCARINA, 3, {{PERK_STUN, 0.10}}, .price = 1},
                   {"Deku Stick", "A new weapon in the cards: burning sticks that circle Link.", MKWVK_SVI_DEKU_STICK, 1, {{PERK_DEKU_STICK, 1}}, .price = 3}}},
    [M_FIRE] = {"Darunia", "Fire", "deathmountain", {13.074f, 7.476f},
                {{"Extra Bomb", "+1 bomb each throw a rank.", MKWVK_SVI_BOMB_BAG, 3, {{PERK_BOMB_COUNT, 1}}, .price = 3},
                 {"Blast Damage", "+15% bomb and Din's Fire damage a rank.", MKWVK_SVI_BOMB, 0, {{PERK_BLAST_DAMAGE, 0.15}}, .price = 1},
                 {"Blast Cooldown", "Bombs and Din's Fire come back 8% sooner a rank.", MKWVK_SVI_DIN, 3,
                  {{PERK_BOMB_COOLDOWN, 0.08}, {PERK_DIN_COOLDOWN, 0.08}}, .price = 5},
                 {"Megaton Hammer", "A new weapon in the cards: a hammer blow that hurts every enemy near Link.", MKWVK_SVI_HAMMER, 1,
                  {{PERK_HAMMER, 1}}, 0, SV_AGE_ADULT, .price = 3},
                 {"Bombchus", "A new weapon in the cards: bombs that run at the nearest enemy.", MKWVK_SVI_BOMBCHU, 1, {{PERK_BOMBCHU, 1}}, .price = 3}}},
    [M_WATER] = {"Ruto", "Water", "zorasdomain", {-0.036f, 14.823f},
                 {{"Hit Protection", "After a hit, no hit takes life for 0.5 s more a rank.", MKWVK_SVI_HEART, 3, {{PERK_HIT_PROTECT, 0.5}}, .price = 3},
                  {"Revive", "A bottled fairy at the start of each run: it brings Link back once.", MKWVK_SVI_FAIRY, 1, {{PERK_REVIVE, 1}}, .price = 6},
                  {"Emergency Heal", "Once a run, when Link is under a quarter of his hearts, +1 heart a rank.", MKWVK_SVI_RED_POTION, 3,
                   {{PERK_HEAL, 4}}, .price = 1},
                  {"Nayru's Love", "A new weapon in the cards: a shield of light that takes some of the damage.", MKWVK_SVI_NAYRU, 1,
                   {{PERK_NAYRU, 1}}, .price = 3},
                  {"Escape", "Once a run, when Link is low on hearts, he is taken away from the enemies.", MKWVK_SVI_FARORE, 1,
                   {{PERK_ESCAPE, 1}}, .price = 4}}},
    [M_SHADOW] = {"Impa", "Shadow", "well", {-12.93f, -7.365f},
                  {{"Critical Hits", "+5% chance of double damage a rank.", MKWVK_SVI_LENS, 3, {{PERK_CRIT_CHANCE, 0.05}}, .price = 1},
                   {"Executioner", "+25% damage a rank to enemies under 30% life.", MKWVK_SVI_DAMAGE, 0, {{PERK_EXECUTE, 0.25}}, .price = 1},
                   {"Freeze", "Once a minute every enemy stops, for 1 s a rank.", MKWVK_SVI_ICE_ARROW, 3, {{PERK_FREEZE, 1}}, .price = 1},
                   {"Roll Attack", "Unlocks: the roll hurts enemies.", MKWVK_SVI_IRON_BOOTS, 1,
                    {{PERK_ROLL_ATTACK, 1}}, .price = 3},
                   {"Deku Nuts", "A new weapon in the cards: a flash that stuns every enemy near Link.", MKWVK_SVI_DEKU_NUT, 1,
                    {{PERK_NUTS, 1}}, .price = 3}}},
    [M_SPIRIT] = {"Nabooru", "Spirit", "colossus", {-12.39f, 6.636f},
                  {{"Extra Chest", "+1 weapon chest at the start a rank.", MKWVK_SVI_SMALL_KEY, 3, {{PERK_START_CHESTS, 1}}, .price = 3},
                   {"Extra Choice", "+1 card to choose from a rank.", MKWVK_SVI_MAP, 3, {{PERK_CARD_CHOICES, 1}}, .price = 3},
                   {"Boss Chest", "A boss's chest offers +1 card a rank.", MKWVK_SVI_BOSS_KEY, 2, {{PERK_BOSS_CHEST, 1}}, .price = 2},
                   {"Reflect", "Enemy shots that come near Link are turned back.", MKWVK_SVI_MIRROR, 1, {{PERK_REFLECT, 1}}, .price = 3},
                   {"Boss Damage", "+15% damage to bosses a rank.", MKWVK_SVI_REACH, 0, {{PERK_BOSS_DAMAGE, 0.15}}, .price = 1}}},
    [M_LIGHT] = {"Rauru", "Light", "hyrulefield", {-0.171f, -14.451f},
                 {{"Item Cooldown", "All items come back 5% sooner a rank.", MKWVK_SVI_DOUBLE_MAGIC, 3, {{PERK_ITEM_COOLDOWN, 0.05}}, .price = 6},
                  {"Head Start", "Start with 2 random level-up upgrades a rank.", MKWVK_SVI_BEAN, 3, {{PERK_START_BUFFS, 2}}, .price = 4},
                  {"Armed Start", "+1 weapon at the start a rank.", MKWVK_SVI_CLAIM_CHECK, 3, {{PERK_START_WEAPONS, 1}}, .price = 3},
                  {"Spin Attack", "Unlocks: the sword spins all the way round every few seconds.",
                   MKWVK_SVI_SPIN_BLADE, 1, {{PERK_SPIN, 1}}, .price = 3},
                  {"Light Arrows", "A new weapon in the cards: arrows of light that cut through a line of enemies.", MKWVK_SVI_LIGHT_ARROW, 1,
                   {{PERK_LIGHT_ARROWS, 1}}, 0, SV_AGE_ADULT, .price = 3}}},
    [SKULL] = {"Gold Skulltula", "Gold Skulltula", NULL, {11.0f, 0.0f},
               {{"Attack Speed", "The sword swings 8% faster a rank.", MKWVK_SVI_SPEED, 5, {{PERK_SWORD_SPEED, 0.08}}, .price = 1},
                {"Attack Damage", "+10% sword damage a rank.", MKWVK_SVI_DAMAGE, 5, {{PERK_SWORD_DAMAGE, 0.10}}, .price = 1},
                {"Attack Range", "+8% sword reach a rank.", MKWVK_SVI_REACH, 5, {{PERK_SWORD_REACH, 0.08}}, .price = 2},
                {"Item Damage", "+10% damage for every item a rank.", MKWVK_SVI_GAUNTLETS, 5, {{PERK_ITEM_DAMAGE, 0.10}}, .price = 2},
                {"Pickup Range", "+20% pickup range a rank.", MKWVK_SVI_MAGNET, 3, {{PERK_PICKUP_RANGE, 0.20}}, .price = 1},
                {"Max Hearts", "+1 heart a rank.", MKWVK_SVI_HEART, 8, {{PERK_MAX_LIFE, 4}}, .price = 1},
                {"Move Speed", "Link walks 5% faster a rank.", MKWVK_SVI_BUNNY, 3, {{PERK_MOVE_SPEED, 0.05}}, .price = 3},
                {"Token Drops", "+25% tokens dropped a rank.", MKWVK_SVI_TOKEN, 3, {{PERK_TOKEN_DROPS, 0.25}}, .price = 3},
                {"Reroll", "+1 new set of cards a run, a rank (X on the cards).", MKWVK_SVI_OCARINA, 3, {{PERK_REROLLS, 1}}, .price = 3},
                {"Skip", "+1 card choice skipped a run, a rank (Y on the cards).", MKWVK_SVI_BOTTLE, 3, {{PERK_SKIPS, 1}}, .price = 1},
                {"Banish", "+1 card taken out of the run, a rank (B on the cards).", MKWVK_SVI_POE, 3, {{PERK_BANISHES, 1}}, .price = 1},
                {"Roll Cooldown", "A roll comes back 15% sooner a rank.", MKWVK_SVI_GREEN_POTION, 3, {{PERK_ROLL_COOLDOWN, 0.15}}, .price = 5},
                {"Roll Charges", "+1 roll before the wait, a rank.", MKWVK_SVI_GORON_MASK, 2, {{PERK_ROLL_CHARGES, 1}}, .price = 3},
                {"Roll Speed", "Link rolls 10% faster a rank.", MKWVK_SVI_HOVER_BOOTS, 3, {{PERK_ROLL_SPEED, 0.10}}, .price = 1},
                {"Spin Cooldown", "The spin attack comes 12% sooner a rank.", MKWVK_SVI_FAIRY_MAGIC, 3, {{PERK_SPIN_COOLDOWN, 0.12}}, PERK_SPIN, .price = 4},
                {"Spin Damage", "+25% spin attack damage a rank.", MKWVK_SVI_SCYTHE, 3, {{PERK_SPIN_DAMAGE, 0.25}}, PERK_SPIN, .price = 1},
                {"Roll Damage", "+25% roll attack damage a rank.", MKWVK_SVI_BOULDER, 3, {{PERK_ROLL_DAMAGE, 0.25}}, PERK_ROLL_ATTACK, .price = 1},
                {"Roll Knockback", "The roll pushes enemies back, harder each rank.", MKWVK_SVI_GORON_BRACELET, 3,
                 {{PERK_ROLL_KNOCKBACK, 1}}, PERK_ROLL_ATTACK, .price = 1}}},
};

static int shop_slot(int s, int i) { return s == SKULL ? TOKEN_SLOT(i) : SHOP_SLOT(s, i); }
static int *shop_purse(int s) { return s == SKULL ? &survivors_progress()->tokens : &survivors_progress()->medallions[s]; }
static int shop_who(void) {
    const int who = survivors_character();
    return who >= 0 && who < SURVIVORS_CHARACTERS ? who : 0;
}
static int *shop_ranks(void) { return survivors_progress()->upgrades[shop_who()]; }
static int shop_price(int s, int i, int rank) { return (rank + 1) * shops[s].up[i].price; }   // from rank to rank + 1
static int shop_spent(int s, int i, int rank) { return rank * (rank + 1) / 2 * shops[s].up[i].price; }

static int shop_spent_by(int who, int s) {   // what character who paid from shop s's purse (the token purse: every token shop)
    int sum = 0;
    for (int t = 0; t < SHOPS; t++) {
        if (t == SKULL ? s != SKULL : t != s) continue;
        for (int i = 0; i < SHOP_CARDS && shops[t].up[i].name; i++) sum += shop_spent(t, i, survivors_progress()->upgrades[who][shop_slot(t, i)]);
    }
    return sum;
}

static int shop_held(int s) {   // each character spends from all that was earned: the stored purse less only its own spending
    int held = *shop_purse(s);
    for (int c = 0; c < SURVIVORS_CHARACTERS; c++)
        if (c != shop_who()) held += shop_spent_by(c, s);
    return held;
}

int survivors_purse_held(int m) { return shop_held(m < 0 || m >= SURVIVORS_MEDALLIONS ? SKULL : m); }

static const struct { int s, i; const char *name, *text; int icon; } adult_cards[] = {
    {M_FOREST, 0, "Extra Arrow", "+1 bow arrow each shot a rank.", MKWVK_SVI_QUIVER},
    {M_FOREST, 1, "Longshot", "+1 hookshot chain each shot, and 15% farther, a rank.", MKWVK_SVI_LONGSHOT},
    {M_FOREST, 2, "Shot Damage", "+15% hookshot and bow damage a rank.", MKWVK_SVI_ARROW},
    {M_FOREST, 4, "Fire Arrows", "Fire Arrows in the cards: the bow's arrows set enemies on fire.", MKWVK_SVI_FIRE_ARROW},
};

static ShopUp shop_card(int s, int i) {   // the card as this character sees it
    ShopUp c = shops[s].up[i];
    if (survivors_adult())
        for (size_t k = 0; k < sizeof adult_cards / sizeof adult_cards[0]; k++)
            if (adult_cards[k].s == s && adult_cards[k].i == i) c.name = adult_cards[k].name, c.text = adult_cards[k].text, c.icon = adult_cards[k].icon;
    return c;
}

static int shop_rank(int s, int i) {
    const int rank = shop_ranks()[shop_slot(s, i)];
    return scfg.unlock_all && shops[s].up[i].max == 1 && rank < 1 ? 1 : rank;
}

double survivors_perk(int perk) {
    double sum = survivors_run_perk(perk);
    for (int s = 0; s < SHOPS; s++)
        for (int i = 0; i < SHOP_CARDS && shops[s].up[i].name; i++)
            for (int k = 0; k < 2; k++)
                if (shops[s].up[i].fx[k].each && shops[s].up[i].fx[k].perk == perk) sum += shop_rank(s, i) * shops[s].up[i].fx[k].each;
    return sum;
}

void survivors_perk_log(void) {
    char line[1024] = "";
    int at = 0;
    for (int s = 0; s < SHOPS; s++)
        for (int i = 0; i < SHOP_CARDS && shops[s].up[i].name; i++)
            if (shop_rank(s, i) && at < (int)sizeof line)
                at += snprintf(line + at, sizeof line - at, " %s %d,", shop_card(s, i).name, shop_rank(s, i));
    hos_log("survivors: shop: this run's upgrades, character %s:%s", survivors_characters[shop_who()].id, at ? line : " none");
}

static SRWLOCK shop_lock = SRWLOCK_INIT;
static int shop_sage = -1, shop_n, shop_sel, shop_buy = -1, shop_sell = -1, shop_close, shop_reset;
static int shop_vis[SHOP_CARDS];   // the cards shown, in order: shops[shop_sage].up[] indices
static int64_t shop_at, shop_reset_armed;   // (Y once arms the reset for 3 s, Y again resets)
static volatile int wallet_shown;

static void shop_list(int s) {   // the caller holds shop_lock
    shop_n = 0;
    for (int i = 0; i < SHOP_CARDS && shops[s].up[i].name; i++) shop_vis[shop_n++] = i;
    if (shop_sel >= shop_n) shop_sel = shop_n ? shop_n - 1 : 0;
}

static const char *shop_why_locked(int s, int i, char *why, size_t n) {   // "" when the card can be bought
    const ShopUp *u = &shops[s].up[i];
    why[0] = 0;
    if (!survivors_age_ok(u->age)) snprintf(why, n, "%s only", u->age == SV_AGE_ADULT ? "Adult Link" : "Young Link");
    else if (u->needs && survivors_perk(u->needs) <= 0 && shop_ranks()[shop_slot(s, i)] <= 0) {
        snprintf(why, n, "Needs another card");
        for (int t = 0; t < SHOPS; t++)
            for (int k = 0; k < SHOP_CARDS && shops[t].up[k].name; k++)
                if (shops[t].up[k].fx[0].perk == u->needs) snprintf(why, n, "Needs %s's %s", shops[t].sage, shop_card(t, k).name);
    }
    return why;
}

static int sage_here(int s) {
    if (s == SKULL) return survivors_token_found();
    const SurvivorsProgress *p = survivors_progress();
    for (int l = 0; l < SURVIVORS_LEVELS && l < SURVIVORS_PROGRESS_LEVELS; l++)
        if (!strcmp(survivors_levels[l].id, shops[s].level)) return p->beaten[l] != 0;
    return 0;
}

static int sage_near(const float x, const float z) {
    for (int s = 0; s < SHOPS; s++) {
        const double dx = x - shops[s].at[0], dz = z - shops[s].at[1];
        if (dx * dx + dz * dz <= SHOP_REACH * SHOP_REACH && sage_here(s)) return s;
    }
    return -1;
}

int survivors_shop_near(void) { return survivors_hub_live && !survivors_tutorial_on() && sage_near(survivors_link_pos[0], survivors_link_pos[2]) >= 0; }

double survivors_sage_distance(const float at[3]) {
    const int s = sage_near(at[0], at[2]);
    return s < 0 ? HUGE_VAL : hypot(at[0] - shops[s].at[0], at[2] - shops[s].at[1]);
}

static int shop_cost(int s, int i) {
    const int rank = shop_ranks()[shop_slot(s, i)];
    return shops[s].up[i].max && rank >= shops[s].up[i].max ? 0 : shop_price(s, i, rank);
}

static const char *purse_name(int s) { return s == SKULL ? "tokens" : "medallions"; }

void survivors_shop_tick(int64_t now) {
    static int64_t press_seen = -1;
    const int64_t pressed = __atomic_load_n(&survivors_interact_at, __ATOMIC_ACQUIRE);
    if (press_seen < 0) press_seen = pressed;
    if (!survivors_hub_live) wallet_shown = 0;
    AcquireSRWLockExclusive(&shop_lock);
    if (shop_sage >= 0 && (shop_close || !survivors_hub_live)) {
        hos_log("survivors: shop: %s's page closed", shops[shop_sage].sage);
        shop_sage = -1, shop_close = 0, shop_buy = shop_sell = -1, shop_reset = 0, shop_reset_armed = 0, press_seen = pressed;
    }
    if (shop_sage >= 0 && shop_buy >= 0) {
        const int s = shop_sage, i = shop_vis[shop_buy], cost = shop_cost(s, i);
        int *ranks = shop_ranks();
        int *purse = shop_purse(s);
        char why[32];
        if (shop_why_locked(s, i, why, sizeof why)[0]) hos_log("survivors: shop: %s is locked: %s", shop_card(s, i).name, why);
        else if (!cost) hos_log("survivors: shop: %s is at its top rank", shop_card(s, i).name);
        else if (shop_held(s) < cost) hos_log("survivors: shop: %s costs %d %s %s, %d held", shop_card(s, i).name, cost, shops[s].medallion, purse_name(s), shop_held(s));
        else {
            *purse -= cost, ranks[shop_slot(s, i)]++;
            survivors_progress_changed();
            hos_log("survivors: shop: character %s bought %s rank %d for %d %s %s (upgrade slot %d), %d left", survivors_characters[shop_who()].id,
                    shop_card(s, i).name, ranks[shop_slot(s, i)], cost, shops[s].medallion, purse_name(s), shop_slot(s, i), shop_held(s));
        }
        shop_buy = -1;
    }
    if (shop_sage >= 0 && shop_sell >= 0) {
        const int s = shop_sage, i = shop_vis[shop_sell], slot = shop_slot(s, i);
        int *ranks = shop_ranks();
        if (ranks[slot] > 0) {
            const int back = shop_price(s, i, --ranks[slot]);
            *shop_purse(s) += back;
            survivors_progress_changed();
            hos_log("survivors: shop: character %s removed %s, now rank %d, %d %s %s back", survivors_characters[shop_who()].id,
                    shop_card(s, i).name, ranks[slot], back, shops[s].medallion, purse_name(s));
        }
        shop_sell = -1;
    }
    if (shop_sage >= 0 && shop_reset) {
        int *ranks = shop_ranks();
        const int tokens = shop_sage == SKULL;
        int back = 0;
        for (int s = 0; s < SHOPS; s++) {
            if ((s == SKULL) != tokens) continue;
            for (int i = 0; i < SHOP_CARDS && shops[s].up[i].name; i++) {
                const int r = ranks[shop_slot(s, i)];
                *shop_purse(s) += shop_spent(s, i, r), back += shop_spent(s, i, r);
                ranks[shop_slot(s, i)] = 0;
            }
        }
        survivors_progress_changed();
        hos_log("survivors: shop: every %s upgrade of character %s reset, %d %s back", tokens ? "token" : "sage",
                survivors_characters[shop_who()].id, back, tokens ? "tokens" : "medallions");
        shop_reset = 0;
    }
    if (shop_sage < 0 && pressed != press_seen) {
        press_seen = pressed;
        const float at[3] = {survivors_link_pos[0], survivors_link_pos[1], survivors_link_pos[2]};
        const int s = survivors_hub_live && !survivors_tutorial_on() ? sage_near(at[0], at[2]) : -1;
        if (s >= 0 && !survivors_pedestal_nearer(at, survivors_sage_distance(at)) && !survivors_level_portal_nearer(at, survivors_sage_distance(at))) {
            shop_sage = s, shop_sel = 0, shop_at = now;
            hos_log("survivors: shop: %s's page opened (%d %s %s held)", shops[s].sage, shop_held(s), shops[s].medallion, purse_name(s));
        }
    }
    if (shop_sage >= 0) shop_list(shop_sage);
    ReleaseSRWLockExclusive(&shop_lock);
}

int survivors_shop_open(void) { return shop_sage >= 0; }

void survivors_shop_pad(uint64_t *buttons, int32_t stick[4]) {
    static uint64_t was, swallow;
    static int ls_was;
    const uint64_t b = *buttons, fresh = b & ~was;
    was = b;
    static int lv_was;
    const int ls = stick[0] > 20000 ? 1 : stick[0] < -20000 ? -1 : 0, ls_fresh = ls != ls_was ? ls : 0;
    const int lv = stick[1] > 20000 ? -1 : stick[1] < -20000 ? 1 : 0, lv_fresh = lv != lv_was ? lv : 0;   // down the grid: 1
    ls_was = ls, lv_was = lv;
    AcquireSRWLockExclusive(&shop_lock);
    const int open = shop_sage >= 0;
    if (open && hos_now_ns() - shop_at > 400000000LL && shop_n > 0 && shop_buy < 0 && shop_sell < 0 && !shop_reset && !shop_close) {
        if ((fresh >> PAD_LEFT & 1) || ls_fresh < 0) shop_sel = (shop_sel + shop_n - 1) % shop_n;
        if ((fresh >> PAD_RIGHT & 1) || ls_fresh > 0) shop_sel = (shop_sel + 1) % shop_n;
        const int cols = SURVIVORS_SHOP_COLS;
        if (((fresh >> PAD_UP & 1) || lv_fresh < 0) && shop_sel >= cols) shop_sel -= cols;
        if ((fresh >> PAD_DOWN & 1) || lv_fresh > 0) {
            const int rows = (shop_n + cols - 1) / cols;
            if (shop_sel / cols + 1 < rows) shop_sel = shop_sel + cols < shop_n ? shop_sel + cols : shop_n - 1;
        }
        if (fresh >> PAD_A & 1) shop_buy = shop_sel;
        if (fresh >> PAD_X & 1) shop_sell = shop_sel;
        if (fresh >> PAD_B & 1) shop_close = 1;
        if (fresh >> PAD_Y & 1) {
            const int64_t t = hos_now_ns();
            if (shop_reset_armed && t - shop_reset_armed < 3000000000LL) shop_reset = 1, shop_reset_armed = 0;
            else shop_reset_armed = t;
        }
    }
    ReleaseSRWLockExclusive(&shop_lock);
    if (open) {
        swallow = b;
        *buttons = 0;
        stick[0] = stick[1] = stick[2] = stick[3] = 0;
        return;
    }
    if (survivors_hub_live && !survivors_hub_leaving()) {
        if (fresh >> PAD_X & 1) {
            wallet_shown = !wallet_shown;
            hos_log("survivors: shop: medallions %s (north button)", wallet_shown ? "shown" : "hidden");
        }
        *buttons &= ~(1ULL << PAD_X);
    }
    swallow &= b;
    *buttons &= ~swallow;
}

int survivors_shop_bought(MkwVkSurvivors *f, int pick) {
    int n = 0;
    for (int s = 0; s < SHOPS; s++)
        for (int i = 0; i < SHOP_CARDS && shops[s].up[i].name; i++) {
            const int rank = shop_rank(s, i);
            if (rank < 1) continue;
            const ShopUp u = shop_card(s, i);
            if (f && n < MKWVK_SURV_INV) f->inv[n].icon = u.icon, f->inv[n].level = rank, f->inv_wait[n] = 0;
            if (f && n == pick) {
                if (u.max) snprintf(f->pause_tip_name, sizeof f->pause_tip_name, "%s  Rank %d/%d", u.name, rank, u.max);
                else snprintf(f->pause_tip_name, sizeof f->pause_tip_name, "%s  Rank %d", u.name, rank);
                snprintf(f->pause_tip, sizeof f->pause_tip, "%s\nFrom %s", u.text, shops[s].sage);
            }
            n++;
        }
    if (f) f->inv_n = n < MKWVK_SURV_INV ? n : MKWVK_SURV_INV;
    return n < MKWVK_SURV_INV ? n : MKWVK_SURV_INV;
}

int survivors_shop_wallet(MkwVkSurvivors *f) {
    if (!survivors_hub_live || survivors_hub_leaving() || (!wallet_shown && shop_sage < 0)) return 0;
    f->hub_on = 1;
    for (int m = 0; m < SURVIVORS_MEDALLIONS; m++) f->hub_medallions[m] = shop_held(m);
    f->hub_tokens = shop_held(SKULL);
    return 1;
}

int survivors_shop_hud(MkwVkSurvivors *f, int64_t now) {
    AcquireSRWLockShared(&shop_lock);
    const int s = shop_sage;
    if (s >= 0) {
        const int *ranks = shop_ranks();
        const int first = shop_sel / SHOP_PAGE * SHOP_PAGE, shown = shop_n - first < SHOP_PAGE ? shop_n - first : SHOP_PAGE;
        f->shop_cols = SURVIVORS_SHOP_COLS;
        f->shop_first = first, f->shop_total = shop_n;
        f->lv_open = 1, f->lv_n = shown, f->lv_sel = shop_sel - first, f->lv_kind = MKWVK_SURV_PICK_SHOP, f->lv_more = 0;
        f->lv_t = (float)((now - shop_at) * 1e-9);
        f->shop_have = shop_held(s);
        f->shop_tokens = s == SKULL;
        char more[24] = "";
        if (shop_n > shown) snprintf(more, sizeof more, " (%d-%d of %d)", first + 1, first + shown, shop_n);
        if (shop_reset_armed && now - shop_reset_armed < 3000000000LL)
            snprintf(f->shop_title, sizeof f->shop_title, "Press Y again to reset every %s upgrade", s == SKULL ? "token" : "sage");
        else if (s == SKULL) snprintf(f->shop_title, sizeof f->shop_title, "The %s's token upgrades%s", shops[s].sage, more);
        else snprintf(f->shop_title, sizeof f->shop_title, "%s's %s Medallion upgrades%s", shops[s].sage, shops[s].medallion, more);
        for (int k = 0; k < shown; k++) {
            const int i = shop_vis[first + k];
            const ShopUp c = shop_card(s, i);
            f->lv_card[k].icon = c.icon;
            f->lv_card[k].level = ranks[shop_slot(s, i)];
            f->shop_cost[k] = shop_cost(s, i), f->shop_max[k] = shops[s].up[i].max;
            shop_why_locked(s, i, f->shop_lock[k], sizeof f->shop_lock[k]);
            snprintf(f->lv_card[k].name, sizeof f->lv_card[k].name, "%s", c.name);
            snprintf(f->lv_card[k].text, sizeof f->lv_card[k].text, "%s", c.text);
        }
    }
    ReleaseSRWLockShared(&shop_lock);
    return s >= 0;
}
