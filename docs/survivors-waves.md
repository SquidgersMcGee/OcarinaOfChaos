# Survivors waves: enemy roles and the "easy" 10-minute level

Roadmap item 4. Built 2026-12-01 in `host/survivors_waves.c` (setting `waves=1`, the default); not yet played.
Zones added 2026-12-02 (next section); compiled, not yet built or played.

Before you add an enemy, check its quirks in [survivors-enemies.md](survivors-enemies.md).

## Zones (2026-12-02)

Each level is a zone with its own enemies. The timeline below (waves, mix-ins, mini-bosses at 3:30 and 7:00, the boss
at 10:00) is the same for all zones, written in roles; each zone fills the roles with its own kinds.

- The zone comes from the map's name (`Sequence_CurrentBanc`, read at the run's start and every 2 s; another map starts a
  new run). For a test on any map: environment variable `TRIFORCE_SURVIVORS_ZONE=forest` (or `mountain`, `water`,
  `desert`, `graveyard`, `field`). An unknown map plays the field.
- The kinds are the enemies the game itself places in each zone's maps (read 2026-12-02 from
  `romfs\Banc\<Area>\*.bcett.byml.zs` with a scratch script). Gaps were filled from the original game (Keese in the
  forest's flyers).
- Roles: S0-S2 ground swarm (early, middle, late), F0-F2 flying swarm, M0-M4 mix-ins, two mini-boss groups (the first
  enemy is the leader: life 600 x the clock factor), the boss (life 3000; the rest of its group are helpers). An empty
  slot, or a night-only kind in the day (Stalchild, Stalchild_Big), falls back to the next kind of that role.
- A boss or mini-boss leader gets its life by name: the next first sight of that name within 15 s of its spawn. So a
  kind can be a boss in one zone and a mix-in in another.
- Each kind made in a run is logged once: `survivors: waves: kind <name>: seen alive` or `NOT seen alive 8 s after its
  first spawn`. Use it to find the kinds that do not work in the arena, and swap them out.

| Zone | Maps | Ground swarm | Flying | Mix-ins | Mini 3:30 / 7:00 | Boss |
|---|---|---|---|---|---|---|
| field | HyruleField | Leever, Gohma_Larva, Tektite_Blue | Keese, Guay, Peahat_Larva | Peahat, Wolfos, Dodongo, ReDead, LikeLike | Stalfos_Weak / Lizalfos + 2 Wolfos | IronKnuckle_Silver, then endless |
| forest | LostWood, KokiriForest, SacredForest, ForestTemple, InsideTheDekuTree | Gohma_Larva, Keese, Floormaster_Little (from 4:15; too strong early, user 2026-12-04). Dekubaba is not a wave kind: the seed places it (`baba_cell`, `baba_chance`, `survivors_props.c`), on the ground, and nothing moves it (user 2026-12-04, built, not yet played) | Bubble_Green, Bubble_Blue, Keese | Wolfos, SkullKid, Moblin, Floormaster, Wallmaster | 2 Stalfos_Weak / Moblin_Club + 2 Wolfos | Stalfos + 2 Stalfos_Weak |
| mountain | DeathMountain*, GoronCity, DodongoCavern, FireTemple | BabyDodongo, Tektite_Red, TorchSlug | Keese_Fire, Bubble_Red, Keese | Dodongo, TorchSlug, LikeLike, Amos | 2 Lizalfos / Dinolfos + 2 BabyDodongo | Dodongo + 2 Lizalfos |
| water | Zora*, LakeHylia, WaterTemple, InsideJabuJabu, IceCavern | Tektite_Blue, Biri, Spike | Keese_Ice, Shabom, Stinger | ShellBlade, Freezard, Tailpasaran, LikeLike, Bari | 2 Wolfos_White / LikeLike + 2 Freezard | Bari + 3 Biri |
| desert | Gerudo*, HountedWasteland, DesertColossus, SpiritTemple | Leever, Leever_Big | Guay, Keese_Fire, Keese | Anubis, Amos, LikeLike, Wolfos, TorchSlug | 2 Lizalfos / Dinolfos + 2 Anubis | IronKnuckle_Silver |
| graveyard | Graveyard, Kakariko, ShadowTemple, BottomOfTheWell | Stalchild (night), Floormaster_Little, Stalchild_Big (night) | Keese, Poe, Keese_Fire | ReDead, Gibdo, FlyingPot, Wallmaster, LikeLike | 2 Gibdo / Stalfos + ReDead | DeadHand + 4 DeadHand_Hand |

Only Leever, Gohma_Larva, Stalfos_Weak (spawned), Peahat, ReDead (the game's own) and the bosses in the next section are
known to work in the arena.
All the rest is untested. The boss fallback (2 Stalfos_Weak if the boss is not seen 10 s after its spawn) covers every zone.

The game has no Lake Hylia map in `romfs\Banc`; the water zone is Zora's River, Domain and Fountain, the Water Temple,
Jabu-Jabu and the Ice Cavern.

### The game's own bosses in the arena (played 2026-12-02)

Test: `waves=0`, the settings' `spawn` list of all `Enemy_DungeonBoss_*` and `Enemy_MiddleBoss_*` packs, one every 8 s,
played by the user in the Lost Woods level (`LostWood_Child`). All were created by our create call. "Hittable" = the
log shows its damage update (`survivors: life:`); "died" = a rupee drop was logged. User: "bosses are working".

| Boss | Base life | Result |
|---|---|---|
| MiddleBoss_Lizalfos | - | **Crashes the game**: it looks for its platform, which the arena does not have (user). Removed from the list. |
| MiddleBoss_IronKnuckle_Nabooru | 40 | hittable |
| MiddleBoss_GerudoThief | 18 | hittable, but **its death forces a cutscene** (user; in the original, beating a thief leads to the Gerudo card). 5 drops logged at one place. Not for waves. |
| MiddleBoss_FlareDancer | 42 (+ a part, 5) | hittable |
| MiddleBoss_DarkLink | 12 | hittable, died |
| MiddleBoss_Poe_Meg | 24 (+ 6 clones, 1) | hittable, died (the clones are her decoys) |
| MiddleBoss_BigOcto | 9 | hittable |
| DungeonBoss_Gohma | 21 | hittable |
| DungeonBoss_Dodongo (King Dodongo) | 24 | hittable |
| DungeonBoss_PhantomGanon | 42 | hittable |
| DungeonBoss_Barinade | 15 (+ 3 parts, 1) | hittable |
| DungeonBoss_Volvagia, Morpha, BongoBongo, Twinrova | - | created, never hittable (no damage update seen). Guess: each waits for its own arena (lava holes, water, drum, Twinrova's manager) |

Not yet known: what each boss's death does. In the original a dungeon boss's death brings its defeat scene, a heart
container and the blue warp; a mid-boss may open doors or start an event. Few were killed in the first test, so a
second test is needed: each boss killed on purpose (`life_scale=1`, a high `swing_damage`), noting any cutscene, warp,
item or map change. Also not known: which ones attack Link and how; whether the bosses' own intro or music start. The repeated
drops for one death are a question for `survivors_xp.c` (one drop per actor, or per death).

### The boss room by portal (written 2026-12-03, not yet played)

A zone with a boss room (`sv_arenas` in `host/survivors_waves.c`; now only forest: Gohma, Inside the Deku Tree) has no
boss at 10:00. The game's blue boss-exit portal `Obj_WarpPoint_A_01` opens 7 m from Link (it is a model and its light
only: its pack has no AI, so touching it does nothing by itself), and the last wave goes on. Link within 1.5 m of it
(flat, 2.5 m up or down) asks the host's own map change, the "!banc" command of `host/hos_main.c`:
`!banc InsideTheDekuTree DefeatBoss Dm_SY_BancChangeArrive keep` (start point `DefeatBoss` on her floor). In a boss
room's map there are no waves and no spawn list (`survivors_boss_room()`); the log says "boss room: ... down: run won"
when the boss is gone. Log lines: `survivors: portal:`, `survivors: in a boss room`. Test setting `wave_from=590`
starts the run's clock at 9:50 (the events before it skipped).

Played 2026-12-03: the portal opened 7 m from Link (actor found), stepping in changed the map to InsideTheDekuTree
(log: teleport check, "in a boss room"), the game ran on at 60 fps, but the screen was black and seemed unresponsive. The
camera was 18 m over Link's feet (y 47) and the room's ceiling is about 13 m up (Gohma hangs at y 60): guess, the eye was
outside the room. Fix written: each boss room has `eye_top` (58 for Gohma's), and the camera comes nearer along the same
slope to stay under it (`survivors_boss_room_eye_top`, `host/survivors_camera.c`). Not yet played.

Played 2026-12-03 23:00 with that fix (log): still black, and the user zoomed in to 4.5 m with no change. The pause menu
opened (its screens ran in the log) but did not show; only the host's XP bar showed. Link arrived at `DefeatBoss`
(y 47), moved freely, no event playing. So not the camera: something covers the whole picture, the game's 2D too. Guesses:
Gohma's intro (`Appear` event, started at once by the start-signal patch) fades out and never in; or the arrival event
does not fit that start point. Test written 2026-12-04, not yet played: setting `boss_start=0` turns the start-signal
patch off; log `survivors: boss room watch` (`sv_room_watch`) gives each second for 30 s, then on a change, whether an
event plays, Link's place and the game's screens drawn (a stuck fade shows as `EventFade_00` or `LoadingFade_00`). Two
runs with `wave_from=590`: `boss_start=1` and `boss_start=0`.

Played 2026-12-04 07:55 (`boss_start=1`, log): for 22 s the game's `LoadingFade_00` stayed drawn, the pause menu
(`PlusMenu_00`) under it; no event; Link at `DefeatBoss`. So the black is the map change's loading fade, never lifted.
The game's own Deku Tree teleport (`oot_destinations`, `host/hos_main.c`) arrives at `Entrance` with
`Dm_SY_BancChangeArrive_InsideTheDekuTree_01` (an entry of the same event file); `DefeatBoss` is the after-the-boss
spot. Test written, not yet played: `boss_room_start=` and `boss_room_arrive=` replace the code's pair (empty: the
code's), and the watch line adds `map loading` (`Sequence_IsLoadingBanc`).

Played 2026-12-04: `Entrance` with `Dm_SY_BancChangeArrive_InsideTheDekuTree_01` fades in (the map's front, Link free);
`DefeatBoss` stays black with either event (`map loading 0`, no event, `LoadingFade_00` drawn). Fix written, not yet
played: Gohma's `sv_arenas` entry arrives at `Entrance` with that event, and once the room watch sees no event, the map
loaded and no fade (2 s or more after arrival), Link is put at `put` (11.5 47 67.6, `DefeatBoss`) with
`oot_put_link_turned`. Log `survivors: boss room: the fade is gone: Link put on the boss's floor`.
Played 2026-12-04: the put came 2 s in, after the fade: Link's arrival walk-in at the way in overrode it and the way in
showed. Changed (the user: move Link while the loading still covers the picture): Link is put on the floor every frame
while a `*Fade_*` screen is drawn (`sv_fade_drawn`), then once more as it goes; the boss room check runs every 0.1 s
until Link is in one. Log `survivors: boss room: Link put on the boss's floor ... under the fade, N frames`. Not yet played.
Camera (the user, 2026-12-04: the load made the camera normal): the view goes unbuilt over a second during the load, and
`oot_build_topdown_view` took that as a reason to lock its heading again from the game's camera (90 deg in Lost Woods,
-180 after). A portal step-in sets `survivors_keep_heading`, and the first build after the gap keeps the old heading (log
`survivors: camera heading kept through the map change`). Not yet played.
Played 2026-12-04: Link arrives on Gohma's floor, but the room is the save's: Gohma already beaten there, the room in
its defeated state. **Changed (the user): the portal goes to the game's Boss Rush map** (wiki `notes\ghidra\maps-areas.md`,
"Boss Rush"): Gohma's `sv_arenas` entry is `!banc GohmaStage GohmaStage DreamBossStage_Rematch_Gohma_Start`, a copy of
her room not tied to the save; each boss has its `<Boss>Stage` map and `DreamBossStage_Rematch_<Boss>_Start` event. The
Entrance arrival and the move under the fade are removed; the camera heading kept through the load stays. Not yet played.

Not known yet: whether arriving at `DefeatBoss` sets Gohma's `EntryBossRoom` (her intro), or whether the AI start patch
(`docs/survivors-enemies.md`, "Boss events") makes her fight at once; whether her intro takes the camera; whether the
arrival event fits that start point.

Played 2026-12-04: `!banc GohmaStage GohmaStage DreamBossStage_Rematch_Gohma_Start` loaded her map, Link on her floor, but
the loading fade stayed. Read from the game's event flows (wiki `maps-areas.md`, "Boss Rush"): the leaving event makes the
boot event's starter the actor named like the start point, and `GohmaStage` has none; the game's own rematch passes
starter `DreamRematch` and boot `InsideTheDekuTree_BossAppear`. Now: `!banc GohmaStage GohmaStage@DreamRematch
InsideTheDekuTree_BossAppear keep` ("start@starter", `host/hos_main.c`). Not yet played.

Played 2026-12-04: the Boss Rush room loads, the fade lifts, her intro plays (an event about 20 s). Three issues (the
user), changed, not yet played:
- The intro played under the top-down view: while an event plays (EventMgr +0x68) the view is the game's own camera
  (`oot_build_topdown_view`; log `survivors: camera the game's while an event plays`), the heading kept for after.
- The game's HUD came back after the intro, rebuilt as layouts of their own (`PaHeartGaugeChildNoGauge_00`,
  `PaHeartGaugeChildGauge_00`, `PaGuideCross_00`) plus the rush timer `MiniGameTimer_00`: hidden in `survivors_ui.c`,
  and every pane made again when an event ends.
- The camera's ceiling cap (`eye_top`) pulled the view down: removed. Played 2026-12-04: the roof's roots and props then
  hid the floor. Now the roof is cut away: in a boss room the gameplay camera's near plane is moved just past everything
  higher than `room_cut` metres above the floor (default 11; read while the game runs; 0 off), never nearer than 3 m
  short of Link's feet (`survivors_room_near_apply`, `host/survivors_camera.c`; the projection's fields from the wiki's
  `camera-view-render.md`). The game's near comes back during events and out of the room. The per-piece view test
  (`floor_value`) cannot do it: its pieces are floor cells that hold the room's whole height. Log `survivors: room cut:`.
  Gohma on the ceiling (y 60) is above the cut too. Played 2026-12-04: written at the view build it did not hold (the
  log said near 10.37, the roof still drawn): the camera update writes its own near each frame. Now written in that
  update, from the Field of view row's hook (`host/oot_fov.c`), after the game's near is stored (`main+0x4c52e4`) and
  before the matrix is built. Not yet played.
