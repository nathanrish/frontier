"""Makes the player's own body, which changes shape in the game, and everything it can wear.

    python -X utf8 -I tools/pack_player.py <folder with mpfb and packs> assets

Needs Pillow and numpy, and takes about five minutes. The results are committed, so a normal build does
not run this. ADR-032 explains the files.

MakeHuman makes a person by adding up dozens of weighted shapes. All of them together are close to
a few combined changes, so every corner of every piece stores how those few move it. The game then
adds them up for the person the player asks for. Images hold light and shade only: the page puts
the colours in.
"""
import math
import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from dataclasses import replace
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pack_people as people  # noqa: E402
from pack_assets import collapse, linear  # noqa: E402
from pack_people import BONES, CLOTHES, HAIR, SHOES, SYSTEM, noise, paint, srgb  # noqa: E402
from people_body import SCALE, Body  # noqa: E402

SKINNED = 13380  # Vertices of the body itself. After them come helpers.
KINDS = ("african", "asian", "caucasian")
SEXES, AGES = ("female", "male"), ("young", "old")
LEVELS = ("min", "average", "max")
CHANGES = 20   # Combined changes of shape.
FINE = 8       # So many of them are stored in 16 bits, the rest in 8.
IDEAL = 0.5
BODY_LAYER, HEAD_LAYER = 13, 23

# Areas of the two images, in pixels: x, y, width, height. web/player_images.js has the same.
CLOTH = (0, 0, 768, 800)
HAT = (0, 800, 512, 224)
SCARF = (512, 800, 256, 224)
BODY_SKIN = (768, 0, 256, 1024)
FACE = (0, 0, 768, 1024)
HAIR_AREA = (768, 0, 256, 704)
BEARD = (768, 704, 256, 320)

# How far each slider moves the face, in the order of PlayerShape::face in player_body.h.
FEATURES = ("jaw", "chin", "cheeks", "nose_width", "nose_length", "lips", "brow")

TOP, BOTTOM, VEST, SHOE, BRASS = range(5)
MALE_BOOTS, FEMALE_BOOTS = SHOES + "toigo_ankle_boots_male", SHOES + "toigo_ankle_boots_female"
OUTFITS = [
    {"wear": [(CLOTHES + "male_casualsuit03", "split")], "shoes": MALE_BOOTS, "vest": True},
    {"wear": [(CLOTHES + "male_worksuit01", "overalls")], "shoes": MALE_BOOTS},
    {"wear": [(CLOTHES + "male_casualsuit05", "split")], "shoes": MALE_BOOTS},
    {"wear": [(CLOTHES + "male_casualsuit01", "split")], "shoes": SHOES + "culturalibre_male_boots"},
    {"wear": [(CLOTHES + "female_elegantsuit01", "top"), ("packs/skirts01/clothes/toigo_long_full_skirt", BOTTOM)], "shoes": FEMALE_BOOTS},
    {"wear": [(CLOTHES + "female_elegantsuit01", "top"), ("packs/pants01/clothes/toigo_wool_pants", BOTTOM)],
     "shoes": SHOES + "culturalibre_heroine_boots_3"},
    {"wear": [("packs/suits01/clothes/toigo_male_double-breasted_suit", "split")], "shoes": MALE_BOOTS},
    {"wear": [("packs/suits01/clothes/toigo_female_suit_2", "split")], "shoes": FEMALE_BOOTS},
]
HAIRS = ["short01", "short02", "short03", "short04", "afro01", "bob01", "bob02", "braid01", "ponytail01", "long01"]
HATS = ["cattleman", "straw", "fedora"]
BEARDS = ["moustache", "short", "full"]
BROWS = ["eyebrow009", "eyebrow003", "eyebrow008"]
EYES = ["brown", "brownlight", "green", "grey", "blue", "bluegreen"]
SKINS = [(kind, age, sex) for kind in ("african", "asian", "caucasian") for age in ("young", "middleage", "old") for sex in SEXES]


# --- Shape ----------------------------------------------------------------------------------------

def corners_of_shape():
    """Names of all weighted shapes. player_body.cpp works out the weights in the same order."""
    names = [(k, s, a) for k in KINDS for s in SEXES for a in AGES]
    names += [(s, a, m, w) for s in SEXES for a in AGES for m in LEVELS for w in LEVELS]
    names += [(s, a, end) for s in SEXES for a in AGES for end in ("minheight", "maxheight")]
    return names


def shift_of(body, name):
    if name[0] in KINDS:
        return body.target("-".join(name))
    if len(name) == 3:
        sex, age, end = name
        return body.target(f"height/{sex}-{age}-averagemuscle-averageweight-{end}")
    sex, age, muscle, weight = name
    build = f"{sex}-{age}-{muscle}muscle-{weight}weight"
    return body.target("universal-" + build) + body.target(f"proportions/{build}-idealproportions") * IDEAL


