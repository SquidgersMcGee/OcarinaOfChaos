"""usage: survivors_kit.py <romfs> <out_dir> [zone]   writes <out_dir>/ai_kits/<zone>/kit.json (host/survivors_ai.h AiKit)"""
import json
import math
import os
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import survivors_kit_files as F  # noqa: E402
import survivors_kit_grid as G  # noqa: E402

NOT_SEEN = ("Airwall", "AirWall", "HidingHole", "SceneConnect", "FarModel", "UnBake", "Cubemap", "ProceduralIvy", "WaterPlane",
            "ShallowWater", "WaterFall", "Waterfall", "SpiderWeb", "FairyFountain", "LightCutBox", "EnemyCounter", "TriForcePoint",
            "WarpPoint", "Spirit_", "Door", "Shutter", "SmallFarm", "MagicBean", "CameraShake", "StepSwitch", "Gimmick", "Horse",
            "Respawn", "SmallKey", "ChainLock", "GlassTruth", "IvyClimbable", "SinkingLure", "Bottle", "Ocarina")
TREE_NOT = ("FallenTree", "TreeDebris", "TreeStump", "TreeRoot", "PassageTrees", "KaeporaTree", "Tree_Leaves", "DekuTreeFar")
ZONES = {"deathmountain": {"map": "DeathMountainTrail_01",
                           "areas": [("DeathMountainTrail", "DeathMountainTrail_Child"), ("GoronCity", "GoronCity_Child"),
                                     ("DeathMountainCrater", "DeathMountainCrater_Child")],
                           "spacing_area": 0, "leave_out": ["GreatFairyFountain", "HidingHole", "10_Wall_A_03", "SceneConnect", "Cliff_A_14",
                                                                  "Goron_Ground", "Kakariko", "HrlField", "FarGround", "Temple", "Lava", "lava"]},
         "zorasdomain": {"map": "ZoraRiver",
                         "areas": [("ZoraRiver", "ZoraRiver_Child", "ZoraRiver"), ("ZoraDomain", "ZoraDomain_Child", "ZoraDomain_Child_01"),
                                   ("ZoraFountain", "ZoraFountain_Child", "ZoraFountain")],
                         "spacing_area": 0, "ids": [0, 7, 5, 30, 31, 9, 3],
                         "trees": ["Tree_A", "Tree_B", "CliffTree", "deadTree"],
                         "props": ["FieldProp", "GroundDetailParts", "MossDetailParts", "Plant_D", "WaterSideProp", "Mushroom", "WindIvy",
                                   "Branch", "CaveProp"],
                         "leave_out": list(NOT_SEEN) + ["Far", "MiddleMountain", "River_A", "RiverRail", "Riverbed", "BackGround", "DistantView",
                                                        "Gate", "Bridge", "Fence", "CandleStick", "Shop", "Carpet", "Altar", "Cave_", "Ceiling",
                                                        "VillageEntrance", "Ground_A", "Ground_B", "Emblem", "Stair", "Zora_All", "IceCavern",
                                                        "Curb", "PavingStone", "ClimbEdge", "Goron", "Deku_Ground", "Arch", "Jabujabu",
                                                        "Frozen", "StepSlope", "Ruin", "DivingGame", "GuidePost", "WaterCliff", "Pot_A", "WallSet"]},
         "well": {"map": "Graveyard_01",
                  "areas": [("Graveyard", "Graveyard_Child", "Graveyard_01"), ("BottomOfTheWell", "BottomOfTheWell", None)],
                  "spacing_area": 0, "ids": [0, 48, 28, 27, 67, 68, 15],
                  "trees": ["Tree_A", "Tree_B", "Broadleaf"],
                  "props": ["Plants_A", "SoilPebble", "DragMarks", "Pebble", "SkullParts", "Bone_A", "Debris", "TreeRoot", "Kokiri_Tree"],
                  "leave_out": list(NOT_SEEN) + ["Far", "House", "Interior", "UnderGround", "Room", "Gate", "Fence", "Kakariko", "LonLon",
                                                 "OuterSet", "Hill_A", "CandleStick", "Ladder", "CrawlingHole", "Torture", "Pothole",
                                                 "Floor_A", "FlagStone", "DiggingHole", "Ground_A", "Flag_A", "Zora_Stone", "Well_Gate",
                                                 "BrokenWallBrick", "TombstoneBase", "FaceRelief", "BuildingParts"]},
         "colossus": {"map": "DesertColossus",
                      "areas": [("DesertColossus", "DesertColossus_Child", "DesertColossus")],
                      "spacing_area": 0, "ids": [19, 22, 18, 16, 17, 40, 41],
                      "trees": ["PalmTree", "deadTree", "Gerudo_Tree_A", "SpookyTree"],
                      "props": ["PalmFruit", "Tree_Leaves"],
                      "leave_out": list(NOT_SEEN) + ["Altar", "Stair", "Gate", "Statue", "Temple", "Torch", "Pedestal", "CobbleStone",
                                                     "Flag", "CrackWall", "RockPlace", "Landscape", "AntiArea", "CliffTiling"]},
         "hyrulefield": {"map": "HyruleField_02",
                         "areas": [("HyruleField", "HyruleField_Child", "HyruleField_02")],
                         "spacing_area": 0, "ids": [0, 7, 3, 2, 33, 56, 8],
                         "trees": ["Tree_A", "Tree_B", "OuterTree", "Broadleaf", "Obj_Tree"],
                         "props": ["FieldProp", "GroundDetailParts", "Plant", "Mushroom", "Lycopodium", "Zenmai", "RubbleDebris",
                                   "debris_group", "TreeDebris", "TreeRoot"],
                         "leave_out": list(NOT_SEEN) + ["Far", "MiddleMountain", "Castle", "ProceduralIvy", "ZoraRiver", "ZoraTerrain",
                                                        "ZoraBuilding", "LonLon", "LakeHrl_House", "Interior", "Farm", "Fish", "Boat", "Bridge",
                                                        "Gate", "Fence", "Torch", "Lamp", "Lantern", "Kakariko_BuildingParts", "OuterSet",
                                                        "Swamp", "Oasis", "Island", "Emblem", "Flag", "CheckPoint", "DrinkingFountain",
                                                        "Terrain", "Terraced", "ShadowBoard", "LakeBottomRock", "Tent", "Sign", "Aquarium",
                                                        "TimeTemple", "Bed", "Deku", "RiverRail", "Soil_A", "PeahatGround", "Windmill",
                                                        "HrlCity", "Ground_B", "GuidePost", "Box", "Kakariko_Cliff", "KakarikoStone",
                                                        "Kakariko_Rock", "Paver", "Scaffold", "StoneTablet", "Switch", "Pond", "Tombstone",
                                                        "Pot_A", "Paving", "CobbleStone", "ZoraWaterfall", "Riverbank", "WheelTrack", "Tree_Leaves"]},
         "lostwoods": {"map": "LostWood_01",
                       "areas": [("LostWood", "LostWood_Child", "LostWood_01"),
                                 ("SacredForestMeadow", "SacredForestMeadow_Child", "SacredForest_01")],
                       "spacing_area": 0, "ids": [11, 27, 3, 14, 11, 27, 3],
                       "trees": ["Kokiri_Tree_A", "OuterTree", "SacredForest_Tree", "DeadTree"],
                       "props": ["FieldProp", "GroundDetailParts", "Mushroom", "Lycopodium", "Zenmai", "MossDetailParts",
                                 "SacredForest_Prop", "WaterSideProp", "Tillandsia", "Plant_D", "CaveProp"],
                       "leave_out": list(NOT_SEEN) + ["Gate", "Target", "FarView", "Ground_A", "Ground_B", "Entrance", "Passage",
                                                      "Stairs", "StoneFrame", "SongOfTime", "Bridge", "PavingStone", "RollingRock",
                                                      "StonePillar", "Zora_Moss"]}}
