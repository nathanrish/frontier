"""The shape of a horse as a field of distances, and the surface through it. See shape_horse.py."""
import numpy as np


def cone(p, a, b, ra, rb, flat=1.0):
    """Distance to a limb between two points with a radius at each. flat < 1 makes it narrow in x."""
    a, b, p = (np.array(v, float) / [flat, 1, 1] for v in (a, b, p))
    along = b - a
    t = np.clip((p - a) @ along / (along @ along + 1e-12), 0, 1)
    d = np.sqrt(np.sum((p - a - t[:, None] * along) ** 2, 1)) - (ra + (rb - ra) * t)
    return d * min(flat, 1.0) if flat < 0.6 else d * flat ** 0.5


def ball(p, at, size, turn=0.0):
    """Roughly the distance to an ellipsoid, tipped about x."""
    q = p - np.array(at)
    c, s = np.cos(turn), np.sin(turn)
    q = np.stack([q[:, 0], c * q[:, 1] + s * q[:, 2], c * q[:, 2] - s * q[:, 1]], 1)
    size = np.array(size, float)
    k = np.sqrt(np.sum((q / size) ** 2, 1))
    k2 = np.sqrt(np.sum((q / size ** 2) ** 2, 1))
    return k * (k - 1) / np.maximum(k2, 1e-9)


