#include "survivors.h"

/* ((Survivors) The game's own HUD and buttons cut down to what the mode needs, in the arena only (hos_survivors_arena).

   HUD: the hearts (the player's health) and the magic gauge stay, and the mode's own overlay (XP, health bars, cards: survivors_hud.c and
   vk_menu.cpp). Gone: the item buttons and their pages' R guide, the D-pad's guide, the minimap and the counters over Link (the rupee total).
   A pane is hidden as host/hos_wide_ui.c moves its groups: when the game makes its transform (hos_wide_ui_placed, after
   the translation is stored and before its children are made from it), its 3x3 is made 0, so it and what is made from it
   draw at no size. The minimap is the whole screen's: hos_gameplay_hud_screen draws it hidden (survivors_ui_hide_map).
   The layouts and PlayerStatus_00's panes seen in the arena are logged once each ("survivors: ui:"), to name what is
   still to hide.

   Buttons: the player's attack (Y), the item buttons (ZR, R), the item wheel (L) and the D-pad do not reach the game.
   The auto-attack's own Y press is put in after this (hos_survivors_pad), and the level-up cards read A and the D-pad
   before it (survivors_levelup_pad). The left stick, ZL (the shield and lock-on; survivors_blocking stops the
   auto-attack while it is held), A, Plus and Minus pass (Plus not in a level or the hub: survivors_ui_pad).

   Roll and interact (survivors_ui_interact): the game's A (E by default) is interact: the game's action (talk), a chest within
   chest_radius (survivors_chests.c; that press is kept from the game), the hub's stone, the cards. Roll is the game's B (and
   the Space key), made the game's A while Link moves; X (the jump) does not reach the game. The controllers follow the
   Controls page. */

enum {   /* (host/hos_wide_ui.c's: the layout file's header and a pane's fields) */
    LAYOUT_RES = 0xf8, RES_NAME = 0x18, RES_PANE_NAMES = 0x20, LAYOUT_PANES = 0x100, PANE_SIZE = 0xb0,
    PANE_LAYOUT = 0x18, PANE_MATRIX = 0x28,
};
enum { BTN_Y = 3, BTN_L = 6, BTN_R = 7, BTN_ZL = 8, BTN_ZR = 9, BTN_PLUS = 10, BTN_LEFT = 12, BTN_UP = 13, BTN_RIGHT = 14, BTN_DOWN = 15 };   // nn_hid.c's B_
static const uint64_t BLOCKED = 1ULL << BTN_Y | 1ULL << BTN_L | 1ULL << BTN_R | 1ULL << BTN_ZR |
                                1ULL << BTN_LEFT | 1ULL << BTN_UP | 1ULL << BTN_RIGHT | 1ULL << BTN_DOWN;
volatile int survivors_blocking;
volatile int survivors_attack_held;
int survivors_fog_test_off(int n) { return scfg.fog_test == n || scfg.fog_test == 10; }
// gpu/vk/vk_draw.cpp lockon_look: bit 0 the lock-on look hidden, bits 1 to 4 a group drawn after all
int hos_survivors_lockon_hidden(void) {
    if (!hos_survivors_topdown()) return 0;
    int drawn = 0;
    for (int g = 1; g <= 4; g++) drawn |= survivors_fog_test_off(g) << g;
    return 1 | drawn;
}
static void sv_block_set(int on, const char *why) {
    static int64_t changed;
    static int told, test = -1;
    const int64_t now = hos_now_ns();
    if (scfg.fog_test != test) {
        static const char *const what[] = {"none", "white marker drawn", "red marker drawn", "dark edges drawn", "target glow drawn",
                                           "the camera sees ZL", "lock-on query hook off", "2dVolume hold off", "projection hold off",
                                           "ZL's strafe left on", "all of 1 to 9"};
        test = scfg.fog_test;
        hos_log("survivors: fog test %d: %s", test, what[test]);
    }
    if (on == survivors_blocking) return;
    if (told++ < 400) hos_log("survivors: ZL %s (%s), %lld ms after the last change, fog test %d", on ? "down" : "up", why,
                              (long long)((now - changed) / 1000000), scfg.fog_test);
    changed = now;
    survivors_blocking = on;
}

