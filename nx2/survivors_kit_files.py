"""The game's file formats the Survivors kit scan (nx2/survivors_kit.py) reads."""
import math
import os
import re
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import scene_assets  # noqa: E402


def u16(b, o): return struct.unpack_from("<H", b, o)[0]
def u32(b, o): return struct.unpack_from("<I", b, o)[0]
def u64(b, o): return struct.unpack_from("<Q", b, o)[0]
def s16(b, o): return struct.unpack_from("<h", b, o)[0]


class Zs:
    """The romfs's .zs files: each of Pack/ZsDic.pack.zs's dictionaries is tried, the one of the file's kind first"""

    def __init__(self, romfs):
        import zstandard
        self.romfs = romfs
        self.z = zstandard
        with open(os.path.join(romfs, *scene_assets.ZSDIC.split("/")), "rb") as f:
            b = zstandard.ZstdDecompressor().decompressobj().decompress(f.read())
        self.dicts = {name: zstandard.ZstdCompressionDict(b[s:e]) for name, (s, e) in scene_assets.sarc_files(b).items()}

    def order(self, rel):
        first = "bcett.byml.zsdic" if rel.endswith(".bcett.byml.zs") else "pack.zsdic" if rel.endswith(".pack.zs") else "zs.zsdic"
        return [n for n in (first,) if n in self.dicts] + [n for n in self.dicts if n != first] + [None]

    def read(self, rel):
        with open(os.path.join(self.romfs, *rel.split("/")), "rb") as f:
            raw = f.read()
        for name in self.order(rel):
            d = self.z.ZstdDecompressor(dict_data=self.dicts[name]) if name else self.z.ZstdDecompressor()
            try:
                return d.decompressobj().decompress(raw)
            except self.z.ZstdError:
                pass
        raise ValueError("no dictionary fits " + rel)


def byml_strings(d, off):
    if not off:
        return []
    n = u32(d, off) >> 8
    offs = struct.unpack_from("<%dI" % (n + 1), d, off + 4)
    return [d[off + offs[i]:d.index(b"\0", off + offs[i])].decode("utf-8", "replace") for i in range(n)]


def byml(d):
    """A little-endian BYML file as dicts, lists, strings, numbers, bools, None and bytes"""
    if d[:2] != b"YB":
        raise ValueError("not a little-endian BYML")
    key_at, str_at, root = struct.unpack_from("<III", d, 4)
    keys, strs = byml_strings(d, key_at), byml_strings(d, str_at)

    def value(t, v):
        if t == 0xA0: return strs[v]
        if t in (0xC0, 0xC1): return node(v)
        if t == 0xD0: return bool(v)
        if t == 0xD1: return struct.unpack("<i", struct.pack("<I", v))[0]
        if t == 0xD2: return struct.unpack("<f", struct.pack("<I", v))[0]
        if t == 0xD3: return v
        if t == 0xD4: return struct.unpack_from("<q", d, v)[0]
        if t == 0xD5: return struct.unpack_from("<Q", d, v)[0]
        if t == 0xD6: return struct.unpack_from("<d", d, v)[0]
        if t == 0xFF: return None
        if t == 0xA1: return d[v + 4:v + 4 + u32(d, v)]
        raise ValueError("BYML type %#x" % t)

    def node(off):
        t, n = d[off], u32(d, off) >> 8
        if t == 0xC0:
            base = off + 4 + ((n + 3) & ~3)
            return [value(d[off + 4 + i], u32(d, base + 4 * i)) for i in range(n)]
        if t == 0xC1:
            out = {}
            for i in range(n):
                e = off + 4 + 8 * i
                out[keys[u32(d, e) & 0xFFFFFF]] = value(d[e + 3], u32(d, e + 4))
            return out
        raise ValueError("BYML node %#x" % t)

    return node(root) if root else {}


def banc(zs, area, scene):
    """the actors of a scene, its Static and Dynamic lists together"""
    out = []
    for kind in ("Static", "Dynamic"):
        rel = "Banc/%s/%s_%s.bcett.byml.zs" % (area, scene, kind)
        if os.path.isfile(os.path.join(zs.romfs, *rel.split("/"))):
            out += byml(zs.read(rel)).get("Actors", [])
    return out


