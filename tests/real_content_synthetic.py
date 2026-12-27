#!/usr/bin/env python3
"""Synthetic stock-like content for tests/real_content_equivalence.py (#253).

Game data cannot be committed, so the equivalence machinery is checked in CI
on maps generated here: valid version-46 BSPs, laid out the way q3map writes
them, with the features stock maps use. A room of axial and sloped brushes in
a BSP tree, clusters with visibility and three areas, water, fog and clip
brushes, planar faces, curved patches in a shared LOD group whose differing
tessellation makes the renderer stitch them, a wrapped ring patch, a nodraw
patch, triangle soups, flares, several lightmaps, a light grid, two brush
submodels and a worldspawn with shader remaps.

Variants reproduce retail cases the September hardening got wrong or changed
on purpose: synth_flarefog is q3dm17's flare layout (#243: fogNum 0 with no
fogs), and synth_onelightmap has a single lightmap (the renderer's second-slot
workaround, which retail fed from past the lump). They go in pak0.pk3 and
pak1.pk3 with a broken copy of synth_room in pak0 that pak1 replaces, as a
later pak replaces an earlier one in the engine.

pak1 also has models as q3data writes them: an MD3 with both LOD files, a
tag-only weapon hand with cleared bounds (#244), a one-frame head, an MD4 and
a wrong-version MD3; a RoQ movie as id's encoder writes them, with a
codebook of 2x2 entries only (#247) and a frame as its last chunk; bot files
in the botlib's syntax, written for this test, with synonyms that lengthen
chat (#245), an include behind a doubled separator, and a chat file both
builds reject; and images: raw, run-length, gray and top-down TGAs, an 8-bit
PCX, 8-, 24- and 32-bit BMPs and JPEGs from a small encoder here, among them
a progressive and a grayscale one, which retail could not load.

    python3 tests/real_content_synthetic.py <directory>   # writes pak0.pk3, pak1.pk3
"""
import math
import os
import struct
import sys
import zipfile

CONTENTS_SOLID, CONTENTS_WATER, CONTENTS_FOG = 1, 32, 64
CONTENTS_PLAYERCLIP = 0x10000
SURF_SKY, SURF_NODRAW, SURF_NOIMPACT = 0x4, 0x80, 0x10
MST_PLANAR, MST_PATCH, MST_TRIANGLE_SOUP, MST_FLARE = 1, 2, 3, 4
(LUMP_ENTITIES, LUMP_SHADERS, LUMP_PLANES, LUMP_NODES, LUMP_LEAFS, LUMP_LEAFSURFACES, LUMP_LEAFBRUSHES,
 LUMP_MODELS, LUMP_BRUSHES, LUMP_BRUSHSIDES, LUMP_DRAWVERTS, LUMP_DRAWINDEXES, LUMP_FOGS, LUMP_SURFACES,
 LUMP_LIGHTMAPS, LUMP_LIGHTGRID, LUMP_VISIBILITY) = range(17)
# the order q3map's WriteBSPFile adds lumps in
FILE_ORDER = (LUMP_SHADERS, LUMP_PLANES, LUMP_LEAFS, LUMP_NODES, LUMP_BRUSHES, LUMP_BRUSHSIDES,
              LUMP_LEAFSURFACES, LUMP_LEAFBRUSHES, LUMP_MODELS, LUMP_DRAWVERTS, LUMP_SURFACES,
              LUMP_VISIBILITY, LUMP_LIGHTMAPS, LUMP_LIGHTGRID, LUMP_ENTITIES, LUMP_FOGS, LUMP_DRAWINDEXES)

SHADERS = [
    ('textures/synth/wall', 0, CONTENTS_SOLID),
    ('textures/synth/floor', 0, CONTENTS_SOLID),
    ('textures/synth/curve', 0, CONTENTS_SOLID),
    ('textures/synth/water', 0, CONTENTS_WATER),
    ('textures/synth/fog', 0, CONTENTS_FOG),
    ('textures/synth/clip', SURF_NODRAW, CONTENTS_PLAYERCLIP),
    ('flareShader', 0, 0),
    ('noshader', 0, CONTENTS_SOLID),
    ('textures/synth/sky', SURF_SKY | SURF_NOIMPACT, CONTENTS_SOLID),
    ('textures/synth/nodrawcurve', SURF_NODRAW, CONTENTS_SOLID),
    ('textures/synth/door', 0, CONTENTS_SOLID),
]
SHADER = {name: index for index, (name, _, _) in enumerate(SHADERS)}


class Random:
    """A fixed generator, so every run writes the same bytes."""

    def __init__(self, seed):
        self.state = seed & 0xffffffff or 1

    def next(self):
        self.state = (1103515245 * self.state + 12345) & 0x7fffffff
        return self.state >> 8

    def bytes(self, count):
        return bytes(self.next() & 255 for _ in range(count))


def f32(value):
    return struct.unpack('<f', struct.pack('<f', value))[0]


class Brush:
    def __init__(self, mins, maxs, shader, extra=()):
        self.mins, self.maxs, self.shader, self.extra = mins, maxs, shader, list(extra)

    def contents(self):
        return SHADERS[self.shader][2]


class Bsp:
    def __init__(self, seed):
        self.random = Random(seed)
        self.planes, self.plane_index = [], {}
        self.brushes, self.brushsides = [], []
        self.verts, self.indexes, self.surfaces = [], [], []
        self.surface_bounds = []
        self.fogs = []

    # -- planes: q3map keeps each plane next to its flipped copy (x ^ 1)
    def plane(self, normal, dist):
        normal = tuple(f32(n) for n in normal)
        dist = f32(dist)
        key = (normal, dist)
        if key not in self.plane_index:
            flipped = (tuple(f32(-n) for n in normal), f32(-dist))
            self.plane_index[key] = len(self.planes)
            self.plane_index[flipped] = len(self.planes) + 1
            self.planes += [key, flipped]
        return self.plane_index[key]

    def axial(self, axis, value, positive=True):
        normal = [0.0, 0.0, 0.0]
        normal[axis] = 1.0
        index = self.plane(normal, value)
        return index if positive else index ^ 1

    def add_brush(self, brush):
        first = len(self.brushsides)
        # axial sides first, in the -x +x -y +y -z +z order fogs and CM_BoundBrush rely on
        for axis in range(3):
            self.brushsides.append((self.axial(axis, brush.mins[axis], False), brush.shader))
            self.brushsides.append((self.axial(axis, brush.maxs[axis]), brush.shader))
        for normal, dist in brush.extra:
            self.brushsides.append((self.plane(normal, dist), brush.shader))
        self.brushes.append((first, len(self.brushsides) - first, brush.shader))
        return len(self.brushes) - 1

    # -- draw surfaces
    def vert(self, xyz, st, lightmap, normal, color):
        self.verts.append((tuple(f32(v) for v in xyz), tuple(f32(v) for v in st), tuple(f32(v) for v in lightmap),
                           tuple(f32(v) for v in normal), bytes(color)))

    def add_surface(self, shader, kind, fog, points=(), indexes=(), lightmap=-1, lightmap_vecs=((0, 0, 0),) * 3,
                    origin=(0, 0, 0), patch=(0, 0), color=(255, 255, 255, 255)):
        first_vert, first_index = len(self.verts), len(self.indexes)
        for x, y, z in points:
            normal = lightmap_vecs[2] if kind == MST_PLANAR else (0, 0, 1)
            self.vert((x, y, z), (x / 64.0, y / 64.0), ((x + 512) / 1024.0, (y + 512) / 1024.0), normal,
                      (color[0], (color[1] + int(z)) & 255, color[2], color[3]))
        self.indexes += list(indexes)
        lx, ly = (self.random.next() % 4) * 32, (self.random.next() % 4) * 32
        self.surfaces.append((shader, fog, kind, first_vert if points else 0, len(points),
                              first_index if indexes else 0, len(indexes), lightmap, lx if lightmap >= 0 else 0,
                              ly if lightmap >= 0 else 0, 16 if lightmap >= 0 else 0, 16 if lightmap >= 0 else 0,
                              origin, lightmap_vecs, patch))
        if points:
            mins = [min(p[a] for p in points) for a in range(3)]
            maxs = [max(p[a] for p in points) for a in range(3)]
        else:
            mins = maxs = list(origin)
        self.surface_bounds.append((mins, maxs))
        return len(self.surfaces) - 1

    def face(self, shader, fog, corners, normal, lightmap):
        count = len(corners)
        indexes = []
        for i in range(1, count - 1):
            indexes += [0, i, i + 1]
        return self.add_surface(shader, MST_PLANAR, fog, corners, indexes, lightmap,
                                ((1, 0, 0), (0, 1, 0), normal), corners[0])

    def patch(self, shader, fog, width, height, points, lod, lightmap):
        assert len(points) == width * height
        return self.add_surface(shader, MST_PATCH, fog, points, (), lightmap, (lod[0], lod[1], (0, 0, 0)),
                                points[0], (width, height))

    def soup(self, shader, fog, points, indexes):
        return self.add_surface(shader, MST_TRIANGLE_SOUP, fog, points, indexes, -1)

    def flare(self, fog, origin, normal, color):
        return self.add_surface(SHADER['flareShader'], MST_FLARE, fog, (), (), -1, (color, (0, 0, 0), normal), origin)