/* (2026-12-03, the user: the item pages' "..R1.." guide at the top right (N_Shortcut_00, its text T_ShortCut_00, the page
   dots P_PageIcon_00 to 03; names from the arena's log). The hearts (Pa_HeartGauge_00) were hidden from that day too; they
   are the player's health and show again (user, 2026-12-04), but in a boss room before its intro is over (below)) */
static const char *const STATUS_HIDDEN[] = {"Pa_SelectItem_00", "Pa_GuideCross_00", "Pa_ReplaceSubItem_00",
                                            "Pa_ReplaceSubItem_01", "Pa_AgonyStone_00",
                                            "N_Shortcut_00", "T_ShortCut_00", "P_PageIcon_00", "P_PageIcon_01",
                                            "P_PageIcon_02", "P_PageIcon_03"};
/* (PlayerStatus3D_00: the counters placed over Link in the world, the rupee total at a pickup (user, 2026-12-03), the dive
   gauge. NumDisplay_00: a guess for that; never seen in the arena's log) */
/* (2026-12-04, Gohma's Boss Rush room: after her intro the game made the D-pad guide again as a layout of its own
   (PaGuideCross_00; the log), and the rush's MiniGameTimer_00 showed 00:00.00. The hearts are the player's health in
   Survivors and stay (user, 2026-12-04): only hidden in a boss room until its intro is over, below) */
// PickUpWin_00: made at a pickup in the arena (log); the user saw the rupee and Skulltula counts then (2026-12-08)
static const char *const LAYOUTS_HIDDEN[] = {"PlayerStatus3D_00", "NumDisplay_00", "PaGuideCross_00", "MiniGameTimer_00",
                                             "PickUpWin_00"};
static const char *const HEART_LAYOUTS[] = {"PaHeartGauge_00", "PaHeartGaugeChildNoGauge_00", "PaHeartGaugeChildGauge_00"};

static int guest_eq(Ctx *c, uint64_t g, const char *s) {
    if (!g) return 0;
    for (int i = 0; i < 64; i++) {
        const char ch = (char)recomp_load8(c, g + (uint64_t)i);
        if (ch != s[i]) return 0;
        if (!ch) return 1;
    }
    return 0;
}

static void guest_str(Ctx *c, char *out, int cap, uint64_t g) {
    int i = 0;
    for (; g && i < cap - 1; i++)
        if (!(out[i] = (char)recomp_load8(c, g + (uint64_t)i))) break;
    out[i] = 0;
}

/* (each name once: the layouts seen in the arena, and PlayerStatus_00's panes) */
static SRWLOCK said_lock = SRWLOCK_INIT;
static uint64_t said[128];
static int said_n;
static void say_once(Ctx *c, const char *what, uint64_t name) {
    if (!name) return;
    AcquireSRWLockExclusive(&said_lock);
    int known = 0;
    for (int i = 0; i < said_n && !known; i++) known = said[i] == name;
    if (!known && said_n < (int)(sizeof said / sizeof said[0])) said[said_n++] = name;
    ReleaseSRWLockExclusive(&said_lock);
    if (known) return;
    char s[64];
    guest_str(c, s, sizeof s, name);
    hos_log("survivors: ui: %s %s", what, s);
}

