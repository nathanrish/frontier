"""Dresses MakeHuman bodies and fits recorded movements to them, for the game's people.

    python -I tools/pack_people.py <folder with mpfb, packs and cmu> assets [only this person]

Needs Pillow and numpy, and takes about a minute. The results are committed, so a normal build does
not run this. assets/README.md lists the sources.
"""
import math
import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from dataclasses import replace
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

sys.path.insert(0, str(Path(__file__).resolve().parent))
from pack_assets import collapse, linear  # noqa: E402
from people_body import SCALE, Body, Part, read_obj  # noqa: E402
from people_motion import Performer, Recording, between, facing, loop, turn  # noqa: E402

BONES = ["Hips", "LowerBack", "Spine", "Spine1", "Neck", "Neck1", "Head",
         "RightShoulder", "RightArm", "RightForeArm", "RightHand", "RThumb", "RightFingerBase", "RightHandFinger1",
         "LeftShoulder", "LeftArm", "LeftForeArm", "LeftHand", "LThumb", "LeftFingerBase", "LeftHandFinger1",
         "RightUpLeg", "RightLeg", "RightFoot", "RightToeBase", "LeftUpLeg", "LeftLeg", "LeftFoot", "LeftToeBase"]
SIZE, DETAIL = 1024, 512
RIDER = 0
FIRST_LAYER = 13  # After the layers of pack_assets.py.

SYSTEM = "packs/makehuman_system_assets/"
CLOTHES = SYSTEM + "clothes/"
HAIR = SYSTEM + "hair/"
SHOES = "packs/shoes01/clothes/"

# Colours are linear. A colour of None keeps the image's own.
PEOPLE = [
    {"name": "rider", "shape": ("male", 0.22, {"caucasian": 1.0}, 0.35, -0.1, 0.10),
     "skin": "middleage_caucasian_male/middleage_lightskinned_male_diffuse.png", "eyes": "grey", "stubble": 0.62,
     "brow": ("eyebrow009", (0.045, 0.026, 0.014)), "hair": (HAIR + "short02", (0.050, 0.028, 0.015)),
     "wear": [{"from": CLOTHES + "male_casualsuit03", "top": (0.31, 0.25, 0.175), "bottom": (0.092, 0.070, 0.050)}],
     "shoes": (SHOES + "toigo_ankle_boots_male", (0.075, 0.040, 0.022)),
     "vest": (0.085, 0.048, 0.028), "scarf": (0.26, 0.035, 0.025), "hat": ((0.120, 0.070, 0.038), "cattleman")},
    {"name": "hand", "shape": ("male", 0.45, {"caucasian": 0.8, "asian": 0.2}, 0.5, 0.45, 0.04),
     "skin": "middleage_asian_male/middleage_lightskinned_male_diffuse2.png", "eyes": "brownlight",
     "brow": ("eyebrow009", (0.10, 0.055, 0.028)), "hair": (HAIR + "short02", (0.11, 0.06, 0.03)),
     "beard": ((0.10, 0.052, 0.027), 0.20),
     "wear": [{"from": CLOTHES + "male_worksuit01", "top": (0.29, 0.245, 0.18), "bottom": (0.095, 0.115, 0.150)}],
     "shoes": (SHOES + "toigo_ankle_boots_male", (0.060, 0.036, 0.022)), "hat": ((0.40, 0.29, 0.155), "straw")},
    {"name": "drover", "shape": ("male", 0.35, {"asian": 0.45, "caucasian": 0.55}, 0.1, -0.35, 0.0),
     "skin": "young_asian_male/young_lightskinned_male_diffuse3.png", "eyes": "brownlight", "stubble": 0.5,
     "brow": ("eyebrow008", (0.018, 0.012, 0.009)), "hair": (HAIR + "short02", (0.020, 0.014, 0.011)),
     "wear": [{"from": CLOTHES + "male_casualsuit05", "top": (0.115, 0.078, 0.048), "bottom": (0.150, 0.120, 0.085)}],
     "shoes": (SHOES + "toigo_ankle_boots_male", (0.045, 0.030, 0.022)), "scarf": (0.055, 0.075, 0.115),
     "hat": ((0.035, 0.029, 0.026), "cattleman")},
    {"name": "marshal", "shape": ("male", 0.75, {"african": 1.0}, 0.25, 0.25, 0.08),
     "skin": "old_african_male/old_darkskinned_male_diffuse.png", "calm": 0.45, "eyes": "brownlight",
     "brow": ("eyebrow009", (0.16, 0.15, 0.14)), "hair": (HAIR + "short02", (0.13, 0.125, 0.12)),
     "beard": ((0.17, 0.16, 0.15), 0.08),
     "wear": [{"from": "packs/suits01/clothes/toigo_male_double-breasted_suit", "all": (0.050, 0.043, 0.040)}],
     "shoes": (SHOES + "toigo_ankle_boots_male", (0.030, 0.022, 0.018)), "hat": ((0.055, 0.045, 0.038), "cattleman")},
    {"name": "homesteader", "shape": ("female", 0.30, {"caucasian": 1.0}, 0.0, 0.0, 0.0),
     "skin": "middleage_caucasian_female/middleage_lightskinned_female_diffuse.png", "eyes": "green",
     "brow": ("eyebrow003", (0.09, 0.045, 0.022)), "lashes": True, "hair": (HAIR + "braid01", (0.13, 0.062, 0.028)),
     "wear": [{"from": CLOTHES + "female_elegantsuit01", "top": (0.33, 0.28, 0.21)},
              {"from": "packs/skirts01/clothes/toigo_long_full_skirt", "all": (0.075, 0.095, 0.140)}],
     "shoes": (SHOES + "toigo_ankle_boots_female", (0.045, 0.028, 0.018))},
    {"name": "shopkeeper", "shape": ("female", 0.45, {"african": 0.85, "caucasian": 0.15}, 0.0, 0.35, 0.0),
     "skin": "middleage_african_female/middleage_darkskinned_female_diffuse.png", "calm": 0.45, "eyes": "brownlight",
     "brow": ("eyebrow002", (0.016, 0.011, 0.009)), "lashes": True, "hair": (HAIR + "ponytail01", (0.022, 0.015, 0.012)),
     "wear": [{"from": CLOTHES + "female_elegantsuit01", "top": (0.17, 0.060, 0.048)},
              {"from": "packs/skirts01/clothes/toigo_long_full_skirt", "all": (0.150, 0.105, 0.075)}],
     "shoes": (SHOES + "toigo_ankle_boots_female", (0.030, 0.022, 0.018)), "hat": ((0.38, 0.28, 0.15), "straw")},
]


