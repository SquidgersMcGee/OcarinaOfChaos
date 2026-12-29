# Survivors hub (the Chamber of Sages), currency and permanent upgrades

The roguelite layer: what a player keeps between runs, where they spend it, and how levels and characters open.
Designed with the user 2026-12-03. Hub test load built and played the same day; currency, upgrades, difficulty and
characters are **plans, nothing built**.

## Decisions made (the user's)

- **Money:** Gold Skulltula Tokens (the game's `Item_Token_Gold` and icon). Rupees stay the XP. Enemies drop tokens
  sometimes, mini-bosses drop many. Tokens are kept when you die.
- **Medallions:** the 6 sage medallions, a separate currency each. A level's boss drops its own medallion (option A:
  each medallion has its own job, chosen by its sage, not by an element):

  | Level | Medallion | Sage | Buys |
  |---|---|---|---|
  | Lost Woods | Forest | Saria | thrown and shot weapons |
  | Death Mountain | Fire | Darunia | explosions and power |
  | Zora's Domain | Water | Ruto | health and survival |
  | Bottom of the Well | Shadow | Impa | tricks and critical hits |
  | Desert Colossus | Spirit | Nabooru | treasure and luck |
  | Hyrule Field | Light | Rauru | run start and mastery |

- **Levels open in order:** beating a level's boss on any difficulty opens the next one. Only Lost Woods is open at
  the start. Order (the menu's): Lost Woods, Hyrule Field, Zora's Domain, Death Mountain, Desert Colossus, Bottom of
  the Well.
- **Difficulty per level (option A):** beating a level on one difficulty opens the next difficulty for that level. Only
  Normal is open at the start (changed 2026-12-06: three difficulties, see "Difficulty" below).
- **The hub is the Chamber of Sages, a place to walk around in (option B), and it is the whole front end:** opening the
  Survivors mode goes straight into the Chamber, with no Character Select or Level Select first (the user: "STRAIGHT INTO
  THE CHAMBER"). In the Chamber:
  - unlocked characters stand around the middle; talking to one swaps to them, and the character you were appears in
    their spot;
  - talking to a sage opens that sage's upgrade page, styled like the game's own inventory screens;
  - the Gold Skulltula (the cursed spider from the House of Skulltula) trades tokens for the token upgrades;
  - something in the middle opens the existing Level Select panel (now a warp portal, see below); Esc or the east
    button backs out of it.
  - A sage appears only after their first medallion is won, so the room fills up as you progress.
- **Buttons in the Chamber (2026-12-08, the user: "the same button layout as third person in game"; written, not played):**
  the game's camera behind Link, with a level's third-person buttons: A interacts and never reaches the game, B (or Space)
  rolls, X shows the medallion bar, ZL is the game's own. Y (attack), L, R, ZR and the D-pad (the item menus and items such
  as the slingshot) do not reach the game. Plus is still the game's (its pause menu). Code: `hos_survivors_pad` in
  `host/survivors_move.c` calls `survivors_ui_interact` and takes those buttons when `survivors_hub_live`.
- **A level's camera and buttons in the Chamber (2026-12-09, the user; written, not played):** the Chamber is an arena
  again (`oot_topdown_note`, `host/survivors_camera.c`): the top-down camera, twin-stick move and aim, ZR swings, ZL
  shield, B roll, A interact, R with the right stick turns the camera, as in a level. The camera is nearer and less
  steep: `hub_camera_height=9`, `hub_camera_back=7` in `triforce_survivors.ini` (52 degrees down; a level's 18 and 9 are
  63 degrees). `survivors_hub_live` still keeps enemies, waves, auto-attack, chests, pots, XP, level-ups and the
  settings' time of day out of the Chamber; the Chamber's own HUD (wallet, shop, portal picture) stays.

## Difficulty (built 2026-12-06, not played; numbers to tune in play)

The names changed on 2026-12-06, from the user's list item "Normal 10mins - Heroic 15mins - Master 20mins". The earlier
four-difficulty guess (Easy, Normal, Hard, Heroic) is gone.

| | Run length (boss at) | Enemy health | Enemy count | Swarm kinds | Medallions for a win |
|---|---|---|---|---|---|
| Normal | 10:00 | x1 | x1 | as the wave table | 2 |
| Heroic | 15:00 | x1.75 | x1.25 | each swarm role one step harder | 3 |
| Master | 20:00 | x3 | x1.5 | each swarm role two steps harder | 5 |

- Enemy damage to Link is not changed: how to change it is not found yet.
- The timeline (waves, events, mini-bosses, boss) is stretched x1.5 and x2. Health by the minute still counts real minutes.
- Heroic opens for a level once Normal is beaten on it, Master once Heroic is beaten on it. `unlock_all=1` opens all.
- Only the menu checks that a difficulty is open. The host does not check a difficulty the menu sends; it checks only its range (`survivors_level_start`).
- The run latches its difficulty when it starts (`survivors_difficulty_latch`), so a load to the Chamber while the old level still ticks does not change it.
- A win sets that difficulty's bit in `beaten.<level>` (bit 1 Normal, bit 2 Heroic, bit 3 Master) and gives the medallions
  in the table, and 1 more the first time that difficulty is beaten on that level.
- The Level Select asks for the difficulty after a level is chosen. The Chamber has no difficulty (Normal).
- Code: `host/survivors_difficulty.c`; the table of names, run lengths and medallions is `survivors_difficulties` in
  `gpu/vk/survivors_select.h`. Details: `docs/survivors-waves.md`, "Difficulty".

Not done yet: a rule change for Master (for example two mini-bosses at once, fewer pots).

## Prices

Each card has its own price (`ShopUp.price`); rank n costs n x price. The prices follow Vampire Survivors' PowerUps
(2026-12-07, written, not built or played): `docs/survivors-shop-costs.md`. +1 medallion the first time each difficulty
is beaten on a level.

## The upgrade list (accepted by the user)

Easy: a number or rule in our code now. New: needs new code or game research. From reading the code, none tested.

- **Tokens (basic stats, open from the start):** sword damage, sword reach, sword speed, pickup range, more XP a rupee,
  more tokens dropped (Easy); more hearts, walk speed (New).
- **Forest:** boomerang and slingshot damage, +1 boomerang or seed, longer throw (Easy); Deku Nuts that stun (New).
- **Fire:** bomb and Din's Fire damage, bigger blast, +1 bomb (Easy); knockback on hits, a Hammer or Bombchu weapon (New).
- **Water:** pots hold hearts more often, more pots (Easy); slow healing, less damage taken, a fairy revive once a run,
  Nayru's Love short shield (New).
- **Shadow:** critical hits (double damage chance), executioner (more damage to enemies low on health) (Easy); dodge,
  life steal (New).
- **Spirit:** +1 chest at the start, +1 card choice if the cards fit, better rupees from pots (Easy); reroll the cards,
  remove a card from the run (New).
- **Light:** start with a weapon, start at level 2 or 3, all items recharge faster, more boss damage (Easy); more
  stat cards per weapon, a Light Arrow weapon (New).

Build all the Easy ones first (each medallion then has at least two), then hearts, revive and reroll.

## Characters (plan)

Five locked characters, first idea for unlocks: Impa (beat Bottom of the Well), Darunia (Death Mountain), Sheik (Lost
Woods on Hard), Zelda (Hyrule Field on Hard), Ganondorf (all six on Heroic). Characters do nothing yet: each needs its
own play style before an unlock means anything (a separate job).

**Changed 2026-12-03 (the user):** Impa and Darunia are sages and stay sages only; they are not playable characters
(they would stand in the Chamber twice). Two other playable characters are to be chosen in their place, with their
unlocks. Then (the user): Zelda and Sheik are one person, so all the other playable characters are dropped for now;
Link is the only one, and the playable characters are to be chosen again. The roster in `gpu/vk/survivors_select.h`
still lists Zelda, Sheik, Impa, Darunia and Ganondorf (as locked): to change when the new ones are chosen.

**Decided 2026-12-06 (the user):** each character has its own upgrades and items. Tokens, medallions and beaten levels
are shared by all characters. A character's own items come with that character's design. Adult Link with the bow, the
hookshot and the hammer is the user's example. It is not built. What is built: every bought rank is kept per character
(the sages' and the token upgrades, and the weapon unlock cards, which are ranks too). The character is the one chosen
when Survivors opens (`survivors_character()`, set in `survivors_level_start`, also for the Chamber).

**Adult Link (2026-12-06, written, not built or played):** adult Link is the second playable character. He is the last
row of `survivors_characters` (id `adult`, model `Player_Adult`, animation `Wait` in `Player_Adult_04_Animation`, `open`
0). The menus never offer him. Only the Master Sword pedestal in the Chamber swaps to him and back (see "The Master Sword
pedestal"). His upgrade ranks are his own (`upgrade.adult.<n>`). Opening Survivors from the title always starts as Link.

**Weapons per age (2026-12-06, the user's choice "swap weapons"; built 15:00 the same day, not played: the user's test
stopped at a black screen after the pedestal swap, a fault of the pedestal work, so adult Link was never reached):**

| Card | Young Link | Adult Link |
|---|---|---|
| Boomerang | yes | Hookshot instead: 1 chain, +1 a Count card up to 5, in a fan 15 degrees apart round the aim at the nearest enemy; each chain hits every enemy on its line (`relic_hookshot`). The fan: 2026-12-06, not played |
| Slingshot | yes | Fairy Bow instead: an arrow every 1.6 s, 12 m, through every enemy within 0.5 m of its line; 30 damage to the first, 20% less after each enemy (`relic_bow`). Count cards (up to 4) and Saria's Extra Arrow add arrows in a cone, 10 degrees apart (2026-12-16, not played) |
| Deku Stick | yes | none. Fire Arrows is a bow upgrade card (below) |
| Megaton Hammer, Light Arrows | no | yes |
| Ice Arrows | no | a bow upgrade card, after the feat below |
| Bombs, Bombchus, Din's Fire, Deku Nuts, Nayru's Love | yes | yes |

**Bow upgrades (2026-12-16, not played).** Fire Arrows and Ice Arrows are level-up cards, not weapons. Each needs the
Fairy Bow owned and its own unlock (Fire: Saria's Fire Arrows card; Ice: the feat). Up to 3 of each.
- Fire Arrows: every enemy a bow arrow hits burns for 3 s: 40% of the hit again a card, in hits every 0.5 s
  (`bow_burn_add`, `survivors_relics_tick`). Fire arrows draw orange (`relic_bolt_ice` 2).
- Ice Arrows: every enemy hit stops for 0.5 s (`survivors_stun`), then walks 20% slower a card (most 75%) for 3 s: its
  body is moved back by that share of each frame's step (`survivors_relics_slow`). Attack speed: the code also writes
  `1 - slow` to the enemy's animation rate, a field that is only a lead (`triforceVR\notes\ghidra\anim-rate.md`); the
  log line `Ice Arrows: anim rate` tests it.
- Hookshot: unchanged (1 chain out and back in 0.4 s, hits every enemy on its line; Count up to 4 more chains in a fan,
  Size is its length, Speed, Damage).

**Each Link has his own purse (2026-12-16, not played).** Ranks were already kept per character (`upgrades[who]`). Now
each character also spends from everything earned: what he can spend is the stored purse plus what the other
characters spent (`shop_held`, `survivors_purse_held`). So after a swap at the pedestal, adult Link has every
medallion and token young Link spent, to spend again. The stored number can go below 0; it is only read through
`shop_held`.

The age is `Upgrade.age` in `host/survivors_levelup.c` and `ShopUp.age` in `host/survivors_shop.c` (`SV_AGE_*`). For adult
Link, Saria's cards read Extra Arrow, Longshot, Shot Damage (hookshot and bow) and Fire Arrows: the same ranks and perks
as the young cards, other names and pictures. The new weapons are host effects (`host/survivors_relics.c`), not game
actors: adult Link plays with the young body in the levels.

**Feat: Ice Arrows.** Adult Link wins Zora's Domain on any difficulty: `feats` bit 1 in `survivors_progress.ini`. The
next visit to the Chamber shows "Ice Arrows unlocked for adult Link" at the top for 8 s.

Where it is (all not tested in play):
- `host/survivors_levelup.c`: `ups[]` rows `hookshot`, `bow`, `fire`, `ice` (after `nayru`); `lv_offered` (age, perk, feat
  `UNLOCK_ICE_FEAT`) is used by `lv_pool` and the Armed Start pick; `lv_perk_of` gives the Hookshot the boomerang perks and
  the Bow the seed perks; Shot Damage also raises both. Fire and Ice Arrows are bow upgrade cards (2026-12-16; `stick_fire` is now always 0).
- `host/survivors_relics.c`: `relic_hookshot` (out and back in 0.4 s, hits along a 0.6 m-wide line), `relic_bow` (an arrow cone, each through its line;
  a 0.15 s flight; Fire and Ice Arrows add burn and slow, `survivors_relics_slow`). Screen data: `relic_hook`, `relic_bolt`, `relic_bolt_ice`.
- `host/survivors_shop.c`: `adult_cards[]` and `shop_card()` (the adult names); `shop_list` drops cards of the other age.
- `host/survivors_levels.c`: `survivors_adult`, `survivors_age_ok`, `survivors_feat_ice_arrows`, the feat in
  `survivors_level_won`, `survivors_feat_note` (called by `survivors_hud.c` in the hub).
- `gpu/vk/vk_menu.cpp`: `draw_survivors_note` (the gold line), the chains and arrows in `draw_survivors_relics`, the Fire
  Arrow picture on the orbit. `MKWVK_API_VERSION` 31 (`stick_fire` to `hub_note_alpha`). New icons in `vk_imgui.cpp`:
  `Item_Hookshot`, `Weapon_Range_Bow`, `Item_Arrow_Fire`, `Item_Longshot`, `Item_Quiver_Medium`, `Item_Arrow_Normal`.

To check in play: adult Link's cards and Saria's names; the chains and arrows on screen; the Ice Arrows win and its
line; that young Link has no Hammer or Light Arrows card. Not known: whether ranks young Link bought on the Hammer or
Light Arrows cards before this change are still counted (they are young Link's ranks; his cards no longer show).

## Build order

1. Progress and levels: the progress file, tokens, medallions, levels that open in order, the four difficulties.
2. Upgrade pages (with all the Easy upgrades). 1 and 2 belong together: money is no use without a shop.
3. New upgrades: hearts, revive, reroll and the rest.
4. Characters: unlocks and a play style each.

- **Progress file:** `survivors_progress.ini` beside the saves, separate from the game save (each run replaces that
  with a fresh copy). Written at each pickup, win and purchase.
- **Problems to solve first:** only Lost Woods has a boss room (Gohma); in other levels the boss comes at 10:00. Some
  bosses do not die properly (`survivors.md`, "Bosses that do not finish dying"): give the medallion when the boss's
  life reaches 0. A first pickup can show a "You got..." box: turn it off for tokens and medallions.
- Sage NPCs: actor files found for Saria, Darunia, Ruto, Impa, Nabooru; no standing Rauru (only his cutscene
  animations). Plan: they just stand; the host notices Link near them and shows its own prompt (as the weapon chests do),
  so their story talks never start. Making story characters stand there is not tried yet.

## Keeping progress and going back to the Chamber (design 2026-12-04; built the same day, not played)

Why: a run must end in the Chamber, with what was earned kept, so the player can spend it. The game save cannot keep
it: every level start and every death copies a clean save over `Hyrule Survivors\saves\run` (`survivors_levels.c`).

- **Progress lives in our own file, not the game save.** `survivors_progress.ini` in `triforce-game\Hyrule Survivors` beside the
  `saves` folder: tokens, the six medallions, upgrade ranks, open levels, beaten difficulties per level,
  unlocked characters. Written at each pickup, win and purchase, so a death, a quit or a crash keeps what was written.
  Each write goes to a new file that then replaces the old one, so a crash mid-write cannot spoil it.
- **Each run starts from the clean level save;** our code adds the bought upgrades at the start (no game save is
  written to keep them).
- **No teleport-and-save.** A save made after a level would carry the run's hearts, rupees and story flags into the
  Chamber, and the currencies would still need a place of their own.
- **The way back is a load of the Chamber save** (`Hyrule Survivors\saves\chamber`), through the same no-title load the portal
  uses for a level (`survivors_hub_load`). Untested: that load started from inside a level, and from the Game Over screen.
- **Win:** the Chamber load. Proposal, not decided: a results screen (what was earned) first.
- **Death, Game Over (the user's choice, 2026-12-04):** the button Continue becomes **Retry** and does what Continue does
  now (the level again from its start, `survivors_death.c`). **Quit** goes to the Chamber instead of the title. How to
  change the button's text is not found yet.
- **Quitting a level by choice:** a "Return to Chamber" item in the pause menu, the same Chamber load. Tokens and
  medallions already picked up are kept (they are in the file already).
- **The people in the room:** the map holds all of them (`make_chamber.py`); the host hides the ones the progress file
  has not opened yet.

Left to the builder: the file's key names; the results screen's look; where the pause menu item goes.

As built (2026-12-04; tests pass, nothing seen in the game yet):
- `host/survivors_progress.c`: the file, loaded at the first Survivors start (`survivors_progress_use`). Nothing earns
  into it yet: tokens and medallions are the next plan's.
- `survivors_chamber_ask(at_ns, why)` (`host/save_files.c`): one Chamber load at a time; from a level through the portal's
  Load (`survivors_hub_load`), from the title through the Survivors tab's load. A win's ask is dropped if Try Again
  started the run again first. While the load from a level is under way the level stays an arena and the hub's own
  `!banc` waits; if the load fails (or has not arrived in 30 s), the `!banc` takes Link to the Chamber instead.
- Win: both "run won" places in `survivors_waves.c` ask 5 s later (not an endless field).
- Quit at the Game Over, or any other way back to the title from a level: the title shows for a moment, then the
  Chamber loads (`survivors_level_end`). The hub's own run still goes to the title.
- **No "Return to Chamber" button:** the game's pause menu already has Back to Title (`PlusMenu.module.ainb` names
  `ConfirmationBackToTitle`; read, not played), and the title now leads to the Chamber.
- **The Game Over button already says "Try Again"**, not "Continue" (USen `LayoutMsg/GameOver_00.msbt`, read, not seen).
  Its help line says "Continue from last save." Not changed: the user's call.

## The hub as built (2026-12-03)

Seen in play by the user unless marked.

- **Straight in:** the Survivors tab asks for level `SURVIVORS_HUB` (`gpu/vk/vk_menu.cpp` `survivors_open`); the save
  `Hyrule Survivors\saves\chamber` (map written as `SageRoom`, hand-edited; method in `triforce-tools\save_tools\make_chamber_save.sh`)
  loads straight into the Chamber. Without it the first level's save loads and `survivors_hub_tick` sends Link on with
  `!banc SageRoom SageRoom_MeetRauru Dm_SY_BancChangeArrive child` (`adult` in place of `child` when the character is
  adult Link, since 2026-12-06).
- **Bigger room with a floor:** mod `triforce-game\mods\survivors-chamber` from
  `triforce-tools\survivors_tiles\make_chamber.py`: the two floor models scaled 3x on x and z, the other actors moved 3x
  out, collision with the drawn floor's own heights (`floor_mesh.py`; not played yet), flat at y 100 outside the platform to +-101.5 m (the game's room has collision only under the Triforce circle).
- **Invisible wall:** `host/survivors_hub.c` `hub_edge`, a hexagon 21.5 m to its sides (`hub_radius` in
  `triforce_survivors.ini`); falling 8 m under the floor puts Link back at the centre.
- **Safe arena:** top-down camera and twin-stick as in a level, but `survivors_hub_live` turns off enemies, waves,
  auto-attack, chests, pots and the XP bar.
- **Warp portal (written 2026-12-06, not built, not played):** the Level Select object is the game's warp portal
  `Obj_WarpPoint_A_01` (`SV_PORTAL_ACTOR`, `survivors.h`), the actor the 10:00 boss-room exit uses. `hub_portal`
  (`survivors_hub.c`) makes it at (0, 99.962, -6) at each arrival. The arena's interact press within 3 m opens the Level
  Select in play (`HOS_OPT_SURVIVORS_PICK`, vk_api.h). Walking into it does nothing. It replaces the gossip stone, so
  the stone's talk patch is gone. Not known: whether the portal shows in the Chamber map, and how it looks under the
  top-down camera.
- **Choosing a level at the portal:** `survivors_level_start` copies the level's save, then `hos_sv_main_pick`
  (survivors_hub.c) makes the game's Main script run the pause menu's own Load script. No teleport and no fake buttons.
  Details: wiki `sequence-load.md`. **Not played yet.**

- **The room's people (in the mod, not played):** placed in the map itself (`make_chamber.py` `PEOPLE`, written into
  the mod's `SageRoom_Dynamic`), so the game loads them with the room: no run-time create, no popping in (the user
  asked for this, 2026-12-03). All of them for now (no progress file yet, so the room is a finished game's). The six
  sages on their medallion spots, from the all-sages cutscene `Dm_SageRoom_0010` (wiki `chamber-hub.md`), 3x out for
  the bigger floor (about 14.7 m from the centre): Rauru (Light) at -z, Saria (Forest) and Darunia (Fire) on +x, Ruto
  (Water) at +z, Nabooru (Spirit) and Impa (Shadow) on -x. No playable characters stand in the room for now (Link is
  the only one); their ring, 6 m out in line with the sages, is noted in `PEOPLE` for when they are chosen. The cursed Skulltula child (`Npc_SkullChild_001`) is at (11, 0). All turned to face the centre
  (a guess: forward +z). Placed without the story flags (`Presence`) the game's maps give them. Swap or remove one by
  re-running the tool: `CHAMBER_PEOPLE="rauru=-,skulltula=Npc_SkullDad"`, or `CHAMBER_PEOPLE_OFF=1` for nobody; no
  build needed, only the mod changes. Later, when sages appear as their medallions are won, the map holds all of them
  and the host will need to hide the ones not earned yet (or one map file per stage). Unknown: whether the
  cutscene-only actors (`Dm_Npc_Hylia_Rauru`, `Dm_Npc_Hylia_Impa_Adult`, `Dm_Npc_Gerudo_Ganondorf`) stand on their
  own; whether the story NPCs start their talk at A; whether the Skulltula child shows as the spider (its pack has
  the man and the spider models). The game's own child Saria from the map is still there, 87 m out past the edge.

## Sages earned by a win (2026-12-05, built, not played)

- A level won (`survivors_chamber_ask` with "won", `host/save_files.c`) calls `survivors_level_won`
  (`host/survivors_levels.c`): it sets `beaten.<level>` in `survivors_progress.ini` (the bit of the difficulty played).
- Nobody stands in a new save's room (2026-12-07, compiled, not built or played). Saria needs Lost Woods won, Darunia
  Death Mountain, Ruto Zora's Domain, Impa Bottom of the Well, Nabooru Desert Colossus, Rauru Hyrule Field. The Gold
  Skulltula stands once a token was picked up in a run (`survivors_token_found`, `survivors_perks.c`: the progress
  file's `feats` bit 2, or `tokens` above 0). A sage or the Skulltula that does not stand has no page (`sage_here`,
  `survivors_shop.c`).
- `make_chamber.py` writes the room's map once per set of these 7: 128 files in
  `triforce-game\mods\survivors-chamber\sages\SageRoom_Dynamic_<nn>.bcett.byml.zs` (bit 0 Saria, 1 Darunia, 2 Ruto,
  3 Impa, 4 Nabooru, 5 Rauru, 6 Gold Skulltula; 127 is the mod's own map, all of them). A build from before
  2026-12-07 reads only bits 0 to 4, so with these files it shows no Rauru and no Skulltula.

## Levels locked in order (2026-12-07, compiled, not built or played)

- A level is open when it is the first of `survivors_levels[]` (Lost Woods) or the level before it in that list is won
  on any difficulty: Lost Woods, Death Mountain, Zora's Domain, Bottom of the Well, Desert Colossus, Hyrule Field
  (the user's order, 2026-12-08; the Level Select shows them in it, left to right from the top left).
  `unlock_all=1` opens all.
- Host: `survivors_level_open` (`survivors_levels.c`). A locked level's hub portal is not made
  (`survivors_level_portals_tick`; log `locked, not made`), so it has no picture, music, press or walk-in. A new save's
  room shows the Lost Woods log, and the middle warp portal.
- Menu: `survivors_level_locked` (`vk_menu.cpp`, from `HOS_OPT_SURVIVORS_BEATEN`). A locked card says
  "Locked. Win <the level before> to open it.", and Confirm does nothing on it. The whole card is
  under a black cover (alpha 185), the cursor does not go on it and the mouse cannot choose it (2026-12-08, not seen).
  A blurred picture was tried the same day: the user did not want it.
- The pedestal needs the first three levels of the list won (`PEDESTAL_LEVELS`): Lost Woods, Death Mountain, Zora's
  Domain.
- The pause menu shows the token picture (`MapIconCollectSkullSign_00`, as the hub's bar) and the tokens held, right of
  the info line (`pause_tokens_held`, `MKWVK_API_VERSION` 37). The user did not want words or a per-run count.
- `swing_damage` in `triforce-game\Hyrule Survivors\triforce_survivors.ini` was 5000 (a test value); now 20, the code's default.
- `survivors_sages_romfs` (`host/survivors_hub.c`, asked before the mods in `host/nn_fs.c`) serves the file for the
  sages earned. Log: `survivors: hub: sages earned <nn>`. Not known: whether the game reads the map again at each
  Chamber load, or keeps it from the first.

## Level stats on the difficulty page (2026-12-06, written, not built, not played)

Asked by the user: the level's name and its stats on the difficulty page. Code: `host/survivors_stats.c`.

- **Kept** per level and difficulty, for the account (not per character), in `survivors_progress.ini`:
  `best.<level id>.<difficulty>=` seconds (written only after a win), `longest.<level id>.<difficulty>=` seconds,
  `runs.<level id>.<difficulty>=` and `won.<level id>.<difficulty>=` counts. Difficulty 0 Normal, 1 Heroic, 2 Master.
  An old file without these keys reads as no stats; a stat key for a level or difficulty this build does not know is
  kept as it was.
- **A run starts** at a level's start (`survivors_level_start`) and at each Continue after a death
  (`survivors_death.c`). The Chamber is not a run.
- **A run ends** once: at a win (`survivors_level_won`), at Link's death, at the pause menu's Return to Chamber, or at the
  next start if none of these came first. The clock taken is `survivors_run_seconds()` as last read while the run was
  open (`survivors_stats_tick`, each frame after the waves). In a boss room that clock stands still from the portal on,
  so a win there takes the time Link stepped through the portal.
- **Sent** as `HOS_OPT_SURVIVORS_STAT` (432): `level << 26 | difficulty << 24 | kind << 22 | value`, kind 0 best, 1
  longest, 2 runs, 3 won; at most 16 levels, 4 difficulties and a value of 2^22 - 1 (a larger one is sent as that).
  Sent at each level start (with the beaten bits) and after each run's start and end.
- **Shown** in each open difficulty's box, a column 760 units in from its left edge: "Best time 12:34" (or "Not beaten
  yet"; "Best time --:--" when the difficulty was beaten before the stats were kept) at y + 85, "Longest run 08:10" at
  y + 165, "Runs 7, won 2" at y + 245. A locked difficulty shows its "Locked" line and no stats.
- No enemies-defeated count: the code keeps no per-run count of enemies defeated.

## Sages in a T-pose (2026-12-06, built, not seen)

- Seen by the user: some sages stood in a T-pose, Saria one of them.
- Cause (read): `Npc_Kokiri_Saria_Adult`, `Dm_Npc_Hylia_Impa_Adult` and `Dm_Npc_Hylia_Rauru` are cutscene-only packs. Their
  AI is `Dm_Npc_Base.root.ainb`, which plays no animation, so the model stays in its bind pose. Darunia, Ruto and Nabooru
  have the full NPC AI.
- Saria is now `Npc_Kokiri_Saria_Child` and Impa `Npc_Hylia_Impa_Child` (`make_chamber.py` `PEOPLE`): the same model, AS and
  animations as the adult packs, with the full NPC AI. The game's own Chamber map already places `Npc_Kokiri_Saria_Child`.
- Rauru has no standing pack. `triforce-tools\survivors_tiles\make_rauru_pack.py` (run by `make_chamber.py`) writes
  `mods\survivors-chamber\romfs\Pack\Actor\Dm_Npc_Hylia_Rauru.pack.zs`: the townsman pack `Npc_Hylia_MU_Default` with
  Rauru's files over it, and an ActorParam that keeps Rauru's model, physics, cloth and name, takes the AS
  `Npc_Hylia_MU_001` and adds the animations `Npc_Hylia_MU_001_Animation` (`Def_Wait`). Rauru's bones match those
  animations (all but `Eye`). The pack is served only while Survivors plays; his cutscenes in the normal game keep the
  game's pack.
- First try (seen 2026-12-06): Saria and Impa stood; Rauru was missing, with no error in the log. That pack kept Rauru's
  cutscene physics (no character controller, no physics blackboard). Second try (not seen): the physics and body of the
  townsman `Npc_Hylia_030_Child` (`Npc_Hylia_MU_Rauru_Stand` files), with Rauru's cloth, helper bones and look IK.
- Second try (seen): Rauru stood, but squashed: `MU_001`'s bones are about a third of Rauru's length (an animation's
  bone translations replace the model's). Third try (not seen): `Npc_Hylia_MU_003` (body of `Npc_Hylia_047_Child`), the
  closest bone lengths of every NPC `Def_Wait` (2.6 cm a bone on average; the woman set `Npc_Hylia_WF`, the lost dog's
  owner's type, 5.0 cm). Seen: he looked right but sat (`MU_003` is the Zora's River man who rests; its `Def_Wait` bends the knee
  75 degrees). Fourth try (not seen): `Npc_Hylia_MS` (body of `Npc_Hylia_MS_Default`): 3.0 cm a bone, knee 10 degrees
  (Rauru standing in `Dm_SageRoom_0010`: 7). Seen: he stood, but as a soldier (`MS`: a spear held, a hand on the hip; arms 40 degrees off
  Rauru's own pose). Fifth try (not seen): `Npc_Hylia_MM` (body of `Npc_Hylia_MM_Default`), picked by bone lengths and
  by the joint angles of `Def_Wait` against Rauru standing in `Dm_SageRoom_0010` (arms 6 degrees off, legs 16, body 9;
  bones 4.1 cm). Seen: he stood hunched, hands behind his back.
- Sixth try (not seen): his own idle. `make_rauru_pack.py` `stand_anim` writes
  `mods\survivors-chamber\romfs\Model\Dm_SageRoom_0005_Npc_Hylia_MU_Rauru.anim.bfres.zs`: the game's file with its loop
  `C01-Npc_Hylia_MU_Rauru-A-Loop` renamed `Def_Wait` in place and the FSKA name index rebuilt. That project is listed first
  in his AnimationParam, before `Npc_Hylia_MM_Animation` (whose `Def_Wait` also exists: which one wins is not known). The
  file keeps the cutscene file's name, so no new path is needed; only the Survivors mod serves it. Mod files are listed
  when the game starts, so a new mod file needs a restart.
- Seen: still hunched. The log shows the new file served (Model/Dm_SageRoom_0005_Npc_Hylia_MU_Rauru.anim.bfres), so the
  game took MM's Def_Wait over the first project's. Seventh try (not seen): MM's animations taken out of his
  AnimationParam; only his own two projects are left. Any AS state other than Def_Wait has no animation now.

## The sages' upgrade pages (2026-12-05, built, not played)

- `host/survivors_shop.c`. The interact press (A) within 3.5 m of a sage who stands in the room opens that sage's page.
  `survivors_hub_pad` takes A away from the game there, so the sage's own talk does not start.
- The page is the level-up cards with `lv_kind` `MKWVK_SURV_PICK_SHOP` (`MkwVkSurvivors` got `shop_have`, `shop_cost`,
  `shop_title`, `shop_max`; `MKWVK_API_VERSION` 27). A buys the next rank; X removes one (its price back); Y twice within
  3 s resets every sage's upgrades (all medallions back); B closes. Rank n costs n x the card's `price` of that sage's medallions. Each card
  has its own rank limit (`max`); 0 is no limit (Sharp Shots, Blast Power, Executioner, Boss Slayer), the rest 3.
- Ranks are kept per character. For the first roster character (Link) the key is `upgrade.<16 + medallion * 8 + card>`
  in `survivors_progress.ini` (medallion order: Forest, Fire, Water, Shadow, Spirit, Light). For any other roster
  character it is `upgrade.<character id>.<16 + medallion * 8 + card>`, for example `upgrade.zelda.17`. Only ranks above 0
  are written. A key with an unknown character id is not read and is written back as it was. Slots 0 to 15 are kept for the
  token upgrades. Buying, X, the Y reset and the perks use the set of the character playing.
- The cards are the "Easy" upgrades above, except "Big Blast": the bomb's blast is the game's own and no code changes its
  size yet, so Darunia sells "Quick Fuse" (bombs and Din's Fire come back sooner) in its place.
- **Effects (built, not played):** each card in `sages[]` (`survivors_shop.c`) lists up to 2 effects `{PERK_*, amount a
  rank}` and its rank limit `max`. `survivors_perk(PERK_*)` adds up every bought rank times its amount, whatever sage or card
  bought it. To change what a card does, change its `fx` and text; to add an effect, add a `PERK_*` in `survivors.h` and
  read it where the stat is used. Where each is read:
  - `lv_apply_stats` (`survivors_levelup.c`), rebuilt from the base settings each frame: sword damage, reach, speed;
    pickup range; pot hearts and pot count; start chests; card choices (level up and chest).
  - `lv_fire`, the weapons' timer, `lv_shot_strike`, `survivors_item_power`: weapon count, range, cooldown; shot damage;
    item damage. Bombs and Din's Fire hurt through the game's own damage, so they share `PERK_BLAST_DAMAGE`.
  - `survivors_combat.c` `sv_perk_mult`: critical hits (double damage), executioner (under 30% life), boss damage (a
    mini-boss or boss, or anything in a boss room). Applied to the sword, thrown and shot hits, and the game's own damage.
  - `lv_give_start`: start weapons (random, not owned yet); random level-up upgrades at the start, no picking (Head Start: 2 a rank; the level stays 1).
  - `pot_drop` (`survivors_loot.c`): better rupees.
  - Log at each run start: `survivors: shop: this run's upgrades, character <id>: ...`.
- The hub's HUD shows the six medallions held, top right, now only on a page or after X (see below) (`survivors_shop_wallet`, `hub_on`/`hub_medallions`;
  `draw_survivors_medallions` draws the game's `DataFileImportantIcon_03` to `_08`). Hidden while the menu is open (the Level
  Select), once a load out of the hub is asked (`survivors_hub_leaving`), and while the game loads a map (`hos_oot_map_loading`).
- A win gives that level's medallion (`survivors_level_won`): 2, 3 or 5 for Normal, Heroic or Master, and 1 more the first time that difficulty is beaten on that level.
- Log: `survivors: shop:`.

## Medallions on show, and the token shop (2026-12-06, built, not played)

- **The medallion bar shows only** while an upgrade page is open, or after the north button (X; Y on an Xbox pad; Space on
  the keyboard) in the Chamber. X shows it, X again hides it; it is hidden again when the Chamber is left. In the Chamber
  X no longer reaches the game. The bar now starts with the tokens held (icon `MapIconCollectSkullSign_00`).
- **The Gold Skulltula's page** (the Skulltula child at (11, 0), always in the room): A within 3.5 m opens it, as a sage's
  page; A no longer starts the child's talk. The same keys as a sage's page; Y twice resets the token upgrades only (a sage's
  page resets only the sage upgrades). Rank n costs n x the card's `price` in tokens (`docs/survivors-shop-costs.md`).
- **48 cards** (44 on 2026-12-06 built, not played; 4 weapon cards added the same day, written, not built or run). The list and the pictures are `shops[]` in `survivors_shop.c`. No card is in
  two shops. Token cards use `upgrade.64` and up (`SURVIVORS_UPGRADES` 96).
- **Locked cards** (2026-12-07, written, not built or played): every card shows. One that cannot be bought yet is dimmed,
  has no rank number, and says "Locked: " and why in place of its price (`shop_why_locked` in `survivors_shop.c`, sent as
  `MkwVkSurvivors.shop_lock`, `MKWVK_API_VERSION` 36). A does nothing on it (log `survivors: shop: <card> is locked`).
  - The other age: "Adult Link only" (Megaton Hammer, Light Arrows for child Link).
  - `needs` not bought and no rank: "Needs Rauru's Spin Attack" (Spin Cooldown, Spin Damage), "Needs Impa's Roll Attack"
    (Roll Damage, Roll Knockback). A card with a rank is not locked, so X can still remove it.
  - Before: the user saw sages with 4 cards (the age cards were hidden). Until the change before that, `needs` cards showed
    and could be bought.
- Every page (sages and the Skulltula) is a grid 3 cards across (`SURVIVORS_SHOP_COLS` in `gpu/vk/survivors_select.h`),
  each card 1080 x 357 layout units (1.7 x the old 636 x 210 grid card, the text with it); the d-pad moves in the grid. The
  window is 900 high from 478. A sage's 5 cards fit (3 + 2, centred). The Skulltula's 18 (6 rows) scroll: the chosen row
  stays in the middle, clamped at the first and last rows; the scroll eases to it (each frame 14 x the frame's seconds of the gap, at most all). The rows cut by the
  window's edge fade out over 200 units at that edge (only while there are more cards that way). Written 2026-12-07, not
  built or played. Before: 5 x 4 grids at one size (the user: the cards did not fill the area), and before that a sage's
  page was one row of 6 that scrolled.
- Remove and Reset all show the game's icons for the Switch X and Y (`ui::kButtonX`, `ui::kButtonY` in `vk_ui.h`: the
  pad button bound to each, so a PlayStation pad shows its own), no longer the letters "X" and "Y" in a box (the user read
  both Buy and Remove as X). The keyboard and a pad without the icon font still show the letters.
- Gold Skulltula: Attack Speed, Attack Damage, Attack Range, Item Damage, Pickup Range, Max Hearts (+1 heart a rank),
  Move Speed, Token Drops, Reroll, Skip, Banish, Roll Cooldown, Roll Charges, Roll Speed, and the 4 unlocked cards (18).
- Sages, 5 each (2026-12-07): Saria: Extra Seed, Extra Boomerang, Shot Damage, Stun, Deku Stick. Darunia: Extra Bomb,
  Blast Damage, Blast Cooldown, Megaton Hammer, Bombchus. Ruto: Hit Protection, Revive, Emergency Heal, Nayru's Love,
  Escape. Impa: Critical Hits, Executioner, Freeze, Roll Attack, Deku Nuts. Nabooru: Extra Chest, Extra Choice, Boss Chest,
  Reflect, Boss Damage. Rauru: Item Cooldown, Head Start, Armed Start, Spin Attack, Light Arrows. For child Link the
  Megaton Hammer and Light Arrows show locked.
- The 2026-12-07 move (the user asked for the same count at every sage): Escape from Saria to Ruto (it saves Link, as
  Ruto's other cards), Deku Nuts from Saria to Impa (Sheik's Deku Nut flash), Boss Damage from Rauru to Nabooru (with Boss
  Chest), Bombchus from the Skulltula to Darunia (bombs; 15 tokens became 3 Fire medallions, the unlock price). Before:
  Saria 7, Darunia 4, Ruto 4, Impa 4, Nabooru 4, Rauru 6, Skulltula 19. A rank's `upgrade.<n>` number is its place in the
  list, so the move changed the numbers of the moved cards, of Rauru's other cards and of the Skulltula cards after
  Bombchus. No progress file had a bought rank then (`triforce-game\Hyrule Survivors\survivors_progress.ini`: medallions and tokens only).
- The weapon unlocks sell one rank: a weapon in the level-up and chest cards (`survivors_levelup.c` `UP_HAMMER`, `UP_NUTS`,
  `UP_ARROWS`, `UP_NAYRU`; code in `survivors_relics.c`; see "Four more weapons" in `survivors.md`).
- How each works (`host/survivors_perks.c` unless named):
  - Tokens: the pouch count of `Item_Token_Gold` is read every 0.5 s in a run; each rise is added to `tokens` in the
    progress file. A boss or mini-boss drops 1 token (`Obj_Token_Gold`); other enemies 0.4% each. Token Drops raises that
    and `pot_token`. Not verified that a picked-up token raises the pouch count.
  - Roll: 1 roll, back in 1.5 s (`survivors_ui.c` `ROLL_REFILL`). Pips at the bottom of the screen. Roll Charges, Roll
    Cooldown, Roll Speed and Move Speed change it (`survivors_speed_percent`, in `oot_player_speed`).
  - Spin Attack: every 6 s, every enemy within 1.3 x the sword's reach takes the sword's damage; a ring shows. Link does not
    turn.
  - Roll Attack: enemies within 1.8 m during a roll take half the sword's damage, once a roll. Knockback pushes their body.
  - Stun and Freeze: the enemy's body speed is set to 0 each frame. Not verified that this stops its walk.
  - Max Hearts, Revive, Hit Protection, Emergency Heal: `PlayerStatus.Life` and `MaxLife` set by the host. Revive sets
    life back the frame it reads 0; not verified that the game's Game Over does not start first.
  - Escape: Link is put 12 m away from the enemies once a run, at 1/4 life. Not verified that the spot has floor.
  - Deku Stick and Bombchus: weapons in the cards (`survivors_levelup.c` `UP_STICK`, `UP_BOMBCHU`), offered only once
    bought. Reroll X, Skip Y, Banish B on the cards. Boss Chest: a boss's chest shows more cards (`survivors_chests.c`).
  - Reflect: an enemy shot near Link is set to the game's shoot state 4 (Reflected).
- **Card pictures** (`sv_icon_name` in `vk_menu.cpp`): inside one group no two cards share a picture (the 30 sage cards,
  the 18 Gold Skulltula cards, the 20 level-up cards; the four adult weapons since 2026-12-06 show the Hookshot, the
  Fairy Bow, the Fire Arrow and the Ice Arrow; Ice Arrow is also the Freeze sage card's, which the rule allows). The four new weapons took the Hammer, Deku Nut, Light Arrow and
  Nayru pictures, so Executioner now shows the Master Sword (`MKWVK_SVI_DAMAGE`), Stun the Ocarina of Time, Boss Damage
  the Biggoron Sword (`MKWVK_SVI_REACH`) and Hit Protection the heart container (`MKWVK_SVI_HEART`); a sage or Skulltula card may share one with a level-up card. None
  is drawn by hand. Each is a game icon (`romfs\UI\Tex\Icon`, preloaded in `vk_imgui.cpp`) or a game 3D model drawn once
  into a picture at start (`vk_survivors_models.cpp` `kItemFiles`: Heart Container, the Shadow Temple blade (Spin Damage), the Kokiri Sword over the spin attack's arc mesh
  `Glow_Shape_Attack_00_FullCh` from `Effect/static` (Spin Attack; format in `notes\ghidra\vfx3-effects.md` of the main clone),
  the rolling boulder). The game has no flat heart container or spin picture.
- `unlock_all=1` in `triforce_survivors.ini` (debug): every one-rank card counts as bought; the progress file is not changed.
- `MkwVkSurvivors` got `hub_tokens` to `roll_fill` (`MKWVK_API_VERSION` 29).

## The Master Sword pedestal (2026-12-06; seen in two runs, before and after fix round 3; fix round 4 not run)

Once Lost Woods, Death Mountain and Zora's Domain (the first three levels) are beaten, the Master Sword's pedestal stands in the Chamber, and
using it swaps to adult Link. It stands at the spot that mirrors the Gold Skulltula's across the line from the middle to
Rauru. Code: `host/survivors_pedestal.c`. Log: `survivors: hub: pedestal` and `survivors: hub: age`.

- **When:** at each arrival in the Chamber, if `beaten.lostwoods`, `beaten.deathmountain` and `beaten.zorasdomain` (the
  first three of `survivors_levels[]`) are all non-zero (any difficulty), or `unlock_all=1`.
- **Where:** x -11, z 0 (`pedestal_at`). The Gold Skulltula's spot is (11, 0) (`shops[SKULL].at`). The floor there is
  99.931 (`PEDESTAL_FLOOR`, `floor_at(-11, 0)` in `make_chamber.py`), flat within 1.5 m. 10.5 m from the edge wall.
  Nabooru's spot is 6.8 m away, Impa's 7.6 m, the portal 12.5 m, the middle (the start point and where a fall puts Link
  back) 11 m.
- **Only the top block shows.** The model (`Obj_TimeTemple_A` / `Obj_TimeTemple_MasterSwordBase_A_01`, read
  2026-12-06) is 12.1 m by 14.4 m and 1.49 m tall: tiers whose tops are at model y 0.18, 0.36, 0.55, 0.74 (12 m wide),
  0.91, 1.08 and 1.262 (4.7 m by 5.4 m), and on top the block with the sword's slot (shape `pCube3807`): y 1.246 to
  1.488, x -0.405 to 0.405, z -0.265 to 0.233. The room's water film (`water_07` in
  `Land_SageRoom_Base_A_02`) is at 100.072 there, 0.141 m over the stone (99.931). The pedestal is made at y
  100.072 - 1.292 = 98.780, so the top tier is 0.03 m under the film (100.042), the block's bottom 0.046 m under it
  (100.026) and its top 0.196 m over it (100.268). The top tier (4.7 m by 5.4 m) is then 0.111 m over the stone, between
  the stone and the film (the review's count with `triforce-work\pedestal_measure\floor_cover.py`: 414 of 418 points of
  it are over the stone from base 98.70 up). Whether the film hides it: not verified; if the film is see-through, the
  tier shows under it as a plate. The lower tiers are under the stone.
- **What:** `Obj_TimeTemple_MasterSwordBase_A_01`, made with `survivors_create_turned`, turned 180 degrees about up
  (`PEDESTAL_YAW`). The block's long side then lies along x, toward the middle. A turn of 180 degrees gives the same
  3 x 3 whether the game reads the 9 floats as rows or as columns.
- **The sword:** `Land_HrlCity_MasterSword`, the sword seen in the child Temple (`Obj_TimeTemple_MasterSword_A_01` has
  no model: it is the Temple's A-press point, "pull out" when child, "put in" when adult). Model (read): one bone with
  no turn; the blade lies along local +z, tip at z 1.089, guard (0.34 m wide along local x) at z 0.03 to 0.18, pommel at
  z -0.215. The model's origin is in the grip, just under the guard.
  - **The create's turn is not used for this actor** (seen, 2026-12-06): with the turn (0, -90, 90) and then (-90, 0, 180)
    in the create parameters, the user saw the sword lying flat over the block both times. The second turn points the
    tip down whether the game reads the 9 floats as rows or as columns, so the game does not use them here (computed from
    the two runs). Why: not known; the game's code was not read.
  - **Now:** it is made with `survivors_create` (no turn) at the pedestal + (0, 2.233, 0.012) = (-11, 101.013, 0.012).
    Each frame in the hub, `sword_stand` (`host/survivors_pedestal.c`) finds it again (`survivors_actors_named`, within
    1 m), looks up its model's bone matrices again (`sv_model_worlds`, `host/survivors_xp.c`), and writes its one bone's
    world matrix: the turn `pedestal_sword_turn` (default -90, 0, 180 degrees, Rz Ry Rx: rows (-1 0 0, 0 0 -1, 0 -1 0),
    tip down, guard along x, along the block's long side as in the Temple), taken back through the actor's own rotation
    (`+0x328`, rows; identity when it is not a rotation), and the place (0, `pedestal_sword_up`, 0) through the same.
    Rupees showed bigger with the same kind of write (seen 2026-12-02, `survivors.md`). That it turns the sword: not seen.
  - It writes nothing while the pedestal is not made, while the pedestal's own map change runs or the game loads a map,
    when the model has other than 1 bone, or when a column of the matrix is not 0.01 to 50 long.
  - Heights with the pedestal at 98.780: the sword's origin 101.013; tip 101.013 - 1.089 = 99.924, 0.102 m under the
    block's bottom (100.026), inside the sunk top tier (top 100.042); the guard's blade side 101.013 - 0.18 = 100.833,
    0.565 m over the block's top (100.268); pommel 101.228. The same as in the Temple (`Market_Child_Dynamic`: the sword
    2.233 m over the base).
  - Log: `survivors: hub: pedestal: sword ... before the turn` (the bone's columns and place, the actor's rotation and
    place) and `... a frame after the turn` (the tip's column as read back, and as written).
  - The model's bounding sphere is not made again after the turn (not verified either way); if the game culls by it, the
    sword could vanish near a screen edge.
  - A `Land_` actor made at run time is only its model (see "Props" in `survivors.md`): the sword may show dark. Not
    verified.
- **Keep-out:** the pedestal has no collision once made at run time (Link walked through it, seen 2026-12-06). Each frame
  in the hub, `hub_edge` (`host/survivors_hub.c`) asks `survivors_pedestal_keep_out`: Link closer than 0.884 m to the
  pedestal's centre (the block's half diagonal 0.484, and 0.4 m for Link, a chosen number) is put on that circle, away
  from the centre (toward +x when on it). Only while the pedestal is made. The hexagon wall is applied after, to the same
  spot, and Link is put once a frame, so the two cannot push him back and forth; the circle is 9.6 m inside the wall.
- **The press:** the arena's interact press (A) within 3 m of the pedestal, flat. When a sage, the Gold Skulltula (3.5 m
  reach) or the portal (3 m) is also within reach, the nearer one takes the press: exactly one acts
  (`survivors_pedestal_nearer`, `survivors_sage_distance`). The pedestal does nothing while a page is open. Within 3 m, A
  does not reach the game (`survivors_hub_pad`). The pedestal's own pack has no AI and no A action.
- **The swap:** Link becomes Adult Link, Adult Link becomes Link (`survivors_character_set`, `survivors_levels.c`). Then
  the hub's own map change is asked again with the new age: `!banc <hub_banc> <hub_start> <hub_arrive> adult` (or
  `child`). The host sets the game's `Sequence_IsChildhood` before it asks (`hos_main.c`, the crawl's `!banc`); the Cheats
  page's age switch does the same. Not known: whether the game then loads adult Link in the Chamber.
- **Arriving again:** after its map change (the game's map load seen, or a new Link), the hub makes the portal and the
  pedestal again. If the change is not seen in 30 s, the log says so and nothing is made again.
- **The age at each arrival:** the hub reads `Sequence_IsChildhood`. If it does not match the character, the hub asks one
  more `!banc` with the right age (log `survivors: hub: age corrected to <age>`). Only at an arrival that did not follow
  the pedestal's own map change, so it cannot repeat.
- **A level chosen at the portal keeps the character.** The menu's Level Select sends only open characters. While the hub
  runs and the character is one the menu cannot choose (adult Link), `survivors_level_start` keeps him.
- **Adult saves (made 2026-12-06, not yet loaded by a Survivors run).** For adult Link, a level start and a Retry copy
  `Hyrule Survivors\saves\<id>-adult\save\<account>\slot_00` (for example `saves\lostwoods-adult`), and the Chamber uses
  `saves\chamber-adult`. If the folder or slot is missing, the child save is used (log `survivors: level: no
  adult save for <id>, the child save is used`). With the child Chamber save, the age correction above asks for adult.
  In a level with the child save, adult Link plays as a child. The six adult level saves are made by
  `triforce-tools\save_tools\make_adult_saves.sh` (the age switch, each level's teleport, the game's Save; each holds its
  `_Adult` map, and the run's log says `(adult)` for each). The game's Save does nothing in the Chamber, so the adult
  Chamber save is the adult Lost Woods save with the child Chamber save's place and map written in
  (`save_tools\make_chamber_adult_save.py`); the game has not loaded it yet (`save_tools\check_save_loads.sh` loads a
  save and prints the map). The items adult Link holds in these saves are not set by either script.
  The host only reads these folders, as it reads the child ones.
- **Not verified (not run since fix round 4):** that only the block shows, that the bone write stands the sword in it and
  how it is lit, that the keep-out holds Link; that the start point `SageRoom_MeetRauru` puts Link at the map's StartPos; that `!banc ...
  adult` gives adult Link; that the map change is seen; the Character Select page with 7 characters (a fourth row).

## The level portals (2026-12-06; round 4 written, not built, not played)

Six portals round the room's edge, one per level. The middle portal stays and opens the Level Select as before. A level
portal opens the menu straight on that level's difficulty page. Code: `host/survivors_level_portals.c`. Log:
`survivors: hub: level portal`.

- **Where (round 4, 2026-12-06; compiled with `-fsyntax-only`, not built, not played):** each on the line from the
  centre through its sage's spot, 21 to 23.5 m from the centre (the sages stand at 14.8 m, the hexagon's corners at
  24.8 m). Each row of `level_portals[]` names its own actor, place, size, turn (radians about up) and height over the
  floor.
- **What stands there:** a real game object for each level, not the warp portal. Each has its own pack in `Pack/Actor`.
  The create call's turn and scale do nothing for these props (seen), so `portal_stand` writes size, turn and place
  into the model's bone matrix each frame. The turn points the object's front (model +z; the Zora emblem's face, model
  +x) at the room's centre. One model point (`mid_x`, `mid_z`) is put over the row's x, z. `front` is the distance from
  that point to the face toward the centre (model metres); A is pressed within 2.5 m of that face's middle.
  Boxes: all shapes of the model (the first measure of the log read one of its two shapes, so the log reached 9 m from
  the edge to Saria: seen). Pictures of a model from five sides: a scratch script with the same reader (wiki
  `prop-models.md`).

  | Level | Actor | Box in the model (m, x / y / z) | Size | Turn | Height | Point put on x, z | Seen size (m, w x h x d) |
  |---|---|---|---|---|---|---|---|
  | lostwoods | `Land_LostWood_WoodTunnel_A_05` (a hollow log, wide bark end at +z) | -3.74..3.48 / -1.76..6.54 / -11.62..1.07 | 0.72 | -1.0484 | 0 | the wide end's middle (-0.13, 1.07) | 5.2 x 4.7 x 9.1, the tube goes outward |
  | deathmountain | `Land_FireTemple_00_Gate_A_03` (a Fire Temple stone gate) | -4.15..4.17 / -0.06..7.61 / -1.26..1.15 | 0.85 | -2.0903 | 0 | box middle | 7.1 x 6.5 x 2.0 |
  | zorasdomain | `Land_Zora_GateEmblem_A_01` (the Domain gate's emblem) | -0.15..0.15 / -1.21..1.14 / -1.00..1.00 | 1.4 | 1.5684 | 1.695 | box middle | 2.8 x 3.3 x 0.4 |
  | well | `Land_Kakariko_WellParts_A_05` (the well with its roof) | -4.29..4.29 / -1.48..5.96 / -5.57..4.07 | 0.85 | 1.0530 | 0 | box middle | 7.3 x 5.1 x 8.2 |
  | colossus | `Land_SpiritTemple_Statue_B_01` (an Iron Knuckle statue on a base) | -1.14..1.14 / 0..4.63 / -1.28..0.53 | 1.4 | 2.0625 | 0 | box middle | 3.2 x 6.5 x 2.5 |
  | hyrulefield | `Land_LonLon_Gate_A_01` (Lon Lon Ranch's board gate) | -4.60..3.65 / -0.29..6.58 / -0.33..0.34 | 0.7 | 0.0118 | 0 | box middle | 5.8 x 4.8 x 0.5 |

  `Land_Kakariko_Gate_A_02` was the deathmountain object before: a 34 m wall with a tower and an open doorway (its door
  is another actor with no vertex data), 8.5 m wide and 2.6 m tall at size 0.25: seen small and with a gap.
  `Land_DesertColossus_Statue_A_01` was the colossus object before: at size 0.13 most of its parts did not draw (seen;
  at 0.1 it drew whole).
  Height: the emblem's bottom (-1.211) goes on the stone. The others stand at model y 0, as in their maps. If a themed actor is not
  made, the warp portal is made at the spot instead (log `in place of`).
  Live tuning without a build: `portal_<level id>=x,z,size,yaw degrees,up` in the settings file.
- **Light:** the props are dark in the Chamber (wiki `chamber-lighting.md`). The Chamber mod places point lights in
  front of them (`make_chamber.py` `PORTAL_LIGHTS`, 10 lights, intensity 100 to 300). Not played.
- **Music (2026-12-07, not played):** each portal plays its level's music, mixed by the host
  (`host/survivors_portal_music.c`, called from `nn_audio.c` after the Mods screen's music). Silent from 15 m (flat, from
  the portal's x, z), full at 3 m, level = t squared between (`PORTAL_MUSIC_START`, `PORTAL_MUSIC_FULL`,
  `survivors_level_portal_music_want`). A change of level is ramped over 0.5 s. The tunes are read on a thread when the
  hub first goes live, and kept. Log `survivors: portal music`.

  | Level | File(s) |
  |---|---|
  | lostwoods | `BGM_LostWood_0` .. `_7` summed, scaled to the loudest layer's peak |
  | deathmountain | `BGM_GoronCity` |
  | zorasdomain | `BGM_ZoraDomain` |
  | well | `BGM_BottomOfTheWell` |
  | colossus | `BGM_SpiritTemple_Loop` |
  | hyrulefield | `BGM_SEQ_FIELDRM0` |

  Before: the game's actor `BGM_LostWood_LeadOcarina` at the log's spot (an area BGM actor, AI
  `ExecuteRequestAreaBgmLostWood`, `MaxDistance` 30 m). The user (2026-12-07): it started too far out; wanted half the
  distance, a longer fade, and the same for every portal. The actor is no longer made.

  The first places (5 m out from each sage, not used now):

  | Level | Sage | x | z | y (`floor_at`) | water film | to the hexagon wall | to its sage | nearest other |
  |---|---|---|---|---|---|---|---|---|
  | lostwoods | Saria | 17.095 | -9.842 | 99.931 | 100.072 | 4.41 | 5.00 | Gold Skulltula 11.58 |
  | deathmountain | Darunia | 17.414 | 9.958 | 99.931 | 100.072 | 4.09 | 5.00 | Gold Skulltula 11.84 |
  | zorasdomain | Ruto | -0.048 | 19.823 | 99.931 | 100.072 | 4.31 | 5.00 | Darunia 18.02 |
  | well | Impa | -17.275 | -9.840 | 99.931 | 100.072 | 4.23 | 5.00 | pedestal 11.67 |
  | colossus | Nabooru | -16.798 | 8.997 | 99.966 | 100.072 | 4.70 | 5.00 | pedestal 10.70 |
  | hyrulefield | Rauru | -0.230 | -19.451 | 99.931 | 100.072 | 4.54 | 5.00 | middle portal 13.45 |

  Metres. y is the stone floor (`floor_at` in `make_chamber.py`), as for the middle portal (99.962). The water film
  (`water_07` of `Land_SageRoom_Base_A_02`) is 0.106 to 0.141 m over it at these places. The wall distance is to the
  nearest flat side of the hexagon at `hub_radius` 21.5. Measured with the floor models by a scratch script (the same
  reading as `triforce-work\pedestal_measure\floor_pt.py`).
- **Walking in (2026-12-06, the ball not played):** each portal has a ball round its picture circle, same middle, 1.15
  times the circle's radius (`ball_distance`). When any point of Link from his feet to 1.2 m above them is inside it, the
  portal's difficulty page opens as the press does, and `hub_edge` puts Link 1.5 m outside the ball toward the room's
  middle at once (`survivors_level_portal_keep_out`). So after Back Link stands outside. It acts again only after Link
  has been more than 0.7 m outside the ball. Log `walked into`. The press (A) and the picture's fade use the flat
  distance to the same middle. Seen before the ball (the area was at the model's front face): at the well it was not
  near the circle.
- **The save picture (2026-12-06):** within 9 m of a portal's front face its level's save picture shows as a circle that
  faces the camera, with a ring of light in the level's colour; whole from 4.5 m. The circle's middle is the middle of the
  model's gap, in model metres (`portal_pictures` in survivors_level_portals.c, measured with
  `triforce-work\portal_measure\gap.py`), turned and sized as `portal_stand` does the model. The statue and the Zora
  emblem have no gap: the circle is in front of them. The host gives the place and radius
  (`survivors_level_portal_picture`, the `portal_` fields of `MkwVkSurvivors`); the renderer draws it behind anything
  nearer (`portal_after` in gpu/vk/vk_aa.cpp, gpu/vk/shaders/survivors_portal.comp). It runs with the light shafts, so
  only while Evil HD is on. The picture is the one Level Select shows; a level with no save picture gets a dark circle.
  Seen in play as flat ovals (the first form); the circles are not played.
- **The press:** the interact press (A) within 2.5 m of a level portal (flat, and within 3 m in height) sends
  `HOS_OPT_SURVIVORS_PICK` = 2 + the level's index in `survivors_levels` (found by its id). 1 still means the Level
  Select. The menu (`vk_menu.cpp`, `menu_tick`) opens the Level Select as for the middle portal, then sets the level and
  opens its difficulty page. The character is the one the Level Select would use (`survivors_pick[0]`, kept by the menu);
  adult Link is kept by `survivors_level_start` as at the middle portal. Confirm starts the level as before. Back goes
  to the Level Select (the level grid); Back there shuts the menu.
- **One press, one thing:** a sage's spot is 5 m from its level portal and the reaches (3.5 m and 2.5 m) overlap; the
  nearer one takes the press (`survivors_level_portal_nearer` in `survivors_shop.c`; a level portal acts only when
  strictly nearer, so a tie goes to the sage). The pedestal and the middle portal are at least 10.7 m from any level
  portal, more than the reaches added. A level portal does nothing while a page is open.
- **A** within 2.5 m of a level portal does not reach the game (`survivors_hub_pad`).
- **No name shown** near a level portal: the hub has no text line for it (a new field in `MkwVkSurvivors` and new drawing
  would be needed).
- **Not verified:** that the six objects show, are lit, stand the right way up and sit right over the water film; that
  the turn goes the way the code assumes (the create's 3 x 3 read as rows, as `sead` does: model +z goes to
  (sin turn, cos turn)). If the game reads it the other way, the four objects off the z axis face the wrong way, and the
  log, whose model is 10.45 m from its origin, lands about 13 m from its spot (the fix: the opposite sign on each turn).
  Zora and Hyrule Field are on the z axis and stand in the same place either way (the emblem and the board may then
  show their backs). Also not verified: that the scaled gate
  (0.93 m tall) reads as the gate; that Link can walk to each (the sages' bodies stand between); that the difficulty
  page opens and plays. Run-time actors have had no collision; no keep-out was added.

## Open: the glare on the floor (2026-12-03)

Under the top-down camera a bright white glare sits on the floor just below Link, toward the camera, and moves with him
(screenshots 2026-12-03). Tried, no change (seen):
- moving the blue light effect `EftLoc_SageRoom_BlueLight_00` 60 m back and tilting it 35 degrees (put back after);
- the room's env palette `SpecularIntensity` 1 -> 0.25, `AddSpecLightIntensity` 0.4 -> 0, `FieldObjCharaLightIntensity`
  1 -> 0 (patched at boot, log confirms; still in the code, harmless). See the wiki's `notes\ghidra\chamber-hub.md`.

The glare's place (under the camera's foot) fits an overhead light reflected straight up. Next ideas: a more tilted hub
camera (pushes it off screen); the palette's `SSRIntensityScale` / bloom; the water floor's own material.

## Next

1. Fix the glare.
2. Build and look: does the portal show in the Chamber, and how does it look from above? Play a level chosen at the portal.
3. A prompt over the portal. Not verified: whether the portal shows a prompt of its own.
4. Build order part 1 (progress file, tokens, medallions).

## The gossip stone's menu (2026-12-09, compiled, not built or played)

- **The stone:** `Obj_GossipStone_A_01`, made at each arrival in the Chamber (`survivors_hub.c` `hub_portal`) at
  `hub_stone` in `triforce_survivors.ini` (x, z; y 99.962). The default, 2.835, -1.635, is the middle of the
  Triforce's lower triangle on the +x side (round 25: the user asked for it there). From the floor model
  `TriForce_Gold_A_000_low1`: x -1.89 to 1.89, z -1.09 to 2.18, its top point at +z; times 3 in the mod. Seen from the
  start, looking to +z, +x is on the left (the Fire disc, Darunia's, at +x, is at the left in the round 25 picture). A within 3 m opens the menu; that A does not reach the game (`survivors_hub_pad`), so the stone
  does not talk. Not known: whether the game still shows its talk prompt.
- **The menu** is the level's pause menu (`survivors_pause.c`, `draw_survivors_pause`) with `pause_hub` set: game time
  stops as in a level. The stats show the + of the bought shop cards (in the hub the run's levels are 0, so only the
  shop counts). The right side lists every bought shop card with its rank (`survivors_shop_bought`); Right then the
  D-pad picks one: its name, rank, text and sage. In the middle: Options (the game's options, as in a level) and Quit.
  Quit asks once ("Quit Game?"), then ends the game as the options' Quit Game does (`end_game`, through
  `HOS_OPT_SURVIVORS_OPTIONS` 2). There is no way back to the title from the host yet. B closes the menu.
- **Tabs (L, R):** Stats, Settings (Auto Attack, Auto Aim), Debug, Controls.
- **Debug in the hub:** Unlock All, then the level's 7 Debug rows. Infinite Health and Unlock All (Test)
  (the level's Unlock All, `scfg.unlock_all`) work in the hub, and these two are saved in `survivors_debug.ini`
  beside `survivors_progress.ini` at each change. They are read at the game's start, and `unlock_all` from that file
  is put back after each read of `triforce_survivors.ini`. The other five (chest, level up, skip, boss portal, test
  boxes) only work in a level: in the hub their value is "In a Level" and A does nothing.
- **Unlock All** (the hub's own row): A marks every level won on Normal (`beaten` bit 1) and opens every level
  in `levels_open`, and saves `survivors_progress.ini`. That opens every level, puts every sage in the room, opens the
  pedestal (adult Link) and the level select portal. It also opens Heroic on every level. The Chamber then loads again
  (`survivors_pedestal_reload`, as the pedestal's swap) so the room shows it. The Gold Skulltula is not changed.
- **Sages earned after the game's start:** the game opens `SageRoom_Dynamic` once per game start (logs of rounds 22
  to 25: one "sages earned" line each, none at later Chamber loads), so a sage earned later did not show until a
  restart (round 25: Unlock All opened the levels, no sages). `survivors_sages_romfs` now keeps the mask it served;
  at each arrival `hub_sages_make` makes each earned sage that map lacks with `survivors_create_turned`, at the spot
  and turn `make_chamber.py` gives it (`hub_sage_spots`). Log: "sage ... made by the host". Not known: whether an NPC
  made this way stands and moves as the map's do.
- **Controls tab:** a drawn controller with each button's job in Survivors: left stick Move, right stick Aim (its
  click switches the view), R held turns the camera, ZL Shield, A Interact, B Roll, + Pause, X and Y the cards'
  Reroll and Skip, B the cards' Banish, L and R and the D-pad the menus. From the code's comments
  (`survivors_move.c`, `survivors_ui.c`), not checked in play. The drawing is the menu's own, not a game picture.