/* host/hos_wide_ui.c hos_wide_ui_placed: 1 when the pane was hidden (the wide UI then leaves it alone) */
int survivors_ui_placed(Ctx *c, uint64_t pane) {
    if (!hos_survivors_arena()) return 0;
    const uint64_t layout = recomp_load64(c, pane + PANE_LAYOUT);
    const uint64_t res = layout ? recomp_load64(c, layout + LAYOUT_RES) : 0;
    const uint64_t lname = res ? recomp_load64(c, res + RES_NAME) : 0;
    if (!lname) return 0;
    const char first = (char)recomp_load8(c, lname);
    if (first != 'P' && first != 'N' && first != 'M') {
        say_once(c, "layout", lname);
        return 0;
    }
    int hide = 0, heart_pane = 0;
    if (guest_eq(c, lname, "PlayerStatus_00")) {
        const uint64_t names = recomp_load64(c, res + RES_PANE_NAMES), base = recomp_load64(c, layout + LAYOUT_PANES);
        const uint64_t pname = names && pane >= base ? recomp_load64(c, names + (pane - base) / PANE_SIZE * 8) : 0;
        say_once(c, "PlayerStatus_00 pane", pname);
        for (size_t i = 0; i < sizeof STATUS_HIDDEN / sizeof STATUS_HIDDEN[0] && !hide; i++)
            hide = guest_eq(c, pname, STATUS_HIDDEN[i]);
        heart_pane = guest_eq(c, pname, "Pa_HeartGauge_00");
    } else {
        say_once(c, "layout", lname);
        for (size_t i = 0; i < sizeof LAYOUTS_HIDDEN / sizeof LAYOUTS_HIDDEN[0] && !hide; i++)
            hide = guest_eq(c, lname, LAYOUTS_HIDDEN[i]);
    }
    /* (a boss room from its arrival until its intro is over: no hearts, as no XP bar (user, 2026-12-04); after it, and in the
       field, they are left as they are) */
    if (!hide && survivors_boss_room_hud() == 0) {
        hide = heart_pane;
        for (size_t i = 0; i < sizeof HEART_LAYOUTS / sizeof HEART_LAYOUTS[0] && !hide; i++)
            hide = guest_eq(c, lname, HEART_LAYOUTS[i]);
    }
    if (!hide) return 0;
    for (int k = 0; k < 9; k++) recomp_store32(c, pane + PANE_MATRIX + 4 * (uint64_t)k, 0);
    return 1;
}

// The hub stone's Load skips MinusMenuToMain, which opens PlayerStatus_00 (notes/ghidra/sequence-load.md)
static uint64_t ui_screen(const char *want, int *pause_open) {
    uint64_t slot = 0, m = 0, screens = 0, found = 0;
    int32_t nscreens = 0;
    if (sv_plausible(0x84c9e098ULL, 8)) memcpy(&slot, A64_PTR(0x84c9e098ULL), 8);
    if (slot && sv_plausible(slot, 8)) memcpy(&m, A64_PTR(slot), 8);
    if (!m || !sv_plausible(m, 0x28)) return 0;
    memcpy(&nscreens, A64_PTR(m + 8), 4), memcpy(&screens, A64_PTR(m + 0x10), 8);
    for (int i = 0; screens && nscreens > 0 && nscreens <= 4096 && i < nscreens; i++) {
        uint64_t screen = 0, name = 0;
        if (!sv_plausible(screens + 8 * (uint64_t)i, 8)) break;
        memcpy(&screen, A64_PTR(screens + 8 * (uint64_t)i), 8);
        if (!screen || !sv_plausible(screen + 0x178, 0x30)) continue;
        memcpy(&name, A64_PTR(screen + 0x178), 8);
        if (!name || !sv_plausible(name, 16)) continue;
        const char *s = (const char *)A64_PTR(name);
        if (!strcmp(s, want)) found = screen;
        if ((!strncmp(s, "PlusMenu", 8) || !strncmp(s, "MinusMenu", 9) || !strncmp(s, "SystemSaveLoad", 14)) &&
            *(const uint8_t *)A64_PTR(screen + 0x1a6) != 0)
            *pause_open = 1;
    }
    return found;
}

static float ui_f32(Ctx *c, uint64_t a) {
    const uint32_t bits = recomp_load32(c, a);
    float f;
    memcpy(&f, &bits, 4);
    return f;
}

static volatile int hearts_logs;