GROUPS = ("wall", "block", "rock", "pebble", "prop", "tree", "mass")   # the order of host/survivors_ai.h AI_WALL..AI_MASS
MASS = (32.0, 30.0, 20.0)   # metres wide, tall, deep: a bigger rock piece is a mountain mass (host/survivors_ai_dress.c WALL_WIDE)
CORE = 0.32   # share of a set piece's box with rock on every side of the cell: less is a thin shell made for one place
CUP = 0.45    # a set piece whose middle tops are under this share of its height is a ring
MASS_MOST = 100.0   # metres: a wider piece is the area's whole backdrop, not a piece
OBJ_OUT = ("TBox", "GossipStone", "HookShot", "Rupee", "Fairy", "LavaFall", "CandleStick", "SignBoard", "Heart")
RES = 0.5   # metres a grid cell
WALK_SLOPE = 32.0   # degrees: steeper ground is no floor
COVER = 1.0   # metres a model's top stands over the ground to cover it
FLOOR_MIN = 100.0   # m2: smaller pieces of floor do not count
RISES = 2.0   # metres over the nearest floor
GROUNDED = 2.0   # metres: a piece whose span comes this near the ground under its centre stands on the ground
FAR = 600.0   # metres from every floor cell: scenery of the horizon
STEEP = 0.7   # rise over run
EDGE = 2.0   # metres from steep ground
LAYERS = 90   # ground ids from 0 to 89 are layers of Tex/MaterialAlb
PATH_BUILD = 10.5   # metres
NO_COVER = ("FarGround",)   # whole-map distance meshes (shapes mountainDis_*) that lie over the floor
EDGE_OUT = (1, 2, 3, 4, 6, 8, 10, 14, 18, 24)   # metres out from the floor edge
RIM_POINTS = 500
RELIEF_CELLS = 16384   # the most cells of a model's relief (host/survivors_ai_kit.c)
NO_TOP = -30000
EDGE_UP = 5.0   # metres over the floor, 10 m out: the edge rises
IDS = {"floor": [43, 41, 42, 40], "edge": [42, 41], "steep": 42}   # used where the .mate tiles give fewer


