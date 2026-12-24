"""Takes pictures of the detailed trees from eight sides, for use in the distance.

    build/native-debug/apps/native/frontier_tree_meshes trees.bin
    python -I tools/picture_trees.py trees.bin assets

Needs Pillow and numpy, and the foliage image of pack_assets.py. The results are committed, so a
normal build does not run this. Run it again when the trees or the foliage image change.

The image has four rows of four: eight sides of the oak, then eight of the pine. Side k is seen from
the direction (sin a, 0, cos a) in the tree's own space, where a is k times 45 degrees.
"""
import math
import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pack_assets import DETAIL, SIZE, encoded, linear, save_cutout  # noqa: E402

CELL = SIZE // 4
FINE = 4  # rendered this many times larger, then averaged
LEAF_CARD = 12
FOOT = -0.5  # height of the picture's lower edge, in metres
SIZES = (10.4, 11.4)  # width and height covered; both match TreePicture in prop_meshes.cpp
VERTEX = np.dtype([("position", "<f4", 3), ("normal", "i1", 4), ("color", "u1", 4), ("uv", "<u2", 2)])


def read(path):
    data, at, trees = Path(path).read_bytes(), 0, []
    for _ in SIZES:
        vertices, indices = struct.unpack_from("<2I", data, at)
        v = np.frombuffer(data, VERTEX, vertices, at + 8)
        t = np.frombuffer(data, "<u4", indices, at + 8 + v.nbytes).reshape(-1, 3)
        at += 8 + v.nbytes + t.nbytes
        trees.append((v, t))
    assert at == len(data)
    return trees


def load_foliage(images):
    """Half size, which is about as fine as the pictures. Colour relative to the average leaf."""
    half = (SIZE // 2, SIZE // 2)
    color = linear(Image.open(images / "foliage-color.jpg").convert("RGB"))
    alpha = np.asarray(Image.open(images / "foliage-alpha.png").convert("L"))
    tone = color / color[alpha > 128].mean(0)
    tone = np.minimum(tone.mean(2, keepdims=True) * 0.4 + tone * 0.6, 3.5)  # as scan_tone in scans.wgsl
    tone = tone.reshape(half[0], 2, half[1], 2, 3).mean((1, 3))
    return tone.astype(np.float32), alpha.reshape(half[0], 2, half[1], 2).mean((1, 3)) > 127


def shade_grid(v, t, alpha):
    """How much of the sky reaches each part of the crown, on a coarse grid."""
    n, step = 56, 0.22
    origin = np.array([-n * step / 2, FOOT, -n * step / 2])
    dice = np.random.default_rng(5)
    p = v["position"][t]
    area = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1) / 2
    pick = dice.choice(len(t), 400_000, p=area / area.sum())
    a, b = dice.random((2, len(pick)))
    a, b = np.where(a + b > 1, 1 - a, a), np.where(a + b > 1, 1 - b, b)
    w = np.stack([1 - a - b, a, b], 1)[..., None]
    uv = ((v["uv"][t][pick] / 65535.0) * w).sum(1)
    solid = v["normal"][t[pick, 0], 3] // 8 != LEAF_CARD
    keep = solid | alpha[(uv[:, 1] * (len(alpha) - 1)).astype(int), (uv[:, 0] * (len(alpha) - 1)).astype(int)]
    cell = ((p[pick] * w).sum(1)[keep] - origin) / step
    density = np.zeros((n, n, n), np.float32)
    np.add.at(density, tuple(np.clip(cell, 0, n - 1).astype(int).T), area.sum() / len(pick) / step**3)
    # Leaves hang at all angles, so half of their area faces any one direction.
    light, total = np.zeros_like(density), 0.0
    for rise, turns in ((1.0, 1), (0.75, 5), (0.35, 6)):
        for k in range(turns):
            level = math.sqrt(1 - rise * rise)
            toward = np.array([math.cos(k * 2 * math.pi / turns) * level, rise, math.sin(k * 2 * math.pi / turns) * level])
            depth = np.zeros_like(density)
            for i in range(1, 26):
                s = np.rint(toward * i).astype(int)
                moved = np.zeros_like(density)
                to = tuple(slice(max(0, -o), n - max(0, o)) for o in s)
                of = tuple(slice(max(0, o), n - max(0, -o)) for o in s)
                moved[to] = density[of]
                depth += moved
            light += np.exp(-0.5 * step * depth) * (0.4 + 0.6 * rise)
            total += 0.4 + 0.6 * rise
    return light / total, origin, step


