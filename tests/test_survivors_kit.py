"""The Survivors kit scan (nx2/survivors_kit*.py) on made-up data, no game file: python -I -B tests/test_survivors_kit.py"""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

RUN_ALL_MODULES = ["numpy"]

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "nx2"))
import numpy as np  # noqa: E402
import survivors_kit as K  # noqa: E402
import survivors_kit_files as F  # noqa: E402
import survivors_kit_grid as G  # noqa: E402


def table(strings):
    body, offs = b"", []
    for s in strings:
        offs.append(4 + 4 * (len(strings) + 1) + len(body))
        body += s.encode() + b"\0"
    offs.append(4 + 4 * (len(strings) + 1) + len(body))
    out = struct.pack("<I", 0xC2 | len(strings) << 8) + struct.pack("<%dI" % len(offs), *offs) + body
    return out + b"\0" * (-len(out) % 4)


def make_byml(root):
    keys, strs = set(), set()

    def collect(v):
        if isinstance(v, dict):
            keys.update(v)
            for x in v.values():
                collect(x)
        elif isinstance(v, list):
            for x in v:
                collect(x)
        elif isinstance(v, str):
            strs.add(v)

    collect(root)
    keys, strs = sorted(keys), sorted(strs)
    kt, st = table(keys), table(strs)
    data = bytearray(b"\0" * 16 + kt + st)

    def put(v):
        """(type, value) of v, its node written into data"""
        if isinstance(v, bool): return 0xD0, int(v)
        if isinstance(v, int): return 0xD1, v & 0xFFFFFFFF
        if isinstance(v, float): return 0xD2, struct.unpack("<I", struct.pack("<f", v))[0]
        if isinstance(v, str): return 0xA0, strs.index(v)
        if v is None: return 0xFF, 0
        if isinstance(v, list):
            kids = [put(x) for x in v]
            at = len(data)
            data.extend(struct.pack("<I", 0xC0 | len(v) << 8) + bytes(t for t, _ in kids) + b"\0" * (-len(v) % 4))
            data.extend(b"".join(struct.pack("<I", x) for _, x in kids))
            return 0xC0, at
        kids = [(keys.index(k), put(x)) for k, x in sorted(v.items())]
        at = len(data)
        data.extend(struct.pack("<I", 0xC1 | len(v) << 8))
        for k, (t, x) in kids:
            data.extend(struct.pack("<II", k | t << 24, x))
        return 0xC1, at

    _, at = put(root)
    data[:16] = b"YB" + struct.pack("<HIII", 7, 16, 16 + len(kt), at)
    return bytes(data)


def box_model(w, h, d):
    """a box standing on y = 0: vertices and triangles"""
    v = np.array([[x, y, z] for x in (-w / 2, w / 2) for y in (0, h) for z in (-d / 2, d / 2)], float)
    t = [(0, 1, 2), (1, 3, 2), (4, 6, 5), (5, 6, 7), (0, 4, 1), (1, 4, 5), (2, 3, 6), (3, 7, 6), (0, 2, 4), (2, 6, 4), (1, 5, 3), (3, 5, 7)]
    return v, np.array(t)


class Readers(unittest.TestCase):
    def test_byml(self):
        doc = {"Actors": [{"Gyaml": "Land_Rock", "Translate": [1.5, 2.0, -3.0], "Count": 3, "Low": -2, "On": True, "Nothing": None},
                          {"Gyaml": "Obj_Pot"}], "Name": "made up"}
        self.assertEqual(F.byml(make_byml(doc)), doc)
        self.assertRaises(ValueError, F.byml, b"BY" + b"\0" * 14)

    def test_tile_layout(self):
        self.assertEqual(len(np.unique(F.ADDR)), F.W * F.W * 4)
        self.assertLess(int(F.ADDR.max()), F.PLANE)
        h = np.arange(F.W * F.W, dtype="<f4").reshape(F.W, F.W) / 800
        four = np.zeros((F.W, F.W, 4), np.uint8)
        four[...] = h.view(np.uint8).reshape(F.W, F.W, 4)
        body = np.zeros(F.PLANE, np.uint8)
        body[F.ADDR] = four.reshape(-1)
        raw = bytes(0x2C) + struct.pack("<I", 8) + bytes(4) + body.tobytes()
        got = F.tile_heights(raw)
        self.assertEqual(got.shape, (256, 256))
        self.assertAlmostEqual(got[0, 0], 2 * F.W + 2, places=3)
        self.assertAlmostEqual(got[255, 255], 257 * F.W + 257, places=2)

    def test_foliage_points(self):
        raw = struct.pack("<II", 4, 2) + bytes(0x18) + bytes([127, 127, 127, 0, 128, 127, 126, 0]) + struct.pack("<3I", 0, 1, 3)
        raw += bytes([64, 0, 128] + [0] * 9) + bytes([0, 0, 0] + [0] * 9) + bytes([128, 64, 0] + [0] * 9)
        np.testing.assert_allclose(F.foliage_points(raw), [[1, 0, 2], [4, 0, -4], [6, 1, -4]])

    def test_rotation_is_z_y_x(self):
        m = F.rotation([0.0, np.pi / 2, 0.0])
        np.testing.assert_allclose(m @ [0, 0, 1], [1, 0, 0], atol=1e-12)
        np.testing.assert_allclose(F.rotation([np.pi, 0.3, np.pi]), F.rotation([0, np.pi - 0.3, 0]), atol=1e-12)


