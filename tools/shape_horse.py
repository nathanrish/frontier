"""Shapes the horse the game ships, from nothing but the numbers in this file and horse_field.py.

    python -I tools/shape_horse.py assets

Needs numpy, and takes about a minute and a half. The body is a field of distances to rounded limbs and muscles
that melt into each other, turned into triangles. Hair, saddle and bridle are laid onto the same
field. The result is committed, so a normal build does not run this. Units are metres; the horse
faces -Z and stands on y = 0. The file has the layout of people.bin, without clips and with colours.
"""
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import horse_field as shape  # noqa: E402
from horse_field import GridMesh, Horse, ball, carve, cone, gradient, melt, onto  # noqa: E402
from pack_assets import collapse  # noqa: E402

SIZE = 1.07  # The numbers below are for a small horse. This makes it 1.6 metres at the withers.
PLAIN, CLOTH, HIDE = 0, 5, 6  # Kinds of surface, see mesh.h.
BLACK, LEATHER, DARK_LEATHER = (0.016, 0.012, 0.010), (0.135, 0.058, 0.024), (0.060, 0.026, 0.013)
METAL, WOOL, STRIPE = (0.33, 0.31, 0.28), (0.215, 0.040, 0.030), (0.42, 0.36, 0.26)


def back(joint):
    return (joint[0], joint[1], joint[2] - shape.SHORTER)


# Parent, place. Each leg has five joints: near fore, off fore, near hind, off hind. +X comes first.
CROWN_OF_BLADE = (0.10, 1.40, -0.44)
LEGS = [[CROWN_OF_BLADE, shape.ELBOW, shape.KNEE, shape.FETLOCK, shape.HOOF],
        [back(j) for j in (shape.HIP, shape.STIFLE, shape.HOCK, shape.HIND_FETLOCK, shape.HIND_HOOF)]]
BONES = [(-1, (0, 1.25, -0.05)), (0, (0, 1.32, 0.18)), (0, (0, 1.30, -0.56)), (2, (0, 1.60, -0.87)), (3, (0, 1.85, -1.08)),
         (1, (0, 1.36, 0.74)), (5, (0, 1.13, 0.85)), (6, (0, 0.88, 0.86))]