int survivors_ui_hearts_max(Ctx *c, int old_most, int life, int most) {
    (void)c;
    hearts_logs = 24;
    hos_log("survivors: ui: hearts: max %d -> %d, life %d: the gauge takes them from the game data, its max drawn set once it has", old_most,
            most, life);
    return 1;
}

// Gauge at PlayerStatus_00 +0x318: +0x750 float life drawn, +0x754 life, +0x758 float max drawn, +0x75c max (notes/ghidra/heart-gauge.md)
static void ui_gauge_sync(Ctx *c, int64_t now) {
    static int64_t next, odd_since;
    static int seen_life = -1, seen_most = -1;
    static float seen_most_drawn = -1;
    if (now < next) return;
    next = now + 33000000LL;
    int pause_open = 0;
    const uint64_t screen = ui_screen("PlayerStatus_00", &pause_open);
    if (!screen || pause_open || !sv_plausible(screen + 0x318, 8)) return;
    const uint64_t g = recomp_load64(c, screen + 0x318);
    if (!g || !sv_plausible(g + 0x750, 0x10)) return;
    const int life = (int)recomp_load32(c, g + 0x754), most = (int)recomp_load32(c, g + 0x75c);
    const float drawn = ui_f32(c, g + 0x750), most_drawn = ui_f32(c, g + 0x758);
    if (most < 4 || most > 80 || life < 0 || life > most) return;
    if (hearts_logs > 0 && (life != seen_life || most != seen_most || most_drawn != seen_most_drawn)) {
        hearts_logs--;
        hos_log("survivors: ui: hearts: gauge %#llx: life drawn %.2f, life %d, max drawn %.2f, max %d",
                (unsigned long long)g, drawn, life, most_drawn, most);
    }
    seen_life = life, seen_most = most, seen_most_drawn = most_drawn;
    if (most_drawn == (float)most) {
        odd_since = 0;
        return;
    }
    if (!odd_since) odd_since = now;
    const int filled = drawn == (float)life;
    if (!filled && now - odd_since < 2000000000LL) return;
    const float fm = (float)most;
    uint32_t bm;
    memcpy(&bm, &fm, 4);
    recomp_store32(c, g + 0x758, bm);
    if (filled && life >= 1) {
        const float back = (float)(life - 1);   // one quarter heart
        uint32_t bb;
        memcpy(&bb, &back, 4);
        recomp_store32(c, g + 0x750, bb);
    }
    odd_since = 0;
    hos_log("survivors: ui: hearts: gauge %#llx: max drawn %.2f -> %d (life %d, drawn %.2f, %s)", (unsigned long long)g, most_drawn, most,
            life, drawn, filled ? "filled; life drawn set a quarter back to lay the hearts out" : "NOT filled after 2 s");
}

