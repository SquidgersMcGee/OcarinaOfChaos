# Zone guide: Death Mountain

## What the zone is

Dry red rock. Three real areas give the models:

- **The Trail.** A road that climbs in zig-zags between cliff walls. One side of the road often has a drop.
- **Goron City.** A round shaft inside the mountain. Ring floors lie one over the other round a pit.
- **The Crater.** A ring of cliff round a sea of lava, with rock ledges and an island peak.

## Typical shapes

- **Zig-zag climb:** 2 or 3 legs, as one beat of a run (below), never the whole level. Each leg rises 4 to 8 m. A
  cliff rises on one side and falls on the other.
- **Canyon:** a path with a rising wall on both sides.
- **Yard:** a floor 28 to 40 m wide where the player can run in circles round a crowd.
- **Ring floors:** floors with `ring` round a `drop`, joined by ramps (Goron City).
- **Crater:** a floor with `ring` round a deep `drop`, with ledges (the Crater).
- **Spire:** a tall wall model as a `landmark`, off the floor.

## Design a run, not a shape

A level is a journey. The player meets one space after another, each for 30 to 60 s of play. Each space has its own
shape and its own job. Do not repeat one shape (one zig-zag, one canyon) over the whole level. That looks generic.

Plan the beats first. Then make each beat with floors, paths, ramps and drops. A Trail run of 3 to 4 minutes, from
the south (low) to the north (high), uses beats like these. Change their order, sizes and turns for each level:

| Beat | Shape | Size | Height |
|---|---|---|---|
| Landing | a small `floor` poly, an uneven outline, the start on it | 20 to 30 m across | the lowest |
| Gorge | a `path` that bends (S-bend), so each bend hides the next stretch; 1 to 2 small `floor` alcoves cut into its uphill wall | 10 to 12 m wide, 50 to 70 m long | rises 3 to 5 m |
| Basin | the biggest open `floor` of the section, an uneven poly, room to run in circles | 35 to 45 m across | 0 to 1 m over the gorge's end; the gorge path itself rises to it |
| Face | 2 stacked ledges: `ramp`s that climb across the basin's uphill wall, one each way, with a small `floor` landing at the turn; a small `floor` notch off each ledge | ledges 8 m wide, 30 to 35 m long | each ledge rises 6 to 8 m |
| Goat path | a `path` up the basin's side wall to the same shelf: a second way up, longer and steeper | 10.5 m, the narrowest the check allows | the same rise as the face |
| Shelf | a long `floor` poly along the top of the face, with a bulge that looks back over the gorge | 80 to 120 m long, 12 to 25 m deep | the highest |

- The downhill (south) side of the landing, gorge and basin is a `drop` (depth 30 to 40 m): a ledge road over a void.
  Walls stand only on the uphill side. Keep one short stretch with rock on both sides.
- A large `drop` beside the whole section (a chasm) gives the view down.
- Floors of different heights next to each other are joined only where a path or ramp goes. Everywhere else the
  rock between them is a face that the walls cover.
- Give every outline some bumps. A disc or a rectangle looks made by a machine.

## How the real Trail is built (measured)

- **Cliffs are models.** The ground under a cliff is a steep slope, not a sheer face. Wall models cover it.
- **A wall is many rock models, not one.** Rock models stand side by side, one behind another and one over another.
  They overlap. Each model is half in the ground: its bottom is about 8 m under the floor.
- **A wall begins at the floor's edge and gets higher behind it.** Where the edge rises, the rock is about 7 m over
  the floor 2 m behind the edge, 10 m at 4 m, 15 m at 10 m and 21 m at 24 m. The ground under it is 1 m, 3 m, 8 m
  and 15 m over the floor at the same places. Models cover about half of that ground. `guide` gives these numbers
  as `edge`: `out` (metres behind the edge), `ground` and `top` (metres over the floor), `cover`.
- **Most wall models have one open side.** That side has no faces. `guide` gives it for each model as `open`:
  the share of the model's faces that the side lacks, and the side's direction in degrees from the model's +z
  toward its +x. A share under 0.08 means the model has faces on every side. An open side must point into the
  ground or into another rock. `layout` does this for the walls it builds. Do it when you place a wall model
  with `models`: turn the model so that its open side points at rock that is as high as the model.
- **Wall models stand in chains.** Each wall overlaps the next one. Each turns about 20 to 30 degrees from the one
  before. Walls stand in tiers: one wall over another.
- **Big set pieces make the mountain behind the walls.** The real Trail puts large cliff models (group `mass`, 30 to
  90 m) behind and between its paths, most of them once. `layout` stands them 6 to 80 m from the floor, first, and the
  smaller wall models then build the face in front of them. A middle ridge between two paths is mass and wall models
  too. The kit leaves out set pieces that are thin shells made for one place.
- **The background stays.** A level keeps the zone's far scenery (the far mountains, the castle, the ranch).
- **A third of the walls go down.** They are the cliff under each drop.
- **Small things stay at the walls.** Blocks, rocks, props and trees stand within 3 m of a wall or at the floor's
  edge. The middle of the path is bare.
- **Blocks and rocks stand in groups** of 2 to 6, tilted.
- **Dry trees lean out of the walls**, well over the floor.
- **Dry grass and small stones** grow at the floor's edge and on the slopes, in clumps. The middle of the floor has few.
- **Floor ground** mixes 4 ground ids. The edge and the steep ground use mostly id 42. The kit holds the ids.

The game's rules do these things for you in `layout` and `dress`. Your layout gives them the right places.

## Do

- Make the climb go north (to +z). The camera looks north and down. A cliff that rises to the north shows its face.
- Give each section one shape that is clear from above: a zig-zag, a ring, a crater.
- Put a rising cliff on one side of a path and a `drop` on the other side.
- Keep the level small: 20,000 m2 of floor at most. 8,000 to 20,000 m2 is right.
- Leave 20 m or more of rock between two floors of different heights. Walls and tiers need the room. This counts for
  paths and ramps too, except where they join; two legs of one zig-zag need 10 m or more.
- Change height in steps of 4 to 12 m between floors. A floor the path only passes through (an alcove, a landing) may
  be 0 to 3 m off the path's height there.

## Do not

- Do not make cliffs from ground alone. Sheer ground shows holes and looks like a smooth hill.
- Do not make a floor wider than 40 m. It looks like a field, not a mountain.
- Do not make a path narrower than 10 m. The real Trail is about 5 m wide; that is too narrow for this game.
- Do not put a climb to the south. The cliff hides the floor behind it.
- Do not put detail models in the middle of a path or a yard.
- Do not use `"walls": false` on a floor with a height step at its edge. The slope stays bare.
- Do not use ground ids 170 or 174. They show white.
