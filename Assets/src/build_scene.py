"""Generate BrickOneOnOne.glb: an animated one-on-one told in bricks.

The two players are this project's own brick-built, jointed figures (no
minifigure parts, league or team marks). Metres, glTF axes: Y up, the hoop at
negative Z, the half-court line at z = 0. A figure faces +Z at yaw 0, so its
right side is -X.

    python3 build_scene.py OUTPUT_DIRECTORY

One clip, "Story", drives everything but the camera, which the app directs
(App/CameraDirector.cpp). Where a scene change moves a player at once, two keys
half a millisecond apart keep the jump from smearing at any frame rate.

The asset's extras carry the story: the beats, the score and the sound cues,
each cue the name of a WAV in Assets/Sounds, a time and a volume.
"""

import json
import math
import random
import sys
from pathlib import Path

import numpy as np

from bricklib import (GlbWriter, Mesh, Node, quat, rx, ry, rz, text_cells, unit)

FPS = 30
U = 0.073                      # one brick cell; Steph is 26 of them, Wemby 52
PI = math.pi
RIM = np.array([0.0, 3.9, -12.0])
RIM_RADIUS = 0.34
BALL = 0.17
CUT = 0.0005
RANDOM = random.Random(30)

# name: (sRGB, roughness, metallic, emissive strength, alpha)
MATERIALS = {
    "Teal": ("0a8f96", .28, 0), "Gold": ("f7b719", .28, 0), "White": ("f2f1ea", .3, 0),
    "Black": ("16171b", .3, 0), "Charcoal": ("34373f", .3, 0), "Silver": ("b9bec6", .3, 0),
    "SkinSteph": ("c98d5e", .38, 0), "SkinWemby": ("80502f", .38, 0),
    "HairSteph": ("2a1a12", .4, 0), "HairWemby": ("17100d", .4, 0),
    "Red": ("d2281f", .3, 0), "Orange": ("e8701a", .5, 0), "Mouth": ("5a1512", .4, 0),
    "WoodA": ("d9a05b", .32, 0), "WoodB": ("cf934c", .32, 0), "WoodC": ("e0ab69", .32, 0),
    "Paint": ("0b7f88", .32, 0), "Line": ("f5f3ea", .4, 0), "Apron": ("1d2f55", .35, 0),
    "Wall": ("18203a", .6, 0), "Seat": ("2b3a66", .45, 0), "Net": ("f5f5f5", .6, 0),
    "Steel": ("8b929c", .35, .6), "Panel": ("0d0f14", .4, 0),
    "StarGlow": ("ffd21f", .3, 0, 2.2, 1.0), "ScoreTeal": ("3fe0e0", .4, 0, 2.5, 1.0),
    "ScoreSilver": ("ffffff", .4, 0, 1.8, 1.0),
    "CrowdRed": ("b8433a", .5, 0), "CrowdBlue": ("3e6fb5", .5, 0), "CrowdGreen": ("4f9a5b", .5, 0),
    "CrowdYellow": ("d9b13c", .5, 0), "CrowdTan": ("c99b72", .5, 0), "CrowdBrown": ("7a4e33", .5, 0),
}


def smooth(x):
    x = min(1.0, max(0.0, x))
    return x * x * (3 - 2 * x)


class Track:
    """Eased keys. A key marked `cut` jumps there instead of easing."""

    def __init__(self, value):
        self.keys = [(-1.0, np.atleast_1d(np.array(value, float)), "cut")]

    def __call__(self, t):
        keys = self.keys
        low, high = 0, len(keys) - 1
        while low < high:
            mid = (low + high + 1) // 2
            low, high = (mid, high) if keys[mid][0] <= t + 1e-9 else (low, mid - 1)
        t0, v0, _ = keys[low]
        if low + 1 == len(keys) or keys[low + 1][2] == "cut":
            return v0
        t1, v1, ease = keys[low + 1]
        x = (t - t0) / (t1 - t0)
        x = {"lin": x, "in": x * x, "out": 1 - (1 - x) ** 2}.get(ease, smooth(x))
        return v0 + (v1 - v0) * x

    def key(self, t, value, ease="smooth"):
        self.keys = [k for k in self.keys if abs(k[0] - t) > 1e-6]
        self.keys.append((t, np.atleast_1d(np.array(value, float)), ease))
        self.keys.sort(key=lambda k: k[0])

    def hold(self, t):
        self.key(t, self(t))


# --- Players ----------------------------------------------------------------


