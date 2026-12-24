"""Turns motion capture recordings into short clips for the bodies made by pack_people.py."""
from pathlib import Path

import numpy as np

LIMBS = {"LeftArm": "LeftForeArm", "LeftForeArm": "LeftHand", "LeftHand": "LeftFingerBase",
         "RightArm": "RightForeArm", "RightForeArm": "RightHand", "RightHand": "RightFingerBase",
         "LeftUpLeg": "LeftLeg", "LeftLeg": "LeftFoot", "RightUpLeg": "RightLeg", "RightLeg": "RightFoot"}
METRES = 0.0254 / 0.45  # The recordings use inches divided by 0.45.


def turn(axis, angle):
    """Rotation matrices around a coordinate axis."""
    angle = np.asarray(angle, float)
    i = "XYZ".index(axis)
    j, k = (i + 1) % 3, (i + 2) % 3
    m = np.zeros(angle.shape + (3, 3))
    m[..., i, i] = 1
    m[..., j, j] = m[..., k, k] = np.cos(angle)
    m[..., k, j] = np.sin(angle)
    m[..., j, k] = -np.sin(angle)
    return m


def between(a, b):
    """The smallest rotation that takes direction a to direction b."""
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    v, c = np.cross(a, b), np.dot(a, b)
    k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + k + k @ k / (1 + c)


def quaternion(m):
    """x, y, z, w with positive w."""
    m = np.asarray(m)
    w = np.sqrt(np.maximum(0, 1 + m[..., 0, 0] + m[..., 1, 1] + m[..., 2, 2])) / 2
    x = np.sqrt(np.maximum(0, 1 + m[..., 0, 0] - m[..., 1, 1] - m[..., 2, 2])) / 2
    y = np.sqrt(np.maximum(0, 1 - m[..., 0, 0] + m[..., 1, 1] - m[..., 2, 2])) / 2
    z = np.sqrt(np.maximum(0, 1 - m[..., 0, 0] - m[..., 1, 1] + m[..., 2, 2])) / 2
    x = np.copysign(x, m[..., 2, 1] - m[..., 1, 2])
    y = np.copysign(y, m[..., 0, 2] - m[..., 2, 0])
    z = np.copysign(z, m[..., 1, 0] - m[..., 0, 1])
    q = np.stack([x, y, z, w], -1)
    return q / np.linalg.norm(q, axis=-1, keepdims=True)


class Recording:
    """A BVH file as world rotations and positions, frame by joint."""

    def __init__(self, path):
        head, motion = Path(path).read_text().split("MOTION")
        self.names, parents, offsets, channels, stack, end = [], [], [], [], [], False
        for line in head.splitlines():
            t = line.split()
            if not t:
                continue
            if t[0] in ("ROOT", "JOINT"):
                self.names.append(t[1])
                parents.append(stack[-1] if stack else -1)
            elif t[0] == "End":
                end = True
            elif t[0] == "{":
                stack.append(len(self.names) - 1)
            elif t[0] == "}":
                stack.pop()
                end = False
            elif t[0] == "OFFSET" and not end:
                offsets.append([float(x) * METRES for x in t[1:]])
            elif t[0] == "CHANNELS":
                channels.append(t[2:])
        lines = motion.strip().splitlines()
        self.seconds = float(lines[1].split()[-1])
        data = np.array([[float(x) for x in line.split()] for line in lines[2:] if line.strip()])
        self.offsets = np.array(offsets)
        turns, places, column = [], [], 0
        for i, own in enumerate(channels):
            rotation = np.broadcast_to(np.eye(3), (len(data), 3, 3))
            place = np.repeat(self.offsets[i][None], len(data), 0)
            for channel in own:
                value = data[:, column]
                column += 1
                if channel.endswith("position"):
                    place[:, "XYZ".index(channel[0])] += value * METRES
                else:
                    rotation = rotation @ turn(channel[0], np.radians(value))
            p = parents[i]
            turns.append(rotation if p < 0 else turns[p] @ rotation)
            places.append(place if p < 0 else places[p] + np.einsum("nij,nj->ni", turns[p], place))
        self.turns, self.places = np.stack(turns, 1), np.stack(places, 1)

    def index(self, name):
        return self.names.index({"LeftHandFinger1": "LeftHandIndex1", "RightHandFinger1": "RightHandIndex1"}.get(name, name))