def overlaps(mins, maxs, region_mins, region_maxs, slack):
    return all(mins[a] - slack < region_maxs[a] and maxs[a] + slack > region_mins[a] for a in range(3))


def build_tree(bsp, world_brushes, world_surfaces, bounds, max_depth=7):
    """A kd-tree on brush faces; leafs list every brush and surface near them."""
    nodes, leafs, leafbrushes, leafsurfaces = [], [], [], []
    values = [set(), set(), set()]
    for brush in world_brushes:
        for axis in range(3):
            values[axis] |= {brush.mins[axis], brush.maxs[axis]}

    def make_leaf(mins, maxs):
        solid = any(not b.extra and b.contents() & CONTENTS_SOLID and
                    all(b.mins[a] <= mins[a] and b.maxs[a] >= maxs[a] for a in range(3)) for b in world_brushes)
        brushes = [i for i, b in enumerate(world_brushes) if overlaps(b.mins, b.maxs, mins, maxs, 1)]
        surfaces = [] if solid else [s for s in world_surfaces
                                     if overlaps(bsp.surface_bounds[s][0], bsp.surface_bounds[s][1], mins, maxs, 1)]
        leafs.append([solid, mins, maxs, len(leafsurfaces), len(surfaces), len(leafbrushes), len(brushes)])
        leafsurfaces.extend(surfaces)
        leafbrushes.extend(brushes)
        return -(len(leafs))  # -(leaf + 1)

    def split(mins, maxs, depth):
        if depth < max_depth:
            axes = sorted(range(3), key=lambda a: maxs[a] - mins[a], reverse=True)
            for axis in axes:
                inside = sorted(v for v in values[axis] if mins[axis] < v < maxs[axis])
                if inside:
                    middle = (mins[axis] + maxs[axis]) / 2.0
                    value = min(inside, key=lambda v: (abs(v - middle), v))
                    index = len(nodes)
                    nodes.append(None)
                    front_mins, back_maxs = list(mins), list(maxs)
                    front_mins[axis] = value
                    back_maxs[axis] = value
                    front = split(front_mins, maxs, depth + 1)
                    back = split(mins, back_maxs, depth + 1)
                    nodes[index] = (bsp.axial(axis, value), front, back, mins, maxs)
                    return index
        return make_leaf(mins, maxs)

    split(list(bounds[0]), list(bounds[1]), 0)
    return nodes, leafs, leafbrushes, leafsurfaces