class Player:
    CHANNELS = {"pos": (0, 0), "jump": 0, "yaw": 0, "crouch": .6, "lean": .06, "roll": 0,
                "twist": 0, "nod": 0, "turn": 0, "tilt": 0, "hr": (0, 0, 0), "hl": (0, 0, 0),
                "ball": (0, 0, 0), "grab_r": 0, "grab_l": 0, "off_r": (0, 0, 0),
                "off_l": (0, 0, 0), "brow": 0}

    def __init__(self, name, **size):
        self.name = name
        self.__dict__.update(size)
        self.tracks = {c: Track(v) for c, v in self.CHANNELS.items()}
        self.eyes, self.mouth = [(-1, "Open")], [(-1, "Smile")]
        # idle hands, in cells
        self.idle_r = (-self.arm_x - .8, self.shoulder - self.upper - self.fore * .88, 2.2)
        self.set(-1, hr=self.idle_r, hl=self.mirror(self.idle_r))

    @staticmethod
    def mirror(p):
        return (-p[0], p[1], p[2])

    def set(self, t, ease="smooth", **values):
        for channel, value in values.items():
            self.tracks[channel].key(t, value, ease)

    def cut(self, t, **values):
        """A new shot: every channel holds until t, then starts afresh."""
        fresh = {**self.CHANNELS, "hr": self.idle_r, "hl": self.mirror(self.idle_r), **values}
        self.set(t, "cut", **fresh)

    def hold(self, t, *channels):
        for channel in channels:
            self.tracks[channel].hold(t)

    def face(self, t, eyes=None, mouth=None):
        if eyes:
            self.eyes.append((t, eyes))
        if mouth:
            self.mouth.append((t, mouth))

    def __getattr__(self, name):
        tracks = self.__dict__.get("tracks", {})
        if name in tracks:
            return tracks[name]
        raise AttributeError(name)

    def frame(self, t):
        """Root position and the yaw matrix."""
        x, z = self.pos(t)
        return np.array([x, self.jump(t)[0], z]), ry(self.yaw(t)[0])

    def ball_at(self, t):
        p, r = self.frame(t)
        return p + r @ (self.ball(t) * U)

    def prepare(self, end):
        """Distance walked, for the step cycle; cuts do not count."""
        self.grid = np.arange(0, end + .1, 1 / 120)
        p = np.array([self.pos(t) for t in self.grid])
        d = np.diff(p, axis=0)
        length = np.linalg.norm(d, axis=1)
        length[length > .2] = 0
        speed = np.convolve(length * 120, np.ones(17) / 17, "same")
        self.walked = np.concatenate([[0], np.cumsum(length)])
        self.speed = np.concatenate([[0], speed])
        heading = np.concatenate([[[0, 0]], d])
        self.heading = np.stack([np.convolve(heading[:, k], np.ones(9), "same") for k in (0, 1)], 1)

    def build(self, parent):
        n = self.name
        self.root = Node(n, parent, extras={"heightMetres": round(self.height * U, 3)})
        self.hips = Node(n + "_Hips", self.root, (0, self.hip * U, 0), mesh=self.hips_mesh())
        self.torso = Node(n + "_Torso", self.hips, (0, 2 * U, 0), mesh=self.torso_mesh())
        self.head = Node(n + "_Head", self.torso, (0, self.chest * U, 0), mesh=self.head_mesh())
        self.build_face()
        shoulder = self.shoulder - self.hip - 2
        self.limbs = {}
        for side, s in (("R", -1), ("L", 1)):
            upper = Node(f"{n}_UpperArm{side}", self.torso, (s * self.arm_x * U, shoulder * U, 0),
                         mesh=self.limb(3, self.upper, 3, lambda y: self.skin, cap=1, studs=True))
            fore = Node(f"{n}_Forearm{side}", upper, (0, -self.upper * U, 0),
                        mesh=self.limb(3, self.fore, 3, self.fore_colour, .92, joint=1.45))
            hand = Node(f"{n}_Hand{side}", fore, (0, -self.fore * U, 0), mesh=self.hand_mesh(s))
            thigh = Node(f"{n}_Thigh{side}", self.hips, (s * 2.4 * U, 0, 0),
                         mesh=self.limb(4, self.thigh, 4, self.thigh_colour))
            shin = Node(f"{n}_Shin{side}", thigh, (0, -self.thigh * U, 0),
                        mesh=self.limb(4, self.shin, 4, self.shin_colour, .86, joint=1.75))
            foot = Node(f"{n}_Foot{side}", shin, (0, -self.shin * U, 0), mesh=self.foot_mesh())
            self.limbs[side] = (upper, fore, hand, thigh, shin, foot)

    def limb(self, width, length, depth, colour, shrink=1.0, cap=0, studs=False, joint=None):
        mesh = Mesh()
        cells = {(x, y, z): colour(-y) for x in range(width) for z in range(depth)
                 for y in range(-length, cap)}
        origin = np.array([-width / 2 * shrink, 0, -depth / 2 * shrink]) * U
        mesh.bricks(cells, U, origin, studs, 3, shrink)
        if joint:
            mesh.cylinder(colour(1), (0, 0, 0), joint * U, width * .8 * U, 16, rz(PI / 2), True)
        return mesh

    def fore_colour(self, y):
        return self.trim if y == self.fore - 1 else self.skin

    def thigh_colour(self, y):
        if y > self.thigh * .75:
            return self.skin
        return self.trim if y > self.thigh * .75 - 1 else self.jersey

    def shin_colour(self, y):
        return "White" if y > self.shin * .55 else self.skin

    def hips_mesh(self):
        mesh = Mesh()
        cells = {(x, y, z): self.trim if y == 1 else self.jersey
                 for x in range(9) for y in range(2) for z in range(4)}
        mesh.bricks(cells, U, (-4.5 * U, 0, -2 * U), False)
        return mesh

    def torso_mesh(self):
        mesh, h = Mesh(), self.chest
        cells = {(x, y, z): self.trim if x in (0, 8) else self.jersey
                 for x in range(9) for y in range(h) for z in range(4)}
        digits, width = text_cells(self.number)
        bottom = h - 6
        for x, y in digits:
            x += (9 - width) // 2
            cells[(x, y + bottom, 3)] = self.digit
            cells[(8 - x, y + bottom, 0)] = self.digit
        for z in (1, 2):
            for x in (3, 4, 5):
                cells[(x, h - 1, z)] = self.skin
        mesh.bricks(cells, U, (-4.5 * U, 0, -2 * U))
        return mesh

    def hand_mesh(self, s):
        mesh = Mesh()
        length = self.hand * U
        mesh.box(self.skin, (0, -length * .3, 0), (1.25 * U, length * .3, 1.0 * U))
        for x in (-.85, 0, .85):
            mesh.box(self.skin, (x * U, -length * .8, 0), (.36 * U, length * .22, .8 * U))
        mesh.box(self.skin, (-s * 1.45 * U, -length * .45, .35 * U), (.3 * U, length * .24, .4 * U))
        return mesh

    def foot_mesh(self):
        mesh, h = Mesh(), self.sole
        cells = {}
        for x in range(4):
            for z in range(self.shoe):
                for y in range(h):
                    if y == h - 1 and z >= 4:
                        continue
                    cells[(x, y, z)] = "White" if y == 0 else self.shoes
        mesh.bricks(cells, U, (-2 * U, -h * U, -2 * U))
        return mesh

    def head_mesh(self):
        mesh = Mesh()
        mesh.box(self.skin, (0, .5 * U, 0), (1.4 * U, .55 * U, 1.4 * U))
        cells = {}
        top = self.head_rows
        for x in range(6):
            for z in range(6):
                for y in range(1, top + 1):
                    corner = x in (0, 5) and z in (0, 5)
                    if y == top and (x in (0, 5) or z in (0, 5)):
                        if not self.curls or RANDOM.random() < .45:
                            continue
                    if corner and y in (1, top - 1) and not self.curls:
                        continue
                    colour = self.skin
                    front, side = z == 5, x in (0, 5)
                    if y >= top - 1 or (y >= top - 2 and z <= 3) or (y >= top - 3 and z <= 1):
                        colour = self.hair
                    elif self.beard and y <= 2 and z >= 3 and (front or side):
                        colour = self.hair
                    elif self.beard and y == 3 and side and z in (3, 4):
                        colour = self.hair
                    cells[(x, y, z)] = colour
        mesh.bricks(cells, U, (-3 * U, 0, -3 * U))
        for s in (-1, 1):
            mesh.box(self.skin, (s * 3.2 * U, self.eye_y * U, -.2 * U), (.25 * U, .7 * U, .5 * U))
        mesh.box(self.skin, (0, (self.eye_y - 1.1) * U, 3.2 * U), (.4 * U, .45 * U, .35 * U))
        return mesh

    def build_face(self):
        n, front = self.name, 3.0 * U
        self.eye_nodes, self.mouth_nodes, self.brow_nodes = {}, {}, []
        for kind in ("Open", "Dazed"):
            mesh = Mesh()
            for s in (-1, 1):
                centre = np.array([s * 1.45 * U, 0, .1 * U])
                mesh.box("White", centre, (.85 * U, .85 * U, .16 * U))
                if kind == "Open":
                    mesh.box("Black", centre + [-s * .12 * U, 0, .16 * U], (.42 * U, .5 * U, .1 * U))
                    mesh.box("White", centre + [.1 * U, .24 * U, .26 * U], (.12 * U, .12 * U, .04 * U))
                else:
                    for a in (-1, 1):
                        mesh.box("Black", centre + [0, 0, .2 * U], (.95 * U, .17 * U, .08 * U),
                                 rz(a * PI / 4))
            self.eye_nodes[kind] = Node(f"{n}_Eyes{kind}", self.head, (0, self.eye_y * U, front), mesh=mesh)
        for s, side in ((-1, "R"), (1, "L")):
            mesh = Mesh()
            mesh.box(self.hair, (0, 0, .15 * U), (.95 * U, .22 * U, .22 * U))
            self.brow_nodes.append((s, Node(f"{n}_Brow{side}", self.head,
                                            (s * 1.45 * U, (self.eye_y + 1.25) * U, front), mesh=mesh)))
        shapes = {
            "Smile": [("White", 0, 0, 1.15, .3), ("White", -1.3, .32, .3, .28), ("White", 1.3, .32, .3, .28)],
            "Flat": [("Mouth", 0, 0, 1.0, .16)],
            "Shock": [("Mouth", 0, -.1, .75, .75), ("Red", 0, -.5, .45, .25)],
        }
        for kind, boxes in shapes.items():
            mesh = Mesh()
            for i, (colour, x, y, w, h) in enumerate(boxes):
                mesh.box(colour, (x * U, y * U, (.12 + .06 * (colour == "Red")) * U), (w * U, h * U, .16 * U))
            self.mouth_nodes[kind] = Node(f"{n}_Mouth{kind}", self.head,
                                          (0, self.mouth_y * U, front), mesh=mesh)

    @staticmethod
    def two_bone(start, target, a, b, pole):
        """Joint frames for a limb whose bones hang along -Y and bend towards pole."""
        d = target - start
        length = min(max(np.linalg.norm(d), abs(a - b) + 1e-3), (a + b) * .9995)
        d = unit(d)
        side = unit(pole - d * np.dot(pole, d))
        along = (a * a - b * b + length * length) / (2 * length)
        joint = start + d * along + side * math.sqrt(max(0, a * a - along * along))
        end = start + d * length
        axis = unit(np.cross(d, side))

        def basis(direction):
            y = -direction
            x = unit(axis - y * np.dot(axis, y))
            return np.stack([x, y, np.cross(x, y)], 1)

        return basis(unit(joint - start)), basis(unit(end - joint)), end

    def pose(self, t, out):
        """Local transforms at t into out[node] = (translation or None, rotation)."""
        i = min(len(self.grid) - 1, max(0, int(round(t * 120))))
        root, yaw = self.frame(t)
        out[self.root] = (root, yaw)
        jump = root[1]
        moving = smooth(self.speed[i] / self.pace) * (1 - smooth(jump / .15))
        heading = np.array([self.heading[i][0], 0, self.heading[i][1]])
        heading = yaw.T @ unit(heading) if np.linalg.norm(heading) > 1e-6 else np.zeros(3)
        phase = self.walked[i] / (4 * self.stride)
        leg = (self.thigh + self.shin) * U

        feet = {}
        for s, offset in ((-1, 0.0), (1, .5)):
            p = (phase + offset) % 1
            along, lift = (1 - 4 * p, 0) if p < .5 else (4 * p - 3, math.sin((p - .5) * 2 * PI))
            foot = np.array([s * 2.4 * U, self.sole * U, 0]) + heading * along * self.stride * moving
            foot[1] += lift * moving * self.stride * .45
            air = smooth(jump / .2)
            foot[2] -= air * .8 * U * (1.5 if s < 0 else .3)
            feet[s] = (foot, air * .55 + lift * moving * .35)
        hip = self.hip * U - self.crouch(t)[0] * U + moving * abs(math.sin(phase * 4 * PI)) * .25 * U
        for s, (foot, _) in feet.items():
            flat = math.hypot(foot[0] - s * 2.4 * U, foot[2])
            hip = min(hip, foot[1] + math.sqrt(max(.01, (leg * .997) ** 2 - flat * flat)))
        out[self.hips] = (np.array([0, hip, 0]), np.eye(3))
        breathe = .012 * math.sin(t * 3.1 + self.hip)
        torso = ry(self.twist(t)[0]) @ rx(self.lean(t)[0] + breathe) @ rz(self.roll(t)[0])
        out[self.torso] = (None, torso)
        out[self.head] = (None, ry(self.turn(t)[0]) @ rx(self.nod(t)[0]) @ rz(self.tilt(t)[0]))
        for s, brow in self.brow_nodes:
            b = self.brow(t)[0]
            out[brow] = (brow.t + [0, max(0, b) * .35 * U, 0], rz(-s * b * .38))

        chest = np.array([0, hip + 2 * U, 0])
        ball = self.ball(t) * U
        for side, s in (("R", -1), ("L", 1)):
            upper, fore, hand, thigh, shin, foot_node = self.limbs[side]
            foot, pitch = feet[s]
            a, b, _ = self.two_bone(np.array([s * 2.4 * U, hip, 0]), foot,
                                    self.thigh * U, self.shin * U, np.array([s * .12, 0, 1.0]))
            out[thigh], out[shin] = (None, a), (None, a.T @ b)
            out[foot_node] = (None, b.T @ rx(pitch))

            free = (self.hr if s < 0 else self.hl)(t) * U
            swing = moving * math.sin(phase * 2 * PI + (0 if s > 0 else PI)) * self.swing * U
            grab = (self.grab_r if s < 0 else self.grab_l)(t)[0]
            offset = (self.off_r if s < 0 else self.off_l)(t)
            reach = unit(offset) if np.linalg.norm(offset) > 0 else np.array([0, 1.0, 0])
            held = ball + reach * (BALL + self.hand * .93 * U)
            target = (free + np.array([0, 0, swing])) * (1 - grab) + held * grab
            shoulder = chest + torso @ (upper.t)
            pole = np.array([s * .75, -.45, -.9])
            a, b, wrist = self.two_bone(shoulder, target, self.upper * U, self.fore * U, pole)
            out[upper], out[fore] = (None, torso.T @ a), (None, a.T @ b)
            y = unit(b[:, 1] * (1 - grab) - unit(ball - wrist) * grab)
            x = unit(b[:, 0] - y * np.dot(b[:, 0], y))
            out[hand] = (None, b.T @ np.stack([x, y, np.cross(x, y)], 1))
            if grab > .99:
                gap = np.linalg.norm(wrist - held)
                if gap > .06:
                    REACH.append((round(t, 2), self.name, side, round(gap, 2)))

    def visible(self, t, out):
        eyes = [v for k, v in self.eyes if k <= t + 1e-9][-1]
        mouth = [v for k, v in self.mouth if k <= t + 1e-9][-1]
        blink = (t * .37 + self.hip * .1) % 1 < .035
        for kind, node in self.eye_nodes.items():
            out[node] = (1, .12, 1) if kind == eyes == "Open" and blink else kind == eyes
        for kind, node in self.mouth_nodes.items():
            out[node] = kind == mouth


