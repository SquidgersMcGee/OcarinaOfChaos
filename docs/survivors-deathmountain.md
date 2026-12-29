# Death Mountain level: research, design and the "Ascent" greybox (2026-12-15)

Replaces the nested-ring layout of `dm_v05` (`docs/superpowers/specs/2026-12-09-death-mountain-handmade-design.md`).
Status words: **read** (from the game's files), **measured** (our script on the game's files), **seen** (the user in play),
**proposal** (an idea not yet approved), **not tested**.

## Why dm_v05 felt wrong

The user said: too big, the gate takes forever to reach, rolling hills with a rock texture rather than mountains.

- **Too big.** About 60,000 m² of walkable ground. The trail was a ring 40 m wide round the whole square. Gate 1 was on
  the far side of that ring from the start, a walk of about 300 m. (measured, dm_v05 `layout.npz`)
- **Rolling.** The cliffs were blurred 2 m (`WALL_BLUR`) and dressed only with small rocks (2.8 m `Rock_A_*` scaled
  1.4 to 2.4, turned at random). The game's own cliff walls were not used: the keep list holds nothing taller than 7 m.
  So every cliff read as a lumpy slope.

## What the real maps are (measured: `triforce-tools\survivors_tiles\mountain\real_maps.py`)

Pictures: `triforce-work\dm_research\real\{trail,goron,crater}_relief.png`; numbers in `*_stats.txt`.

| | Trail | Goron City | Crater |
|---|---|---|---|
| Walkable ground | ~11,000 m², 33 % of its area | 4 ring floors in one round shaft ~110 m across | floor at 108 (lava level) plus ledges at 120 to 152 |
| Height | 90 at Kakariko up to 210 at the summit, in ~300 m | floors at about 96, 112, 120 | lava ~108, rim walk ~150 |
| Cliffs | 33 % of the surface is steeper than 60°; a drop next to the path is 4 m at the median, 22 m at the 90th percentile, 59 m at the 99th | sheer shaft walls | a single ring of cliff, up to 186 m |
| How the walls are built | **~150 pieces of one wall kit**, each 15 to 30 m wide and 19 to 26 m tall, set side by side along every face: `06_Wall_A_01` ×21, `Wall_B_12` ×14, `UmeCliff_A_01/02` ×14 each, `Wall_A_16` ×14, `Wall_A_06` ×12, `Wall_Mountain_A_01` ×11 (88 m spires), `Wall_A_14/15` ×9 each | one-off `Goron_Ground_A_*` pieces | `Cliff_Base_A_01/02` ×12 and ×22 round the rim; one 170 m bowl model `Cliff_A_07` |

The kit pieces are open shells: they have a front face only and stand with their backs in the rock (gallery:
`asset_gallery\DeathMountain\index.html`, red = open back).

What each area is known for (web research: Jegged, Thonky and Zelda Central walkthroughs, Gamertagmythras, Gamewith;
the Zelda wikis refused automated reads):
- **Trail:** a zig-zag road climbing between cliff walls, with a drop on one side. The big round boulder that seals
  Dodongo's Cavern. Bomb Flowers by low fences. Falling rocks with growing shadows, rolling boulders. A ring of cloud
  round the summit.
- **Goron City:** a hollow cylinder in the mountain: four stacked ring floors round a central pit, with steps between
  them. The giant urn on the bottom floor, ringed by torches. A rolling Goron lapping one ring.
- **Crater:** a cliff ring round a lava sea. Rock ledges and bridges, an island peak in the middle, the Fire Temple door
  on a shelf. Embers, heat haze, everything lit orange from below.

## Design rules taken from that (proposal)

1. **Sheer faces come from the kit, not the terrain.** The terrain makes a steep slope (74°, `K` = 3.5 m a metre). The
   Trail's wall pieces cover it, each turned to face down the cliff and sized by the face's height. That is how the
   real Trail is built.
2. **Climb toward the camera's far side.** The top-down camera looks north and down at 63°. A step up to the north shows
   its whole face, so you always see the cliff you are about to climb. A step up to the south would hide the floor
   behind it. Every climb in the layout goes north.