def group_of(name, w, h, d, zone="deathmountain"):
    """the group test of trail_study.py (triforce-tools), with the zone's tree and prop names"""
    z = ZONES[zone]
    if "trees" in z:
        if any(k in name for k in z["trees"]) and not any(k in name for k in TREE_NOT):
            return "tree"
        if any(k in name for k in z["props"]):
            return "prop"
    elif "DryTree" in name:
        return "tree"
    elif "Prop_A" in name or "Goron_Prop" in name or "FarGround" in name:
        return "prop"
    m = max(w, d)
    if m >= 10 and h >= 8:
        return "mass" if w > MASS[0] or h > MASS[1] or d > MASS[2] else "wall"
    if m >= 4 or h >= 3:
        return "block"
    if m >= 1.0:
        return "rock"
    return "pebble"


def scatter_of(name, count, size, far, leave_out, group):
    """1 when the level builder may scatter the model"""
    if min(size) < 0.01 or any(k in name for k in leave_out):
        return 0
    if group in ("wall", "mass") and max(size[0], size[2]) <= MASS_MOST:
        return 1   # (the set pieces: the original places most big ones once)
    return 0 if count < 3 or far else 1


def dressing(name):
    """a Land_ model, or an Obj_ object that is only dressing"""
    return name.startswith("Land_") or (name.startswith("Obj_") and not any(k in name for k in OBJ_OUT))


def area_map(area):
    return area + "_01"


def area_box(romfs, tmap):
    """(x0, x1, z0, z1): the map's finest tiles that have a height file"""
    folder = os.path.join(romfs, "TerrainArc", tmap or "")
    if not tmap or not os.path.isfile(folder + ".tscb"):
        return None
    with open(folder + ".tscb", "rb") as f:
        tiles = [t for t in F.tscb_areas(f.read()) if os.path.isfile(os.path.join(folder, t[0] + ".hght"))]
    if not tiles:
        return None
    s = min(t[3] for t in tiles)
    fine = [t for t in tiles if t[3] < s * 1.01]
    return (min(t[1] for t in fine) - s / 2, max(t[1] for t in fine) + s / 2,
            min(t[2] for t in fine) - s / 2, max(t[2] for t in fine) + s / 2)


def pieces_of(acts, shapes):
    out = []
    for a in acts:
        name = a.get("Gyaml", "")
        if not dressing(name) or shapes.get(name) is None:
            continue
        verts, tris = shapes[name]
        sc = np.array(a.get("Scale", [1, 1, 1]), float) * np.ones(3)
        M = F.rotation(a.get("Rotate", [0, 0, 0]))
        t = np.array(a.get("Translate", [0, 0, 0]), float)
        w = (verts * sc) @ M.T + t
        out.append(dict(name=name, t=t, sc=float(sc.mean()), w=w, tris=tris, size=(verts.max(0) - verts.min(0)) * sc,
                        tilt=math.degrees(math.acos(max(-1.0, min(1.0, M[1, 1])))),
                        yaw=math.degrees(math.atan2(M[0, 2], M[2, 2]))))
    return out