def room(seed, fogs=True, flare_fog=-1, lightmaps=3, file_order=FILE_ORDER, gridsize=(128, 128, 128)):
    """The synthetic room; fogs=False with flare_fog=0 is q3dm17's flare layout."""
    bsp = Bsp(seed)
    fog_brush_index = 6
    world = [
        Brush((-528, -528, -16), (528, 528, 0), SHADER['textures/synth/floor']),
        Brush((-528, -528, 384), (528, 528, 400), SHADER['textures/synth/sky']),
        Brush((-528, -528, 0), (-512, 528, 384), SHADER['textures/synth/wall']),
        Brush((512, -528, 0), (528, 528, 384), SHADER['textures/synth/wall']),
        Brush((-512, -528, 0), (512, -512, 384), SHADER['textures/synth/wall']),
        Brush((-512, 512, 0), (512, 528, 384), SHADER['textures/synth/wall']),
        Brush((-448, -448, 0), (-304, -304, 128), SHADER['textures/synth/fog']),
        Brush((-64, -64, 0), (64, 64, 128), SHADER['textures/synth/wall']),
        Brush((200, -300, 0), (300, -200, 64), SHADER['noshader']),
        # a wedge: an axial box with its top +x edge cut off
        Brush((-300, 200, 0), (-200, 300, 96), SHADER['textures/synth/wall'],
              [((math.sqrt(0.5), 0.0, math.sqrt(0.5)), (-200 + 48) * math.sqrt(0.5))]),
        Brush((300, 300, 0), (448, 448, 48), SHADER['textures/synth/water']),
        Brush((0, 300, 0), (96, 400, 96), SHADER['textures/synth/clip']),
    ]
    if not fogs:
        world[fog_brush_index] = Brush((-448, -448, 0), (-304, -304, 128), SHADER['textures/synth/wall'])
    for brush in world:
        bsp.add_brush(brush)
    if fogs:
        bsp.fogs.append(('textures/synth/fog', fog_brush_index, 5))
    fog = 0 if fogs else -1

    def lm(index):
        return index % lightmaps if lightmaps else -1

    surfaces = []
    # floor and walls seen from inside, with a pentagon on the pillar
    surfaces.append(bsp.face(SHADER['textures/synth/floor'], -1,
                             [(-512, -512, 0), (512, -512, 0), (512, 512, 0), (-512, 512, 0)], (0, 0, 1), lm(0)))
    surfaces.append(bsp.face(SHADER['textures/synth/sky'], -1,
                             [(-512, -512, 384), (-512, 512, 384), (512, 512, 384), (512, -512, 384)], (0, 0, -1), -1))
    surfaces.append(bsp.face(SHADER['textures/synth/wall'], -1,
                             [(-512, -512, 0), (-512, 512, 0), (-512, 512, 384), (-512, -512, 384)], (1, 0, 0), lm(1)))
    surfaces.append(bsp.face(SHADER['textures/synth/wall'], -1,
                             [(512, -512, 0), (512, -512, 384), (512, 512, 384), (512, 512, 0)], (-1, 0, 0), lm(2)))
    surfaces.append(bsp.face(SHADER['textures/synth/wall'], -1,
                             [(-64, -64, 0), (64, -64, 0), (64, -64, 96), (0, -64, 128), (-64, -64, 96)], (0, -1, 0),
                             lm(1)))
    surfaces.append(bsp.face(SHADER['noshader'], -1,
                             [(200, -300, 64), (300, -300, 64), (300, -200, 64), (200, -200, 64)], (0, 0, 1), lm(0)))
    # inside the fog volume
    surfaces.append(bsp.face(SHADER['textures/synth/floor'], fog,
                             [(-440, -440, 1), (-312, -440, 1), (-312, -312, 1), (-440, -312, 1)], (0, 0, 1), lm(2)))
    # an LOD group of two arches; the second's far edge curves more, so it has
    # more columns than the first along the shared edge, which gets stitched
    group = ((-256, -256, 0), (64, 128, 224))
    rows = [(-256, 0), (-64, 96), (128, 0)]
    arch = []
    for j, y in enumerate((-256, -192, -128)):
        for x, z in rows:
            arch.append((x, y, 32 + z * 0.5 + j * 4))
    surfaces.append(bsp.patch(SHADER['textures/synth/curve'], -1, 3, 3, arch, group, lm(0)))
    # it starts on the first arch's last row and bulges more and more after it
    arch2 = list(arch[6:9])
    for j, y in ((1, 0), (2, 128)):
        for x, z in rows:
            arch2.append((x, y, 32 + z * (0.5 + j)))
    surfaces.append(bsp.patch(SHADER['textures/synth/curve'], -1, 3, 3, arch2, group, lm(1)))
    # a 5x3 patch curved along both axes
    wave = []
    for j in range(3):
        for i in range(5):
            wave.append((200 + i * 48, 100 + j * 64, 160 + (32 if i % 2 else 0) + (24 if j == 1 else 0)))
    surfaces.append(bsp.patch(SHADER['textures/synth/curve'], -1, 5, 3, wave, ((200, 100, 160), (392, 228, 216)),
                              lm(2)))
    # a wrapped ring: the last column is the first
    ring = []
    corners = [(1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1), (0, -1), (1, -1), (1, 0)]
    for j in range(3):
        for cx, cy in corners:
            ring.append((-200 + cx * 40, 0 + cy * 40, 200 + j * 48))
    surfaces.append(bsp.patch(SHADER['textures/synth/curve'], -1, 9, 3, ring, ((-240, -40, 200), (-160, 40, 296)),
                              lm(1)))
    # flat, and nodraw (still solid to collision)
    flat = [(300 + i * 32, -100 + j * 32, 8) for j in range(3) for i in range(3)]
    surfaces.append(bsp.patch(SHADER['textures/synth/curve'], -1, 3, 3, flat, ((300, -100, 8), (364, -36, 8)), lm(0)))
    hidden = [(-100 + i * 40, 350 + j * 40, 64 + (40 if i == 1 and j == 1 else 0)) for j in range(3) for i in range(3)]
    surfaces.append(bsp.patch(SHADER['textures/synth/nodrawcurve'], -1, 3, 3, hidden, ((-100, 350, 64), (-20, 430, 104)),
                              -1))
    # triangle soups: a pyramid, and a strip in the fog
    surfaces.append(bsp.soup(SHADER['textures/synth/wall'], -1,
                             [(100, 100, 0), (164, 100, 0), (132, 164, 0), (132, 124, 64)],
                             [0, 1, 3, 1, 2, 3, 2, 0, 3, 0, 2, 1]))
    surfaces.append(bsp.soup(SHADER['textures/synth/wall'], fog,
                             [(-430, -430, 20), (-330, -430, 20), (-430, -330, 30), (-330, -330, 30)],
                             [0, 1, 2, 2, 1, 3]))
    # flares
    for index, (origin, normal) in enumerate((((0, 0, 300), (0, 0, -1)), ((-400, -400, 64), (0, 0, 1)),
                                               ((400, -400, 200), (-1, 0, 0)))):
        surfaces.append(bsp.flare(flare_fog if not fogs else (fog if index == 1 else -1), origin, normal,
                                  (1.0, 0.5 + index * 0.25, 0.25)))
    world_surfaces = list(surfaces)

    # submodels: a door, and a two-brush platform
    door = Brush((-16, -500, 0), (16, -400, 128), SHADER['textures/synth/door'])
    plat = [Brush((380, -100, 0), (460, -20, 16), SHADER['textures/synth/door']),
            Brush((380, -20, 0), (460, 60, 32), SHADER['textures/synth/door'])]
    first_model_brush = len(bsp.brushes)
    bsp.add_brush(door)
    for brush in plat:
        bsp.add_brush(brush)
    door_face = bsp.face(SHADER['textures/synth/door'], -1,
                         [(16, -500, 0), (16, -400, 0), (16, -400, 128), (16, -500, 128)], (1, 0, 0), lm(0))
    plat_face = bsp.face(SHADER['textures/synth/door'], -1,
                         [(380, -100, 16), (460, -100, 16), (460, -20, 16), (380, -20, 16)], (0, 0, 1), lm(1))

    bounds = ((-528, -528, -16), (528, 528, 400))
    nodes, leafs, leafbrushes, leafsurfaces = build_tree(bsp, world, world_surfaces, bounds)
    clusters = 0
    for leaf in leafs:
        if leaf[0]:
            leaf.append((-1, -1))
        else:
            center = (leaf[1][0] + leaf[2][0]) / 2.0
            leaf.append((clusters, 0 if center < -170 else 1 if center < 170 else 2))
            clusters += 1

    models = [(bounds, 0, len(world_surfaces), 0, len(world)),
              ((door.mins, door.maxs), door_face, 1, first_model_brush, 1),
              (((380, -100, 0), (460, 60, 32)), plat_face, 1, first_model_brush + 1, 2)]

    entities = ('{\n"classname" "worldspawn"\n"message" "synthetic equivalence room"\n"gridsize" "%d %d %d"\n' % gridsize +
                '"remapshader" "textures/synth/door;textures/synth/wall"\n'
                '"vertexremapshader" "textures/synth/curve;textures/synth/floor"\n}\n'
                '{\n"classname" "info_player_deathmatch"\n"origin" "0 -200 24"\n"angle" "90"\n}\n'
                '{\n"classname" "func_door"\n"model" "*1"\n"angle" "90"\n}\n'
                '{\n"classname" "func_plat"\n"model" "*2"\n}\n'
                '{\n"classname" "light"\n"origin" "0 0 300"\n"light" "300"\n}\n')
    # the engine's light grid dimensions
    grid = 1
    for axis in range(3):
        origin = gridsize[axis] * math.ceil(bounds[0][axis] / float(gridsize[axis]))
        top = gridsize[axis] * math.floor(bounds[1][axis] / float(gridsize[axis]))
        grid *= int((top - origin) / gridsize[axis]) + 1
    cluster_bytes = ((clusters + 63) & ~63) >> 3
    rows = []
    for i in range(clusters):
        row = bytearray(bsp.random.bytes(cluster_bytes))
        row[i >> 3] |= 1 << (i & 7)
        for j in range(clusters, cluster_bytes * 8):
            row[j >> 3] &= ~(1 << (j & 7)) & 255
        rows.append(bytes(row))

    lumps = {}
    lumps[LUMP_ENTITIES] = entities.encode() + b'\0'
    lumps[LUMP_SHADERS] = b''.join(struct.pack('<64sii', n.encode(), s, c) for n, s, c in SHADERS)
    lumps[LUMP_PLANES] = b''.join(struct.pack('<4f', *n, d) for n, d in bsp.planes)
    lumps[LUMP_NODES] = b''.join(struct.pack('<3i3i3i', p, f, b, *[int(v) for v in mins], *[int(v) for v in maxs])
                                 for p, f, b, mins, maxs in nodes)
    lumps[LUMP_LEAFS] = b''.join(struct.pack('<2i3i3i4i', ca[0], ca[1], *[int(v) for v in mins],
                                             *[int(v) for v in maxs], fs, ns, fb, nb)
                                 for _, mins, maxs, fs, ns, fb, nb, ca in leafs)
    lumps[LUMP_LEAFSURFACES] = struct.pack('<%di' % len(leafsurfaces), *leafsurfaces)
    lumps[LUMP_LEAFBRUSHES] = struct.pack('<%di' % len(leafbrushes), *leafbrushes)
    lumps[LUMP_MODELS] = b''.join(struct.pack('<6f4i', *mb[0], *mb[1], fs, ns, fb, nb) for mb, fs, ns, fb, nb in models)
    lumps[LUMP_BRUSHES] = b''.join(struct.pack('<3i', *b) for b in bsp.brushes)
    lumps[LUMP_BRUSHSIDES] = b''.join(struct.pack('<2i', *s) for s in bsp.brushsides)
    lumps[LUMP_DRAWVERTS] = b''.join(struct.pack('<3f2f2f3f', *x, *s, *l, *n) + c for x, s, l, n, c in bsp.verts)
    lumps[LUMP_DRAWINDEXES] = struct.pack('<%di' % len(bsp.indexes), *bsp.indexes)
    lumps[LUMP_FOGS] = b''.join(struct.pack('<64sii', n.encode(), b, s) for n, b, s in bsp.fogs)
    lumps[LUMP_SURFACES] = b''.join(struct.pack('<12i3f9f2i', *s[:12], *s[12], *[v for vec in s[13] for v in vec], *s[14])
                                    for s in bsp.surfaces)
    lumps[LUMP_LIGHTMAPS] = bsp.random.bytes(128 * 128 * 3 * lightmaps)
    lumps[LUMP_LIGHTGRID] = bsp.random.bytes(grid * 8)
    lumps[LUMP_VISIBILITY] = struct.pack('<2i', clusters, cluster_bytes) + b''.join(rows) if clusters else b''

    header_size = 8 + 17 * 8
    body, directory = bytearray(), [None] * 17
    for lump in file_order:
        data = lumps[lump]
        directory[lump] = (header_size + len(body), len(data))
        body += data + b'\0' * ((4 - len(data) % 4) % 4)
    header = b'IBSP' + struct.pack('<i', 46) + b''.join(struct.pack('<2i', *entry) for entry in directory)
    return header + bytes(body)


