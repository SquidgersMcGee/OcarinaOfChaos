# Triforce Survivors: enemies and their quirks

When to use this: before you put an enemy in a wave (`host/survivors_waves.c`) or in `spawn=` (`triforce_survivors.ini`).
Roles, life and health are in [survivors-waves.md](survivors-waves.md).

## How to read it

A **link** is a pointer the game's map gives a placed enemy: a partner, a platform, a marker. An enemy that we spawn has
no links. The counts come from a scan of 160 map files on 2026-12-02: "4 of 4" means 4 of the 4 placed enemies have the link.

- A link in the map does not prove the enemy needs it. Only `Enemy_MiddleBoss_Lizalfos` is proven to crash without one.
- No link in the map does not prove the enemy works. It may still need water, a wall or night.
- **created** = the log shows it was made without a crash. It does not show that it moves.
- **hit** = the log shows Link hit it.
- The user saw a few spawned enemies frozen on 2026-12-02. Which ones is not known yet.
- Names below leave out `Enemy_`.

## Never spawn

| Enemy | Why |
|---|---|
| MiddleBoss_Lizalfos | Crashes. Needs a partner (6 of 6) and 2 platforms (`Scaffold`, 6 of 6). The code refuses it (`survivors_create_from`). Use the normal `Lizalfos`. |

## Special conditions

| Enemy | Condition | Known from |
|---|---|---|
| Stalchild | Night only. By day it vanishes. | seen by the user |
| Stalchild_Big, Poe_Hyrule | May be night only | not tested |
| Keese, Guay, Peahat, Bubble, Poe | Stay in the air | note in the ini |
| Octorok, Tentacle, Biri, Bari, Stinger, Spike, ShellBlade | Dungeon or water enemies | the original game, not tested |
| Skulltula, Skullwalltula | On walls | the original game, not tested |
| Dekubaba | Stays in one place | the original game, not tested |
| ReDead | Its scream freezes Link. Use few. | the original game; seen in the arena |
| LikeLike, Wallmaster, Floormaster | Grab Link. Use few. | the original game, not tested |

## No links in any map (the best ones to try first)

Keese, Keese_Fire, Keese_Ice, Moblin, Moblin_Club, Dodongo, BabyDodongo, Wolfos, Wolfos_White, Peahat, Poe, Poe_Big,
Poe_Hyrule, ReDead, LikeLike, Freezard, TorchSlug, Stalfos_ForChild, Amos, Beamos, Bubble_Green_Big, Dekubaba,
Dekubaba_Withered, Leever_Fixed, Guay_Fixed, Gohma_Egg, FlyingPot, Scrub_Business, Scrub_Mad, Shabom, ShellBlade, Spike,
Stinger, Tailpasaran, Tentacle, TrickyDoor, Keese_Truth, Floormaster_Truth, Skulltula_Truth, MiddleBoss_DarkLink.

Of these, ReDead and Peahat were seen in the arena, and MiddleBoss_DarkLink was created. The rest are not tested.

## Partner link (the same risk as MiddleBoss_Lizalfos: test alone first)

| Enemy | Link in the maps | Tested |
|---|---|---|
| Dinolfos | another Dinolfos, 12 of 12 | no |
| Lizalfos | another Lizalfos, 4 of 4 | no |
| Stalfos | another Stalfos, 8 of 9 | no |
| Stalfos_AlwaysRespawn | partner, 4 of 4 | no |
| Stalfos_Weak | partner, 6 of 7 | spawned and hit |
| IronKnuckle_Black and _White | each other and a chair, 2 of 2 | no |
| Scrub_Deku_Brothers | brothers, 3 of 9 | no |
| SkullKid | partner, 1 of 3: probably works alone | no |
| Octorok | partner, 1 of 40: probably works alone | no |

## Marker link (a `DestinationAnchor`, a point in the room)

Most or all have it, so it may be needed: Anubis 4 of 4, Bari 4 of 4, Bubble_White 3 of 3, Stinger_UnderWater 9 of 9,
Peahat_Larva_Independent 16 of 16, Floormaster 9 of 12, Wallmaster 7 of 11 (plus `HomePos`, 4), DeadHand 3 of 3 (plus its
hands), MiddleBoss_BigOcto 2 of 2, MiddleBoss_FlareDancer 3 of 3.