def scan_area(romfs, tmap, pieces):
    """The area's grids and each piece's measures against its floor (written into the piece)"""
    box = area_box(romfs, tmap)
    if box is None:
        return None
    x0, x1, z0, z1 = box
    H, ids = F.terrain(romfs, tmap, box, RES)
    nz, nx = H.shape
    Hf = np.where(np.isnan(H), np.nanmin(H) if np.isfinite(H).any() else 0.0, H)
    gz, gx = np.gradient(Hf, RES)
    tan = np.hypot(gx, gz)
    top = np.full(H.shape, -1e9)
    for p in pieces:
        w = p["w"]
        if any(k in p["name"] for k in NO_COVER) or w[:, 0].max() < x0 or w[:, 0].min() > x1 or w[:, 2].max() < z0 or w[:, 2].min() > z1:
            continue
        cells = np.stack([(w[:, 0] - x0) / RES, w[:, 1], (w[:, 2] - z0) / RES], 1)
        G.raster_top(cells[p["tris"]], top)
    covered = top > Hf + COVER
    walk = (np.degrees(np.arctan(tan)) < WALK_SLOPE) & ~covered & ~np.isnan(H)
    walk = G.opening(walk, max(1, int(round(1.0 / RES))))
    lab, n = G.label(walk)
    big = np.bincount(lab.ravel(), minlength=n + 1)
    big[0] = 0
    walk = np.isin(lab, np.flatnonzero(big > FLOOR_MIN / (RES * RES)))
    grids = dict(box=box, H=H, Hf=Hf, ids=ids, tan=tan, walk=walk, top=top)
    if not walk.any():
        return grids
    dist, ni, nj = G.nearest(walk)
    dist *= RES
    rim = walk & ~G.erode(walk)
    ri, rj = np.nonzero(rim)
    rim_xz = np.stack([x0 + (rj + 0.5) * RES, z0 + (ri + 0.5) * RES], 1)
    grids.update(dist=dist, rim=rim, depth=G.nearest(~walk)[0] * RES)
    for p in pieces:
        t = p["t"]
        i, j = int((t[2] - z0) / RES), int((t[0] - x0) / RES)
        if 0 <= i < nz and 0 <= j < nx and t[0] >= x0 and t[2] >= z0:
            low, high = float(p["w"][:, 1].min()), float(p["w"][:, 1].max())
            p.update(inside=True, to_walk=float(dist[i, j]))
            if not np.isnan(H[i, j]) and low - H[i, j] <= GROUNDED and high - H[i, j] >= -GROUNDED:
                p.update(bottom=low - float(H[i, j]), top=high - float(H[i, j]), over_floor=high - float(Hf[ni[i, j], nj[i, j]]),
                         edge=p["to_walk"] - max(p["size"][0], p["size"][2]) / 2)
        else:
            p.update(inside=False, to_walk=float(np.hypot(rim_xz[:, 0] - t[0], rim_xz[:, 1] - t[2]).min()))
    return grids


def open_side(verts, tris):
    """the triangles' area vectors summed, over their area: it points away from the side that has no faces"""
    a, b, c = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    n = np.cross(b - a, c - a) / 2
    return n.sum(0) / max(float(np.linalg.norm(n, axis=1).sum()), 1e-9)


def open_edges(verts, tris):
    """points 1 m apart on the edges that only one triangle uses: decimetres from the origin, x y z in turn"""
    key, back = np.unique(np.round(verts * 100).astype(np.int64), axis=0, return_inverse=True)
    t = back.reshape(-1)[tris]
    t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
    e = np.sort(np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), axis=1)
    e, n = np.unique(e, axis=0, return_counts=True)
    e = e[n == 1]
    pts = []
    a, b = key[e[:, 0]] / 100.0, key[e[:, 1]] / 100.0
    for i in range(len(e)):
        steps = max(1, int(math.ceil(float(np.linalg.norm(b[i] - a[i])))))
        for s in range(steps):
            pts.append(a[i] + (b[i] - a[i]) * (s / steps))
    if len(pts) > RIM_POINTS:
        pts = [pts[int(i * len(pts) / RIM_POINTS)] for i in range(RIM_POINTS)]
    return [int(round(float(v) * 10)) for p in pts for v in p]