# ---- models

MD3_IDENT, MD4_IDENT = b'IDP3', b'IDP4'


def name_bytes(text, size=64):
    return text.encode().ljust(size, b'\0')


def md3(name, frames, tags, surfaces, version=15):
    """An MD3 as q3data lays it out: header, frames, tags, then each surface's
    header, shaders, triangles, st and vertexes. frames are (mins, maxs,
    origin, radius, name), tags a list per frame of (name, origin, axis), and
    surfaces (name, shaders, triangles, st, vertexes per frame)."""
    num_tags = len(tags[0]) if tags else 0
    body = bytearray()
    for mins, maxs, origin, radius, frame_name in frames:
        body += struct.pack('<10f', *mins, *maxs, *origin, radius) + name_bytes(frame_name, 16)
    ofs_tags = 108 + len(body)
    for frame_tags in tags:
        for tag_name, origin, axis in frame_tags:
            body += name_bytes(tag_name) + struct.pack('<12f', *origin, *[v for row in axis for v in row])
    ofs_surfaces = 108 + len(body)
    for surface_name, shaders, triangles, st, vertexes in surfaces:
        data = bytearray()
        ofs_shaders = 108
        for index, shader in enumerate(shaders):
            data += name_bytes(shader) + struct.pack('<i', index)
        ofs_triangles = 108 + len(data)
        data += b''.join(struct.pack('<3i', *t) for t in triangles)
        ofs_st = 108 + len(data)
        data += b''.join(struct.pack('<2f', *uv) for uv in st)
        ofs_xyz = 108 + len(data)
        for frame in vertexes:
            data += b''.join(struct.pack('<3hH', *[int(round(c * 64)) for c in xyz], normal) for xyz, normal in frame)
        body += (MD3_IDENT + name_bytes(surface_name) +
                 struct.pack('<10i', 0, len(frames), len(shaders), len(st), len(triangles), ofs_triangles, ofs_shaders,
                             ofs_st, ofs_xyz, 108 + len(data)) + data)
    header = (MD3_IDENT + struct.pack('<i', version) + name_bytes(name) +
              struct.pack('<9i', 0, len(frames), num_tags, len(surfaces), 0, 108, ofs_tags, ofs_surfaces, 108 + len(body)))
    return header + bytes(body)


def frame_bounds(points, name):
    mins = [min(p[a] for p in points) for a in range(3)]
    maxs = [max(p[a] for p in points) for a in range(3)]
    origin = [(mins[a] + maxs[a]) / 2.0 for a in range(3)]
    radius = math.sqrt(sum((maxs[a] - origin[a]) ** 2 for a in range(3)))
    return (mins, maxs, origin, radius, name)


def axis(yaw):
    c, s = math.cos(yaw), math.sin(yaw)
    return ((c, s, 0.0), (-s, c, 0.0), (0.0, 0.0, 1.0))


def box_model(random, name, frames, half, tags, segments=1):
    """A box (and a lid) that breathes over the frames, with a tag at its foot
    and one on top that turns; segments=0 drops the lid, for a coarser LOD."""
    corners = [(x, y, z) for z in (0, 1) for y in (-1, 1) for x in (-1, 1)]
    faces = [(0, 2, 1), (1, 2, 3), (4, 5, 6), (5, 7, 6), (0, 1, 4), (1, 5, 4), (2, 6, 3), (3, 6, 7),
             (0, 4, 2), (2, 4, 6), (1, 3, 5), (3, 7, 5)]
    frame_list, tag_list, box_frames, lid_frames = [], [], [], []
    for f in range(frames):
        scale = half * (1.0 + 0.125 * f)
        box = [((x * scale, y * scale, z * scale * 2), random.next() & 0xffff) for x, y, z in corners]
        lid = [((x * scale * 0.5, y * scale * 0.5, scale * 2 + 4 + f), random.next() & 0xffff)
               for x, y in ((-1, -1), (1, -1), (-1, 1), (1, 1))]
        box_frames.append(box)
        lid_frames.append(lid)
        frame_list.append(frame_bounds([p for p, _ in box + (lid if segments else [])], 'frame%d' % f))
        tag_list.append([(tag, (0.0, 0.0, (scale * 2 + 4) * i), axis(0.25 * f * i)) for i, tag in enumerate(tags)])
    st = [((x + 1) / 2.0, (y + 1) / 2.0 + z) for x, y, z in corners]
    surfaces = [('Crate_1', ['models/synth/crate', 'models/synth/crate_dirty'], faces, st, box_frames)]
    if segments:
        surfaces.append(('lid', ['models/synth/noshader_lid'], [(0, 2, 1), (1, 2, 3)],
                         [(0, 0), (1, 0), (0, 1), (1, 1)], lid_frames))
    return md3(name, frame_list, tag_list, surfaces)