REACH = []
BONK = 0.0
STEPH = Player("Steph", height=26, hip=10, thigh=4, shin=4, sole=2, shoe=6, chest=7, shoulder=18,
               upper=4, fore=4, hand=2, arm_x=6.05, head_rows=6, eye_y=4.4, mouth_y=2.35,
               number="30", jersey="Teal", trim="Gold", digit="White", skin="SkinSteph",
               hair="HairSteph", beard=True, curls=False, shoes="Gold", stride=.26, pace=.9, swing=2.0)
WEMBY = Player("Wemby", height=52, hip=30, thigh=13, shin=14, sole=3, shoe=7, chest=11, shoulder=41.5,
               upper=10, fore=10, hand=3, arm_x=6.05, head_rows=7, eye_y=4.6, mouth_y=2.3,
               number="1", jersey="Charcoal", trim="Silver", digit="White", skin="SkinWemby",
               hair="HairWemby", beard=False, curls=True, shoes="Black", stride=.75, pace=1.5, swing=5.0)


# --- Ball -------------------------------------------------------------------


class Ball:
    """Who or what moves the ball, segment by segment."""

    def __init__(self):
        self.segments = []
        self.hits = {}         # a drop's start: the times and speeds of its bounces

    def add(self, t, position, spin=0.0):
        self.segments.append((t, position, spin))

    def __call__(self, t):
        return [s for s in self.segments if s[0] <= t + 1e-9][-1][1](t)

    def spin(self, t):
        angle = 0.0
        for i, (start, _, rate) in enumerate(self.segments):
            end = self.segments[i + 1][0] if i + 1 < len(self.segments) else 1e9
            if t > start:
                angle += rate * (min(t, end) - start)
        return angle

    def held(self, t, player):
        self.add(t, player.ball_at)

    def fly(self, t0, t1, start, end, gravity=9.81, spin=-9.0):
        """A ballistic arc; start and end are points or functions of time."""
        a = np.array(start(t0) if callable(start) else start, float)
        b = np.array(end(t1) if callable(end) else end, float)
        g = np.array([0, -gravity, 0])
        length = t1 - t0
        v = (b - a) / length - g * length / 2
        self.add(t0, lambda t: a + v * (t - t0) + g * (t - t0) ** 2 / 2, spin)

    def drop(self, t0, start, velocity=(0, -2.2, 0), floor=BALL, bounce=.68):
        """Fall and bounce, losing height each time."""
        a, v = np.array(start, float), np.array(velocity, float)

        def position(t):
            left, y, vy = t - t0, a[1], v[1]
            for _ in range(9):
                hit = (vy + math.sqrt(max(0, vy * vy + 2 * 9.81 * (y - floor)))) / 9.81
                if left < hit:
                    break
                left -= hit
                y, vy = floor, (9.81 * hit - vy) * bounce
            else:
                left = vy = 0
            return np.array([a[0] + v[0] * (t - t0), max(floor, y + vy * left - 9.81 * left ** 2 / 2),
                             a[2] + v[2] * (t - t0)])

        self.add(t0, position, 5.0)
        t, y, vy = t0, a[1], v[1]
        self.hits[t0] = []
        for _ in range(9):
            hit = (vy + math.sqrt(max(0, vy * vy + 2 * 9.81 * (y - floor)))) / 9.81
            t, y, vy = t + hit, floor, (9.81 * hit - vy) * bounce
            self.hits[t0].append((t, vy / bounce))

    def bounces(self):
        """Every bounce that is heard before the ball's next segment starts."""
        starts = sorted(s[0] for s in self.segments) + [END]
        for start, hits in self.hits.items():
            following = min(s for s in starts if s > start)
            yield from ((t, speed) for t, speed in hits if t < following - .01)


# --- Choreography -----------------------------------------------------------

BALL_PATH = Ball()
SCORES = [(0.0, 0, 0)]         # time, Steph, Wemby
BEATS, CUES, SWISH, CHEERS = [], [], [], []
ABOVE_R, SHOOT_R, SHOOT_L = (-.25, 1, -.35), (-.35, -.75, -.8), (1, -.1, -.1)
PALM_TOP = (0, .9, -.45)


def beat(t, name):
    BEATS.append((t, name))


def cue(t, sound, volume=1.0):
    CUES.append((t, sound, volume))


def score(t, steph=0, wemby=0):
    SCORES.append((t, SCORES[-1][1] + steph, SCORES[-1][2] + wemby))
    SWISH.append(t - .05)


def dribble(t0, t1, period=.5, spot=(-6.3, 0, 3.6), top=8.2):
    """Steph dribbles: the ball bounces and the right hand rides its top half."""
    low = BALL / U
    n = max(1, round((t1 - t0) / period))
    period = (t1 - t0) / n
    for i in range(n):
        cue(t0 + (i + .5) * period, f"dribble{i % 3 + 1}", .9)
    steps = 10
    for i in range(n * steps + 1):
        p = (.5 + i / steps) % 1
        y = low + (top - low) * 4 * p * (1 - p)
        t = t0 + i * period / steps
        ease = "lin" if i else "smooth"
        STEPH.set(t, ease, ball=(spot[0], y, spot[2]))
        hand = max(y, low + (top - low) * .62) + BALL / U + STEPH.hand * .9
        STEPH.set(t, ease, hr=(spot[0] + .3, hand, spot[2] - 1.2), off_r=ABOVE_R,
                  grab_r=smooth((y - low) / (top - low) * 2.6 - 1.5))


def ready(player, t, wide=1.0):
    """A defender's stance: arms out."""
    s = player.shoulder
    if player is WEMBY:
        player.set(t, hr=(-17 * wide, s - 8, 7), hl=(17 * wide, s - 8, 7), crouch=3.2, lean=.16, nod=.42)
    else:
        player.set(t, hr=(-9 * wide, s - 3, 3), hl=(9 * wide, s - 3, 3), crouch=1.6, lean=.12)


def shoot(t, arc, make=True, height=.42):
    """Gather, dip, jump and release at t; the ball drops through at t + arc."""
    s = STEPH
    s.set(t - .5, ball=(-1.5, 11, 4.6), grab_r=1, grab_l=1, off_r=(-1, -.3, -.4), off_l=SHOOT_L,
          crouch=1.2)
    s.set(t - .3, ball=(-.6, 13.5, 4.4), crouch=2.5, lean=.18, jump=0, off_r=SHOOT_R)
    s.set(t, "out", jump=height, crouch=0, lean=-.04)
    s.set(t, ball=(-1.6, 26.5, 4.0), nod=-.35)
    s.hold(t + .02, "grab_r", "grab_l", "ball")
    s.set(t + .12, grab_r=0, grab_l=0, hr=(-3.4, 25.6, 4.6), hl=(4.5, 23.5, 3.4))
    s.set(t + .34, "in", jump=0)
    s.set(t + .46, crouch=1.6)
    s.set(t + .75, crouch=.6, lean=0)
    cue(t - .36, f"squeak{1 + int(t) % 2}", .8), cue(t - .02, "release", .5)
    if make:
        cue(t + arc, "swish", 1.0)
        s.hold(t + .7, "hr", "hl")
        BALL_PATH.fly(t, t + arc, s.ball_at, RIM + [0, .02, 0])
        BALL_PATH.drop(t + arc, RIM, (0, -2.4, .35))
        score(t + arc + .05, steph=3)


