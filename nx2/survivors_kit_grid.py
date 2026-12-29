"""Grid work for the Survivors kit scan (nx2/survivors_kit.py), in numpy alone."""
import numpy as np


def erode(m):
    p = np.pad(m, 1)
    return p[1:-1, 1:-1] & p[:-2, 1:-1] & p[2:, 1:-1] & p[1:-1, :-2] & p[1:-1, 2:]


def dilate(m):
    p = np.pad(m, 1)
    return p[1:-1, 1:-1] | p[:-2, 1:-1] | p[2:, 1:-1] | p[1:-1, :-2] | p[1:-1, 2:]


def opening(m, n):
    for _ in range(n):
        m = erode(m)
    for _ in range(n):
        m = dilate(m)
    return m


def label(mask):
    """(labels, count): the mask's pieces joined by their sides, numbered from 1; 0 outside"""
    nz, nx = mask.shape
    flat = np.zeros((nz, nx + 1), np.int8)
    flat[:, :nx] = mask
    d = np.diff(np.concatenate(([0], flat.ravel())))
    starts, ends = np.flatnonzero(d == 1), np.flatnonzero(d == -1)
    row, a, b = (starts // (nx + 1)).tolist(), (starts % (nx + 1)).tolist(), (ends % (nx + 1)).tolist()
    parent = list(range(len(a)))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    first = np.searchsorted(starts // (nx + 1), np.arange(nz + 1)).tolist()
    for r in range(1, nz):
        i, j, ie, je = first[r - 1], first[r], first[r], first[r + 1]
        while i < ie and j < je:
            if a[i] < b[j] and a[j] < b[i]:
                x, y = find(i), find(j)
                if x != y:
                    parent[max(x, y)] = min(x, y)
            if b[i] < b[j]:
                i += 1
            else:
                j += 1
    roots = np.array([find(i) for i in range(len(a))], np.int64)
    uniq, num = np.unique(roots, return_inverse=True)
    marks = np.zeros(nz * (nx + 1) + 1, np.int64)
    np.add.at(marks, starts, num + 1)
    np.add.at(marks, ends, -(num + 1))
    return np.cumsum(marks)[:-1].reshape(nz, nx + 1)[:, :nx].astype(np.int32), len(uniq)


def nearest(feature):
    """(distance in cells, row, column) of the nearest True cell for every cell; exact Euclidean"""
    nz, nx = feature.shape
    far = 4 * (nz + nx)
    col = np.arange(nx)[None, :]
    left = np.maximum.accumulate(np.where(feature, col, -far), 1)
    right = np.minimum.accumulate(np.where(feature, col, far)[:, ::-1], 1)[:, ::-1]
    use_left = col - left <= right - col
    gj = np.where(use_left, left, right)
    g2 = np.where(use_left, col - left, right - col).astype(np.float64) ** 2
    d2, bi, bj = g2.copy(), np.repeat(np.arange(nz)[:, None], nx, 1), gj.copy()
    rows = np.arange(nz)
    for k in range(1, nz):
        if k % 8 == 1 and k * k >= d2.max():
            break
        c = g2[:-k] + k * k
        t = c < d2[k:]
        d2[k:][t], bi[k:][t], bj[k:][t] = c[t], np.broadcast_to(rows[:-k, None], t.shape)[t], gj[:-k][t]
        c = g2[k:] + k * k
        t = c < d2[:-k]
        d2[:-k][t], bi[:-k][t], bj[:-k][t] = c[t], np.broadcast_to(rows[k:, None], t.shape)[t], gj[k:][t]
    return np.sqrt(d2), bi, bj


def local_max(a, r):
    """True where a cell is the highest of the square of 2r + 1 cells around it"""
    p = np.pad(a, r, constant_values=-np.inf)
    m = np.full(a.shape, -np.inf)
    for i in range(2 * r + 1):
        for j in range(2 * r + 1):
            np.maximum(m, p[i:i + a.shape[0], j:j + a.shape[1]], out=m)
    return a >= m


SPREAD = 0.7   # cells: the widest gap between two sample points of a triangle


def raster_top(tris, top):
    """Raises top (rows z, columns x) to the triangles' height: tris T x 3 x 3 of column, height, row in cells"""
    nz, nx = top.shape
    flat = top.reshape(-1)
    e = tris[:, [1, 2, 0]] - tris
    n = np.maximum(1, np.ceil(np.sqrt((e[..., 0] ** 2 + e[..., 2] ** 2).max(1)) / SPREAD)).astype(np.int64)
    step = 1 << np.ceil(np.log2(n)).astype(np.int64)
    for s in np.unique(step):
        i, j = np.meshgrid(np.arange(s + 1), np.arange(s + 1), indexing="ij")
        keep = i + j <= s
        w = np.stack([i[keep], j[keep], s - i[keep] - j[keep]], 1) / float(s)
        group = tris[step == s]
        chunk = max(1, 2000000 // len(w))
        for at in range(0, len(group), chunk):
            p = np.matmul(w[None], group[at:at + chunk]).reshape(-1, 3)
            c, r = np.floor(p[:, 0]).astype(np.int64), np.floor(p[:, 2]).astype(np.int64)
            ok = (c >= 0) & (c < nx) & (r >= 0) & (r < nz)
            np.maximum.at(flat, r[ok] * nx + c[ok], p[ok, 1])
