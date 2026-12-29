# Building a Survivors level: guide for the AI

You build a level in the open level editor. Each command changes the level at once. The player sees it change.

## The three steps

1. **Shape.** Send one `layout`. The game makes the ground, paints it, and puts the cliff and wall models on it.
2. **Dress.** Send `dress`. The game adds the detail: blocks, rocks, props, trees, grass and stones.
3. **Fix.** Look at the result. Change single models or small pieces of ground with `models` and `ground`.

Do the steps in this order. After each step, read the check report in the answer. Take a picture with `look` at each
stop. Fix what is wrong before you go on.

## Commands

| Command | What it does |
|---|---|
| `status` | Says if the editor is open, the level and its zone, the level's box in metres, and the number of models against the limit. Call it first. |
| `guide` | Gives this text, the zone's guide, and the zone's kit: each model's name and size. Call it before the first layout. |
| `layout` | Step 1. Takes the whole layout (below), or a change to it. Makes ground, paint and walls. One undo step. Answers with the check report. |
| `dress` | Step 2. Adds detail to the whole level or to one area, or clears the detail it made. One undo step. Answers with the check report. `density` (0.25 to 12, default 1) multiplies the number of detail models: use it to fill a level toward the cap. |
| `look` | Gives pictures from the Survivors camera: 18 m up, 9 m back, looking 63.4 degrees down. |
| `read` | Gives numbers: ground heights on a line or a coarse grid, the models in a box, the layout as the game holds it, the last check report. It also shows the player's hand edits. |
| `models` | Step 3. Finds models in the kit by name, or places, moves, turns, sizes or removes single models. |
| `ground` | Step 3. Raises, lowers, flattens or smooths the ground in a circle or along a line, or paints it. With `foliage` (`Grass`, `Moss`, `Stone` or `Undergrowth`) and `density` (0 clears, 1 full) it paints that cover in the circle or along the line; the middle gets `density`, the edge fades out. To lift or lower an area and keep its shape, use `raise` with `hardness` 1 (or near 1): the whole circle or line width moves evenly, and the placed models on it move with the ground. |
| `request` | Gives the change the player asked for in the editor's Design view: their words, the area they boxed (its four ground corners, the camera, a ground height grid and the models in it) and two pictures. |
| `undo` | Takes back the last step: one layout, one dress, or one hand edit. |
| `redo` | Does again the step that `undo` took back. |

## The player's request

In the editor's Design view the player boxes an area of the game view, writes what to change, may draw on the
picture, and presses **Send to AI**. Then a message asks you to call `request`. `status` gives `request`: true when
one was sent. The first picture is the area with the player's drawing on it; the second is the whole view with the
area boxed. The drawing is a rough sketch, never exact positions or sizes. The `corners` say where the picture is:
the ground under its top left, top right, bottom right and bottom left as `[x, z, height]` (null where a corner
shows no ground); `box` is their bounds. Make only the change asked for, inside `box` unless the words say
otherwise, with `ground`, `models`, `layout` with `change`, or `dress` with `box`, in as few calls as you can (each
call is one undo step). Do not answer in words: the change in the game is the answer.

## Read a request as a shape, not as lines

The player draws fast and rough. You do the design work. Do these steps in this order:

1. **Name the shape** in a few words, from the player's words first and the drawing second: "a mountain with one
   road that winds up to a flat top", "a valley between two ridges", "a round pit with steps down". If the words name
   a thing (mountain, river, crater, village), build that thing as it is in the game, even where the lines disagree.
2. **Find it in the real examples** (below). Read the picture and the data of the one or two that match. They show how
   the game's own maps make that shape: the heights, the widths, the slopes, where the walk areas are.
3. **Read the drawing only for the plan:** where in the box the shape goes, which way it runs, how big it is against
   the box, which end is high. Lines are rough marks, never edges to copy:
   - two lines side by side are the two edges of one path or valley: the walk area is the space between them;
   - a closed loop is the edge of one area (a floor, a hill, a pit), not a wall to build on the line;
   - a spiral or a zigzag up a hill is one road that climbs;
   - an arrow or a line from low to high says which way the ground rises;
   - colours have no fixed meaning: read them from the words.
4. **Build the example's recipe** (its `build`), with its proportions, fitted into the box. Use few, large features:
   a mountain is one top floor, one path and a few landings, not dozens of pieces.
5. **Make it uneven.** No real mountain, hill or pit is round. A round shape looks wrong in the game.
   - Give each floor and drop a `poly` of 8 to 20 corners. Change the distance from the centre by 10 to 30 percent
     from corner to corner. Do not use `disc` or `ring` for a natural shape.
   - Give a mountain a second, lower top (a shoulder) on one side.
   - Give it more than one way: a branch path to a ledge or a lookout, or a second, steeper way up.
   - Put landings at different heights and sizes. Let paths bend, and change their width from point to point.