Some have none, so it is probably not needed: Bubble_Blue 4 of 8, Tektite_Red 6 of 15, Bubble_Green 2 of 6, Biri 6 of 20,
Gibdo 2 of 7, Tektite_Blue 15 of 77, Bubble_Red 1 of 33, Skulltula 1 of 34.

## Object link

| Enemy | Linked to |
|---|---|
| IronKnuckle_Silver | pillar and chair, 3 of 3 |
| Poe_Flat, Poe_Sharp | a tombstone, 2 of 2 |
| Poe_Amy, _Beth, _Joelle | pictures, marker |
| Amos_AlwaysRespawn | a floor switch, 3 of 3 |
| CrazyFloorTile | a floor sign, 11 of 13 |
| Scrub_ForestStage | stage positions, 18 of 18 |
| Scrub_*_Leaf | their scrub |
| Skulltula_Gold | map icon markers, 22 of 114: probably not needed |

## Mid-bosses

| Enemy | Linked to | Seen |
|---|---|---|
| MiddleBoss_FlareDancer | marker, 3 of 3 | created, hit 12 times |
| MiddleBoss_IronKnuckle_Nabooru | pillar, chair, marker, 2 of 2 | created, hit 16 times |
| MiddleBoss_GerudoThief | door, key, person, marker, 1 of 2 | created, hit 3 times |
| MiddleBoss_Poe_Meg | marker, candlestick, 1 of 2 | created, hit 2 times |
| MiddleBoss_BigOcto | marker, 2 of 2 | created |
| MiddleBoss_DarkLink | nothing, 0 of 2 | created |

## Bosses (all were built for their own room)

| Enemy | Linked to | Seen |
|---|---|---|
| Gohma | start position, marker | created |
| Dodongo (King) | marker | created |
| Barinade | marker | created |
| PhantomGanon | markers, picture ghosts, painting, start position | created |
| Volvagia | markers Zero to Eight, start position | created |
| Morpha | action marker, marker | created |
| BongoBongo | both hands, start position, marker | created |
| Twinrova | marker | in `spawn=`; not yet seen in a log |
| Kotake, Koume | each other, battle manager | no |
| Ganondorf | breakable floor, marker | no |
| Ganon | rubble, thunder manager, marker | no |

## Boss events: why some bosses never attack or never finish dying (2026-12-03)

Seen by the user (kill test, Lost Woods level): Iron Knuckle (Nabooru) does not attack and does not die; several bosses stay
as a shell after death, or vanish and leave an invisible wall of their shape. Dark Link and Poe Meg attack and die properly.

Read from each boss's pack (`Game/DungeonBossCommonParam/<boss>.game__enemy__DungeonBossCommonParam.bgyml`, key
`EventStartParameters`): a story boss hands its death to a story event, started when it dies (`Die`), and some its start
(`Appear`).