def weights_of(sex, age, race, muscle, weight, height):
    """Sex is 0 for a woman and 1 for a man. The rest is as in Body.shape."""
    sexes, ages = (1 - sex, sex), (1 - age, age)
    level = lambda v: (max(-v, 0), 1 - abs(v), max(v, 0))
    out = [race.get(k, 0) * s * a for k in KINDS for s in sexes for a in ages]
    out += [s * a * m * w for s in sexes for a in ages for m in level(muscle) for w in level(weight)]
    out += [s * a * h for s in sexes for a in ages for h in (max(-height, 0), max(height, 0))]
    return np.array(out)


MIDDLE = weights_of(0.5, 0.25, {k: 1 / 3 for k in KINDS}, 0, 0, 0)


def feature_moves(body):
    """How the sliders for the face move the vertices, for a full slider."""
    head = body.joint("Head")
    p = body.points - head
    x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
    side = np.sign(p[:, 0])
    bell = lambda v, middle, width: np.exp(-((v - middle) / width) ** 2)
    ahead = lambda start, width: np.clip((z - start) / width, 0, 1)
    out = np.zeros((len(FEATURES), len(p), 3))
    jaw = bell(x, 0.55, 0.30) * bell(y, -0.45, 0.32) * np.clip((z + 0.1) / 0.4, 0, 1)
    out[0, :, 0] = side * jaw * 0.085
    chin = bell(x, 0, 0.30) * bell(y, -0.80, 0.24) * ahead(0.4, 0.4)
    out[1, :, 1], out[1, :, 2] = -0.075 * chin, 0.06 * chin
    cheek = bell(x, 0.50, 0.20) * bell(y, 0.08, 0.20) * ahead(0.35, 0.4)
    out[2, :, 0], out[2, :, 2] = side * cheek * 0.055, cheek * 0.045
    nose = ahead(0.95, 0.15) * (1 - np.clip((x - 0.17) / 0.12, 0, 1))
    out[3, :, 0] = side * np.tanh(x / 0.07) * nose * bell(y, -0.02, 0.14) * 0.045
    tip = nose * bell(y, 0.02, 0.17)
    out[4, :, 1], out[4, :, 2] = -0.045 * tip, 0.075 * tip
    lips = bell(x, 0, 0.24) * bell(y, -0.36, 0.13) * ahead(0.8, 0.15)
    out[5, :, 2], out[5, :, 1] = 0.05 * lips, lips * np.clip((y + 0.36) / 0.09, -1, 1) * 0.030
    brow = bell(y, 0.56, 0.12) * ahead(0.75, 0.2) * (1 - np.clip((x - 0.5) / 0.2, 0, 1))
    out[6, :, 2] = 0.06 * brow
    out[:, body.weights[:, BONES.index("Head")] < 0.3] = 0
    return out


class Shapes:
    """The body in the middle of everything, and the combined changes from there."""

    def __init__(self, root):
        self.root = root
        body = Body(root / "mpfb", BONES)
        targets = np.stack([shift_of(body, name) for name in corners_of_shape()])
        self.middle = body.base + np.tensordot(MIDDLE, targets, 1)
        own = targets.reshape(len(targets), -1)
        values, vectors = np.linalg.eigh(own @ own.T)
        pick = np.argsort(-values)[:CHANGES]
        self.mix = vectors[:, pick]                                # shape x change
        self.changes = (self.mix.T @ own).reshape(CHANGES, -1, 3)  # change x vertex x 3
        body.points = self.middle
        self.changes = np.concatenate([self.changes, feature_moves(body)])
        self.sole = np.argsort(self.middle[:SKINNED, 1])[:24]
        self.ground = self.middle[self.sole, 1].mean() - 0.12

    def body(self, change=None):
        body = Body(self.root / "mpfb", BONES)
        body.points = self.middle if change is None else self.middle + self.changes[change]
        return body

    def at(self, person):
        """The body for a real person, through the combined changes."""
        body = Body(self.root / "mpfb", BONES)
        amount = np.concatenate([(weights_of(*person) - MIDDLE) @ self.mix, np.zeros(len(FEATURES))])
        body.points = self.middle + np.tensordot(amount, self.changes, 1)
        return body


def follow(shapes, make, reference):
    """How the points of something fitted to the body move with each change."""
    return np.stack([make(shapes.body(i)) - reference for i in range(len(shapes.changes))], 1)


# --- Images of light and shade ---------------------------------------------------------------------

def light_of(image, contrast):
    """What is left of an image without its colour: 1 is its usual brightness."""
    pixels = np.asarray(image.convert("RGBA"), np.float32)
    light = linear(pixels[..., :3]).mean(2)
    solid = pixels[..., 3] > 128
    level = np.median(light[solid & (light > 0.004)]) if (solid & (light > 0.004)).any() else 0.5
    return np.clip(light / level, 0.12, 2.6) ** contrast, pixels[..., 3]