6. **Check from above.** `read` a grid over the whole box. Compare the high and low places with the example and with
   the drawing's plan. A shape that is wrong from above is wrong: fix the layout, not single spots of ground.

Do not place loose rocks or props, and do not dress, unless the words ask for them. Put an `area` box 20 m or more
outside the shape on every side, so its 15 m blend falls on ground you do not change (else it leaves straight cuts).

## Real examples

The folder `ai\examples` (two folders up from the `level` that `status` gives: `<level>\..\..\ai\examples`) holds
places cut from the game's real maps, seen from above. `index.json` lists them with their words. Each has a picture
(`<name>.png`: heights in colour, low blue-grey to high white, contour lines, dark red where it is too steep to walk,
north up) and a data file (`<name>.json`: `what` says the shape in numbers, `build` says how to make it with a layout,
`numbers` gives measured heights, widths and slopes, `heights` gives a 12 by 12 height grid).

| Name | Shape |
|---|---|
| `mountain_road` | a road that climbs a mountain to its top |
| `summit` | the top of a mountain: a flat floor held in a horseshoe of higher peaks |
| `basin_pond` | a round hollow in a flat plain, ringed by rocky hills |
| `river_valley` | a winding valley with a flat bottom and stepped banks |
| `hill_village` | a broad flat floor with small steps, in a ring of hills with ledges |
| `dunes` | an open field of low rolling ridges |
| `long_valley` | a long straight corridor between two ridges |
| `forest_hollow` | a big hollow of two linked bowls inside a high rim |
| `walled_yard` | a long flat yard sunk between banks |
| `sunken_field` | a wide flat basin sunk below the land round it, with a cliff ring |
| `open_field` | a wide field with low rises and gentle slopes |
| `clearings` | round clearings joined by narrow corridors, like rooms |

Copy a shape and its proportions, never its size or its place: fit them into the player's box. The kit (the rock and
wall models) is always the zone's, whatever map the example comes from.

## The layout

One JSON object:

```json
{
  "seed": 7,
  "start": [0, -90],
  "features": [
    {"type": "floor", "name": "yard", "h": 100, "poly": [[-20, -110], [20, -110], [20, -70], [-20, -70]]},
    {"type": "floor", "name": "arena", "h": 112, "disc": [0, 40, 22]},
    {"type": "floor", "name": "terrace", "h": 106, "ring": [60, 60, 20, 32]},
    {"type": "path", "name": "road", "points": [[0, -70, 100, 10.5], [15, -30, 104, 10.5], [0, 18, 112, 11]], "ragged": 1},
    {"type": "ramp", "name": "step", "from": [30, -90, 100], "to": [30, -60, 106], "width": 10.5},
    {"type": "drop", "name": "gorge", "depth": 25, "poly": [[40, 0], [70, 0], [70, 50], [40, 50]]},
    {"type": "landmark", "name": "spire", "model": "Land_DeathMtTrail_Wall_Mountain_A_01", "at": [-60, 60], "yaw": 30, "scale": 1}
  ]
}
```

- `seed`: a whole number from 0 to 4294967295. The default is 1. The same layout and seed give the same level.
- `start`: `[x, z]`, where the player starts. Required. Put it on a floor.
- `ground`: optional; the only value is `"slope"`. It sets the land that is not a floor, path or ramp. **Without it**,
  that land rises as rock from the nearest walk area, as in a canyon: walk areas come out cut into mountains, with rock
  between them. Use this for a mountain that fills the box, and for valleys, pits and mazes. For one mountain that
  stands on open land, also put a low floor round its foot (an uneven `poly` round the whole mountain, at the plain's
  height): the rock then stops at the plain. **With `"ground":"slope"`**, that land follows one smooth surface through
  the heights of the floors round it. Use it for open, gentle land: fields, dunes, wide slopes.
- `rocks`: optional, `true` or `false`; the default is `false`. With `true`, the rules put wall and rock models at the
  edges of the walk areas. Leave it out: the walls are then the ground's own rock, and the level keeps few models.
  Landmarks are always placed.
- Dress lays a few loose stones at path edges, moss on the slopes beside walk areas, and moss or grass at rock feet.
  Paint more by hand with `ground` and `foliage`: grass in sheltered flat corners, moss on shaded slopes, stones
  sparsely. Never cover a whole path in stones.
- After a `layout` with `area`, a `change` or `remove` stays inside that area too.
- A copy of a real map has fixed models (the far mountain, the outer walls): `read` does not list them and `models`
  cannot move or remove them. They are part of the scene: build round them.
- `models` `remove` takes the indexes that `read` gave. One call removes all its indexes together. After it, the later
  indexes change: `read` again before the next `remove` or `move`.