class Grids(unittest.TestCase):
    def test_nearest_is_exact(self):
        rng = np.random.default_rng(5)
        for shape, share in (((40, 55), 0.02), ((31, 17), 0.3), ((25, 25), 0.002)):
            m = rng.random(shape) < share
            m[rng.integers(shape[0]), rng.integers(shape[1])] = True
            d, bi, bj = G.nearest(m)
            fi, fj = np.nonzero(m)
            ii, jj = np.mgrid[0:shape[0], 0:shape[1]]
            brute = np.sqrt(((ii[..., None] - fi) ** 2 + (jj[..., None] - fj) ** 2).min(-1))
            np.testing.assert_allclose(d, brute)
            self.assertTrue(m[bi, bj].all())
            np.testing.assert_allclose(np.hypot(bi - ii, bj - jj), brute)

    def test_label_joins_by_sides_only(self):
        m = np.array([[1, 1, 0, 0, 1],
                      [0, 1, 0, 1, 1],
                      [0, 0, 1, 0, 0],
                      [1, 0, 1, 1, 0],
                      [1, 1, 0, 1, 1]], bool)
        lab, n = G.label(m)
        self.assertEqual(n, 4)
        self.assertTrue(((lab > 0) == m).all())
        self.assertEqual(len({lab[0, 0], lab[0, 1], lab[1, 1]}), 1)
        self.assertEqual(len({lab[2, 2], lab[3, 2], lab[3, 3], lab[4, 3], lab[4, 4]}), 1)
        self.assertEqual(len({lab[0, 0], lab[0, 4], lab[2, 2], lab[3, 0]}), 4)
        u = np.zeros((6, 9), bool)
        u[1:5, 1], u[1:5, 7], u[4, 1:8] = True, True, True
        self.assertEqual(G.label(u)[1], 1)

    def test_opening_takes_thin_parts_away(self):
        m = np.zeros((20, 20), bool)
        m[4:14, 4:14] = True
        m[8, 14:20] = True
        o = G.opening(m, 2)
        self.assertFalse(o[8, 15:].any())
        self.assertTrue(o[6:12, 6:12].all())
        self.assertFalse((o & ~m).any())

    def test_local_max(self):
        a = np.zeros((9, 9))
        a[4, 4], a[4, 5] = 5, 4
        got = G.local_max(a, 2)
        self.assertTrue(got[4, 4])
        self.assertFalse(got[4, 5])

    def test_raster_covers_a_triangle(self):
        top = np.full((30, 30), -1e9)
        G.raster_top(np.array([[[2.0, 7.0, 2.0], [26.0, 7.0, 2.0], [2.0, 7.0, 26.0]]]), top)
        ii, jj = np.mgrid[0:30, 0:30]
        inside = (ii >= 3) & (jj >= 3) & (ii + jj <= 26)
        self.assertTrue((top[inside] == 7.0).all())
        self.assertTrue((top[(ii + jj > 29) | (ii < 2) | (jj < 2)] == -1e9).all())