- Gohma's ceiling phase (her AI: up there until a seed hits her eye; wiki `ai-graphs.md`): a scripted phase. While she is
  more than 5 m above Link, waves come from the zone and the wave the run was at when Link stepped in (the run's clock
  stops in the room, so the life is that time's), from a ring 17-20 m around the room's middle (the map's `center`
  21.0 47.1 67.6), at least 8 m from Link. Her ceiling sequence's endless wait is patched as her pack loads to run once
  for `ceiling_wait` seconds (default 45, after about 15 s of circling and eggs), the same end as her blackboard flag
  `DungeonBossGohma_IsJumpOffImmediately`: her own AI takes her down. Once down the waves stop. Each time she goes up
  again, the same. Log `survivors: boss ceiling:` (the patch) and `survivors: boss room: ... on the ceiling`, `... down
  after N s`. The 30 frames a second of her counter is a guess: the log's time shows the real one.
  Played 2026-12-04: the waves began as the room loaded (she hangs 13 m up before her intro starts) and went on through
  the intro (133 made). Now no phase before her intro has played and ended (or 30 s with no event), and nothing is made
  while an event plays. Log `survivors: boss room: the intro over: the fight starts`.
  Played again 2026-12-04: waves still at once. Two causes in the log: the boss room was looked for once a second, and in
  that gap the field run saw the new map, started again there, caught up to 10:00 and queued wave 14 and its Iron Knuckle;
  and the arrival's own event ended first, so the intro counted as over before the real one began. Now stepping into the
  portal holds the field run (nothing made, its queue cleared) and the room is looked for at every tick until seen (30 s
  at most); the intro is over only after 3 s with no event; and a boss more than 30 m above Link is not on her ceiling.
  Played 2026-12-04: no waves before the fight.
- The boss room's HUD (user, 2026-12-04): no XP bar and no hearts (the player's health) from the arrival until her intro
  is over; then both again. The hearts had been hidden there by mistake: the `PaHeartGaugeChild*` layouts the game makes
  them as after her intro were in the hidden list (`survivors_boss_room_hud`, `host/survivors_ui.c`,
  `host/survivors_xp.c`). Not yet played.

