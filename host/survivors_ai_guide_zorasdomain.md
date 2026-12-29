# Zone guide: Zora's Domain

## What the zone is

Pale limestone cliffs, green moss and water. Three real areas give the models:

- **Zora's River** (the template's map, `ZoraRiver`). A river valley between high cliff walls, with ledges and
  fallen trees.
- **Zora's Domain.** A tall cave of limestone walls and pillars round a deep pool.
- **Zora's Fountain.** An open lake ringed by cliffs and trees.

## Typical shapes

- **Gorge:** a long `path` along the valley floor, a high wall on both sides. Bend it so each bend hides the next.
- **Ledge walk:** a `ramp` that climbs along one valley wall, a `drop` to the river on the other side.
- **Pool hall:** a `floor` with `ring` round a `drop` (the pool), walled in (the Domain).
- **Lake shore:** a wide `floor` 30 to 40 m across with walls on one side only (the Fountain).

## How the real River is built (measured from the game's files)

- The rock is about 6 m over the floor 2 m behind the edge, 11 m at 4 m, 17 m at 10 m and 25 m at 24 m. The ground
  under it rises slowly (4 m at 10 m). Models cover about 75% of that ground: the walls are mostly rock models.
- Wall and mass models: `ZoraRiver_Cliff_*`, `ZoraFountain_Cliff_*`, `Zora_WallSet_A`, `Zora_LimeStone_Wall_A`.
- Trees (`ZoraRiver_CliffTree_A`, `ZoraFountain_Tree_A`) grow on top of the walls. Moss and ivy props grow at the
  floor's edge and on the walls.
- The real path is about 5 m wide. Build paths at 10.5 m or wider.

## Do

- Run the valley north (to +z), so the camera sees the cliff faces.
- Keep floors 8,000 to 20,000 m2 in all.
- Use high walls (the edge numbers above). This zone is a canyon zone.

## Do not

- Do not leave a wall side of a path bare: the real River has rock on both sides most of the way.
- Do not make a floor wider than 40 m, except one lake shore.