class Rules(unittest.TestCase):
    def test_groups(self):
        self.assertEqual(K.group_of("Land_GerudoValley_DryTree_A_01", 20, 20, 20), "tree")
        self.assertEqual(K.group_of("Land_DeathMtTrail_Prop_A_03", 20, 20, 20), "prop")
        self.assertEqual(K.group_of("Land_Goron_Prop_Pot", 0.2, 0.2, 0.2), "prop")
        self.assertEqual(K.group_of("Land_X", 10, 8, 2), "wall")
        self.assertEqual(K.group_of("Land_X", 2, 8, 10), "wall")
        self.assertEqual(K.group_of("Land_X", 10, 7.9, 2), "block")
        self.assertEqual(K.group_of("Land_X", 9.9, 8, 2), "block")
        self.assertEqual(K.group_of("Land_X", 1, 3, 1), "block")
        self.assertEqual(K.group_of("Land_X", 3.9, 2.9, 1), "rock")
        self.assertEqual(K.group_of("Land_X", 0.5, 2, 1.0), "rock")
        self.assertEqual(K.group_of("Land_X", 0.9, 0.9, 0.9), "pebble")
        self.assertEqual(K.group_of("Land_X", 32, 30, 20), "wall")
        for size in ((32.1, 30, 20), (32, 30.1, 20), (32, 30, 20.1)):
            self.assertEqual(K.group_of("Land_X", *size), "mass")
        self.assertEqual(K.GROUPS, ("wall", "block", "rock", "pebble", "prop", "tree", "mass"))

    def test_a_zone_has_its_own_tree_and_prop_names(self):
        self.assertEqual(K.group_of("Land_X_Tree_A_01", 20, 20, 20, zone="hyrulefield"), "tree")
        self.assertEqual(K.group_of("Land_X_Tree_A_01", 20, 20, 20), "wall")
        self.assertEqual(K.group_of("Land_X_TreeStump_Tree_A", 2, 2, 2, zone="hyrulefield"), "rock")
        self.assertEqual(K.group_of("Land_X_Mushroom_A", 20, 20, 20, zone="hyrulefield"), "prop")
        self.assertEqual(K.group_of("Land_X_DryTree_01", 20, 20, 20, zone="hyrulefield"), "wall")
        self.assertEqual(K.zone_ids("hyrulefield"), {"floor": [0, 7, 3, 2], "edge": [33, 56], "steep": 8})
        self.assertEqual(K.zone_ids("deathmountain"), K.IDS)

    def test_scatter(self):
        out = ["GreatFairyFountain", "HidingHole"]
        self.assertEqual(K.scatter_of("Land_Rock", 3, (1, 1, 1), False, out, "rock"), 1)
        self.assertEqual(K.scatter_of("Land_Rock", 2, (1, 1, 1), False, out, "rock"), 0)
        self.assertEqual(K.scatter_of("Land_Rock", 9, (1, 1, 1), True, out, "rock"), 0)
        self.assertEqual(K.scatter_of("Land_Plane", 9, (3, 0.0, 3), False, out, "rock"), 0)
        self.assertEqual(K.scatter_of("Land_GreatFairyFountain_Flower_A", 112, (1, 1, 1), False, out, "rock"), 0)
        self.assertEqual(K.scatter_of("Land_HidingHole_Base_I_03", 3, (19, 13, 27), False, out, "wall"), 0)
        for group in ("wall", "mass"):
            self.assertEqual(K.scatter_of("Land_Cliff", 1, (100, 40, 30), True, out, group), 1)
            self.assertEqual(K.scatter_of("Land_Cliff", 1, (100.1, 40, 30), True, out, group), 0)


