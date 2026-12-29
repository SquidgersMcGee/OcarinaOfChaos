# Zone guide: Lost Woods

## What the zone is

A dark forest of mossy rock walls, big trees and mushrooms. Two real areas give the models:

- **The Lost Woods** (the template's map, `LostWood_01`). Forest rooms joined by short passages, walled by mossy
  cliffs and trees, with hollow-log tunnels.
- **The Sacred Forest Meadow.** A maze of hedge-like rock walls on the way to a clearing.

## Typical shapes

- **Forest room:** a `floor` 20 to 35 m across, walled all round, with 2 or 3 exits.
- **Passage:** a short `path` 10.5 to 12 m wide between two rooms, with a wall on both sides.
- **Maze:** `path`s with right-angle turns between walls (the Meadow).
- **Clearing:** one wider `floor` with a big tree or a rock as a `landmark`.

## How the real Woods are built (measured from the game's files)

- The ground at the edge stays flat. The wall is all models and stands straight up at the edge: the rock is about
  10 m over the floor 1 m behind the edge, 16 m at 4 m and 18 m at 10 m. Models cover about 84% of it.
- Wall models: `Kokiri_Cliff_E/F`, `LostWood_Cliff_A`, `SacredForest_Cliff_A`, `LostWood_WoodTunnel_A`.
  Blocks: `Kokiri_Rock_*`, `Kokiri_RockMossy_A`, `SacredForest_MazesWall_A`.
- Props are many: mushrooms, ferns (`Lycopodium`), moss, `Kokiri_FieldProp_A`, `SacredForest_Prop_A`. Put them in
  clumps at the walls and in the room corners.
- Trees: `Kokiri_Tree_A`, `Kokiri_OuterTree_A`. At the walls and behind them.
- The floor uses ground id 11 most.

## Do

- Make it a chain of rooms. Each room has its own shape. Floors 8,000 to 18,000 m2.
- Keep the floor mostly flat. Height steps of 2 to 5 m at most.

## Do not

- Do not make long straight paths or big open floors. The Woods are closed and close.
- Do not put a `drop` in the Woods.
