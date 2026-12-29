# AI level builder for the Survivors level editor (design, 2026-12-16, revision 2)

Status words: **read** (from the code or docs on 2026-12-16), **decided** (the user said it), **my call** (the
writer's choice, the user may change it), **not verified**.

Revision 1 used the level's saved files as the hand-off, with a Save and a Load at each AI step. The user rejected
it: the edits were not live. This revision replaces it.

## What it is and why

A player builds a Survivors level together with an AI, in the level editor, while the game runs. The player says
"build a canyon", or gives a drawing of a level. The AI makes that level in the open editor. The player sees it
appear, and can change things by hand at the same time.

The level looks like the game's own zone, because the game places the models by a scan of the real zone: which
models the zone uses, how big they are, how far apart they stand, where they stand against the path. Death Mountain
Trail is the first zone.

## Decided by the user

1. **Three steps.** Shape: the ground (heights, floors, paths, ramps, drops), its paint, **and the cliff and wall
   models**. Dress: the detail (blocks, rocks, props, dry trees, grass, stones). Fix: single models and small ground
   changes, by the AI or by hand.
2. **Live.** An AI command changes the level in the running editor at once, as the player's own brush does. No Save
   and no Load come between.
3. **For every player.** At edit time a player needs no tools folder and no Python.
4. **Fast.** A whole level layout is done in seconds. Not one small edit every half second.
5. **Checked.** Fast commands, a check by numbers after each one, and pictures at set stops. The pictures use the
   Survivors camera's angle.
6. **No approach is picked because another one takes longer or is harder to build.**
7. **The AI gets model sizes.**
8. **The kit's models come from the zone's three areas** (Death Mountain: the Trail, Goron City, the Crater). The
   older pick list is not used.
9. **The scan gives the models and their spacing, not the amount.** A level gets as many pieces as it needs.

## What exists today (read)

- **The editor** (`host/survivors_editor.c`, `docs/level-editor.md`): in the game. Tools: Raise/Lower, Set Height,
  Smooth, Paint, Place, Select, Foliage. Built on 2026-12-16. Another session is changing this file now.
- **How the brush writes** (`brush`): for each tile in memory that holds a point, it keeps the tile's planes for
  undo (`step_take`), writes the height (`hp`, metres / 800), keeps it inside the tile's height range, and marks the
  tile for the renderer (`tile_marked`). One undo step holds 24 tiles at most (`ED_STEP_TILES`).
- **How models are made** (`actor_add`, `slot_tick`): a model is put in the editor's list, then the editor asks the
  game to make it. At most 12 are asked for a frame (`make_budget`). The editor then looks for the new actor from
  0.2 s later. 4096 models a level at most (`ED_ACTORS`).
- **A write into a tile's memory shows within 0.5 s** (wiki `notes\ghidra\level-editor.md`, run `poke3`).
- **The ground is coarse.** The test level's save holds 3 tiles: 1000 m, 500 m and 250 m. A 250 m tile has a point
  every 0.98 m. Paint shows in blocks of about 30 m (same wiki page, "Live texture paint").
- **The editor's save** (`<level>\edits\`): `actors.txt` (one line a model: `name x y z rx ry rz scale [painted]`),
  `<tile>.planes`, `foliage.bin`. `level.ini` holds name, zone, map and author. Link starts at the template's start.
- **The control pipe** (`host/control.c`): a local named pipe, this user only, no network. JSON commands: `status`,
  `press`, `shot` (a PNG of the next frame), `teleport`, memory reads and writes. It listens only when the
  environment variable `HOS_CONTROL` is set. It has no editor command. One request is 65536 bytes at most.
- **The Survivors camera** (`host/survivors_config.c`, `host/survivors_camera.c`): the eye is 18 m over Link's feet
  (`camera_height`) and 9 m behind him (`camera_back`). It looks down at atan2(18, 9) = 63.4 degrees. The game's zoom
  multiplies both numbers (`topdown_zoom`).
- **Ground collision does not follow the heights.** The bake at a level's load (`host/survivors_bake.c`) writes each
  tile's collision from the template's flat ground mesh plus the placed models. So Link walks a flat floor today,
  also after Play it. Enemies, pots and props use the edited heights (`survivors_editor_ground`).
- **A Python writer makes ground collision from a height table** (`triforce-tools\survivors_tiles\
  make_gen_collision.py`, used by `mountain\make_climb_stage.py` `collision`): a regular mesh of quads 0.98 m a side,
  in sections of 8 x 16 quads, each section with the box tree of one original section. The flat templates are made
  by `make_climb_stage.py`'s steps with one height, "flat collision" (`docs/level-editor.md`, "Screens and level
  files", the line "Flat templates").
- **The bake makes every placed model with a shape solid.** It has no rule for `painted` models. The offline dresser
  makes rocks, props and fragments not solid, and blocks solid only over 0.9 m high (`dress_rules.py`, `solid=`).
- **The scan of Death Mountain Trail** (`triforce-tools\survivors_tiles\mountain\trail_study.py`,
  `trail_foliage_study.py`): output `triforce-work\dm_research\study\study.json` and the 11 rules in
  `triforceVR\notes\ghidra\death-mountain-placement.md`. It sorts trees and props by name and the rest by size
  (`group`: a wall is 10 m wide and 8 m high or more, a block 4 m wide or 3 m high or more, a rock 1 m or more).
- **The scan cannot run in the build as it is.** It imports scipy (`trail_study.py`, `real_maps.py`) and numba
  (`look_render.py`); the build's package list (`requirements.txt`) has neither. It uses paths of this PC and a
  ready-made `triforce-work\dm_research\model_verts.npz` (`real_maps.py`, lines 6 and 20).
- **The scan missed models.** Its box holds 143 of the Trail's 167 scenery models. It measured 107 of them. It
  skipped 36, because the ready-made file has no shape for them; one is the Trail's most used wall
  (`Land_DeathMtTrail_Wall_A_10`, 39 pieces). 24 models stand only outside its box.
- **The three areas' scenery models** (`Land_` actors, counted from the Banc files with `real_maps.py` `actors`):
  the Trail 167 models and 1629 pieces, Goron City 124 and 793, the Crater 70 and 1134. Together 310 models and
  3556 pieces. 147 models stand 3 times or more, 163 once or twice. The ready-made file has no shape for 52 of
  the 310. Among the 147: 7 far mountains (`HrlField`: 140 to 840 m wide, 1 to 5 km from the map's zero), 3 flat
  planes of no thickness, 3 pieces of the Great Fairy Fountain and one hiding hole's room.
- **Undo** (`step_swap`, `ED_STEP_TILES`): one step holds tiles or the models, not both. The ground foliage has no
  undo (`docs/level-editor.md`, "No undo for the ground foliage yet").
- **The editor's kept copies of edited tiles are dropped at a new search.** `find_tiles` sets `tile_n = 0` (line 332)
  before the loop that keeps them (line 345), so the loop does nothing. After a search only the saved `.planes` come
  back (`planes_put(1)`). So today an edit that is not saved is lost when the editor searches the tiles again.
- **The level's square** is the zone's ground table's: 250 m, from -125 to 125 in x and z (read from the header of
  `editor_templates\deathmountain\survivors_ground_DeathMountainTrail_01.bin`: 512 points, period 250, low -125). The
  grass reserve covers only that square (`host/survivors_custom.c`, "the grass reserve's square"). The reviewer read
  in the template's `.tscb` that the square spans 9 tiles: 4 of 250 m, 4 of 500 m and 1 of 1000 m.
- **One game for a game folder** (`host/hos_main.c`, `one_game_per_folder`): a second copy of the program started
  from the same folder is refused, and it would move the first copy's log. `HOS_SINGLE_INSTANCE=0` turns the lock
  off.
- **What a shared level may carry** (`docs/level-editor.md`, "Sharing levels"): "only what its maker made", and "names
  of the game's own models, no model data". A screenshot is fine (`CONTRIBUTING.md`, line 24).
- **The offline pipeline** (`docs/level-pipeline.md`): a layout file (`ascent_layout.py`), ground from the layout
  (`make_handmade.py`), checks (`make_ascent.py`: every place reachable, no step over 7 m), a rule dresser
  (`dress_rules.py`: wall chains with tiers, falling walls on drops, detail in a 3 m edge band).
- **What the scan found in the Trail** (counted from `study.json`): 1312 pieces. Rocks 472 of 10 models, walls 146
  of 33 models, blocks 528 of 40 models, props 88 of 20 models, pebbles 63 of 3 models, dry trees 15 of 1 model.
  Each piece has a `rises` mark (a wall over the floor, or under it). 48 models stand once or twice. Some pieces
  are parts of another thing: the Great Fairy Fountain's flower (56 pieces within 11 m), pillar (6) and base, a
  water plane (3), a spider web (1), a hiding hole (2).
- **The user's pick list** (`triforce-work\asset_gallery\DeathMountain\dressing_keep.json`) was for an older
  dressing run. This design does not use it (**decided** by the user, 2026-12-16).
- **A player's install runs the build's Python on the player's PC:** the launcher drives `nx2/make_game.py`
  (`docs/rust-launcher.md`, "What stays Python"). The editor's own per-PC data (flat templates, the catalogue, the
  pictures, the collision inputs) are made today by scripts in `triforce-tools`, which a player does not have.