def melt(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def carve(a, b, k):
    """Takes b out of a."""
    return -melt(-a, b, k)


# Joints: where the legs bend. Right side; the left mirrors it.
SHOULDER, ELBOW, KNEE = (0.155, 1.12, -0.66), (0.150, 0.95, -0.46), (0.135, 0.52, -0.475)
FETLOCK, HOOF = (0.132, 0.205, -0.475), (0.132, 0.075, -0.535)
HIP, STIFLE, HOCK = (0.125, 1.24, 0.50), (0.170, 0.94, 0.36), (0.130, 0.59, 0.68)
HIND_FETLOCK, HIND_HOOF = (0.128, 0.215, 0.645), (0.128, 0.075, 0.585)

SHORTER = 0.09  # The hind end is modelled this far back, then moved up to shorten the back.


class Horse:
    """The naked horse."""

    @staticmethod
    def torso(p):
        d = ball(p, (0, 1.16, -0.16), (0.265, 0.315, 0.62))                       # ribs
        d = melt(d, ball(p, (0, 1.165, 0.17), (0.255, 0.285, 0.46)), 0.10)        # barrel
        d = melt(d, ball(p, (0.0, 1.27, 0.50), (0.245, 0.255, 0.36), 0.12), 0.10) # croup
        d = melt(d, cone(p, (0, 1.42, -0.47), (0, 1.36, -0.12), 0.115, 0.13, 0.62), 0.10) # withers
        d = melt(d, cone(p, (0, 1.36, -0.12), (0, 1.40, 0.42), 0.13, 0.13, 1.0), 0.08)    # loin
        d = melt(d, ball(p, (0.085, 1.12, -0.61), (0.135, 0.20, 0.155)), 0.09)      # breast
        d = melt(d, ball(p, (0.150, 1.19, -0.47), (0.090, 0.27, 0.15), 0.42), 0.08)   # shoulder blade
        d = melt(d, ball(p, (0.168, 1.03, -0.42), (0.070, 0.14, 0.12), -0.3), 0.04)   # triceps
        d = melt(d, ball(p, (0.120, 1.16, 0.62), (0.125, 0.27, 0.20), -0.15), 0.06)   # thigh, behind
        d = melt(d, ball(p, (0.145, 1.10, 0.42), (0.105, 0.25, 0.17), 0.25), 0.06)    # thigh, front
        d = melt(d, cone(p, (0.03, 1.40, 0.78), (0.0, 1.30, 0.87), 0.05, 0.03), 0.05) # dock
        return d

    @staticmethod
    def neck(p):
        d = cone(p, (0, 1.27, -0.56), (0, 1.50, -0.83), 0.235, 0.165, 0.62)
        d = melt(d, cone(p, (0, 1.50, -0.83), (0, 1.80, -1.045), 0.165, 0.112, 0.60), 0.05)
        d = melt(d, cone(p, (0, 1.47, -0.56), (0, 1.90, -1.02), 0.07, 0.055, 0.7), 0.08)  # crest
        return melt(d, cone(p, (0, 1.20, -0.74), (0, 1.69, -1.09), 0.085, 0.060), 0.05)   # windpipe

    @staticmethod
    def head(p):
        d = cone(p, (0, 1.875, -1.115), (0, 1.80, -1.215), 0.098, 0.092, 0.92)            # skull
        d = melt(d, cone(p, (0, 1.80, -1.215), (0, 1.605, -1.415), 0.088, 0.058, 0.80), 0.04)  # nose bone
        d = melt(d, cone(p, (0.030, 1.715, -1.17), (0.012, 1.565, -1.385), 0.070, 0.040, 0.8), 0.03)  # lower jaw
        d = melt(d, ball(p, (0.048, 1.752, -1.140), (0.042, 0.108, 0.100), 0.7), 0.035)   # cheek
        d = melt(d, ball(p, (0, 1.560, -1.445), (0.058, 0.066, 0.066)), 0.035)            # muzzle
        d = melt(d, ball(p, (0, 1.520, -1.415), (0.034, 0.028, 0.036)), 0.018)            # chin
        d = melt(d, cone(p, (0.063, 1.838, -1.250), (0.062, 1.812, -1.285), 0.020, 0.013), 0.022)  # brow
        d = melt(d, cone(p, (0.052, 1.765, -1.270), (0.036, 1.665, -1.365), 0.012, 0.008), 0.022)  # face crest
        d = carve(d, ball(p, (0.046, 1.578, -1.486), (0.012, 0.022, 0.014), 0.5), 0.010) # nostril
        d = carve(d, cone(p, (0.045, 1.528, -1.488), (0.056, 1.560, -1.405), 0.0045, 0.003), 0.006)  # mouth
        d = carve(d, ball(p, (0.082, 1.806, -1.245), (0.016, 0.017, 0.020), 0.8), 0.010) # eye socket
        ear = ball(p, (0.063, 2.000, -1.105), (0.027, 0.078, 0.030), 0.10)
        ear = melt(ear, cone(p, (0.066, 2.030, -1.108), (0.058, 2.095, -1.125), 0.019, 0.003, 0.8), 0.02)
        ear = carve(ear, ball(p, (0.074, 2.015, -1.140), (0.015, 0.058, 0.020), 0.10), 0.008)
        return melt(d, ear, 0.018)

    @staticmethod
    def eye(p):
        return ball(p, (0.070, 1.806, -1.240), (0.0205, 0.0205, 0.0225))

    @staticmethod
    def fore(p):
        d = cone(p, (0.150, 0.99, -0.47), (0.142, 0.76, -0.470), 0.098, 0.060)            # forearm
        d = melt(d, cone(p, (0.142, 0.76, -0.470), (0.136, 0.57, -0.474), 0.058, 0.041), 0.03)
        d = melt(d, ball(p, (0.150, 0.86, -0.505), (0.052, 0.10, 0.052)), 0.03)
        d = melt(d, ball(p, (0.135, 0.520, -0.480), (0.041, 0.052, 0.045)), 0.02)         # knee
        d = melt(d, cone(p, (0.134, 0.48, -0.480), (0.132, 0.24, -0.482), 0.0265, 0.0245), 0.03)  # cannon
        d = melt(d, cone(p, (0.134, 0.50, -0.449), (0.132, 0.23, -0.448), 0.017, 0.017), 0.022)   # tendons
        return melt(d, Horse.foot(p, FETLOCK, HOOF), 0.025)

    @staticmethod
    def hind(p):
        d = ball(p, (0.148, 1.02, 0.455), (0.108, 0.24, 0.185), 0.30)                     # thigh
        d = melt(d, ball(p, (0.165, 0.955, 0.345), (0.060, 0.075, 0.062)), 0.06)          # stifle
        d = melt(d, cone(p, (0.155, 0.93, 0.44), (0.138, 0.72, 0.595), 0.092, 0.050), 0.06)       # gaskin
        d = melt(d, cone(p, (0.138, 0.72, 0.595), (0.132, 0.61, 0.665), 0.050, 0.036), 0.03)
        d = melt(d, cone(p, (0.130, 0.98, 0.64), (0.131, 0.665, 0.718), 0.085, 0.024), 0.07)     # hamstring
        d = melt(d, cone(p, (0.131, 0.655, 0.718), (0.130, 0.560, 0.690), 0.024, 0.030), 0.03)    # hock
        d = melt(d, ball(p, (0.131, 0.590, 0.668), (0.040, 0.062, 0.048)), 0.03)
        d = melt(d, cone(p, (0.130, 0.55, 0.662), (0.128, 0.25, 0.640), 0.030, 0.0265), 0.02)     # cannon
        d = melt(d, cone(p, (0.130, 0.56, 0.698), (0.128, 0.24, 0.674), 0.018, 0.017), 0.022)
        return melt(d, Horse.foot(p, HIND_FETLOCK, HIND_HOOF), 0.025)

    @staticmethod
    def foot(p, fetlock, hoof):
        f, h = np.array(fetlock), np.array(hoof)
        d = ball(p, f + [0, 0, 0.004], (0.035, 0.040, 0.040))
        d = melt(d, ball(p, f + [0, -0.018, 0.030], (0.020, 0.024, 0.020)), 0.015)
        d = melt(d, cone(p, f, h + [0, 0.012, 0.010], 0.029, 0.034), 0.015)               # pastern
        wall = cone(p, h + [0, 0.012, 0.010], h + [0, -0.075, -0.030], 0.042, 0.060)
        wall = np.maximum(wall, 0.0 - p[:, 1])                                            # flat sole
        return melt(d, np.maximum(wall, p[:, 1] - h[1] - 0.012), 0.006)

    @staticmethod
    def body(p):
        t = np.clip((p[:, 2] + 0.2) / 0.55, 0, 1)
        p = np.stack([np.abs(p[:, 0]), p[:, 1], p[:, 2] + SHORTER * t * t * (3 - 2 * t)], 1)
        d = melt(Horse.torso(p), Horse.neck(p), 0.10)
        d = melt(d, Horse.head(p), 0.035)
        d = melt(d, Horse.fore(p), 0.055)
        return melt(d, Horse.hind(p), 0.05)


class GridMesh:
    """The surface where a field is zero, as one corner per grid cell it passes through."""

    def __init__(self, field, *axes):
        n = np.array([len(a) for a in axes])
        step = max(np.diff(a).max() for a in axes)
        grid = np.stack(np.meshgrid(*axes, indexing="ij"), -1).reshape(-1, 3)
        # A coarse look first: most of the box is far from the surface.
        value = field(grid.reshape(*n, 3)[::4, ::4, ::4].reshape(-1, 3)).reshape([(k + 3) // 4 for k in n])
        value = value.repeat(4, 0).repeat(4, 1).repeat(4, 2)[:n[0], :n[1], :n[2]].copy()
        near = np.flatnonzero(np.abs(value) < step * 11)
        value.reshape(-1)[near] = np.concatenate([field(grid[part]) for part in np.array_split(near, len(near) // 100000 + 1)])
        inside = value < 0
        base = [slice(0, -1)] * 3
        corners = [(i, j, k) for i in (0, 1) for j in (0, 1) for k in (0, 1)]
        pick = lambda a, c: a[tuple(slice(o, s - 1 + o) for o, s in zip(c, n))]
        total, weight = np.zeros((*(n - 1), 3)), np.zeros(n - 1)
        for a in corners:
            for axis in range(3):
                if a[axis] == 0:
                    b = tuple(1 if i == axis else v for i, v in enumerate(a))
                    va, vb = pick(value, a), pick(value, b)
                    cut = (va < 0) != (vb < 0)
                    t = np.where(cut, va / np.where(cut, va - vb, 1), 0)
                    for i in range(3):
                        total[..., i] += cut * (a[i] + (t if i == axis else 0))
                    weight += cut
        used = weight > 0
        index = -np.ones(n - 1, int)
        index[used] = np.arange(used.sum())
        cell = np.argwhere(used)
        share = total[used] / weight[used][:, None]
        self.points = np.stack([a[c] + np.diff(a)[c] * f for a, c, f in zip(axes, cell.T, share.T)], 1)
        faces = []
        for axis in range(3):
            u, v = (axis + 1) % 3, (axis + 2) % 3
            low_side = np.take(inside, np.arange(0, n[axis] - 1), axis)
            high_side = np.take(inside, np.arange(1, n[axis]), axis)
            at = np.argwhere(low_side != high_side)
            at = at[(at[:, u] > 0) & (at[:, v] > 0) & (at[:, u] < n[u] - 1) & (at[:, v] < n[v] - 1)]
            out = low_side[tuple(at.T)]
            ring = []
            for du, dv in ((1, 1), (0, 1), (0, 0), (1, 0)):
                c = at.copy()
                c[:, u] -= du
                c[:, v] -= dv
                ring.append(index[tuple(c.T)])
            ring = np.stack(ring, 1)
            ring = np.where(out[:, None], ring, ring[:, ::-1])
            faces += [ring[:, [0, 1, 2]], ring[:, [0, 2, 3]]]
        self.triangles = np.concatenate(faces)
        for _ in range(2):  # Slide the corners onto the surface.
            slope = gradient(field, self.points)
            self.points -= np.clip(field(self.points), -step, step)[:, None] * slope
        self.normals = gradient(field, self.points)


def gradient(field, points, e=0.002):
    g = np.stack([field(points + d) - field(points - d) for d in np.eye(3) * e], 1)
    return g / np.maximum(np.linalg.norm(g, axis=1, keepdims=True), 1e-9)


def onto(field, points, offset, steps=6):
    """Moves points along the slope of a field until they are an offset away from its surface."""
    points = np.array(points, float)
    for _ in range(steps):
        points -= np.clip(field(points) - offset, -0.05, 0.05)[:, None] * gradient(field, points)
    return points