BODY, RUMP, NECK, NECK2, HEAD, TAIL, TAIL2, TAIL3 = range(8)
FIRST_LEG = 8
for index in range(4):
    for k, place in enumerate(LEGS[index // 2]):
        parent = (BODY if index < 2 else RUMP) if k == 0 else len(BONES) - 1
        BONES.append((parent, (place[0] * (1 - 2 * (index % 2)), *place[1:])))


def ramp(x, low, high):
    t = np.clip((x - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def weights_of(points):
    """How much each joint moves each point."""
    w = np.zeros((len(points), len(BONES)))
    x, y, z = points.T
    rump = ramp(z, -0.10, 0.40)
    place = lambda j: np.array(BONES[j][1])
    beyond = lambda at, way, width: ramp((points - at) @ (np.array(way) / np.linalg.norm(way)), -width, width)
    neck = beyond((0, 1.33, -0.62), (0, 0.62, -0.78), 0.17) * ramp(y, 1.02, 1.22)
    neck2 = beyond(place(NECK2), (0, 0.80, -0.60), 0.16) * neck
    head = beyond(place(HEAD) + [0, -0.02, -0.02], (0, 0.25, -0.97), 0.075) * neck2
    w[:, BODY], w[:, RUMP] = (1 - neck) * (1 - rump), (1 - neck) * rump
    w[:, NECK], w[:, NECK2], w[:, HEAD] = neck - neck2, neck2 - head, head
    for leg in range(4):
        joints = FIRST_LEG + leg * 5 + np.arange(5)
        side = 1 - 2 * (leg % 2)
        middle, near, far, top, low = ((-0.45, 0.15, 0.27, 1.36, 1.00) if leg < 2 else (0.38, 0.20, 0.34, 1.32, 1.00))
        share = (1 - ramp(np.abs(z - middle), near, far)) * (1 - ramp(y, low, top)) * ramp(x * side, 0.0, 0.10)
        share = np.where(y < 0.80, x * side > 0, share) * np.where(y < 0.80, (z < 0) == (leg < 2), True)
        w *= 1 - share[:, None]
        rest = share
        for k in range(1, 5):
            above, here = place(joints[k - 1]), place(joints[k])
            after = place(joints[k + 1]) if k < 4 else here + [0, -0.07, -0.02]
            way = (here - above) / np.linalg.norm(here - above) + (after - here) / np.linalg.norm(after - here)
            past = beyond(here, way, (0, 0.085, 0.045, 0.026, 0.012)[k]) * rest
            w[:, joints[k - 1]] += rest - past
            rest = past
        w[:, joints[4]] += rest
    return w


class Part:
    def __init__(self, points, triangles, colors, kind, normals=None, weights=None):
        self.points, self.triangles = np.array(points, float), np.array(triangles, int)
        self.colors = np.broadcast_to(np.array(colors, float), self.points.shape).copy()
        self.kind = np.full(len(self.points), kind)
        self.normals = self.facing() if normals is None else np.array(normals)
        self.weights = weights_of(self.points) if weights is None else np.array(weights, float)

    def facing(self):
        a, b, c = (self.points[self.triangles[:, k]] for k in range(3))
        out, n = np.zeros_like(self.points), np.cross(b - a, c - a)
        for k in range(3):
            np.add.at(out, self.triangles[:, k], n)
        return out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-12)

    def fewer(self, target):
        if len(self.triangles) <= target:
            return self
        kept = collapse(self.points, self.triangles, target)
        used, index = np.unique(kept, return_inverse=True)
        part = Part(self.points[used], index.reshape(-1, 3), self.colors[used], 0, self.normals[used], self.weights[used])
        part.kind = self.kind[used]
        return part


def mixed(a, b, t):
    return np.array(a) * (1 - t[:, None]) + np.array(b) * t[:, None]


def noise(points, scale, seed=0):
    """Smooth random numbers from 0 to 1."""
    q = points * scale
    cell, f = np.floor(q).astype(np.int64), q - np.floor(q)
    f, out = f * f * (3 - 2 * f), 0
    for corner in np.ndindex(2, 2, 2):
        c = cell + corner
        h = np.sin(c @ np.array([127.1, 311.7, 74.7]) + seed * 17.3) * 43758.5453
        out = out + (h - np.floor(h)) * np.prod(np.where(corner, f, 1 - f), axis=1)
    return out


def coat(points, normals):
    """A bay with a star and stripe, and one white sock."""
    x, y, z = points.T
    color = mixed((0.150, 0.060, 0.026), (0.215, 0.094, 0.040), noise(points, 5.0) * 0.7 + 0.3 * noise(points, 17.0, 1))
    under = ramp(-normals[:, 1], 0.1, 0.9) * ramp(y, 0.75, 0.9)
    color = mixed(color, (0.24, 0.130, 0.068), under * 0.6)
    legs = 1 - ramp(y + 0.05 * (noise(points, 24.0, 3) - 0.5), 0.52, 0.80)
    color = mixed(color, BLACK, legs * 0.94)
    muzzle = 1 - ramp((points - [0, 1.545, -1.455]) @ np.array([0, 0.62, 0.78]), 0.0, 0.13)
    color = mixed(color, (0.028, 0.020, 0.018), muzzle * (z < -1.2) * 0.92)
    tips = ramp(y, 2.02, 2.09)
    color = mixed(color, BLACK, tips * 0.8)
    inner = np.clip(-ball(np.abs(points * [1, 0, 0]) + points * [0, 1, 1], (0.074, 2.015, -1.140), (0.018, 0.062, 0.026), 0.10) / 0.006, 0, 1)
    color = mixed(color, (0.045, 0.026, 0.020), inner)
    wide = 0.020 + 0.016 * np.exp(-((y - 1.835) / 0.035) ** 2) + 0.008 * noise(points, 30.0, 5)
    blaze = (1 - ramp(np.abs(x + 0.004), wide * 0.8, wide * 1.15)) * ramp(y, 1.60, 1.64) * (1 - ramp(y, 1.86, 1.885)) * (z < -1.18) * (normals[:, 2] < -0.2)
    color = mixed(color, (0.62, 0.57, 0.50), blaze)
    sock = (1 - ramp(y + 0.03 * noise(points, 40.0, 7), 0.27, 0.30)) * (x < 0) * (z > 0)
    color = mixed(color, (0.55, 0.50, 0.43), sock)
    hoof = 1 - ramp(y, 0.082, 0.088)
    return mixed(color, (0.050, 0.038, 0.030), hoof)


def ribbon(path, normals, widths, colors, kind, weights=None):
    """A flat strip along a path, facing the way the normals do."""
    path, normals = np.array(path, float), np.array(normals, float)
    along = np.gradient(path, axis=0)
    across = np.cross(normals, along)
    across /= np.maximum(np.linalg.norm(across, axis=1, keepdims=True), 1e-9)
    half = across * np.broadcast_to(widths, len(path))[:, None] / 2
    points = np.stack([path - half, path + half], 1).reshape(-1, 3)
    n = len(path)
    quads = np.array([[2 * i, 2 * i + 1, 2 * i + 2, 2 * i + 1, 2 * i + 3, 2 * i + 2] for i in range(n - 1)]).reshape(-1, 3)
    colors = np.repeat(np.broadcast_to(np.array(colors, float), (n, 3)), 2, 0)
    if weights is not None:
        weights = np.repeat(np.broadcast_to(weights, (n, len(BONES))), 2, 0)
    turned = np.repeat(normals / np.linalg.norm(normals, axis=1, keepdims=True), 2, 0)
    # A slight curve across the strip catches the light like a rounded lock.
    turned += np.stack([-across, across], 1).reshape(-1, 3) * 0.45
    return Part(points, quads, colors, kind, turned / np.linalg.norm(turned, axis=1, keepdims=True), weights)


def spread(points, count):
    points = np.array(points, float)
    steps = np.append(0, np.cumsum(np.linalg.norm(np.diff(points, axis=0), axis=1)))
    at = np.linspace(0, steps[-1], count)
    return np.stack([np.interp(at, steps, points[:, i]) for i in range(3)], 1)


def strap(corners, count, width, color, offset=0.007, field=Horse.body):
    path = onto(field, spread(corners, count), offset)
    return ribbon(path, gradient(field, path), width, color, PLAIN)


def mirrored(corners):
    return [(-x, y, z) for x, y, z in corners]


def around(z_low, z_high, a_low, a_high, offset, rows, columns, color):
    """A sheet lying on the barrel. Angles run from the top of the back, in degrees, down to the left and right."""
    grid = []
    for z in np.linspace(z_low, z_high, rows):
        a = np.radians(np.linspace(a_low, a_high, columns))
        way = np.stack([np.sin(a), np.cos(a), 0 * a], 1)
        far = np.full(columns, 0.12)
        for _ in range(40):
            far += (offset - Horse.body(np.array([0, 1.17, z]) + way * far[:, None])) * 0.8
        grid.append(np.array([0, 1.17, z]) + way * far[:, None])
    points = np.concatenate(grid)
    quads = [[i * columns + j + k for k in (0, 1, columns, 1, columns + 1, columns)] for i in range(rows - 1) for j in range(columns - 1)]
    part = Part(points, np.array(quads).reshape(-1, 3), color, CLOTH)
    if np.mean(np.sum(part.normals * (points - [0, 1.17, 0]) * [1, 1, 0], 1)) < 0:
        part.triangles = part.triangles[:, ::-1]
        part.normals = -part.normals
    return part


def saddle_field(p):
    q = np.stack([np.abs(p[:, 0]), p[:, 1], p[:, 2]], 1)
    under = Horse.body(p) - 0.030
    seat = np.maximum(ball(q, (0, 1.545, -0.10), (0.215, 0.085, 0.265)), -under)
    seat = melt(seat, cone(q, (0, 1.600, 0.115), (0.135, 1.555, 0.080), 0.030, 0.026), 0.05)    # cantle
    seat = melt(seat, cone(q, (0, 1.620, 0.128), (0.085, 1.605, 0.112), 0.022, 0.020), 0.03)
    seat = melt(seat, cone(q, (0, 1.610, -0.300), (0.115, 1.520, -0.275), 0.045, 0.045), 0.04)  # swell
    seat = carve(seat, ball(q, (0, 1.690, -0.095), (0.150, 0.095, 0.190)), 0.03)                # where the rider sits
    horn = cone(q, (0, 1.61, -0.310), (0, 1.695, -0.345), 0.022, 0.018)
    horn = melt(horn, ball(q, (0, 1.705, -0.350), (0.036, 0.013, 0.036), 0.3), 0.01)
    return melt(seat, horn, 0.02)


def tack():
    """Blanket, saddle, girth, stirrups and bridle."""
    parts = []
    blanket = around(-0.44, 0.24, -62, 62, 0.014, 13, 25, WOOL)
    x, y, z = blanket.points.T
    for low, high in ((-0.44, -0.41), (0.21, 0.25), (0.13, 0.155), (-0.36, -0.33)):
        blanket.colors[(z > low) & (z < high)] = STRIPE
    parts.append(blanket)
    skirt = around(-0.37, 0.17, -47, 47, 0.030, 10, 17, LEATHER)
    skirt.kind[:] = PLAIN
    parts.append(skirt)
    grid = GridMesh(saddle_field, np.arange(-0.24, 0.245, 0.009), np.arange(1.43, 1.74, 0.009), np.arange(-0.42, 0.18, 0.009))
    top = Part(grid.points, grid.triangles, LEATHER, PLAIN, grid.normals).fewer(1500)
    top.colors = mixed(LEATHER, DARK_LEATHER, 0.75 * noise(top.points, 13.0) + 0.25 * (top.points[:, 1] > 1.64))
    parts.append(top)
    for side in (1, -1):
        fender = around(-0.21, -0.02, 30, 88, 0.045, 6, 12, LEATHER)
        fender.points[:, 0] *= side
        fender.normals[:, 0] *= side
        narrow = 1 - 0.55 * ramp(-fender.points[:, 1], -1.36, -1.10)
        fender.points[:, 2] = -0.115 + (fender.points[:, 2] + 0.115) * narrow
        fender.kind[:] = PLAIN
        parts.append(fender)
        low = fender.points[:, 1].min()
        out = side * 0.315
        parts.append(ribbon([(out, low + 0.02, -0.115), (out + side * 0.006, low - 0.10, -0.120), (out + side * 0.006, 0.965, -0.125)],
                            [(side, 0, 0)] * 3, 0.045, DARK_LEATHER, PLAIN))
        bow = [(out + side * 0.006, 0.97 + 0.075 * np.sin(a) - 0.075, -0.125 + 0.062 * np.cos(a)) for a in np.linspace(-0.15, np.pi + 0.15, 9)]
        parts.append(ribbon(bow, [(0, np.sin(a), np.cos(a)) for a in np.linspace(-0.15, np.pi + 0.15, 9)], 0.055, DARK_LEATHER, PLAIN))
        tread = np.array([[out - side * 0.045, 0.885, -0.19], [out + side * 0.055, 0.885, -0.19], [out - side * 0.045, 0.885, -0.06], [out + side * 0.055, 0.885, -0.06]])
        parts.append(Part(tread, [[0, 2, 1], [1, 2, 3]], DARK_LEATHER, PLAIN, [[0, 1, 0]] * 4))
    parts.append(around(-0.285, -0.215, 60, 300, 0.012, 3, 28, DARK_LEATHER))                        # girth
    parts[-1].kind[:] = CLOTH
    for flip in (lambda c: c, mirrored):
        parts.append(strap(flip([(0.02, 1.27, -0.93), (0.15, 1.24, -0.72), (0.24, 1.22, -0.45), (0.26, 1.22, -0.28)]), 14, 0.030, LEATHER, 0.012))
        # Head: cheek piece from behind the ear to the bit, then the browband and noseband.
        parts.append(strap(flip([(0.0, 1.985, -1.065), (0.075, 1.93, -1.075), (0.085, 1.80, -1.170), (0.070, 1.68, -1.290), (0.055, 1.575, -1.400)]), 18, 0.017, DARK_LEATHER))
        parts.append(strap(flip([(0.0, 1.925, -1.215), (0.060, 1.905, -1.165), (0.085, 1.885, -1.095)]), 8, 0.016, DARK_LEATHER))
        parts.append(strap(flip([(0.0, 1.725, -1.345), (0.060, 1.690, -1.310), (0.045, 1.625, -1.255), (0.0, 1.610, -1.235)]), 12, 0.018, DARK_LEATHER))
        parts.append(strap(flip([(0.0, 1.985, -1.065), (0.080, 1.90, -1.060), (0.075, 1.74, -1.045), (0.0, 1.68, -1.045)]), 14, 0.013, DARK_LEATHER))
        ring = [flip([(0.066, 1.560 + 0.024 * np.sin(a), -1.405 + 0.024 * np.cos(a))])[0] for a in np.linspace(0, 2 * np.pi, 9)]
        side = flip([(1, 0, 0)])[0]
        parts.append(ribbon(ring, [side] * 9, 0.008, METAL, PLAIN))
        # Reins hang from the bit and rest on the neck in front of the saddle.
        path = np.array(flip([(0.066, 1.545, -1.39), (0.115, 1.50, -1.17), (0.150, 1.50, -0.95), (0.135, 1.565, -0.74), (0.075, 1.640, -0.52), (0.020, 1.700, -0.365)]))
        path = spread(path, 22)
        inside = Horse.body(path) < 0.012
        path[inside] = onto(Horse.body, path[inside], 0.012)
        rein = ribbon(path, np.tile(side, (22, 1)) + [0, 0.4, 0], 0.014, DARK_LEATHER, PLAIN)
        t = ramp(np.repeat(np.linspace(0, 1, 22), 2), 0.0, 0.95)[:, None]
        w = np.zeros((44, len(BONES)))
        w[:, HEAD], w[:, BODY] = 1 - t[:, 0], t[:, 0]
        rein.weights = w
        parts.append(rein)
    return parts


def hair(share):
    """Mane, forelock and tail as overlapping locks. share < 1 makes fewer and wider ones."""
    dice, parts = np.random.default_rng(11), []
    crest = [(0, 1.965, -1.055), (0, 1.905, -0.975), (0, 1.800, -0.865), (0, 1.690, -0.755), (0, 1.590, -0.650), (0, 1.525, -0.545), (0, 1.500, -0.47)]
    count = int(95 * share)
    roots = spread(crest, count)
    roots = onto(Horse.body, roots, 0.004)
    shade = lambda: np.array(BLACK) * dice.uniform(0.7, 2.0) + np.array([0.012, 0.004, 0.0]) * dice.uniform(0, 1)
    for i, root in enumerate(roots):
        t = i / (count - 1)
        side = -1 if dice.random() < 0.12 else 1
        long = (0.17 + 0.15 * np.sin(np.pi * min(t * 1.15 + 0.12, 1))) * dice.uniform(0.75, 1.15)
        drift = dice.uniform(-0.05, 0.07)
        lift = dice.uniform(0.008, 0.024)
        path = [root + [0, 0.006, 0]]
        for k in range(1, 7):
            step = long / 6
            at = path[-1] + np.array([side * step * (1.2 if k == 1 else 0.25), -step * (0.15 if k == 1 else 1), drift * step * 4])
            if Horse.body(at[None])[0] < lift:
                at = onto(Horse.body, at[None], lift, 3)[0]
            path.append(at)
        path = np.array(path)
        face = gradient(Horse.body, path) * 0.7 + [side * 0.3, 0.2, 0] + dice.normal(0, 0.12, (7, 3))
        wide = np.array([0.55, 1, 1, 0.92, 0.75, 0.48, 0.06]) * dice.uniform(0.034, 0.056) / share ** 0.8
        fade = np.linspace(0.8, 1.5, 7)[:, None]
        parts.append(ribbon(path, face, wide, shade() * fade, CLOTH, weights_of(path * [0.3, 0, 1] + [0, 1, 0] * np.maximum(path, root - 0.06))))
    for _ in range(int(12 * share)):
        x = dice.uniform(-0.03, 0.03)
        path = np.array([(x, 1.985, -1.085), (x * 1.2, 1.985, -1.150), (x * 1.5, 1.940, -1.215), (x * 1.8, 1.885, -1.265), (x * 2.0, 1.830, -1.300)])
        path[1:] += dice.normal(0, 0.006, (4, 3))
        path = onto(Horse.body, path, dice.uniform(0.008, 0.02))
        w = np.zeros(len(BONES))
        w[HEAD] = 1
        parts.append(ribbon(path, gradient(Horse.body, path) + [0, 0.1, 0], np.array([0.6, 1, 0.9, 0.6, 0.08]) * dice.uniform(0.020, 0.034) / share, shade(), CLOTH, w))
    count = int(64 * share)
    for i in range(count):
        a = dice.uniform(-np.pi, np.pi)
        r = np.sqrt(dice.uniform(0.05, 1))
        sideways, behind = np.sin(a) * r, np.cos(a) * r
        long = dice.uniform(0.72, 1.0)
        spine = np.array([(0, 1.375, 0.735), (0, 1.36, 0.80), (0, 1.25, 0.855), (0, 1.08, 0.870), (0, 0.88, 0.865), (0, 0.69, 0.850), (0, 0.50, 0.840)])
        thick = np.array([0.018, 0.030, 0.045, 0.066, 0.078, 0.070, 0.045])
        path = spine + np.stack([sideways * thick, 0 * thick, behind * thick * 0.8], 1)
        path[:, 1] = path[0, 1] + (path[:, 1] - path[0, 1]) * long
        path[3:] += dice.normal(0, 0.010, (4, 3))
        face = np.tile([sideways, 0.1, behind + 0.35], (7, 1)) + dice.normal(0, 0.1, (7, 3))
        wide = np.array([0.5, 0.8, 1, 1.05, 1, 0.8, 0.08]) * dice.uniform(0.032, 0.052) / share ** 0.8
        w = np.zeros((7, len(BONES)))
        t2, t3 = 1 - ramp(path[:, 1], 1.03, 1.28), 1 - ramp(path[:, 1], 0.72, 1.02)
        w[:, TAIL], w[:, TAIL2], w[:, TAIL3] = 1 - t2, t2 - t3, t3
        w[0] = 0
        w[0, RUMP] = 1
        parts.append(ribbon(path, face, wide, shade(), CLOTH, w))
    return parts


def eyes():
    parts = []
    for side in (1, -1):
        rows, columns = 7, 10
        a, b = np.meshgrid(np.linspace(0, np.pi, rows), np.linspace(0, 2 * np.pi, columns), indexing="ij")
        n = np.stack([np.cos(a), np.sin(a) * np.cos(b), np.sin(a) * np.sin(b)], -1).reshape(-1, 3)
        points = np.array([0.0690, 1.806, -1.243]) + n * [0.0190, 0.0185, 0.0215]
        quads = np.array([[i * columns + j + k for k in (0, columns, 1, 1, columns, columns + 1)] for i in range(rows - 1) for j in range(columns - 1)]).reshape(-1, 3)
        w = np.zeros((len(points), len(BONES)))
        w[:, HEAD] = 1
        parts.append(Part(points * [side, 1, 1], quads if side < 0 else quads[:, ::-1], (0.010, 0.006, 0.004), PLAIN, n * [side, 1, 1], w))
    return parts


def body():
    steps = lambda *runs: np.concatenate([np.arange(a, b - 1e-9, s) for a, b, s in runs])
    x = steps((0.0, 0.10, 0.0065), (0.10, 0.36, 0.011))
    grid = GridMesh(Horse.body, np.concatenate([-x[:0:-1], x]),
                    steps((-0.03, 1.46, 0.012), (1.46, 2.14, 0.0065)), steps((-1.58, -1.02, 0.0065), (-1.02, 0.95, 0.012)))
    print("body", len(grid.triangles), "triangles before simplifying")
    return Part(grid.points, grid.triangles, 0.5, HIDE, grid.normals)


def painted(part):
    part.colors = coat(part.points, part.normals)
    # Folds and hollows are darker, as if dust and shade gathered there.
    hollow = np.clip(Horse.body(part.points + part.normals * 0.05) / 0.05, 0, 1)
    part.colors *= (0.62 + 0.38 * hollow)[:, None]
    part.kind[part.points[:, 1] < 0.085] = PLAIN
    return part


def pack(parts):
    """Quantized corners, 28 bytes each, as in people.bin."""
    points, normals, colors, kinds, weights = (np.concatenate([getattr(p, k) for p in parts]) for k in ("points", "normals", "colors", "kind", "weights"))
    bases = np.cumsum([0] + [len(p.points) for p in parts])
    triangles = np.concatenate([p.triangles + b for p, b in zip(parts, bases)])
    order = np.argsort(-weights, axis=1)[:, :4]
    top = np.take_along_axis(weights, order, 1)
    top = np.floor(top / top.sum(1, keepdims=True) * 255).astype(int)
    top[:, 0] += 255 - top.sum(1)
    count = len(points)
    record = np.zeros(count, np.dtype([("p", "<i2", 4), ("n", "i1", 4), ("m", "u1", 4), ("t", "<u2", 2), ("j", "u1", 4), ("w", "u1", 4)]))
    record["p"][:, :3] = np.round(points * SIZE * 10000)
    record["n"][:, :3] = np.round(normals * 127)
    record["n"][:, 3] = kinds * 8
    record["m"][:, :3] = np.round(np.clip(colors, 0, 1) * 255)
    record["j"], record["w"] = order, top
    assert count < 65536
    print("level", count, "corners", len(triangles), "triangles")
    data = struct.pack("<II", count, triangles.size) + record.tobytes() + triangles.astype("<u2").tobytes()
    return data + b"\0" * (-len(data) % 4)


def main():
    out = Path(sys.argv[1]) / "models"
    out.mkdir(parents=True, exist_ok=True)
    whole = body()
    near = whole.fewer(11000)
    gear = tack()
    levels = [[painted(near), *eyes(), *hair(1.0), *gear],
              [painted(near.fewer(2200)), *eyes(), *hair(0.3), *[p.fewer(max(8, len(p.triangles) // 4)) for p in gear]]]
    data = struct.pack("<III", 0x504C5046, len(BONES), 1) + np.array([b[0] for b in BONES], "<i4").tobytes()
    data += (np.array([b[1] for b in BONES]) * SIZE).astype("<f4").tobytes() + b"".join(pack(level) for level in levels) + struct.pack("<I", 0)
    (out / "horse.bin").write_bytes(data)
    print("horse.bin", len(data) // 1024, "KB")


if __name__ == "__main__":
    main()