- **The rule on game files:** "No game files, keys, or anything made from them leave your PC" (`CONTRIBUTING.md`).

## Not in the first version

- Waves, enemies, gates, chests, hazards. Fog, light, sky.
- Caves and overhangs: the ground is one height per point.
- Zones other than Death Mountain. A new zone needs a scan of its three areas, a leave-out list and a guide; no
  new code.
- Moving the start point. Fine paint (paint shows in blocks of about 30 m).
- A chat box inside the game. The player talks to the AI in the AI client.

## What would make it a failure

- Levels that look like the old stages: sheer ground with no wall models, lumps on open floor, floors far too wide,
  one ground material (`death-mountain-placement.md`, "What our earlier stages did wrong").
- The AI removes the player's hand work and does not say so.
- Data made from game files leaves a PC.
- A level that Link cannot walk.
- Edits that the player has to wait for, or that come through a Save and a Load.

## Approaches

1. **The AI places every model with single commands.** Rejected: the real Trail has 146 walls, 528 blocks and 472
   rocks. Each command is one AI turn, so it is far from "seconds", and the look depends on the AI obeying a text.
2. **Rules in Python, the level's saved files as the hand-off.** Rejected by the user: not live.
3. **Live commands, rules in a Python tool beside the game.** Rejected: a player has no tools folder.
4. **Live commands, rules inside the game.** Picked. The AI sends a short layout. The game's own rule code makes
   the ground, the walls and the detail from the zone's kit, through the editor's own edit path.