void survivors_ui_hearts_tick(Ctx *c, int64_t now) {
    extern volatile uint32_t hos_wide_ui_force;
    static int was_in, tries;
    static int64_t calm_since, next, force_until, force_next;
    const int in = hos_survivors_arena() && !survivors_hub_live;
    if (in != was_in) was_in = in, tries = 0, calm_since = 0, next = 0, force_until = 0;
    if (in) ui_gauge_sync(c, now);
    if (in && now >= force_next) hos_wide_ui_force = 3, force_next = now + (now < force_until ? 500000000LL : 250000000LL);   // Pa_SelectItem_00 shows later than the open
    if (!in || tries >= 3 || now < next) return;
    next = now + 250000000LL;
    const uint64_t events = oot_singleton(c, OOT_EVENTMGR_SLOT);
    int loading = 0;
    oot_gamedata_get_bool(c, 0xef2b60c2u, &loading);   // Sequence_IsLoadingBanc
    if ((events && recomp_load64(c, events + 104)) || loading) {
        calm_since = 0;
        return;
    }
    if (!calm_since) calm_since = now;
    if (now - calm_since < 1000000000LL) return;
    int pause_open = 0;
    const uint64_t screen = ui_screen("PlayerStatus_00", &pause_open);
    if (!screen || pause_open) return;
    const uint8_t state = recomp_load8(c, screen + 0x1a6);
    const int8_t sub = (int8_t)recomp_load8(c, screen + 0x1a5);
    if (state == 2 && sub >= 0) {
        if (tries) {
            force_until = now + 3000000000LL, force_next = now;
            hos_log("survivors: ui: hearts: PlayerStatus_00 open now (state 2, sub-state %d): the HUD's panes made again for 3 s", sub);
        }
        tries = 3;
        return;
    }
    const uint64_t vt = recomp_load64(c, screen);
    const A64Fn open = vt && sv_plausible(vt + 0x28, 8) ? a64_lookup(recomp_load64(c, vt + 0x28)) : NULL;
    tries++;
    next = now + 1000000000LL;
    if (!open) {
        hos_log("survivors: ui: hearts: PlayerStatus_00 shut (state %u, sub-state %d), its open call NOT found", state, sub);
        return;
    }
    const Ctx saved = *c;
    c->x[0] = screen, c->x[1] = 1;
    open(c);
    *c = saved;
    hos_log("survivors: ui: hearts: PlayerStatus_00 was shut (state %u, sub-state %d): opened, now state %u (try %d)", state, sub,
            recomp_load8(c, screen + 0x1a6), tries);
}

/* host/hos_wide_ui.c hos_gameplay_hud_screen: the minimap drawn hidden */
int survivors_ui_hide_map(void) { return hos_survivors_arena(); }

/* host/hos_wide_ui.c hos_gameplay_hud_screen: the hub (the Chamber of Sages) shows none of the game's HUD (the user,
   2026-12-04): hearts, items, D-pad, action prompts, control guides, the minimap all drawn hidden, as
   hos_gameplay_hud_toggle does */
int survivors_editor_editing(void);
int survivors_ui_hide_hud(void) { return survivors_hub_live || survivors_editor_editing(); }   // (and while a level is edited)

/* hos_survivors_pad (survivors_move.c), at each read, in the arena or not: coming into or out of the arena every pane
   remakes its transform (hos_wide_ui_force), so the hidden ones go and come back at once, not at their next change */
void survivors_ui_note(void) {
    extern volatile uint32_t hos_wide_ui_force;
    static int was, room_was = -1;
    const int in = hos_survivors_arena();
    if (!in) sv_block_set(0, "out of the arena"), survivors_attack_held = 0;
    const int room = survivors_boss_room_hud();
    if (room != room_was) {   // (a boss room arrived in, its intro over, or left: the hearts' panes made again, hidden or shown)
        hos_wide_ui_force = 3;
        room_was = room;
    }
    if (in == was) return;
    was = in;
    hos_wide_ui_force = 3;
    hos_log("survivors: ui: the game's HUD %s (items, D-pad, minimap, counters); attack, lock-on, items and D-pad %s",
            in ? "cut down" : "back", in ? "blocked" : "back");
}

/* hos_survivors_pad, in the arena, after the level-up cards took theirs and before the auto-attack's press */
void survivors_ui_pad(uint64_t *buttons) {
    sv_block_set(!survivors_third_person && (int)(*buttons >> BTN_ZL & 1), survivors_third_person ? "third person" : "the pad");   // (third person: ZL is the game's own)
    survivors_fog_dumps();
    const int zr = (int)(*buttons >> BTN_ZR & 1) | (int)(*buttons >> BTN_Y & 1);   // (Y: the left click's default, key_y)
    static int zr_was;
    if (survivors_hub_live && zr && !zr_was) hos_log("survivors: ui: ZR pressed in the hub: attack (a menu holds Link: %d)", survivors_held);
    zr_was = zr;
    survivors_attack_held = (survivors_hub_live || !survivors_third_person || !survivors_auto_attack) && zr;
    *buttons &= ~BLOCKED;
    if (survivors_playing() || survivors_hub_live) *buttons &= ~(1ULL << BTN_PLUS);   // (the pause menu is survivors_pause.c's)
}