3. **Small and tight.** The three sections together have ~20,000 m² of floor, the sum of the three real maps (dm_v05:
   ~60,000). Floors are 28 to 40 m wide: room to kite a swarm, not an open field.
4. **Mountain past the cliff tops.** Past the sheer 26 m the rock keeps rising (0.45 m a metre, with 6 m of smooth
   noise), so no cliff top is a flat table.
5. **Each section has one shape you can read from above:** the trail's zig-zag, Goron City's bullseye, the crater's
   orange ring.

## The journey (proposal, 2026-12-15): design the run first, then the ground

The user asked for the level to be designed as a journey (what the player meets, minute by minute, enemies and
obstacles), not as a whole area at once. The ground is then shaped to serve each beat.

Fixed facts it is built on:
- The mountain wave table (`survivors-waves.md`, "mountain"): the spawns change every 45 s.
- The mini-bosses at 3:30 and 7:00, the boss at 10:00.
- The gates at 3:20 and 6:40 (user).
- Spawns land on a ring 8 to 12 m from Link, on ground within 3 m of his height. So a narrow gorge sends enemies at
  him from ahead and behind, and an open basin from all round. The layout uses that on purpose.
- Flyers (Keese, Fire Keese, Bubbles) cross walls; ground enemies must come along the floor.

**Theme: the mountain wakes up.** Each hazard switches on in the lower areas as the clock runs. Each part of the climb
stays a little worse behind the player than ahead, so the run pulls him upward, as the eruption pushed Link up the
real Trail.

### Act 1, the Trail (0:00 to 3:20): learn to move, then climb under fire