## The parts

```
AI client  <-- MCP (stdio) -->  Triforce.exe --mcp  <-- local pipe -->  the running game
                                                                          editor commands
                                                                          rule code (kit) + checks
                                                                          the editor's own edit path
```

### 1 The zone kit

- **`kit.json`: numbers.** Made on each player's PC from that player's own game files. It never leaves the PC. It
  holds:
  - the wall kit: each wall model, its share, its width, height and depth, which side is its front;
  - how walls stand: bottom and top against the floor, overlap with the next wall, turn between neighbours, when a
    second tier stands over the first, the falling walls under a drop;
  - blocks, rocks, props and trees: models with shares, the edge band's depth, height against the floor, tilt,
    cluster size, spacing, which are solid;
  - foliage: kinds and density a square metre;
  - ground ids by role, and the ids that are not used (170, 174);
  - path width: the real zone's (median 5 m) and the one to build with (10 to 11 m: `docs/level-pipeline.md`).
- **The scan** that makes it is a step of the build (`nx2/`), because the build's Python runs on every player's PC.
  It is written anew for the build, after the two study scripts: it reads the player's own game files through the
  build's readers, it holds no path of this PC, and it uses only the packages the build has (**my call**: numpy
  alone, because a new package is a larger tools download for every player).
- **The kit's models are the scenery models of the zone's three areas** (**decided** by the user): for Death
  Mountain the Trail, Goron City and the Crater, 310 models. Each has its real group (wall, rising or falling;
  block; rock; pebble; prop; tree). No pick list. The scan covers each of the three maps whole, and it reads each
  model's shape from the game files.