def relief(verts, tris):
    """a wall model's highest and lowest point in each 1 m cell of its box: decimetres over its origin, NO_TOP where it has none"""
    lo, hi = verts.min(0), verts.max(0)
    w, d = max(1, int(math.ceil(hi[0] - lo[0]))), max(1, int(math.ceil(hi[2] - lo[2])))
    if w * d > RELIEF_CELLS:
        return None
    top = np.full((d, w), -1e9)
    G.raster_top(np.stack([verts[:, 0] - lo[0], verts[:, 1], verts[:, 2] - lo[2]], 1)[tris], top)
    low = np.full((d, w), -1e9)
    G.raster_top(np.stack([verts[:, 0] - lo[0], -verts[:, 1], verts[:, 2] - lo[2]], 1)[tris], low)
    return {"w": w, "d": d, "top": [int(round(v * 10)) if v > -1e8 else NO_TOP for v in top.ravel()],
            "low": [int(round(-v * 10)) if v > -1e8 else NO_TOP for v in low.ravel()], "rim": open_edges(verts, tris)}


def solid(shape):
    """a set piece the builder can stand anywhere: a solid core from above, and not a ring round a low middle"""
    w, d = shape["w"], shape["d"]
    top = np.array(shape["top"], float).reshape(d, w)
    has = top > NO_TOP
    core = has.copy()
    core[1:-1, 1:-1] &= has[:-2, 1:-1] & has[2:, 1:-1] & has[1:-1, :-2] & has[1:-1, 2:]
    core[0, :] = core[-1, :] = core[:, 0] = core[:, -1] = False
    if core.sum() < CORE * w * d:
        return False
    mid = top[int(d * 0.3):int(d * 0.7) + 1, int(w * 0.3):int(w * 0.7) + 1]
    lo, hi = top[has].min(), top[has].max()
    return not (mid > NO_TOP).any() or mid[mid > NO_TOP].mean() >= lo + CUP * (hi - lo)


def edge_profile(g):
    """Straight out from the floor edge where the edge rises: the ground and the highest model, metres over the floor"""
    H, walk = g["Hf"], g["walk"]
    nz, nx = H.shape
    surf = np.maximum(g["top"], H)
    model = g["top"] > H + 0.3
    dist = g["dist"]
    ri, rj = np.nonzero(g["rim"])
    turns = [(math.cos(math.radians(a)), math.sin(math.radians(a))) for a in range(0, 360, 15)]
    ground, top, cover, all_n = [], [], [], 0
    for k in range(0, len(ri), 4):
        i, j = int(ri[k]), int(rj[k])
        best = None
        for dx, dz in turns:
            ii, jj = int(i + dz * 3.0 / RES), int(j + dx * 3.0 / RES)
            if 0 <= ii < nz and 0 <= jj < nx and not walk[ii, jj] and (best is None or dist[ii, jj] > best[0]):
                best = (dist[ii, jj], dx, dz)
        if best is None or best[0] < 2.5:
            continue
        at = [(int(round(i + best[2] * d / RES)), int(round(j + best[1] * d / RES))) for d in EDGE_OUT]
        if any(not (0 <= ii < nz and 0 <= jj < nx) or walk[ii, jj] for ii, jj in at):
            continue
        all_n += 1
        s = [float(surf[ii, jj] - H[i, j]) for ii, jj in at]
        if s[EDGE_OUT.index(10)] > EDGE_UP:
            ground.append([float(H[ii, jj] - H[i, j]) for ii, jj in at])
            top.append(s)
            cover.append([bool(model[ii, jj]) for ii, jj in at])
    if not ground:
        return None
    return {"out": list(EDGE_OUT), "ground": [round(float(v), 2) for v in np.median(ground, 0)],
            "top": [round(float(v), 2) for v in np.median(top, 0)], "cover": round(float(np.mean(cover)), 3),
            "rising": round(len(ground) / all_n, 3)}


def med(values, fallback=0.0):
    return float(np.median(values)) if len(values) else float(fallback)