# --- Painting -------------------------------------------------------------------------------------

def paint(size, uvs, triangles, values):
    """Spreads corner values over an image along the texture coordinates. Returns values and mask."""
    out, mask = np.zeros((size, size, values.shape[1]), np.float32), np.zeros((size, size), bool)
    spots = uvs * size - 0.5
    for t in triangles:
        a, b, c = spots[t]
        low = np.maximum(np.floor(np.minimum(np.minimum(a, b), c)).astype(int), 0)
        high = np.minimum(np.ceil(np.maximum(np.maximum(a, b), c)).astype(int), size - 1)
        area = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if abs(area) < 1e-9 or (high < low).any():
            continue
        x, y = np.meshgrid(np.arange(low[0], high[0] + 1), np.arange(low[1], high[1] + 1))
        v = ((x - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (y - a[1])) / area
        w = ((b[0] - a[0]) * (y - a[1]) - (x - a[0]) * (b[1] - a[1])) / area
        slack = 1.0 / math.sqrt(abs(area))
        inside = (v >= -slack) & (w >= -slack) & (v + w <= 1 + slack)
        yy, xx = y[inside], x[inside]
        v, w = v[inside][:, None], w[inside][:, None]
        out[yy, xx] = values[t[0]] * (1 - v - w) + values[t[1]] * v + values[t[2]] * w
        mask[yy, xx] = True
    return out, mask


def srgb(value):
    value = np.clip(value, 0, 1)
    return np.where(value <= 0.0031308, value * 12.92, 1.055 * value ** (1 / 2.4) - 0.055)


def noise(size, cells, seed):
    rng = np.random.default_rng(seed)
    grid = Image.fromarray(rng.random((cells, cells), np.float32))
    return np.asarray(grid.resize((size, size), Image.BICUBIC))


def recolor(image, color, contrast=1.0):
    """Keeps the light and dark of an image and gives it a new average colour."""
    pixels = np.asarray(image.convert("RGBA"), np.float32)
    light = linear(pixels[..., :3]).mean(2)
    solid = pixels[..., 3] > 128
    level = np.median(light[solid & (light > 0.004)]) if (solid & (light > 0.004)).any() else 0.5
    light = np.clip(light / level, 0.12, 2.6) ** contrast
    out = np.dstack([srgb(light[..., None] * np.array(color)) * 255, pixels[..., 3]])
    return Image.fromarray(out.round().astype(np.uint8), "RGBA")


def tinted(image, factor):
    """Multiplies linear colour by a map of factors."""
    pixels = np.asarray(image.convert("RGBA"), np.float32)
    out = np.dstack([srgb(linear(pixels[..., :3]) * factor) * 255, pixels[..., 3]])
    return Image.fromarray(out.round().astype(np.uint8), "RGBA")


def weather(part, ground, seed, amount=1.0):
    """Dust that climbs from the ground, and wear in blotches."""
    size = part.image.width
    places, mask = paint(512, part.uvs, part.triangles, part.points)
    height = np.where(mask, places[..., 1] - ground, 9.0)
    grain = noise(512, 24, seed) * 0.6 + noise(512, 90, seed + 1) * 0.4
    dust = np.clip(1.15 - height / 3.6 + (grain - 0.5) * 0.9, 0, 1) * 0.55 * amount
    blotch = 0.84 + 0.32 * grain
    up = lambda a: np.asarray(Image.fromarray(a.astype(np.float32)).resize((size, size), Image.BICUBIC))
    dust, blotch = up(dust)[..., None], up(blotch)[..., None]
    pixels = np.asarray(part.image.convert("RGBA"), np.float32)
    color = linear(pixels[..., :3]) * blotch
    color = color * (1 - dust) + np.array([0.27, 0.185, 0.115]) * dust * (0.6 + 0.4 * blotch)
    part.image = Image.fromarray(np.dstack([srgb(color) * 255, pixels[..., 3]]).round().astype(np.uint8), "RGBA")
    return part


# --- Pieces ---------------------------------------------------------------------------------------

def components(count, triangles):
    """Numbers the pieces that hang together."""
    parent = np.arange(count)
    while True:
        low = parent[triangles].min(1)
        new = parent.copy()
        for i in range(3):
            np.minimum.at(new, triangles[:, i], low)
        new = new[new]
        if (new == parent).all():
            return parent
        parent = new


def split(part, test):
    """Two parts, by a test on the middle of every island of the texture."""
    island = components(len(part.points), part.triangles)
    chosen = np.zeros(len(part.points), bool)
    for i in np.unique(island):
        own = island == i
        chosen[own] = test(part.points[own].mean(0))
    pick = chosen[part.triangles[:, 0]]
    return part.keep(part.triangles[pick]), part.keep(part.triangles[~pick])


def load_image(folder, word):
    found = [p for p in sorted(Path(folder).glob("*.png")) if word in p.stem.lower()]
    return Image.open(found[0]) if found else None


def dress(root, folder, body, hidden, shoes=False):
    part = body.wear(root / folder, hidden)
    here = root / folder
    pictures = [p for p in sorted(here.glob("*.png")) if not any(w in p.stem.lower() for w in ("norm", "_ao", "spec", "_nrm", "bump", "_h", "_s"))]
    named = [p for p in pictures if "diff" in p.stem.lower()]
    part.image = Image.open((named or pictures)[0]).convert("RGBA")
    part.relief = load_image(here, "norm")
    ao = load_image(here, "_ao")
    if ao is not None:
        shade = np.asarray(ao.convert("L").resize(part.image.size), np.float32)[..., None] / 255
        part.image = tinted(part.image, 0.35 + 0.65 * shade)
    return part


def one_joint(count, name):
    joints = np.zeros((count, len(BONES)))
    joints[:, BONES.index(name)] = 1
    return joints


def lathe(name, rings, sides, joints):
    """A surface through rings of points, with the image wrapped around it."""
    points, uvs, triangles = [], [], []
    for i, ring in enumerate(rings):
        for s in range(sides + 1):
            angle = 2 * math.pi * s / sides
            points.append(ring(angle))
            uvs.append((0.02 + 0.96 * s / sides, 0.02 + 0.96 * i / (len(rings) - 1)))
    for i in range(len(rings) - 1):
        for s in range(sides):
            a, b = i * (sides + 1) + s, (i + 1) * (sides + 1) + s
            triangles += [(a, b, a + 1), (a + 1, b, b + 1)]
    points = np.array(points)
    _, source = np.unique(points.round(6), axis=0, return_inverse=True)
    return Part(name, points, np.array(uvs), np.array(triangles), one_joint(len(points), joints), source.reshape(-1))


def felt(color, band, straw, crown_from, seed):
    """Image for a hat: brim at the top, then the band, then the crown."""
    grain = noise(512, 170, seed) * 0.5 + noise(512, 20, seed + 1) * 0.5
    light = 0.78 + 0.44 * grain
    if straw:
        y, x = np.mgrid[0:512, 0:512]
        weave = np.sin(x * 0.55) * np.sin(y * 0.8)
        light = light * (0.82 + 0.25 * weave)
    out = light[..., None] * np.array(color)
    rows = np.arange(512) / 512
    ring = (rows > crown_from) & (rows < crown_from + 0.05)
    out[ring] = light[ring][..., None] * np.array(band)
    out *= (1 - 0.45 * np.exp(-((rows - crown_from) / 0.018) ** 2))[:, None, None]
    return Image.fromarray((srgb(out) * 255).round().astype(np.uint8)).convert("RGBA")


def hat(body, color, style):
    """Fitted to the skull. The brim is curled up at the sides and dips in front."""
    head = body.joint("Head")
    skull = body.points[:13380][body.weights[:13380, BONES.index("Head")] > 0.9]
    top = skull[:, 1].max()
    level = top - 0.62
    around = skull[np.abs(skull[:, 1] - level) < 0.12]
    middle = np.array([0.0, level, (around[:, 2].max() + around[:, 2].min()) / 2])
    wide = np.abs(around[:, 0]).max() * 1.07 + 0.03
    deep = (around[:, 2].max() - around[:, 2].min()) / 2 * 1.06 + 0.03
    straw = style == "straw"
    brim, tall = (1.05, 0.98) if straw else (0.92, 1.16)

    def ring(out, up, crown=0.0, under=0.0):
        def at(angle):
            s, c = math.sin(angle), math.cos(angle)
            r = 1.0 + out / ((wide + deep) / 2)
            x, z = s * wide * r, c * deep * r
            y = up
            if out > 0:  # Brim.
                share = min(out / brim, 1.0)
                y += share ** 1.7 * ((0.30 if straw else 0.62) * abs(s) ** 2.4 - (0.16 + 0.05 * c) * abs(c) ** 2)
            if crown > 0:  # A crease along the top and a dent on each side of the front.
                y -= crown * 0.22 * math.exp(-(x / 0.24) ** 2)
                pinch = crown * (0.17 if c > 0 else 0.05) * abs(c) * (0 if straw else 1)
                x *= 1 - pinch
            return middle + np.array([x, y - under, z])
        return at

    rings = [ring(-0.02, 0.0, under=0.06), ring(brim * 0.5, 0.0, under=0.06), ring(brim, 0.0, under=0.06), ring(brim, 0.0),
             ring(brim * 0.72, 0.0), ring(brim * 0.4, 0.01), ring(brim * 0.12, 0.03), ring(0.0, 0.08),
             ring(-0.02, 0.32), ring(-0.05, tall * 0.62), ring(-0.10, tall * 0.88, 0.5), ring(-0.20, tall * 0.99, 0.9),
             ring(-0.38, tall * 1.02, 1.0), ring(-0.56, tall * 0.99, 1.0), ring(-0.72, tall * 0.97, 1.0)]
    part = lathe("hat", rings, 36, "Head")
    part.image = felt(color, np.array(color) * 0.32, straw, 7 / 14 * 0.96 + 0.015, 31)
    # Leaning the hat back a little shows the face.
    lean = turn("X", -0.06)
    part.points = (part.points - middle) @ lean.T + middle
    return part, level + 0.02


def scarf(body, color):
    """A bandana around the neck, tied with its point in front."""
    neck = body.joint("Neck")
    ring = body.points[:13380]
    level = neck[1] + 0.22
    around = ring[(np.abs(ring[:, 1] - level) < 0.16) & (np.abs(ring[:, 0]) < 1.1)]
    middle = np.array([0, level, (around[:, 2].max() + around[:, 2].min()) / 2])
    wide, deep = np.abs(around[:, 0]).max() + 0.10, (around[:, 2].max() - around[:, 2].min()) / 2 + 0.10

    def loop_at(out, up, front):
        def at(angle):
            s, c = math.sin(angle), math.cos(angle)
            ahead = max(c, 0) ** 3
            fold = 0.035 * math.sin(angle * 9) + 0.025 * math.sin(angle * 5 + 1)
            r = out + fold * (1 if out > 0.05 else 0.3)
            return middle + np.array([s * (wide + r), up - 0.20 * c * (c > 0) - ahead * front, c * (deep + r) + ahead * front * 0.06])
        return at

    rings = [loop_at(0.02, 0.30, 0), loop_at(0.14, 0.27, 0), loop_at(0.24, 0.10, 0.05), loop_at(0.24, -0.10, 0.35),
             loop_at(0.17, -0.24, 0.85), loop_at(0.10, -0.26, 0.90)]
    part = lathe("scarf", rings, 40, "Neck")
    for i in range(len(part.points)):
        share = np.clip((part.points[i, 1] - neck[1] + 0.6) / 1.0, 0, 1)
        part.joints[i] = 0
        part.joints[i, BONES.index("Spine1")] = 1 - share
        part.joints[i, BONES.index("Neck")] = share
    y, x = np.mgrid[0:256, 0:256]
    spots = ((x % 22 - 11) ** 2 + (y % 26 - 13) ** 2 < 11)
    light = (0.75 + 0.5 * noise(256, 40, 5))[..., None] * np.where(spots[..., None], np.array([0.42, 0.36, 0.28]), np.array(color))
    part.image = Image.fromarray((srgb(light) * 255).round().astype(np.uint8)).convert("RGBA")
    return part


def waistcoat(shirt, body, color):
    """The shirt's body once more, a little further out, cut open in front and at the arms."""
    arms = [BONES.index(f"{side}{name}") for side in ("Left", "Right") for name in ("ForeArm", "Hand")]
    part = shirt.keep(shirt.triangles[shirt.joints[shirt.triangles][:, :, arms].sum(2).max(1) < 0.02])
    part.smooth()
    places, mask = paint(SIZE, part.uvs, part.triangles, part.points)
    neck, hips = body.joint("Neck")[1], body.joint("Hips")[1]
    shoulder = abs(body.joint("LeftArm")[0])
    x, y, z = np.abs(places[..., 0]), places[..., 1], places[..., 2]
    opening = np.where(z > 0.2, 0.05 + np.clip((y - hips - 2.6) / 2.9, 0, 1) ** 1.2 * 0.95, 0.0)
    sleeve = shoulder - 0.42 + np.clip((y - neck + 1.0) / 1.0, 0, 1) * 0.05
    under = np.clip((neck - 1.6 - y) / 0.8, 0, 1) * 0.3  # Below the arm the side stays covered.
    hem = hips + 0.12 - 0.35 * np.clip(1 - x / 1.0, 0, 1) * (z > 0)
    solid = mask & (x > opening) & (x < sleeve + under) & (y > hem) & (y < neck + 0.35)
    seam = mask & ((x < opening + 0.09) | (x > sleeve + under - 0.07) | (y < hem + 0.08))
    grain = 0.72 + 0.35 * noise(SIZE, 40, 11) + 0.22 * noise(SIZE, 300, 12)
    light = grain * np.where(seam, 0.62, 1.0)
    rows = (y - hips) % 0.55
    button = (z > 0.2) & (np.abs(x - opening - 0.13) < 0.045) & (np.abs(rows - 0.2) < 0.045) & (places[..., 0] > 0) & (y < hips + 2.9)
    pixels = light[..., None] * np.array(color)
    pixels[button] = np.array([0.34, 0.24, 0.12])
    part.image = Image.fromarray(np.dstack([srgb(pixels) * 255, solid * 255.0]).round().astype(np.uint8), "RGBA")
    part.points = part.points + part.normals * 0.10
    corner = np.clip((part.uvs * SIZE).astype(int), 0, SIZE - 1)
    kept = np.asarray(Image.fromarray(solid.astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(9)))[corner[:, 1], corner[:, 0]] > 0
    part = part.keep(part.triangles[kept[part.triangles].any(1)])
    part.name, part.relief = "vest", None
    return part


def grow_beard(skin, body, color, length):
    """Hair in layers: the same strands on several copies of the skin, each a little further out."""
    skin.smooth()
    places, mask = paint(SIZE, skin.uvs, skin.triangles, skin.points)
    spot = places - body.joint("Head")
    x, y, z = np.abs(spot[..., 0]), spot[..., 1], spot[..., 2]
    low = np.clip((-0.06 + 1.0 * np.clip(x - 0.42, 0, 0.5) - y) / 0.10, 0, 1) * np.clip((y + 1.0) / 0.2, 0, 1)
    front = np.clip((z - 0.02) / 0.15, 0, 1)
    lips = np.exp(-((x / 0.25) ** 4 + ((y + 0.35) / 0.075) ** 4))
    cover = mask * low * front * (1 - lips)
    strands = noise(SIZE, 420, 21) * 0.7 + noise(SIZE, 90, 22) * 0.3
    alpha = np.clip((cover * 0.80 - strands) * 6 + 0.5, 0, 1)
    light = 0.55 + 0.9 * noise(SIZE, 300, 23)
    image = np.dstack([srgb(light[..., None] * np.array(color)) * 255, alpha * 255])
    skin.image = Image.fromarray(image.round().astype(np.uint8), "RGBA")
    corner = np.clip((skin.uvs * SIZE).astype(int), 0, SIZE - 1)
    much = np.asarray(Image.fromarray((cover * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(9)))[corner[:, 1], corner[:, 0]] / 255
    base = skin.keep(skin.triangles[(much[skin.triangles] > 0.05).any(1)])
    thick = np.asarray(Image.fromarray((cover * 255).astype(np.uint8)).filter(ImageFilter.BoxBlur(5)))[corner[:, 1], corner[:, 0]] / 255
    thick = thick[np.unique(skin.triangles[(much[skin.triangles] > 0.05).any(1)])][:, None]
    layers, count = 5, len(base.points)
    grown = [base.points + (base.normals * 0.75 + np.array([0, -0.65, 0.1])) * length * thick * (i + 1) / layers + base.normals * 0.008
             for i in range(layers)]
    return Part("beard", np.concatenate(grown), np.tile(base.uvs, (layers, 1)),
                np.concatenate([base.triangles + i * count for i in range(layers)]), np.tile(base.joints, (layers, 1)),
                np.concatenate([base.source + i * (base.source.max() + 1) for i in range(layers)]), image=base.image,
                moves=None if base.moves is None else np.tile(base.moves, (layers, 1, 1)))


def paint_skin(root, person, body):
    """Eyebrows, stubble and weather on the skin itself."""
    image = Image.open(root / SYSTEM / "skins" / person["skin"]).convert("RGB")
    size = image.width
    skin = linear(np.asarray(image, np.float32))
    # The darker photographs are far too orange once lit.
    grey = skin @ np.array([0.2126, 0.7152, 0.0722])
    skin += (grey[..., None] * np.array([1.12, 0.98, 0.86]) - skin) * person.get("calm", 0.0)
    first_uv = np.zeros((len(body.points), 2))
    first_uv[body.faces[:, :, 0].ravel()] = body.uvs[body.faces[:, :, 1].ravel()]

    name, color = person["brow"]
    folder = root / SYSTEM / "eyebrows" / name
    brow = body.wear(folder)
    ink = np.asarray(Image.open(next(folder.glob("*.png"))).convert("RGBA"), np.float32)[..., 3] / 255
    spots = np.einsum("vk,vkd->vd", brow.share, first_uv[brow.on])
    around, mask = paint(size, spots, brow.triangles, brow.uvs)
    at = np.clip((around * len(ink)).astype(int), 0, len(ink) - 1)
    cover = np.where(mask, ink[at[..., 1], at[..., 0]], 0)[..., None] * 0.9
    skin = skin * (1 - cover) + np.array(color) * cover

    places, mask = paint(1024, body.uvs, body.faces[:, :, 1], per_uv(body, body.points))
    jaw, head = body.joint("Neck1"), body.joint("Head")
    x, y, z = np.abs(places[..., 0]), places[..., 1] - head[1], places[..., 2] - head[2]
    grain = noise(1024, 500, 3)
    up = lambda a: np.asarray(Image.fromarray(a.astype(np.float32)).resize((size, size), Image.BICUBIC))[..., None]
    if person.get("stubble"):
        low = np.clip((0.02 + 1.1 * np.clip(x - 0.42, 0, 0.4) - y) / 0.14, 0, 1) * np.clip((y + 1.1) / 0.3, 0, 1)
        front = np.clip((z - 0.05) / 0.35, 0, 1)
        lips = np.exp(-((x / 0.27) ** 4 + ((y + 0.34) / 0.10) ** 4))
        cover = mask * low * front * (1 - lips) * person["stubble"] * (0.45 + 0.8 * grain)
        skin = skin * (1 - up(np.clip(cover, 0, 0.8)) * np.array([0.62, 0.55, 0.46]))
    ruddy = up(mask * np.clip(z / 1.2, 0, 1) * np.exp(-((y - 0.10) / 0.28) ** 2) * (0.6 + 0.6 * noise(1024, 60, 9)))
    skin = skin * (1 - ruddy * np.array([0.10, 0.24, 0.26]))
    return Image.fromarray((srgb(skin) * 255).round().astype(np.uint8)).convert("RGBA")


def per_uv(body, values):
    out = np.zeros((len(body.uvs), values.shape[1]))
    out[body.faces[:, :, 1].ravel()] = values[body.faces[:, :, 0].ravel()]
    return out


def build(root, person):
    """All parts of a person in their two images: clothes, and skin with hair."""
    body = Body(root / "mpfb", BONES).shape(*person["shape"])
    hidden = np.zeros(len(body.base), bool)
    ground = body.points[:13380, 1].min() - 0.12
    waist = body.joint("Hips")[1] + 0.3
    clothes, face = [], []
    for item in person["wear"]:
        part = dress(root, item["from"], body, hidden)
        if "all" in item:
            part.image = recolor(part.image, item["all"], 0.12 if "skirt" in item["from"] else 0.7)
            clothes.append((replace(part, name="cloth", flags=(1, 0)), 1.0, 2600))
            continue
        top, bottom = split(part, lambda middle: middle[1] > waist)
        if "worksuit" in item["from"]:  # The overalls reach up to the chest: tell them from the shirt by colour.
            tone = np.asarray(part.image.convert("RGB"), np.float32)
            at = np.clip((part.uvs * len(tone)).astype(int), 0, len(tone) - 1)
            blue = tone[at[:, 1], at[:, 0]]
            is_blue = blue[:, 2] > blue[:, 0] + 25
            island = components(len(part.points), part.triangles)
            share = np.array([is_blue[island == i].mean() for i in island])
            pick = share[part.triangles[:, 0]] < 0.4
            top, bottom = part.keep(part.triangles[pick]), part.keep(part.triangles[~pick])
        top.image = recolor(top.image, item["top"], 0.3)
        clothes.append((replace(top, name="top", flags=(1, 0)), 1.0, 2500))
        if "vest" in person:
            clothes.append((replace(waistcoat(top, body, person["vest"]), flags=(0, 0)), 1.0, 1200))
        if "bottom" in item:
            bottom.image = recolor(bottom.image, item["bottom"], 0.6)
            clothes.append((replace(bottom, name="bottom", flags=(0, 0)), 0.9, 1500))
    folder, color = person["shoes"]
    shoes = dress(root, folder, body, hidden)
    shoes.image = recolor(shoes.image, color, 0.8)
    clothes.append((replace(shoes, name="shoes"), 0.7, 900))
    clothes = [(weather(p, ground, 50 + i, 0.8), d, t) for i, (p, d, t) in enumerate(clothes)]

    crown = None
    if "hat" in person:
        part, crown = hat(body, *person["hat"])
        clothes.append((part, 0.9, 900))
    if "scarf" in person:
        clothes.append((scarf(body, person["scarf"]), 1.8, 420))

    teeth = lambda middles, uvs: ~((uvs[:, 0] < 0.45) & (uvs[:, 1] > 0.34) & (uvs[:, 1] < 0.47) & (uvs[:, 0] < 0.17) | (uvs[:, 1] > 0.63) & (uvs[:, 1] < 0.83) & (uvs[:, 0] > 0.25) & (uvs[:, 0] < 0.46) | (uvs[:, 0] > 0.74) & (uvs[:, 1] > 0.85))
    skin = body.skin(paint_skin(root, person, body), hidden, teeth)
    head = skin.joints[:, [BONES.index("Head"), BONES.index("Neck1")]].sum(1) > 0.5
    on_head = head[skin.triangles].all(1)
    face.append((skin.keep(skin.triangles[on_head]), 1.7, 3600))
    clothes.append((skin.keep(skin.triangles[~on_head]), 1.1, 1300))

    eyes = body.wear(root / SYSTEM / "eyes/low-poly")
    eyes.image = tinted(Image.open(root / SYSTEM / f"eyes/materials/{person['eyes']}_eye.png"), 0.62)
    face.append((replace(eyes, name="eyes", flags=(0, 0.5)), 3.0, 999))
    if person.get("lashes"):
        lashes = body.wear(root / SYSTEM / "eyelashes/eyelashes01")
        lashes.image = recolor(Image.open(root / SYSTEM / "eyelashes/eyelashes01/eyelashes01.png"), (0.01, 0.007, 0.006))
        face.append((replace(lashes, name="lashes"), 2.0, 200))
    folder, color = person["hair"]
    hair = dress(root, folder, body, None)
    hair.image = recolor(hair.image, color, 0.75)
    if crown is not None:
        hair = hair.keep(hair.triangles[(hair.points[hair.triangles][:, :, 1] < crown).any(1)])
        # What is left must stay inside the hat.
        skull = body.joint("Head")
        lift = np.clip((hair.points[:, 1] - crown + 0.45) / 0.45, 0, 1)
        hair.points[:, [0, 2]] = skull[[0, 2]] + (hair.points[:, [0, 2]] - skull[[0, 2]]) * (1 - 0.10 * lift[:, None])
        hair.points[:, 1] = np.minimum(hair.points[:, 1], crown + 0.15)
    face.append((replace(hair, name="hair"), 1.0, 2000))
    if "beard" in person:
        beard = grow_beard(skin.keep(skin.triangles[on_head]), body, *person["beard"])
        face.append((replace(beard, name="beard"), 1.5, 2400))
    return body, clothes, face, ground


# --- Atlases --------------------------------------------------------------------------------------

def place(parts, width, height, margin=6):
    """Finds room for every island of every part. Returns pieces of image to copy, and new uvs."""
    islands = []
    for index, (part, density, _) in enumerate(parts):
        label = components(len(part.points), part.triangles)
        a, b, c = (part.points[part.triangles[:, i]] for i in range(3))
        ua, ub, uc = (part.uvs[part.triangles[:, i]] for i in range(3))
        area = np.linalg.norm(np.cross(b - a, c - a), axis=1)
        flat = np.abs((ub - ua)[:, 0] * (uc - ua)[:, 1] - (uc - ua)[:, 0] * (ub - ua)[:, 1])
        boxes = []
        for i in np.unique(label):
            own = label == i
            mine = own[part.triangles[:, 0]]
            boxes.append([part.uvs[own].min(0), part.uvs[own].max(0), {i}, area[mine].sum(), flat[mine].sum()])
        merged = True
        while merged:  # Islands that share a place in the image stay together.
            merged = False
            for i in range(len(boxes)):
                for j in range(i + 1, len(boxes)):
                    p, q = boxes[i], boxes[j]
                    shared = np.clip(np.minimum(p[1], q[1]) - np.maximum(p[0], q[0]), 0, None).prod()
                    if shared > 0.4 * max(min((p[1] - p[0]).prod(), (q[1] - q[0]).prod()), 1e-9):
                        boxes[i] = [np.minimum(p[0], q[0]), np.maximum(p[1], q[1]), p[2] | q[2], p[3] + q[3], p[4] + q[4]]
                        del boxes[j]
                        merged = True
                        break
                if merged:
                    break
        for low, high, own, world, image in boxes:
            islands.append({"part": index, "low": low, "high": high, "own": own,
                            "size": (high - low) * density * math.sqrt(world / max(image, 1e-9))})
    islands.sort(key=lambda i: -i["size"][1])

    def fits(scale):
        """Rows of falling height; what is short enough also goes on top of others in the row."""
        shelves, spots = [], []
        for island in islands:
            w, h = np.ceil(np.maximum(island["size"] * scale, 3)).astype(int) + 2 * margin
            spot = None
            for shelf in shelves:
                for column in shelf["columns"]:
                    if column["w"] >= w and column["used"] + h <= shelf["h"]:
                        spot = (column["x"], shelf["y"] + column["used"])
                        column["used"] += h
                        break
                if spot is None and shelf["x"] + w <= width and h <= shelf["h"]:
                    spot = (shelf["x"], shelf["y"])
                    shelf["columns"].append({"x": shelf["x"], "w": w, "used": h})
                    shelf["x"] += w
                if spot:
                    break
            if spot is None:
                y = shelves[-1]["y"] + shelves[-1]["h"] if shelves else 0
                if y + h > height or w > width:
                    return None
                shelves.append({"y": y, "h": h, "x": w, "columns": [{"x": 0, "w": w, "used": h}]})
                spot = (0, y)
            spots.append((*spot, w, h))
        return spots

    low, high = 1.0, 4000.0
    for _ in range(26):
        middle = (low + high) / 2
        low, high = (middle, high) if fits(middle) else (low, middle)
    return islands, fits(low), low


def atlas(parts, width, height, left):
    """Copies all images into one, and moves the texture coordinates there."""
    margin = 6
    islands, spots, scale = place(parts, width, height, margin)
    color = Image.new("RGBA", (width, height), (90, 70, 55, 255))
    detail = np.zeros((height, width, 3), np.float32) + [0.5, 0.5, 0.85]
    labels = [components(len(p.points), p.triangles) for p, _, _ in parts]
    placed = [p.uvs.copy() for p, _, _ in parts]
    for island, (x, y, w, h) in zip(islands, spots):
        part = parts[island["part"]][0]
        span = np.maximum(island["high"] - island["low"], 1e-6)
        inner = np.array([w, h]) - 2 * margin
        edge = span * margin / inner
        box = [island["low"][0] - edge[0], island["low"][1] - edge[1], island["high"][0] + edge[0], island["high"][1] + edge[1]]
        # The image goes on past its own edge, so that a margin always holds something sensible.
        def cut(image, fill):
            size = image.width
            region = [int(round(v * size)) for v in box]
            region[2], region[3] = max(region[2], region[0] + 1), max(region[3], region[1] + 1)
            rows = np.clip(np.arange(region[1], region[3]), 0, size - 1)
            columns = np.clip(np.arange(region[0], region[2]), 0, size - 1)
            return Image.fromarray(np.asarray(image)[np.ix_(rows, columns)]).resize((w, h), Image.LANCZOS if min(len(rows), len(columns)) > 3 else Image.NEAREST)
        piece = cut(bled(part), None)
        color.paste(piece, (x, y))
        rough = {"skin": 0.50, "eyes": 0.08, "hair": 0.62, "beard": 0.75, "shoes": 0.55, "vest": 0.62, "hat": 0.9}.get(part.name, 0.92)
        light = np.asarray(piece.convert("L"), np.float32) / 255
        if part.relief is not None:
            normal = np.asarray(cut(part.relief.convert("RGB"), None), np.float32) / 255
            tilt = normal[..., :2]
        else:  # Dark lines lie deeper: enough for pores, weave and strands.
            strength = {"skin": 1.1, "eyes": 0.0, "hair": 1.6, "beard": 1.6}.get(part.name, 1.2)
            gy, gx = np.gradient(light) if min(light.shape) > 1 else (light * 0, light * 0)
            tilt = np.dstack([0.5 - gx * strength, 0.5 + gy * strength])
        detail[y:y + h, x:x + w, :2] = np.clip(tilt, 0, 1)
        detail[y:y + h, x:x + w, 2] = np.clip(rough + (0.5 - light) * 0.12, 0.05, 1)
        own = np.isin(labels[island["part"]], list(island["own"]))
        uvs = parts[island["part"]][0].uvs[own]
        placed[island["part"]][own] = (uvs - island["low"]) / span * inner + [x + margin + left, y + margin]
    for (part, _, _), uvs in zip(parts, placed):
        part.uvs = uvs / SIZE
    print(f"  {scale * 10:.0f} pixels per metre")
    return color, detail


def bled(part):
    """Fills see-through pixels with the colour nearby, so that edges get no foreign rim."""
    if not hasattr(part, "filled"):
        image = part.image
        pixels = np.asarray(image, np.float32)
        alpha = pixels[..., 3:] / 255
        if alpha.min() < 0.99:
            color, total = pixels[..., :3] * alpha, alpha.copy()
            for step in (4, 16, 64):
                near = np.dstack([np.asarray(Image.fromarray(c).resize((image.width // step, image.height // step), Image.BOX)
                                             .resize(image.size, Image.BILINEAR))
                                  for c in np.moveaxis(np.dstack([color, total]).astype(np.float32), 2, 0)])
                empty = total[..., 0] < 0.05
                color[empty], total[empty] = near[empty][:, :3], near[empty][:, 3:]
            image = Image.fromarray(np.dstack([np.clip(color / np.maximum(total, 1e-4), 0, 255), pixels[..., 3]]).round().astype(np.uint8), "RGBA")
        part.filled = image
    return part.filled


# --- Files ----------------------------------------------------------------------------------------

def level(parts, share):
    """Joins the parts into one mesh with fewer triangles."""
    out, base = [], 0
    store = {k: [] for k in ("points", "normals", "uvs", "joints", "marks", "triangles")}
    for part, layer, target in parts:
        target = max(12, int(target * share))
        kept = part
        if share < 0.5 and part.name in ("lashes",):
            continue
        if len(part.triangles) > target:
            kept = part.keep(collapse(part.points, part.triangles, target))
        store["points"].append(kept.points)
        store["normals"].append(kept.normals)
        store["uvs"].append(kept.uvs)
        store["joints"].append(kept.joints)
        store["marks"].append(np.tile([layer, *(round(f * 255) for f in part.flags), 0], (len(kept.points), 1)))
        store["triangles"].append(kept.triangles + base)
        base += len(kept.points)
    return {k: np.concatenate(v) for k, v in store.items()}


def pack_mesh(mesh, ground):
    """Quantized corners, 28 bytes each. Turned to face -Z, in metres, standing on the ground."""
    points = (mesh["points"] - [0, ground, 0]) * SCALE * [-1, 1, -1]
    normals = mesh["normals"] * [-1, 1, -1]
    normals = normals / np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-9)
    order = np.argsort(-mesh["joints"], axis=1)[:, :4]
    weights = np.take_along_axis(mesh["joints"], order, 1)
    weights = np.floor(weights / weights.sum(1, keepdims=True) * 255).astype(int)
    weights[:, 0] += 255 - weights.sum(1)
    count = len(points)
    record = np.zeros(count, np.dtype([("p", "<i2", 4), ("n", "i1", 4), ("m", "u1", 4), ("t", "<u2", 2), ("j", "u1", 4), ("w", "u1", 4)]))
    record["p"][:, :3] = np.round(points * 10000)
    record["n"][:, :3] = np.round(normals * 127)
    record["m"] = mesh["marks"]
    record["t"] = np.round(np.clip(mesh["uvs"], 0, 1) * 65535)
    record["j"], record["w"] = order, weights
    assert count < 65536
    triangles = mesh["triangles"].astype("<u2")
    data = struct.pack("<II", count, triangles.size) + record.tobytes() + triangles.tobytes()
    return data + b"\0" * (-len(data) % 4)


def make(task):
    root, index = task
    person = PEOPLE[index]
    if index == RIDER:  # The player: pack_player.py. The movements are fitted to this body.
        body = Body(root / "mpfb", BONES).shape(*person["shape"])
        ground = body.points[:13380, 1].min() - 0.12
        return None, None, [], np.array([(body.joint(name) - [0, ground, 0]) * SCALE for name in BONES])
    body, clothes, face, ground = build(root, person)
    print(person["name"])
    for part, _, _ in clothes + face:
        part.smooth()
    outfit = atlas(clothes, SIZE, SIZE, 0)
    looks = atlas(face, SIZE // 2, SIZE, SIZE // 2 * (index % 2))
    parts = [(p, FIRST_LAYER + index, t) for p, _, t in clothes] + \
        [(p, FIRST_LAYER + len(PEOPLE) + index // 2, t) for p, _, t in face]
    meshes = [level(parts, share) for share in (1.0, 0.2)]
    print("  ", [len(m["triangles"]) for m in meshes], "triangles", [len(m["points"]) for m in meshes], "corners")
    rest = np.array([(body.joint(name) - [0, ground, 0]) * SCALE for name in BONES])
    return outfit, looks, [pack_mesh(m, ground) for m in meshes], rest


def save_layer(folder, name, color, detail):
    solid = np.asarray(color)
    Image.fromarray(solid[..., :3]).save(folder / f"{name}-color.jpg", quality=88, optimize=True)
    Image.fromarray(solid[..., 3]).save(folder / f"{name}-alpha.png", optimize=True)
    small = Image.fromarray((np.clip(detail, 0, 1) * 255).round().astype(np.uint8)).resize((DETAIL, DETAIL), Image.BOX)
    small.save(folder / f"{name}-detail.jpg", quality=88, subsampling=0, optimize=True)


def movements(root, performer):
    """The clips, in the order of Person::Movement in person.h."""
    def still(name, first, length, rate, blend=0.12, straight=True):
        recording = Recording(root / f"cmu/{name}.bvh")
        turns, hips, _ = loop(performer, recording, first, length, rate, blend, straight=straight)
        return performer.finish(turns, performer.ground(turns, hips), rate)

    def step(name, first, length, right_ahead):
        # The game counts steps from the moment the feet pass, with the right foot swinging forward.
        recording = Recording(root / f"cmu/{name}.bvh")
        first = max(right_ahead - round(length / 4), round(length * 0.25) + 1) if first is None else first
        turns, hips, covered = loop(performer, recording, first, length, 30, 0.2, travel=True)
        late = ((right_ahead - first) / length - 0.25) % 1.0
        move = round(late * len(turns))
        turns, hips = np.roll(turns, -move, 0), np.roll(hips, -move, 0)
        print(f"{name}: {covered:.2f} m per two steps")
        return performer.finish(turns, performer.ground(turns, hips), 30)

    def jump():
        recording = Recording(root / "cmu/13_11.bvh")
        turns, hips = performer.world(recording, np.array([258]))
        turns = turn("Y", -facing(turns)) @ turns
        hips = np.array([[0, performer.hip * 0.98, 0]])
        return performer.finish(turns, hips, 1, False)

    def swim():
        recording = Recording(root / "cmu/79_02.bvh")
        turns, hips, _ = loop(performer, recording, 92, 600, 15, 0.1)
        turns = turn("X", 1.2) @ turns
        # The recorded person swims standing up, so the head has to look ahead again, and the legs kick.
        for name, back in (("Neck", 0.35), ("Neck1", 0.65), ("Head", 0.9)):
            j = performer.at(name)
            turns[:, j] = turn("X", -back) @ turns[:, j]
        phase = np.arange(len(turns)) / 15 * 2 * np.pi * 2
        phase *= round(len(turns) / 15 * 2) / (len(turns) / 15 * 2)
        for side, sign in (("Left", 1), ("Right", -1)):
            kick = np.sin(phase) * 0.28 * sign
            for name, more in (("UpLeg", 0.0), ("Leg", 0.25), ("Foot", 0.9), ("ToeBase", 0.9)):
                j = performer.at(side + name)
                turns[:, j] = turn("X", kick + more) @ turns[:, j]
        hips = np.zeros_like(hips) + [0, performer.hip, 0]
        return performer.finish(turns, hips, 15)

    def ride():
        # No recording: a rider's seat, made by hand. The root is the seat of the saddle.
        turns = np.tile(np.eye(3), (1, len(performer.names), 1, 1))
        down = np.array([0, -1.0, 0])
        def limb(name, child, direction):
            own = performer.rest[performer.at(child)] - performer.rest[performer.at(name)]
            turns[0, performer.at(name)] = between(own, np.array(direction, float))
        for side, s in (("Left", 1), ("Right", -1)):
            limb(side + "UpLeg", side + "Leg", [0.50 * s, -0.62, 0.72])
            limb(side + "Leg", side + "Foot", [0.02 * s, -1, -0.16])
            for name in ("Foot", "ToeBase"):
                turns[0, performer.at(side + name)] = turn("Y", 0.25 * s) @ turn("X", -0.12)
            limb(side + "Arm", side + "ForeArm", [0.22 * s, -1, 0.28])
            limb(side + "ForeArm", side + "Hand", [-0.36 * s, -0.12, 1])
            hand = performer.at(side + "Hand")
            turns[0, hand] = turns[0, performer.at(side + "ForeArm")]
            for name in (side[0] + "Thumb", side + "FingerBase", side + "HandFinger1"):
                turns[0, performer.at(name)] = turns[0, hand]
        for name in ("LowerBack", "Spine"):
            turns[0, performer.at(name)] = turn("X", 0.05)
        return performer.finish(turns, np.zeros((1, 3)), 1, False)

    return [still("18_08", 398, 492, 10), still("40_10", 5326, 660, 12, 0.15), still("19_08", 403, 852, 20, 0.15),
            step("07_01", 120, 129, 122), step("16_35", None, 96, 46), jump(), swim(), ride()]


def pack_clips(clips):
    out = struct.pack("<I", len(clips))
    for clip in clips:
        frames = len(clip["turns"])
        out += struct.pack("<IfI", frames, clip["rate"], int(clip["loops"]))
        out += clip["hips"].astype("<f4").tobytes()
        out += np.round(clip["turns"] * 32767).astype("<i2").tobytes()
    return out


def parents_of(bones):
    parents = [-1]
    for name in bones[1:]:
        up = {"RightUpLeg": "Hips", "LeftUpLeg": "Hips", "RThumb": "RightHand", "LThumb": "LeftHand", "LowerBack": "Hips",
              "Spine": "LowerBack", "Spine1": "Spine", "Neck": "Spine1", "Neck1": "Neck", "Head": "Neck1"}.get(name)
        for side in ("Right", "Left"):
            chain = {"Shoulder": "Spine1", "Arm": "RightShoulder", "ForeArm": "RightArm", "Hand": "RightForeArm",
                     "FingerBase": "RightHand", "HandFinger1": "RightFingerBase", "Leg": "RightUpLeg", "Foot": "RightLeg", "ToeBase": "RightFoot"}
            if up is None and name.startswith(side):
                up = chain[name[len(side):]].replace("Right", side)
        parents.append(bones.index(up))
    return parents


def main():
    root, out = Path(sys.argv[1]), Path(sys.argv[2])
    chosen = [i for i, p in enumerate(PEOPLE) if i == RIDER or len(sys.argv) < 4 or p["name"] == sys.argv[3]]
    with ProcessPoolExecutor(min(len(chosen), 6)) as pool:
        made = dict(zip(chosen, pool.map(make, [(root, i) for i in chosen])))
    materials = out / "materials"
    materials.mkdir(parents=True, exist_ok=True)
    (out / "models").mkdir(exist_ok=True)
    parents = parents_of(BONES)
    first = made.pop(RIDER)[3]
    for i, (outfit, _, _, _) in made.items():
        save_layer(materials, f"person{i}", *outfit)
    for sheet in sorted({i // 2 for i in made}):
        color = Image.new("RGBA", (SIZE, SIZE), (90, 70, 55, 255))
        detail = np.zeros((SIZE, SIZE, 3), np.float32) + 0.5
        for i in (sheet * 2, sheet * 2 + 1):
            if i in made:
                color.paste(made[i][1][0], (SIZE // 2 * (i % 2), 0))
                detail[:, SIZE // 2 * (i % 2):][:, :SIZE // 2] = made[i][1][1]
        save_layer(materials, f"heads{sheet}", color, detail)
    data = struct.pack("<III", 0x504C5046, len(BONES), len(made)) + np.array(parents, "<i4").tobytes()
    for _, (_, _, meshes, rest) in sorted(made.items()):
        data += (rest * [-1, 1, -1]).astype("<f4").tobytes() + b"".join(meshes)
    data += pack_clips(movements(root, Performer(BONES, parents, first)))
    (out / "models/people.bin").write_bytes(data)
    print("people.bin", len(data) // 1024, "KB")


if __name__ == "__main__":
    main()