def shaded(light, second, alpha=None):
    """Red holds the light, green how much of the second colour there is."""
    red = np.sqrt(np.clip(light / 2.6, 0, 1)) * 255
    alpha = np.full(light.shape, 255.0) if alpha is None else alpha
    return Image.fromarray(np.dstack([red, second * 255, red * 0, alpha]).round().astype(np.uint8), "RGBA")


def dusty(part, light, alpha, ground, seed):
    """As weather() in pack_people.py, with the dust as the second colour."""
    size = len(light)
    places, mask = paint(512, part.uvs, part.triangles, part.points)
    height = np.where(mask, places[..., 1] - ground, 9.0)
    grain = noise(512, 24, seed) * 0.6 + noise(512, 90, seed + 1) * 0.4
    dust = np.clip(1.15 - height / 3.6 + (grain - 0.5) * 0.9, 0, 1) * 0.44
    up = lambda a: np.asarray(Image.fromarray(a.astype(np.float32)).resize((size, size), Image.BICUBIC))
    return shaded(light * up(0.84 + 0.32 * grain), np.clip(up(dust), 0, 1), alpha)


def region(part, number):
    part.regions = np.full((8, 8), number, np.uint8)
    return part


# --- Pieces ----------------------------------------------------------------------------------------

def fitted(shapes, folder, hidden=None):
    """Something of MakeHuman's that is fitted to the body, with its images and movement."""
    part = people.dress(shapes.root, folder, shapes.body(), hidden)
    # Bodies come and go here, and each needs only the points of the piece.
    part.moves = follow(shapes, lambda b: b.wear(shapes.root / folder).points, part.points)
    return part


def tuck(shirt, below):
    """Puts a shirt into what is worn below it: the hem lies closer to the body, and what nobody sees goes."""
    edge = np.percentile(below.points[:, 1], 99.5)
    below.smooth()
    shirt.smooth()
    band = np.clip((below.points[:, 1] - edge + 0.9) / 0.5, 0, 1)[:, None]
    below.points = below.points + below.normals * [1, 0, 1] * band * 0.07
    deep = np.clip((edge + 0.25 - shirt.points[:, 1]) / 0.4, 0, 1)[:, None]
    shirt.points = shirt.points - shirt.normals * [1, 0, 1] * deep * 0.16
    seen = shirt.points[:, 1] > edge - 0.55
    return shirt.keep(shirt.triangles[seen[shirt.triangles].any(1)])


def outfit(shapes, number):
    spec = OUTFITS[number]
    body = shapes.body()
    hidden = np.zeros(len(body.base), bool)
    waist = body.joint("Hips")[1] + 0.3
    parts, blouse = [], None
    for folder, use in spec["wear"]:
        part = fitted(shapes, folder, hidden)
        if isinstance(use, int):
            light, alpha = light_of(part.image, 0.12 if "skirt" in folder else 0.7)
            part.image = dusty(part, light, alpha, shapes.ground, 50)
            parts[0] = (region(tuck(blouse, part), TOP), *parts[0][1:])
            parts.append((region(replace(part, name="cloth"), use), 1.0, 2600))
            continue
        top, bottom = people.split(part, lambda middle: middle[1] > waist)
        if use == "overalls":  # They reach up to the chest: tell them from the shirt by colour.
            tone = np.asarray(part.image.convert("RGB"), np.float32)
            at = np.clip((part.uvs * len(tone)).astype(int), 0, len(tone) - 1)
            blue = tone[at[:, 1], at[:, 0]]
            is_blue = blue[:, 2] > blue[:, 0] + 25
            island = people.components(len(part.points), part.triangles)
            share = np.array([is_blue[island == i].mean() for i in island])
            pick = share[part.triangles[:, 0]] < 0.4
            top, bottom = part.keep(part.triangles[pick]), part.keep(part.triangles[~pick])
        suit = "suits01" in folder
        light, alpha = light_of(top.image, 0.7 if suit else 0.3)
        plain = replace(top, name="top")
        blouse = plain if use == "top" else blouse
        if "vest" in spec:
            vest = people.waistcoat(replace(top), body, (0.3, 0.3, 0.3))
            pixels = np.asarray(vest.image, np.float32)
            colour = linear(pixels[..., :3])
            brass = colour[..., 0] > colour[..., 2] * 1.6
            vest.image = shaded(np.where(brass, 1.0, colour.mean(2) / 0.3), brass * 0.0, pixels[..., 3])
            vest.regions = np.where(brass, BRASS, VEST).astype(np.uint8)
            parts.append((vest, 1.0, 1200))
        plain.image = dusty(plain, light, alpha, shapes.ground, 51)
        parts.append((region(plain, TOP), 1.0, 2500))
        if use in ("split", "overalls") and len(bottom.triangles):
            light, alpha = light_of(bottom.image, 0.7 if suit else 0.6)
            bottom = replace(bottom, name="bottom")
            bottom.image = dusty(bottom, light, alpha, shapes.ground, 52)
            parts.append((region(bottom, BOTTOM), 0.9, 1500))
    shoes = fitted(shapes, spec["shoes"], hidden)
    light, alpha = light_of(shoes.image, 0.8)
    shoes = replace(shoes, name="shoes")
    shoes.image = dusty(shoes, light, alpha, shapes.ground, 53)
    parts.append((region(shoes, SHOE), 0.7, 900))
    return parts, hidden


