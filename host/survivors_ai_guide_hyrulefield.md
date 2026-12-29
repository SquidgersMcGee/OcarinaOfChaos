# Zone guide: Hyrule Field

## What the zone is

Green grass, low hills and grey rock. One real area gives the models: **Hyrule Field** (`HyruleField_02`), a wide
plain with low cliffs, rock outcrops, trees, and Lake Hylia at its south.

## Typical shapes

- **Meadow:** a `floor` 30 to 40 m across with low edges, trees and rock outcrops at its edge.
- **Hollow:** a `floor` 4 to 8 m under the meadow, walled by a low cliff, reached by a `ramp`.
- **Gully:** a `path` 12 m wide between two low cliffs.
- **Outcrop:** a group of `block` and `rock` models as a `landmark` on the floor's edge.

## How the real Field is built (measured from the game's files)

- The rock is about 8 m over the floor 2 m behind the edge, 12 m at 4 m, 15 m at 10 m and 16 m at 24 m. The ground
  under it rises to 3 m at 10 m, then up to 11 m. Models cover about 90% of it.
- Wall and mass models: `HrlField_Middle_Cliff_A`, `HrlField_*Cliff_*`, `HrlField_UmeCliff_*`, `LakeHrl_Cliff_*`,
  `Kokiri_Cliff_E`. Blocks and rocks: `HrlField_Rock_*`, `HrlField_Stone_*`, `Kokiri_Rock_*`.
- Trees are many kinds: `HrlField_Tree_A`, `Kokiri_OuterTree_A/B`, `Kokiri_Tree_A`, `Tree_GenericBroadleaf_A`.
  Put them in groups of 3 to 6 at the floor's edge.
- The floor uses ground id 0 (grass) most.

## Do

- Make the level open: wide floors, low cliffs, long sight lines. Floors 10,000 to 20,000 m2.
- Change height in low steps (4 to 8 m).

## Do not

- Do not make a deep canyon of high walls. That is not the Field.
- Do not put walls round every floor. Leave some edges open with trees and rock groups only.