class Kit(unittest.TestCase):
    def test_a_made_up_zone(self):
        shapes = {"Land_Wall": box_model(12, 9, 3), "Land_Rock": box_model(2, 1.5, 2), "Land_Twice": box_model(2, 2, 2),
                  "Land_Plane": (np.array([[-2.0, 0, -2], [2, 0, -2], [2, 0, 2], [-2, 0, 2]]), np.array([[0, 1, 2], [0, 2, 3]])),
                  "Land_HidingHole_Base": box_model(5, 5, 5), "Land_Far": box_model(300, 80, 300), "Land_FarGround_A": box_model(60, 30, 60)}
        acts = [{"Gyaml": "Land_Wall", "Translate": [x, 0.0, 14.0], "Rotate": [0.0, r, 0.0]} for x, r in ((-10.0, 0.0), (0.0, 0.2), (10.0, -0.2))]
        acts += [{"Gyaml": "Land_Rock", "Translate": [x, 0.0, 8.0], "Scale": [s, s, s]} for x, s in ((-12.0, 1.0), (-4.0, 1.5), (3.0, 0.5), (11.0, 1.0))]
        acts += [{"Gyaml": "Land_Twice", "Translate": [x, 0.0, -8.0]} for x in (-5.0, 5.0)]
        acts += [{"Gyaml": "Land_Plane", "Translate": [x, 0.5, -3.0]} for x in (-6.0, 0.0, 6.0)]
        acts += [{"Gyaml": "Land_HidingHole_Base", "Translate": [x, 0.0, -14.0]} for x in (-8.0, 0.0, 8.0)]
        acts += [{"Gyaml": "Land_Far", "Translate": [x, 0.0, 900.0]} for x in (-900.0, 0.0, 900.0)]
        acts += [{"Gyaml": "Land_FarGround_A", "Translate": [0.0, 0.0, 0.0]}]
        acts += [{"Gyaml": "Land_NoShape", "Translate": [0.0, 0.0, 0.0]}, {"Gyaml": "Obj_Pot", "Translate": [1.0, 0.0, 1.0]},
                 {"Gyaml": "Obj_Rupee_Green", "Translate": [2.0, 0.0, 1.0]}, {"Gyaml": "Enemy_X", "Translate": [3.0, 0.0, 1.0]}]

        class Zs:
            def __init__(self, romfs):
                self.romfs = romfs

            def read(self, rel):
                return rel

        def terrain(romfs, tmap, box, res):
            n = int((box[1] - box[0]) / res)
            z = box[2] + (np.arange(n)[:, None] + 0.5) * res + np.zeros((1, n))
            ids = np.where(z > 15, 42, 43).astype(np.uint8)
            return np.where(z > 15, (z - 15) * 2.0, 0.0), ids

        old = (F.Zs, F.model_files, F.banc, F.bfres_triangles, F.terrain, K.area_box, K.ZONES)
        F.Zs, F.model_files, F.bfres_triangles, F.terrain = Zs, (lambda romfs: {n.lower(): n for n in shapes}), shapes.get, terrain
        F.banc = lambda zs, area, scene: acts if area == "A" else []
        K.area_box = lambda romfs, tmap: (-20.0, 20.0, -20.0, 20.0)
        K.ZONES = {"made": {"map": "A_01", "areas": [("A", "A_Child"), ("B", "B_Child")], "spacing_area": 0, "leave_out": ["HidingHole"]}}
        try:
            with tempfile.TemporaryDirectory(prefix="survivors-kit-") as tmp:
                kit = K.write_kit(tmp, tmp, "made")
                with open(Path(tmp) / "ai_kits" / "made" / "kit.json", encoding="utf-8") as f:
                    self.assertEqual(json.load(f), kit)
        finally:
            F.Zs, F.model_files, F.banc, F.bfres_triangles, F.terrain, K.area_box, K.ZONES = old
        self.assertEqual(set(kit), {"version", "zone", "path", "ids", "groups", "foliage", "models", "unread"})
        self.assertEqual((kit["version"], kit["zone"], kit["unread"]), (1, "made", ["Land_NoShape", "Obj_Pot"]))
        self.assertEqual(set(kit["path"]), {"real", "build"})
        self.assertEqual(kit["path"]["build"], 10.5)
        self.assertEqual(set(kit["ids"]), {"floor", "edge", "steep"})
        self.assertEqual((len(kit["ids"]["floor"]), len(kit["ids"]["edge"]), kit["ids"]["floor"][0], kit["ids"]["steep"]), (4, 2, 43, 42))
        self.assertEqual(list(kit["groups"]), list(K.GROUPS))
        for g in kit["groups"].values():
            self.assertEqual(set(g), {"per_m", "gap", "overlap", "turn", "band", "scale"})
            self.assertEqual(len(g["scale"]), 2)
        m = {x["name"]: x for x in kit["models"]}
        self.assertEqual(sorted(m), sorted(shapes))
        for x in kit["models"]:
            self.assertEqual(set(x) - {"relief"},
                             {"name", "group", "rises", "scatter", "count", "size", "lo", "hi", "open", "bottom", "top", "tilt", "edge"})
            self.assertEqual("relief" in x, x["name"] == "Land_Wall", x["name"])
            self.assertIn(x["group"], K.GROUPS)
        self.assertEqual({n: x["scatter"] for n, x in m.items()},
                         {"Land_Wall": 1, "Land_Rock": 1, "Land_Twice": 0, "Land_Plane": 0, "Land_HidingHole_Base": 0, "Land_Far": 0, "Land_FarGround_A": 0})
        self.assertEqual(m["Land_FarGround_A"]["group"], "prop")
        self.assertEqual((m["Land_Wall"]["group"], m["Land_Rock"]["group"], m["Land_Wall"]["count"], m["Land_Rock"]["count"]), ("wall", "rock", 3, 4))
        self.assertEqual((m["Land_Wall"]["rises"], m["Land_Rock"]["rises"]), (1, 0))
        self.assertEqual(m["Land_Wall"]["size"], [12.0, 9.0, 3.0])
        self.assertAlmostEqual(m["Land_Rock"]["bottom"], 0.0, places=3)
        self.assertAlmostEqual(m["Land_Rock"]["top"], 1.5, places=3)
        self.assertAlmostEqual(kit["groups"]["wall"]["gap"], 10.0, places=3)
        self.assertAlmostEqual(kit["groups"]["wall"]["turn"], np.degrees(0.2), places=2)
        self.assertAlmostEqual(kit["groups"]["wall"]["overlap"], 1 - 10 / 12, places=3)
        self.assertEqual(kit["groups"]["rock"]["scale"], [0.75, 1.25])
        self.assertGreater(kit["groups"]["rock"]["per_m"], 0)
        self.assertEqual(kit["groups"]["tree"]["per_m"], 0)


if __name__ == "__main__":
    unittest.main()