def tscb_areas(d):
    """[(tile name, centre x, centre z, size)] in metres, of a terrain map's .tscb"""
    scale = struct.unpack_from("<f", d, 0x10)[0]
    n = u32(d, 0x38)
    arr = 0x78 + u32(d, 0x78)
    strs = {m.start(): m.group()[:-1].decode() for m in re.finditer(rb"[0-9A-Za-z_]{4,}\x00", d)}
    out = []
    for i in range(n):
        a = arr + 4 * i + u32(d, arr + 4 * i)
        x, z, s = struct.unpack_from("<3f", d, a)
        out.append((strs.get(a + 0x60 + u32(d, a + 0x60), "?"), x * scale, z * scale, s * scale))
    return out


W = 260   # texels a side of a tile's plane: 256 of its own and 2 each side shared with its neighbours
PLANE = 417792   # bytes of one 260 x 260 plane of 4 bytes a texel in the GPU's block-linear layout
_y, _xb = np.mgrid[0:W, 0:W * 4]
_gob = ((_xb % 64) // 32) * 256 + ((_y % 8) // 4) * 128 + ((_xb % 32) // 16) * 64 + ((_y % 4) // 2) * 32 + (_y % 2) * 16 + (_xb % 16)
ADDR = (((_y // 128) * 17 + _xb // 64) * 8192 + ((_y % 128) // 8) * 512 + _gob).ravel()
del _y, _xb, _gob


def tile_raw(path):
    import zstandard
    with open(path, "rb") as f:
        d = f.read()
    usz, csz = struct.unpack_from("<II", d, 12)
    return zstandard.ZstdDecompressor().decompress(d[20:20 + csz], max_output_size=usz)


def tile_heights(raw):
    """a .hght tile's 256 x 256 heights in metres, rows z"""
    g = 0x2C + u32(raw, 0x2C)
    h = np.frombuffer(raw, np.uint8, PLANE, g)[ADDR].reshape(W, W, 4).copy().view("<f4")[..., 0]
    return h[2:258, 2:258].astype(np.float64) * 800


def tile_ids(raw):
    """a .mate tile's 256 x 256 ground ids, each texel's heaviest, rows z"""
    b = np.frombuffer(raw, np.uint8, 2 * PLANE, 0x34)
    ids, wts = b[:PLANE][ADDR].reshape(W, W, 4), b[PLANE:][ADDR].reshape(W, W, 4)
    return np.take_along_axis(ids, wts.argmax(-1)[..., None], -1)[..., 0][2:258, 2:258]


def terrain(romfs, tmap, box, res):
    """(heights, ids) of a map over box (x0, x1, z0, z1), res metres a cell, rows z; NaN and 127 where it has no tile"""
    x0, x1, z0, z1 = box
    nx, nz = int((x1 - x0) / res), int((z1 - z0) / res)
    H, ids, best = np.full((nz, nx), np.nan), np.full((nz, nx), 127, np.uint8), np.full((nz, nx), 1e9)
    folder = os.path.join(romfs, "TerrainArc", tmap)
    with open(folder + ".tscb", "rb") as f:
        areas = tscb_areas(f.read())
    cx, cz = x0 + (np.arange(nx) + 0.5) * res, z0 + (np.arange(nz) + 0.5) * res
    for name, x, z, s in areas:
        if x + s / 2 < x0 or x - s / 2 > x1 or z + s / 2 < z0 or z - s / 2 > z1:
            continue
        p = os.path.join(folder, name + ".hght")
        if not os.path.isfile(p):
            continue
        jx, jz = np.floor((cx - (x - s / 2)) / s * 256).astype(int), np.floor((cz - (z - s / 2)) / s * 256).astype(int)
        okx, okz = (jx >= 0) & (jx < 256), (jz >= 0) & (jz < 256)
        if not okx.any() or not okz.any():
            continue
        sub = np.ix_(np.flatnonzero(okz), np.flatnonzero(okx))
        better = best[sub] > s
        if not better.any():
            continue
        take = np.ix_(jz[okz], jx[okx])
        H[sub] = np.where(better, tile_heights(tile_raw(p))[take], H[sub])
        m = os.path.join(folder, name + ".mate")
        if os.path.isfile(m):
            ids[sub] = np.where(better, tile_ids(tile_raw(m))[take], ids[sub])
        best[sub] = np.where(better, s, best[sub])
    return H, ids


def rotation(r):
    """the matrix of an actor's Rotate (radians): Rz Ry Rx"""
    x, y, z = (float(v) for v in r)
    cx, sx, cy, sy, cz, sz = math.cos(x), math.sin(x), math.cos(y), math.sin(y), math.cos(z), math.sin(z)
    return np.array([[cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx],
                     [sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx],
                     [-sy, cy * sx, cy * cx]])


def bones_at_rest(b, model):
    sk = u64(b, model + 0x18)
    if b[sk:sk + 4] != b"FSKL":
        return []
    bones, count = u64(b, sk + 0x10), u16(b, sk + 0x38)
    world = []
    for i in range(count):
        o = bones + 0x58 * i
        f = struct.unpack_from("<10f", b, o + 0x30)
        sc, ro, tr = f[0:3], f[3:7], f[7:10]
        if u32(b, o + 0x2C) & 0x1000:
            r = rotation(ro[:3])
        else:
            x, y, z, w = ro
            r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                          [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                          [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        m = np.eye(4)
        m[:3, :3] = r * np.array(sc)[None, :]
        m[:3, 3] = tr
        p = s16(b, o + 0x22)
        world.append(world[p] @ m if 0 <= p < i else m)
    return world


def positions(b, base, count, stride, off, fmt):
    raw = np.frombuffer(b, np.uint8, count * stride, base).reshape(count, stride)[:, off:off + 12]
    raw = np.ascontiguousarray(raw)
    if fmt == 0x1505:   # three 16-bit floats
        return raw[:, :6].copy().view(np.float16).astype(np.float64)
    if fmt in (0x1805, 0x1D05):   # three 32-bit floats
        return raw[:, :12].copy().view(np.float32).astype(np.float64)
    return None


def plain_shape(b, s, buffers):
    vt, mesh = u64(b, s + 0x10), u64(b, s + 0x18)
    count, stride = u32(b, vt + 0x50), u32(b, u64(b, vt + 0x38))
    data = buffers + u32(b, vt + 0x48)
    prim, isize = u32(b, mesh + 0x24), 4 if u32(b, mesh + 0x28) == 2 else 2
    icount, first = u32(b, mesh + 0x2C), u32(b, mesh + 0x30)
    if prim != 3 or not stride or not count:
        return None
    found, bone_at, attrs = None, None, u64(b, vt + 0x08)
    for a in range(b[vt + 0x4C]):
        at = attrs + 0x10 * a
        name = u64(b, at)
        if b[name + 2:name + 2 + u16(b, name)] == b"_p0":
            found = (u32(b, at + 8), u16(b, at + 12))
        elif b[name + 2:name + 2 + u16(b, name)] == b"_i0":
            bone_at = u16(b, at + 12)
    if not found:
        return None
    pos = positions(b, data, count, stride, found[1], found[0])
    if pos is None:
        return None
    ind = np.frombuffer(b, "<u4" if isize == 4 else "<u2", icount - icount % 3, buffers + u32(b, mesh + 0x20)).astype(np.int64) + first
    return pos, np.where(ind < count, ind, 0).reshape(-1, 3), bone_at, data, stride


def packed_bits(rec, n_uv, n_col):
    """(bits of x, y and z, bits a vertex) of a packed shape's cluster record"""
    xyz = [int((u64(rec, 8) >> sh) & 0x1FFFFF).bit_length() for sh in (0, 21, 42)]
    at = sum(xyz) + 2 * (6 + (rec[0x14] & 15)) + (17 if u32(rec, 0x1C) == 2 else 0)
    for j in range(n_uv):
        hi = u32(rec, 36 + 8 * j)
        at += ((hi >> 24) & 15) + 1 + ((hi >> 28) & 15) + 1
    for j in range(n_col):
        lo = u32(rec, 32 + 8 * (n_uv + j))
        at += (8 if (lo >> 4) & 15 == 15 else 32) * sum(1 for c in range(4) if not (lo >> c) & 1)
    return xyz, at


def packed_shape(b, s, buffers):
    """(positions, triangles) of a packed shape's finest level; the layout: notes of packed_mesh.py (triforce-tools)"""
    h = u64(b, s + 0x18)
    k = buffers + u64(b, u64(b, h + 0x18))
    origin, step = np.array(struct.unpack_from("<3f", b, k), np.float64), struct.unpack_from("<f", b, k + 12)[0]
    cum = struct.unpack_from("<16I", b, k + 0x14)
    total, data = cum[max(1, b[h + 0x45]) - 1], k + 0x54
    if not total or not cum[0]:
        return None
    size = (u32(b, data + 0x14) >> 4) // total
    if size < 32 or (size - 32) % 8:
        return None
    extra = (size - 32) // 8
    recs = [b[data + size * i:data + size * (i + 1)] for i in range(cum[0])]
    votes = [sum(packed_bits(r, n, extra - n)[1] == (u32(r, 0x18) & 0x1FF) for r in recs[:64]) for n in range(extra + 1)]
    n_uv = max(range(extra + 1), key=lambda n: (votes[n], n))
    if not votes[n_uv]:
        return None
    P, T, base = [], [], 0
    for rec in recs:
        nv, nt = rec[0x13], rec[0x12]
        xyz, bpv = packed_bits(rec, n_uv, extra - n_uv)
        if bpv != (u32(rec, 0x18) & 0x1FF):
            return None
        ib = max(1, (nv - 1).bit_length())
        bits = np.unpackbits(np.frombuffer(b, np.uint8, (nv * bpv + nt * 3 * ib + 7) // 8, data + (u32(rec, 0x14) >> 4)), bitorder="little")

        def read(starts, w):
            if not w:
                return np.zeros(len(starts), np.int64)
            return (bits[starts[:, None] + np.arange(w)].astype(np.int64) << np.arange(w)).sum(1)

        v0, at, q = np.arange(nv, dtype=np.int64) * bpv, 0, []
        for w, sh in zip(xyz, (0, 21, 42)):
            q.append(read(v0 + at, w) + int((u64(rec, 0) >> sh) & 0x1FFFFF))
            at += w
        P.append(np.stack(q, 1) * step + origin)
        T.append(read(nv * bpv + np.arange(nt * 3, dtype=np.int64) * ib, ib).reshape(-1, 3) + base)
        base += nv
    return np.concatenate(P), np.concatenate(T)


def bfres_triangles(b):
    """(vertices N x 3, triangles M x 3) of a BFRES file's first model at rest, metres; None when no shape is read"""
    if b[:4] != b"FRES":
        return None
    pool, model = u64(b, 0xB0), u64(b, 0x28)
    if not pool or not model:
        return None
    buffers, shapes = u64(b, pool + 8), u64(b, model + 0x28)
    world = bones_at_rest(b, model)
    mat_bones = u64(b, u64(b, model + 0x18) + 0x18) if world else 0
    verts, tris, base = [], [], 0
    for si in range(u16(b, model + 0x6A)):
        s = shapes + 0x60 * si
        if b[s + 4] & 0x10:
            got = packed_shape(b, s, buffers)
            if got is None:
                continue
            pos, ind = got
            count = len(pos)
        else:
            got = plain_shape(b, s, buffers)
            if got is None:
                continue
            pos, ind, bone_at, data, stride = got
            count = len(pos)
        skin, own = b[s + 0x5A], u16(b, s + 0x54)
        if skin == 0 and own < len(world):
            pos = pos @ world[own][:3, :3].T + world[own][:3, 3]
        elif skin == 1 and world and not b[s + 4] & 0x10 and bone_at is not None:
            bi = np.frombuffer(b, np.uint8, count * stride, data).reshape(count, stride)[:, bone_at].astype(np.int64)
            bone = np.frombuffer(b, "<u2", int(bi.max()) + 1, mat_bones)[bi]
            m = np.stack(world + [np.eye(4)])[np.minimum(bone, len(world))]
            pos = np.einsum("nij,nj->ni", m[:, :3, :3], pos) + m[:, :3, 3]
        verts.append(pos)
        tris.append(ind + base)
        base += count
    if not verts:
        return None
    return np.concatenate(verts), np.concatenate(tris)


def model_files(romfs):
    """{model name in lower case: its file under Model/}"""
    out = {}
    for f in sorted(os.listdir(os.path.join(romfs, "Model"))):
        if f.endswith(".bfres.zs"):
            out.setdefault(f[:-len(".bfres.zs")].rsplit(".", 1)[-1].lower(), "Model/" + f)
    return out


def foliage_points(raw):
    """a version 4 .flnt list's instances as x, y, z in metres"""
    ver, n = struct.unpack_from("<II", raw, 0)
    if ver != 4:
        raise ValueError("foliage list version %d" % ver)
    cells = np.frombuffer(raw, np.uint8, 4 * n, 0x20).reshape(n, 4)
    o = 0x20 + 4 * n
    offs = np.frombuffer(raw, "<u4", n + 1, o).astype(np.int64)
    inst = np.frombuffer(raw, np.uint8, 12 * int(offs[-1]), o + 4 * (n + 1)).reshape(-1, 12)
    rep = np.repeat(np.arange(n), np.diff(offs))
    return (cells[rep, :3].astype(np.float64) - 127) * 4.0 + inst[:, :3].astype(np.float64) / 64   # a cell is 4 m, a step 1/256 of it