def skin_of(shapes, hidden=None):
    """The visible skin, in two parts: head, and the rest."""
    body = shapes.body()
    teeth = lambda middles, uvs: ~((uvs[:, 0] < 0.45) & (uvs[:, 1] > 0.34) & (uvs[:, 1] < 0.47) & (uvs[:, 0] < 0.17) | (uvs[:, 1] > 0.63) & (uvs[:, 1] < 0.83) & (uvs[:, 0] > 0.25) & (uvs[:, 0] < 0.46) | (uvs[:, 0] > 0.74) & (uvs[:, 1] > 0.85))
    skin = body.skin(None, np.zeros(len(body.base), bool), teeth)
    skin.moves = shapes.changes[:, skin.source].transpose(1, 0, 2)
    skin.smooth()
    head = skin.joints[:, [BONES.index("Head"), BONES.index("Neck1")]].sum(1) > 0.5
    on_head = head[skin.triangles].all(1)
    rest = skin.triangles[~on_head]
    if hidden is not None:
        rest = rest[~hidden[skin.source[rest]].any(1)]
    return skin.keep(skin.triangles[on_head]), skin.keep(rest)


def hat(shapes, style):
    if style == "fedora":
        part = fitted(shapes, CLOTHES + "fedora01")
        light, alpha = light_of(part.image, 0.5)
        part.image = shaded(light, light * 0, alpha)
    else:
        make = lambda body: people.hat(body, (0.35, 0.35, 0.35), style)[0]
        part = make(shapes.body())
        part.moves = follow(shapes, lambda b: make(b).points, part.points)
        light = linear(np.asarray(part.image, np.float32)[..., :3]).mean(2) / 0.35
        part.image = shaded(light, light * 0)
    return replace(part, name="hat", flags=(0, 0))


def scarf(shapes):
    make = lambda body: people.scarf(body, (0.3, 0.3, 0.3))
    part = make(shapes.body())
    part.moves = follow(shapes, lambda b: make(b).points, part.points)
    y, x = np.mgrid[0:256, 0:256]
    spots = ((x % 22 - 11) ** 2 + (y % 26 - 13) ** 2 < 11).astype(float)
    part.image = shaded(0.75 + 0.5 * noise(256, 40, 5), spots)
    return part


def hair(shapes, name):
    """The hair, and as one more change of shape how it lies under a hat."""
    part = fitted(shapes, HAIR + name)
    light, alpha = light_of(part.image, 0.75)
    part.image = shaded(light, light * 0, alpha)
    body = shapes.body()
    crown = people.hat(body, (0.3, 0.3, 0.3), "cattleman")[1]
    skull = body.joint("Head")
    own = body.points[:SKINNED]
    ring = own[(np.abs(own[:, 1] - crown) < 0.12) & (np.abs(own[:, 0]) < 1.2)]
    wide, middle = np.abs(ring[:, 0]).max(), (ring[:, 2].max() + ring[:, 2].min()) / 2
    deep = (ring[:, 2].max() - ring[:, 2].min()) / 2
    lift = np.clip((part.points[:, 1] - crown + 0.45) / 0.45, 0, 1)[:, None]
    flat = part.points[:, [0, 2]] - [0, middle]
    far = np.linalg.norm(flat / [wide, deep], axis=1, keepdims=True)
    squeezed = flat * np.minimum(1, 1.02 / np.maximum(far, 1e-6))
    under = part.points.copy()
    under[:, [0, 2]] = [0, middle] + flat * (1 - lift) + squeezed * lift
    under[:, 1] = np.minimum(under[:, 1], crown + 0.15)
    part.moves = np.concatenate([part.moves, (under - part.points)[:, None]], 1)
    part.above = part.points[:, 1] >= crown  # No longer needed once a hat covers it.
    return replace(part, name="hair"), part.above


def beard(shapes, face, style):
    body = shapes.body()
    length = {"moustache": 0.03, "short": 0.09, "full": 0.24}[style]
    part = people.grow_beard(replace(face), body, (0.3, 0.3, 0.3), length)
    if style == "moustache":
        spot = part.points - body.joint("Head")
        lip = (spot[:, 1] > -0.36) & (spot[:, 1] < -0.02) & (np.abs(spot[:, 0]) < 0.25)
        part = part.keep(part.triangles[lip[part.triangles].any(1)])
    pixels = np.asarray(part.image, np.float32)
    light = linear(pixels[..., :3]).mean(2) / 0.3
    part.image = shaded(light, light * 0, pixels[..., 3])
    return replace(part, name="beard")


# --- Images ----------------------------------------------------------------------------------------