### The field: endless

The field plays the 10-minute table, its boss at 10:00, then one minute without a swarm. From 11:00 a new wave each
minute, its 3 kinds drawn from all the zones' swarm and flying kinds; each wave faster (every 1.0 s, 0.05 s less a wave,
at least 0.5 s), bigger groups (6, +1 every 2 waves, at most 10), more alive (45, +1 a wave, at most 50). Mix-ins from a
random zone every 2 minutes, a mini-boss group every 5, a random zone's boss every 10 (its life grows 12% a minute past
10:00). The health clock factor keeps growing. The run ends only at Link's death or a map change.

### Difficulty (built 2026-12-06, not played)

Three difficulties per level: Normal, Heroic, Master. Table and unlock rules: `docs/survivors-hub.md`, "Difficulty". The
code is `host/survivors_difficulty.c`; the names, run lengths and medallions are `survivors_difficulties` in
`gpu/vk/survivors_select.h`.

- **Clock.** The wave table and the event list stay the 10-minute timeline. In `survivors_waves_tick` the run's clock
  `t` is real seconds. The timeline's seconds are `t` divided by the stretch (1, 1.5, 2), and the waves and events use
  that. So the boss comes at 600 x stretch real seconds: 10:00, 15:00, 20:00. `sv_run_minutes`, which the health by the
  minute (`sv_clock_factor`), the HUD clock and the chase log read, stays real minutes. The endless field starts
  one minute after the boss's real time and keeps its own periods. The setting `wave_from` is real seconds.