def tag_only_model(name, frames, tags):
    """A first-person hand as q3data writes it: no surfaces, cleared bounds
    (mins 99999, maxs -99999) and the radius that gives (#244)."""
    frame_list, tag_list = [], []
    for f in range(frames):
        frame_list.append(((99999.0,) * 3, (-99999.0,) * 3, (0.0, 0.0, 0.0), 173203.34375, 'hand%d' % f))
        tag_list.append([(tag, (f * 0.5 - 2.0, -2.75 - i * 0.125 * f, -8.34375 + i), axis(0.0625 * f + i))
                         for i, tag in enumerate(tags)])
    return md3(name, frame_list, tag_list, [])


def md4(name, frames, bones):
    """An MD4 with frames and bones and one LOD with no surfaces. Retail never
    swapped MD4 LOD and surface headers, so on big-endian hosts it could not
    load surfaces; a surface-free LOD reads the same in either byte order."""
    frame_size = 40 + 48 * bones
    ofs_names, ofs_frames = 100, 100 + 64 * bones
    ofs_lods = ofs_frames + frame_size * frames
    body = b''.join(name_bytes('bone%d' % b) for b in range(bones))
    for f in range(frames):
        body += struct.pack('<10f', -8.0 - f, -8.0, 0.0, 8.0, 8.0 + f, 32.0, -f * 0.5, f * 0.5, 16.0, 19.5 + f)
        for b in range(bones):
            c, s = math.cos(0.125 * f * (b + 1)), math.sin(0.125 * f * (b + 1))
            body += struct.pack('<12f', c, -s, 0.0, 1.0 * b, s, c, 0.0, 0.5 * f, 0.0, 0.0, 1.0, 8.0 * b)
    body += struct.pack('<3i', 0, 12, 12)
    return (MD4_IDENT + struct.pack('<i', 1) + name_bytes(name) +
            struct.pack('<7i', frames, bones, ofs_names, ofs_frames, 1, ofs_lods, 100 + len(body)) + body)


def models(seed=7):
    """{qpath: bytes}: a model with both LOD files, a tag-only hand, a
    one-frame head, an MD4 and a wrong-version MD3 both builds reject."""
    random = Random(seed)
    content = {
        'models/synth/crate.md3': box_model(random, 'models/synth/crate.md3', 4, 16.0, ['tag_floor', 'tag_top']),
        'models/synth/crate_1.md3': box_model(random, 'models/synth/crate_1.md3', 4, 16.0, ['tag_floor', 'tag_top']),
        'models/synth/crate_2.md3': box_model(random, 'models/synth/crate_2.md3', 4, 16.0, ['tag_floor', 'tag_top'],
                                              segments=0),
        'models/weapons2/synth/synth_hand.md3': tag_only_model('models/weapons2/synth/synth_hand.md3', 16,
                                                               ['tag_flash', 'tag_weapon', 'tag_barrel']),
        'models/players/synth/head.md3': box_model(random, 'models/players/synth/head.md3', 1, 6.0, ['tag_head']),
        'models/synth/skeleton.md4': md4('models/synth/skeleton.md4', 3, 2),
    }
    content['models/synth/version14.md3'] = md3('models/synth/version14.md3', [frame_bounds([(0, 0, 0), (1, 1, 1)], 'f')],
                                                [], [], version=14)
    return content


# ---- RoQ cinematics

ROQ_SIGNATURE, ROQ_QUAD_INFO, ROQ_CODEBOOK, ROQ_QUAD_VQ = 0x1084, 0x1001, 0x1002, 0x1011
ZA_SOUND_MONO, ZA_SOUND_STEREO = 0x1020, 0x1021


def roq_chunk(kind, data, arg=0):
    return struct.pack('<HIH', kind, len(data), arg) + data


def roq_codebook(random, two, four, arg=None):
    """2x2 entries (four Y, then U and V) and 4x4 entries (four 2x2 indexes)."""
    data = random.bytes(two * 6) + bytes(random.next() % two for _ in range(four * 4))
    if arg is None:
        arg = ((two & 255) << 8) | (four & 255)
    return roq_chunk(ROQ_CODEBOOK, data, arg)


def roq_frame(random, width, height, plan, offset=(0, 0)):
    """A VQ frame: for each 8x8 block in the decoder's order (16x16 blocks in
    rows, their four 8x8 blocks, each followed by its four 4x4 blocks), plan
    picks skip, motion, vq or split, and a split picks for each 4x4 block. The
    2-bit codes go eight to a little-endian word, read just before the
    arguments of its first code. Motion vectors stay inside the frame."""
    xoff, yoff = offset
    codes = []

    def motion(x, y, size):
        mx = max(-x, min(width - size - x, random.next() % 7 - 3))
        my = max(-y, min(height - size - y, random.next() % 7 - 3))
        return [((8 - xoff - mx) << 4) | (8 - yoff - my)]

    for y16 in range(0, height, 16):
        for x16 in range(0, width, 16):
            for dx, dy in ((0, 0), (8, 0), (0, 8), (8, 8)):
                x, y = x16 + dx, y16 + dy
                kind = plan(random, 8)
                if kind == 'split':
                    codes.append((3, []))
                    for cx, cy in ((0, 0), (4, 0), (0, 4), (4, 4)):
                        child = plan(random, 4)
                        if child == 'skip':
                            codes.append((0, []))
                        elif child == 'motion':
                            codes.append((1, motion(x + cx, y + cy, 4)))
                        elif child == 'vq':
                            codes.append((2, [random.next() & 255]))
                        else:
                            codes.append((3, [random.next() & 255 for _ in range(4)]))
                elif kind == 'skip':
                    codes.append((0, []))
                elif kind == 'motion':
                    codes.append((1, motion(x, y, 8)))
                else:
                    codes.append((2, [random.next() & 255]))
    data = bytearray()
    for i, (_, arguments) in enumerate(codes):
        if i % 8 == 0:
            word = 0
            for j, (code, _) in enumerate(codes[i:i + 8]):
                word |= code << (14 - 2 * j)
            data += struct.pack('<H', word)
        data += bytes(arguments)
    return roq_chunk(ROQ_QUAD_VQ, bytes(data), ((xoff & 255) << 8) | (yoff & 255))


def chooser(weights):
    """A plan: a block kind drawn from {kind: weight}; 4x4 blocks never split
    further, so a split there is four 2x2 entries."""
    kinds = sorted(weights)
    total = sum(weights.values())

    def plan(random, size):
        pick = random.next() % total
        for kind in kinds:
            if pick < weights[kind]:
                return '2x2' if kind == 'split' and size == 4 else kind
            pick -= weights[kind]
    return plan


