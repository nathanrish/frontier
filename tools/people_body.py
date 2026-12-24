"""Reads MakeHuman's body, its shape targets, and the clothes and hair that are fitted to it."""
import gzip
import json
from dataclasses import dataclass, field, replace
from pathlib import Path

import numpy as np
from PIL import Image

SCALE = 0.1  # MakeHuman works in decimetres.


def read_obj(path, groups=None):
    """Positions, texture coordinates, and triangles as corners of (position, texture coordinate)."""
    points, uvs, faces, wanted = [], [], [], True
    for line in Path(path).read_text("utf-8", errors="replace").splitlines():
        t = line.split()
        if not t:
            continue
        if t[0] == "v":
            points.append([float(x) for x in t[1:4]])
        elif t[0] == "vt":
            uvs.append([float(t[1]), 1.0 - float(t[2])])
        elif t[0] == "g" and groups is not None:
            wanted = t[1] in groups
        elif t[0] == "f" and wanted:
            corners = [tuple(int(x) - 1 for x in (c.split("/") + ["1"])[:2]) for c in t[1:]]
            faces += [(corners[0], corners[i], corners[i + 1]) for i in range(1, len(corners) - 1)]
    return np.array(points), np.array(uvs or [[0, 0]]), np.array(faces)


@dataclass
class Part:
    """A piece of a person, one entry per corner."""
    name: str
    points: np.ndarray
    uvs: np.ndarray
    triangles: np.ndarray
    joints: np.ndarray    # corner x joint
    source: np.ndarray    # position index, to weld and to smooth
    image: Image.Image = None
    relief: Image.Image = None
    flags: tuple = (0, 0)  # how much the dye counts, whether it is skin
    dye: np.ndarray = None  # per corner, in place of the flag
    normals: np.ndarray = None
    moves: np.ndarray = None  # corner x change of shape x 3, for the player's body

    def keep(self, triangles):
        used, index = np.unique(triangles, return_inverse=True)
        pick = lambda a: None if a is None else a[used]
        return replace(self, points=self.points[used], uvs=self.uvs[used], joints=self.joints[used],
                       source=self.source[used], dye=pick(self.dye), normals=pick(self.normals), moves=pick(self.moves),
                       triangles=index.reshape(-1, 3))

    def smooth(self):
        a, b, c = (self.points[self.triangles[:, i]] for i in range(3))
        face = np.cross(b - a, c - a)
        total = np.zeros((self.source.max() + 1, 3))
        for i in range(3):
            np.add.at(total, self.source[self.triangles[:, i]], face)
        total /= np.maximum(np.linalg.norm(total, axis=1, keepdims=True), 1e-12)
        self.normals = total[self.source]
        return self


def corners(name, points, uvs, faces, joints, **more):
    keys, index = np.unique(faces.reshape(-1, 2), axis=0, return_inverse=True)
    return Part(name, points[keys[:, 0]], uvs[keys[:, 1]], index.reshape(-1, 3), joints[keys[:, 0]],
                keys[:, 0], **more)