/* hos_survivors_pad, in the arena, after the level-up cards took theirs (A, the D-pad). The controllers are the Controls
   page's: whatever presses the game's A is interact, whatever presses its B is roll; nothing here looks at a pad's own
   buttons. Interact (A; E on the keyboard by default): talk, the chests, the hub's stone, the cards; each press's start
   stamped (survivors_interact_at), and kept from the game while it holds if a chest took it. The game rolls on its own A
   while Link moves (log: "interact pressed", then "Move -> Rolling"), and its B does not roll, so: interact never reaches
   the game (the chests, the hub's stone and the cards read the stamp; nothing in the arena or the hub needs the game's
   own action: a character to talk to would), so Link neither rolls nor stops; and roll (B; the Space key read by itself, as Space is X, the jump,
   in the default keys) gives it A with the stick held (standing, the way he last moved). The game's B and X are never
   given: no jump in the arena. While the cards show A, B and X are all taken. 1 while rolling: the stick is kept for it */
volatile int64_t survivors_interact_at;
static int space_down(void) {
    int rx_option(int id, int fallback);
    if (rx_option(1, 0)) return 0;   // (the Insert menu has the keyboard)
    DWORD pid = 0;
    const HWND fg = GetForegroundWindow();
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId() && (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
}
// a press rolls at once: a slash with no hit yet is cancelled, A is tapped until the game rolls (the user, 2026-12-08)
enum { ROLL_WINDOW_MS = 700, ROLL_WANT_MS = 700, ROLL_TAP_MS = 50, ROLL_GAP_MS = 34 };
volatile int64_t survivors_roll_at;
int survivors_roll_window(int64_t now) {
    const int64_t at = __atomic_load_n(&survivors_roll_at, __ATOMIC_ACQUIRE);
    return at && now - at >= 0 && now - at < (int64_t)ROLL_WINDOW_MS * 1000000LL;
}
#define ROLL_REFILL 1.5   // seconds a roll takes to come back at no Roll Cooldown rank
static SRWLOCK roll_lock = SRWLOCK_INIT;
static double roll_charge = -1;
static int64_t roll_charge_at;
static int roll_limited(void) { return hos_survivors_arena() && !survivors_hub_live; }
static int roll_most(void) { return 1 + (int)survivors_perk(PERK_ROLL_CHARGES); }
static void roll_refill(int64_t now) {   // the caller holds roll_lock
    const int most = roll_most();
    const double period = ROLL_REFILL * (1 - fmin(0.6, survivors_perk(PERK_ROLL_COOLDOWN)));
    if (roll_charge < 0 || !roll_limited()) roll_charge = most;
    else if (roll_charge_at) roll_charge = fmin(most, roll_charge + (now - roll_charge_at) * 1e-9 / period);
    roll_charge_at = now;
}
int survivors_roll_take(int64_t now) {
    AcquireSRWLockExclusive(&roll_lock);
    roll_refill(now);
    const int ok = !roll_limited() || roll_charge >= 1;
    if (ok && roll_limited()) roll_charge -= 1;
    ReleaseSRWLockExclusive(&roll_lock);
    return ok;
}
void survivors_roll_state(int *ready, int *most, float *fill) {
    AcquireSRWLockExclusive(&roll_lock);
    roll_refill(hos_now_ns());
    *most = roll_most(), *ready = (int)roll_charge;
    *fill = *ready >= *most ? 0.0f : (float)(roll_charge - *ready);
    ReleaseSRWLockExclusive(&roll_lock);
}
static volatile int64_t want_until;   // 0: no roll is waiting for the game
int survivors_roll_wanted(void) { return __atomic_load_n(&want_until, __ATOMIC_ACQUIRE) != 0; }
static int roll_start(int64_t now) {
    if (!survivors_roll_take(now)) return 0;
    __atomic_store_n(&survivors_roll_at, now, __ATOMIC_RELEASE);
    return 1;
}
int survivors_ui_interact(uint64_t *buttons, int32_t stick[4]) {
    enum { BTN_A = 0, BTN_B = 1, BTN_X = 2, MOVED = 12000 };
    const uint64_t a = 1ULL << BTN_A, b = 1ULL << BTN_B, x = 1ULL << BTN_X;
    extern volatile int survivors_link_rolling;
    static volatile int was, chest_took, roll_was, roll_left;
    static int64_t want_at;
    static int32_t last_move[2] = {0, 32767};   // (the way the left stick last pushed: up on the screen at first)
    const int interact = (*buttons & a) != 0;
    const int roll_down = (*buttons & b) != 0 || space_down();
    *buttons &= ~(a | b | x);
    if (survivors_held) {
        was = interact, roll_was = roll_down;
        return 0;
    }
    const int64_t now = hos_now_ns();
    const int64_t slash_ms = (now - __atomic_load_n(&survivors_slash_at, __ATOMIC_ACQUIRE)) / 1000000;
    if (roll_down && !roll_was && !interact) {
        const int attacking = survivors_attacking, landed = attacking && survivors_swing_landed();
        const int busy = want_until != 0, ok = !busy && roll_start(now);
        if (ok) {
            want_at = now, want_until = now + (int64_t)ROLL_WANT_MS * 1000000LL, roll_left = !survivors_link_rolling;
            survivors_swing_cancel(now, want_until, attacking && !landed);
        }
        static int said;
        if (said++ < 40)
            hos_log("survivors: ui: roll pressed%s%s, %lld ms after the slash began", busy ? ", one already waits" : !ok ? ", ignored (no roll ready)" : "",
                    !attacking ? "" : landed ? ", in an attack after its hit" : ", in an attack before its hit: the attack is cancelled", (long long)slash_ms);
    }
    if (want_until) {   // the game rolls on A going down only (log 2026-12-07), and not at every moment of a slash
        static int said;
        if (!survivors_link_rolling) roll_left = 1;
        if (roll_left && survivors_link_rolling) {
            __atomic_store_n(&survivors_roll_at, now, __ATOMIC_RELEASE);
            survivors_swing_cancel_end(now);
            if (said++ < 40) hos_log("survivors: ui: rolling, %lld ms after the press, %lld ms after the slash began", (long long)((now - want_at) / 1000000), (long long)slash_ms);
            want_until = 0;
        } else if (now >= want_until) {
            survivors_swing_cancel_end(now);
            if (said++ < 40) hos_log("survivors: ui: no roll: the game did not roll within %d ms of the press (attack %d)", ROLL_WANT_MS, survivors_attacking);
            want_until = 0;
        }
    }
    roll_was = roll_down;
    const int64_t tap = (now - want_at) % ((int64_t)(ROLL_TAP_MS + ROLL_GAP_MS) * 1000000LL);
    const int rolling = want_until != 0, tapping = rolling && tap < (int64_t)ROLL_TAP_MS * 1000000LL;
    const int moving = (int64_t)stick[0] * stick[0] + (int64_t)stick[1] * stick[1] > (int64_t)MOVED * MOVED;
    if (moving) last_move[0] = stick[0], last_move[1] = stick[1];
    if (interact && !was) {
        chest_took = survivors_chest_near;
        __atomic_store_n(&survivors_interact_at, hos_now_ns(), __ATOMIC_RELEASE);
        static int said;
        if (said++ < 5) hos_log("survivors: ui: interact pressed%s", chest_took ? " (a chest takes it)" : "");
    }
    was = interact;
    (void)chest_took;
    if (rolling && !interact) {   /* (the game's A while Link moves: its roll; standing, he is pushed the way he last moved) */
        if (!moving) stick[0] = last_move[0], stick[1] = last_move[1];
        if (tapping) *buttons |= a;
        return 1;
    }
    return 0;
}