- **The amount follows the level, not the real zone** (**decided** by the user). The scan gives the spacing:
  models a metre of floor edge, models a square metre, the gap between neighbours. The rules place as many pieces
  as the level's own edges and area need at that spacing. A model is used as often as needed. A model's real
  count only sets how often it is taken against the others of its group.
- **Which numbers a model uses** (**my call**): a model sits by the numbers measured where it really stands (its
  height against the floor, its tilt, its distance from the walk edge). How many pieces a metre and a square metre
  are the Trail's numbers, because the level plays on the Trail's ground (`template.ini`, `map=`).
- **What the rules do not scatter** (**my call**). The AI and the player can still place each by name:
  - a model that stands once or twice in the three areas (163 models);
  - a far backdrop: a model that stands only far outside the map's ground (the far mountains);
  - a flat plane of no thickness (a fade or a water sheet);
  - the set of one place, named in a short leave-out list that ships with the game as names only. For Death
    Mountain: `GreatFairyFountain` and `HidingHole`.
  This leaves 133 models for the rules to scatter.
- **More than the kit:** the AI and the player can place any model of the editor's catalogue by name (6326 models
  on this PC), for a level that needs a thing the zone does not have.
- **`GUIDE.md`: words for the AI.** One general guide (the three steps, the commands, the limits) and one per zone
  (what the zone is, its typical shapes, the do and do-not list, the landmark models, how to read a drawing). Our
  own words. They ship with the game. The game gives them to the AI through the `guide` command.

### 2 The MCP part

- **`Triforce.exe --mcp`** (**my call**): the AI client starts the game's own program in this mode. It opens no
  window and runs no game. It speaks MCP on stdio and passes each call to the running game over the local pipe. No
  network port is opened. A player adds one entry to the AI client's settings. This mode leaves before the
  one-game-per-folder lock and before the log is opened, so it runs beside the game and does not move its log.
- **The pipe for players.** Today it listens only when `HOS_CONTROL` is set. The editor gets a switch, "AI link",
  off at the start. On: the pipe listens under a fixed name and takes editor commands. The memory commands stay
  behind `HOS_CONTROL_MEM` as today.
- **The commands are few and big**, because each command is one AI turn:

| Command | What it does |
|---|---|
| `status` | Editor open, level and zone, the level's box in metres, models against the cap. |
| `guide` | The general guide, the zone's guide, the kit's model groups with each model's size. |
| `layout` | **The whole layout, or a change to it, in one command.** The game makes the ground, paint and walls for it. One undo step. Returns the check report. |
| `dress` | The whole level, or one area. Returns the check report. `clear` takes its own detail away. |
| `look` | Pictures from the Survivors camera (see 6). |
| `read` | Numbers: heights on a line or a coarse grid, the models in a box, the layout, the last report. Hand edits too. |
| `models` | Finds models in the zone's catalogue. Places, moves or removes single models. |
| `ground` | Raise, lower, flatten or smooth in a circle or along a line. Paint in a circle. |
| `undo`, `redo` | The editor's own, one step. |

### 3 The layout and the Shape step

The layout is a list of named features, after `ascent_layout.py`: `floor` (a polygon or a circle at one height),
`path` (points `x, z, height, width`), `ramp`, `drop` (falls to a depth, never walkable), `landmark` (one named
model at a place), and per feature which sides have rising walls and how high. The game keeps it with the level.
"Make the gorge wider" is one number changed in one feature.

The level's box is the zone's ground table's square: for Death Mountain 250 m, from -125 to 125 in x and z. Inside
the box, ground that is no feature rises as rock, so the level is closed. Outside the box the template's ground
stays.

On a `layout` command the game:
1. Makes the height table for the box from the features, by the pipeline's rules: gentle ground beside floors (the
   walls make the cliffs), steep drops, no step over 7 m within 1 m, inside each tile's height range.