class Body:
    """The base mesh in one shape, with its skeleton."""

    def __init__(self, root, bones):
        self.root, self.bones = Path(root), bones
        base = self.root / "3dobjs/base.obj"
        self.base, self.uvs, self.faces = read_obj(base, {"body"})
        self.cubes, group = {}, None
        for line in base.read_text("utf-8").splitlines():
            if line.startswith("g "):
                group = self.cubes.setdefault(line.split()[1], set())
            elif line.startswith("f ") and group is not None:
                group.update(int(c.split("/")[0]) - 1 for c in line.split()[1:])
        rig = self.root / "rigs/standard"
        self.rig = json.loads((rig / "rig.cmu_mb.json").read_text("utf-8"))
        weights = json.loads((rig / "weights.cmu_mb.json").read_text("utf-8"))["weights"]
        self.weights = np.zeros((len(self.base), len(bones)))
        for name, pairs in weights.items():
            joint = bones.index({"LHipJoint": "Hips", "RHipJoint": "Hips"}.get(name, name))
            for vertex, weight in pairs:
                self.weights[vertex, joint] += weight
        self.weights /= np.maximum(self.weights.sum(1, keepdims=True), 1e-9)

    def target(self, name):
        shift = np.zeros_like(self.base)
        with gzip.open(self.root / "targets/macrodetails" / f"{name}.target.gz", "rt") as file:
            for line in file:
                t = line.split()
                if len(t) == 4 and not line.startswith("#"):
                    shift[int(t[0])] = [float(x) for x in t[1:]]
        return shift

    def shape(self, sex, age, race, muscle, weight, height=0.0, ideal=0.5):
        """Age 0 is young and 1 is old. Muscle and weight run from -1 to 1 around the average. Race
        maps the names of the targets to shares."""
        def between(value, name):
            other = ("max" if value > 0 else "min") + name
            return [(f"average{name}", 1 - abs(value)), (other, abs(value))]

        points = self.base.copy()
        for years, a in (("young", 1 - age), ("old", age)):
            for kind, share in race.items():
                if a * share > 0:
                    points += self.target(f"{kind}-{sex}-{years}") * a * share
            for m, b in between(muscle, "muscle"):
                for w, c in between(weight, "weight"):
                    share = a * b * c
                    if share <= 0:
                        continue
                    points += self.target(f"universal-{sex}-{years}-{m}-{w}") * share
                    if height:
                        end = "maxheight" if height > 0 else "minheight"
                        points += self.target(f"height/{sex}-{years}-{m}-{w}-{end}") * share * abs(height)
                    points += self.target(f"proportions/{sex}-{years}-{m}-{w}-idealproportions") * share * ideal
        self.points = points
        return self

    def joint(self, name, end="head"):
        spot = self.rig[name][end]
        if spot["strategy"] == "CUBE":
            return self.points[sorted(self.cubes[spot["cube_name"]])].mean(0)
        return self.points[spot["vertex_indices"]].mean(0)

    def skin(self, image, hidden, keep=None):
        faces = self.faces[~hidden[self.faces[:, :, 0]].any(1)]
        if keep is not None:
            faces = faces[keep(self.points[faces[:, :, 0]].mean(1), self.uvs[faces[:, :, 1]].mean(1))]
        return corners("skin", self.points, self.uvs, faces, self.weights, image=image, flags=(0, 1))

    def wear(self, folder, hidden=None):
        """Something fitted to the body: every one of its vertices hangs on three of the body's."""
        folder = Path(folder)
        fit, = folder.glob("*.mhclo")
        links, scales, mode, obj = [], {}, "", None
        for line in fit.read_text("utf-8", errors="replace").splitlines():
            t = line.split()
            if not t or t[0].startswith("#"):
                continue
            if t[0] == "obj_file":
                obj = t[1]
            elif t[0] in ("x_scale", "y_scale", "z_scale"):
                a, b, size = int(t[1]), int(t[2]), float(t[3])
                axis = "xyz".index(t[0][0])
                scales[axis] = abs(self.points[a, axis] - self.points[b, axis]) / size
            elif t[0] in ("verts", "delete_verts", "weights"):
                mode = t[0]
            elif mode == "verts" and t[0].isdigit():
                links.append([float(x) for x in t] if len(t) >= 9 else [int(t[0])] * 3 + [1, 0, 0, 0, 0, 0])
            elif mode == "delete_verts" and hidden is not None:
                span = " ".join(t).replace(" - ", "-").split()
                for piece in span:
                    if piece[0].isdigit():
                        first, _, last = piece.partition("-")
                        hidden[int(first):int(last or first) + 1] = True
        links = np.array(links, float)
        on, share = links[:, :3].astype(int), links[:, 3:6]
        size = np.array([scales.get(i, 1.0) for i in range(3)])
        points = np.einsum("vk,vkd->vd", share, self.points[on]) + links[:, 6:9] * size
        shares = np.clip(share, 0, None)
        shares /= np.maximum(shares.sum(1, keepdims=True), 1e-9)
        joints = np.einsum("vk,vkj->vj", shares, self.weights[on])
        _, uvs, faces = read_obj(folder / obj)
        part = corners(folder.name, points, uvs, faces, joints)
        part.on, part.share = on[part.source], share[part.source]
        return part