def dunk(t, start, run=.85, x=0.0, hop=.4, spin=0.0, two_hands=False, reward=2, after=1.0):
    """Wemby, ball in hand, strides from `start` and dunks at t."""
    w = WEMBY
    w.set(t - run, pos=start, yaw=PI, ball=(-9, 38, 7), grab_r=1, off_r=PALM_TOP, nod=.1, crouch=1.5)
    w.set(t - .3, "lin", pos=(x, -10.55), crouch=3.5, jump=0)
    w.hold(t - .3, "yaw")
    w.set(t - .28, ball=(-6, 45, 6), lean=0)
    lift = (RIM[1] - hop) / U
    ahead = (-10.95 - RIM[2]) / U
    w.set(t - .08, "out", jump=hop, pos=(x, -10.95), crouch=0)
    w.set(t - .1, ball=(x / U, lift + 6.6, ahead - 1.0), yaw=PI + spin)
    if two_hands:
        w.set(t - .35, grab_l=0)
        w.set(t - .15, grab_l=1, off_l=(.75, .55, -.4))
        w.hold(t + .06, "grab_l")
        w.set(t + .16, grab_l=0, hl=(3.5, lift + 1.0, ahead - 2))
    w.set(t + .04, "in", ball=(x / U, lift + .2, ahead), lean=.2, nod=.35)
    w.hold(t + .06, "grab_r", "jump", "ball")
    w.set(t + .16, grab_r=0, hr=(-3.5, lift + 1.0, ahead - 2))
    w.set(t + .42, "in", jump=0)
    w.set(t + .5, crouch=4.5)
    if after > .6:
        w.set(t + .95, crouch=.8, lean=.05, hr=w.idle_r, hl=w.mirror(w.idle_r))
    BALL_PATH.drop(t + .05, RIM + [0, -.05, 0], (0, -4.0, .3))
    score(t + .1, wemby=reward)
    cue(t + .04, "dunk", .9 if hop > .3 else .55)


def story_cues():
    """The sounds that belong to a moment rather than to a move."""
    for t, sound, volume in (
            (5.6, "block", 1), (5.75, "crowd_ooh", .8), (8.25, "crowd_cheer1", .45),
            (12.0, "squeak1", .7), (10.45, "squeak2", .7), (11.0, "squeak1", .6), (11.5, "squeak2", .7),
            (12.62, "catch", 1), (12.9, "crowd_gasp", .8), (14.85, "crowd_aww", .8),
            (16.8, "crowd_ooh", .55), (18.4, "crowd_ooh", .65), (20.0, "crowd_aww", .7),
            (22.45, "crowd_gasp", 1), (23.0, "stars", .75), (25.2, "crowd_aww", .5),
            (28.4, "puff1", .8), (28.7, "puff2", .8), (29.0, "balloon", .8),
            (30.45, "swish", .22), (31.8, "swish", .22), (30.7, "idea", .8), (32.3, "pop", .8),
            (38.0, "crowd_gasp", .7), (38.3, "crowd_cheer1", .8), (43.85, "crowd_cheer1", 1),
            (46.95, "crowd_cheer2", .8), (49.65, "crowd_cheer2", 1),
            (50.9, "squeak1", .8), (51.35, "squeak2", .9), (52.2, "squeak1", 1),
            (53.0, "crowd_ooh", .6), (55.78, "buzzer", .7), (55.8, "crowd_roar", 1),
            (58.6, "crowd_cheer2", .7)):
        cue(t, sound, volume)


def footsteps(player, sound, volume):
    """A step each time a moving foot comes down, and a thud on each landing."""
    size = 1 if player is WEMBY else 0
    previous, airborne = None, 0.0
    for i, t in enumerate(player.grid):
        if t >= END:
            break
        jump = player.jump(t)[0]
        half = int(player.walked[i] / (2 * player.stride))
        if previous is not None and half != previous and jump < .05 and player.speed[i] > .5 * player.pace:
            cue(t, sound, volume)
        if jump < .01 and airborne > .15:
            cue(t, "land_big" if size else "step_small", min(1, .5 + airborne))
        airborne = 0.0 if jump < .01 else max(airborne, jump)
        previous = half