2. Writes the heights and the paint into every tile of the box, at each of its three sizes, through the brush's
   path. The editor holds each written tile's planes itself. A tile that is not in memory at the write, or that the
   game loads again, gets its planes when the editor finds it. (Today the kept copies are dropped at a new search:
   see "What exists today". This design needs that put right.)
3. Places the walls from the kit: rising walls in chains along each floor edge under higher ground, tiers behind,
   falling walls under each drop edge. No wall stands on or covers a floor.
4. Runs the checks and returns the report.

The ground and the walls of one `layout` command are one undo step: one Ctrl + Z takes both back. A `dress`
command is one undo step too, with its grass and stones.

Only the changed features' area, with a margin, is made again. Hand sculpting inside that area is replaced and the
report says so. Hand sculpting elsewhere stays. (**my call**)

### 4 The Dress step

Blocks and rocks in the kit's edge band along floor edges and wall feet, some up on the walls; props and trees by
the kit; grass and stones through the editor's ground foliage layer. The middle of a path stays bare. A clear circle
is kept round the start and each landmark.

### 5 Who owns a model

Each model in the editor's list gets an owner: `shape`, `dress`, or none (placed by hand, by the player or by the
AI's `models` command). The owner is saved as a word on the model's line in `actors.txt`.

- A `layout` command replaces only `shape` models in the changed area. A `dress` command replaces only `dress`
  models in its area. Neither touches a model with no owner.
- When the player moves, turns, sizes or duplicates a model by hand, it loses its owner. So a wall the player
  moved stays where the player put it.
- `dress` models are also `painted` (**my call**): they stay out of Select's list, and the player removes them with
  the Foliage tool's erase, as for painted models today.
- Dress detail is not solid, as in the offline dresser; blocks over 0.9 m high stay solid. A second word on the
  line says "not solid", and the collision bake skips such a model.

### 6 Checks and pictures

**The check by numbers** runs in the game after each `layout` and `dress` command. It costs no AI turn. The report
gives counts, and the place of each fault:
- a floor that Link cannot reach from the start;
- a ground step over 7 m within 1 m;
- a wall that covers a floor;
- a model on the bare middle of a path;
- a model that floats over the ground or is sunk under it, against the kit's range for its kind;
- a path narrower than the kit's width to build with (a warning);
- the model count against the cap.

**The pictures** come from the `look` command, at the stops: after Shape and after Dress. All use the Survivors
camera's angle, because that is what the player sees, also when a wall hides the path:
- the eye 18 m over a point on the path and 9 m behind it, looking down 63.4 degrees (the settings' values);
- a wide picture at the same angle, with both distances multiplied, as the game's zoom does;
- the standard set (**my call**): one wide, about five along the path, and one at each fault the check found.

The AI takes more pictures when the player asks. The player sees the level live and is the last judge of the look.

The editor has one camera, and a picture is the window's next frame. So for each picture the player's view goes to
the picture's place, and the editor's panels are off for that frame. After the last picture the view goes back to
where the player had it. (**my call**)

### 7 Ground collision

Link walks the shaped level after Play it. The bake at the level's load makes each tile's ground mesh from the
level's edited heights in place of the template's flat one. This also gives hand-sculpted and imported levels their
ground collision. The method is the Python writer's (`make_gen_collision.py`): a regular mesh of quads 0.98 m a
side, the heights from the level, each section's boxes made again.

Read in that writer: its mesh points and a 250 m tile's points are both 0.9765625 m apart (500 / 512 and 250 /
256), so a mesh point takes a tile point's height as it is. One section holds 128 m of height (16-bit numbers, 512
a metre), counted from the section's lowest point.

### 8 Speed

| Part | From the code | Not measured |
|---|---|---|
| Ground | one write for the box; a write into a tile showed within 0.5 s | a write of the whole box at once |
| Walls, about 150 | 12 create calls a frame: 13 frames | the frame rate meanwhile; the time from the call to the model on screen |
| Dress, about 1100 models | 92 frames | the same |
| The AI's own turn | | the time the AI takes to write a layout |

