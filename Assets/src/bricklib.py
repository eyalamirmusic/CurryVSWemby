"""Brick-style meshes and a small glTF 2.0 binary writer (numpy only)."""

import json
import math
import struct
import zlib

import numpy as np

GAP = 0.0022
BEVEL = 0.0055
UV_RANGE = 16.0                # metres either side of 0 a texture coordinate reaches


def rx(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]], float)


def ry(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]], float)


def rz(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]], float)


def unit(v):
    return v / max(np.linalg.norm(v), 1e-9)


def quat(m):
    """Rotation matrix to an x, y, z, w quaternion."""
    t = m[0, 0] + m[1, 1] + m[2, 2]
    if t > 0:
        s = 2 * math.sqrt(t + 1)
        q = [(m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, s / 4]
    else:
        i = int(np.argmax(np.diag(m)))
        j, k = (i + 1) % 3, (i + 2) % 3
        s = 2 * math.sqrt(max(1e-12, 1 + m[i, i] - m[j, j] - m[k, k]))
        q = [0, 0, 0, (m[k, j] - m[j, k]) / s]
        q[i], q[j], q[k] = s / 4, (m[j, i] + m[i, j]) / s, (m[k, i] + m[i, k]) / s
    q = np.array(q)
    return q / np.linalg.norm(q)


def _box_template():
    corners = [np.array([x, y, z], float) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
    sign, axis, normal, index = [], [], [], []

    def face(points, n):
        n = unit(np.array(n, float))
        base = len(sign)
        world = [c * (1.0 - 0.2 * (np.arange(3) != a)) for c, a in points]
        for (c, a) in points:
            sign.append(c), axis.append(a), normal.append(n)
        for tri in ([0, 1, 2], [0, 2, 3])[: len(points) - 2]:
            p, q, r = (world[i] for i in tri)
            if np.dot(np.cross(q - p, r - p), n) < 0:
                tri = tri[::-1]
            index.extend(base + i for i in tri)

    for a in range(3):
        b, c = (a + 1) % 3, (a + 2) % 3
        for s in (-1, 1):
            ring = []
            for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                p = np.zeros(3)
                p[a], p[b], p[c] = s, u, v
                ring.append((p, a))
            n = np.zeros(3)
            n[a] = s
            face(ring, n)
        for s in (-1, 1):
            for u in (-1, 1):
                p, q = np.zeros(3), np.zeros(3)
                p[a], p[b], p[c] = s, u, -1
                q[a], q[b], q[c] = s, u, 1
                n = np.zeros(3)
                n[a], n[b] = s, u
                face([(p, a), (q, a), (q, b), (p, b)], n)
    for c in corners:
        face([(c, 0), (c, 1), (c, 2)], c)
    inset = np.ones((len(axis), 3))
    inset[np.arange(len(axis)), axis] = 0
    return np.array(sign), inset, np.array(normal), np.array(index)


_BOX = _box_template()


def _block_template():
    """The box's six faces, without the bevels between them."""
    sign, _, normal, index = _BOX
    flat = np.flatnonzero((np.abs(normal) > .99).any(1))
    place = {old: new for new, old in enumerate(flat)}
    return sign[flat], normal[flat], np.array([place[i] for i in index if i in place])


_BLOCK = _block_template()


def box_mapped(position, normal):
    """Metres across the plane each normal faces most, X first where it has one."""
    facing = np.abs(normal).argmax(1)
    across, up = np.array([2, 0, 0])[facing], np.array([1, 2, 1])[facing]
    row = np.arange(len(position))
    return np.stack([position[row, across], position[row, up]], 1)


class Mesh:
    """Triangles by material name."""

    def __init__(self):
        self.parts = {}

    def add(self, material, position, normal, index, uv=None):
        """`uv` is in metres. Every piece starts somewhere else in the texture,
        so its marks end at its edges."""
        start = np.mean(position, 0) @ [[17.13, 41.77], [29.51, 13.39], [37.91, 23.17]] % 2
        self.add_mapped(material, position, normal, index,
                        (box_mapped(position, normal) if uv is None else uv) + start)

    def add_mapped(self, material, position, normal, index, uv):
        """A piece whose place in the texture is settled."""
        rows = self.parts.setdefault(material, [[], [], [], 0, []])
        rows[0].append(position)
        rows[1].append(normal)
        rows[2].append(np.asarray(index) + rows[3])
        rows[3] += len(position)
        rows[4].append(uv)

    def box(self, material, centre, half, rotation=None, bevel=BEVEL):
        sign, inset, normal, index = _BOX
        half = np.asarray(half, float)
        p = sign * (half - inset * min(bevel, half.min() * 0.6))
        n = normal
        if rotation is not None:
            p, n = p @ rotation.T, n @ rotation.T
        self.add(material, p + np.asarray(centre, float), n, index)

    def block(self, material, centre, half, rotation=None):
        """A box with sharp edges, at a quarter of the triangles, for what is
        only seen from afar."""
        p, n = _BLOCK[0] * np.asarray(half, float), _BLOCK[1]
        if rotation is not None:
            p, n = p @ rotation.T, n @ rotation.T
        self.add(material, p + np.asarray(centre, float), n, _BLOCK[2])

    def bar(self, material, start, end, half):
        """A square block from one point to another."""
        start, end = np.array(start, float), np.array(end, float)
        y = unit(end - start)
        x = unit(np.cross(y, [.013, .017, 1] if abs(y[2]) < .9 else [.013, 1, .017]))
        self.block(material, (start + end) / 2, (half, np.linalg.norm(end - start) / 2, half),
                   np.stack([x, y, np.cross(x, y)], 1))

    def lathe(self, material, centre, profile, segments=12, rotation=None, smooth=True):
        """Turn (radius, y) points, listed from the bottom up, round the Y axis."""
        for (r0, y0), (r1, y1) in zip(profile, profile[1:]):
            n2 = unit(np.array([y1 - y0, r0 - r1], float))
            a = np.arange(segments + 1) * 2 * math.pi / segments
            c, s = np.cos(a), np.sin(a)
            p = np.concatenate([np.stack([r * c, np.full_like(c, y), r * s], 1)
                                for r, y in ((r0, y0), (r1, y1))])
            n = np.stack([n2[0] * c, np.full_like(c, n2[1]), n2[0] * s], 1)
            n = np.concatenate([n, n])
            i = np.arange(segments)
            m = segments + 1
            tri = []
            if r1 > 1e-9:
                tri.append(np.stack([i, i + m, i + m + 1], 1))
            if r0 > 1e-9:
                tri.append(np.stack([i, i + m + 1, i + 1], 1))
            if rotation is not None:
                p, n = p @ rotation.T, n @ rotation.T
            slant = math.hypot(r1 - r0, y1 - y0)
            uv = np.stack([np.tile(a * max(r0, r1), 2), np.repeat([0, slant], m)], 1)
            self.add(material, p + np.asarray(centre, float), n, np.concatenate(tri).ravel(), uv)

    def cylinder(self, material, centre, radius, height, segments=12, rotation=None, bottom=False):
        h, b = height / 2, min(0.004, height * 0.25)
        profile = [(radius, -h), (radius, h - b), (radius - b, h), (0, h)]
        self.lathe(material, centre, ([(0, -h)] if bottom else []) + profile, segments, rotation)

    def sphere(self, material, centre, radius, segments=28, rings=14):
        a = np.linspace(-math.pi / 2, math.pi / 2, rings + 1)[:, None]
        b = (np.arange(segments + 1) * 2 * math.pi / segments)[None]
        n = np.stack([np.cos(a) * np.cos(b), np.sin(a) * np.ones_like(b), np.cos(a) * np.sin(b)], 2)
        n = n.reshape(-1, 3)
        i, j = np.meshgrid(np.arange(rings), np.arange(segments), indexing="ij")
        k, m = (i * (segments + 1) + j).ravel(), segments + 1
        tri = np.concatenate([np.stack([k, k + m, k + m + 1], 1), np.stack([k, k + m + 1, k + 1], 1)])
        self.add(material, n * radius + np.asarray(centre, float), n, tri.ravel())

    def torus(self, material, centre, radius, tube, segments=40, sides=8, rotation=None,
              start=0.0, sweep=2 * math.pi):
        a = (start + np.arange(segments + 1) * sweep / segments)[:, None]
        b = (np.arange(sides + 1) * 2 * math.pi / sides)[None]
        n = np.stack([np.cos(a) * np.cos(b), np.ones_like(a) * np.sin(b), np.sin(a) * np.cos(b)], 2)
        c = np.stack([np.cos(a), 0 * a, np.sin(a)], 2) * radius
        p, n = (c + n * tube).reshape(-1, 3), n.reshape(-1, 3)
        i, j = np.meshgrid(np.arange(segments), np.arange(sides), indexing="ij")
        k, m = (i * (sides + 1) + j).ravel(), sides + 1
        tri = np.concatenate([np.stack([k, k + 1, k + m + 1], 1), np.stack([k, k + m + 1, k + m], 1)])
        if rotation is not None:
            p, n = p @ rotation.T, n @ rotation.T
        uv = np.stack(np.broadcast_arrays(a * radius, b * tube), 2).reshape(-1, 2)
        self.add(material, p + np.asarray(centre, float), n, tri.ravel(), uv)

    def quad(self, material, corners):
        """Four corners, counter-clockwise seen from the front."""
        p = np.array(corners, float)
        n = unit(np.cross(p[1] - p[0], p[2] - p[0]))
        self.add(material, p, np.tile(n, (4, 1)), [0, 1, 2, 0, 2, 3])

    def prism(self, material, outline, depth, centre=(0, 0, 0)):
        """An outline star-shaped about the origin, in XY, extruded along Z."""
        o = np.array(outline, float)
        c = np.asarray(centre, float)
        count = len(o)
        for s in (1, -1):
            z = np.full((count, 1), s * depth / 2)
            p = np.concatenate([np.hstack([o, z]), [[0, 0, s * depth * 0.9]]]) + c
            for i in range(count):
                j = (i + 1) % count
                tri = p[[count, i, j]] if s > 0 else p[[count, j, i]]
                n = unit(np.cross(tri[1] - tri[0], tri[2] - tri[0]))
                self.add(material, tri, np.tile(n, (3, 1)), [0, 1, 2])
        for i in range(count):
            a, b = o[i], o[(i + 1) % count]
            h = depth / 2
            self.quad(material, [c + [*a, -h], c + [*b, -h], c + [*b, h], c + [*a, h]])

    def bricks(self, cells, unit_size, origin=(0, 0, 0), studs=True, longest=4, shrink=1.0):
        """Fill a {(x, y, z): material} grid with bricks up to `longest` cells
        long, laid crosswise layer by layer, with studs on the open tops."""
        u = unit_size
        o = np.asarray(origin, float)
        step = [(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)]
        used = set()
        count = 0
        for cell in sorted(cells, key=lambda c: (c[1], c[2], c[0])):
            if cell in used:
                continue
            a = 0 if cell[1] % 2 == 0 else 2
            run = [cell]
            limit = longest if (cell[2 - a] + cell[1] // 2) % 2 == 0 or cell[a] % longest else 2
            while len(run) < limit:
                following = list(run[-1])
                following[a] += 1
                following = tuple(following)
                if following in used or cells.get(following) != cells[cell]:
                    break
                run.append(following)
            used.update(run)
            if all((c[0] + d[0], c[1] + d[1], c[2] + d[2]) in cells for c in run for d in step):
                continue
            count += 1
            low, high = np.array(run[0], float), np.array(run[-1], float) + 1
            half = (high - low) * u / 2 - GAP
            half[[0, 2]] *= shrink
            centre = (low + high) * u / 2
            centre[[0, 2]] *= shrink
            self.box(cells[cell], o + centre, half)
            if studs:
                for c in run:
                    if (c[0], c[1] + 1, c[2]) not in cells:
                        self.stud(cells[cell], o + (np.array(c) + [0.5, 1, 0.5]) * u, u)
        return count

    def stud(self, material, base, u, segments=10):
        h = u * 0.2
        self.lathe(material, np.asarray(base, float),
                   [(u * 0.31, -GAP), (u * 0.31, h - 0.003), (u * 0.29, h), (0, h)], segments)


FONT = {
    "0": "111101101101111", "1": "010110010010111", "2": "111001111100111",
    "3": "111001111001111", "4": "101101111001001", "5": "111100111001111",
    "6": "111100111101111", "7": "111001001001001", "8": "111101111101111",
    "9": "111101111001111", "S": "111100111001111", "T": "111010010010010",
    "E": "111100110100111", "P": "111101111100100", "H": "101101111101101",
    "B": "110101110101110", "Y": "101101010010010",
    "M": "1000111011101011000110001", "W": "1000110001101011101110001",
    "D": "110101101101110", "F": "111100110100100", "G": "111100101101111",
    "L": "100100100100111", "N": "10011101101110011001", "O": "111101101101111", " ": "00000",
}


def text_cells(text):
    """(column, row) cells of a text, row 0 at the bottom, and its width."""
    cells, x = [], 0
    for letter in text:
        bits = FONT[letter]
        width = len(bits) // 5
        cells += [(x + i % width, 4 - i // width) for i, bit in enumerate(bits) if bit == "1"]
        x += width + 1
    return cells, x - 1


class Node:
    def __init__(self, name, parent=None, t=(0, 0, 0), r=None, s=None, mesh=None, extras=None):
        self.name, self.children, self.mesh, self.extras = name, [], mesh, extras
        self.t = np.array(t, float)
        self.r = np.eye(3) if r is None else r
        self.s = np.ones(3) if s is None else np.ones(3) * s
        self.light = self.camera = None
        if parent is not None:
            parent.children.append(self)


def merge_static(top, moving):
    """Fewer draws: bakes the meshes under `top` that never move into one mesh
    for each quarter of the floor plan, so the camera still culls what is
    behind it. What a mesh has of one material goes whole to the quarter its
    middle is in: cutting up what spans the arena would only add draws. Nodes
    with extras or a light stay as they are, as does all under a `moving` node."""
    quarters = {}

    def bake(mesh, linear, origin):
        normals, mirrored = np.linalg.inv(linear), np.linalg.det(linear) < 0
        for material, (p, n, index, _, uv) in mesh.parts.items():
            p, n = np.concatenate(p) @ linear.T + origin, np.concatenate(n) @ normals
            n /= np.linalg.norm(n, axis=1, keepdims=True)
            index = np.concatenate(index)
            if mirrored:
                index = index.reshape(-1, 3)[:, ::-1].reshape(index.shape)
            # rounded, or noise would pick the side of what is on an axis
            x, _, z = np.round((p.min(0) + p.max(0)) / 2, 6)
            quarter = quarters.setdefault((z >= 0, x >= 0), Mesh())
            quarter.add_mapped(material, p, n, index, np.concatenate(uv))

    def visit(node, linear, origin):
        """Whether anything is left of the node."""
        if node in moving:
            return True
        origin = linear @ node.t + origin
        linear = linear @ node.r @ np.diag(node.s)
        parent = bool(node.children)
        node.children = [child for child in node.children if visit(child, linear, origin)]
        if node.extras or node.light or node.camera:
            return True
        if node.mesh is None:
            return bool(node.children) or not parent
        bake(node.mesh, linear, origin)
        node.mesh = None
        return bool(node.children)

    # the merged nodes are children of `top`: its own transform stays on it
    top.children = [child for child in top.children if visit(child, np.eye(3), np.zeros(3))]
    for (front, right), mesh in sorted(quarters.items()):
        Node(f"Arena{'Front' if front else 'Back'}{'Right' if right else 'Left'}", top, mesh=mesh)


def srgb(hexcode):
    c = np.array([int(hexcode[i:i + 2], 16) / 255 for i in (0, 2, 4)])
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def tiling_noise(random, size, across, down):
    """Smooth noise from 0 to 1 that tiles, with about `across` by `down`
    features in a size x size tile."""
    fy, fx = np.meshgrid(np.fft.fftfreq(size, 1 / size), np.fft.fftfreq(size, 1 / size), indexing="ij")
    keep = np.exp(-(fx / across) ** 2 - (fy / down) ** 2)
    keep[0, 0] = 0
    noise = np.fft.ifft2(np.fft.fft2(random.standard_normal((size, size))) * keep).real
    return np.clip(noise / noise.std() * .22 + .5, 0, 1)


def hairlines(random, size, count, longest):
    """Fine, slightly bent scratches from 0 to 1, tiling."""
    out = np.zeros((size, size))
    for _ in range(count):
        length = int(random.uniform(.2, 1) * longest)
        angle = random.uniform(0, 2 * math.pi) + random.uniform(-.5, .5) * np.linspace(0, 1, length)
        x = (random.uniform(0, size) + np.cumsum(np.cos(angle))).astype(int) % size
        y = (random.uniform(0, size) + np.cumsum(np.sin(angle))).astype(int) % size
        fade = np.sin(np.linspace(0, math.pi, length)) * random.uniform(.3, 1)
        out[y, x] = np.maximum(out[y, x], fade)
    return out


def png(pixels):
    """An 8-bit RGB PNG of a (height, width, 3) array of 0 to 1."""
    rows = np.round(np.clip(pixels, 0, 1) * 255).astype(np.int16)
    # the "up" filter: each row less the one above it
    rows[1:] -= rows[:-1].copy()
    height, width = rows.shape[:2]
    data = np.concatenate([np.full((height, 1), 2, np.uint8),
                           (rows % 256).astype(np.uint8).reshape(height, -1)], 1)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(data.tobytes(), 9)) + chunk(b"IEND", b""))


class Finish:
    """A surface shared by materials: a tiling map scaling their roughness,
    maybe one scaling their colour, the metres a tile covers, and a clear coat
    as (strength, roughness)."""

    def __init__(self, tile, roughness, colour=None, coat=None):
        self.tile, self.coat = tile, coat
        # glTF reads roughness from green and metalness from blue
        ones = np.ones_like(roughness)
        self.roughness = png(np.stack([ones, roughness, ones], 2))
        self.colour = None if colour is None else png(np.repeat(colour[:, :, None], 3, 2))


class GlbWriter:
    def __init__(self, materials, finishes):
        self.blob, self.views, self.accessors = bytearray(), [], []
        self.materials, self.used, self.meshes = materials, [], []
        self.finishes, self.images = finishes, []
        self.shared = {}

    def texture(self, image, tile):
        if image not in self.shared:
            self.views.append({"buffer": 0, "byteOffset": len(self.blob), "byteLength": len(image)})
            self.blob += image
            self.blob += b"\0" * (-len(self.blob) % 4)
            self.images.append({"bufferView": len(self.views) - 1, "mimeType": "image/png"})
            self.shared[image] = len(self.images) - 1
        return {"index": self.shared[image], "extensions": {
            "KHR_texture_transform": {"scale": [UV_RANGE / size for size in tile]}}}

    def accessor(self, array, kind, target=None, bounds=False):
        array = np.ascontiguousarray(array)
        key = (array.tobytes(), kind, target)
        if key in self.shared:
            return self.shared[key]
        view = {"buffer": 0, "byteOffset": len(self.blob), "byteLength": array.nbytes}
        if target:
            view["target"] = target
        self.blob += key[0]
        self.blob += b"\0" * (-len(self.blob) % 4)
        self.views.append(view)
        item = {"bufferView": len(self.views) - 1, "count": len(array), "type": kind,
                "componentType": {"float32": 5126, "uint32": 5125, "uint16": 5123, "int16": 5122,
                                  "int8": 5120}[array.dtype.name]}
        if array.dtype in (np.int8, np.int16):
            # KHR_mesh_quantization: normals in signed bytes, padded to four,
            # and texture coordinates in signed shorts
            item["normalized"] = True
            view["byteStride"] = 4
        if bounds:
            flat = array.reshape(len(array), -1)
            item["min"], item["max"] = flat.min(0).tolist(), flat.max(0).tolist()
        self.accessors.append(item)
        self.shared[key] = len(self.accessors) - 1
        return self.shared[key]

    @staticmethod
    def packed(normals):
        out = np.zeros((len(normals), 4), np.int8)
        out[:, :3] = np.round(normals * 127)
        return out

    def mesh(self, name, mesh):
        primitives = []
        for material, (p, n, i, count, uv) in mesh.parts.items():
            if material not in self.used:
                self.used.append(material)
            dtype = np.uint16 if count < 65535 else np.uint32
            attributes = {
                "POSITION": self.accessor(np.concatenate(p).astype(np.float32), "VEC3", 34962, True),
                "NORMAL": self.accessor(self.packed(np.concatenate(n)), "VEC3", 34962)}
            if material in self.finishes:
                uv = np.concatenate(uv) / UV_RANGE
                assert np.abs(uv).max() <= 1, f"{name} is too large for its texture coordinates"
                attributes["TEXCOORD_0"] = self.accessor(np.round(uv * 32767).astype(np.int16), "VEC2", 34962)
            primitives.append({
                "attributes": attributes,
                "indices": self.accessor(np.concatenate(i).astype(dtype), "SCALAR", 34963),
                "material": self.used.index(material)})
        self.meshes.append({"name": name, "primitives": primitives})
        return len(self.meshes) - 1

    def material(self, name):
        entry = self.materials[name]
        colour, rough, metal, glow, alpha = entry if len(entry) == 5 else (*entry, 0.0, 1.0)
        base = srgb(colour)
        out = {"name": name, "pbrMetallicRoughness": {
            "baseColorFactor": [*np.round(base, 5).tolist(), alpha],
            "roughnessFactor": rough, "metallicFactor": metal}}
        if glow:
            out["emissiveFactor"] = np.round(base, 5).tolist()
            out["extensions"] = {"KHR_materials_emissive_strength": {"emissiveStrength": glow}}
        if alpha < 1:
            out["alphaMode"] = "BLEND"
        finish = self.finishes.get(name)
        if finish:
            surface, rough_map = out["pbrMetallicRoughness"], self.texture(finish.roughness, finish.tile)
            surface["metallicRoughnessTexture"] = rough_map
            if finish.colour:
                surface["baseColorTexture"] = self.texture(finish.colour, finish.tile)
            if finish.coat:
                strength, coat_rough = finish.coat
                out.setdefault("extensions", {})["KHR_materials_clearcoat"] = {
                    "clearcoatFactor": strength, "clearcoatRoughnessFactor": coat_rough,
                    "clearcoatRoughnessTexture": rough_map}
        return out

    def write(self, path, root, animations, extras, generator):
        nodes, lights, cameras, ids = [], [], [], {}

        def visit(node):
            item = {"name": node.name}
            nodes.append(item)
            index = ids[id(node)] = len(nodes) - 1
            if np.abs(node.t).max() > 0:
                item["translation"] = np.round(node.t, 6).tolist()
            if not np.allclose(node.r, np.eye(3)):
                item["rotation"] = quat(node.r).tolist()
            if not np.allclose(node.s, 1):
                item["scale"] = node.s.tolist()
            if node.mesh is not None and node.mesh.parts:
                item["mesh"] = self.mesh(node.name, node.mesh)
            if node.light:
                lights.append({"name": node.name, **node.light})
                item["extensions"] = {"KHR_lights_punctual": {"light": len(lights) - 1}}
            if node.camera:
                cameras.append({"name": node.name, "type": "perspective", "perspective": node.camera})
                item["camera"] = len(cameras) - 1
            if node.extras:
                item["extras"] = node.extras
            children = [visit(child) for child in node.children]
            if children:
                item["children"] = children
            return index

        visit(root)
        clips = []
        for name, channels in animations:
            clip = {"name": name, "samplers": [], "channels": []}
            for node, path_name, times, values, mode in channels:
                kind = "VEC4" if path_name == "rotation" else "VEC3"
                clip["samplers"].append({
                    "input": self.accessor(np.asarray(times, np.float32), "SCALAR", None, True),
                    "output": self.accessor(np.asarray(values, np.float32), kind),
                    "interpolation": mode})
                clip["channels"].append({"sampler": len(clip["samplers"]) - 1,
                                         "target": {"node": ids[id(node)], "path": path_name}})
            clips.append(clip)
        materials = [self.material(m) for m in self.used]
        gltf = {"asset": {"version": "2.0", "generator": generator, "extras": extras},
                "extensionsUsed": ["KHR_lights_punctual", "KHR_materials_clearcoat",
                                   "KHR_materials_emissive_strength", "KHR_mesh_quantization",
                                   "KHR_texture_transform"],
                "extensionsRequired": ["KHR_mesh_quantization"],
                "extensions": {"KHR_lights_punctual": {"lights": lights}},
                "scene": 0, "scenes": [{"name": root.name, "nodes": [0]}], "nodes": nodes,
                "meshes": self.meshes, "materials": materials,
                "samplers": [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}],
                "textures": [{"sampler": 0, "source": i} for i in range(len(self.images))],
                "images": self.images,
                "cameras": cameras, "animations": clips, "accessors": self.accessors,
                "bufferViews": self.views, "buffers": [{"byteLength": len(self.blob)}]}
        text = json.dumps(gltf, separators=(",", ":")).encode()
        text += b" " * (-len(text) % 4)
        with open(path, "wb") as f:
            f.write(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(self.blob)))
            f.write(struct.pack("<II", len(text), 0x4E4F534A) + text)
            f.write(struct.pack("<II", len(self.blob), 0x004E4942) + self.blob)
        return {"nodes": len(nodes), "materials": len(self.used),
                "triangles": sum(self.accessors[p["indices"]]["count"] // 3
                                 for m in self.meshes for p in m["primitives"])}