def roq_movie(seed=11, width=512, height=256):
    """A 512x256 movie laid out as id's encoder writes them: sound before the
    info chunk and the first frame, codebooks between frames, mono and stereo
    sound, motion with and without a mean offset, and a codebook of 2x2
    entries only with argument 0 (#247: retail idlogo.RoQ has one), after
    which frames use only 2x2 entries and motion, as retail's do. The first
    chunk has the info chunk's 8 bytes, since retail's end-of-file count
    depends on it; it ends with a frame, which retail never decoded (it
    counted the last chunk as read before reading it)."""
    random = Random(seed)
    first = chooser({'vq': 6, 'split': 2})
    mixed = chooser({'skip': 2, 'motion': 3, 'vq': 2, 'split': 3})
    after_2x2_only = chooser({'skip': 2, 'motion': 3, 'split': 3})
    chunks = [
        roq_chunk(ZA_SOUND_STEREO, random.bytes(8), 0x1020),
        roq_chunk(ROQ_QUAD_INFO, struct.pack('<4H', width, height, 8, 4)),
        roq_chunk(ZA_SOUND_STEREO, random.bytes(64), 0x2010),
        roq_codebook(random, 256, 256, arg=0),
        roq_frame(random, width, height, first),
        roq_chunk(ZA_SOUND_MONO, random.bytes(100), 0x0400),
        roq_frame(random, width, height, mixed),
        roq_codebook(random, 16, 32),
        roq_frame(random, width, height, chooser({'motion': 3, 'vq': 2, 'split': 2}), offset=(1, -1)),
        roq_chunk(ZA_SOUND_STEREO, random.bytes(200), 0x3344),
        roq_chunk(ROQ_CODEBOOK, random.bytes(256 * 6), 0),
        roq_frame(random, width, height, after_2x2_only),
        roq_chunk(ZA_SOUND_MONO, random.bytes(50), 0x7f00),
        roq_frame(random, width, height, after_2x2_only, offset=(-2, 2)),
    ]
    return struct.pack('<HIH', ROQ_SIGNATURE, 0xffffffff, 30) + b''.join(chunks)


# ---- bot chat files, in the syntax of the botlib's loaders (written for this
# test). syn.c lengthens words as #245's retail lines needed (I'm, who's, rl);
# a chat file includes a file through a doubled separator (PC_ConvertPath).

BOTFILES = {
    'botfiles/syn.h': '''
#define CONTEXT_ALL\t\t\t0xFFFFFFFF
#define CONTEXT_NORMAL\t\t\t1
#define CONTEXT_NEARBYITEM\t\t2
#define CONTEXT_CTFREDTEAM\t\t4
#define CONTEXT_REPLY\t\t\t16
#define CONTEXT_NAMES\t\t\t1024
''',
    'botfiles/match.h': '''
#define EC "\\x19"
#define MTCONTEXT_MISC 2
#define MTCONTEXT_REPLYCHAT 128
#define MTCONTEXT_CTF 256
#define MSG_STARTTEAMLEADERSHIP 8
#define MSG_WHOISTEAMLAEDER 10
#define MSG_GETITEM 24
#define MSG_KILL 25
#define MSG_RETURNFLAG 27
#define MSG_CHATALL 200
#define MSG_CHATTEAM 201
#define MSG_CHATTELL 202
#define ST_I 128
#define ST_TEAM 32768
#define NETNAME 0
#define FLAG 1
#define MESSAGE 2
#define ITEM 3
#define TEAMMATE 4
#define ENEMY 4
''',
    'botfiles/syn.c': '''// synonyms: the first of each list replaces the others
#include "syn.h"

CONTEXT_NORMAL
{
\t[("I am", 1), ("I'm", 0), ("im", 0)]
\t[("who is", 1), ("who's", 0)]
\t[("you are", 1), ("you're", 0), ("youre", 0)]
\t[("hello", 2), ("hi", 1), ("hey", 0.5)]
\t[("team leader", 1), ("leader", 0)]
\tCONTEXT_NEARBYITEM
\t{
\t\t[("Rocket Launcher", 1), ("rl", 0), ("rocket", 0), ("launcher", 0)]
\t\t[("Quad Damage", 1), ("quad", 0)]
\t}
}
CONTEXT_CTFREDTEAM
{
\t[("red flag", 1), ("our flag", 0)]
}
CONTEXT_NAMES
{
\t[("Sarge", 1), ("sarg", 0)]
}
CONTEXT_REPLY
{
\t[("you", 1), ("me", 0)]
\t[("your", 1), ("my", 0)]
}
''',
    'botfiles/rnd.c': '''// random strings, one of which a chat line names
greeting = {
\t"hello";
\t"hi there";
\t"good ", daytime;
}
daytime = { "day"; "evening"; }
curse = { "darn"; "blast"; "rats"; }
''',
    'botfiles/match.c': '''#include "match.h"

MTCONTEXT_REPLYCHAT
{
\tEC"(", NETNAME, ")"EC": ", MESSAGE = (MSG_CHATTEAM, ST_TEAM);
\tEC"[", NETNAME, "]"EC": ", MESSAGE = (MSG_CHATTELL, 0);
\tNETNAME, EC": ", MESSAGE = (MSG_CHATALL, 0);
}
MTCONTEXT_MISC
{
\tNETNAME, EC": I am the team leader" = (MSG_STARTTEAMLEADERSHIP, ST_I);
\tNETNAME, EC": who is the team leader" | EC": who is leader" = (MSG_WHOISTEAMLAEDER, 0);
\tNETNAME, EC": ", TEAMMATE, " you are the team leader" = (MSG_STARTTEAMLEADERSHIP, 0);
\tNETNAME, EC": get the " | EC": get ", ITEM = (MSG_GETITEM, 0);
\tNETNAME, EC": kill ", ENEMY, " now" | "" = (MSG_KILL, 0);
}
MTCONTEXT_CTF
{
\tNETNAME, EC": return the " | EC": return ", FLAG = (MSG_RETURNFLAG, 0);
}
''',
    'botfiles/rchat.c': '''// reply chats: [keys] = priority { replies }; 7 is the sender, 6 the bot
["hello", "hi"] = 5
{
\t"hello ", 7, "!";
\tgreeting, " to you";
\t"hi";
}
[&"leader", "team", "lead"] = 6
{
\t"nobody leads me, ", 7;
\t"lead on";
}
[name, "stupid"] = 8
{
\t"I am not stupid, ", 7;
}
[male, "dude"] = 3 { "yes dude"; }
[female, "dude"] = 3 { "never"; }
[("I hate ", 0), !"you"] = 7
{
\t"why do you hate ", 0, "?";
\t"I like ", 0, ", ", curse;
}
[<"Synth", "Sarge">, "bot"] = 2 { "I am no bot"; }
["rocket launcher", "quad damage"] = 4 { "you wish"; "mine, ", 6; }
''',
    'botfiles/synth/teamplay.h': '''type "team_leader"
{
\t"I lead, follow me";
\t"follow ", 0;
}
''',
    'botfiles/bots/synth_t.c': '''// chat lines: 0 to 7 are the caller's variables, names are random strings
#include "syn.h"

chat "synth"
{
\t#include "synth//teamplay.h"
\ttype "game_enter"
\t{
\t\t"hello ", 0, "!";
\t\tgreeting, ", ", 0;
\t\t"hi all, I'm here";
\t}
\ttype "death_rail"
\t{
\t\t"nice shot, ", 0;
\t\t"I'm dead, ", curse, "!~";
\t}
\ttype "kill_quad" { "the quad helps, ", 3; }
}
chat "other"
{
\ttype "game_enter" { "another bot is here with ", 2; }
}
''',
    # a chat file both builds reject: a message without its semicolon
    'botfiles/bots/broken_t.c': '''chat "broken"
{
\ttype "game_enter"
\t{
\t\t"no semicolon"
\t}
}
''',
}


