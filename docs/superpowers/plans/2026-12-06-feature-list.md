# Survivors feature list 2026-12-06: plan

Source: `D:\Games\Emulators\triforce-game\feature list and bugs.txt` (the user's list, 8 lines). No separate spec.

## Global Constraints

- Worktree `D:\Games\Emulators\triforce-survivors`, branch `survivors`. Other sessions edit this tree at the same time.
- **No git commit, stash, checkout, reset or restore.** All work stays uncommitted. Edit only the files your task names.
- Before you edit a file, read it again: another session may have changed it.
- **No build, no game run, no test suite** (`tests/run_all.py` and the like). `triforce-work\BUILD.LOCK` belongs to another session.
- The only check allowed is the fast syntax check, one file at a time, from the worktree in Git Bash:
  `/d/Games/Emulators/triforce-tools/tools/llvm-mingw/bin/clang.exe --target=x86_64-w64-mingw32 -fsyntax-only -Wno-everything -Werror=implicit-function-declaration -mcx16 -DA64_POLLING -I host -I third_party/a64-kit/rt -I /d/Games/Emulators/triforce-work/sa/gen -I gpu host/<file>.c`
  If `triforce-work/sa/gen` is missing, say so in the report and do not build to make it.
- Comments: none by default. At most one `//` line, only for a fact the code cannot say (a unit, what a number means). No block comments, no two `//` lines in a row, no sentence that argues for the design.
- One feature, one module: a new feature's code goes in its own `host/survivors_<feature>.c`. Shared files (`survivors.h`, `hos_main.c`, `gpu/vk/vk_api.h`, `gpu/vk/vk_menu.cpp`, `host/survivors_move.c`, `host/survivors_ui.c`, `host/survivors_levelup.c`) get added lines only, as few as possible.
- New fields go at the END of `MkwVkSurvivors` in `gpu/vk/vk_api.h`. A new field needs no `MKWVK_API_VERSION` bump; a new or changed function in `MkwVkHost` / `MkwVkRenderer` does.
- State nothing as fact unless you read it in the source. Mark what you did not verify as "not verified".
- Docs are plain short sentences. Record what you built in `docs/survivors.md` (a "Work done" row or section), marked "written 2026-12-06, compiled, not built or played".

## Task 1: Remove the Gold Skulltula pointer from the sage card texts

List item 4: remove "upgrade at skultula" from the medallion text.

File: `host/survivors_shop.c`, table `shops[]`.

- Card "Roll Attack" (Impa): text is now `"Unlocks: the roll hurts enemies. The Gold Skulltula sells its upgrades."`. New text: `"Unlocks: the roll hurts enemies."`
- Card "Spin Attack" (Rauru): text is now `"Unlocks: the sword spins all the way round every few seconds. Upgrades at the Gold Skulltula."`. New text: `"Unlocks: the sword spins all the way round every few seconds."`
- Search `host/` and `gpu/` for any other card or medallion text that sends the player to the Gold Skulltula for upgrades (`grep -rniE "skulltula" host gpu`). Remove such a sentence if you find one; leave the shop's own name ("Gold Skulltula" as the shop title, comments, log lines) alone. List every hit you left and why.
- Run the fast check on `host/survivors_shop.c`.

Done when: neither card text names the Gold Skulltula, the file passes the fast check, nothing else in the file changed.

## Task 2: Our own pause menu in a Survivors level

List item 1: remove the game's pause menu and put in our own.

Decisions (the orchestrator's, the user can change them):
- Scope: a level's arena only (`survivors_playing()` and not the hub, `survivors_hub_live` 0). The Chamber hub keeps what it has (its Plus is used for a load: see the comment at `survivors_hub_pad` in `host/survivors_move.c`).
- The menu has exactly two entries: **Resume** and **Return to Chamber**. Nothing else.
- Look: the same textures and style as the level-up cards popup (`draw_survivors_levelup` in `gpu/vk/vk_menu.cpp`: `ui::system_bg`, `ui::column_bg`, `ui::banner`, `ui::cursor`, `ui::prompt_bar`). Title "Paused".

Behaviour:
- In a level's arena the Plus button (and the key mapped to it) never reaches the game, so the game's own pause menu never opens. Find where `host/survivors_ui.c` `survivors_ui_pad` lets Plus pass (its header comment says "A, Plus and Minus pass") and take Plus away there, in a level only.
- A new Plus press (edge, not held) opens our menu when no cards show (`survivors_held` 0) and Link is alive. While open: Plus or the back button (the one the cards use to close a shop page) closes it; up/down (D-pad or left stick, as the cards read them) moves the choice; the confirm button (as the cards read it) takes it. While open no button and no stick reaches the game.
- While open the game is paused the way the level-up cards pause it: `survivors_held` is 1. `survivors_levelup.c` writes `survivors_held = menu_open` each tick (about line 1011) and `= 0` (about line 980): change those so the pause menu's state is OR-ed in (for example a shared `volatile int survivors_paused` declared in `survivors.h`, defined in the new file). Check every reader of `survivors_held` still does the right thing (`grep -n survivors_held host/*.c`); the cards must not open while the pause menu is open, and the pause menu must not open while the cards show.
- Resume: closes the menu.
- Return to Chamber: closes the menu and calls `survivors_chamber_ask(0, "quit")` (`host/save_files.c`; read it first and confirm from its code that this call from inside a level loads the Chamber; `host/survivors_levels.c:143` already calls it with "quit"). If the code shows it cannot work from a level in play, stop and report BLOCKED with what you read.
- A run that ends (death, win, leaving the level) closes the menu.
- Log: `survivors: pause: opened`, `closed`, `return to Chamber`.

Structure:
- New file `host/survivors_pause.c`: state, the pad function, the HUD fill. `static` for everything not shared.
- `host/survivors.h`: the few declarations.
- One call line each: the pad read (in `hos_survivors_pad` in `host/survivors_move.c`, next to `survivors_levelup_pad`), the HUD fill (in `survivors_hud_tick`, `host/survivors_hud.c`, next to `survivors_levelup_hud`), and a per-frame tick only if you need one.
- `gpu/vk/vk_api.h`: `int32_t pause_open, pause_sel;` at the end of `MkwVkSurvivors`.
- `gpu/vk/vk_menu.cpp`: a new function `draw_survivors_pause`, called from where `draw_survivors_levelup` is called. Do not rename or reshape any existing function there: tests cut functions out of that file by their text.
- Fast check on every `.c` file you touched. `vk_menu.cpp` has no fast check: read your function twice against the helpers it calls.
- `docs/survivors.md`: a row in the file table for `host/survivors_pause.c`, and a short "Pause menu" section under "Work done".

Done when: the code for all behaviour above is written, each touched `.c` file passes the fast check, and the docs say what was built and what is not verified (nothing was run).

## Not in this plan (need the user)

- Item 2 (more usable items from upgrades): which items is the user's choice.
- Item 3 (other levels like Lost Woods): waits until Lost Woods is finished; another session works on it now.
- Items 5, 6, 7 (difficulty scaling, other characters, the gossip stone): the list says "consider" or asks a question; they are design choices.
- Item 8: empty.

## Task 3: Four new weapons from the hub plan, each unlocked by a sage's card

List item 2: add more usable items based on upgrades. The user chose (2026-12-06) the hub plan's items: Megaton Hammer, Deku Nuts, Light Arrows, Nayru's Love.

Model to copy: the Deku Stick and the Bombchus. Each is a weapon in `ups[]` (`host/survivors_levelup.c`, `UP_STICK`, `UP_BOMBCHU`) with a perk in its last field (`PERK_DEKU_STICK`, `PERK_BOMBCHU`, `host/survivors.h`), so the cards offer it only once a one-rank shop card (`shops[]` in `host/survivors_shop.c`) is bought. Read how those two are declared, offered, fired, shown in the bottom-left list with a cooldown clock, and logged, and do the same for the four new ones. Read `host/survivors_perks.c` for the spin attack (area damage round Link with a ring on screen), the stun (`PERK_STUN`) and the hit protection (`PERK_HIT_PROTECT`): reuse those mechanisms, do not write second copies of them.

The four weapons (each level 1 to 5 like the others; you choose the per-level numbers in line with the existing weapons' tables and list them in the report):

| Weapon | Unlock card sold by | What a use does |
|---|---|---|
| Megaton Hammer | Darunia (Fire) | Every cooldown: every enemy within a radius of Link takes heavy damage once. A ring shows, as the spin attack's does. Levels: more damage, bigger radius, shorter cooldown. |
| Deku Nuts | Saria (Forest) | Every cooldown: every enemy within a radius of Link is stunned for a time (the `PERK_STUN` mechanism) and takes small damage. Levels: longer stun, bigger radius, shorter cooldown. |
| Light Arrows | Rauru (Light) | Every cooldown: a shot from Link toward the nearest enemy in range; every enemy within a narrow width of that straight line, up to the range, takes damage once. Levels: more damage, more arrows a use (each at the next nearest enemy), shorter cooldown. No enemy in range: no shot, the cooldown does not start. |
| Nayru's Love | Ruto (Water) | Changed by the user 2026-12-06: every cooldown Link gets a shield with a strength in quarter hearts (2, 3, 4, 6, 8 by level). A drop of his life is put back from the shield until its strength is 0 or its time is over. Not immunity. |

Rules:
- Damage goes through the same path the other host-dealt weapon hits use (so damage numbers, Power, Item Damage, critical hits and deaths work). Find that path in the spin attack or the seed's hit and use it.
- All timers hold while `survivors_held` is 1, as the other weapons' do.
- These four are host effects: no new game actor is made (no research on game actors in this task). Say so in the docs.
- On screen: reuse an effect the renderer already draws for Survivors (the spin ring for the Hammer and the Nuts; for the Light Arrow and Nayru's Love reuse an existing effect too if one fits). If nothing existing fits one of them, add the smallest drawing in `gpu/vk/vk_menu.cpp` as a NEW function called from `draw_survivors`, with its fields at the END of `MkwVkSurvivors`. Do not reshape existing functions in `vk_menu.cpp`.
- New perks go at the END of the `PERK_*` enum. New `UP_*` entries go just before `UP_N`. Check every array sized by `UP_N`, `SHOP_CARDS`, `SURVIVORS_UPGRADES` or `MKWVK_SURV_INV` still fits; report each one checked. The progress file stores ranks by slot number (`SHOP_SLOT`, `TOKEN_SLOT`): a new shop card goes at the END of its sage's list so no existing card's slot number changes.
- Pictures: the weapon's level-up card and its unlock card use the item's own icon (`MKWVK_SVI_HAMMER`, `MKWVK_SVI_DEKU_NUT`, `MKWVK_SVI_LIGHT_ARROW`, `MKWVK_SVI_NAYRU`). The project rule (docs/survivors-hub.md, "Card pictures"): inside one group no two cards share a picture; the groups are the sage cards (all six sages together), the Gold Skulltula cards, and the level-up cards. Today Executioner uses HAMMER, Stun uses DEKU_NUT, Boss Damage uses LIGHT_ARROW and Hit Protection uses NAYRU, all in the sage group. Give each of those four old cards another `MKWVK_SVI_*` value that no sage card uses (values used only by Gold Skulltula cards are allowed). Check how `sv_icon_name` in `vk_menu.cpp` maps each value you pick to a picture that exists. List the final picture of every sage card in the report and show none repeats.
- Unlock card texts, same form as the Deku Stick's: `"A new weapon in the cards: <what it does, one short clause>."`
- The new behaviour code goes in a new file `host/survivors_relics.c`; `survivors_levelup.c` gets the table entries and the fewest call lines.
- Logs: `survivors: weapon: <name> ...` at each use, as the others.
- Docs: `docs/survivors.md` (file table row, a short section) and `docs/survivors-hub.md` (the card lists under "44 cards": now 48, and the sages' lists).

Done when: all four are in the cards behind their unlock cards, their code is written, every touched `.c` file passes the fast check, and the docs say what was built and that nothing was run.

## Task 4: Three difficulties per level (Normal, Heroic, Master)

List item 5: "consider difficulty scaling and item acquisition, eg. Normal 10mins - Heroic 15mins - Master 20mins + all have different timings and spawn different enemies + unlocks?"

Decisions (the orchestrator's, from the user's line and `docs/survivors-hub.md`; the user can change them). The user's three names replace the hub doc's Easy / Normal / Hard / Heroic.

| | Run length (boss at) | Enemy health | Enemy count | Swarm kinds | Medallions for a win |
|---|---|---|---|---|---|
| Normal | 10:00 | x1 | x1 | as now | 2 |
| Heroic | 15:00 | x1.75 | x1.25 | each swarm role one step harder | 3 |
| Master | 20:00 | x3 | x1.5 | each swarm role two steps harder | 5 |

- Timing: the wave table in `host/survivors_waves.c` is a 10-minute timeline (waves, events, mini-bosses at 3:30 and 7:00, the boss at `SV_BOSS_AT` 600). Heroic plays the same timeline stretched x1.5, Master x2: every time in it (waves, events, the boss) is multiplied. Read how the run's clock and `sv_run_minutes` / `sv_clock_factor` (health by the minute) work and decide where the stretch goes so health-by-the-minute still counts real minutes. The endless field after its boss keeps its own periods.
- Swarm kinds: the roles are `R_S0..R_S2` (ground) and `R_F0..R_F2` (flying). "One step harder" means a wave that asks for `R_S0` gets `R_S1`'s kind, `R_S1` gets `R_S2`'s, `R_S2` stays; the same for F. Two steps: all become the last. The existing fallback rules (empty slot, night-only kinds) still apply after the step. Mix-ins, mini-bosses and bosses keep their roles. If the code's structure makes this step wrong or unsafe, stop and report what you read.
- Health: multiply where a wave enemy's life is set (`survivors_wave_life` and the mini-boss / boss lives). Count: multiply the wave's spawn counts and the alive cap, rounded up.
- Enemy damage to Link is NOT changed (how to change it is not found: `docs/survivors-hub.md`).
- Unlocks: per level. Normal is always open. Heroic opens for a level once Normal is beaten on it; Master once Heroic is beaten on it. `SurvivorsProgress.beaten[level]` (`host/survivors_progress.h`) is a bit per difficulty; `host/survivors_levels.c` `survivors_level_won` sets `NORMAL = 1 << 1` today. Keep Normal as bit 1 (existing progress files stay valid), Heroic bit 2, Master bit 3. A win sets the bit of the difficulty played and gives the table's medallions, plus 1 the first time that difficulty is beaten on that level (today's rule for Normal).
- `unlock_all=1` (the debug setting) opens every difficulty.
- Choosing: after a level is chosen in the Level Select (`draw_survivors_levels` in `gpu/vk/vk_menu.cpp`, from the title flow and from the hub's `HOS_OPT_SURVIVORS_PICK`), a second step lists the three difficulties, each with its run length ("10:00", "15:00", "20:00") and its medallions; a locked one shows "Locked" with what opens it and cannot be chosen. Confirm starts the level; back returns to the level grid. Same look as the Level Select. Add it as NEW functions; do not rename or reshape existing functions in `vk_menu.cpp` (tests cut functions out by their text). The renderer needs each level's `beaten` bits: find how the Level Select gets its data today and pass them the same way.
- The chosen difficulty travels to the host the way the chosen level does (find it: `survivors_level_start`, `survivors_levels.c`, the option ids in `vk_api.h`). The host keeps it for the run (`survivors_difficulty()` in `survivors.h`), also across a Retry after a death. The hub (the Chamber) has no difficulty.
- HUD: none required. Log at each run start: `survivors: difficulty: <name>, clock x.., health x.., count x.., swarm step ..`.
- A change to `MkwVkHost` or `MkwVkRenderer` (a new function, or a changed one) bumps `MKWVK_API_VERSION`; new option ids and new fields at the end of a struct do not. Say which you did.
- Code: the difficulty table and `survivors_difficulty()` in a new file `host/survivors_difficulty.c`; `survivors_waves.c`, `survivors_levels.c`, `survivors_progress.*` get the fewest lines that read it.
- Tests in `tests/` read `survivors_progress.c` (`tests/survivors_progress_test.c`, `tests/test_survivors_progress.py`). Do not run them. If you change the progress file's format or a function those tests cut out, update the test's expectation in the same change and say so.
- Docs: `docs/survivors-hub.md` "Difficulty" (the table above replaces the four-difficulty guess; say the names changed on 2026-12-06 from the user's list), `docs/survivors-waves.md` (a short section), `docs/survivors.md` (file table row).

Done when: the code for all of the above is written, each touched `.c` file passes the fast check, docs updated, and the report lists what is not verified.

## Task 5: A warp portal in the Chamber in place of the gossip stone

List item 7: "replace gossip stone with something cooler - eg portal?"

Decision: the hub's Level Select object becomes the game's warp portal `Obj_WarpPoint_A_01`, the same actor the 10:00 boss-room portal uses (`host/survivors_waves.c`, `SV_PORTAL_ACTOR`: "a model and its light only, no AI of its own").

- `host/survivors_hub.c`: `HUB_STONE` `Obj_GossipStone_A_01` is made at `hub_stone_at` at each arrival; the interact press within `HUB_STONE_REACH` opens the Level Select (`HOS_OPT_SURVIVORS_PICK`). Make the portal actor there instead. Same place, same interact press, same reach, same Level Select. Walking into it does nothing by itself.
- Read how `survivors_waves.c` makes its portal (`sv_portal_open`: `survivors_create(c, SV_PORTAL_ACTOR, pos, 1.0f)`) and whether it needs anything else to show (a pack preload, a height offset); do the same. Share the actor's name through `survivors.h` instead of a second string literal if that is one small line.
- The stone's talk patch (`survivors_hub_stone_no_talk` in `survivors_hub.c`, called from `survivors_waves.c` about line 1040, declared in `survivors.h`) is for the stone's pack only. With no stone made, remove the function, its call and its declaration. Check nothing else calls it.
- Rename the hub's own identifiers, comments and log lines from "stone" to "portal" inside `survivors_hub.c` only. Do NOT rename anything in `gpu/vk/vk_menu.cpp` or `gpu/vk/vk_api.h` (`survivors_stone_ns`, `HOS_OPT_SURVIVORS_PICK`): tests read that file's text.
- Log: `survivors: hub: portal Obj_WarpPoint_A_01 at x y z: made / NOT made`.
- Docs: `docs/survivors-hub.md` ("Talking stone" and "Choosing a level at the stone" entries, and the "Next" list) and any line in `docs/survivors.md` that says the hub has a stone: say it is the portal now, written 2026-12-06, not built or played. Not known and to say so: whether the portal shows in the Chamber map, and how it looks under the top-down camera.

Done when: no code path makes the gossip stone, the portal is made in its place, the dead talk patch is gone, each touched `.c` file passes the fast check, docs updated.

## Task 6: Each character keeps its own bought upgrades

List item 6: "other playable characters - do they all get their own upgrades and items? eg play as adult link to unlock bow, hookshot, hammer etc". The user's answer (2026-12-06): separate upgrades per character.

Scope of this task: the storage and the shop. No new character is made playable here (that needs game research with runs), and the roster in `gpu/vk/survivors_select.h` is not changed.

- Upgrade ranks are per character. Today `SurvivorsProgress.upgrades[SURVIVORS_UPGRADES]` (`host/survivors_progress.h`) is one set. Make it one set per roster character (`survivors_characters` in `gpu/vk/survivors_select.h`; find the count constant the host can see, or add one beside the level count the host already uses).
- The character whose set is used is `survivors_character()` (the one chosen when Survivors opens; read where it is set and confirm it is valid in the Chamber hub as well as in a level; if it is not valid in the hub, stop and report).
- Tokens and medallions stay shared by all characters. Beaten levels and difficulties stay shared.
- Everything that reads or writes a rank goes through the current character's set: `shop_rank`, buying, the X refund, the Y-twice reset (it resets only the current character's upgrades of that shop kind, and gives back only what that character spent), `survivors_perk`, `unlock_all`. The weapon unlock cards (Deku Stick, Bombchus, Megaton Hammer, Deku Nuts, Light Arrows, Nayru's Love) are ranks too, so they become per character with no extra code: check that.
- Progress file (`survivors_progress.ini`, `host/survivors_progress.c`): the key `upgrade.<n>` stays the first roster character's (Link), so existing files load unchanged. Other characters use `upgrade.<character id>.<n>` with the roster's id string. Write only non-zero ranks for the other characters if the file writes only non-zero ranks today; otherwise follow what it does today. An unknown character id in the file is ignored without an error.
- Tests: `tests/survivors_progress_test.c` and `tests/test_survivors_progress.py` (and `tests/test_survivors_chamber.py`) read these sources. Do NOT run them. Read them; if a struct field, a function or a file format they use changes, update the test in the same change so it would still pass, add one case for a second character's rank round trip (save, load, Link's set unchanged), and say in the report that the tests were updated but not run.
- Log at each run start (where `survivors: shop: this run's sage upgrades:` is logged): name the character.
- Docs: `docs/survivors-hub.md`: under "Characters (plan)" add the user's decision (2026-12-06: each character has its own upgrades and items; tokens, medallions and beaten levels are shared; a character's own items come with that character's design; adult Link with bow, hookshot and hammer is the user's example, not built), and correct "Ranks are `upgrade.<...>`" where the file keys are described. `docs/survivors.md`: one line where the progress file is described, if it is.

Done when: ranks are per character through every read and write, old progress files load as Link's, each touched `.c` file passes the fast check, tests updated (not run), docs updated.

## Task 7: The Master Sword pedestal in the Chamber swaps Link to adult

The user (2026-12-06): "once link has beaten lost woods, death mountain and zoras domain we spawn the master sword and pedastal in the chamber (in the middle?) and interacting with it swaps to adult link."

Facts read today (verify each again in the source before you rely on it):
- Actor packs exist in `D:\Games\Emulators\triforce-game\romfs\Pack\Actor`: `Obj_TimeTemple_MasterSwordBase_A_01` (the pedestal), `Obj_TimeTemple_MasterSword_A_01` (the sword). Also `Obj_TimeTemple_MasterSwordBase_A_02_Demo`, `Land_HrlCity_MasterSword`, `Dm_Sword_Master` (not chosen; say if one of them is the better fit and why).
- The host's map change request takes an age: `"!banc <map> <entry> <event> [child|adult|keep [<leaving event>]]"` (`host/hos_main.c` about 1143-1147: `crawl.age` 1 child, 0 adult, -1 keep). The hub's own request is built in `host/survivors_hub.c` (about line 262) and ends in the literal `child`.
- The hub makes its Level Select portal at each arrival with `survivors_create` (`hub_portal`, `host/survivors_hub.c`) at (0, 99.962, -6) and reads the interact press within `HUB_PORTAL_REACH`.
- The roster is `survivors_characters` in `gpu/vk/survivors_select.h` (Link first, `Player_Child`). Upgrade ranks are per roster character since today (`host/survivors_progress.h`, a `_Static_assert` ties the count to the roster). The current character is `survivors_character()` (`host/survivors_levels.c`), carried in the packed ask (difficulty*256 + character*16 + level).
- `SurvivorsProgress.beaten[level]` is non-zero once that level is won on any difficulty. Level ids: `lostwoods`, `deathmountain`, `zorasdomain`.

Build:
- Roster: add adult Link at the END of `survivors_characters` (id `adult`, name `Adult Link`, a one-line text, `open` 0 so nothing else offers him). Find the adult player model and animation names the same way the `link` row's were chosen (look in `romfs\Pack\Actor` and `romfs\Model` for the adult player's; if you cannot verify them, use the child's and say so). Fix every count that follows the roster.
- Condition: the pedestal exists in the Chamber only when `beaten` is non-zero for all three of `lostwoods`, `deathmountain`, `zorasdomain` (any difficulty). `unlock_all=1` also shows it.
- Place: the middle of the Chamber, x 0, z 0, on the floor (the portal is at z -6; read `floor_at` in `D:\Games\Emulators\triforce-tools\survivors_tiles\make_chamber.py` and the comment at `hub_portal_at` for the floor's height at the middle; if the height at (0, 0) differs from the portal's, use the right one and say how you found it).
- Make both actors at each arrival in the hub, as the portal is made (`survivors_create`), the sword standing in the pedestal. Read the Temple of Time's own map (`romfs\Banc`, the map that places `Obj_TimeTemple_MasterSwordBase_A_01`; use the tools' Python and the readers in `triforce-tools\survivors_tiles` to decode it, writing nothing into the repo) for the sword's offset and turn against the pedestal, and use those. If you cannot decode it, place the sword at the pedestal's place and say so.
- Interact: the arena's interact press within 3.0 m of the middle (flat), when the pedestal is there, swaps the character: Link to Adult Link, Adult Link back to Link (the pedestal is the only way to change, so it must work both ways). When both the portal and the pedestal are within reach, the nearer one takes the press. The game's own interaction with these actors must not start: check what the packs do on A (an event, a "pull" action) and keep A from the game there as the hub already does near the portal and the sages; if the pack carries an event that starts by itself on approach, say so (do not patch packs in this task unless a patch like the old `survivors_hub_stone_no_talk` is clearly needed and small; if so, report before doing it).
- The swap: set the current character (through one small function in `host/survivors_levels.c`, not by writing its static from outside), then ask the hub's own map change again with that character's age (`adult` or `child`) in place of the literal `child`, so Link arrives in the Chamber again as the other age. Every later hub `!banc` uses the current character's age. Read `oot_teleport` and the code that applies `crawl.age` in `host/hos_main.c` and state what it does to make Link adult (which game data it sets); say whether it is known to have been played with `adult` (search `docs/` and `D:\Games\Emulators\triforceVR\notes\ghidra\` for it).
- Levels: a level start loads that level's own save, and all six level saves are child saves. Read how the age is applied (previous point) and how a level is started (`survivors_level_start`, `survivors_hub_load`, `docs/survivors-hub.md` "Choosing a level at the stone"). If the same age mechanism can be applied safely at a level's arrival for an adult character with a few lines, do it and mark it not verified. If it needs anything you cannot verify from the source (a save key, an unknown event), do NOT guess: leave levels as they are and write plainly in the report and the docs that an adult character still plays levels as a child, with what would be needed.
- Chamber save load: the way back from a level is a load of the Chamber save (child). After such an arrival with an adult character, the hub must put the age right (one more hub `!banc` with `adult`, once per arrival; guard against a loop: at most one age correction per arrival, and log it).
- Logs: `survivors: hub: pedestal ... made / NOT made`, `survivors: hub: pedestal: swap to <name> (<age>)`, `survivors: hub: age corrected to <age>`.
- Code: the pedestal's state and logic in a new file `host/survivors_pedestal.c`; `survivors_hub.c` gets the fewest call lines; declarations in `survivors.h`.
- Docs: `docs/survivors-hub.md` (a section "The Master Sword pedestal", and the "Characters" section: adult Link is the second character, opened by the pedestal), `docs/survivors.md` (file table row). Wiki: add what you found (the two actor names, the Temple of Time placement numbers, what `!banc ... adult` sets) to `D:\Games\Emulators\triforceVR\notes\ghidra\chamber-hub.md`, each with its status word as that wiki's `README.md` and `AGENTS.md` define them (read those two first; this is the one place outside the worktree you may edit).

Done when: the code for the above is written, each touched `.c` file passes the fast check, docs and wiki updated, and the report says plainly what is not verified and whether adult Link is adult in levels.