- **Health.** The difficulty's factor (x1, x1.75, x3) multiplies the wave life (`survivors_wave_life`), the mini-boss and
  boss lives (`sv_event`, the endless ones too), and the boss-like life of Iron Knuckle and of the fallback boss.
- **Count.** The factor (x1, x1.25, x1.5) multiplies each wave's group size and its alive cap, rounded up
  (`survivors_difficulty_count`), in the field and in the boss room's waves. Mix-in events keep their counts.
- **Swarm kinds.** A role `R_S0..R_S2` (ground) or `R_F0..R_F2` (flying) moves up 0, 1 or 2 places in its own row, and
  stops at the last (`sv_role_kind`). The fallback order (an empty slot, a night-only kind) then starts from the
  new role. Mix-ins, mini-bosses and bosses keep their roles. The endless waves pick kinds without roles: no step.
- **Log** at each run start: `survivors: difficulty: <name>, clock x.., health x.., count x.., swarm step ..`.

## Megabonk, the model

What fan sources say (no official numbers found):

- A stage runs on a clock of about 10 minutes. At the end, a "final swarm" starts.
- Bosses come at set times during the stage.
- Enemy health and damage rise with time (and with kills and curses).

Our "easy" level: 10 minutes, mini-bosses at 3:30 and 7:00, a final swarm from 9:00, a boss at 10:00.

## Base life of each enemy

`MaxLife` from each enemy's pack (`Life/LifeParameters/*.bgyml`, read 2026-12-01 with a script in the session
scratchpad). The values for Stalchild 2, Leever 2, Gohma Larva 2, Deku Baba 2, Peahat 6, Peahat Larva 1, ReDead 12,
Stalfos Weak 18, Business Scrub 100, Skullwalltula 1 match the game log (`survivors: life:`).

| Life | Enemies |
|---|---|
| 1 | Keese (all), Guay, Guay_Flock, Peahat_Larva, Octorok, Moblin, Moblin_Club, BabyDodongo, Bubble_*, Skullwalltula, Shabom, Spike, Biri, Amos, Tailpasaran, FlyingPot |
| 2 | Stalchild, Leever, Leever_Big, Gohma_Larva, Dekubaba, Tektite_Blue, Tektite_Red, Skulltula, Stinger, Floormaster_Little, Bari, Beamos |
| 3-6 | Poe 3, Poe_Hyrule 4, Floormaster 4, Wallmaster 4, Tentacle 3-5, Peahat 6, Dodongo 6, Freezard 6 |
| 8-12 | TorchSlug 8, Stalchild_Big 9, Wolfos 9, Wolfos_White 9, Lizalfos 9, Dinolfos 9, SkullKid 10, ReDead 12, Gibdo 12, LikeLike 12 |
| 18+ | Stalfos (all) 18, DeadHand 18, IronKnuckle (all) 34, Scrub_Business / Scrub_Deku 100 |

## Roles

Status: **spawned** = spawned by `oot_spawn_test` and hit (log). **seen** = the game spawned it in the arena (log).
**not tested** = never spawned in the arena. The behaviour notes come from the original Ocarina of Time, not from this
game: check each one in play.

### Swarm (spawn in big groups; base life 1-2; they come at Link)

| Enemy | Status | Note |
|---|---|---|
| Stalchild | spawned | Night only: spawned in the day it vanishes at once (seen by the user). The arena holds hour 12 (`time=12`), so not in the day level. |
| Leever | spawned | Comes up from the ground and slides at Link. |
| Gohma_Larva | spawned | Hops at Link. |
| Peahat_Larva | seen | Flies at Link. Life 1. |
| Keese | not tested | Flies at Link. Life 1. |
| Guay / Guay_Flock | not tested | Crows; `Guay_Flock` may spawn a group by itself. |
| Tektite_Blue / Red | not tested | Jumps at Link. |
| BabyDodongo | not tested | Runs at Link and blows up. |

### Mix-in (1-3 at a time inside a wave; base life 4-12)

| Enemy | Status | Note |
|---|---|---|
| Peahat | seen | Big spinning flyer. |
| Poe_Hyrule | not tested | Ghost; flies in and out. May be night only, as Stalchild: test it at time=12 first. |
| Dodongo | not tested | Slow, breathes fire. |
| Wolfos | not tested | Fast, blocks. Good in pairs. |
| Stalchild_Big | not tested | A big Stalchild. Night only (guess: as Stalchild). |
| ReDead | seen | Slow; freezes Link with its scream. Use few. |
| LikeLike | not tested | Slow; grabs Link. Use few. |

### Mini-boss (one at a time)

Stalfos_Weak (spawned), Lizalfos, Dinolfos, Gibdo (not tested).