def lay_out(parts, area):
    """Puts the images of parts into an area. Returns light, detail, and which colour goes where."""
    x, y, width, height = area
    for part, _, _ in parts:
        part.smooth()
    keep = [(p, p.uvs.copy()) for p, _, _ in parts]
    color, detail = people.atlas(parts, width, height, 0)
    out = np.zeros((height, width), np.uint8)
    for part, old in keep:  # The regions follow the corners of the parts to their new places.
        spots = part.uvs * people.SIZE
        old_uv, mask = paint_wide(width, height, spots, part.triangles, old)
        source = getattr(part, "regions", None)
        if source is not None:
            at = np.clip((old_uv * len(source)).astype(int), 0, len(source) - 1)
            grown = np.where(mask, source[at[..., 1], at[..., 0]] + 1, 0).astype(np.uint8)
            for _ in range(6):  # Into the margin.
                near = np.max([np.roll(grown, 1, 0), np.roll(grown, -1, 0), np.roll(grown, 1, 1), np.roll(grown, -1, 1)], 0)
                grown = np.where(grown > 0, grown, near)
            out = np.where(out > 0, out, grown)
        part.uvs = part.uvs + np.array([x, y]) / people.SIZE
    return color, detail, np.maximum(out, 1) - 1


def paint_wide(width, height, spots, triangles, values):
    size = max(width, height)
    out, mask = paint(size, spots / size, triangles, values)
    return out[:height, :width], mask[:height, :width]


def save_images(folder, name, color, detail, regions=None, cutout=True):
    solid = np.asarray(color)
    Image.fromarray(solid[..., :3]).save(folder / f"{name}-shade.jpg", quality=90, subsampling=0, optimize=True)
    if cutout or regions is not None:
        zero = np.zeros(solid.shape[:2], np.uint8)
        marks = np.dstack([solid[..., 3], zero if regions is None else regions * 50, zero])
        Image.fromarray(marks).save(folder / f"{name}-marks.png", optimize=True)
    save_detail(folder, name, detail)