def choreograph():
    s, w = STEPH, WEMBY

    cue(.0, "crowd_cheer1", .5)
    # 1. Face-off -----------------------------------------------------------
    beat(0, "FaceOff")
    s.cut(0, pos=(.5, -4.6), yaw=PI, lean=.16, crouch=1.4, nod=-.5)
    w.cut(0, pos=(.1, -7.5), yaw=0)
    ready(w, 0)
    s.face(0, "Open", "Smile"), w.face(0, "Open", "Flat")
    s.set(0, hl=(7.5, 13, 2), brow=.2)
    dribble(0, 4.5)
    BALL_PATH.held(0, s)
    w.set(1.0, twist=.12, roll=.03), w.set(2.0, twist=-.12, roll=-.03), w.set(3.0, twist=.1)
    w.face(2.2, mouth="Smile"), w.set(2.0, brow=0), w.set(2.4, brow=-.7)

    # 2. First block ---------------------------------------------------------
    beat(4.5, "BlockAndDunk1")
    s.hold(4.0, "pos"), s.set(4.6, pos=(.3, -5.9))
    s.hold(4.6, "hl", "nod")
    release = 5.35
    shoot(release, 0, make=False)
    BALL_PATH.fly(release, 5.6, s.ball_at, lambda t: w.ball_at(t), 4)
    w.hold(5.0, "hr", "off_r", "twist")
    w.set(5.0, grab_r=0, ball=(-3, 38, 15.5))
    w.set(5.5, hr=(-3, 43, 13.5), off_r=(0, .5, -1), lean=.1, crouch=1, twist=0, nod=.5)
    w.set(5.58, grab_r=1, hl=w.mirror(w.idle_r))
    BALL_PATH.held(5.6, w)
    w.hold(5.6, "ball", "nod")
    w.set(6.1, ball=(-9, 40, 9), nod=.45)
    w.set(6.5, ball=(-9, 40, 9), nod=.45)
    w.hold(6.2, "yaw"), w.hold(6.6, "pos")
    w.face(5.6, mouth="Smile")
    s.face(5.6, mouth="Shock"), s.set(5.5, brow=0), s.set(5.8, brow=1, nod=-.6)
    s.hold(6.4, "hr", "hl"), s.set(7.0, hr=s.idle_r, hl=s.mirror(s.idle_r))
    s.hold(6.9, "pos"), s.set(8.3, pos=(1.9, -9.0))
    dunk(8.0, (.0, -8.2), run=1.1)
    w.set(8.6, yaw=PI), w.set(9.3, yaw=2 * PI + .3, nod=.4), w.set(9.0, ball=(-9, 40, 9))
    s.hold(8.5, "nod"), s.set(9.2, nod=-.35, turn=-.1)

    # 3. He just takes it -----------------------------------------------------
    beat(10, "StealAndDunk2")
    s.cut(10, pos=(-.9, -7.6), yaw=PI, lean=.2, crouch=1.6, nod=-.45, hl=(7.5, 13, 2), brow=-.6)
    w.cut(10, pos=(0, -9.9), yaw=0, crouch=1.0, nod=.55, brow=-.3)
    s.face(10, "Open", "Flat"), w.face(10, "Open", "Flat")
    dribble(10, 12, .4)
    BALL_PATH.held(10, s)
    for t, x in ((10.5, .9), (11.0, -.9), (11.5, .7), (11.9, 0)):
        s.set(t, pos=(x, -7.6 - (t - 10) * .15), roll=.12 * np.sign(x))
        w.set(t + .1, turn=-x * .35 if x else 0)
    s.set(12.05, roll=0)
    s.set(12.2, ball=(-1, 13.5, 4.6), grab_r=1, grab_l=1, off_r=(-1, -.3, -.4), off_l=SHOOT_L, crouch=2.4)
    s.set(12.6, ball=(-.5, 24, 4.6), crouch=.3, nod=-.6)
    # the ball leaves Steph's hands for Wemby's from above
    reach = lambda t: w.ball_at(t)
    top = s.ball_at(12.6)
    in_wemby = (np.array([top[0], top[1], top[2] + 9.9]) / U)
    w.hold(12.0, "hr", "lean")
    w.set(12.0, grab_r=0, off_r=(0, 1, -.25), ball=in_wemby)
    w.set(12.5, hr=in_wemby + [0, 6.5, -1.2], lean=.42, crouch=3)
    w.set(12.62, grab_r=1), w.hold(12.75, "ball", "lean")
    BALL_PATH.held(12.65, w)
    s.hold(12.65, "grab_r", "grab_l", "hr", "hl")
    s.set(12.7, hr=(-2.5, 24, 4.6), hl=(2.5, 24, 4.6)), s.set(12.8, grab_r=0, grab_l=0)
    w.set(13.3, ball=(-9, 44, 9), lean=0, crouch=.6)
    w.face(12.8, mouth="Smile"), s.face(12.9, mouth="Shock"), s.set(12.8, brow=-.6), s.set(13, brow=1)
    s.hold(13.6, "hr", "hl", "nod"), s.set(14.1, hr=s.idle_r, hl=s.mirror(s.idle_r), nod=-.3)
    w.hold(13.4, "yaw")
    dunk(14.6, (.0, -9.9), run=.8, hop=.22)
    w.set(15.0, nod=.35), w.set(15.4, yaw=PI + .9, turn=.7)

    # 4. Dunk after dunk -------------------------------------------------------
    beat(15.8, "DunkMontage")
    cuts = [(15.8, 1.6, .5, 0.0, True), (17.4, 1.6, .7, 2 * PI, False), (19.0, 1.6, .55, 0.0, True)]
    for i, (t, length, hop, spin, both) in enumerate(cuts):
        side = (-1) ** i
        s.cut(t, pos=(side * 1.5, -10.0), yaw=PI - side * .6, nod=-.65, crouch=1 + i * .7, brow=1)
        w.cut(t, pos=(side * -.8, -8.4), yaw=PI, ball=(-9, 38, 7), grab_r=1, off_r=PALM_TOP)
        s.face(t, "Open", ("Flat", "Shock", "Shock")[i]), w.face(t, "Open", "Smile")
        BALL_PATH.held(t, w)
        dunk(t + .85, (side * -.6, -8.6), run=.8, hop=hop, spin=spin, two_hands=both, after=0)
        s.set(t + 1.0, crouch=2.4 + i * .5, roll=side * .1)
        s.set(t + .6, hr=(-4, 23, 4), hl=(4, 23, 4))

    # The last one lands on Steph's head.
    beat(20.6, "DunkOnHead")
    s.cut(20.6, pos=(0, -12.0), yaw=0, nod=-.5, crouch=1.0, brow=1, hr=(-6, 21, 5), hl=(6, 21, 5))
    w.cut(20.6, pos=(.6, -8.4), yaw=PI, ball=(-9, 38, 7), grab_r=1, off_r=PALM_TOP)
    s.face(20.6, "Open", "Shock"), w.face(20.6, "Open", "Smile")
    BALL_PATH.held(20.6, w)
    dunk(21.6, (.5, -8.6), run=.9, hop=.6, two_hands=True, after=1)
    crown = 26 * U + BALL - 1.0 * U
    BALL_PATH.segments.pop()
    BALL_PATH.drop(21.65, RIM + [0, -.05, 0], (0, -4.0, 0), floor=crown)
    hit = 21.65 + (-4 + math.sqrt(16 + 2 * 9.81 * (RIM[1] - .05 - crown))) / 9.81
    BALL_PATH.drop(hit, (0, crown, -12.0), (1.5, 3.2, .5))
    global BONK
    BONK = hit
    s.hold(hit, "crouch", "nod", "hr", "hl", "roll")
    s.set(hit + .1, crouch=4.0, nod=.35), s.set(hit + .45, crouch=1.6, nod=0, hr=(-8, 12, 1), hl=(8, 12, 1))
    s.set(hit + .5, roll=.14), s.face(hit, "Dazed", "Flat")
    w.hold(21.9, "pos"), w.set(22.4, pos=(-.6, -10.4))

    # 5. Seeing stars ----------------------------------------------------------
    beat(23.0, "SeeingStars")
    s.cut(23.0, pos=(1.4, -8.9), yaw=0, crouch=1.6, hr=(-7.5, 10.5, 1), hl=(7.5, 10.5, 1))
    w.cut(23.0, pos=(-1.5, -10.6), yaw=.25, crouch=.5, ball=(-9.5, 45, 7), grab_r=1, off_r=(0, -1, -.05),
          hl=(6.5, 30.5, -.5), turn=.35, nod=.3)
    s.face(23.0, "Dazed", "Shock"), w.face(23.0, "Open", "Smile")
    BALL_PATH.add(23.0, w.ball_at, 14.0)
    for i in range(9):
        t = 23.0 + i * .5
        a = (-1) ** i * (1 - i * .06)
        s.set(t, roll=.17 * a, tilt=.24 * a, crouch=1.4 + (i % 2) * 1.2, lean=.05 + .06 * (i % 3))
        s.set(t + .22, nod=.12 * a, turn=.25 * -a)
    s.set(27.7, roll=0, tilt=0, crouch=.8, lean=.0, nod=0, turn=0)

    # 6. The idea ----------------------------------------------------------------
    beat(27.5, "ThoughtBalloon")
    s.face(27.6, "Open", "Flat")
    s.set(28.0, brow=0), s.set(28.4, brow=.9, nod=-.3, turn=.3, tilt=.06)
    s.hold(30.6, "nod", "turn", "crouch", "hr", "brow")
    s.face(30.7, mouth="Smile")
    s.set(31.1, nod=0, turn=0, brow=-.7)
    s.set(31.3, hr=(-6.8, 18.5, 5.5), hl=(6.8, 18.5, 5.5), crouch=2.0)
    s.set(31.7, hr=(-6.8, 14.5, 5.0), hl=(6.8, 14.5, 5.0), crouch=.5)
    w.set(28, turn=.35), w.set(29, turn=.6, nod=.35, brow=0), w.set(29.4, brow=.8)
    w.face(29.3, mouth="Flat")

    # 7. From half court -----------------------------------------------------------
    beat(33.0, "HalfCourt3")
    s.cut(33.0, pos=(0, .15), yaw=PI, lean=.12, crouch=1.2, nod=-.1, hl=(7.5, 13, 2), brow=-.6)
    w.cut(33.0, pos=(.6, -8.6), yaw=0, crouch=.4, nod=.15, hr=(-7.5, 31, -.5), hl=(7.5, 31, -.5))
    s.face(33.0, "Open", "Smile"), w.face(33.0, "Open", "Smile")
    dribble(33.0, 35.0, .5)
    BALL_PATH.held(33.0, s)
    w.hold(34.0, "hr", "hl")
    w.set(34.5, hr=(-15, 34, 5), hl=(15, 34, 5), tilt=.12), w.set(35.3, hr=(-15, 34, 5), hl=(15, 34, 5))
    shoot(35.7, 2.1)
    w.set(35.7, nod=.1, tilt=0), w.set(36.9, nod=-.75, hr=(-9, 27, 2), hl=(9, 27, 2))
    w.face(36.4, mouth="Flat"), w.hold(36.7, "yaw"), w.set(37.6, yaw=PI, nod=-.2)
    w.hold(38.3, "yaw"), w.set(39.2, yaw=2 * PI, nod=.2, brow=1)
    w.set(38.0, brow=0)
    w.face(38.0, mouth="Shock")
    s.set(38.0, hr=(-3.4, 25.6, 4.6), nod=-.25), s.set(38.4, hr=(-9, 24, 1), hl=(9, 24, 1))

    # 8. Over the reach ---------------------------------------------------------------
    beat(40.0, "HalfCourt6")
    s.cut(40.0, pos=(-1.2, .3), yaw=PI, lean=.12, crouch=1.2, nod=-.3, hl=(7.5, 13, 2), brow=-.6)
    w.cut(40.0, pos=(-.6, -6.4), yaw=0, nod=.35, lean=.2, crouch=2.5, brow=-.9)
    s.face(40.0, "Open", "Smile"), w.face(40.0, "Open", "Flat")
    dribble(40.0, 40.9, .45)
    BALL_PATH.held(40.0, s)
    w.set(41.1, "lin", pos=(-1.1, -2.7))
    shoot(41.45, 2.3)
    w.set(41.1, hr=(-6, 45, 9), hl=(9, 38, 6), crouch=5, jump=0)
    w.set(41.6, "out", jump=.45, crouch=0, hr=(-3, 57, 11), hl=(4, 56, 10), pos=(-1.15, -1.9), nod=-.4)
    w.set(42.0, "in", jump=0), w.set(42.1, crouch=5), w.hold(42.1, "hr", "hl")
    w.set(42.7, crouch=1, hr=(-9, 27, 2), hl=(9, 27, 2), nod=-.5)
    w.hold(42.3, "yaw"), w.set(43.1, yaw=PI, nod=-.1), w.face(41.9, mouth="Shock")
    s.hold(43.2, "hr", "hl", "nod"), s.set(43.7, hr=(-9, 23, 1), hl=(9, 23, 1))

    # 9. Raining ---------------------------------------------------------------------
    for t, x, wx, name in ((44.5, -4.2, -1.5, "HalfCourt9"), (47.2, 4.2, 1.6, "HalfCourt12")):
        side = np.sign(x)
        aim = math.atan2(RIM[0] - x, RIM[2] - .2)
        beat(t, name)
        s.cut(t, pos=(x, .2), yaw=aim, crouch=1.4, hl=(6, 13, 3), brow=-.5,
              ball=(-1.5, 11, 4.6), grab_r=1, grab_l=1, off_r=(-1, -.3, -.4), off_l=SHOOT_L)
        w.cut(t, pos=(wx, -6.0), yaw=math.atan2(x - wx, 6.2), nod=.2, brow=.8)
        s.face(t, "Open", "Smile"), w.face(t, "Open", "Shock")
        BALL_PATH.held(t, s)
        shoot(t + .55, 1.75)
        w.set(t + .4, crouch=1)
        if side < 0:
            w.set(t + .9, pos=(wx - .6, -5.0), crouch=4.5, hr=(-7, 45, 8))
            w.set(t + 1.2, "out", jump=.4, hr=(-3, 62, 6), hl=(3, 62, 6), crouch=0, nod=-.5)
            w.set(t + 1.55, "in", jump=0), w.set(t + 1.65, crouch=4.5)
            w.set(t + 2.2, hr=(-9, 27, 2), hl=(9, 27, 2), crouch=1)
        else:
            # hands on head
            w.set(t + 1.0, hr=(-5.2, 50, 1.5), hl=(5.2, 50, 1.5), nod=-.45)
            w.set(t + 1.5, yaw=w.yaw(t + 1.0)[0]), w.set(t + 2.3, yaw=-PI, crouch=5, nod=-.1)
        s.set(t + 1.9, hr=(-3.4, 25.6, 4.6)), s.set(t + 2.3, hr=(-9, 23, 1), hl=(9, 23, 1))

    # 10. Twelve all --------------------------------------------------------------------
    beat(49.9, "MatchPoint")
    s.cut(49.9, pos=(0, -.9), yaw=PI, lean=.16, crouch=1.6, nod=-.5, hl=(7.5, 13, 2), brow=-.7)
    w.cut(49.9, pos=(0, -3.6), yaw=0, brow=-1)
    ready(w, 49.9, .85)
    s.face(49.9, "Open", "Flat"), w.face(49.9, "Open", "Flat")
    dribble(49.9, 52.4, .42)
    BALL_PATH.held(49.9, s)
    s.hold(50.7, "pos")
    for t, x, z in ((51.1, -.8, -1.1), (51.6, .7, -1.2), (52.0, .7, -1.2), (52.5, 1.3, .5)):
        s.set(t, pos=(x, z), roll=.13 * (x < 0) - .1 * (x > 0))
        w.set(t + .16, pos=(x * .8, z - 2.6), roll=-.06 * np.sign(x))
    s.set(52.6, roll=0)
    s.face(52.6, mouth="Smile")
    shoot(53.0, 2.7, height=.5)
    w.hold(52.9, "hr", "hl")
    w.set(53.0, hr=(-4, 60, 9), hl=(9, 44, 8), crouch=0, pos=(1.1, -1.75), nod=.2)
    w.set(53.12, "out", jump=.25), w.set(53.45, "in", jump=0)
    w.hold(53.5, "hr", "hl"), w.set(54.0, hr=(-9, 27, 2), hl=(9, 27, 2), nod=-.6, crouch=.8)
    w.hold(53.6, "yaw", "pos"), w.set(54.3, yaw=PI), w.set(54.5, pos=(-1.75, -2.9))
    # he does not need to watch it: turn away, hands to one cheek, goodnight
    s.hold(53.55, "yaw", "pos"), s.set(54.0, yaw=2 * PI, nod=0, hr=(-5, 17, 5), hl=(5, 17, 5))
    s.set(54.35, hr=(3.3, 18.3, 4.7), hl=(5.4, 18.7, 3.4), tilt=0)
    s.set(54.6, tilt=-.32, roll=-.06), s.hold(55.8, "tilt", "hr", "hl", "roll")
    s.set(53.8, pos=(1.4, .5)), s.set(54.9, pos=(1.65, 1.3))

    # 11. The winner -----------------------------------------------------------------------
    beat(56.6, "SheepishAndHappy")
    BEATS[-1] = (56.6, "Celebration")
    s.cut(56.6, pos=(.9, -3.2), yaw=.1, hr=(-7, 27, 2), hl=(7, 27, 2), nod=-.2, brow=.5)
    w.cut(56.6, pos=(-1.3, -4.3), yaw=.25, nod=.45, turn=.4, crouch=.8, brow=.6,
          hr=(-3, 33, 9), hl=(3, 33, 9))
    s.face(56.6, "Open", "Smile"), w.face(56.6, "Open", "Flat"), w.face(58.0, mouth="Smile")
    for i in range(6):
        t = 56.7 + i * .8
        s.set(t, crouch=2.6, jump=0), s.set(t + .3, "out", jump=.42, crouch=0)
        s.set(t + .6, "in", jump=0), s.set(t + .7, crouch=2.6)
        s.set(t, hr=(-6, 25, 3), hl=(6, 25, 3)), s.set(t + .3, hr=(-8, 28, 0), hl=(8, 28, 0))
    s.set(61.6, crouch=.6, jump=0, hr=(-8, 27, 0), hl=(8, 27, 0))
    for i in range(14):
        t = 58.0 + i * .28
        gap = 5.5 if i % 2 == 0 else 1.5
        w.set(t, hr=(-gap, 33.5, 9.5), hl=(gap, 33.5, 9.5))
    BALL_PATH.add(56.6, lambda t: np.array([2.4, BALL, -3.0]))
    story_cues()
    CHEERS.extend([(37.8, 40), (43.5, 44.5), (46.8, 47.2), (49.5, 49.9), (55.7, 63)])


