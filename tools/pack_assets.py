"""Turns downloaded Poly Haven sets into the small files the game ships.

    python -I tools/pack_assets.py <folder with one directory per set> assets

Needs Pillow and numpy. The results are committed, so a normal build does not run this. The sets are
the 1K versions; assets/README.md lists them.
"""
import heapq
import json
import math
import random
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

SIZE = 1024
DETAIL = 512
# Name, colour image, normal image, packed image (occlusion, roughness, metal). Order = layer.
TILES = [("wood", "weathered_planks"), ("roof", "roof_planks"), ("dirt", "brown_mud_dry"),
         ("sand", "sandy_gravel_02"), ("grassland", "withered_grass"), ("woodland", "forrest_ground_01"),
         ("rock", "rock_face_03"), ("bark", "pine_bark")]
PROPS = [("crate", "wooden_crate_02", "wooden_crate_02"),
         ("barrel", "wooden_barrels_01", "wooden_barrels_01_barrel01"),
         ("boulder", "namaqualand_boulder_02", "namaqualand_boulder_02")]


def linear(srgb):
    s = np.asarray(srgb, np.float32) / 255.0
    return np.where(s <= 0.04045, s / 12.92, ((s + 0.055) / 1.055) ** 2.4)


def encoded(lin):
    lin = np.clip(lin, 0, 1)
    s = np.where(lin <= 0.0031308, lin * 12.92, 1.055 * lin ** (1 / 2.4) - 0.055)
    return Image.fromarray((s * 255 + 0.5).astype(np.uint8))


def rgb(path):
    return Image.open(path).convert("RGB").resize((SIZE, SIZE), Image.LANCZOS)


def save_pair(out, name, color, normal, arm, means):
    """Occlusion is folded into the colour. Detail holds normal x, normal y and roughness."""
    ao = np.asarray(arm, np.float32)[..., :1] / 255.0
    shaded = linear(color) * (0.35 + 0.65 * ao)
    means[name] = shaded.reshape(-1, 3).mean(0)
    encoded(shaded).save(out / f"{name}-color.jpg", quality=84, optimize=True)
    n, a = np.asarray(normal.resize((DETAIL, DETAIL), Image.BOX)), np.asarray(arm.resize((DETAIL, DETAIL), Image.BOX))
    Image.fromarray(np.dstack([n[..., 0], n[..., 1], a[..., 1]])).save(
        out / f"{name}-detail.jpg", quality=88, subsampling=0, optimize=True)


# --- Cut-out plants -------------------------------------------------------------------------------