def save_detail(folder, name, detail):
    small = Image.fromarray((np.clip(detail, 0, 1) * 255).round().astype(np.uint8))
    small.resize((small.width // 2, small.height // 2), Image.BOX).save(
        folder / f"{name}-detail.jpg", quality=88, subsampling=0, optimize=True)


# --- Files -----------------------------------------------------------------------------------------

def pack_piece(shapes, parts, layer, last=None):
    """Corners, how the changes of shape move them, and triangles. Triangles that a hat hides come last."""
    store = {k: [] for k in ("points", "normals", "uvs", "joints", "marks", "moves", "weld")}
    first, hidden, base, welds = [], [], 0, 0
    for part, target in parts:
        kept = part
        if len(part.triangles) > target:
            kept = part.keep(collapse(part.points, part.triangles, target))
        store["points"].append(kept.points)
        store["normals"].append(kept.normals)
        store["uvs"].append(kept.uvs)
        store["joints"].append(kept.joints)
        store["moves"].append(kept.moves)
        store["marks"].append(np.tile([layer, *(round(f * 255) for f in part.flags), 0], (len(kept.points), 1)))
        _, weld = np.unique(kept.source, return_inverse=True)
        store["weld"].append(weld.reshape(-1) + welds)
        welds += weld.max() + 1
        gone = np.zeros(len(kept.triangles), bool) if last is None else last(kept)
        first.append(kept.triangles[~gone] + base)
        hidden.append(kept.triangles[gone] + base)
        base += len(kept.points)
    mesh = {k: np.concatenate(v) for k, v in store.items()}
    order = np.concatenate(first + hidden)
    bare = sum(len(t) for t in first) * 3
    mesh["triangles"] = order
    body = people.pack_mesh(mesh, shapes.ground)
    moves = moved(shapes, mesh["moves"])
    data = struct.pack("<IIII", 0x504C5946, base, bare, moves.shape[1]) + body
    data += mesh["weld"].astype("<u2").tobytes() + b"\0" * (base * 2 % 4)
    for i in range(moves.shape[1]):
        fine = i < FINE
        peak = 32767 if fine else 127
        step = max(np.abs(moves[:, i]).max() / peak, 1e-9)
        data += struct.pack("<If", 2 if fine else 1, step)
        column = np.round(moves[:, i] / step).astype("<i2" if fine else "i1").tobytes()
        data += column + b"\0" * (-len(column) % 4)
    print(f"  {len(order)} triangles, {base} corners, {len(data) // 1024} KB")
    return data


def moved(shapes, moves):
    """In metres, facing -Z, with the soles staying on the ground."""
    down = np.zeros(moves.shape[1])
    down[:len(shapes.changes)] = shapes.changes[:, shapes.sole, 1].mean(1)
    return (moves - down[None, :, None] * [0, 1, 0]) * SCALE * [-1, 1, -1]


def pack_shape(shapes, parents):
    """Everything about the body that is not tied to a piece: weights, and the skeleton."""
    body = shapes.body()
    rest = np.array([body.joint(b) for b in BONES])
    joints = np.stack([[shapes.body(i).joint(b) for b in BONES] for i in range(len(shapes.changes))], 1) - rest[:, None]
    data = struct.pack("<IIIII", 0x534C5946, len(BONES), len(shapes.mix), CHANGES, len(FEATURES))
    data += np.array(parents, "<i4").tobytes()
    data += shapes.mix.astype("<f4").tobytes() + (MIDDLE @ shapes.mix).astype("<f4").tobytes()
    data += ((rest - [0, shapes.ground, 0]) * SCALE * [-1, 1, -1]).astype("<f4").tobytes()
    return data + moved(shapes, joints).astype("<f4").tobytes()


# --- Skin ------------------------------------------------------------------------------------------

def head_parts(shapes):
    """Face, eyes and lashes, with the places of their images."""
    face, _ = skin_of(shapes)
    eyes = fitted_eyes(shapes, "eyes/low-poly")
    lashes = fitted_eyes(shapes, "eyelashes/eyelashes01")
    return face, eyes, lashes


def fitted_eyes(shapes, folder):
    part = shapes.body().wear(shapes.root / SYSTEM / folder)
    part.moves = follow(shapes, lambda b: b.wear(shapes.root / SYSTEM / folder).points, part.points)
    return part


def cover_all(shapes):
    """Body skin that at least one outfit shows. It has one place in the image for all of them."""
    shown = None
    for spec in OUTFITS:
        body, hidden = shapes.body(), np.zeros(SKINNED + 10000, bool)
        hidden = np.zeros(len(body.base), bool)
        for folder, _ in spec["wear"]:
            body.wear(shapes.root / folder, hidden)
        body.wear(shapes.root / spec["shoes"], hidden)
        shown = ~hidden if shown is None else shown | ~hidden
    return ~shown


def skin_photo(root, kind, age, sex):
    """A photographed skin without its average colour, so that the page can give it any tone."""
    folder = root / SYSTEM / "skins" / f"{age}_{kind}_{sex}"
    pixels = linear(np.asarray(Image.open(next(folder.glob("*.png"))).convert("RGB"), np.float32))
    return pixels


def skins(shapes, folder, face, eyes, lashes, rest):
    """Images for all skins, and what goes on top of them: brows, stubble, eyes."""
    white = Image.new("RGBA", (64, 64), (255, 255, 255, 255))
    face.image = white
    eyes_name, lash_name = "eyes", "lashes"
    eye_image = Image.open(shapes.root / SYSTEM / "eyes/materials/brown_eye.png").convert("RGBA")
    lash_image = Image.open(shapes.root / SYSTEM / "eyelashes/eyelashes01/eyelashes01.png").convert("RGBA")
    eyes = replace(eyes, name=eyes_name, image=eye_image, flags=(0, 0.5))
    lashes = replace(lashes, name=lash_name, image=lash_image)
    rest.image = white
    raw_face, raw_rest = face.uvs.copy(), rest.uvs.copy()
    heads = [(face, 1.7, 0), (eyes, 3.0, 0), (lashes, 2.0, 0)]
    places = {id(face): raw_face, id(eyes): eyes.uvs.copy(), id(lashes): lashes.uvs.copy()}
    region(face, 0), region(eyes, 1), region(lashes, 2)
    color, _, marks = lay_out(heads, FACE)
    hands = [(rest, 1.0, 0)]
    lay_out(hands, BODY_SKIN)

    def spread(part, uvs, area, image):
        """Copies an image by the texture coordinates to where the part now is."""
        x, y, width, height = area
        old, mask = paint_wide(width, height, part.uvs * people.SIZE - [x, y], part.triangles, uvs)
        size = image.shape[0]
        at = np.clip(old * size - 0.5, 0, size - 1.001)
        low = at.astype(int)
        part_of = at - low
        mix = 0
        for dy in (0, 1):
            for dx in (0, 1):
                share = np.abs(1 - dx - part_of[..., :1]) * np.abs(1 - dy - part_of[..., 1:])
                mix = mix + image[low[..., 1] + dy, low[..., 0] + dx] * share
        return filled(mix, mask)

    lid = np.asarray(lash_image, np.float32)[..., 3:] / 255
    alpha = spread(lashes, places[id(lashes)], FACE, lid)[0][..., 0]
    is_lash = marks == 2
    out = np.dstack([np.where(is_lash, alpha * 255, 255), marks * 50, marks * 0]).round().astype(np.uint8)
    Image.fromarray(out).save(folder / "face-marks.png", optimize=True)

    # Eyes: one small image for each colour, all for the same place.
    ys, xs = np.nonzero(marks == 1)
    box = (xs.min(), ys.min(), xs.max() + 1, ys.max() + 1)
    strip = Image.new("RGB", ((box[2] - box[0]) * len(EYES), box[3] - box[1]))
    for i, name in enumerate(EYES):
        image = linear(np.asarray(Image.open(shapes.root / SYSTEM / f"eyes/materials/{name}_eye.png").convert("RGB"), np.float32)) * 0.62
        tile = srgb(spread(eyes, places[id(eyes)], FACE, image)[0])[box[1]:box[3], box[0]:box[2]]
        strip.paste(Image.fromarray((tile * 255).round().astype(np.uint8)), (i * (box[2] - box[0]), 0))
    strip.save(folder / "eyes.jpg", quality=92, subsampling=0)
    print("  eyes at", tuple(int(v) for v in box))

    body = shapes.body()
    first_uv = np.zeros((len(body.points), 2))
    first_uv[body.faces[:, :, 0].ravel()] = body.uvs[body.faces[:, :, 1].ravel()]
    covers = []
    for name in BROWS:
        here = shapes.root / SYSTEM / "eyebrows" / name
        brow = body.wear(here)
        ink = np.asarray(Image.open(next(here.glob("*.png"))).convert("RGBA"), np.float32)[..., 3:] / 255
        spots = np.einsum("vk,vkd->vd", brow.share, first_uv[brow.on])
        around, mask = paint(2048, spots, brow.triangles, brow.uvs)
        at = np.clip((around * len(ink)).astype(int), 0, len(ink) - 1)
        covers.append(np.where(mask, ink[at[..., 1], at[..., 0], 0], 0)[..., None])
    laid = [spread(face, raw_face, FACE, c.astype(np.float32))[0][..., 0] * (marks == 0) for c in covers]
    Image.fromarray((np.dstack(laid) * 255).round().astype(np.uint8)).save(folder / "brows.png", optimize=True)

    # Stubble, and hair cut close to the scalp.
    spot = paint_wide(FACE[2], FACE[3], face.uvs * people.SIZE, face.triangles, face.points - body.joint("Head"))
    x, y, z = np.abs(spot[0][..., 0]), spot[0][..., 1], spot[0][..., 2]
    grain = np.asarray(Image.fromarray(noise(1024, 500, 3)))[:FACE[3], :FACE[2]]
    low = np.clip((0.02 + 1.1 * np.clip(x - 0.42, 0, 0.4) - y) / 0.14, 0, 1) * np.clip((y + 1.1) / 0.3, 0, 1)
    lips = np.exp(-((x / 0.27) ** 4 + ((y + 0.34) / 0.10) ** 4))
    stubble = low * np.clip((z - 0.05) / 0.35, 0, 1) * (1 - lips) * (0.45 + 0.8 * grain)
    line = 0.95 - 0.75 * np.clip((0.75 - z) / 0.5, 0, 1) - 0.55 * np.clip((0.0 - z) / 0.5, 0, 1)
    scalp = np.clip((y - line) / 0.10, 0, 1) * (0.62 + 0.5 * grain)
    ruddy = np.clip(z / 1.2, 0, 1) * np.exp(-((y - 0.10) / 0.28) ** 2) * (0.6 + 0.6 * np.asarray(noise(1024, 60, 9))[:FACE[3], :FACE[2]])
    out = np.dstack([stubble, scalp, ruddy]) * (spot[1] & (marks == 0))[..., None]
    Image.fromarray((np.clip(out, 0, 1) * 255).round().astype(np.uint8)).save(folder / "face-hair.jpg", quality=85, subsampling=0)

    for number, (kind, age, sex) in enumerate(SKINS):
        photo = skin_photo(shapes.root, kind, age, sex)
        a, mask = spread(face, raw_face, FACE, photo)
        b, _ = spread(rest, raw_rest, BODY_SKIN, photo)
        cheek = mask & (marks == 0) & (z > 0.4) & (y > -0.7) & (y < 1.0)
        usual = np.median(a[cheek], 0)
        both = np.concatenate([np.where(np.isin(marks, (1, 2))[..., None], usual, a), b], 1) / usual
        Image.fromarray((srgb(both * 0.4) * 255).round().astype(np.uint8)).save(folder / f"skin{number}-shade.jpg", quality=88, optimize=True)
        light = srgb(both * usual).mean(2)
        gy, gx = np.gradient(light)
        strength = 1.1
        detail = np.dstack([0.5 - gx * strength, 0.5 + gy * strength, np.clip(0.50 + (0.5 - light) * 0.12, 0.05, 1)])
        plain = np.concatenate([marks, np.zeros((FACE[3], BODY_SKIN[2]), marks.dtype)], 1)
        detail[plain == 1] = [0.5, 0.5, 0.08]
        detail[plain == 2] = [0.5, 0.5, 0.92]
        save_detail(folder, f"skin{number}", detail)
    return face, eyes, lashes, rest


def filled(values, mask):
    """Lets the colours at the edge of what is painted run on into the empty places."""
    have = mask.astype(np.float32)[..., None]
    out, level = values * have, have.copy()
    for step in (2, 4, 8, 16, 32, 64):
        h, w = mask.shape
        small = lambda a: np.asarray(Image.fromarray(a.astype(np.float32)).resize((max(w // step, 1), max(h // step, 1)), Image.BOX).resize((w, h), Image.BILINEAR))
        near = np.dstack([small(c) for c in np.moveaxis(values * have, 2, 0)])
        amount = small(have[..., 0])[..., None]
        empty = (level[..., 0] < 0.5) & (amount[..., 0] > 0.02)
        out[empty] = (near / np.maximum(amount, 1e-6))[empty]
        level[empty] = 1
    return out, mask


# --- All of it -------------------------------------------------------------------------------------

def make_outfit(task):
    shapes, folder, number, rest_uvs = task
    parts, hidden = outfit(shapes, number)
    color, detail, regions = lay_out(parts, CLOTH)
    save_images(folder, f"outfit{number}", color, detail, regions)
    _, rest = skin_of(shapes, hidden)
    key = {(int(s), *u): t for s, u, t in rest_uvs}
    rest.uvs = np.array([key[(int(s), *np.round(u, 6))] for s, u in zip(rest.source, rest.uvs)])
    data = pack_piece(shapes, [(p, t) for p, _, t in parts] + [(rest, 1300)], BODY_LAYER)
    (folder / f"outfit{number}.bin").write_bytes(data)


def make_hair(task):
    shapes, folder, number = task
    part, _ = hair(shapes, HAIRS[number])
    part.dye = part.points[:, 1].copy()
    crown = people.hat(shapes.body(), (0.3, 0.3, 0.3), "cattleman")[1]
    color, detail, _ = lay_out([(part, 1.0, 0)], HAIR_AREA)
    save_images(folder, f"hair{number}", color, detail)
    covered = lambda kept: (kept.points[kept.triangles][:, :, 1] >= crown).all(1)
    (folder / f"hair{number}.bin").write_bytes(pack_piece(shapes, [(part, 2400)], HEAD_LAYER, covered))


def make_small(task):
    shapes, folder, what, number = task
    if what == "hat":
        part, area, target, layer = hat(shapes, HATS[number]), HAT, 900, BODY_LAYER
    elif what == "scarf":
        part, area, target, layer = scarf(shapes), SCARF, 420, BODY_LAYER
    else:
        face, _ = skin_of(shapes)
        part, area, target, layer = beard(shapes, face, BEARDS[number]), BEARD, 2400, HEAD_LAYER
    color, detail, _ = lay_out([(part, 1.0, 0)], area)
    save_images(folder, f"{what}{number}", color, detail, cutout=what == "beard")
    (folder / f"{what}{number}.bin").write_bytes(pack_piece(shapes, [(part, target)], layer))


def main():
    root, folder = Path(sys.argv[1]), Path(sys.argv[2]) / "player"
    folder.mkdir(parents=True, exist_ok=True)
    shapes = Shapes(root)
    for name, person in (("rider", (1, 0.22, {"caucasian": 1.0}, 0.35, -0.1, 0.10)),
                         ("old and heavy", (0, 0.9, {"african": 0.7, "asian": 0.3}, -0.6, 0.9, -0.5))):
        exact = shapes.body()
        exact.points = exact.base + sum(w * shift_of(exact, n) for w, n in zip(weights_of(*person), corners_of_shape()) if w)
        off = np.linalg.norm(exact.points - shapes.at(person).points, axis=1)[:SKINNED] * 100
        print(f"{name}: {off.mean():.2f} mm off on average, {off.max():.2f} mm at most")
    (folder / "shape.bin").write_bytes(pack_shape(shapes, people.parents_of(BONES)))

    face, eyes, lashes = head_parts(shapes)
    _, rest = skin_of(shapes, cover_all(shapes))
    before = rest.uvs.copy()
    face, eyes, lashes, rest = skins(shapes, folder, face, eyes, lashes, rest)
    (folder / "face.bin").write_bytes(pack_piece(
        shapes, [(replace(face, name="skin", flags=(0, 1)), 4200), (eyes, 999), (lashes, 200)], HEAD_LAYER))
    table = [(int(s), tuple(np.round(u, 6)), t) for s, u, t in zip(rest.source, before, rest.uvs)]
    jobs = [(make_outfit, (shapes, folder, i, table)) for i in range(len(OUTFITS))]
    jobs += [(make_hair, (shapes, folder, i)) for i in range(len(HAIRS))]
    jobs += [(make_small, (shapes, folder, "hat", i)) for i in range(len(HATS))]
    jobs += [(make_small, (shapes, folder, "scarf", 0))]
    jobs += [(make_small, (shapes, folder, "beard", i)) for i in range(len(BEARDS))]
    if len(sys.argv) > 3:  # Only some of the files, for trying things out.
        names = lambda f, t: f"{t[2]}{t[3]}" if f is make_small else f"{f.__name__[5:]}{t[2]}"
        jobs = [(f, t) for f, t in jobs if names(f, t) in sys.argv[3:]]
    with ProcessPoolExecutor(6) as pool:
        for job in [pool.submit(f, t) for f, t in jobs]:
            job.result()
    print(sum(f.stat().st_size for f in folder.iterdir()) // 1024, "KB in all")


if __name__ == "__main__":
    main()