def group_numbers(rows, rim_m, walls=False):
    """AiKitGroup of one group's pieces in the spacing area"""
    out = dict(per_m=0.0, gap=0.0, overlap=0.0, turn=0.0, band=0.0, scale=[1.0, 1.0])
    if not rows:
        return out
    out["per_m"] = len(rows) / rim_m if rim_m else 0.0
    out["band"] = float(np.percentile([r["to_walk"] for r in rows], 90))
    out["scale"] = [float(v) for v in np.percentile([r["sc"] for r in rows], [10, 90])]
    if len(rows) > 1:
        xz = np.array([[r["t"][0], r["t"][2]] for r in rows])
        d = np.hypot(xz[:, None, 0] - xz[None, :, 0], xz[:, None, 1] - xz[None, :, 1])
        np.fill_diagonal(d, 1e9)
        near = d.argmin(1)
        gap = d[np.arange(len(rows)), near]
        out["gap"] = float(np.median(gap))
        width = np.array([max(r["size"][0], 1.0) for r in rows])
        yaw = np.array([r["yaw"] for r in rows])
        if walls:
            out["overlap"] = float(np.clip(1.0 - np.median(gap / width), 0.0, 0.9))
            out["turn"] = float(np.median(np.abs((yaw - yaw[near] + 180) % 360 - 180)))
    return out


def zone_ids(zone):
    """the ground ids used where the .mate tiles give fewer: the zone's listed ids (floor 4, edge 2, steep 1)"""
    i = ZONES[zone].get("ids")
    return {"floor": i[:4], "edge": i[4:6], "steep": i[6]} if i else dict(IDS)


def ground_ids(g, listed=None):
    """the spacing area's most used ground ids on floor, edge and steep ground"""
    listed = listed or IDS
    ok = ~np.isnan(g["H"]) & (g["ids"] < LAYERS)
    steep = g["tan"] > STEEP
    edge = ~steep & (G.nearest(steep)[0] * RES <= EDGE) if steep.any() else np.zeros(steep.shape, bool)

    def most(mask, n, listed):
        c = np.bincount(g["ids"][mask & ok], minlength=256)
        got = [int(i) for i in np.argsort(-c)[:n] if c[i]]
        return got + [i for i in listed if i not in got][:n - len(got)]

    return {"floor": most(g["walk"] & ~edge, 4, listed["floor"]), "edge": most(edge, 2, listed["edge"]),
            "steep": most(steep, 1, [listed["steep"]])[0]}


def path_width(g):
    """metres: the median of the floor's width where it is widest across"""
    if "dist" not in g:
        return 0.0
    wide = g["depth"] * 2
    at = g["walk"] & G.local_max(wide, 2)
    return float(np.median(wide[at])) if at.any() else 0.0


def foliage(zs, area, scene, g):
    out = []
    folder = os.path.join(zs.romfs, "Foliage", "Placement", "Scene", area)
    if "dist" not in g or not os.path.isdir(folder):
        return out
    x0, x1, z0, z1 = g["box"]
    nz, nx = g["walk"].shape
    names = sorted(os.listdir(folder))
    lead = "%s.%s." % (scene, scene)
    if not any(f.startswith(lead) for f in names):
        lead = "%s.%s." % (scene, scene.replace("_Child", "_Adult"))   # (DesertColossus_Child uses the Adult's foliage)
    for f in names:
        if not f.startswith(lead) or not f.endswith(".flnt.zs"):
            continue
        try:
            p = F.foliage_points(zs.read("Foliage/Placement/Scene/%s/%s" % (area, f)))
        except (ValueError, OSError):
            continue
        j, i = np.floor((p[:, 0] - x0) / RES).astype(int), np.floor((p[:, 2] - z0) / RES).astype(int)
        ok = (j >= 0) & (j < nx) & (i >= 0) & (i < nz)
        on = g["walk"][i[ok], j[ok]]
        depth = g["depth"][i[ok], j[ok]][on]
        out.append({"kind": f[len(lead):-len(".flnt.zs")], "per_m2": round(float(on.sum() / (g["walk"].sum() * RES * RES)), 3),
                    "band": round(float(np.percentile(depth, 90)) if len(depth) else 0.0, 3)})
    return out[:8]   # AiKit.foliage in host/survivors_ai.h holds 8