def bleed(image, mask):
    """Spreads colour outwards past the mask, so that smaller copies get no dark rims."""
    color, weight = np.asarray(image, np.float32), np.asarray(mask, np.float32)[..., None] / 255.0
    result, known = color * weight, weight.copy()
    for factor in (2, 8, 32, 128, 512):
        def blur(a, small=SIZE // factor):
            planes = (Image.fromarray(np.ascontiguousarray(a[..., i])) for i in range(a.shape[2]))
            return np.dstack([np.asarray(p.resize((small, small), Image.BOX).resize((SIZE, SIZE), Image.BILINEAR))
                              for p in planes])
        c, w = blur(color * weight), blur(weight)
        fill = c / np.maximum(w, 1e-4)
        usable = np.clip(w * 60, 0, 1)
        result += fill * usable * (1 - known)
        known += usable * (1 - known)
    return Image.fromarray(np.clip(result + (1 - known) * color[weight[..., 0] > 0.5].mean(0), 0, 255).astype(np.uint8))


def save_cutout(out, name, picture, means):
    """The picture is RGBA. The bent-leaf normal is left flat."""
    color, alpha = picture.convert("RGB"), picture.getchannel("A")
    filled = bleed(color, alpha)
    lin = linear(filled)
    means[name] = lin[np.asarray(alpha) > 128].mean(0)
    filled.save(out / f"{name}-color.jpg", quality=86, optimize=True)
    alpha.save(out / f"{name}-alpha.png", optimize=True)
    Image.new("RGB", (DETAIL, DETAIL), (128, 128, 190)).save(out / f"{name}-detail.jpg", quality=85)


def leaves(source):
    """Single leaves from the shrub's image, cut along the outline of its mesh."""
    color = rgb(source / "textures/shrub_03_diff_1k.jpg")
    model = Gltf(source / "model.gltf")
    mask = Image.new("L", (SIZE * 2, SIZE * 2))
    draw = ImageDraw.Draw(mask)
    for name in model.names():
        _, _, uv, triangles = model.mesh(name)
        for t in triangles:
            draw.polygon([tuple(uv[i] * SIZE * 2) for i in t], fill=255)
    mask = mask.resize((SIZE, SIZE), Image.LANCZOS)
    color.putalpha(mask)
    # Boxes around the seven broad leaves, as fractions of the image. The stem is at the bottom.
    boxes = [(0.05, 0.05, 0.27, 0.27), (0.31, 0.11, 0.52, 0.36), (0.02, 0.29, 0.32, 0.62), (0.45, 0.36, 0.60, 0.58),
             (0.30, 0.61, 0.41, 0.78), (0.47, 0.59, 0.77, 0.94)]
    found = []
    for box in boxes:
        leaf = color.crop([int(v * SIZE) for v in box])
        keep = leaf.getchannel("A").getbbox()
        if keep:
            found.append(leaf.crop(keep))
    return found


def cluster(random_, sprites, size, count, leaf, squash=1.0, tint=(1, 1, 1)):
    """A spray of leaves on twigs, as one picture."""
    big = size * 2
    canvas = Image.new("RGBA", (big, big))
    draw = ImageDraw.Draw(canvas)
    root = (big / 2, big * 0.97)
    spots = []
    twigs = 17
    for i in range(twigs):
        angle = math.radians(-90 + (i - twigs // 2) * 10 + random_.uniform(-7, 7))
        reach = big * random_.uniform(0.42, 0.90) * (1 - abs(i - twigs // 2) * 0.04)
        tip = (root[0] + math.cos(angle) * reach, root[1] + math.sin(angle) * reach)
        draw.line([root, tip], fill=(74, 58, 40, 255), width=max(2, big // 170))
        for k in range(count // twigs):
            t = 0.22 + 0.78 * (k + random_.random()) / (count // twigs)
            drift = big * 0.045
            spots.append((root[0] + (tip[0] - root[0]) * t + random_.uniform(-drift, drift),
                          root[1] + (tip[1] - root[1]) * t + random_.uniform(-drift, drift), math.degrees(angle), t))
    random_.shuffle(spots)
    for x, y, along, t in spots:
        sprite = random_.choice(sprites)
        long = big * leaf * random_.uniform(0.7, 1.15)
        wide = long * sprite.width / sprite.height * squash
        piece = sprite.resize((max(2, int(wide)), max(2, int(long))), Image.LANCZOS)
        light = random_.uniform(0.45, 1.15)
        bands = piece.split()
        piece = Image.merge("RGBA", [b.point(lambda v, g=g: min(255, int(v * light * g))) for b, g in zip(bands[:3], tint)] + [bands[3]])
        piece = piece.rotate(-along - 90 + random_.uniform(-65, 65), expand=True, resample=Image.BICUBIC)
        canvas.alpha_composite(piece, (int(max(0, min(big - piece.width, x - piece.width / 2))),
                                       int(max(0, min(big - piece.height, y - piece.height / 2)))))
    return canvas.resize((size, size), Image.LANCZOS)


def needles(random_, size):
    """A conifer bough seen from above. Drawn, because no suitable scan was light enough."""
    big = size * 3
    canvas = Image.new("RGBA", (big, big))
    draw = ImageDraw.Draw(canvas)

    def twig(a, b, length):
        draw.line([a, b], fill=(70, 52, 36, 255), width=big // 130)
        angle = math.atan2(b[1] - a[1], b[0] - a[0])
        steps = int(math.dist(a, b) / (big * 0.0046))
        for i in range(steps):
            t = i / max(1, steps - 1)
            at = (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
            for side in (-1, 1):
                turn = angle + side * random_.uniform(0.5, 1.1)
                l = length * random_.uniform(0.7, 1.1) * (1 - 0.45 * t)
                shade = random_.uniform(0.55, 1.15)
                draw.line([at, (at[0] + math.cos(turn) * l, at[1] + math.sin(turn) * l)],
                          fill=(int(92 * shade), int(97 * shade), int(43 * shade), 255), width=big // 230)

    root, tip = (big / 2, big * 0.98), (big / 2, big * 0.04)
    for i in range(13):
        t = i / 13
        y = root[1] + (tip[1] - root[1]) * (0.08 + 0.88 * t)
        reach = big * 0.46 * (1 - t) ** 0.8 + big * 0.04
        for side in (-1, 1):
            twig((big / 2, y), (big / 2 + side * reach, y - reach * random_.uniform(0.45, 0.65)), big * 0.05)
    twig(root, tip, big * 0.055)
    return canvas.resize((size, size), Image.LANCZOS)


def grass_atlas(source):
    """The four best tufts, enlarged. The black backdrop becomes transparent."""
    color = rgb(source / "textures/grass_medium_01_diff_1k.jpg")
    canvas = Image.new("RGBA", (SIZE, SIZE))
    # Boxes in 1024ths; roots at the bottom.
    for i, box in enumerate([(200, 758, 520, 886), (596, 764, 830, 874), (232, 916, 512, 1016), (590, 888, 812, 1016)]):
        tuft = color.crop(box)
        tuft = tuft.resize((tuft.width * 4, tuft.height * 4), Image.BICUBIC).filter(ImageFilter.GaussianBlur(3))
        glow = np.asarray(tuft, np.float32).max(2)
        alpha = Image.fromarray(np.clip((glow - 26) * 7, 0, 255).astype(np.uint8))
        keep = alpha.point(lambda v: 255 if v > 100 else 0).getbbox()
        tuft.putalpha(alpha)
        tuft = tuft.crop(keep).resize((488, 488), Image.LANCZOS)
        canvas.paste(tuft, ((i % 2) * 512 + 12, (i // 2) * 512 + 24))
    return canvas


# --- Models ---------------------------------------------------------------------------------------

class Gltf:
    TYPES = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
    WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}

    def __init__(self, path):
        self.data = json.loads(path.read_text("utf-8"))
        self.buffers = [(path.parent / Path(b["uri"]).name).read_bytes() for b in self.data["buffers"]]

    def names(self):
        return [n["name"] for n in self.data["nodes"] if "mesh" in n]

    def read(self, index):
        accessor = self.data["accessors"][index]
        view = self.data["bufferViews"][accessor["bufferView"]]
        width = self.WIDTH[accessor["type"]]
        start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        assert "byteStride" not in view
        return np.frombuffer(self.buffers[view["buffer"]], self.TYPES[accessor["componentType"]],
                             accessor["count"] * width, start).reshape(-1, width)

    def mesh(self, name):
        node = next(n for n in self.data["nodes"] if n["name"] == name)
        part, = self.data["meshes"][node["mesh"]]["primitives"]
        get = lambda key: self.read(part["attributes"][key]).astype(np.float64)
        return get("POSITION"), get("NORMAL"), get("TEXCOORD_0"), self.read(part["indices"]).reshape(-1, 3).astype(int)


def simplify(positions, normals, uvs, triangles, target):
    kept = collapse(positions, triangles, target)
    used, index = np.unique(kept, return_inverse=True)
    return positions[used], normals[used], uvs[used], index.reshape(-1, 3)


def collapse(positions, triangles, target):
    """Returns fewer triangles between the same corners. Quadric edge collapse onto existing corners. Corners on a texture seam only move along it, so
    the texture stays in place and no cracks open."""
    keys = {}
    place = np.array([keys.setdefault(tuple(np.round(p, 6)), len(keys)) for p in positions])
    points = np.array(list(keys))
    faces = [list(t) for t in triangles if len({place[i] for i in t}) == 3]
    around = [set() for _ in points]
    quadrics = np.zeros((len(points), 4, 4))
    edges = {}
    for f, t in enumerate(faces):
        a, b, c = (points[place[i]] for i in t)
        n = np.cross(b - a, c - a)
        area = np.linalg.norm(n)
        if area > 0:
            plane = np.append(n / area, -np.dot(n / area, a))
            for i in t:
                quadrics[place[i]] += np.outer(plane, plane) * area
        for i in t:
            around[place[i]].add(f)
        for k in range(3):
            edges.setdefault(tuple(sorted((place[t[k]], place[t[k - 1]]))), []).append(f)
    for (i, j), users in edges.items():
        if len(users) == 1:  # An open edge: hold it with a plane at right angles.
            t = faces[users[0]]
            a, b, c = (points[place[v]] for v in t)
            side = np.cross(np.cross(b - a, c - a), points[j] - points[i])
            size = np.linalg.norm(side)
            if size > 0:
                plane = np.append(side / size, -np.dot(side / size, points[i]))
                q = np.outer(plane, plane) * np.sum((points[i] - points[j]) ** 2) * 10
                quadrics[i] += q
                quadrics[j] += q
    alive, stamp = [True] * len(faces), [0] * len(points)
    left = len(faces)

    def cost(i, j):
        v = np.append(points[j], 1)
        return float(v @ (quadrics[i] + quadrics[j]) @ v) + 1e-9 * float(np.sum((points[i] - points[j]) ** 2))

    heap = []

    def push(i, j):
        for a, b in ((i, j), (j, i)):
            heapq.heappush(heap, (cost(a, b), a, b, stamp[a], stamp[b]))

    for i, j in edges:
        push(i, j)
    while left > target and heap:
        _, i, j, si, sj = heapq.heappop(heap)
        if stamp[i] != si or stamp[j] != sj:
            continue
        gone = [f for f in around[i] if j in {place[v] for v in faces[f]}]
        moved = [f for f in around[i] if f not in gone]
        if not gone:
            continue
        becomes = {}
        for f in gone:
            corner = {place[v]: v for v in faces[f]}
            becomes[corner[i]] = corner[j]
        ok = True
        for f in moved:
            t = faces[f]
            own = next(v for v in t if place[v] == i)
            if own not in becomes:
                ok = False
                break
            before = [points[place[v]] for v in t]
            after = [points[j] if place[v] == i else points[place[v]] for v in t]
            n0 = np.cross(before[1] - before[0], before[2] - before[0])
            n1 = np.cross(after[1] - after[0], after[2] - after[0])
            if np.dot(n0, n1) <= 0.2 * np.linalg.norm(n0) * np.linalg.norm(n1):
                ok = False
                break
        if not ok:
            continue
        for f in gone:
            alive[f] = False
            left -= 1
            for v in faces[f]:
                around[place[v]].discard(f)
        for f in moved:
            faces[f] = [becomes[v] if place[v] == i else v for v in faces[f]]
            around[j].add(f)
        around[i].clear()
        quadrics[j] += quadrics[i]
        stamp[i] = -1
        stamp[j] += 1
        for n in {place[v] for f in around[j] for v in faces[f]} - {j}:
            push(j, n)
    return np.array([t for t, ok in zip(faces, alive) if ok])


def pack(mesh):
    positions, normals, uvs, triangles = mesh
    out = struct.pack("<II", len(positions), triangles.size)
    for p, n, t in zip(positions, normals, np.clip(uvs, 0, 1)):
        n = np.round(n / max(np.linalg.norm(n), 1e-9) * 127).astype(int)
        out += struct.pack("<3f4b2H", *p, *n, 0, *np.round(t * 65535).astype(int))
    return out + triangles.astype("<u4").tobytes()


def merged(meshes):
    base, parts = 0, [[], [], [], []]
    for p, n, t, i in meshes:
        for store, value in zip(parts, (p, n, t, i + base)):
            store.append(value)
        base += len(p)
    return tuple(np.concatenate(x) for x in parts)


def main():
    source, out = Path(sys.argv[1]), Path(sys.argv[2])
    images, means = out / "materials", {}
    images.mkdir(parents=True, exist_ok=True)
    for name, asset in TILES:
        d = source / asset
        save_pair(images, name, rgb(d / "Diffuse.jpg"), rgb(d / "nor_gl.jpg"), rgb(d / "arm.jpg"), means)
    for name, asset, stem in PROPS:
        d = source / asset / "textures"
        save_pair(images, name, rgb(d / f"{stem}_diff_1k.jpg"), rgb(d / f"{stem}_nor_gl_1k.jpg"), rgb(d / f"{stem}_arm_1k.jpg"), means)
    dice, sprites = random.Random(5), leaves(source / "shrub_03")
    plants = Image.new("RGBA", (SIZE, SIZE))
    plants.paste(cluster(dice, sprites, 512, 460, 0.068), (0, 0))
    plants.paste(cluster(dice, sprites, 512, 380, 0.075), (512, 0))
    plants.paste(needles(dice, 512), (0, 512))
    plants.paste(cluster(dice, sprites, 512, 520, 0.066, 0.40, (0.95, 1.0, 1.15)), (512, 512))
    save_cutout(images, "foliage", plants, means)
    save_cutout(images, "grass", grass_atlas(source / "grass_medium_01"), means)
    for name, value in means.items():
        print(f"    vec3f({value[0]:.4f}, {value[1]:.4f}, {value[2]:.4f}), // {name}")

    crate = Gltf(source / "wooden_crate_02/model.gltf")
    lid = list(crate.mesh("wooden_crate_02_lid"))
    lid[0] = lid[0] + np.array([0.0, 0.4205, 0.0])
    boulder = Gltf(source / "namaqualand_boulder_02/model.gltf").mesh("boulder_02")
    near = simplify(*boulder, 1400)
    models = [merged([simplify(*crate.mesh("wooden_crate_02_crate"), 760), simplify(*lid, 140)]),
              simplify(*Gltf(source / "wooden_barrels_01/model.gltf").mesh("wooden_barrels_01_barrel01"), 1000),
              near, simplify(*near, 170)]
    for m in models:
        print("model", len(m[0]), "vertices", len(m[3]), "triangles")
    (out / "models").mkdir(exist_ok=True)
    (out / "models/scanned.bin").write_bytes(b"".join(pack(m) for m in models))


if __name__ == "__main__":
    main()