| Boss | `Die` event | Other |
|---|---|---|
| MiddleBoss_IronKnuckle_Nabooru | `SageOfSpirit_MiddleBossEnd` | its map entry links a `DestinationAnchor` named `MiddleBossEnd` |
| DungeonBoss_Dodongo (King) | `Get_StoneOfFire_DefeatBoss` (the Goron Ruby) | |
| DungeonBoss_PhantomGanon | `ForestTemple_SageOfForest_PhantomGanonDefeat` | |
| DungeonBoss_Barinade | `Get_StoneOfWater_DestroyBoss` (Zora's Sapphire) | |
| DungeonBoss_Gohma | a Deku Tree event (name cut in the dump) | `Appear`: `InsideTheDekuTree_BossAppear` |
| MiddleBoss_FlareDancer, MiddleBoss_DarkLink, MiddleBoss_Poe_Meg, MiddleBoss_BigOcto | none | Dark Link and Meg seen dying properly |
| MiddleBoss_GerudoThief | no boss param file | its death forces a cutscene (user) |

- So: in our arena the death event does not run, or runs only in part (guess: the model hidden by the event, the actor and
  body left). If it did run, it would give story items and set story flags. read (packs); the link to what the user saw
  is a guess, strong (every boss with a `Die` event that was killed failed; the two without one died).
- The brains of Gohma, King Dodongo and Iron Knuckle (Nabooru) use `BossCommon.StartEvent` with `IsStartBattle`,
  `PreBattle`, `IsBootDemo`, `IsMetConditinEventOne` (names in `*.brain.root.ainb`); Dark Link's brain has none of them.
  guess: these bosses wait for their battle-start event, which is why Iron Knuckle never attacks. What sets
  `IsStartBattle` is not read yet (needs the AINB node graph, not only its names).
- Common to the bosses: event AI `DungeonBossCommon.event.root.ain` (EventPerformerParam), whose names include
  `EventTriggerRequestDeath`, `EventTriggerDeathSignal`, `EventTriggerDeath{Enable,Disable}IsAllowDeathDuringEvent`. read.
- User, 2026-12-03: King Dodongo attacks (it has no `Appear` event); Gohma does not attack (it has one); Iron Knuckle
  (Nabooru) does not attack (no `Appear` event: guess, its throne sit waits for its room's start).
- Tried 2026-12-03 and removed: renaming `EventStartParameters` in the boss packs at decode time (a hook in
  `host/hos_zstd.c`). The log showed the rename for Iron Knuckle; it still never stood up or died (user). The user wants the
  `Die` events kept: the boss is the level's last enemy, so its ending event can be started at the end of the level.
- Guts, read (packs): Dodongo, Gohma, Phantom Ganon, Barinade use `Life/HealParameters/DungeonBossCommon`
  (`EnableGutsBlackboardKeys: DungeonBossCommon_IsEnableGuts`, blackboard start value true): they stay at 1 life until
  their story event turns it off. Iron Knuckle, Dark Link, Flare Dancer have no guts. Accepted by the user (end the level
  with the boss's event).
- Death waits for a signal, read: `EnemyCommon` `DeathReasonProcedures` `LifeDepleted` has `IsWaitForSignal` true; the
  story bosses use `DungeonBossCommon` or `IronKnuckle` tables, Dark Link its own; Dark Link's event AI is its own
  (`Enemy_MiddleBoss_DarkLink.event.root.ain`), the story bosses' is the shared `DungeonBossCommon.event.root.ain`.
  guess: the signal comes from that event AI.
- Iron Knuckle (Nabooru) never starts fighting (user): it stays in its waiting (sitting) state, and a death there is
  likely what leaves it stuck. Its `Sit` module tests damage, contact with Link and `EnemyCommon.SelectorCheckDungeonRoom`
  (in or out of its dungeon room). Its brain names `IsStartBattle` (as a plug name, not a blackboard key: its AINB
  blackboard holds only `IsSweepOutInitialized`), `BossCommon.StartEvent.module`, `QueryLogicGetBool`, `ReturnFromDemo`
  and `QueryActorIsDebugCreate`. read (AINB names, version 0x408; no decoder for this version yet).
- Decoded 2026-12-03 (`triforce-tools\ainb\ainb_dump.py`; wiki `notes\ghidra\ai-graphs.md`): Iron Knuckle's brain goes to
  battle (brain verb 6) only when the map logic plug `IsStartBattle` OR debug create is true, else stays idle; Gohma waits
  for the logic plug `EntryBossRoom`. Fix, not yet played: while a Survivors level plays, `survivors_unpacked`
  (`host/survivors_waves.c`, called by `host/hos_zstd.c` after a whole-file decode) makes every choice that waits on
  those two plugs take its True child (offline test: Iron Knuckle 3 choices, Gohma 1, Dark Link and Meg none). Log
  `survivors: boss start: ...`. No line for a boss: its pack went through the stream decode (not hooked).
- Played 2026-12-03 (user): Iron Knuckle stood up and fought; its death then played the whole Sage of Spirit cutscene
  (its `Die` event). Not wanted: no story cutscenes in Survivors. So the same patch also renames `EventStartParameters`
  in every BYML of a decoded pack again (log `survivors: boss events: <file>: ... renamed`), and `EnableGutsBlackboardKeys`
  in `Life/HealParameters/DungeonBossCommon` (King Dodongo, Gohma, Phantom Ganon), so no boss has guts in Survivors and
  dies at 0 life (user: "switch it off"). Barinade has no guts: its `LifeParam` uses the default heal settings (its AI sets
  the guts key, to no effect).
- Played 2026-12-03 (user, log): with both keys renamed, Iron Knuckle went back to not attacking, and most bosses still
  did not die properly. So renaming `EventStartParameters` also breaks its start (its brain's `BossCommon.StartEvent`
  reads it). Both renames removed again; only the start-signal patch stays.
- Now (user: no story cutscene; the boss's own death, without the camera taken; kill then remove), written 2026-12-03,
  offline test passed, not yet played. In `survivors_unpacked`: (1) the start-signal patch; (2) the parent of each brain's
  `BossCommon.StartEvent.module` with `EventParamKey` `Die` (Gerudo Thief: `Death`) points at the brain's own
  `ExecuteGenericDummyAction` instead (Iron Knuckle, Gohma, King Dodongo, Phantom Ganon, Barinade, Gerudo Thief; log
  `survivors: boss death: ...`); the boss data stays as it is; (3) `EnableGutsBlackboardKeys` renamed (King Dodongo, Gohma,
  Phantom Ganon; log `survivors: boss guts: ...`). In `sv_boss_reap` (`survivors_waves_tick`, waves on or off): a boss
  (`Enemy_DungeonBoss_*`, `Enemy_MiddleBoss_*`) whose life ran out and that still updates 6 s later gets the game's remove
  request (`survivors_actor_remove`; log `survivors: boss end: ... removed`).
- Guts in the AI, read: the bosses' "chance time" steps turn `DungeonBossCommon_IsEnableGuts` off and back on (Dodongo's
  weak-point hit, Gohma's and Barinade's chance time, Gohma's fall from the ceiling).
- Every boss brain (Iron Knuckle, Gohma, Phantom Ganon, Dark Link, Flare Dancer, Meg) asks `QueryActorIsDebugCreate`.
  guess: a boss made by the developers' debug create skips its room's start. Not found yet where the game keeps that mark
  (Ghidra: the strings `DebugCreateParam`, `DebugCreateMode` are placement-correction settings only,
  `build\ghidra\bossstart_debugcreate_fns_2026-12-03.c`).

## Enemies that walk away from Link to a far spot (2026-12-07)

The user saw enemies stop chasing and go past Link, as if to a spot far away. From the 17:44 Lost Woods log
(`chase: diag` every 2 s, saved in a session scratchpad):

- `Enemy_Floormaster_Little`: of 25 steps that took one farther from Link, 16 pointed within 20 degrees of the map's
  point 0, 0 (chance alone: about 3). Its brain sets its home on start from the blackboard `FloormasterLittle_HomePos`,
  which is 0, 0, 0 unless a big Floormaster gives one (`Enemy_Floormaster_Little.brain.root`, node 9
  `OneShotSetActorHomePosAndRot`). So a lost hand walks home to 0, 0.
- `Enemy_Bubble_Green`: it flies at Link, goes 10 to 15 m past him, stops, and stays there while Link walks off, until
  the chase move puts it near him again. Its land battle is the Blue Bubble's graph (AI.Global). 14 of 59 steps away pointed at
  0, 0, 12 at the place it was first seen: no single cause found.
- Other enemies seldom do it (Keese 1 of 82, Gohma larvae 3 of 41).
- A scroll moves an enemy 250 m and leaves its home where it was (`notes\ghidra\crashes.md`).

Fix written 2026-12-07, compiled, **not played**: `survivors_chase.c` `chase_home_on_link` puts every enemy's home on
Link each 0.25 s (not the rooted Deku Babas), so a lost enemy walks back to Link. The home is at actor `+0x2ec`, read
from the game's getter `main+0xd6dfe0` (Ghidra, `notes\ghidra\enemy-sight.md`); not proven in a run. The log line
`survivors: chase: home of <enemy> ... was x y z, it stood at ...` (once a kind) shows the old home: 0 0 0 for the
small hands would prove the offset. It writes nothing when the value there is not a place, or when bit 1 of `+0x519`
says the home is a room's or a nest's.
Played 2026-12-07 evening: the log shows the small hand's home was 0 0 0, and 6 other kinds' homes were where they first
stood: the offset is right (verified). Whether enemies still run past Link: not yet told by the user.