A test run measures the first three: a command that places 1100 models, with the time logged from the command to
the last model found. If 12 a frame is too slow, the number is raised for AI commands and the test is run again.

## What the AI gets

**The AI gets model sizes** (**decided** by the user, 2026-12-16). `guide` and `models` give each model's name, its
group and its size in metres (width, height, depth). So the AI can tell that a model fits a gap before it places
it. An AI client sends what it gets to the AI's provider.

The AI also gets our own guides, pictures, the level's own heights and the places of its models. It gets no mesh,
no texture and no game file. The kit file stays on the player's PC.

## Where the code goes

- **New files** hold the new code (one feature, one file: `docs/survivors.md`): the rule code and the kit reader,
  the checks, the editor commands, the `--mcp` mode.
- **The editor's own files** (`host/survivors_editor.c`, `host/survivors_bake.c`) need these changes. Another session
  is changing them now, so they are agreed with that session before anyone writes them:
  - functions the new files call: write a block of heights and paint; add, move and remove models with an owner;
    read heights and models; set the camera and take it back; panels off for a frame; a larger create budget for a
    command;
  - an undo step that holds tiles and models together, and the ground foliage;
  - the kept copies of edited tiles put back after a new search, and planes held for a tile that is not in memory;
  - the owner and "not solid" words in `actors.txt`, kept by Save and Load; a hand edit clears the owner;
  - the "AI link" switch;
  - the bake: the ground mesh from the edited heights; skip a "not solid" model.
- **`host/control.c`** (a shared file: lines added only): the `editor` command, and the listener started and
  stopped by the switch. The reviewer found no stop function for the pipe there. `tests/control_test.c` gets the
  fake callback.
- **`host/hos_main.c`** (a shared file: lines added only): the `--mcp` mode, taken before the one-game lock.
- **The build** (`nx2/`): the scan step.

## Not verified, to find out first

- Load in the game, and the editor's tools in play: `docs/level-editor.md` lists sculpt, paint, models and Load as
  not yet tried.
- How many frames a picture needs after the camera moves, before the ground and the models are drawn in full.
- Which of the box's 9 tiles are in memory under the code's own `terrain_center = 2`. This PC's settings file says 3.
- Whether the pipe's `shot` shows the editor's panels. The pictures want them out.
- Which compass way the Survivors camera faces at a level's start (`docs/survivors-deathmountain.md` lists it as not
  verified). The pictures use the level's own start facing.
- How a wall made at run time is lit. The offline pipeline copies light entries; the editor makes models with a
  create call.
- Whether each wall model of the kit is among the shapes the bake can read (`editor_thumbs\shapes.bin`).
- Whether the new scan can read the shape of each of the 52 models the ready-made file lacks.
- How many models a full level needs at the scan's spacing. The editor holds 4096 a level (`ED_ACTORS`). If a
  level needs more, that number is raised.
- How well an AI finds placement faults from pictures. Test: put known faults in a level (a floating rock, a gap in
  a row of walls, a rock on the path), give the AI the pictures, count the faults it finds.
- How the editor's own per-PC data reach a player. The kit's scan goes into the build; the templates, the
  catalogue, the pictures and the collision inputs are made by `triforce-tools` scripts today.

## Order of work (each step ends in something the user can see)

1. The scan as a build step, the leave-out list, `kit.json` for Death Mountain Trail, the two guides.
2. The `editor` command on the pipe, the editor's functions, and `status`, `read`, `look`.
3. The `--mcp` mode. From here an AI client can look at an open level.
4. `layout`: the ground and paint live, then the checks, then the walls.
5. `dress`.
6. `models`, `ground`, `undo`.
7. Ground collision at Play it.
8. The speed test and the fault-finding test.

## Left to the builder

- The exact JSON of each command and of the layout.
- How the pipeline's Python rules (`make_handmade.py` `heights`, `dress_rules.py`) are written again in C.
- The margin round a changed feature.
- Tests: the rule code and the checks run without the game, on a height table and a kit. The `--mcp` mode is
  tested against a fake pipe. The game test is the user's.