END = 62.0


# --- Court, hoop, scoreboard, crowd -------------------------------------------


def build_court(parent):
    floor = Mesh()
    w, d = 2 * U, 8 * U
    rows, columns = int(20 / w), int(15.4 / d)

    def edges(x0, x1):
        # tiles are cut along the sides of the painted key
        return [x for x in (-2.45, 2.45) if x0 + .001 < x < x1 - .001]

    for j in range(rows):
        spans = []
        for i in range(-1, columns + 1):
            x0 = -7.7 + (i + (j % 4) * .25) * d
            x1, z = min(7.7, x0 + d), 6 - (j + .5) * w
            x0 = max(-7.7, x0)
            if x1 - x0 < .02:
                continue
            spans += [(z, a, b) for a, b in zip([x0, *edges(x0, x1)], [*edges(x0, x1), x1])]
        for z, x0, x1 in spans:
            middle = (x0 + x1) / 2
            painted = abs(middle) < 2.45 and z < -8.2
            colour = "Paint" if painted else RANDOM.choice(["WoodA", "WoodA", "WoodB", "WoodC"])
            hx, hz, b = (x1 - x0) / 2 - .0012, w / 2 - .0012, .003
            c = np.array([middle, 0, z])
            p = [c + [sx * (hx - b), 0, sz * (hz - b)] for sx, sz in ((-1, -1), (-1, 1), (1, 1), (1, -1))]
            q = [c + [sx * hx, -.006, sz * hz] for sx, sz in ((-1, -1), (-1, 1), (1, 1), (1, -1))]
            floor.quad(colour, p)
            for k in range(4):
                m = (k + 1) % 4
                floor.quad(colour, [p[m], p[k], q[k], q[m]])
    floor.box("Black", (0, -.06, -4), (7.7, .05, 10))
    Node("CourtFloor", parent, mesh=floor)

    lines = Mesh()
    y, half = .004, .035

    def strip(x0, z0, x1, z1):
        a, b = np.array([x0, y, z0]), np.array([x1, y, z1])
        n = np.cross([0, 1, 0], unit(b - a)) * half
        lines.quad("Line", [a - n, a + n, b + n, b - n])

    def arc(cx, cz, r, a0, a1, count):
        a = np.linspace(a0, a1, count + 1)
        for u, v in zip(a, a[1:]):
            p = [np.array([cx + k * math.cos(t), y, cz + k * math.sin(t)])
                 for k, t in ((r - half, u), (r - half, v), (r + half, v), (r + half, u))]
            lines.quad("Line", p)

    baseline = -13.6
    for x in (-7.3, 7.3):
        strip(x, baseline, x, 5.6)
    strip(-7.3, baseline, 7.3, baseline)
    strip(-7.3, 0, 7.3, 0)
    for x in (-2.45, 2.45):
        strip(x, baseline, x, -8.2)
    strip(-2.45, -8.2, 2.45, -8.2)
    arc(0, -8.2, 1.8, 0, PI, 28)
    arc(0, 0, 1.8, 0, 2 * PI, 56)
    reach, corner = 7.0, 6.7
    angle = math.acos(corner / reach)
    arc(0, RIM[2], reach, angle, PI - angle, 60)
    for x in (-corner, corner):
        strip(x, baseline, x, RIM[2] + reach * math.sin(angle))
    Node("CourtLines", parent, mesh=lines)

    apron = Mesh()
    pitch = 3 * U
    for x0, x1, z0, z1 in ((-9, 9, -15.2, -14), (-9, 9, 6, 7.2), (-9, -7.7, -14, 6), (7.7, 9, -14, 6)):
        apron.box("Apron", ((x0 + x1) / 2, -.05, (z0 + z1) / 2), ((x1 - x0) / 2, .05, (z1 - z0) / 2))
        for i in range(int((x1 - x0) / pitch)):
            for j in range(int((z1 - z0) / pitch)):
                apron.stud("Apron", (x0 + (i + .5) * pitch, 0, z0 + (j + .5) * pitch), pitch, 8)
    Node("Apron", parent, mesh=apron)


