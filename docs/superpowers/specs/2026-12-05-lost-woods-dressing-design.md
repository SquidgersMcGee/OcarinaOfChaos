# Lost Woods level dressing: design (2026-12-05)

## Why

The generated Lost Woods level (`gen_level.py`, seed 3) looks bare next to the real Lost Woods: bare rock walls, open
grass. The user wants it to look lush. It is a top-down game, so nothing may hide the floor, Link or the enemies.

## Goals

- Walls and plateau tops look like Lost Woods: moss, ivy, some small plants.
- Floor (rooms, corridors): logs, roots, stumps and mushroom groups along the foot of the walls; low plants over the
  floor; the middle of the floor kept clear.
- The dressing fits the seed: it is made from the level's own ground and repeats every 250 m with it.
- Map pieces are lit like the rest of the level.

## Not goals

- No dense forest or big trees on the plateau (the user, 2026-12-05).
- No change to `survivors_props.c` (run-time props).
- No new collision: walls already block; floor pieces are low.

## Failure even if it works

- Anything over the floor taller than about 1.5 m, or hanging over a corridor.
- Dark pieces (as in the 2026-12-05 test).
- A frame-rate drop from too many map actors.

## Approaches considered

1. The real Lost Woods dressing at its real places: rejected (the user): the generated layout differs.
2. A seeded scatter of small props over the whole floor (`make_props.py`, tried 2026-12-05): rejected: dark, and it
   did not make the level look less bare.
3. **Chosen:** dressing by the level's shapes. A script sorts each place of the ground table into plateau, wall top
   edge, wall, wall foot and open floor (by height and slope), and dresses each zone by its own rules.

## The zones

| Zone | Dressing | Means |
|---|---|---|
| Plateau top, only within 6 m of a wall (the user, 2026-12-05: the rest is never seen; covering it wastes memory) | moss, ivy, small plants, low rocks; nothing tall | foliage files (Moss, Undergrowth, Turf, Stone; LowTree / Ornament if their format can be written) |
| Wall top edge | ivy and moss hanging over the edge, a short way down | Land_ ivy / hanging moss pieces, or foliage |
| Wall face | moss and ivy on the rock | Moss foliage, Land_ ivy pieces |
| Wall foot (0 to 3 m from the wall) | logs, roots, stumps, mushroom groups, ferns | Land_ props in the Banc |
| Open floor | low undergrowth, turf, stones, a few mushrooms; the middle clear | foliage files |

## Steps (each tested in play before the next)

1. **Find why map pieces are dark.** Land_ props, from the Banc or made at run time, show dark; Obj_ props and foliage
   show lit. Suspects: the light probes (`make_probes.py`), the baked light (`Bakeable`), the tile bakes. Read only first.
2. **Foliage by zone** (no lighting risk): extend `make_foliage.py` (or a new script) to place Undergrowth, Turf,
   Stone and Moss by zone on the generated ground. Find whether Moss can sit on a steep wall.
3. **Ivy and hanging moss on wall faces and top edges.** First find which game pieces can do this on our walls.
4. **Wall-foot props** in the Banc (from `make_props.py`), once step 1 is fixed.

## Left to the builder

- Densities and kinds per zone, tuned by screenshots with the user.
- Script names; the zone thresholds.
- The share of the work for each step; a step that cannot be done is reported, not worked around.
