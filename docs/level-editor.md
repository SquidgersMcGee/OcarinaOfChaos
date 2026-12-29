# Survivors level editor (design, 2026-12-16)

An editor inside the running game: sculpt and paint the ground, place the game's own models, save, and export to a
stage the level pipeline (`docs/level-pipeline.md`) loads. What it rests on was tested in the game first (wiki
`notes/ghidra/level-editor.md`).

## What was proved before any code

| Piece | Result | Run |
|---|---|---|
| Live heights | a tile's height plane written in guest memory and marked (`hos_mark_written`) shows in 0.5 s; restores exactly | `editor_research\poke3` |
| Live paint | the ids plane (heights + 0x66000) and weights (+0xcc000) the same; ids 46, 34 show their textures | `paint_46`, `paint_34` |
| Where tiles are | each loaded tile's planes sit in the guest heap byte for byte as in its `.hght`/`.mate`; same addresses run to run | `find_tiles.py` |
| Bad ids | 170 and 174 draw white in our stages: a paint check shows such ids at once | `swap170`, `v09_gorge_swap` |
| Collision | does not follow the drawn heights: Link stood inside a raised bump | `poke3` |

## How it works (as built)

- **Opened** only from Level Select: Level Editor, then New, Load / Edit or Import. From the level's first frame until
  Play it, `survivors_editor_editing()` is true: no waves, test spawns, chests, gates or chase, no Survivors HUD or game
  HUD, Link held (`!hold 1`) but not hidden, enemies near him removed each
  second. The editor's panels and camera come once the tiles are found (`open_editor`). **Play it** closes it
  (`close_editor`): the edits are saved, Link let go, the waves back. There is no hotkey to open it in a normal level.
- **Finding the tiles** (`find_tiles`): read the level's `.tscb` (`TerrainArc/<Map>.tscb`) for every tile's name, place
  and size, then each tile's `.hght` from the files served now (the level layer first, `romfs_path`), keeping its first
  64 KB and its first 8 bytes as its key (the per-tile mark makes each key unique). Then every GPU pool
  (`hos_gpu_pools`) page by page: a page whose first 8 bytes are a key and whose 64 KB match is that tile's height
  plane; the ids plane is at +0x66000 and the weights at +0xcc000 (each plane 417792 bytes, 260 x 260 block-linear).
  About 0.4 s over ~2700 pools; up to 1024 tiles (`ED_TILES`).
- **When it searches**: 2 s after play starts, then every 2 s until a search finds no more than the one before (or
  20 s). After that, whenever the game serves a tile's `.hght` from the level layer (`mods.c` calls
  `survivors_editor_tile_served`), a second later: the game streams tiles in as the camera moves, so tiles near the
  camera arrive late. Every 2 s each tile's key is read back; a tile gone from its place is searched for again. A
  search keeps the edited tiles' copies (`tile_keep`) and writes them back into the new places; tiles found for the
  first time get their saved `.planes` (`planes_put(1)`).