def build_hoop(parent):
    hoop = Node("Hoop", parent)
    stand = Mesh()
    cells = {(x, y, z): "Teal" if (y // 4) % 2 else "Charcoal"
             for x in range(4) for y in range(56) for z in range(4)}
    stand.bricks(cells, U, (-2 * U, 0, -14.6))
    for i in range(9):
        stand.box("Charcoal", (0, 3.9 + i * .02, -14.3 + i * 2.4 * U + .2), (1.4 * U, 1.4 * U, 1.18 * U))
    stand.box("Gold", (0, .25, -14.05), (5 * U, .25, .12))
    Node("HoopStand", hoop, mesh=stand)
    board = Mesh()
    cells = {}
    for x in range(26):
        for y in range(17):
            edge = x in (0, 25) or y in (0, 16)
            frame = (x in (8, 17) and 2 <= y <= 9) or (y in (2, 9) and 8 <= x <= 17)
            cells[(x, y, 0)] = "Charcoal" if edge else "Red" if frame else "White"
    board.bricks(cells, U, (-13 * U, RIM[1] - .25, -12.62), True, 4)
    Node("Backboard", hoop, mesh=board)
    rim = Mesh()
    rim.torus("Red", (0, 0, 0), RIM_RADIUS, .02, 40, 8)
    rim.box("Red", (0, -.02, -(RIM_RADIUS + .11)), (.09, .035, .11))
    Node("Rim", hoop, RIM, mesh=rim)
    net = Mesh()
    levels = [(0, RIM_RADIUS), (-.13, .29), (-.27, .24), (-.42, .2)]
    count = 12
    for k, ((y0, r0), (y1, r1)) in enumerate(zip(levels, levels[1:])):
        for i in range(count):
            for step in (-.5, .5):
                a = (i + k * .5) * 2 * PI / count
                b = a + step * 2 * PI / count
                p = np.array([r0 * math.cos(a), y0, r0 * math.sin(a)])
                q = np.array([r1 * math.cos(b), y1, r1 * math.sin(b)])
                y = unit(q - p)
                x = unit(np.cross(y, [0, 1, .01]))
                net.box("Net", (p + q) / 2, (.007, np.linalg.norm(q - p) / 2, .007),
                        np.stack([x, y, np.cross(x, y)], 1), .002)
    return Node("Net", hoop, RIM - [0, .015, 0], mesh=net)


def build_scoreboard(parent):
    board = Node("Scoreboard", parent, (0, 7.25, -16.9))
    case = Mesh()
    case.box("Panel", (0, 0, 0), (4.0, 1.35, .2))
    for y in (-1.4, 1.4):
        for i in range(14):
            case.box("Teal" if i < 7 else "Silver", (-3.9 + i * .6, y, 0), (.297, .1, .28))
            if y > 0:
                for k in (-.15, .15):
                    case.stud("Teal" if i < 7 else "Silver", (-3.9 + i * .6 + k, y + .1, 0), .3)

    def write(mesh, text, x, y, cell, material):
        cells, width = text_cells(text)
        for cx, cy in cells:
            mesh.box(material, (x + (cx + .5 - width / 2) * cell, y + (cy + .5) * cell, .22),
                     (cell * .47, cell * .47, .04))

    write(case, "STEPH", -2.0, .55, .105, "ScoreTeal")
    write(case, "WEMBY", 2.0, .55, .105, "ScoreSilver")
    Node("ScoreboardCase", board, mesh=case)
    digits = {}
    for name, x, column, colour in (("Steph", -2.0, 1, "ScoreTeal"), ("Wemby", 2.0, 2, "ScoreSilver")):
        for value in sorted({row[column] for row in SCORES}):
            mesh = Mesh()
            write(mesh, str(value), x, -.95, .25, colour)
            digits[(column, value)] = Node(f"Score_{name}_{value}", board, mesh=mesh)
    return digits


def build_arena(parent):
    stands = Mesh()
    crowd = [Mesh(), Mesh()]
    shirts = ["CrowdRed", "CrowdBlue", "CrowdGreen", "CrowdYellow", "Teal", "Gold", "White", "Charcoal"]

    def seat(position, facing, group):
        r = ry(facing)
        mesh, shirt = crowd[group], RANDOM.choice(shirts)
        skin = RANDOM.choice(["CrowdTan", "CrowdBrown", "SkinSteph"])
        grow = RANDOM.uniform(.9, 1.12)
        mesh.box(shirt, position + [0, .3 * grow, 0], (.21, .3 * grow, .14), r, .012)
        mesh.box(skin, position + [0, .77 * grow, 0], (.13, .15, .13), r, .012)
        mesh.box(RANDOM.choice(["HairSteph", "HairWemby", shirt]), position + [0, .77 * grow + .18, 0],
                 (.135, .04, .135), r, .01)

    n = 0
    for tier in range(4):
        y, out = .35 + tier * .5, tier * .85
        for side in (-1, 1):
            x = side * (9.5 + out)
            stands.box("Seat", (x, y / 2, -4), (.42, y / 2, 11.1), bevel=.02)
            for i in range(26):
                n += 1
                if RANDOM.random() < .92:
                    seat(np.array([x, y, -14.6 + i * .85]), -side * PI / 2, n % 2)
        for z, facing in ((-15.8 - out, 0), (7.8 + out, PI)):
            stands.box("Seat", (0, y / 2, z), (9, y / 2, .42), bevel=.02)
            for i in range(20):
                n += 1
                if RANDOM.random() < .92 and not (z < 0 and abs(i - 9.5) < 1):
                    seat(np.array([-8.1 + i * .85, y, z]), facing, n % 2)
    Node("Stands", parent, mesh=stands)
    nodes = [Node(f"Crowd{'AB'[i]}", parent, mesh=mesh) for i, mesh in enumerate(crowd)]
    walls = Mesh()
    for i in range(12):
        for j in range(18):
            y = .45 + i * .9
            shift = (i % 2) * .7
            for z, s in ((-20, 1), (12, -1)):
                walls.box("Wall", (-12.6 + j * 1.45 + shift, y, z), (.72, .445, .2), bevel=.02)
        for j in range(23):
            y = .45 + i * .9
            for x in (-13.3, 13.3):
                walls.box("Wall", (x, y, -19.5 + j * 1.45 + (i % 2) * .5), (.2, .445, .72), bevel=.02)
    walls.box("Wall", (0, -.2, -4), (14, .1, 17))
    Node("Walls", parent, mesh=walls)
    return nodes


def build_ball(parent):
    mesh = Mesh()
    mesh.sphere("Orange", (0, 0, 0), BALL)
    for r in (np.eye(3), rx(PI / 2)):
        mesh.torus("Black", (0, 0, 0), BALL * .985, .0055, 40, 6, r)
    for s in (-1, 1):
        mesh.torus("Black", (s * BALL * .62, 0, 0), BALL * .77, .0055, 32, 6, rz(PI / 2))
    return Node("Ball", parent, mesh=mesh)


def build_stars(parent):
    ring = Node("DazedStars", parent)
    stars = []
    for i in range(5):
        mesh = Mesh()
        size = .115 if i % 2 == 0 else .085
        outline = [(size * (1 if k % 2 == 0 else .45) * math.sin(k * PI / 5),
                    size * (1 if k % 2 == 0 else .45) * math.cos(k * PI / 5)) for k in range(10)][::-1]
        mesh.prism("StarGlow", outline, .045)
        a = i * 2 * PI / 5
        stars.append(Node(f"DazedStar{i + 1}", ring, (.52 * math.cos(a), 0, .52 * math.sin(a)), mesh=mesh))
    return ring, stars


BALLOON = np.array([3.05, 3.35, -9.0])


def build_balloon(parent):
    """The thought: a brick cloud with a little half-court shot inside it."""
    puffs = []
    for i, (x, y, r) in enumerate(((1.75, 2.12, 2), (1.98, 2.38, 3))):
        mesh, c = Mesh(), .045
        cells = {(x_, y_, 0): "White" for x_ in range(-r, r) for y_ in range(-r, r)
                 if (x_ + .5) ** 2 + (y_ + .5) ** 2 < (r + .1) ** 2}
        mesh.bricks(cells, c)
        puffs.append(Node(f"ThoughtPuff{i + 1}", parent, (x, y, -8.9), mesh=mesh))
    balloon = Node("ThoughtBalloon", parent, BALLOON)
    mesh, c = Mesh(), .062
    lobes = [(0, 0, 9), (-9, -1, 6.4), (9, -1, 6.4), (-5, 4, 6), (5, 4.5, 6), (-5, -4, 5.6), (5, -4, 5.6)]
    cells = {(x, y, 0): "White" for x in range(-18, 18) for y in range(-13, 13)
             if any((x + .5 - a) ** 2 + (y + .5 - b) ** 2 < r * r for a, b, r in lobes)}
    mesh.bricks(cells, c)
    Node("ThoughtCloud", balloon, mesh=mesh)
    art, a = Mesh(), .062
    front = c + .02

    def pixel(x, y, colour, depth=.03):
        art.box(colour, ((x + .5) * a, (y + .5) * a, front + depth / 2), (a * .47, a * .47, depth / 2), bevel=.003)

    for x in range(-12, 13):
        pixel(x, -7, "WoodB")
    figure = ["..HHH....", "..SSS..S.", "..SSS.SS.", ".TTTTTS..", ".TGGTT...", ".TTTTT...",
              "..TTT....", "..S.S....", "..G.G...."]
    for row, line in enumerate(figure):
        for column, mark in enumerate(line):
            if mark != ".":
                pixel(-13 + column, 2 - row, {"H": "HairSteph", "S": "SkinSteph", "T": "Teal", "G": "Gold"}[mark])
    for y in range(-6, 5):
        pixel(12, y, "Charcoal")
    for y in range(2, 7):
        pixel(11, y, "Silver")
    for x in (8, 9, 10):
        pixel(x, 2, "Red")
    for x, y in ((8, 1), (10, 1), (9, 0)):
        pixel(x, y, "Silver")
    Node("ThoughtPicture", balloon, mesh=art)
    ball = Mesh()
    ball.sphere("Orange", (0, 0, 0), .062, 16, 8)
    ball.torus("Black", (0, 0, 0), .061, .004, 24, 5, rx(PI / 2))
    start, end = np.array([-5.5, 2.8]) * a, np.array([9.5, 3.0]) * a
    return puffs, balloon, Node("ThoughtBall", balloon, mesh=ball), start, end, front + .09


def build_confetti(parent):
    group, pieces = Node("Confetti", parent), []
    for i in range(70):
        mesh = Mesh()
        colour = ["Teal", "Gold", "White", "Red", "CrowdBlue"][i % 5]
        mesh.box(colour, (0, 0, 0), (.055, .012, .03), bevel=.003)
        mesh.stud(colour, (.025, .012, 0), .055, 6), mesh.stud(colour, (-.025, .012, 0), .055, 6)
        pieces.append(Node(f"Confetti{i + 1:02}", group, mesh=mesh))
    return pieces


def build_lights(parent):
    def aim(eye, target):
        z = unit(np.array(eye, float) - np.array(target, float))
        x = unit(np.cross([0, 1, 0], z))
        return np.stack([x, np.cross(z, x), z], 1)

    key = Node("KeyLight", parent, (5, 12, 4), aim((5, 12, 4), (0, 0, -6)))
    key.light = {"type": "directional", "color": [1, .95, .87], "intensity": 2.6}
    for name, eye, target, colour, power in (
            ("HoopSpot", (-4.5, 9.5, -6.5), (0, 1.5, -11), [1, .97, .92], 330),
            ("HalfCourtSpot", (4.5, 9.5, 4.5), (0, .5, -1), [.86, .93, 1], 330)):
        node = Node(name, parent, eye, aim(eye, target))
        node.light = {"type": "spot", "color": colour, "intensity": power, "range": 30,
                      "spot": {"innerConeAngle": .5, "outerConeAngle": .85}}


# --- Sampling -------------------------------------------------------------------


def pop(t, start, end):
    """0 to 1 with an overshoot at start, back to 0 at end."""
    if t < start or t > end + .2:
        return 0.0
    x = min(1, (t - start) / .35)
    rise = 1 + 2.2 * (x - 1) ** 3 + 1.2 * (x - 1) ** 2
    return max(0, rise * (1 - smooth((t - end) / .2)))


def main(output):
    output = Path(output)
    output.mkdir(parents=True, exist_ok=True)
    choreograph()
    BALL_PATH.segments.sort(key=lambda s: s[0])

    cue(BONK, "bonk", 1)
    for i, (t, speed) in enumerate(sorted(BALL_PATH.bounces())):
        if speed > .6:
            cue(t, f"dribble{i % 3 + 1}", min(.9, speed / 9))

    root = Node("BrickOneOnOne")
    build_lights(root)
    court = Node("Court", root)
    build_court(court)
    net = build_hoop(court)
    digits = build_scoreboard(court)
    crowd = build_arena(court)
    for player in (STEPH, WEMBY):
        player.prepare(END)
        player.build(root)
        footsteps(player, *(("step_big", .55) if player is WEMBY else ("step_small", .5)))
    ball = build_ball(root)
    ring, stars = build_stars(root)
    puffs, balloon, mini, mini0, mini1, mini_z = build_balloon(root)
    confetti = build_confetti(root)

    jumps = sorted({t for player in (STEPH, WEMBY) for track in player.tracks.values()
                    for t, _, ease in track.keys if ease == "cut" and t >= 0})
    times = np.arange(0, round(END * FPS) + 1) / FPS
    times = np.unique(np.round(np.concatenate([times, jumps, [j - CUT for j in jumps if j > 0]]), 5))
    moves, shows, sizes = {}, {}, {}
    problems = []
    for t in times:
        out, show = {}, {}
        for player in (STEPH, WEMBY):
            player.pose(t, out)
            player.visible(t, show)
        p = BALL_PATH(t)
        if p[1] < BALL - .02:
            problems.append((round(float(t), 2), "ball under the floor", round(float(p[1]), 2)))
        out[ball] = (p, rx(BALL_PATH.spin(t)) @ rz(.3))
        stage = STEPH.frame(t)[0]
        head = np.array([stage[0], 26.6 * U, stage[2]])
        daze = pop(t, 22.35, 27.45)
        out[ring] = (head + [0, .06 * math.sin(t * 5), 0], rx(.12) @ ry(-t * 3.4))
        sizes.setdefault(ring, []).append(daze)
        for i, star in enumerate(stars):
            out[star] = (None, ry(t * (4 + i)))
        for i, puff in enumerate(puffs):
            sizes.setdefault(puff, []).append(pop(t, 28.4 + i * .3, 32.2))
        sizes.setdefault(balloon, []).append(pop(t, 29.0, 32.3))
        cycle = min(1, max(0, ((t - 29.5) % 1.35) / .95)) if t > 29.5 else 0
        flat = mini0 + (mini1 - mini0) * min(1, cycle / .85)
        arc = 4 * .36 * min(1, cycle / .85) * (1 - min(1, cycle / .85)) - max(0, cycle - .85) * 1.6
        out[mini] = (np.array([flat[0], flat[1] + arc, mini_z]), rz(-t * 6))
        stretch = sum(math.exp(-(t - k) * 6) * math.sin((t - k) * 16) for k in SWISH if 0 <= t - k < 1.5)
        sizes.setdefault(net, []).append((1 - .18 * stretch, 1 + .38 * stretch, 1 - .18 * stretch))
        for i, group in enumerate(crowd):
            level = max([smooth((t - a) / .3) * smooth((b - t) / .3) for a, b in CHEERS] + [0])
            out[group] = (np.array([0, .26 * level * abs(math.sin(t * 7.5 + i * 1.6)), 0]), None)
        now = [row for row in SCORES if row[0] <= t + 1e-9][-1]
        for (column, value), node in digits.items():
            show[node] = now[column] == value
        for node, (position, rotation) in out.items():
            move = moves.setdefault(node, ([], []))
            move[0].append(position), move[1].append(rotation)
        for node, value in show.items():
            shows.setdefault(node, []).append(value)

    channels = []
    hidden = 1e-4
    for node, (positions, rotations) in moves.items():
        if positions[0] is not None:
            node.t = positions[0]
            values = np.array(positions)
            if np.ptp(values, axis=0).max() > 1e-6:
                channels.append((node, "translation", times, values, "LINEAR"))
        if rotations[0] is not None:
            node.r = rotations[0]
            q = np.array([quat(r) for r in rotations])
            flips = np.cumprod(np.where((q[1:] * q[:-1]).sum(1) < 0, -1, 1))
            q[1:] *= flips[:, None]
            if np.ptp(q, axis=0).max() > 1e-6:
                channels.append((node, "rotation", times, q, "LINEAR"))
    for node, values in sizes.items():
        values = np.maximum(hidden, np.array([np.ones(3) * v for v in values]))
        node.s = values[0]
        channels.append((node, "scale", times, values, "LINEAR"))
    for node, values in shows.items():
        scale = [np.maximum(hidden, np.ones(3) * np.array(v, float)) for v in values]
        keep = [0] + [i for i in range(1, len(scale)) if not np.array_equal(scale[i], scale[i - 1])]
        node.s = scale[0]
        channels.append((node, "scale", times[keep], np.array(scale)[keep], "STEP"))

    party = np.arange(56.6, END + .01, .1)
    for piece in confetti:
        x, z = RANDOM.uniform(-4.5, 4.5), RANDOM.uniform(-8, 1.5)
        y, speed = RANDOM.uniform(4.5, 11.5), RANDOM.uniform(1.1, 1.8)
        a, b, c = (RANDOM.uniform(2, 6) for _ in range(3))
        path, turn = [], []
        for t in party - party[0]:
            height = max(.02, y - speed * t)
            on = height > .021
            still = min(t, (y - .02) / speed)
            path.append((x + .25 * math.sin(still * a), height, z + .2 * math.cos(still * b)))
            turn.append(quat(ry(still * b) @ (rx(still * c) if on else np.eye(3))))
        turn = np.array(turn)
        turn[1:] *= np.cumprod(np.where((turn[1:] * turn[:-1]).sum(1) < 0, -1, 1))[:, None]
        piece.t, piece.s = np.array(path[0]), np.ones(3) * hidden
        channels.append((piece, "translation", party, path, "LINEAR"))
        channels.append((piece, "rotation", party, turn, "LINEAR"))
        channels.append((piece, "scale", [0, 56.6], np.ones((2, 3)) * [[hidden], [1]], "STEP"))

    story = {
        "clip": "Story", "seconds": END,
        "beats": [{"name": n, "start": t, "end": BEATS[i + 1][0] if i + 1 < len(BEATS) else END}
                  for i, (t, n) in enumerate(BEATS)],
        "score": [{"time": round(t, 3), "steph": a, "wemby": b} for t, a, b in SCORES],
        "cues": [{"time": round(float(t), 3), "sound": n, "volume": round(float(v), 3)}
                 for t, n, v in sorted(CUES)]}
    writer = GlbWriter(MATERIALS)
    counts = writer.write(output / "BrickOneOnOne.glb", root, [("Story", channels)],
                          {"story": story}, "build_scene.py")
    (output / "BrickOneOnOne.story.json").write_text(json.dumps(story, indent=1) + "\n")
    print(counts, "channels", len(channels), "MB",
          round((output / "BrickOneOnOne.glb").stat().st_size / 1e6, 1))
    print(len(CUES), "cues", sorted({c[1] for c in CUES}))
    print("score", SCORES[-1][1:], "problems", problems[:8], len(problems))
    missed = {}
    for t, name, side, gap in REACH:
        missed.setdefault((name, side, int(t * 2) / 2), []).append(gap)
    print("hands short of the ball:", [(*k, float(max(v))) for k, v in missed.items()])


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else ".")