def side(job):
    """One picture: linear colour, and normals in the camera's axes, both with coverage."""
    path, images, tree, k = job
    v, t = read(path)[tree]
    tone, alpha = load_foliage(images)
    light, origin, step = shade_grid(v, t, alpha)
    n, size = CELL * FINE, SIZES[tree]
    angle = k * math.pi / 4
    toward = np.array([math.sin(angle), 0, math.cos(angle)])
    axes = np.stack([[math.cos(angle), 0, -math.sin(angle)], [0, 1, 0], toward])
    seen = v["position"] @ axes.T
    x, y = (seen[:, 0] / size + 0.5) * n, (1 - (seen[:, 1] - FOOT) / size) * n
    normals = v["normal"][:, :3] / 127.0 @ axes.T
    depth = np.full((n, n), -np.inf)
    color, facing = np.zeros((n, n, 3)), np.zeros((n, n, 3))
    for tri in t:
        px, py = x[tri], y[tri]
        x0, x1 = max(0, math.floor(px.min())), min(n, math.ceil(px.max()) + 1)
        y0, y1 = max(0, math.floor(py.min())), min(n, math.ceil(py.max()) + 1)
        area = (px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0])
        if abs(area) < 1e-6 or x0 >= x1 or y0 >= y1:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
        b = ((px[2] - px[1]) * (gy - py[1]) - (gx - px[1]) * (py[2] - py[1])) / area
        c = ((px[0] - px[2]) * (gy - py[2]) - (gx - px[2]) * (py[0] - py[2])) / area
        w = np.stack([b, c, 1 - b - c], 2)
        z = w @ seen[tri, 2]
        hit = (w >= 0).all(2) & (z > depth[y0:y1, x0:x1])
        own = v["color"][tri, :3] / 255.0
        paint = w @ own
        if v["normal"][tri[0], 3] // 8 == LEAF_CARD:
            uv = w @ (v["uv"][tri] / 65535.0) * len(alpha)
            u, r = (np.clip(uv[..., i], 0, len(alpha) - 1).astype(int) for i in (0, 1))
            hit &= alpha[r, u]
            paint = paint * tone[r, u]
        if not hit.any():
            continue
        cell = np.clip(((w @ v["position"][tri] - origin) / step), 0, len(light) - 1).astype(int)
        paint = paint * (0.45 + 0.55 * light[cell[..., 0], cell[..., 1], cell[..., 2]])[..., None]
        depth[y0:y1, x0:x1][hit] = z[hit]
        color[y0:y1, x0:x1][hit] = paint[hit]
        facing[y0:y1, x0:x1][hit] = (w @ normals[tri])[hit]
    cover = np.isfinite(depth)[..., None].astype(float)

    def shrink(a):
        return a.reshape(CELL, FINE, CELL, FINE, -1).mean((1, 3))
    amount = shrink(cover)
    known = np.maximum(amount, 1e-6)
    return tree, k, shrink(color * cover) / known, shrink(facing * cover) / known, amount[..., 0]


def main():
    path, out = sys.argv[1], Path(sys.argv[2]) / "materials"
    color, facing = np.zeros((SIZE, SIZE, 3)), np.zeros((SIZE, SIZE, 3))
    cover = np.zeros((SIZE, SIZE))
    with ProcessPoolExecutor(6) as pool:
        for tree, k, c, f, a in pool.map(side, [(path, out, tree, k) for tree in range(2) for k in range(8)]):
            row, column = (tree * 2 + k // 4) * CELL, k % 4 * CELL
            at = np.s_[row:row + CELL, column:column + CELL]
            color[at], facing[at], cover[at] = c, f, a
            rows, columns = np.nonzero(a > 0.02)
            print(f"tree {tree} side {k}: x {columns.min()}-{columns.max()} y {rows.min()}-{rows.max()} of {CELL}")
    picture = encoded(color)
    picture.putalpha(Image.fromarray((cover * 255 + 0.5).astype(np.uint8)))
    save_cutout(out, "trees", picture, {})
    # Neighbours of see-through pixels are averaged in, so spread the normals outwards as well.
    small = SIZE // DETAIL
    weight = cover.reshape(DETAIL, small, DETAIL, small).mean((1, 3))[..., None]
    normal = (facing * cover[..., None]).reshape(DETAIL, small, DETAIL, small, 3).mean((1, 3))
    known = weight.copy()
    for _ in range(12):
        grown = [sum(np.roll(a, (i, j), (0, 1)) for i in (-1, 0, 1) for j in (-1, 0, 1)) for a in (normal, known)]
        empty = known[..., 0] < 1e-3
        normal[empty], known[empty] = grown[0][empty], grown[1][empty]
    normal = normal / np.maximum(known, 1e-6)
    normal[known[..., 0] < 1e-3] = (0, 0.3, 0.9)
    normal /= np.maximum(np.linalg.norm(normal, axis=2, keepdims=True), 1e-6)
    detail = np.dstack([normal[..., :2] * 0.5 + 0.5, np.full((DETAIL, DETAIL), 0.95)])
    Image.fromarray((detail * 255 + 0.5).astype(np.uint8)).save(
        out / "trees-detail.jpg", quality=88, subsampling=0, optimize=True)


if __name__ == "__main__":
    main()