- **Aim point** (`aim_at`): a ray from the camera through the pointer (or the screen's middle with a pad), using the
  game's view matrix as `survivors_editor_view` reads it each frame, marched over the heights the editor holds.
- **The brush in the world** (2026-12-16): a ring the renderer draws on the ground, not a game actor. The editor sends
  the aim point, the radius and the hardness with its panels (`MkwVkEditor` `brush_at`, `brush_radius`,
  `brush_hardness`); `vk_editor.h` hands them to `aa_brush` (`vk_aa.cpp`), and `survivors_portal.comp` (`brush`) lights
  every pixel whose world x, z (from the scene's depth) is inside the radius of the aim point: the outer line is at the
  radius, a second line at hardness x radius, the fill follows the brush's strength. Nothing is made, moved or sized
  in the game. Ways that failed before, with the boss portal's actor (`Obj_WarpPoint_A_01`): its bones written each
  frame (the ring is an effect on the actor, it stayed put and kept its size), its position and move-next place
  written, made again at each step (it faded out and in and lagged: user).
- **Moved models**: the Place preview and Select's move drags are moved by their bones (`slot_move`). A Turn or Size
  drag makes the model again once, at the release (the widget shows the change while dragged): a model's turn has no
  known field to write live, and making it again every 0.25 s faded and jumped (user). After each bone write the
  model is marked as the game marks a model whose bone matrices it wrote (`model+0x12 |= 0x280`, `main+0x142aa0`), so
  the game makes its bounding sphere again from the bones (`main+0x7bb80`, `main+0x88400`;
  `sv_model_bones_written`). Before (2026-12-18, user): the sphere stayed where the model was made, and a model moved
  away from there was not drawn when the camera came near it.
- **Terrain tools** (after Unity's Terrain tools): **Raise/Lower** (Shift lowers), **Set Height** (Shift + click takes
  the height under the pointer, a click sets ground towards it; with none taken, the height where the stroke starts),
  **Smooth**, **Paint** (an airbrush: the ground id's share of each texel rises as the button is held, at the Flow's
  rate, up to the brush's falloff there and no higher, so the edge stays a mix however long it is held; the ids and
  weights as the game's own tiles blend them: weights summing to 255, largest
  first, unused slots id 127 weight 0, at most 4 ids; `texel_mix`. Hardness 100 % paints whole texels, past half the
  falloff; only tiles that hold paint). The soft brushes' edge (Paint, the Foliage tool's ground foliage) is pushed in
  and out by value noise of 3 m and 1 m (`soft_edge`), so it is not a clean circle. A stroke writes every
  tile that holds the texel (tiles overlap by 2 texels; all levels of detail), then marks the pages written
  (`HOS_WRITTEN`). Texels (0, 0) and (0, 1) are never edited: they hold the tile's mark. Undo: 24 strokes.
- **What a stroke changes**: points of one height grid, not tiles. The game's terrain is a height per texel; a tile is
  a 256-texel square of it (62.5 m tiles: a texel every 0.24 m; 125 m: 0.49 m; 250 m: 0.98 m; 500 m and 1000 m: the
  far views). Neighbouring tiles share their edge texels and the brush writes every tile that holds a point, so the
  ground never tears: a raised point pulls the triangles round it up into a slope, as steep as one texel to the next
  allows (near vertical: Lost Woods' stretched walls are this). Heights only: no overhangs or caves.
- **Brush shape**: full strength out to `hardness` x radius, then a cosine down to 0 at the radius. Hardness 0
  (default) is all falloff, a round hill; 100 % is a hard edge, a cliff one texel wide. Raise/Lower at hardness 100 %
  pushes up a column; Set Height at 100 % cuts flat terraces with sheer sides; Smooth softens any edge afterwards.
  Strength is metres a second at full strength (0.25 to 60).
- **Height limits**: each tile has a height range in the `.tscb` (lowest, highest); the game does not draw a tile
  outside it. The brush keeps every point inside its tile's range: the templates give -100 m to +300 m from the floor
  (`make_flat_zone.py` `DOWN`, `UP`). Higher needs `UP` raised and `widen` run again.
- **Far tiles**: after each Raise, Lower, Set Height or Smooth step, every coarser tile's texels in the brush's box
  take the finest live tile's height there (`coarse_follow`), so all levels of detail hold one ground.
- **The drawn ground** (2026-12-18, from `RX_VK_UB_LOG=c47fca91e9571382,de97d1daff5eb7a7` and a log of the terrain
  draws' indices and vertices): the game draws 62.5 m patches on one world grid; texel 2 is a tile's corner, the
  vertex reads the texel centre, height = value x 800. The near program `de97d1daff5eb7a7` draws a 32 x 32 strip a
  patch (a corner every 1.95 m, every second texel on 250 m tiles; `c47fca91e9571382` draws 8 x 8), each square split
  from its (x low, z high) to its (x high, z low) corner. `ground_at` follows those triangles (`fol_cell.h`
  `FOL_DRAWN_STEP`, `fol_drawn_tri`): with the 1 m texels read bilinearly, stones floated 0.2 to 1.3 m on round hills
  and sat right on flat ground. **verified** (user: "rocks are not floating"). The save adds a `DRWN` block to
  `foliage.bin`, the ground at those corners, which the bake reads first.
- **Models**: a list of the game's model actors (search by text), placed at the aim point, snapped to the ground or
  lifted (Page Up / Down). A short right click over the game with no look (under 0.4 s) clears the model picked.
  Select: click near one; a widget on it, as Unity's (below), dragged (made again every
  0.25 s and on release: a model cannot move live). Ctrl + D duplicates beside it.
- **Picking a model** (`act_hit`, `pick_actor`): the pointer's line goes into each model's own metres (all three of
  its turns, `rec_turn`, and its size), then walks cell by cell through the model's grid from
  `editor_thumbs\pick_cells.bin` (make_catalog.py: cells of about 0.5 m, at most 48 a side, set where the model's
  triangles pass). A model with no fine grid uses the catalogue's 4 x 4 x 4 cells. The first filled cell is the hit. A
  model whose filled cell holds the camera counts only after the line leaves it. The nearest hit wins, each hit pushed
  back half a cell. A hit beyond the ground (`aim_at`) does not count. A model the editor did not make (a record, no
  actor) cannot glow: the pointer draws its box in gold lines instead (`act_outline`).
  - Why (2026-12-19): the 4 x 4 x 4 cells were filled on average 50 of 64 on the Trail copy, for every size of model
    (a triangle's box filled each cell it reached). So each model was picked as an almost solid box, and a big model's
    box took the clicks on the small models inside it. Before that the box was also turned by the yaw alone (1361 of
    1524 boxed models on the Trail are tilted more than 3 degrees).
  - Tested (2026-12-19, `deathmountain_fixed`, camera 40 m over (-1.8, -123.3)): 25 points picked 11 different models,
    and nothing on open ground. Removing the picked model, at 8 points: 41 to 91 % of the pixels round the point changed
    at 5; 19 % at 1 behind the steam, where the picture shows the wall behind it gone; 10 % at 1 in a dark gap, not
    clear. Not right: a small flat stone (Base_A_12) under the grass is picked where only grass shows.
  - The bridge's `editor` op `pick` (a test's tool, not in the MCP server): `{"at": [x, y]}`, 0..1 of the window from
    its top left, answers the index, name, place and size that Select takes there (`index` -1: none). `{"eye": [x, y,
    z], "target": [x, y, z]}` puts the editor's camera there.
- **The Select widget** (2026-12-16; `wg_*` in `survivors_editor.c`, drawn as panel items of kinds 4 line and 5 dot by
  `vk_editor.h`): laid out each frame in screen space on the chosen model, its size 13 % of the distance to the eye.
  Move (W): three arrows, x red, up green, z blue, and a white centre dot. The x or z arrow moves the model along that
  axis only (by the aim point's change; on the ground if Snap), the up arrow lifts it (turns Snap off), the centre dot
  or the model itself moves it freely on the ground (Free: its height over the ground kept). Turn (E): a ring on the
  ground, dragged round. Size (R): a handle up, dragged up grows, down shrinks. A handle under the pointer goes gold.
  The panel's part for Select: the model's name, one line of place, turn and size, then Move / Turn / Size and
  Snap / Duplicate / Delete (no longer the four mode buttons, a Snap row and two rows of text over each other), then
  Group (G) / Ungroup (Ctrl+G). Made with the props' own calls (`survivors_create_rotated`, `survivors_actor_remove`).
- **Many models chosen and groups** (2026-12-18; `chosen`, `group` in `EdActor`): Shift + click adds a model to the
  choice or takes it out (B held + ZR on a pad); a click on empty ground chooses none. Each chosen model has a gold dot.
  The widget is on the last one clicked (`sel`). A drag moves, turns or sizes all chosen models: the others move with
  it, turn round it and size from it (`members_follow`), as one body: only the model with the widget follows the
  ground (Snap); the others keep their height to it (each put on its own ground, stacked rocks fell flat: 2026-12-18). A click on a chosen
  model among others drags them all; without a drag, it alone is chosen at the release. Delete and Duplicate (Ctrl + D)
  take all chosen models; the copies of a group are a new group.
  G (when it is let go) or Group puts the chosen models in a new group: 2 or more; a model in another group changes
  group. Ctrl + G or Ungroup takes the chosen models out of their groups. A group of 1 model left is no group. G held +
  click chooses the clicked model's whole group (G then makes no group at its release). Both are undone by Ctrl + Z.
  In Select's picture window a group is one picture ("+ Group 3: 5", a blue edge): a click shows its models after it
  ("-") or hides them, and chooses them all; a click on one of its models (blue edge) chooses that model alone.
  Live moves by the bones are at most `MV_SLOTS` (32) models at a time; the rest are made again at the release.
- **The camera** (`survivors_editor_camera`, called from `hos_oot_free_view` in `hos_main.c` in place of the debug
  free camera's `oot_build_free_view` while the editor is on): eye, yaw and pitch of its own, started from the game's
  view (eye and target doubles at view + 96 and + 120) when the editor opens; writes the view matrix's three rows
  (axis, -dot(axis, eye)) at view + 8. All input is read in the editor's tick (`camera_tick`).
- **Input**: `hos_sv_editor_pad` (`nn_hid.c`, the pad's thread) takes everything from the game while the editor is
  on: no buttons, no sticks. It keeps the gamepads' own buttons (from `pad_raw_now` through `pad_default`, not the
  merged word: the keyboard and mouse make pad presses too, the left mouse button is Y) and their sticks (a stick the
  keys make is left out: W A S D is the left stick, the arrows and I J K L the right). The keys and mouse are read
  with `GetAsyncKeyState`, only while the game's window is in front.
- **Ground for the game** (`survivors_editor_ground`): in a custom level, `survivors_ground_at` (enemies, pots, props)
  reads the tiles' heights as edited. Collision does not follow: Link walks the template's flat collision until an
  export (not written yet).
- **Spawn point** (2026-12-18, Level options): **Set Spawn Point** makes Link follow the aim point (`hos_oot_link_to`,
  the crawl's "!pos" with no log line; the editor's "!hold 1" keeps him there), a small ring under him; a click sets
  it, Esc or another tool puts him back. **Template's start** clears it. Saved in `edits\level_options.ini` as
  `spawn=x y z` (shared in the `.svlevel`). When the level's tiles are found (edit and play), Link is put there once.
  A played level with a spawn point keeps the editor's black "Loading level..." cover up until Link is within 1.5 m
  of it (0.3 s after the put at least; 30 s at most). The pause menu's Restart and the end screen's Retry tell the
  editor (`survivors_editor_restarted`), so the edits, models and spawn point come back after their load too.
  Seen working in the game (user, 2026-12-18): the spawn point itself. The cover and Restart: not seen yet.
- **Save** (Ctrl + S, Save, Play it, Share): `<level>\edits\actors.txt` (one line a model: name x y z rx ry rz scale,
  then `painted` for one the Foliage tool put, then `g<group>` for one in a group; the bake reads the first 8 only)
  and `<level>\edits\<tile>.planes` for each edited tile (`PLNS` head, then the planes as in memory). Load puts them
  back (the mark kept from the file).

## Screens and level files

- **Level Select** gets two buttons under the levels' cards, between the character box and the prompts (`draw_survivors_levels`, `gpu/vk/vk_menu.cpp`; picks 6 and 7):
  - **Custom Level**: a list of the levels in `Hyrule Survivors\levels\` (name, zone, author); picking one plays it
    as a normal run (no editor): the zone's own wave table, difficulty and character as for the built-in levels.
  - **Level Editor**: a screen with **Load / Edit**, **New** and **Import**.
- **Import**: lists the `.svlevel` files in `Hyrule Survivors\levels_inbox\`; picking one makes `levels\<name>\` from it
  (see Sharing), then Load / Edit shows with it in the list.
- **How a custom level loads** (`host/survivors_custom.c`): the menu asks the host (`MkwVkHost.survivors_custom`, ops
  `HOS_CUSTOM_*`), which keeps the level as the next start's and answers with its zone; the menu then asks for that zone
  as for any level. `survivors_level_start` calls `survivors_custom_start`: within a minute, on that zone, the
  level's files go over the zone's (`hos_mods_level_layer` in `mods.c`: the template's romfs, then the level's own;
  any other start takes them away) and the editor is told the folder (edit: the panels open once the tiles are found;
  play: the edits go in, no panels). Edit and New start on Normal with the character chosen; Custom Level goes through
  the difficulty screen (every difficulty open, the zone's waves).
- **In the level**: the editor searches for the tiles as in *How it works*. While a custom level's tiles are found, `survivors_ground_at` (enemies, pots, props) reads the tiles' own
  heights, the edits too (`survivors_editor_ground`). The panel's **Play it** shuts the editor (the edits saved) and
  the level plays on, waves and all; **Share** writes the `.svlevel`.
- **New**: a list of zones (all six levels in `gpu/vk/survivors_select.h`); picking one asks for nothing more: it makes
  `Hyrule Survivors\levels\<zone>_<n>\` from that zone's flat template and loads it with the editor open.
- **Load / Edit**: a list of the folders in `Hyrule Survivors\levels\` (name, zone, last saved); picking one loads it
  with the editor open. Each row has a pencil at its right (a click, or Right then Enter): the name is typed on the
  keyboard, Enter saves it as `level.ini`'s `name=` (`HOS_CUSTOM_RENAME`), Esc leaves it. The editor's Level options has
  the same pencil beside the name, above the map line. Beside the pencil a bin (a click, Right twice then Enter, or the
  Delete key) asks first; a second Confirm moves the folder to `Hyrule Survivors\levels_deleted\` (`HOS_CUSTOM_DELETE`),
  from where it can be moved back. The level loaded now is not deleted.
- **A level folder**: `level.ini` (zone, map, scene, start point, made, saved), `romfs\` (the files served over the
  game's while it plays: tiles, collision, Banc), and `edits\` (the editor's save: `actors.txt`, one line a model:
  name x y z rx ry rz scale; `<tile>.planes`: a tile's heights, ids and weights as in memory). Loading serves `romfs`
  (`host/mods.c`, the same table the Survivors map sets use, swapped at the load), then after the zone is in, puts
  each `.planes` back into its tile and makes the models.
- **Flat templates**: `Hyrule Survivors\editor_templates\<zone>\` (`romfs`, `template.ini`, the flat ground table),
  made once per zone by `triforce-tools\survivors_tiles\editor\make_flat_zone.py <zone>`: make_climb_stage.py's steps
  with the zone's map, one height (the save's start less 0.5 m) and one ground id (the zone's most used, never
  127/170/174), the Banc stripped to StartPos, flat collision. Made from the game's files, so they stay on this PC.
  Every Survivors level has one, on the map its level plays on (Zora's Domain on `ZoraRiver`, the Well on
  `Graveyard_01`, as the survivors-tiletest mod has them); Death Mountain: 341 tiles at 90.0 m, id 42, 2058 files.
- **Each tile's mark**: flat tiles would be the same bytes, and the editor finds a tile in memory by its first 8 bytes,
  so the template raises texels (0, 0) and (0, 1) of tile k (outside what is drawn) by (k % 64 + 1) and (k / 64 + 1)
  fifths of a millimetre. The brush never edits those two texels, and a loaded `.planes` keeps the file's mark.
- **Export** (`export_edits.py <level folder>`) rebuilds the level's `romfs` from its `edits`: tiles at every size and
  collision from the edited heights, the models into the Banc with light entries. Until then the edited ground is
  drawn but walked as the template's flat collision.

## Sharing levels

The rule (CONTRIBUTING.md): no game files, or anything made from them, leave a PC. So a shared level carries only
what its maker made, and each player's game rebuilds the rest from their own game files.

- **What is shared: one file, `<name>.svlevel`.** A small header (magic, format version, the zone id, the map name,
  the game build it was made on, name, author, description, a made/saved date, a content hash as its id), then the
  maker's data only: per edited tile, the heights as metres and the ground ids and weights (zstd-compressed, our own
  numbers, not the tile files); the models as name, place, turn and scale (names of the game's own models, no model
  data); the start point. An optional picture: a shot the maker takes in the editor.
- **Version 1, as built (2026-12-16, `host/survivors_custom.c`)**: `SVLEVEL1`, u32 version 1, u32 file count, then each
  file as a 64-byte name, a u64 size and its bytes: `level.ini` (name, zone, author) and the `edits\` files as they are
  (`actors.txt`, the edited tiles' `.planes`, uncompressed: the host has no zstd encoder). Import takes only those names
  (`level.ini`, `actors.txt`, `*.planes`, letters, digits, `_ - .`), files up to 64 MB, a zone this game has, and writes
  its own `level.ini` (the map is ours, never the file's). The fuller header above comes later.
- **What is not shared:** the level's `romfs` (tiles, collision, Banc, light entries, bake files: built from the
  game's files), the template, any game file.
- **So the editor's save is already split this way**: `edits\` (shareable, the maker's data) and `romfs\` (local,
  rebuilt). Export writes the `.svlevel` from `edits\` alone.
- **Import**: a file in `Hyrule Survivors\levels_inbox\` (or opened with the game) shows in Load / Edit under
  "Shared"; picking it makes `levels\<name>\` from this PC's own flat template of that zone, applies the edits, and
  rebuilds `romfs`.
- **Therefore every PC must be able to build a template and rebuild a level from edits without our Python tools.**
  Two ways, to decide before the sharing step:
  1. the game's build makes the flat templates from the player's own dump (like the rest of the build), and the
     rebuild (tiles at every size, collision, Banc with light entries) is ported to the host in C; or
  2. live collision is found (the physics heightfield), so edited heights work in play without a rebuild, and only
     the tiles are rewritten (a host job: the tile format is known, `host/survivors_editor.c` reads it already).
  Until then sharing works between PCs that have this pipeline (the tools folder), and not for players at large.
- **Checks on import** (a shared file is untrusted input): magic and version; zone known; sizes and counts bounded
  before reading (tiles at most the map's, models at most 4096, names from the local actor list only, unknown ones
  dropped and listed); the level's folder name made from safe characters only; never a path from the file; a game
  build other than this one warns but loads (tile grids are the map's, checked against its tscb).
- **Compression** needs zstd's encoder in the host (only its decoder is built now: `nx2/build.py`
  `HOST_ZSTD_SOURCES`), or the edits stored as plain deltas (small: untouched tiles are left out).

## Collision and the Foliage tool (2026-12-16; the writers proven in play off the editor, the editor's code compiled, not built)

**Which models are offered.** `catalog.tsv`'s `collision` column (make_catalog.py, from each pack's file names):

| Class | Models | In the lists | Solid |
|---|---|---|---|
| `body`: the pack has a `RigidBodyEntityParam` (Obj_ props, trees, some Land_ pieces) | 1080 | Place, Foliage | at once, as made |
| `shape`: a `ControllerSetParam` and shapes but no body (most Land_ scenery) | 4315 | Place, Foliage | from the next load: its shapes are baked into the level's collision tiles (below). 183 of them have a convex hull, a cone or a mesh type 0x20 the bake does not read yet: they place, but are not solid |
| `none`: nothing solid | 637 | plants and rocks (188: ivy, vines, pebbles, flowers) in Foliage only; the rest (effects, backgrounds, far models) nowhere | never |

Why the split: a Land_ prop made at run time is only its model; the game bakes Land_ shapes into the map's
`Phive\StaticCompoundBody\<Map>\*.bphsc` when the map is built, and reads that at the load (`docs/survivors.md`,
"a Land_ prop made at run time is only its model"). A custom level's load already puts its own `romfs` over the
template's (survivors_custom.c `hos_mods_level_layer`), collision and foliage files included, so files a save writes
there are what the next load reads.

**Foliage tool** (the seventh tool):
- The panel has no model list (2026-12-17): the tool paints the ground foliage alone. Shift + click (or B) still takes
  away models painted by the tool before (`painted` in `actors.txt`); placed ones stay.
- Ground foliage: Grass, Moss, Stones, Undergrowth switches and a Density (0 .. 100 %): painted into 2 m cells over the level's
  tiles, kept in the level folder as `foliage.bin` (FOLG 2: w, h, corner x z, cell, one byte a cell per kind, then the
  ground's height at each cell corner by a painted cell; FOLG 1, from before, loads but has no heights: save again).
  Seen as you paint (live grass, below): the level's grass files are written at its load as a reserve over the whole
  square and the brush writes into the game's copy of them. The panel says "Ground foliage (shows as you paint)", or in
  red "shows after Play it: not found yet" while the files are not found. Undo (2026-12-17): a Foliage stroke is one undo step holding the
  4 layers as they were (`fol_snap`, with the models when the set or Shift is in use: `models_fol_step`); undo and redo
  put them back and lay again only the cells in the square that changed. Not tested in the game.
- **Live grass** (2026-12-16; `fol_live_*` in `survivors_editor.c`): once the level's tiles are found, each kind's
  file is read from `<level>\romfs` and looked for in the GPU pools (16-byte steps; its head, then its counts, which
  tell the kinds apart), up to 6 tries 5 s apart, in play as in edit. Once found, every cell is written from
  `foliage.bin` (`fol_live_all(0)`): a restart (Play it) does not read the grass files again (2026-12-17 log: no `flnt`
  load after Play it), so the grass painted before it did not show in play. A Foliage brush step sets the 4 m cells under it from `fol_grid`:
  each place on or off by the bake's rule, the places of those on put on the ground as it is now (`ground_at`), the
  rows written first, then the cells' y bytes, with `HOS_WRITTEN`. A terrain step (Raise/Lower, Set Height, Smooth)
  lifts the grass that is on under it; undo and redo lift all of it. Logs: `live grass <Kind>: N listings (W x H
  cells, L layers, M places each): C copies in the pools`, `live grass: K kinds found (ms)`. The ground foliage brush
  has the falloff and uneven edge too (painting only adds up to Density, Shift takes away by the falloff). Density
  thins every kind place by place: a place shows where the density / 255 at its own spot (`fol_place_spot`, the 2 m
  layer read between the cells' middles, `fol_grid_at`) is over its draw, 0.02 .. 1 by a hash of its cell and its index
  (`fol_place_draw`, the same in the bake), so 50 % shows about half the places and the brush's falloff thins its edge.
  Until 2026-12-17 a place read its 4 m cell's mean, so a small brush lit whole 4 m cells (user: "10 % painted a big
  square"); bake test since: a 10 % dab in one 2 m cell gives 3 stones, all in x 12.2 .. 13.8 of the cell's 12 .. 14.
  Look bytes for a place on come from `FolLive.tails` (512 a kind, read at the find).
- Sizes (2026-12-17): each kind switched on has "<kind> size min" and "max" rows (`fol_size`, %; kept at the end of
  `foliage.bin` as `FSZ2` and u16 lo, hi a kind; `fol_cell.h` `fol_size_byte`), set per place by a hash. From the
  game's draw programs (SPIR-V, read): Stone size = lerp(c5[116], c5[117], byte 4 / 255); Undergrowth scale = its type
  row's min .. max by byte 4; Turf blade height = lerp(c3[80], c3[81]) by byte 4; Moss leaf scale byte 8 / 255 (0 is
  1.0). Every row starts at 100 / 100 and goes from 10 % (`FOL_SIZE_MIN`) in steps of 10 %. Stones and Grass go to
  500 %: the bake writes the kind's largest size x 5 (`FOL_STRETCH`; Stone head float 1, Death Mountain 0.145; Turf head
  float 3, 0.55) and byte 4 is set from that. Stones 500 %: bigger stones seen by the user (2026-12-17). That the Turf
  head floats 2 and 3 are c3[80] and c3[81] is **not tested**. Bake test: Grass 100 .. 500 % gave byte 4 31 .. 255,
  Stones 10 .. 500 % 0 .. 255. Undergrowth stays at 100 %: its range is each type's `ScaleMin` .. `ScaleMax`
  (ResShootLeafUndergrowth, 74 files, most 0.4 .. 1.1; that these are the row's bytes is **not tested**), and the bake
  does not know a place's type.
  Sizes per stroke (2026-12-18): each 2 m cell keeps the size range it was painted with (`fol_szg`, 10 % steps; saved
  as 'FSZC' after 'DRWN' in foliage.bin; `fol_cell.h fol_paint_size`). A slider change acts on the next stroke only. A
  place in an unpainted cell at a brush edge takes the most painted neighbour's sizes: the density is read between
  cell middles, so it spreads one cell past the stroke, and without this rule about 1/3 of a patch's stones took the
  slider's size (bake test, byte 45). A level saved before this gets its saved range in every painted cell. Undo holds
  the sizes with the thickness. Bake test: two stone patches at 10 % and 500 % in one file gave byte 4 0 and 255.
  **verified** in the game (user, 2026-12-18: "stones stay the same size" after the sliders moved).
  Moss goes to 500 % of the Survivors tuft (2026-12-17): `vk_shader.cpp survivors_moss_leaves` scales the leaf constants
  x15 (was x3) and sets the leaf scale for byte 8 = 0 to 0.2 (was 1.0), so a tuft with byte 8 = 0 keeps the x3 size and
  byte 8 b gives 15 b / 255 (51: 100 %, 255: 500 %). Offline: both moss mesh stages pass spirv-val; spirv-cross shows the
  0.2 default and the x15 leaves. **verified** in the game on Death Mountain (user, 2026-12-17: "moss looks great").
  The patch only touches the Survivors moss programs, which are not kept in the disk shader cache.
  Open: Density above 100 % and a "very dense" choice are not done (the GPU listing caps set the most places a cell).
  Undergrowth above 100 % is not done; one way is to raise `ScaleMax` in the ResShootLeafUndergrowth files.
- Moss where the scene has no switch (2026-12-17): `prep_collision.py` adds each missing `IsEnable<Kind>` (False) to the
  ResFoliageScene it keeps in the fprep, and the look bytes come from Lost Woods. Death Mountain's fprep remade so: bake
  test writes the Moss file and the scene with `IsEnableMoss` True. **verified**: the user painted moss on Death
  Mountain (2026-12-17).
- No foliage on steep ground (2026-12-18): a place whose ground rises more than 75 degrees (over 1 m each way) is left
  off, for every kind (`fol_cell.h fol_steep`, `FOL_STEEP`). Why: grass on a near-wall bank cast long shadows down it
  (user screenshot). Bake test, stones: a 56 degree slope keeps all 3439; a 79 degree slope keeps 84 of about 3400.
  In the game: **not tested**.
- Grass stands near upright on slopes (2026-12-18): a place's tilt follows the ground's normal only up to 20 degrees
  from straight up (`fol_cell.h FOL_LEAN`); the nearest tilt byte is about 22.6 degrees. Why: on a bank under 75
  degrees, blades square to the ground cast long dark streaks down it when the sun came over the top (user
  screenshots). Offline check (the cell laid on ramps of 0 to 70 degrees): byte 17, 22.6 degrees, from 20 degrees up.
  In the game (user, 2026-12-18): the streaks stayed, so the lean was not their cause; the look is kept.
- Dark streaks under painted grass on a steep slope (2026-12-18, not fixed): bare ground there has none, and the
  scene's `TurfShadowAlpha` 0.5 makes them faint (with every grass shadow in the level). Ruled out (user tests): the
  blades' lean, and the length of the blades' shadows in the sun's shadow map (each blade's shadow there cut to 1 cm:
  the streaks stayed).
- Models: the cap is 4096 (was 512); at most 12 are made a frame, so a stroke or a level's load does not stall.

### The level's models in its own Banc file (2026-12-19; written and compiled, not yet run in the game)

The game loads a map's models from its Banc file. Real maps hold 1500 to 6000 models this way. Models that the editor
makes while the game runs are capped at `ED_LIVE` (800), because about 1300 of them locked the game
(wiki `survivors-ai-level-builder.md`). So each custom level now keeps its models in its own Banc file:

- **At the load** (`survivors_custom.c level_banc`, called from `level_bake`, at the level's start and at Play it):
  `host/survivors_banc.c survivors_banc_build` reads the template's `romfs\Banc\<Area>\*_Dynamic.bcett.byml.zs`, adds
  one entry for each line of `edits\actors.txt`, and writes the result to the level's own
  `romfs\Banc\<Area>\` (zstd, stored blocks). A copy of the `actors.txt` it was built from goes to
  `<level>\banc_built.txt`. If no model is written, the level has no Banc of its own and no `banc_built.txt`.
- **A new entry** has `Gyaml`, `Hash`, `SRTHash`, `Translate`, `Rotate`, `Scale` (only when not 1) and no `Phive`.
  `Hash` is the line's `h<hex>` word, or else a hash of the line. `Bakeable` is set only for lines with `bake`. A model
  with `bake` keeps a real map's light entry for that Hash; any other model has no light entry.
- **The editor** (`survivors_editor.c edits_load`): after the map loads, each `actors.txt` line that is also in
  `banc_built.txt` (same name, place, turn and size) is marked `banc`. The editor does not make it.
- **Static models are records, not actors.** Most `Land_` models (1517 of 1533 on the real Trail) are drawn from the
  game's placement table, 0x100 a record (wiki `notes/ghidra/static-object-fade.md`). `recs_find` finds each Banc
  model's record 4 s after the load (about 0.2 s for 1517). Delete: the record's size goes to 0. Move or turn: the
  record is hidden and a live model is made at the new place (a place written into a record is not drawn). Undo
  back to the loaded place: the live model goes and the record is shown again. Each change asks
  `survivors_view_kick` (`survivors_scroll.c`): view point 6 goes to 3 cells off the map and back, so the game lists
  the records again within about 0.1 s. A hidden record's shadow stays drawn (seen in pictures).
- The other Banc models are actors: the editor looks for each by name within 1 m of its place, 32 models a frame,
  each model once a second. A found one is moved and deleted like a made one. A turn, a snap or an undo that changes
  it removes the Banc actor and makes a live one. The Load button keeps the Banc models that did not change.
- Banc models do not count toward `ED_LIVE`, and the load cover does not wait for them.
- `actors.txt` lines can end in `h<16 hex digits>` (the Banc Hash) and `bake`. Save writes them back.

### A copy of a real map: Load original (`make_real_level.py`)

`python -B triforce-tools\survivors_tiles\editor\make_real_level.py deathmountain [--level deathmountain_real]` writes
the zone's real map, once per PC, to `editor_templates\<zone>\original\` (`edits\` and `romfs\`, 481 MB for Death
Mountain), from this PC's game files. **Files made from the game: never Share a level made from it.**

- New Level lists each zone twice: the flat start, then "<zone>: Load original" (`HOS_CUSTOM_ORIGINAL`,
  `survivors_custom.c new_level`). Load original makes a new level folder, copies `original\edits\` into it (179 MB:
  the ground's `.planes` and `actors.txt`), and writes `original=1` in its `level.ini`. Without the original folder the
  menu says which script to run.
- A level with `original=1` is served in three layers (`level_layer`): the template's romfs, then
  `original\romfs` (shared by all such levels, never written), then the level's own romfs (its Banc, collision and
  grass, written at each load). So each level keeps its own models and ground, and the shared files are on disk once.
- The real map's own ground (2026-12-19): `original\romfs` holds the real `.hght` and `.mate` of the map's 52 real
  tiles (16 MB), so the game draws the real heights and paint itself at every load, in the editor and in play. Their
  `.planes` hold heights only (paint flag 0): the editor writes no paint over the game's until the player paints. The
  other 97 `.planes` (fine tiles inside the play area that the real map has no files for, made from a coarser real
  tile) keep their heights and paint over the flat template's files.
  - Why: before, the real tiles drew the flat template's `.mate` (one ground id, 42, on all 341 tiles), and the editor
    wrote the real paint into the live ids and weights textures. `paint_match` finds a tile's texture by its first
    4 KB of ids and of weights; all 341 flat ones are the same, so it took the one loaded nearest after the heights.
    In the editor that order held; in play and after Play it it did not (log: "apart", up to 1066 textures before),
    and the paint went to the wrong textures: the floor turned green.
  - 12 of the 52 real `.mate` start with the same 4 KB as another (1200000007, 120000000E and 130000000E among
    them). The script adds 1 to the 4th weight of texel (0, 0), outside the tile as the template's height marks, until
    each is different. Checked: 341 different height keys over the layers, 52 different paint keys.
- `--level NAME` also makes one such level, as Load original does.
- **Fixed models** (`actors.txt` word `fixed`): drawn and saved, never chosen, listed, moved or removed, by hand or by the
  AI (`read` and `request` leave them out; `models` `move` and `remove` refuse them). The script marks every model
  outside the zone's play-area outline (`EDITABLE` in the script) or over 80 m on a side as fixed: on the Trail the
  far ground, the outer walls, the summit cone, the upper mountain walls and the far effects (29 of 1575). The rest,
  the path's smaller pieces and the summit's own pieces, stay editable.
- What comes across (2026-12-19): the `Land_` models, less the hidden holes' parts (any name with `HidingHole`: the
  hole, its rim, its cover; the ground there is whole without them, seen in pictures), and the effects and water
  (`EftLoc_*`, `Obj_WaterPlaneCircle_*`, `DECOR` in the script) that have no `Presence` flag: 49 on the Trail (steam,
  smoke, fog, 1 water plane). The steam shows in the editor; a remove and undo of the effects hides and shows it.
  Not copied: 5 characters (`Npc_*`), enemies, animals and birds, signs, gossip stones, guide posts, chests, rupees,
  the heart piece, bomb flowers, breakable and liftable rocks, bean patches, the 2 cut-grass bushes, falling-rock
  managers, invisible walls, areas, event triggers, sounds and start points.
- Grass: the real map's `Turf`, `Stone` and `Undergrowth4` flnt files go into `edits\foliage.bin` (Grass, Stones,
  Undergrowth; the map has no Moss), on the editor's grid for this map (500 x 500 cells of 2 m from -500). A cell's
  density is its real instances / 64 x 255 (16 a m2 is 255: `FOL_MAX` in `survivors_bake.c`). The corner heights
  come from the real instances' heights; the editor's next save writes them again from the ground. Death Mountain
  Trail: 2725 grass cells, 3491 stone cells, 922 undergrowth cells; the load's bake turned on 3181 of 40960 listings.
  The Foliage tool paints over it as on any level. The map's `Forest` file is not copied (no editor kind).
- Ground: a `.planes` file for each template tile inside the play area (and every tile of 125 m or more): the real
  tile when it has the same name, else the nearest larger real tile, cut and stretched. The template's two mark texels
  stay. Its own `.tscb` has each tile's height range widened to the real heights. The real tiles' bake files
  (`.bake_ao`, `.bake_gi`) are copied. Checked from above: 149 tiles; against the real map the heights differ by
  0.38 m (median) and 5.9 m (99th percentile).
- Models: every `Land_` model of the real Static and Dynamic Banc that is not already in the template (1533 of 147
  kinds, 979 of them `Bakeable`), each with its real `Hash` and `bake`.
- Light: the base game's `Bake\Scene\<Scene>_*` and `Tex\RBake_Scene_<Scene>_*` files, so each real Hash gets its
  real light entry.
- Grass: not copied yet.

### Baking at the load: collision, grass and Play it

What the game reads only at a map's load (collision, ground foliage) is written then: `survivors_custom.c level_bake`,
each time a custom level's files are laid over the zone's (the level's start, and Play it), with
`host/survivors_bake.c`. So a level imported from a `.svlevel` (it carries `actors.txt` and `foliage.bin`, never a
file made from the game's) gets them too.

- **Once per PC**, after `make_catalog.py`: `python -I -B triforce-tools\survivors_tiles\editor\prep_collision.py`
  (about 3 min; `--zones`, `--no-shapes`, `--only`). It unpacks what the game needs zstd's dictionary and a Havok
  reader for, so the game needs neither: each template tile's ground mesh (`editor_templates\<zone>\collision\<Area>\
  <tile>.cbase`, 2.3 MB each), each `shape` model's own sections (`editor_thumbs\shapes.bin`, 4030 models, 70 MB), and
  each zone's foliage parts (`editor_templates\<zone>\foliage.fprep`). Formats in the script's head.
- **Collision**: for each template tile with placed `shape` models in its square, the tile's ground sections, then
  each model's sections turned (Rz Ry Rx), scaled and moved, vertices quantised again and their Aabb8 boxes made again
  from the moved faces; written as the tile's part file to `<level>\romfs\Phive\StaticCompoundBody\<Area>\`, which
  the level's layer puts over the template's tile. A tile with none loses an earlier bake. A model's square is the
  tile its centre stands in. Log: `survivors: custom: collision: N models baked into T tiles (S sections, D not taken) (ms)`.
- **Grass**: every kind the scene can switch on (Grass = Turf, Moss, Stones = Stone, Undergrowth = Undergrowth4)
  becomes `<level>\romfs\Foliage\Placement\Scene\<Area>\<Scene>.<Scene>.<Kind>.flnt.zs`, painted or not: a
  **reserve** over the level's square (the zone's ground table `survivors_ground_<map>.bin`: low .. low + period, 250 m;
  at most 64 x 64 cells of 4 m, 4096). Listings in a fixed order, cell row z, then x, then layer: Grass and Moss 4
  layers (16384 listings, the lists our programs raise to 16384), Stones and Undergrowth 1 (4096, the game's own
  list). Each listing holds 16 a m2 x 16 m2 / layers places (Grass and Moss 64, Stones and Undergrowth 256: a real listing's most; about 1 M a kind, as Kokiri Forest's own Moss file's 1.75 M) at random in its cell
  with a real instance's look bytes. The editor's live cells and the bake lay a cell the same way (`fol_cell.h`
  `fol_cell_lay`, 2026-12-18): each place's spot is seeded by its kind too (`fol_place_spot`), so the kinds do not
  share spots (before, a tuft grew out of every stone); each place on is sorted into the 4 m height band of its ground
  less 5 cm (a listing's cell byte y holds one band, its places' y 0 .. 3.98 m over it); the listings go one a band
  first, most places first, then to the bands with the most left; a place whose band has no listing with room tries
  up to 24 new spots in the painted area (`FOL_REROLLS`) and stays off if none fits. So places follow the ground on
  any slope: tested, every place within 1 cm of the ground; Turf and Moss (4 listings a cell) fill whole cells up to a
  slope of 2.5, Stone and Undergrowth (1) leave strips on steep ground. Byte 3 (the tilt, read from the SPIR-V:
  c = 1 - (2 b + 1) / 256, theta = pi / 2 - 0.8727 c - 0.6981 c^3, phi = b x 3.8832 rad) is the up direction nearest
  the ground's normal leaned back to 20 degrees from up at most (`fol_tilt_byte`, `FOL_LEAN`), for every kind but Moss
  (kept at 4, flat).
  A place off is a copy of its listing's first row. A listing with no place on: cell y byte 0 (500 m under the
  ground). After a terrain stroke and an undo, painted models go back on the ground (`painted_to_ground`). Sizes:
  12.6 MB a kind.
  Each kind written is switched on in the scene's `ResFoliageScene` (the templates turn every kind off). Death
  Mountain's scene has no Moss switch of its own (the fprep adds one, above); Colossus's child scene has no ResFoliageScene: no grass there.
  Log: `survivors: custom: foliage: K kinds, N of L listings on (P places), cells W x H from X Z`.
- Both are zstd frames of stored blocks (no dictionary, no encoder): the game reads them (proven in play).
- **Play it** (the panel's button in a custom level): saves, bakes and lays the level's files again (the layer's index
  is made only then: `survivors_custom_relayer`), then starts the level again as the pause menu's Restart does, to
  play; the editor waits for the restarted map's tiles before it puts the edits in. The editor opens again from Level
  Select (Load / Edit).
- Proven off the editor (2026-12-16, scripted runs on the flat Death Mountain template, no build): a ring of 10
  `Land_DeathMtTrail_Base_A_01` baked round Link's start stopped him 9 m out (19.8 m without); the C bake's tile is
  byte for byte the Python one (`bake_level_collision.py`) and stopped him at the same point; a painted 12 m disc of
  Turf and Stone showed as Death Mountain's dry grass round him. Tools: `triforce-tools\survivors_tiles\editor\
  bake_level_collision.py` (the Python bake, for checks), `walk_test.ps1` (Link walks; shots and log),
  `host/survivors_bake.c` built alone with `-DSURVIVORS_BAKE_MAIN` (`bake <base dir> <shapes.bin> <actors.txt> <romfs>`,
  `bake foliage <fprep> <foliage.bin> <romfs>`).

## Pictures

The panel shows pictures, not just names: each ground id's texture in Paint (square tiles, the id and its share in the
zone on a band at the foot), and each model's view in the Place and Select picture windows (no names: a picture's
name shows while the pointer is on it).

- Made once per PC from its own game files, never shared: `python -I -B triforce-tools\survivors_tiles\editor\make_thumbs.py`
  (`ground`, `models` or `all`; it keeps pictures already made, so a stopped run goes on). Into
  `Hyrule Survivors\editor_thumbs\`: `ground_<id>.png` and `<model>.png`, 96 x 96.
- Ground: `Tex/MaterialAlb.bntx.zs` is one texture of 90 layers (1365 x 1365, ASTC 8x8, 11 mips); a ground id is its
  layer, the same in every map (each `.tscb` material table entry k starts with k). 90 pictures in 7 s.
- Models, every placeable one has a picture of its own mesh (`make_thumbs.py all` does the steps in turn):
  1. Its plain shapes, by `asset_gallery.py`'s renderer (house_export.py's bfres reader), one view from 35 degrees
     round and 25 up: 5235 models.
  2. Its packed shapes (797 models, much big scenery, as `Land_Deku_Cliff_B_02`): `triforce-tools\survivors_tiles\packed_mesh.py`
     decodes them (the format: the wiki's `level-editor.md`, from NupExplorer's notes, MIT), the full detail level, in
     the material's colour texture and uv: 795 models.
  3. Only if both fail: its collision mesh in its texture, then a card in its kind's colour (kind, size, name). Left on
     cards: the 2 with no shape at all (`Obj_WarpPoint_A_01`, effects only; `Land_Market_Child_CubemapModel_A_01`).
  `make_thumbs.py models --again --only packed` draws the packed ones again. Pictures already made are kept.
- In the game: a picture item (`MkwVkEditItem` kind 3, the file's name in `text`, the folder in `MkwVkEditor.pic_dir`)
  is read and decoded on a thread of its own (`gpu/vk/vk_editor.h` `ed_pics`, stb_image), made a texture 4 a frame;
  past 320 the least lately drawn is let go. A missing picture leaves the plain box.

### The catalogue and Place's filters

`python -I -B triforce-tools\survivors_tiles\editor\make_catalog.py` writes `editor_thumbs\catalog.tsv` (a few
minutes): each Land_/Obj_ model's kind, size, the game areas whose maps place it, and whether it has a model.
It also writes `editor_thumbs\pick_cells.bin` (12.7 MB, 6030 grids): each model's surface on cells of about 0.5 m,
for Select's pick (packed models' triangles from packed_mesh.py too). Its bytes: "PCK1", a uint32 count, then each model:
its name's length (a byte), the name, its box (6 float32, as catalog.tsv's), its cells across x, y, z (3 bytes), then a
bit a cell (`x + nx * (y + ny * z)`, the low bit first), set where points sampled on its triangles fall.

- Of 6326: 5235 plain models, 795 packed (`state` packed, measured through packed_mesh.py), 2 with no shape, 294 with no
  model in their pack (logic, spawners: nothing to see). Those 294 leave the Place list.
- **Zone**: All, This zone (the map's area, its neighbours and its dungeon: Death Mountain is Trail, Crater, Goron City,
  Dodongo's Cavern, Fire Temple: 906 models), or any of the game's 33 areas. This zone is the default.
- **Kind**, from the name's words (make_catalog.py `KINDS`, the first match): Rocks, Cliffs & walls, Ramps & stairs,
  Paths & floors, Trees & plants, Ruins & pillars, Temple & castle, Buildings, Fences & gates, Water & lava, Graves &
  bones, Lights, Switches & devices, Props, Other (776). Words match at a word's start ('hut' is not in 'shutter').
- **Size**, the model's largest side: S under 2 m, M 2-10, L 10-40, XL over 40.
- Each filter button opens its choices over the pictures; a choice closes them. The search box applies too.

## Controls

After Unity's Scene view (the camera) and Terrain tools (the brush). The editor has a camera of its own
(`survivors_editor_camera`), started where the game's was when the editor opened.

| Action | Mouse and keyboard | Gamepad |
|---|---|---|
| Fly | hold right button: look; W A S D move, Q down, E up, Shift faster; wheel (while held) the speed | left stick, right stick look, L / R down / up |
| Pan / orbit / dolly | middle drag / Alt + left drag (round the point at the screen's middle) / Alt + right drag | |
| Zoom | wheel: towards the point under the pointer | |
| Frame | F: the model chosen (its size from the catalogue), else the point under the pointer; F again, the camera not moved: 2.5 times as far; a double click on a picture in Select's window | |
| Tool | 1 Raise/Lower, 2 Set Height, 3 Smooth, 4 Paint, 5 Place, 6 Select (or the panel) | Y cycles |
| Brush | left click, hold to paint | ZR (hold) at the screen's middle |
| Lower / take height | Shift + click (Raise/Lower lowers; Set Height takes the height under the pointer) | B held + ZR |
| Brush size / strength | [ ] / - =, or Ctrl + wheel / Ctrl + Shift + wheel, or the panel's sliders | d-pad left/right, up/down |
| Brush hardness | , and . (10 % steps), or the panel's slider | |
| The panel | hover the rail on the left; Pin keeps the settings open | A: the panel has the pad; d-pad moves, A presses, left/right move a slider, B gives the pad back |
| Pictures (Place, Select) | wheel scrolls; Ctrl + wheel or the Pictures slider sizes them; drag the title to move the window, its corner to size it | in the panel: d-pad past the last row scrolls |
| Model modes | W move, E turn, R size (Q: choose only); drag the widget's handles, or the model to move it | ZL + d-pad left/right turns |
| Choose many, groups | Shift + click adds or takes out; G groups the choice; Ctrl + G ungroups it; G held + click chooses a group | B held + ZR adds |
| Model lift (snap off) | Page Up / Page Down | |
| Delete / duplicate / deselect | Delete / Ctrl + D / Esc | X |
| Undo / redo | Ctrl + Z / Ctrl + Y or Ctrl + Shift + Z | minus / plus |
| Save | Ctrl + S (and Play it saves) | |

W A S D Q E switch modes only while the right button is up; held, they fly. A drag that starts over the game keeps
painting over the panel; one that starts on the panel is the panel's.

## Panels (drawn by the renderer from what the host fills each frame: `panels_build`, `gpu/vk/vk_editor.h`)

- The rail, always shown at the left: the eight tools.
- The bar, always shown at the bottom's middle: Undo, Redo, Save, Load, Share, Play it, and **?** (the keys, the tiles
  found, the undo count and the aim point, while the pointer is on it). The last note shows over it for 6 s.
- The settings, beside the rail: shown while the pointer is on the rail or on them (and 0.4 s after), when pinned, or
  while the pad has the panel. Only as tall as the tool's settings. Numbers are sliders, drawn as the game's Options
  draw a scale: the value in the middle, a fine gold line under it. Drag, or the wheel on it. The ground foliage sizes
  are one slider a kind with two ends (min and max). The map's name at the foot.
- The picture window (Place, Select), shown with the settings: at first under them, as wide as them and down to the
  foot of the screen. Once moved or sized it stays where you put it. The title moves it, the corner sizes it, the
  **Pictures** slider sizes the pictures. Place has the search box and the filters; Select the level's own models.
  Its scroll bar: a click jumps there, the gold part drags.
- Text in a button is centered and made smaller to fit it (item kind 6, API 48).

## Files

- `host/survivors_editor.c` (new): finding tiles, aim, brush, paint, actors, undo, save, the panels' layout. Called
  from the Survivors tick (`hos_main.c`), the free view's build (`survivors_editor_view`) and the pad (`nn_hid.c`).
- `host/survivors_custom.c` (new): level folders, New, Import, Share, the next start's level; the bake at each layering
  (`level_bake`) and Play it's layering again (`survivors_custom_relayer`).
- `host/survivors_bake.c` (new): the collision bake and the grass writer (see "Baking at the load").
- `gpu/vk/vk_api.h`: `MkwVkEditor`, `MkwVkCustomLevels`, `HOS_CUSTOM_*`, and `survivors_editor`, `survivors_custom` at
  `MkwVkHost`'s end (`MKWVK_API_VERSION` 45); `host/rx_backend.c` fills them.
- `gpu/vk/vk_editor.h` (new): draws the panels. `gpu/vk/vk_menu.cpp`: Level Select's two buttons and the custom level
  screens (`draw_survivors_custom`, `survivors_custom_press`).
- `host/mods.c`: `hos_mods_level_layer`. `host/survivors_levels.c`: `survivors_custom_start` at a level's start.
  `host/survivors_ground.c`: the tiles' heights first in a custom level.
- `host/hos_main.c`: the tick; the editor's camera in place of the free camera's while it is on. `host/nn_hid.c`:
  while the editor is on, the game gets no buttons or sticks; the editor gets the gamepads' own.
- `host/survivors_spawn.c`: no test spawns while the editor is on. `host/mods.c`: tells the editor when a tile is served.
- `triforce-tools\survivors_tiles\editor\prep_collision.py` (the bake's inputs, once per PC), `bake_level_collision.py`
  and `walk_test.ps1` (checks).
- `triforce-tools\survivors_tiles\editor\make_flat_zone.py` (the templates); `strip_extra.py` (shared: tolerates a zone
  with no foliage scene or shadow key). `export_edits.py` and `docs/level-pipeline.md`'s export step: not written yet.

## Waves (later)

- First: a custom level uses its zone's own wave table (`survivors_waves.c`), unchanged.
- Later: a **Waves** tab in the editor: the wave list (time, enemy, count, ring, boss), and per enemy kind in a wave
  its stats (life, damage, speed, size, drops) over the game's own. Saved as `edits\waves.txt` in the level folder
  and carried in the `.svlevel` (our own numbers and the game's enemy names only), so shared levels keep them. Needs
  the wave code to take a level's table in place of the zone's, and the stat overrides applied when an enemy is made.

## Not in the first version

- Live collision (find the physics heightfield first), so walking needs Export and a reload.
- New tiles or a bigger map: the editor changes what is loaded, under `terrain_center=3` (250 m and 500 m tiles).
- Foliage and atmosphere actors by hand (the pipeline's rules still place them at export).

## Making a template again

```
triforce-tools\tools\python\python.exe -B triforce-tools\survivors_tiles\editor\make_flat_zone.py <zone> [--height Y] [--id N]
```

Zones: `deathmountain lostwoods zorasdomain well colossus hyrulefield`. It runs `make_climb_stage.py`'s steps with one
height and one ground id, marks each tile (above), copies the flat ground table, and then **sizes every tile's height
range in the `.tscb`** (`widen`: record + 0x9c, lowest and highest / 800) to the floor -100 m to +300 m (the brush stays inside it), so raised ground stays in the range the game draws. (It was first
thought to be the no-floor cause; that was the patch scale, see the problems table.) `widen` can be run alone on a template
already made (it was, on all six, 2026-12-16).

| Zone | Map | Height | Id | Tiles | Files |
|---|---|---|---|---|---|
| deathmountain | DeathMountainTrail_01 | 90.0 | 42 | 341 | 2058 |
| lostwoods | LostWood_01 | 99.5 | 11 | 85 | 522 |
| zorasdomain | ZoraRiver | 95.59 | 7 | 598 | 3600 |
| well | Graveyard_01 | 97.5 | 62 | 625 | 3762 |
| colossus | DesertColossus | 99.6 | 19 | 597 | 3593 |
| hyrulefield | HyruleField_02 | 150.2 | 0 | 881 | 5298 |

The bake files (`Bake/Scene/*.bkres`, `Tex/RBake_*`) are not in the templates: they come from the survivors-tiletest
mod beneath (the zone's stage's), which is fine for a flat floor.

## Log lines

In `triforce-game\triforce_log.txt`:

- `survivors: custom: new level <folder>`, `edit <folder> on <zone> (<map>)`, `<folder> (edit): N files over the zone's`
- `mods: custom level files: N` (the layer), then `mods: <file> <- ...editor_templates\...` per file served from it
- `survivors: editor: map <map>: T tiles, F found in memory (P with paint) in S s over N pools`
- `survivors: editor: searched again (M moved in memory, tiles came in): F found`, and
  `N tiles' saved edits put in as they came in`
- `survivors: editor: loaded M models and T tiles from <folder>`, `on`, `off`, `camera at x y z`
- `survivors: custom: collision: ...` and `survivors: custom: foliage: ...` at each layering (the bake);
  `survivors: custom: <folder> laid again for Play it: N files over the zone's`; the editor's `Play it: saved; ...`
- Not wanted while editing: `survivors: spawning ...` or `spawn N: ...` (enemies).

## Problems met in the first test (2026-12-16) and what was done

| Seen | Cause | Fix |
|---|---|---|
| No floor: sky and bloom where the ground should be | every template tile's height range in the `.tscb` was one value (90.0 to 90.0) | `widen` in `make_flat_zone.py`, run on all six templates |
| 1 of 341 tiles found | one search 2 s in, stopped at the first find; the tiles streamed in later (161 served) | searched until none more come, and again a second after any tile is served |
| The panel's tool kept changing | the editor read the merged pad word; the left mouse button is pad Y, which cycled the tool | the gamepads' own buttons only |
| Enemies spawned in the editor | setting `waves` to 0 turned on the old test spawn list (`oot_spawn_test`) | that list also stops while the editor is on |
| The map's name under the Play it button; fly speed under Share | layout | moved |
| No floor (both tests) | the patch scale: Death Mountain's 1000 m map at `terrain_center=3`'s scale 200 overflows the game's node list (found 2026-12-15 with dm_v08; every DM run since set `TRIFORCE_SURVIVORS_UNIFORM=...,100,...`) | `survivors_scroll.c` picks 100 for a map over 600 m; checked with `edtest_run.ps1 -Uniform 10000,100,75,-1`: the floor draws |
| Link fell from a height, again and again, and died | a custom level read the zone's level's ground table (dm_v10: 126 m), not its template's (90 m) | a custom level reads its template's Survivors files (`survivors_custom_files`) |
| (3rd test) the brush only at the screen's middle, the mouse not shown | in play the window captures the mouse for the game's camera, and `hos_mouse_pointer` answers nothing while it is captured | `hos_mouse_editor` (display.c): while the editor is open the mouse is free and shown as over a menu; clicks and the wheel go to `hos_mouse_pointer`. A pad still aims at the screen's middle |
| (3rd test) portals left all over the map | a portal made but not found again was never removed; moving 40 m made another | `portal_gone` also removes every brush portal within 3 m of where it was made |
| (3rd test) Link's shadow, shield and items still drawn | the fade alphas hide only his body; what he holds are actors of their own | his bones and those of every actor within 2.5 m are shrunk to 1/1000 each frame |
| (3rd test) pots spawned | `survivors_loot.c`'s pot ring runs in any arena | no loot, grass or pots while editing; the 1 s sweep removes `Obj_Pot_` too |
| (3rd test) mouse look's up and down reversed | the pitch's sign | the mouse moved back looks down (fly and Alt orbit) |
| (4th test) Link (body hidden) still drew his shield and shadow | `sv_model_worlds` takes models of up to 64 bones and Link has more, so the bone shrink never ran; the fades leave his shadow and held items | Link is held 60 m under the floor where he stands while editing (`survivors_actor_shift`); the pit check is off till then and puts him back after |
| (5th test) his shield and items still drawn; the editor's camera started 55 m under the ground (a white screen) | the fades hide only his body; the game's camera followed him 60 m under the floor | Link not hidden and not moved: no way to hide his held items is known |
| (4th test) the brush ring moved only when the camera moved | not known: the bones the editor writes seem to reach the screen only when the view changes | the eye moves 0.1 mm up and down each frame while the brush or a model follows the pointer (`cam_jitter`); **not verified** |
| (4th test) a moved model left copies | a remake made the new one before the last was found, so the last was never removed | `slot_tick`: a model is made again only once the last is found and removed; one given up is removed when it turns up (`orphans`) |
| (4th test) Paint offered only 42 | the list came from the tiles, and a template has one id | `zone_ids.py` writes the zone's real ids (and shares) into `template.ini` `ids=`; the list shows them first |
| (4th test) no preview in Place, no turn or size before placing | not made | a see-through preview (the game's fades, where the model has them) follows the pointer; Ctrl+wheel turns it 15 degrees, Ctrl+Shift+wheel sizes it, also , . [ ] and the panel's rows, ZL + d-pad on a pad; the click keeps the preview as the model |
| (4th test) Select hard to use | its list was the game's 6326 models | it lists the level's own models (the search filters them); a click chooses one, F frames it |
| (4th test) undo only for the ground | model changes made no step | placing, deleting, duplicating, a drag's move, turn or size and the pad's turn each make one undo step (the models as they were) |
| (2nd test) Baby Dodongos | the waves start at the level's first frame, seconds before the editor opens | `survivors_editor_editing()`: from the first frame of an edit level until Play it, no waves, test spawns, chests, gates or chase; enemies near Link removed each second |
| (2nd test) Link, the game HUD, the LV bar shown | not hidden | Link hidden as VR's first person does (fade alphas below 0); the game HUD and the Survivors HUD off while editing |
| (2nd test) 33 fps, a search every 1-2 s | the game asks for the same tile files again and again | a search only when a tile not served before comes in |

## Status (2026-12-16)

- Test of the bake build (2026-12-16, user): the camera started 12 m under the ground (the game's camera, taken before
  Link was put on the template's ground): now lifted 18 m over it once the ground is found (log `the camera was N m
  under the ground`). The brush portal stayed where each was made (rings left behind, not at the mouse): it is now
  made again at the aim once the aim moves a fifth of the brush's size (1 m at least), as models are, the last one
  found first so none is left. Both compiled, not built.

- Built and opened in game once (Death Mountain, New). The fixes above: built after this, not yet seen in game.
- Not yet tried in game: sculpting, paint, models, save and load, Play it, Custom Level, Share and Import, the Unity
  camera and keys, a pad.
- Collision and grass writers, Play it (2026-12-16): the writers proven in play off the editor (scripted, flat Death
  Mountain template); the editor's side (Save, foliage.bin 2, Play it's restart) compiled, not built.
- Test of the bake build (2026-12-16, user), second part: a placed model stayed see-through: the click kept the
  see-through preview as the model and set its fades back to 1, which did not show it whole. The click now makes the
  model anew (opaque, as a Load makes it) and the preview goes. Select's panel had text over buttons and the modes were
  hard to use: the widget above and a shorter panel. Painted foliage filled Select's list: now marked and left out.
  All compiled, not built.
- Live grass (2026-12-16): tested before the build by writing the game's memory from outside
  (`grass_live_run.ps1`): a cell's y byte set to 0 takes its grass away at once and putting it back brings it back;
  half the cells off works though the file's sort breaks; only the page-aligned copy matters; the reserve file (16384
  listings, 114 on) draws the painted disc. The editor's side built, not yet tried by the user.
- Edges (2026-12-16, user: "all brush edges look blocky, especially the textures"): Paint wrote one id at full weight
  past a quarter of the falloff, a hard step a texel. The game's own tiles (DeathMountainTrail_01, read) blend two ids
  a texel, weights summing to 255, unevenly over about 5 texels: Paint now mixes so. Brush portal still not following,
  not sized: made again through the models' path, a look choice. Compiled, not built.
- The brush ring (2026-12-16, user: it must follow the mouse over the terrain and show the brush's size): drawn by the
  renderer now (above). The three changed files compile alone and the maths was checked with 2000 random cameras;
  not built, not seen in game.
- Edits not seen live (2026-12-16, user, the build of 20:56: the ring showed, raised ground and paint did not): the
  editor opened with 1 tile found, the map's coarsest (`1000000000`, the only `.planes` the save wrote), where the run
  before had 21. Both logs: the first search's frame (341 tile files read, the pools, the live grass, the arena's
  start) took 1.16 s in the good run and 3.31 s in this one (`vi: stall`). The wait counted its 2 s between searches
  from that frame's start, so here the second search ran on the very next frame, before the game had drawn one more
  frame or loaded a fine tile, found the same 1 and took the count as settled. Now the 2 s start at the first tick
  after a search (`tried_last`). Why that frame was 2 s longer is not known (no code that runs in it was found
  changed). Compiled, not built.
- No memory search (2026-12-17, the user: the tiles are on screen, why search): the host sees each texture the game
  makes, with its address (`nvn_native.c` `nvnTextureInitialize`), and now keeps the live 260 x 260 ones of one plane's
  size in a list (`hos_nvn_watched_textures`). `find_tiles` matches each new texture in that list to its tile by the
  first 64 KB of its heights, when the list changes or a texture has no tile yet; a tile keeps its texture (address
  and serial) while the game keeps it, so an edited tile is not lost at the next look. The tile files are read once a
  map. Not verified: that the heights texture's storage size is exactly one plane (the log's `408 KB of storage`
  says so for one tile). Compiled, not built.
- Paint edges (2026-12-17, user: the fade brush paints squares, the textures do not fade): Paint raised each texel's
  share towards 1 at a rate set by the falloff, so a held brush took every texel under it to the full id, the edge
  too. Now the falloff is the most a texel gets (`texel_share`); checked by compiling `texel_share` and `texel_mix`
  alone: 5 s held at falloff 0.7 gave 0.95 before, 0.70 now.
- Paint on no tile (2026-12-17, user: "i click and hold in paint mode and nothing draws"): a tile's paint check ran once,
  when its heights matched, and failed when the game had not yet written its ids and weights (9 to 20 of 22 tiles with
  paint, run to run, in the logs). It now looks again each 0.25 s, 40 times (`paint_tries`). **verified** (user: paint
  works again).
- The terrain shader (2026-12-17): the ids and weights are one 2-layer RGBA8 array texture (layer 0 ids, layer 1
  weights; editor log of `nvn_tex_live_at`). The terrain fragment programs (12 modules in `editor_research\spv`, e.g.
  `2ECB07B9`, program `c47fca91e9571382`) gather the 4 texels round a pixel and draw only the nearest texel's first id
  (`fract(uv * size - 0.498) >= 0.5` in x and y), so each texel is one square of one ground. **read** (spirv-cross of
  `2ECB07B9` after its array strides were set to 16). `gpu/vk/spv_terrain.h` makes that pick stochastic bilinear: the
  two tests compare against a hash of the ground position in 16ths of a texel (32nds since 2026-12-17, user: "lets try 1/32"). Seen in the game: the squares became a
  speckled edge about one texel wide (user screenshot, 2026-12-17). Then the picked texel's second id is drawn in place of
  its first with the chance w1 / (w0 + w1), from the weights layer, so a soft brush edge fades over the width the brush
  wrote. Patched modules pass spirv-val; 12 of the 7476 saved modules match, all 12 with the weights part.
  `RX_VK_TERRAIN_DITHER=0`: off. **verified** in the game: the log names the terrain modules with the weights part, and
  the user saw the soft edge ("looks good", 2026-12-17).
- Terrain hash each frame (2026-12-17, user: the game has its own upscaler, and Triforce has FSR and DLSS): the hash also takes
  the frame number, so the speckles move each frame and a temporal upscaler averages them into a smooth blend. The
  renderer pushes `texture_frame_no()` at push-constant byte 92 (`spv_terrain::kFramePush`, the 4 free bytes after the mesh
  fallback's fit shift) to programs whose fragment module make_module patched; the patch adds that member to the module's
  push block, or a block of its own. The 12 modules pass spirv-val. Seen in the game with DLSS on (log: "NVIDIA DLSS: 600
  frames drawn"): user, "LOTS OF FLICKERING". So it is off: `RX_VK_TERRAIN_DITHER=2` turns it on, the default (1) keeps
  the same hash each frame.
- Paint at low Flow (2026-12-17): the step under 3/255 a frame is taken as 3/255 on that share of frames, at random, so
  Flow sets the rate: to 95% at Flow 0.25 in 20 s (was 1.4 s), at Flow 1 in 5.7 s (was 1.4 s), at Flow 4 in 1.2 s (was
  0.9 s), in a simulation of the brush's step. Not yet seen in the game.
- Open: the 183 `shape` models the bake does not read (convex hulls, cones, mesh type 0x20), a model's collision past
  its tile's square, renaming or deleting a level, waves editing.

