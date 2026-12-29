# Death Mountain: a hand-made level (design, 2026-12-09)

## Why

Of dm_v03 (random wrapping terraces) the user said: "this level design is bad. its just a
open field with gentle slopes". The route rule had turned half the cliffs into slopes. They asked for "a hand made
level with changing theme from mountain climb to goron city to mountian crater", inspired by the real Trail and Crater.

## Goals

- One map, built from a hand-written layout, not random. No wrap.
- Three parts in order: the Trail (start), Goron City, the Crater. Real cliffs between parts and inside them.
- Timed gates (user): gate 1 opens at 1/3 of the run, gate 2 at 2/3 (3:20 and 6:40 of 10:00).
- Chests (user): one at the start, one at 1/3, one at 2/3. A timed chest stands in the part that just opened.
- Each part looks like its place: its own props and ground materials.

## Non-goals (this version)

- Hazards (falling rocks, rolling boulders, flame jets, lava damage). Lava is shown, not yet harmful.
- Props that the Trail does not place itself (54 of the 85 picks come only from Goron City or the Crater; copying a
  prop and its light from another map is not done). Version 1 uses the Trail's own kinds for every part.
- A roof over Goron City or the Crater: the camera looks down, so every part has open sky.
- Any change to Lost Woods or the other levels' behaviour.

## Anti-goals

- A level that is mostly open floor with gentle slopes.
- Routes that feel like a maze inside a part (the user's rule: a walk at most about 1.5 x the straight line).
- Dead ends (the user's rule: every area has at least 2 ways out), except that the parts are joined only by the gates.

## Approaches considered

1. **The real maps, joined by portals** (Trail, then Goron City, then Crater, with the host's map change as for Gohma's
   room). Real look and collision for free; narrow spaces and cave roofs over the camera. Not picked.
2. **One map built by hand** (picked by the user). Full control of the layout; more work, and props from Goron City
   and the Crater need a cross-map copy later.
3. Random terraces made steeper. Not picked: the user asked for a hand-made level.

Progress between parts: **timed gates** (user), over "walk at your own pace", so each run shows all three themes and
the 10-minute run stays the same.

## Layout (proposal shown to the user, approved)

One 250 m square round world 0, 0 (the host's terrain centre stays at x, z 0; collision is the Trail's 4 parts X1/X2,
Z1/Z2 as in dm_v02). The path climbs inward:

```
   +--------------------------------+
   | TRAIL (start, 0:00)            |
   |   +------------------------+   |
   |   | GORON CITY (3:20)      |   |
   |   |   +---------------+    |   |
   |   |   | CRATER (6:40) |    |   |
   |   |   +------G2-------+    |   |
   |   +----------G1------------+   |
   +--------------------------------+
```

- Trail: the outer band. Switchbacks that climb, with rock faces and drops; start near one corner.
- Goron City: the middle band, higher; wider flat floors on a few levels.
- Crater: the centre, highest rim, a lava pit in the middle with walkable rock round it.
- Each part is higher than the one before, with cliffs of at least 8 m between parts, so enemies never appear in a
  closed part (spawns need ground within `SV_GROUND_REACH` 3 m of Link's, `host/survivors.h` line 241).
- A gate is a short ramp up through the cliff; the gate actor blocks its top.
- The square's outer edge is a cliff wall Link cannot climb.

Builder's calls: band widths, heights, the switchback shapes, where the start and gates are. The rules in Goals and
Anti-goals hold inside each part.

## How it is built

### Layout tool (in `triforce-tools\survivors_tiles\mountain\`, this session's own folder)

- `dm_layout.py`: the hand-written layout as data: polygons for each part's floors with their heights, cliff lines,
  ramps, the two gates, the start, three chest places, lava.
- `make_handmade.py`: turns the layout into the 1024 x 1024 height table (250 m, texel 0.244 m), cliffs sharp
  (blur no more than `WALL_BLUR` 0.35 m), checks each part (walk rule 1.5, no dead ends, gates reachable from both sides),
  writes a preview picture with the parts, gates, start and chests, then builds the stage with `make_climb_stage.py`'s
  tiles, collision and Banc steps, and dresses it with `dress_mountain.py` per part.
- Ground materials per part. Trail: 42, 41 patches, 170 steep (read from the Trail). Goron City and Crater: the
  materials those maps use (Crater 46 and 39, read) if the Trail's material table has them: **not verified**.
- The Banc: StartPos moved to the layout's start.

### Host (repo `host/`, shared with other sessions: diff each file before editing)

- Per-map no-wrap: a per-map key `<map>:scroll_tile=0` (today `scroll_tile` is shared). The terrain centre hold
  (`terrain_feet`, `survivors_scroll.c` line 296, tied to `scroll_tile > 0`) has to keep holding x, z 0 on this map.
- Bounds: on a map with no wrap, `survivors_ground_place` gives no place outside the square, so enemies and chests do
  not appear where the wrapped table repeats.
- Timed events from a per-map file (key `<map>:events=`), lines like
  `gate 200 x y z yaw Obj_DeathMtTrail_BrokenRock_A_01` and `chest 200 x y z`: at the run's start the host places each
  gate actor; at its time it removes it (`survivors_actor_remove`) and places that time's chest.
- `chest_start` for this map: 1 (the start chest at its layout place).
- Lost Woods and other maps: no change in behaviour (all new keys default to today's values).

### Gates

- Actor: `Obj_DeathMtTrail_BrokenRock_A_01` (the boulder at Dodongo's Cavern, 1 on the child Trail, read). Fallback:
  `Obj_Goron_SwitchShutter_A_01` (Goron City, 1).
- **Not verified**: that the host can place it at run time with its collision and remove it at the time. The ini note
  says Obj_ props made at run time have their own collision (seen 2026-12-03). Check this first, in one game run.

## Checks before READY

- Tool checks: heights and tiles and collision match the table; each part passes the walk rule and has no dead ends;
  the gates join the parts; no prop in lava or on a ramp; the live mod untouched.
- Host: syntax check of each changed file; Lost Woods settings give the same values as before.
- The game run is the orchestrator's: the user checks the look, the gates at 3:20 and 6:40, the chests, the walls.

## Left to the builder

Exact layout shapes and heights; prop counts per part; the preview's look; the events file format details.