### Boss

IronKnuckle_Silver (not tested; may need adult Link's map). Fallback: two Stalfos_Weak.

### Not for waves

Dekubaba (rooted to one spot), Octorok (lives in water), Scrub_Business / Scrub_Deku (hides, life 100),
Skulltula and Skullwalltula (on walls), Beamos, Amos, Tentacle_*, Shabom, Biri, Bari, Spike, Stinger (dungeon or water
enemies), Moblin (life 1 but in the original it is a big guard; check before use), all bosses and `*_Dictionary`,
`*_Haribote` packs.

## Health: our own table, not `life_scale`

`life_scale` 20 makes Stalfos_Weak 360 and Business Scrub 2000: too spread. Use a health per kind, times a clock factor.

- Health = table value x (1 + 0.12 x minutes into the run), when the enemy is first seen. At 10:00 that is x2.2.
- Bosses do not take the clock factor.
- Enemies not in the table keep `life_scale`.
- The rupee colour stays from the base life (`survivors_xp.c`): swarm green, Peahat / Wolfos blue, ReDead / bosses red.

| Role | Health at 0:00 | Sword hits at 0:00 (20 a hit) |
|---|---|---|
| Keese, Guay, Peahat_Larva | 20 | 1 |
| BabyDodongo | 30 | 2 |
| Stalchild, Leever, Gohma_Larva, Tektite | 40 | 2 |
| Poe_Hyrule | 100 | 5 |
| Peahat | 120 | 6 |
| Wolfos, Dodongo | 150 | 8 |
| Stalchild_Big | 180 | 9 |
| LikeLike | 200 | 10 |
| ReDead | 240 | 12 |
| Mini-boss (Stalfos_Weak, Lizalfos) | 600 | 30 |
| Boss (IronKnuckle_Silver) | 3000 | 150 |

Check of the player's side: at 10:00 with Sword Damage 5 (x2) and Sword Speed 5 (0.9^5: a swing every 0.53 s) the sword
does about 75 a second to one enemy. A Leever then has 88: 2 hits, as at 0:00. The boss: about 40 s of sword alone,
less with items.

## Enemy versions (tiers), 2026-12-10

Compiled (`clang -fsyntax-only`), not built or played. The user: a harder enemy is the game's own harder version of
that enemy, not a stronger copy; easy enemies keep coming to the end; each wave row is fixed, the same every run.

- Each wave slot names a role (as before) and a tier: easy, medium or hard (`SvWave.tiers`, `host/survivors_waves.c`).
- The tier picks the family's version (`sv_versions`): a zone kind found in a family row spawns as that row's version
  for the slot's tier; a tier with no version takes the next easier one. Families with one version spawn their one.
- A medium or hard slot whose family has no version of that tier takes the zone's first role whose family has one
  (`sv_slot`), so a hard slot spawns a real hard version where the zone has any.
- Life: one fixed value per version (`sv_health`), the same all run. Past the boss's time (the endless field) it grows
  12% a minute; the run's difficulty (x1, x1.75, x3) multiplies it. Damage, attack speed and walk speed are each
  version's own game values. Colour is each version's own game look (no tint).
- Mix-ins and mini-boss groups (`sv_events`) are not tiered: they spawn their named kinds. A mini-boss leader's life is
  its version's life x 1.5 (forest 3:30: Stalfos_Weak 210 + 140, was 852 + 852).
- Not tried as waves yet: Bubble_Green_Big, Wolfos_White, Leever_Big, Dinolfos, Stalchild_Big, Bari, Poe_Hyrule,
  Keese_Ice (log `survivors: waves: kind ... NOT seen alive` tells). Not verified: Keese_Fire and Bubble element effects.
- Log: each wave line names every slot: `<version> (<tier>, life N)`.

Families (`sv_versions`): Keese / Keese_Fire / Keese_Ice; Bubble_Green / Bubble_Blue / Bubble_Green_Big;
Tektite_Red / - / Tektite_Blue; Leever / - / Leever_Big; Floormaster_Little / - / Floormaster; Moblin / - / Moblin_Club;
Lizalfos / - / Dinolfos; Stalchild / - / Stalchild_Big; Peahat_Larva / - / Peahat; BabyDodongo / - / Dodongo;
Wolfos / - / Wolfos_White; Stalfos_Weak / - / Stalfos; Biri / - / Bari; Poe / - / Poe_Hyrule.

Life per version (Normal): Keese 20, Keese_Fire 45, Keese_Ice 70; Guay, Guay_Flock, Peahat_Larva, Shabom, Biri,
FlyingPot 20; BabyDodongo, Bubble_Green, Stinger, Dekubaba 25; Bubble_Blue, Bubble_Red, Bubble_White 60;
Bubble_Green_Big 220; Stalchild, Leever, Gohma_Larva, Tailpasaran 30; Tektite_Red, Floormaster_Little 35; Spike 45;
Poe 50; Tektite_Blue 90; ShellBlade, DeadHand_Hand, TorchSlug 100; Wolfos 110; Moblin, SkullKid 120; Freezard 150;
LikeLike, Amos 180; Poe_Hyrule, Wallmaster 200; ReDead 220; Peahat, Dodongo, Gibdo, Anubis 250; Leever_Big 260;
Stalchild_Big 280; Floormaster, Bari 300; Stalfos_Weak 140; Lizalfos 160; Wolfos_White 400; Moblin_Club, Dinolfos 450;
Stalfos 500. Link's sword alone does about 19 a hit (round 5 log).

What spawns in each zone (day; the graveyard also at night). Share: the slot's part of the wave's spawns.

#### field

| Time | Spawns (share) |
|---|---|
| 0:00 | Leever easy 30 (100%) |
| 0:45 | Keese easy 20 (70%), Leever easy 30 (30%) |
| 1:30 | Gohma_Larva easy 30 (70%), Keese easy 20 (15%), Keese_Fire medium 45 (15%) |
| 2:15 | Leever easy 30 (70%), Gohma_Larva easy 30 (15%), Keese_Fire medium 45 (15%) |
| 3:00 | Guay easy 20 (70%), Keese easy 20 (15%), Keese_Fire medium 45 (15%) |
| 3:30 | Gohma_Larva easy 30 (80%), Keese_Fire medium 45 (20%) |
| 4:15 | Tektite_Red easy 35 (60%), Leever easy 30 (13%), Keese_Fire medium 45 (13%), Keese_Fire medium 45 (13%) |
| 5:00 | Peahat_Larva easy 20 (55%), Leever easy 30 (15%), Keese_Fire medium 45 (15%), Leever_Big hard 260 (15%) |
| 5:45 | Gohma_Larva easy 30 (50%), Tektite_Red easy 35 (17%), Keese_Fire medium 45 (17%), Tektite_Blue hard 90 (17%) |
| 6:30 | Keese easy 20 (50%), Guay easy 20 (17%), Keese_Fire medium 45 (17%), Leever_Big hard 260 (17%) |
| 7:00 | Keese easy 20 (80%), Leever_Big hard 260 (20%) |
| 7:45 | Leever easy 30 (45%), Keese_Fire medium 45 (18%), Leever_Big hard 260 (18%), Tektite_Blue hard 90 (18%) |
| 8:30 | Tektite_Red easy 35 (40%), Keese_Fire medium 45 (20%), Tektite_Blue hard 90 (20%), Leever_Big hard 260 (20%) |
| 9:00 | Leever easy 30 (25%), Keese_Fire medium 45 (25%), Leever_Big hard 260 (25%), Tektite_Blue hard 90 (25%) |

#### forest

| Time | Spawns (share) |
|---|---|
| 0:00 | Gohma_Larva easy 30 (100%) |
| 0:45 | Bubble_Green easy 25 (70%), Gohma_Larva easy 30 (30%) |
| 1:30 | Keese easy 20 (70%), Bubble_Green easy 25 (15%), Keese_Fire medium 45 (15%) |
| 2:15 | Gohma_Larva easy 30 (70%), Keese easy 20 (15%), Bubble_Blue medium 60 (15%) |
| 3:00 | Bubble_Green easy 25 (70%), Bubble_Green easy 25 (15%), Keese_Fire medium 45 (15%) |
| 3:30 | Keese easy 20 (80%), Keese_Fire medium 45 (20%) |
| 4:15 | Floormaster_Little easy 35 (60%), Gohma_Larva easy 30 (13%), Bubble_Blue medium 60 (13%), Keese_Fire medium 45 (13%) |
| 5:00 | Keese easy 20 (55%), Gohma_Larva easy 30 (15%), Bubble_Blue medium 60 (15%), Keese_Ice hard 70 (15%) |
| 5:45 | Keese easy 20 (50%), Floormaster_Little easy 35 (17%), Bubble_Blue medium 60 (17%), Floormaster hard 300 (17%) |
| 6:30 | Bubble_Green easy 25 (50%), Bubble_Green easy 25 (17%), Bubble_Blue medium 60 (17%), Keese_Ice hard 70 (17%) |
| 7:00 | Bubble_Green easy 25 (80%), Keese_Ice hard 70 (20%) |
| 7:45 | Gohma_Larva easy 30 (45%), Bubble_Blue medium 60 (18%), Keese_Ice hard 70 (18%), Floormaster hard 300 (18%) |
| 8:30 | Floormaster_Little easy 35 (40%), Bubble_Blue medium 60 (20%), Floormaster hard 300 (20%), Keese_Ice hard 70 (20%) |
| 9:00 | Gohma_Larva easy 30 (25%), Bubble_Blue medium 60 (25%), Keese_Ice hard 70 (25%), Floormaster hard 300 (25%) |

#### mountain

| Time | Spawns (share) |
|---|---|
| 0:00 | BabyDodongo easy 25 (100%) |
| 0:45 | Keese easy 20 (70%), BabyDodongo easy 25 (30%) |
| 1:30 | Tektite_Red easy 35 (70%), Keese easy 20 (15%), Keese_Fire medium 45 (15%) |
| 2:15 | BabyDodongo easy 25 (70%), Tektite_Red easy 35 (15%), Keese_Fire medium 45 (15%) |
| 3:00 | Bubble_Red easy 60 (70%), Keese easy 20 (15%), Keese_Fire medium 45 (15%) |
| 3:30 | Tektite_Red easy 35 (80%), Keese_Fire medium 45 (20%) |
| 4:15 | TorchSlug easy 100 (60%), BabyDodongo easy 25 (13%), Keese_Fire medium 45 (13%), Keese_Fire medium 45 (13%) |
| 5:00 | Keese easy 20 (55%), BabyDodongo easy 25 (15%), Keese_Fire medium 45 (15%), Dodongo hard 250 (15%) |
| 5:45 | Tektite_Red easy 35 (50%), TorchSlug easy 100 (17%), Keese_Fire medium 45 (17%), Dodongo hard 250 (17%) |
| 6:30 | Keese easy 20 (50%), Bubble_Red easy 60 (17%), Keese_Fire medium 45 (17%), Tektite_Blue hard 90 (17%) |
| 7:00 | Keese easy 20 (80%), Dodongo hard 250 (20%) |
| 7:45 | BabyDodongo easy 25 (45%), Keese_Fire medium 45 (18%), Dodongo hard 250 (18%), Dodongo hard 250 (18%) |
| 8:30 | TorchSlug easy 100 (40%), Keese_Fire medium 45 (20%), Dodongo hard 250 (20%), Dodongo hard 250 (20%) |
| 9:00 | BabyDodongo easy 25 (25%), Keese_Fire medium 45 (25%), Tektite_Blue hard 90 (25%), Dodongo hard 250 (25%) |

#### water

| Time | Spawns (share) |
|---|---|
| 0:00 | Tektite_Red easy 35 (100%) |
| 0:45 | Keese easy 20 (70%), Tektite_Red easy 35 (30%) |
| 1:30 | Biri easy 20 (70%), Keese easy 20 (15%), Keese_Fire medium 45 (15%) |
| 2:15 | Tektite_Red easy 35 (70%), Biri easy 20 (15%), Keese_Fire medium 45 (15%) |
| 3:00 | Shabom easy 20 (70%), Keese easy 20 (15%), Keese_Fire medium 45 (15%) |
| 3:30 | Biri easy 20 (80%), Keese_Fire medium 45 (20%) |
| 4:15 | Spike easy 45 (60%), Tektite_Red easy 35 (13%), Keese_Fire medium 45 (13%), Keese_Fire medium 45 (13%) |
| 5:00 | Stinger easy 25 (55%), Tektite_Red easy 35 (15%), Keese_Fire medium 45 (15%), Tektite_Blue hard 90 (15%) |
| 5:45 | Biri easy 20 (50%), Spike easy 45 (17%), Keese_Fire medium 45 (17%), Tektite_Blue hard 90 (17%) |
| 6:30 | Keese easy 20 (50%), Shabom easy 20 (17%), Keese_Fire medium 45 (17%), Bari hard 300 (17%) |
| 7:00 | Keese easy 20 (80%), Tektite_Blue hard 90 (20%) |
| 7:45 | Tektite_Red easy 35 (45%), Keese_Fire medium 45 (18%), Tektite_Blue hard 90 (18%), Tektite_Blue hard 90 (18%) |
| 8:30 | Spike easy 45 (40%), Keese_Fire medium 45 (20%), Tektite_Blue hard 90 (20%), Tektite_Blue hard 90 (20%) |
| 9:00 | Tektite_Red easy 35 (25%), Keese_Fire medium 45 (25%), Bari hard 300 (25%), Tektite_Blue hard 90 (25%) |

#### desert

| Time | Spawns (share) |
|---|---|
| 0:00 | Leever easy 30 (100%) |
| 0:45 | Guay easy 20 (70%), Leever easy 30 (30%) |
| 1:30 | Leever easy 30 (70%), Guay easy 20 (15%), Keese_Fire medium 45 (15%) |
| 2:15 | Leever easy 30 (70%), Leever easy 30 (15%), Keese_Fire medium 45 (15%) |
| 3:00 | Keese easy 20 (70%), Guay easy 20 (15%), Keese_Fire medium 45 (15%) |
| 3:30 | Leever easy 30 (80%), Keese_Fire medium 45 (20%) |
| 4:15 | Leever easy 30 (60%), Leever easy 30 (13%), Keese_Fire medium 45 (13%), Keese_Fire medium 45 (13%) |
| 5:00 | Keese easy 20 (55%), Leever easy 30 (15%), Keese_Fire medium 45 (15%), Leever_Big hard 260 (15%) |
| 5:45 | Leever easy 30 (50%), Leever easy 30 (17%), Keese_Fire medium 45 (17%), Leever_Big hard 260 (17%) |
| 6:30 | Guay easy 20 (50%), Keese easy 20 (17%), Keese_Fire medium 45 (17%), Leever_Big hard 260 (17%) |
| 7:00 | Guay easy 20 (80%), Leever_Big hard 260 (20%) |
| 7:45 | Leever easy 30 (45%), Keese_Fire medium 45 (18%), Leever_Big hard 260 (18%), Leever_Big hard 260 (18%) |
| 8:30 | Leever easy 30 (40%), Keese_Fire medium 45 (20%), Leever_Big hard 260 (20%), Leever_Big hard 260 (20%) |
| 9:00 | Leever easy 30 (25%), Keese_Fire medium 45 (25%), Leever_Big hard 260 (25%), Leever_Big hard 260 (25%) |

#### graveyard (day)

| Time | Spawns (share) |
|---|---|
| 0:00 | Floormaster_Little easy 35 (100%) |
| 0:45 | Keese easy 20 (70%), Floormaster_Little easy 35 (30%) |
| 1:30 | Floormaster_Little easy 35 (70%), Keese easy 20 (15%), Keese_Fire medium 45 (15%) |
| 2:15 | Floormaster_Little easy 35 (70%), Floormaster_Little easy 35 (15%), Keese_Fire medium 45 (15%) |
| 3:00 | Poe easy 50 (70%), Keese easy 20 (15%), Keese_Fire medium 45 (15%) |
| 3:30 | Floormaster_Little easy 35 (80%), Keese_Fire medium 45 (20%) |
| 4:15 | Floormaster_Little easy 35 (60%), Floormaster_Little easy 35 (13%), Keese_Fire medium 45 (13%), Keese_Fire medium 45 (13%) |
| 5:00 | Keese easy 20 (55%), Floormaster_Little easy 35 (15%), Keese_Fire medium 45 (15%), Floormaster hard 300 (15%) |
| 5:45 | Floormaster_Little easy 35 (50%), Floormaster_Little easy 35 (17%), Keese_Fire medium 45 (17%), Floormaster hard 300 (17%) |
| 6:30 | Keese easy 20 (50%), Poe easy 50 (17%), Keese_Fire medium 45 (17%), Floormaster hard 300 (17%) |
| 7:00 | Keese easy 20 (80%), Floormaster hard 300 (20%) |
| 7:45 | Floormaster_Little easy 35 (45%), Keese_Fire medium 45 (18%), Floormaster hard 300 (18%), Floormaster hard 300 (18%) |
| 8:30 | Floormaster_Little easy 35 (40%), Keese_Fire medium 45 (20%), Floormaster hard 300 (20%), Floormaster hard 300 (20%) |
| 9:00 | Floormaster_Little easy 35 (25%), Keese_Fire medium 45 (25%), Floormaster hard 300 (25%), Floormaster hard 300 (25%) |

#### graveyard (night)

| Time | Spawns (share) |
|---|---|
| 0:00 | Stalchild easy 30 (100%) |
| 0:45 | Keese easy 20 (70%), Stalchild easy 30 (30%) |
| 1:30 | Floormaster_Little easy 35 (70%), Keese easy 20 (15%), Keese_Fire medium 45 (15%) |
| 2:15 | Stalchild easy 30 (70%), Floormaster_Little easy 35 (15%), Keese_Fire medium 45 (15%) |
| 3:00 | Poe easy 50 (70%), Keese easy 20 (15%), Keese_Fire medium 45 (15%) |
| 3:30 | Floormaster_Little easy 35 (80%), Keese_Fire medium 45 (20%) |
| 4:15 | Stalchild easy 30 (60%), Stalchild easy 30 (13%), Keese_Fire medium 45 (13%), Keese_Fire medium 45 (13%) |
| 5:00 | Keese easy 20 (55%), Stalchild easy 30 (15%), Keese_Fire medium 45 (15%), Stalchild_Big hard 280 (15%) |
| 5:45 | Floormaster_Little easy 35 (50%), Stalchild easy 30 (17%), Keese_Fire medium 45 (17%), Stalchild_Big hard 280 (17%) |
| 6:30 | Keese easy 20 (50%), Poe easy 50 (17%), Keese_Fire medium 45 (17%), Floormaster hard 300 (17%) |
| 7:00 | Keese easy 20 (80%), Stalchild_Big hard 280 (20%) |
| 7:45 | Stalchild easy 30 (45%), Keese_Fire medium 45 (18%), Stalchild_Big hard 280 (18%), Stalchild_Big hard 280 (18%) |
| 8:30 | Stalchild easy 30 (40%), Keese_Fire medium 45 (20%), Stalchild_Big hard 280 (20%), Stalchild_Big hard 280 (20%) |
| 9:00 | Stalchild easy 30 (25%), Keese_Fire medium 45 (25%), Floormaster hard 300 (25%), Stalchild_Big hard 280 (25%) |

## The wave table

Each wave has one main enemy (70% of spawns) and 1 or 2 others. "Every" is seconds between groups. "Group" is how many
spawn (one a frame) on the ring (`ring_min` to `ring_max`, now 8 to 12 m). "Most" is the most enemies alive at once
(all `Enemy_` actors in `sv_foes` seen in the last 2 s, the game's own too): a group is cut to fit under it.

| Time | Main | Others | Every | Group | Most |
|---|---|---|---|---|---|
| 0:00 | Leever | - | 3.0 | 2 | 8 |
| 0:45 | Keese | Leever | 2.5 | 3 | 12 |
| 1:30 | Gohma_Larva | Keese | 2.5 | 3 | 15 |
| 2:15 | Leever | Gohma_Larva; 1 Peahat at 2:30 | 2.0 | 3 | 18 |
| 3:00 | Guay | Keese | 2.0 | 4 | 20 |
| 3:30 | **Mini-boss: Stalfos_Weak** | Gohma_Larva | 3.0 | 2 | 12 |
| 4:15 | Tektite_Blue | Leever | 2.0 | 4 | 22 |
| 5:00 | Peahat_Larva | Leever; 2 Peahat | 1.8 | 4 | 25 |
| 5:45 | Gohma_Larva | Tektite_Blue; 2 Wolfos | 1.8 | 4 | 28 |
| 6:30 | Keese | Guay | 1.5 | 5 | 30 |
| 7:00 | **Mini-boss: Lizalfos, 2 Wolfos** | Keese | 3.0 | 2 | 15 |
| 7:45 | Leever | BabyDodongo; 2 Dodongo at 8:00; 1 ReDead at 8:20 | 1.5 | 5 | 35 |
| 8:30 | Tektite_Blue | Keese; 1 LikeLike at 8:40 | 1.2 | 5 | 38 |
| 9:00 | **Final swarm**: Leever, Keese, Gohma_Larva, Tektite_Blue (alike) | - | 1.0 | 6 | 45 |
| 10:00 | **Boss: IronKnuckle_Silver** | swarm stops | - | - | - |

- The clock starts `spawn_first` (5) s after Link is first seen in the field. It stops while the level-up cards show,
  and a gap over 0.5 s between two ticks (the game paused) is not counted. Leaving the field ends the run.
- Boss: if no live `Enemy_IronKnuckle_Silver` is seen 10 s after its spawn, two `Enemy_Stalfos_Weak` come instead.
  The boss gone for 2 s after it was seen: the run is won (log only; nothing on screen yet).
- Logs: `survivors: waves:` (run start, each wave, each event, the boss, spawns not created).
- Not done: a clock on screen, a win or lose screen, a lower damage to Link for easy.

## To find out before or while building

- How many enemies the game keeps alive at once. `spawn_max` is 30 now; 45 is not tested.
- Which "not tested" enemies spawn on Hyrule Field's ground and come at Link. Test each with `spawn=<name>` in
  `triforce_survivors.ini` first.
- Spawn height on slopes (roadmap item 5) matters more with groups of 6.
- How much damage each enemy does to Link. It is the game's own now; easy mode may need it lowered.
- Whether to keep the enemies the game spawns itself in the field (Peahat, ReDead, Business Scrub, Skullwalltula).

## Day and night

- The table above is the day level (the arena's `time=12`). Stalchild vanish at once in the day (seen by the user), so
  it has none.
- A night level (`time=0`, not tested) could use Stalchild as the main swarm, Stalchild_Big as mix-in, and Poe_Hyrule.
  Not known: which day enemies (Peahat, Leever) still come out at night in this game, and whether the top-down view
  is bright enough.