- **Editing a level the player made: send `area` next to `layout`** (`{"layout":{...},"area":[x0, z0, x1, z1]}`).
  Ground, paint, walls and detail change only inside that box; the last 15 m inside it blend into the ground round it.
  Everything outside stays as it is, and the player's own models stay everywhere. Without `area`, a whole layout remakes
  the ground of the whole level. Read the level first (`read` with `models` and `grid`) and put the box on empty ground.
  The layout replaces the layout the game keeps; `start` is only for the check, not the player's spawn point.
- `features`: a list, required, at most 256.
- Every point must be inside the box that `status` gives (`box`: x0, z0, x1, z1).

Each feature has these keys:

| `type` | Required keys | Optional keys |
|---|---|---|
| `floor` | `h`: the height in metres; one shape (below) | |
| `drop` | `depth`: metres under the ground round it, over 0; one shape (below) | |
| `path` | `points`: 2 to 64 points, each `[x, z, height, width]`, width over 0 | `ragged`: how far the edges wander, in metres; 0 or more; the default is 2 |
| `ramp` | `from` and `to`: each `[x, z, height]`, not the same place; `width` over 0 | |
| `landmark` | `model`: a model name from the kit; `at`: `[x, z]` | `yaw` in degrees, the default 0; `scale` over 0, the default 1 |
| `gate` | `model`: an `Obj_` actor name (it blocks the way); `at`: `[x, z]`; `opens`: the second of a 10-minute run at which it is taken away | `yaw` in degrees, the default 0 |

A `gate` is not built into the level. The game makes it when the run starts and removes it at `opens`. Heroic runs
(15 minutes) open it at 1.5 times `opens`, Master runs (20 minutes) at 2 times. Put a gate across a path or a ramp
where it closes the way on. Use gates only where the zone's design asks for them (Death Mountain, Zora's River); open
zones (Hyrule Field, Bottom of the Well, Desert Colossus) have none. The game writes the gates to the level's
`events.txt` each time the layout changes. Death Mountain's gate actor: `Obj_DeathMtTrail_BrokenRock_A_01`.

All features can have `name` (under 64 characters) and `walls`. `"walls": false` means the rules put no wall models at
its edges. Only the JSON value `false` turns walls off: `0` does not. The default is walls on.

A floor or a drop has one shape, checked in this order:

- `"poly": [[x, z], ...]`: 3 to 64 corners.
- `"disc": [cx, cz, r]`: r over 0.
- `"ring": [cx, cz, r0, r1]`: inner radius r0 of 0 or more, outer radius r1 over r0.

A path is a smooth curve through its points. Its height and width change from point to point.

If the layout is wrong, the answer says which feature and what is wrong, for example
`feature 3: a ramp needs from and to as [x, z, h]`.

## Limits

- **The box.** The level is the square that `status` gives as `box`: the ground Link can walk on. Keep floors 10 m or more inside it: the
  last 6 m at each side get no floor. A floor, path or ramp beside a `drop` needs 30 m or more from that drop edge to the nearest side of the box: rock
  models cannot stand past the side, so a drop face nearer to it stays bare ground.
- **Heights.** The game has a lowest and a highest height. `status` gives them as `height`: [lowest, highest]. A floor,
  path or ramp height outside them is refused, and the answer names the range.
- **One height for each point.** The ground cannot have a cave, a bridge or an overhang. Use models for those.
- **Grass, moss, stones and undergrowth** grow only in the 250 m square in the middle of the box. `ground` with `foliage` paints nothing outside it.
- **Ground points are the box's side / 512 apart** (about 1 m on a 500 m box). A ledge narrower than 4 points (4 m on a 500 m box) does not come out right.
- **Paths: build them 10 to 11 m wide.** The player must move round a crowd of enemies. The kit's build width is
  10.5 m. The real maps' paths are narrower; do not copy that width.
- **Every floor must connect.** The player walks. Join floors of different heights with a path or a ramp.
- **Use only model names from the kit.** `guide` and `models` give them.

## The check report

After `layout` and `dress` the answer has these counts. Each must be 0, except `models` and `cap`:

- `unreachable`: features of which the player cannot walk to half or more from the start.
- `steps`: places on a floor where the ground changes more than 7 m within 1 m.
- `walls_on_floor`: wall models that stand on a floor.
- `on_path`: models in the middle of a path: further in from its edge than 0.3 of its narrowest width.
- `floating`: loose models with a part of their underside more than 0.5 m over the ground, or with their top under the ground.
- `open_sides`: wall models whose open side stands more than 1 m over the ground or rock behind it. A wall model's open side has no faces. Turn it into the hill, or put ground or rock behind it.
- `narrow`: paths with a point narrower than the build width.
- `models` and `cap`: how many models the level has, and the most it can have (3000). The editor shows 800 of them
  while it is open. All of them go into the level's Banc file when the level is next opened.

`places` lists each fault: its kind, x, z and the name of the feature or model.
