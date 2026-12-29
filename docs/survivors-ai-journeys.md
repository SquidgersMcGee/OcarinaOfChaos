# AI editor levels: what each zone's level is (2026-12-20)

Status words: **read** (from a file, named), **user** (the user said it), **proposal** (not yet approved), **open**
(not known).

The first AI levels (`*_ai1`, 2026-12-20) were built with no design step. The user rejected them. Each zone already
has a design, made with the user in the stage-tool rounds. The AI levels follow those designs; this page only says
where each one is and what the AI layout must do for it. Pipeline: `docs\level-pipeline.md`.

Pictures of the real maps from above: `D:\Games\Emulators\triforce-work\ai_levels_design\real_*.png`.

## Two kinds of level (user, 2026-12-20)

| Kind | Zones | Gates |
|---|---|---|
| Journey: one way through, in acts | Death Mountain, Zora's River | timed gates between the acts |
| Open area: no route, places in any order | Hyrule Field, Bottom of the Well, Desert Colossus | none |

## Rules for every zone

- One level holds all three runs: Normal 10 min, Heroic 15 min, Master 20 min. The game stretches the timeline by
  1.5 and 2 (read: `docs\survivors-hub.md`, "Difficulty"). Gate times stretch the same way (the layout's `opens` is
  the Normal second; `host/survivors_chests.c` multiplies it by the run's `clock_stretch`).
- A journey's act must hold 2 times its Normal time of play: each act has a loop or a holding floor 28 to 45 m.
- An open area has no dead ends: every area has 2 or more ways out (the Well and Desert tools' check).
- Climbs go north (+z): the camera looks north and down. Paths 10 m wide or more.
- Detail only at walls and floor edges. The model count is what the design needs, not the 3000 cap.
- Level box: Death Mountain and Colossus x, z -250..250; Zora, Well, Hyrule Field -281..281 (read: `status`).

## Gates in the AI layout (added 2026-12-20, not yet tested in a run)

A layout feature `{"type": "gate", "model": "<Obj_ actor>", "at": [x, z], "yaw": deg, "opens": s}`. Each layout
change writes the level's `events.txt` (`gate <s> <x> <y> <z> <yaw rad> <actor>`). A custom level reads its own
`events.txt`, not the zone template's. The game makes the actor at the run's start and removes it at `opens` x
stretch (code: `host/survivors_ai.c` `layout_save`, `host/survivors_chests.c`).

## Death Mountain: journey, 3 acts (design: `docs\survivors-deathmountain.md`, "The journey")

| Act | Normal | Heroic | Master | Where | Ends at |
|---|---|---|---|---|---|
| 1 The Trail | 0:00 to 3:20 | 0:00 to 5:00 | 0:00 to 6:40 | valley mouth, boulder gorge, basin, the face, Summit Shelf 110 m | gate 1, the Dodongo boulder (bomb flowers) |
| 2 Goron City | 3:20 to 6:40 | 5:00 to 10:00 | 6:40 to 13:20 | the hollow mountain: top ring 126 m, ramps down, pit floor 114 m round the urn | gate 2, a Goron rock door on the top ring |
| 3 The Crater | 6:40 to 10:00 | 10:00 to 15:00 | 13:20 to 20:00 | rim walk 138 m, lava below, the boss | |

The beats, enemies and hazards per act are in that page. Gate actor: `Obj_DeathMtTrail_BrokenRock_A_01` (read:
`survivors_tiles\mountain\make_handmade.py`).

## Zora's River: journey, a climb up a stepped river (design: wiki `zora-river-level.md`, "Hand-made climb")

The user (2026-12-09): a climb up a waterfall, start in the south, head north, cross rivers, double back, skirt pools
with Octoroks, a big waterfall river in the middle.

The real river is built the same way (read 2026-12-20, `ZoraRiver_Child_Static`): a staircase of pools from the west
entrance (water y 95) to the east (y 113.5), 9 steps of 1.5 to 4 m. Each step has a small fall
(`Land_ZoraRiver_WaterFall_C_01..14`, 10 to 20 m wide, 1.3 to 3.8 m high) with a splash effect. Flat water planes
(`Land_ZoraRiver_WaterPlaneFlowing_A_*`, `Obj_WaterPlane_A_01`) lie on the pools. Two bridges
(`Land_ZoraRiver_Bridge_A_03`, 8.2 x 18 m). The big falls to the Domain (`WaterFall_Big_A_03/04`, 56 and 111 m high)
stand at the east end. Octoroks in the water, Tektites on the banks.

How the AI layout builds it (proposal):

- 5 tiers from south to north, each about 5 m higher. A `drop` channel down the middle is the river, with a pool
  (`drop` disc) at each tier's foot.
- Water: a water-plane model over each pool and channel piece; a small-fall model at each tier step; the big fall
  model at the top as the landmark. All are in the game's pack list, so `models` can place them (read). One scale
  for all 3 axes only. Whether a placed water plane gives swimmable water: **open** (not tested).
- One ramp per tier step, on the side opposite the last one: the route crosses the river on a bridge model each
  tier and turns back. Octorok pools beside the trail.

| Tier | Normal | Heroic | Master | Height | What | Ends at |
|---|---|---|---|---|---|---|
| 0 River mouth | 0:00 to 2:30 | 0:00 to 3:45 | 0:00 to 5:00 | 96 | start by the bottom lake; gravel flats | gate 1 on the ramp up |
| 1 Octorok pools | 2:30 to 5:00 | 3:45 to 7:30 | 5:00 to 10:00 | 101 | pools to kite round; first bridge | gate 2 |
| 2 Fallen-tree ledges | 5:00 to 7:30 | 7:30 to 11:15 | 10:00 to 15:00 | 106 | ledges on the north bank, a second bridge | gate 3 |
| 3 Tektite shelf | 7:30 to 9:00 | 11:15 to 13:30 | 15:00 to 18:00 | 111 | open grass shelf by the river | |
| 4 Falls basin | 9:00 to 10:00 | 13:30 to 15:00 | 18:00 to 20:00 | 116 | the lake under the big fall: the boss | |

Gate actor for Zora: **open** (an `Obj_` rock or log that has its own collision is needed).

## Hyrule Field: open area (design: wiki `hyrule-field-level.md`)

The user (2026-12-09): "use the existing hyrule field map ... repurposed and altered". The menu: "Open grass, with
nowhere to hide". The stage tool cut square A of the real field (centre real 0, 125; 99 % walkable; heights 143 to
162) and placed real prop groups from the field on open ground (stage `hf_v03`, with the Lon Lon ranch props).

AI layout (proposal): one floor over the whole box that follows square A's real heights; low hills 1 to 4 m; a few
rock outcrops and lone trees; walls only at the outer edge. No gates.

## Bottom of the Well: open area (design: wiki `bottom-of-the-well-level.md`, "Level layout tool")

Rooms on a grid joined by halls, in a square that wraps. Room kinds: plain, ring (a hall round a solid middle),
pillars, hidden holes, poison water. Guillotines in some halls, spike traps in some rooms. Floor y 106, walls 6 m.
No dead ends: each room has 2 or more halls.

AI layout (proposal): the same rooms and halls as floors and paths; ring rooms as `ring` floors; holes and poison as
`drop`s. No gates.

## Desert Colossus: open area (design: wiki `desert-colossus-level.md`, "Round 2")

The user on round 1: "kind of looks like open desert with not a lot going on". Round 2 places: a Colossus cliff ring
about 80 m from the start with 4 gaps and a camp inside; 3 rock gates (two pillars 6 m apart); 5 caravan camps; paths
with paving and torches between them, plus 2 loops; 8 to 12 mesas; fence rectangles; 4 to 6 quicksand strips 15 to
30 m; loose rocks at the cliff feet. Open sand 87 to 90 %. Start at (-3, 0), base 100 m, dunes at most 5 m.

AI layout (proposal): the same parts, as floors, ring, paths and `drop`s (quicksand); the "rock gates" are pillar
models, not timed gates. No timed gates.

## Next

1. Test a gate in the game (this build).
2. Draw the Zora plan from above and show the user.
3. The user approves; then the AI tool builds one zone, the user looks at it, then the others.