def scan_zone(romfs, zone, log=None):
    z = ZONES[zone]
    log = log or (lambda line: None)
    zs = F.Zs(romfs)
    files = F.model_files(romfs)
    lists = [F.banc(zs, a[0], a[1]) for a in z["areas"]]
    count = {}
    for acts in lists:
        for a in acts:
            name = a.get("Gyaml", "")
            if dressing(name):
                count[name] = count.get(name, 0) + 1
    shapes, unread = {}, []
    for name in sorted(count):
        got = None
        if name.lower() in files:
            try:
                got = F.bfres_triangles(zs.read(files[name.lower()]))
            except (ValueError, IndexError, OSError, OverflowError) as e:
                log("%s: %s: %s" % (name, type(e).__name__, e))
        shapes[name] = got
        if got is None:
            unread.append(name)
    log("%d models, %d with no shape read" % (len(count), len(unread)))
    opens = {name: open_side(*shapes[name]) for name in shapes if shapes[name] is not None}
    flip = -1.0 if opens and np.median([o[1] for o in opens.values()]) < 0 else 1.0   # most models lack their underside
    rows, spacing = [], None
    for k, (area, scene, *tmap) in enumerate(z["areas"]):
        pieces = pieces_of(lists[k], shapes)
        g = scan_area(romfs, tmap[0] if tmap else area_map(area), pieces)
        rows += pieces
        log("%s: %d pieces, floor %.0f m2" % (area, len(pieces), g["walk"].sum() * RES * RES if g else 0))
        if k == z["spacing_area"]:
            spacing = (g, [p for p in pieces if p.get("inside")], area, scene)
    models = []
    for name in sorted(count):
        if shapes[name] is None:
            continue
        verts = shapes[name][0]
        lo, hi = verts.min(0), verts.max(0)
        mine = [p for p in rows if p["name"] == name]
        sc = med([p["sc"] for p in mine], 1.0)
        stood = [p for p in mine if "top" in p]
        measured = [p for p in mine if "to_walk" in p]
        group = group_of(name, *((hi - lo) * sc), zone=zone)
        models.append({"name": name, "group": group,
                       "rises": int(med([p["over_floor"] for p in stood], hi[1] * sc) > RISES),
                       "scatter": scatter_of(name, count[name], hi - lo, bool(measured) and all(p["to_walk"] > FAR for p in measured), z["leave_out"], group),
                       "count": count[name], "size": [round(float(v), 3) for v in hi - lo],
                       "lo": [round(float(v), 3) for v in lo], "hi": [round(float(v), 3) for v in hi],
                       "open": [round(float(math.hypot(opens[name][0], opens[name][2])), 3),
                                round(math.degrees(math.atan2(-flip * opens[name][0], -flip * opens[name][2])), 1)],
                       "bottom": round(med([p["bottom"] for p in stood], lo[1] * sc), 3),
                       "top": round(med([p["top"] for p in stood], hi[1] * sc), 3),
                       "tilt": round(med([p["tilt"] for p in mine]), 3), "edge": round(med([p["edge"] for p in stood]), 3)})
    for m in models:
        shape = relief(*shapes[m["name"]]) if m["group"] in ("wall", "mass") and m["scatter"] == 1 else None
        if shape and m["count"] < 3 and not solid(shape):
            m["scatter"], shape = 0, None
        if shape:
            m["relief"] = shape
    kit = {"version": 1, "zone": zone, "path": {"real": 0.0, "build": PATH_BUILD}, "ids": zone_ids(zone),
           "groups": {name: group_numbers([], 0) for name in GROUPS}, "foliage": [], "models": models, "unread": unread}
    g, inside, area, scene = spacing
    if g is not None and "dist" in g:
        group = {m["name"]: m["group"] for m in models}
        rim_m = float(g["rim"].sum() * RES)
        for name in GROUPS:
            kit["groups"][name] = {k: ([round(x, 3) for x in v] if isinstance(v, list) else round(v, 4))
                                   for k, v in group_numbers([p for p in inside if group[p["name"]] == name], rim_m, name == "wall").items()}
        kit["path"]["real"] = round(path_width(g), 2)
        kit["ids"] = ground_ids(g, zone_ids(zone))
        kit["foliage"] = foliage(zs, area, scene, g)
        edge = edge_profile(g)
        if edge:
            kit["edge"] = edge
    return kit


def write_kit(romfs, out_dir, zone, log=None):
    kit = scan_zone(romfs, zone, log)
    folder = os.path.join(out_dir, "ai_kits", zone)
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, "kit.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(kit, f, indent=1)
    return kit


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    for zone in sys.argv[3:] or sorted(ZONES):
        began = time.time()
        kit = write_kit(sys.argv[1], sys.argv[2], zone, log=lambda line: print(line, flush=True))
        print("%s: %d models, %.1f s" % (zone, len(kit["models"]), time.time() - began), flush=True)


if __name__ == "__main__":
    main()