| Time | Place | Spawns | Obstacles | What the player does | What the space needs |
|---|---|---|---|---|---|
| 0:00 to 0:45 | Valley Mouth, 90 m | Baby Dodongos only (slow; they blow up when they die) | none | first kills, first level-ups, the first chest (a weapon) | a small landing, room to circle; the chasm on one side as a view, not a danger (rubble lip) |
| 0:45 to 1:30 | Boulder Gorge, 90 to 95 m | Keese (70 %) over the walls, Baby Dodongos | fallen boulders split the path; **bomb flower clusters** in side alcoves | fights in a corridor: enemies ahead and behind; throws or hits a bomb flower into a Dodongo pack | 12 to 15 m wide, winding so the end is not seen; 2 alcoves with bomb flowers; walls on both sides (valley) |
| 1:30 to 2:15 | Dodongo Basin, 95 m | Tektite Red (70 %), Keese, Fire Keese | **falling rocks** begin: a shadow, then a rock (the volcano rumbles) | dodges jumpers and shadows in the open | the biggest open floor of the act (about 40 m), 2 rock pillars to circle, the chest alcove |
| 2:15 to 3:00 | The Face: 2 switchback ledges and a goat path, 95 to 110 m | Baby Dodongos (70 %), Tektites, Fire Keese | **rolling boulders** come down the ledge lanes (the real Trail's spawner, 7.5 s); falling rocks keep up in the basin below | climbs while dodging boulders, ducking into notches on the ledges; the goat path is the narrow safe way that takes longer | ledges 7 to 9 m wide with 2 or 3 notches each; a steep, narrow goat path; the loop gives 2 ways up |
| 3:00 to 3:20 | Summit Shelf, 110 m | Bubble Red (70 %), Keese, Fire Keese | falling rocks reach the shelf; the Dodongo boulder blocks the cave mouth | holds out at the gate; at 3:15 the bomb flowers by the boulder fizz (cue), at 3:20 it blows | a long shelf to kite along, a lookout over the gorge (you see how far you climbed), the gate in its north wall |

### Act 2, Goron City (3:20 to 6:40): the hollow mountain

| Time | Place | Spawns | Obstacles | What the player does | What the space needs |
|---|---|---|---|---|---|
| 3:20 to 4:15 | Top ring, 126 m | **Mini-boss at 3:30: 2 Lizalfos**, then Tektite Red, Fire Keese | none: the duel is the obstacle | arrives into an ambush; the ring is a running track round the shaft | a roomy landing just past the gate (the fight starts 10 s after it opens), a ring 10 m wide |
| 4:15 to 5:00 | Middle ring, 120 m | TorchSlugs (60 %), Baby Dodongos, Fire Keese | the **rolling Goron**: a boulder laps the middle ring; it flattens what is in its lane (Link too) | goes down the spiral ramps, times the boulder, lures slugs into its lane | the ring has an inner and outer lane, so the boulder's lane is clear to read; 2 spiral ramps |
| 5:00 to 6:40 | Pit floor, 114 m, round the big urn | Keese, Baby Dodongos, Fire Keese, **Dodongos** (big, from 5:00) | **bomb flowers** grow round the pit (Dodongos swallow bombs in the original); 4 torches light the pit | fights the first heavy enemies with bombs; at 6:30 Bubbles come down the shaft; climbs back up to the gate | an open pit (28 m) round the urn, bomb flower beds near the torches; 2 ways back up |
| 6:40 | Top ring, east | | gate 2, a Goron rock door, opens | | the gate ramp starts from the top ring |

### Act 3, the Crater (6:40 to 10:00): into the fire

| Time | Place | Spawns | Obstacles | What the player does | What the space needs |
|---|---|---|---|---|---|
| 6:40 to 7:45 | Rim walk, 138 m | **Mini-boss at 7:00: Dinolfos, 2 Baby Dodongos**, Keese | big falling rocks (the adult manager: 15 m range, larger rocks); heat haze | duel on a ledge with the lava below in view | a wide landing on the rim where gate 2 arrives |
| 7:45 to 9:00 | Ramps down to the islands, 132 m | Baby Dodongos, Fire Keese, Dodongos ×2 | **lava spouts** on the causeways (timed); **lava falls** on the cone; the lava sea hurts (a host lava zone) | crosses causeways between spouts; the islands are islands of safety | causeways 8 m wide with a spout on each; islands 18 m across |
| 9:00 to 10:00 | Island ring and temple shelf | final swarm: Baby Dodongos, Fire Keese, Tektite Blue, Dodongos | everything on; fire walls across 2 causeways | survives the swarm, circling the island ring | the ring of islands as one loop round the cone |
| 10:00 | Fire Temple shelf | **boss: Dodongo + 2 Lizalfos** | | the boss comes out at the temple door | the shelf and the north island as the boss arena |

### Act 1 greybox (built 2026-12-15 as `triforce-work\dm_v07` previews; no stage, not played)

`ascent_layout.py` lays the Trail out beat by beat (each floor's comment names its beat and time):
- Valley Mouth (90 m), with the sign and the start.
- Boulder Gorge: an S-bend path 12 to 15 m wide, 90 to 95 m. It has two fallen boulders at bends and two alcoves in its
  north wall with bomb flowers.
- Dodongo Basin (95 m): two pillars, and the 0:00 chest in a south-west alcove.
- The Face: ledge A (95 to 103 m) and ledge B (103 to 110 m), 8 m wide with an 8 m wall between them, and a wide
  landing at the turn. Each ledge has a notch at its own height, to step out of a rolling boulder's lane. The goat
  path runs up the west wall.
- Summit Shelf (110 m): two rocks for cover, a gate yard with bomb flowers each side of the gate ramp, and the lookout
  over the gorge.

The obstacles are shown as orange triangles in the previews only (`OBSTACLES`), not put in the stage: falling rocks
over the basin and the shelf, and a boulder spawner at the top of each ledge.

Checks passed: every alcove, notch, chest and gate is reachable; the trail is one piece with the gates shut.

Open:
- The gorge's south wall is only 5 to 8 m of rock before the map's edge. It reads as a lip, not a valley wall, and
  what the camera shows beyond the edge is not known.
- The S-bend hides little from a camera this high.

### Act 1 look: the real Trail's dressing and light (2026-12-15, previews only)

Tools, in `triforce-tools\survivors_tiles\mountain\`:
- `look_render.py` draws the game's own models with their textures, from the Survivors camera (18 m up, 9 m back),
  with a sun shadow map, crevice shading (screen-space AO) and warm haze.
  - `real OUT`: the real Trail.
  - `stage STAGE TAG PLAN`: a stage's plan, a close and a wide (2.6x) shot per beat.
  - `kit_sheet()`: a contact sheet of the kit.
- `look_models.py`: the models and textures (cached in `triforce-work\dm_research\models`, `\tex`).
- `dress_look.py`: the Act 1 dressing, writing `kit_look.json`. Not yet used by any stage build.

The FOV (45) and the sun, sky and haze colours are guesses until matched to in-game shots of the real Trail.

What the real Trail is made of (`look_render.py real`, side by side with ours in `dm_v07\look\compare_lit*.png`):
- **Walls:** many medium lumps (5 to 12 m: `Base_A_03`, `Base_B_23/24/25`, `Wall_A_16/17`) in rows up the slope.
  The 25 m walls only stand far back.
- **Edge band:** an unbroken band along every wall foot of pale gravel piles (`DeathMtCrater_Cliff_Rock_A_12`, 73 on
  the real Trail) and grey or red pebble clusters (`Base_A_12`, `Base_A_08`, 227), with small fragments.
- **Floor:** flat slabs sunk into it (`Base_A_04/21`, `Cliff_Rock_A_11`).
- **Accents:** grey slabs (`Base_A_13`), pale crystal columns (`Prop_A_04/05`), rope fences (`Prop_A_01`).
- **Shape:** the path is about 12 m wide. In the wide shots it is a ledge, with drops into haze on its open side and
  pale mountains far off.

Reshaped as a ledge road (2026-12-15, `ascent_layout.py`):
- Act 1's south side is now a sheer drop (`CHASM` polys, `K_DROP` 6 m/m, as Lost Woods' steepest).
- Walls stand only uphill. The one stretch with walls on both sides is the gorge's rock buttress (x -21 to -43).
- The 0:00 chest is on a balcony corner of the basin over the drop.
- Dressing (`dress_look.py`):
  - the open side: rubble on the lip, a boulder now and then, a rope fence every 16 m or so, and lumps on the cliff
    face itself with their tops just under the edge;
  - rock pinnacles in the void below, their tops 9 to 22 m under the ledges.
- Checks passed: every gate and chest is reachable.
- Previews: `dm_v07\look\edges7.png`, `compare_lit4.png`.

Open: Act 1's south floors stand only 8 to 10 m from the map's edge (z -125), so the drop has little room. Moving Act 1
north means shortening the gate ramp or moving Goron City.

Where Act 1 still differed before the reshape (`compare_lit3.png`):
- Our floors are closed bowls; the real path is a ledge over a void.
- The smooth terrain shows between our wall lumps.
- The big south walls cast shadow over the floor (the camera system will lift or hide them).

### Keeping the player on the journey (proposal)

- The player may rush or lag; spawns follow Link, not places. Tools that pull him forward:
  - The timed chests stand in the newly opened section (already so).
  - The hazards switch on from the bottom up ("the mountain wakes up").
  - Rushing early only reaches a shut gate, on a shelf that gets the next wave.
- Option, needing host code: the wave table picks its kinds by the section Link stands in, not by the clock alone.

### Obstacles: what exists and what must be found out

| Obstacle | Game actor | Known | To find out in one test run |
|---|---|---|---|
| Falling rocks | `Obj_FallingRockManager_A_01` (child: 10 m, rock size 1; adult: 15 m, size 25), shadow first | read | does it work in our Banc, whom does it target, does it hurt enemies |
| Rolling boulders | `RollingRockSpawnActor_DeathMountainTrail` + `_SpawnPosAncor`, 8 `Obj_RollingRock_A_02` (attack 4), `FldObj_AirWall_RollingRock` guides | read, adult map only | does the spawner work on the child map; does a boulder follow our ledge's slope; does it hurt enemies |
| Bomb flowers | `Obj_BombFlower_A_03` (regrow) | read | does a hit from Link's auto-attack set one off; do enemies take its blast |
| Lava falls | `Obj_DeathMtCrater_LavaFall_A_01..03` (attack 2) | read | damage to Link and enemies |
| Lava spouts | `Obj_FireTemple_Lava_A_02` (attack 2) | read | its timing settings |
| Fire walls | `Obj_FireTemple_FireWallTrap_A_01` (attack 2) | read | its `FireWallTrapParam` |
| Rolling Goron | a boulder on a ring path (host-driven) or `Npc_Goron` rolling | not known | which is possible |
| Lava damage | none found in the Crater's Banc | not known | a host lava zone (a hit while standing on lava cells) |

### Camera (user, 2026-12-15)

The layout no longer has to keep walls low on the camera's side. A camera system will deal with walls that block the
view: when the line from the camera to Link is blocked, it either moves the camera up or hides what blocks it.
- Moving up is host work only. Test the line against the ground table in `survivors_camera.c`, and lift
  `camera_height` while it is blocked.
- Hiding needs the renderer, as the roof cut does (`notes\ghidra\camera-view-render.md`).
So the layout may have tall valley walls on both sides of a path. Wall pieces whose back faces the camera are kept
under the rock top, so their open back never shows.

## The Ascent layout (built as greybox stage `dm_v06`, not played)

Files: layout data `triforce-tools\survivors_tiles\mountain\ascent_layout.py`; builder `make_ascent.py`. Previews in
`triforce-work\dm_v06\`: `ascent_top.png` (map), `ascent_oblique.png` (whole level at the game camera's angle),
`ascent_views.png` (six 48 m windows at the camera's angle).

```
 north (uphill)
 +-----------------------------------------------+
 |  mountain     GORON CITY        CRATER        |
 |               rings 120/114/108 rim 132,      |
 |               urn in the pit    islands 126   |
 |                   ^  gate 1     <- gate 2     |
 |  T3 upper trail 104 ------------+   CHASM     |
 |  <==== ledge ramp 90 -> 104 ====|   (52 m,    |
 |  T1 lower trail 90  start -> chest|  valley)  |
 +-----------------------------------------------+
```

- **Trail (0:00 to 3:20).** Lower terrace T1 at 90 m (124 x 30 m). The start is at its east end. A pocket at its west
  end holds the first chest. Straight north, a 14 m face goes up to T3 at 104 m (126 x 36 m). The way up is a 10 m
  ledge that climbs across that face from east to west (46 m long, gentle). To the east of both terraces is a chasm,
  52 m down, behind a rubble lip: the valley look. Gate 1 is a slot ramp through T3's north wall, at its middle.
  The walk from the start to gate 1 is about 120 m (dm_v05: ~300 m).
- **Goron City (3:20 to 6:40).** A round shaft 82 m across. Top ring at 120, middle ring at 114, pit floor at 108,
  with 6 m cliff bands between them. Two spiral ramps per band, so a ring is never a dead end. The big urn
  (`Obj_GoronCity_LargePot_A_01`) stands in the pit. Gate 2 is a ramp from the east side of the top ring up to the
  crater rim.
- **Crater (6:40 to 10:00).** A rim walk at 132 m, 10 m wide, round a lava sea at 124. Four rock islands at 126 sit on
  a diamond of causeways round a cone that rises to 160 m. Four lava falls (`Obj_DeathMtCrater_LavaFall_A_01`) stand
  on the cone's sides. The Fire Temple door (`Land_DeathMtCrater_Temple_A_01`) is on the north shelf. Two ramps go down
  from the rim to the islands. Every island edge is a walkable 4 m shore, so Link can always walk out of the lava.
- **Checks** (`make_ascent.py`, 1 m cells):
  - With the gates open, all 18,600 m² can be reached from the start. The largest piece that cannot is 9 m².
  - Both gates and all three chests can be reached.
  - With the gates shut, each section is a single piece.
  - Floor by section: trail 9,000 m², Goron City 4,900, crater 5,900.
- **Wall kit:** 180 pieces, each turned to face down its cliff and sized by the face height:
  - `Base_A_05/23`, `Wall_A_16` for faces under 9 m
  - `UmeCliff_A_02`, `Wall_A_14` up to 16 m
  - `06_Wall_A_01`, `Wall_B_12`, `Wall_A_15/12` up to 33 m
  - `Wall_Mountain_A_01` on the chasm's walls
  - `Crater_Cliff_Base_A_01/02` in the crater
  No piece hangs over walkable ground: a piece is dropped if more than 1 % of its vertices stand over a floor or ramp.
- **Stage:**
  - 1708 actors in total, 1312 light entries (limit ~2590).
  - The small Death Mountain props come from the existing `zones.HAND` recipes.
  - Loader: `triforce-work\dm_v06\load_stage.ps1` (`-Restore` takes it out). dm_v05 must be taken out first.
  - Built with:
    - `python -B make_ascent.py <stage> --build`
    - then `DM_LAYOUT=ascent_layout DM_NO_WALKFIX=1 python -B dress_mountain.py <stage>`
    - Both run with the tools' own Python, without `-I`: scipy lives in the user site.

Not verified (first game run):
- The kit pieces' front is their local +z (guessed from the vertex spread, then checked in the previews only).
- Copied Trail walls take their source's light entries, which may show dark faces as in Lost Woods rounds 16 to 18
  (`survivors-zones.md`).
- The gate boulder's width. Its model would not read (`floor_mesh` returned no shapes). Gate ramps are 8 m wide.
- Whether StartPos's turn (make_handmade sets yaw π) points the locked camera north. Rule 2 needs the camera looking north.
- How the lava sea looks: it is terrain with the crater's materials, with no lava model on it and no damage.

## Act 1 rebuilt by the real Trail's rules: stage dm_v08 (2026-12-15, not played)

dm_v07 in the game (user): holes, floating ground, huge black rocks, "completely missing the look from the game". So the
real Trail was taken apart and measured (wiki `death-mountain-placement.md`, `death-mountain-atmosphere.md`) and Act 1
rebuilt from those rules. The whole method, for any zone: `docs/level-pipeline.md`.

- Ground: gentle beside the trail's floors (45 deg, `K_PART`), drops at 50 deg (`K_DROP`): the wall models make the
  cliffs, as in the real Trail. Gorge 10 to 11 m wide; no pillars in the path. Real floor materials (`trail_materials`).
- Dressing (`dress_rules.py`): 73 rising walls (49 at the foot, 24 in tiers behind and above), 37 falling walls on
  drops, 266 blocks and 576 rocks in the 3 m edge band (a third up off the floor), 24 props, 12 dry trees leaning out.
  No wall may cover another floor; a wall under a higher ledge stops 0.4 m under it.
- Foliage (`fol_rules.py`): Turf 7759, Stone 10191, Undergrowth4 1353 instances in clumps along floor edges and rock feet.
- Atmosphere (`atmos.py`): the height map rewritten from our ground (the real one lies 60 to 110 m over our floors),
  the real fog volumes plus one per act, far fog and clouds, 36 steam vents, 2 smoke zones, 8 birds, wind sound.
- Not yet: the terrain's own baked light (still one tile's `bake_gi` everywhere); the crater's walk check fails (6.96,
  the same on dm_v07's ground; Act 3 to be relaid).

## Ideas for the next rounds (proposal)

Look:
- Lava in the chasm floor and the crater sea. The crater's `Land_DeathMtCrater_lava_A_01..05` models, or a lava material.
- Fog below. The crater's palette (absorption 7, smoke rising) for the crater section. The Trail's height fog would
  sink into the chasm.
- Goron City lit by torches round the pit and the ring edges (Obj_ torches carry their own light).
- Embers and smoke: `EftLoc_DeathMtCrater_Smoke_*` and `EftLoc_DeathMountain_Steam_*` along the cliffs. Ember density
  rises section by section.

Hazards (one per section, as in "The recipe"):
- Trail: falling rocks with shadows on T3 (`Obj_FallingRockManager_A_01`), boulders rolling down the ledge ramp.
- Goron City: a rolling Goron (or boulder) lapping the middle ring.
- Crater: lava that hurts (a host lava zone from the events file), and lava falls on the shores.

Gates:
- The Dodongo boulder blows up at 3:20 (its `_fracture` model exists).
- A bomb-flower cue a few seconds before each gate opens.
- An arrow or flare toward the gate once it is open.

Layout:
- If 120 m to gate 1 is still long, move the start to the ledge's foot and the first chest to the west pocket (done),
  or put gate 1 nearer the ledge's top.
- The switchback breaks the old "walk at most 1.5 x the straight line" rule on purpose: a cliff between T1 and T3 is the
  point of a climb. The rule is checked per terrace only.