# ---- images as the stock tools write them: TGA (raw, run-length, gray), an
# 8-bit PCX, Windows BMPs, and JPEGs from a small encoder here (the standard
# library has none). Pixels are (r, g, b, a), top row first.

def picture(width, height, seed):
    random = Random(seed)
    rows = []
    for y in range(height):
        row = []
        for x in range(width):
            # gradients, a hard edge and some noise, with runs for RLE
            r = (x * 255 // max(width - 1, 1)) if x < width - 2 else 200
            g = (y * 255 // max(height - 1, 1))
            b = 255 - r if (x // 4 + y) % 3 else 0
            a = 255 if (x + y) % 5 else (x * 40 + y * 7) & 255
            if random.next() % 7 == 0:
                g = random.next() & 255
            row.append((r, g, b, a))
        rows.append(row)
    return rows


def tga(rows, depth, rle=False, gray=False, top_down=False, ident=b'', image_type=None, colormap=0):
    height, width = len(rows), len(rows[0])
    if image_type is None:
        image_type = 3 if gray else 10 if rle else 2
    data = struct.pack('<BBBHHBHHHHBB', len(ident), colormap, image_type, 0, 256 if colormap else 0,
                       24 if colormap else 0, 0, 0, width, height, depth, (0x20 if top_down else 0) | (8 if depth == 32 else 0))
    data += ident

    def pixel(p):
        if gray:
            return bytes([p[0]])
        return bytes([p[2], p[1], p[0]] + ([p[3]] if depth == 32 else []))

    # the file's first row is the bottom one unless the header says otherwise
    stream = [pixel(p) for row in (rows if top_down else rows[::-1]) for p in row]
    if not rle:
        return data + b''.join(stream)
    # packets as long as allowed, across row ends as id's tools wrote them, and
    # the last pixel as a run of 128, past the image, which ends it
    out, i, last = [], 0, len(stream) - 1
    while i < last:
        run = 1
        while i + run < last and run < 128 and stream[i + run] == stream[i]:
            run += 1
        if run > 1:
            out.append(bytes([0x80 | (run - 1)]) + stream[i])
            i += run
            continue
        raw = 1
        while i + raw < last and raw < 128 and stream[i + raw] != stream[i + raw - 1]:
            raw += 1
        out.append(bytes([raw - 1]) + b''.join(stream[i:i + raw]))
        i += raw
    return data + b''.join(out) + bytes([0xff]) + stream[last]


def pcx(rows, seed):
    height, width = len(rows), len(rows[0])
    random = Random(seed)
    palette = [(random.next() & 255, random.next() & 255, random.next() & 255) for _ in range(256)]
    indexes = [[(p[0] // 32 * 8 + p[1] // 64) * 2 % 256 if x % 6 else 0xc5 for x, p in enumerate(row)]
               for row in rows]
    header = struct.pack('<BBBBHHHHHH', 0x0a, 5, 1, 8, 0, 0, width - 1, height - 1, 72, 72)
    header += bytes(48) + struct.pack('<BBHH', 0, 1, width, 1) + bytes(58)
    out = bytearray()
    for row in indexes:
        x = 0
        # a run never passes the row's end, as id's tools wrote them
        while x < width:
            run = 1
            while x + run < width and run < 63 and row[x + run] == row[x]:
                run += 1
            if run > 1 or row[x] >= 0xc0:
                out += bytes([0xc0 | run, row[x]])
            else:
                out.append(row[x])
            x += run
    return header + bytes(out) + b'\x0c' + bytes(c for color in palette for c in color)


def bmp(rows, depth, image_size=True):
    height, width = len(rows), len(rows[0])
    palette = b''
    if depth == 8:
        palette = b''.join(bytes([(i * 7) & 255, (i * 3) & 255, i, 0]) for i in range(256))
        pixels = b''.join(bytes((p[0] ^ p[1]) & 255 for p in row) for row in rows[::-1])
    else:
        pixels = b''.join(bytes(c for p in row for c in ([p[2], p[1], p[0]] + ([p[3]] if depth == 32 else [])))
                          for row in rows[::-1])
    # widths with no row padding: retail's LoadBMP ignored it
    assert len(pixels) == width * height * depth // 8 and (width * depth // 8) % 4 == 0
    offset = 54 + len(palette)
    dib = struct.pack('<IiiHHIIiiII', 40, width, height, 1, depth, 0, len(pixels) if image_size else 0,
                      2835, 2835, 0, 0)
    return b'BM' + struct.pack('<IHHI', offset + len(pixels), 0, 0, offset) + dib + palette + pixels


# the natural index of each zigzag position
ZIGZAG = sorted(range(64), key=lambda i: (i // 8 + i % 8, i // 8 if (i // 8 + i % 8) % 2 else i % 8))


def jpeg(rows, gray=False, progressive=False):
    """A JFIF JPEG, 4:4:4, with flat Huffman tables that hold every symbol."""
    height, width = len(rows), len(rows[0])
    quant = [1 + (i // 8 + i % 8) * 2 for i in range(64)]
    dc_symbols = list(range(12))
    ac_symbols = [0x00, 0xf0] + [run << 4 | size for run in range(16) for size in range(1, 11)]

    def codes(length, symbols):
        return {symbol: (index, length) for index, symbol in enumerate(symbols)}
    dc_codes, ac_codes = codes(4, dc_symbols), codes(8, ac_symbols)

    def plane(channel):
        out = []
        for y in range(0, height, 8):
            for x in range(0, width, 8):
                block = []
                for v in range(8):
                    for u in range(8):
                        r, g, b, _ = rows[min(y + v, height - 1)][min(x + u, width - 1)]
                        value = [0.299 * r + 0.587 * g + 0.114 * b,
                                 -0.168736 * r - 0.331264 * g + 0.5 * b + 128,
                                 0.5 * r - 0.418688 * g - 0.081312 * b + 128][channel]
                        block.append(value - 128)
                coefficients = []
                for i in range(64):
                    fv, fu = i // 8, i % 8
                    total = sum(block[v * 8 + u] * math.cos((2 * u + 1) * fu * math.pi / 16) *
                                math.cos((2 * v + 1) * fv * math.pi / 16) for v in range(8) for u in range(8))
                    scale = (math.sqrt(0.5) if fu == 0 else 1) * (math.sqrt(0.5) if fv == 0 else 1) / 4
                    coefficients.append(int(round(total * scale / quant[i])))
                out.append([coefficients[ZIGZAG[k]] for k in range(64)])
        return out
    planes = [plane(c) for c in ([0] if gray else [0, 1, 2])]

    class Bits:
        def __init__(self):
            self.out, self.value, self.count = bytearray(), 0, 0

        def put(self, value, count):
            for bit in range(count - 1, -1, -1):
                self.value = self.value << 1 | (value >> bit & 1)
                self.count += 1
                if self.count == 8:
                    self.out.append(self.value)
                    if self.value == 0xff:
                        self.out.append(0)
                    self.value = self.count = 0

        def finish(self):
            if self.count:
                self.put((1 << (8 - self.count)) - 1, 8 - self.count)
            return bytes(self.out)

    def magnitude(value):
        size = abs(value).bit_length()
        return size, value if value >= 0 else value + (1 << size) - 1

    def dc(bits, value, previous):
        size, extra = magnitude(value - previous)
        bits.put(*dc_codes[size])
        bits.put(extra, size)

    def ac(bits, block):
        zeros = 0
        last = max([k for k in range(1, 64) if block[k]] or [0])
        for k in range(1, last + 1):
            if not block[k]:
                zeros += 1
                continue
            while zeros > 15:
                bits.put(*ac_codes[0xf0])
                zeros -= 16
            size, extra = magnitude(block[k])
            bits.put(*ac_codes[zeros << 4 | size])
            bits.put(extra, size)
            zeros = 0
        if last < 63:
            bits.put(*ac_codes[0x00])  # end of block, or a band's EOB run of 1

    def segment(marker, payload):
        return struct.pack('>BBH', 0xff, marker, len(payload) + 2) + payload

    count = len(planes)
    data = b'\xff\xd8' + segment(0xe0, b'JFIF\0\x01\x01\0\0\x01\0\x01\0\0')
    data += segment(0xdb, b'\0' + bytes(quant[ZIGZAG[k]] for k in range(64)))
    data += segment(0xc2 if progressive else 0xc0, struct.pack('>BHHB', 8, height, width, count) +
                    b''.join(struct.pack('>BBB', c + 1, 0x11, 0) for c in range(count)))
    data += segment(0xc4, b'\x00' + bytes(12 if n == 4 else 0 for n in range(1, 17)) + bytes(dc_symbols) +
                    b'\x10' + bytes(len(ac_symbols) if n == 8 else 0 for n in range(1, 17)) + bytes(ac_symbols))

    def scan(components, start, end, blocks):
        header = bytes([len(components)]) + b''.join(bytes([c + 1, 0x00]) for c in components)
        bits, previous = Bits(), [0] * count
        for index in range(len(planes[0])):
            for c in components:
                block = planes[c][index]
                if start == 0:
                    dc(bits, block[0], previous[c])
                    previous[c] = block[0]
                if blocks:
                    ac(bits, block)
        return segment(0xda, header + bytes([start, end, 0])) + bits.finish()
    if progressive:
        # the DC scan of every component, then each one's AC band
        data += scan(range(count), 0, 0, False)
        for c in range(count):
            data += scan([c], 1, 63, True)
    else:
        data += scan(range(count), 0, 63, True)
    return data + b'\xff\xd9'


def images(seed=13):
    files = {
        'textures/synth/raw24.tga': tga(picture(12, 6, seed), 24, ident=b'synth'),
        'textures/synth/raw32.tga': tga(picture(8, 8, seed + 1), 32),
        'textures/synth/rle32.tga': tga([[(9, 9, 9, 128)] * 5 + p[5:] for p in picture(16, 8, seed + 2)], 32, rle=True),
        'textures/synth/rle24.tga': tga([[(40, 50, 60, 255)] * 10] * 2 + picture(10, 3, seed + 3), 24, rle=True),
        # a top-down origin both builds warn about and do not flip
        'sprites/synth/topdown.tga': tga(picture(4, 4, seed + 4), 24, top_down=True),
        'gfx/synth/gray.tga': tga(picture(8, 4, seed + 5), 8, gray=True),
        # a colormapped TGA, which neither build loads
        'textures/synth/colormap.tga': tga(picture(4, 2, seed + 6), 8, gray=True, image_type=1, colormap=1),
        'gfx/synth/palette.pcx': pcx(picture(16, 8, seed + 7), seed + 7),
        'models/synth/skin24.bmp': bmp(picture(8, 4, seed + 8), 24),
        'models/synth/skin32.bmp': bmp(picture(6, 3, seed + 9), 32, image_size=False),
        'menu/synth/indexed.bmp': bmp(picture(8, 4, seed + 10), 8),
        # a levelshot, as shaders name it: by its .tga name
        'levelshots/synth_room.jpg': jpeg(picture(16, 16, seed + 11)),
        'textures/synth/edge.jpg': jpeg(picture(20, 12, seed + 12)),
        # libjpeg 6 as both trees build it reads neither progressive JPEGs nor,
        # in retail's LoadJPG, grayscale ones
        'textures/synth/progressive.jpg': jpeg(picture(16, 8, seed + 13), progressive=True),
        'textures/synth/gray.jpg': jpeg(picture(8, 8, seed + 14), gray=True),
    }
    files['textures/synth/edge.tga'] = files['textures/synth/raw24.tga']
    return files


def write_paks(directory):
    """pak0.pk3 and pak1.pk3; returns the qpaths of the maps that should win."""
    os.makedirs(directory, exist_ok=True)
    maps = {
        'maps/synth_room.bsp': room(1),
        'maps/synth_flarefog.bsp': room(2, fogs=False, flare_fog=0),
        # retail made the second lightmap from the 48 KB after the one there
        # is, so they have to be in the file: first, and a finer light grid
        'maps/synth_onelightmap.bsp': room(3, lightmaps=1, gridsize=(32, 32, 64), file_order=(LUMP_LIGHTMAPS,) + tuple(
            lump for lump in FILE_ORDER if lump != LUMP_LIGHTMAPS)),
    }
    with zipfile.ZipFile(os.path.join(directory, 'pak0.pk3'), 'w', zipfile.ZIP_DEFLATED) as pak:
        # replaced by pak1's copy; both builds would reject this one, differently
        pak.writestr('maps/synth_room.bsp', b'IBSP' + struct.pack('<i', 45) + b'\0' * 136)
        pak.writestr('maps/synth_flarefog.bsp', maps['maps/synth_flarefog.bsp'])
        # a map both builds reject
        pak.writestr('maps/synth_version45.bsp', b'IBSP' + struct.pack('<i', 45) + b'\0' * 136)
        pak.writestr('levelshots/', b'')
    with zipfile.ZipFile(os.path.join(directory, 'pak1.pk3'), 'w', zipfile.ZIP_DEFLATED) as pak:
        pak.writestr('maps/synth_room.bsp', maps['maps/synth_room.bsp'])
        pak.writestr('maps/synth_onelightmap.bsp', maps['maps/synth_onelightmap.bsp'])
        for qpath, data in sorted(models().items()):
            pak.writestr(qpath, data)
        pak.writestr('video/synth_movie.roq', roq_movie())
        for qpath, text in sorted(BOTFILES.items()):
            pak.writestr(qpath, text.lstrip('\n').encode())
        for qpath, data in sorted(images().items()):
            pak.writestr(qpath, data)
    return sorted(maps) + ['maps/synth_version45.bsp']


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    print('\n'.join(write_paks(sys.argv[1])))