class Performer:
    """The skeleton that clips are made for. Faces +Z, like MakeHuman and the recordings."""

    def __init__(self, names, parents, rest):
        self.names, self.parents, self.rest = names, parents, rest
        self.hip = rest[0, 1]

    def at(self, name):
        return self.names.index(name)

    def world(self, recording, frames):
        """World rotations of the performer's joints, and where the hips are."""
        turns = np.zeros((len(frames), len(self.names), 3, 3))
        for j, name in enumerate(self.names):
            fix = np.eye(3)
            if name in LIMBS:
                own = self.rest[self.at(LIMBS[name])] - self.rest[j]
                child = LIMBS[name].replace("FingerBase", "HandFinger1")
                theirs = recording.offsets[recording.index(child)]
                fix = between(own, theirs)
            elif "Finger" in name or "Thumb" in name:
                fix = None
            turns[:, j] = turns[:, self.parents[j]] if fix is None else \
                recording.turns[frames][:, recording.index(name)] @ fix
        leg = np.linalg.norm(recording.offsets[recording.index("LeftLeg")]) + \
            np.linalg.norm(recording.offsets[recording.index("LeftFoot")])
        own = self.rest[self.at("LeftUpLeg"), 1] - self.rest[self.at("LeftFoot"), 1]
        return turns, recording.places[frames][:, 0] * (own / leg)

    def places(self, turns, hips):
        out = np.zeros(turns.shape[:2] + (3,))
        out[:, 0] = hips
        for j in range(1, len(self.names)):
            p = self.parents[j]
            out[:, j] = out[:, p] + np.einsum("nij,j->ni", turns[:, p], self.rest[j] - self.rest[p])
        return out

    def relax(self, turns):
        """Recordings hold fingers straight. Curls them a little, and turns the thumbs in."""
        for side, sign in (("Left", 1), ("Right", -1)):
            hand = self.at(side + "Hand")
            tip = self.rest[self.at(side + "HandFinger1")] - self.rest[hand]
            thumb = self.rest[self.at(side[0] + "Thumb")] - self.rest[hand]
            axis = np.cross(tip / np.linalg.norm(tip), thumb / np.linalg.norm(thumb))
            axis = np.cross(axis, tip)
            axis /= np.linalg.norm(axis)
            for name, angle in ((side + "FingerBase", -0.30), (side + "HandFinger1", -0.70), (side[0] + "Thumb", -0.35)):
                k = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]]) * sign
                bend = np.eye(3) + np.sin(angle) * k + (1 - np.cos(angle)) * k @ k
                j = self.at(name)
                turns[:, j] = turns[:, hand] @ bend
        return turns

    def ground(self, turns, hips):
        """Moves the whole clip up or down until the feet reach the ground and no further."""
        places = self.places(turns, hips)
        low = []
        for side in ("Left", "Right"):
            foot, toe = self.at(side + "Foot"), self.at(side + "ToeBase")
            heel = np.array([0, -self.rest[foot, 1], -0.05])
            ball = np.array([0, -self.rest[toe, 1], 0.0])
            low += [places[:, foot, 1] + (turns[:, foot] @ heel)[:, 1], places[:, toe, 1] + (turns[:, toe] @ ball)[:, 1]]
        hips = hips.copy()
        hips[:, 1] -= np.min(low)
        return hips

    def finish(self, turns, hips, rate, loops=True):
        """Local rotations and hip offsets, turned to face the game's -Z."""
        turns = self.relax(turns)
        local = turns.copy()
        for j in range(1, len(self.names)):
            local[:, j] = np.swapaxes(turns[:, self.parents[j]], 1, 2) @ turns[:, j]
        q = quaternion(local)
        q[..., [0, 2]] *= -1
        place = hips / self.hip
        place[:, [0, 2]] *= -1
        return {"rate": rate, "loops": loops, "turns": q, "hips": place}


def mix(a, b, t):
    """Blends rotation matrices, a towards b."""
    m = a * (1 - t) + b * t
    u, _, v = np.linalg.svd(m)
    return u @ v


def facing(turns):
    """How far the hips are turned away from +Z on average."""
    ahead = turns[:, 0, :, 2].mean(0)
    return np.arctan2(ahead[0], ahead[2])


def loop(performer, recording, first, length, rate, blend, travel=False, straight=True):
    """A stretch of a recording whose end leads into its start. Travel removes the way covered."""
    step = 1 / rate / recording.seconds
    count = round(length / step)
    count = max(count, 2)
    at = first + np.arange(count) * length / count
    frames = np.round(at).astype(int)
    turns, hips = performer.world(recording, frames)
    fade = max(1, int(count * blend))
    tail = np.round(at[-fade:] - length).astype(int)
    if tail.min() < 0:
        raise ValueError("no room to blend before the stretch")
    before, hips_before = performer.world(recording, tail)
    covered = performer.world(recording, np.array([first + length]))[1][0] - hips[0]
    for i in range(fade):
        t = (i + 1) / (fade + 1)
        t = t * t * (3 - 2 * t)
        k = count - fade + i
        turns[k] = mix(turns[k], before[i], t)
        hips[k] = hips[k] * (1 - t) + (hips_before[i] + covered) * t
    if travel:
        hips = hips - np.outer(np.arange(count) / count, covered * [1, 0, 1])
    if straight:
        back = turn("Y", -facing(turns))
        turns, hips = back @ turns, hips @ back.T
    hips[:, [0, 2]] -= hips[:, [0, 2]].mean(0)
    return turns, hips, np.linalg.norm(covered[[0, 2]])


def best_loop(recording, low, high, start=0, stop=None, stride=1):
    """The stretch, in frames, whose two ends look most alike."""
    use = [recording.index(n) for n in ("Hips", "LeftUpLeg", "RightUpLeg", "LeftLeg", "RightLeg", "Spine1",
                                        "LeftArm", "RightArm", "LeftForeArm", "RightForeArm", "Head")]
    pose = recording.turns[:, use].reshape(len(recording.turns), -1)
    speed = np.gradient(pose, axis=0) * 8
    key = np.concatenate([pose, speed], 1)[:stop]
    best = (1e9, 0, 0)
    for length in range(low, high, stride):
        a = np.arange(start, len(key) - length)
        if len(a) == 0:
            break
        cost = np.square(key[a] - key[a + length]).sum(1)
        i = int(np.argmin(cost))
        best = min(best, (float(cost[i]), int(a[i]), length))
    return best
