#!/usr/bin/env python3
"""Erzeugt die mitgelieferten Platzhalter-Assets in assets/base:

  textures/*.png        kleine, kachelbare Texturen
  models/character.glb  Figur mit Skelett und Animationen (glTF 2.0, alles in einer Datei)
  maps/arena01.map      Karte als Textdatei

Nur Python-Standardbibliothek. Aufruf aus dem Projektordner:  python3 tools/gen_assets.py

Eigene Inhalte brauchen dieses Skript nicht: einfach Dateien in packs/<name>/ legen
(z.B. packs/mein-skin/textures/ground.png), sie ueberschreiben die Dateien aus assets/base.
"""

import json
import math
import os
import struct
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BASE = os.path.join(ROOT, "assets", "base")


# --------------------------------------------------------------------------------------------
# PNG
# --------------------------------------------------------------------------------------------
def png_bytes(width, height, rgba):
    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    raw = bytearray()
    for y in range(height):
        raw.append(0)
        raw.extend(rgba[y * width * 4:(y + 1) * width * 4])
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def hash2(x, y, seed):
    h = (x * 374761393 + y * 668265263 + seed * 1442695041) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0


def make_texture(size, fn):
    px = bytearray()
    for y in range(size):
        for x in range(size):
            r, g, b = fn(x, y)
            px.extend((max(0, min(255, int(r))), max(0, min(255, int(g))), max(0, min(255, int(b))), 255))
    return png_bytes(size, size, bytes(px))


def tex_ground(x, y):
    n = hash2(x, y, 1)
    base = 118 + n * 20
    line = 1 if (x % 32 == 0 or y % 32 == 0) else 0
    v = base - line * 28
    return v * 0.80, v * 1.00, v * 0.78


def tex_wall(x, y):
    n = hash2(x // 2, y // 2, 2)
    v = 150 + n * 25
    if y % 32 in (0, 1) or x % 64 in (0, 1):
        v -= 35
    return v, v * 1.0, v * 1.04


def tex_crate(x, y):
    n = hash2(x, y // 4, 3)
    v = 150 + n * 40
    edge = min(x, y, 63 - x, 63 - y)
    if edge < 4:
        v *= 0.62
    elif abs(x - y) < 2 or abs(x + y - 63) < 2:
        v *= 0.78
    return v * 1.0, v * 0.74, v * 0.44


def tex_metal(x, y):
    n = hash2(x, y, 4)
    v = 125 + n * 18 + (10 if (x // 8 + y // 8) % 2 == 0 else 0)
    return v * 0.88, v * 0.93, v


def tex_character(x, y):
    # helle Basis, damit die Spielerfarbe (Tint) gut zu sehen ist
    n = hash2(x, y, 5)
    v = 225 + n * 25
    if x in (0, 15) or y in (0, 15):
        v -= 45
    return v, v, v


def write_textures():
    out = os.path.join(BASE, "textures")
    os.makedirs(out, exist_ok=True)
    for name, size, fn in [("ground", 64, tex_ground), ("wall", 64, tex_wall), ("crate", 64, tex_crate),
                           ("metal", 64, tex_metal)]:
        with open(os.path.join(out, name + ".png"), "wb") as f:
            f.write(make_texture(size, fn))


# --------------------------------------------------------------------------------------------
# glTF / GLB
# --------------------------------------------------------------------------------------------
class GltfBuilder:
    def __init__(self):
        self.bin = bytearray()
        self.views = []
        self.accessors = []

    def _pad(self):
        while len(self.bin) % 4:
            self.bin.append(0)

    def view(self, data, target=None):
        self._pad()
        v = {"buffer": 0, "byteOffset": len(self.bin), "byteLength": len(data)}
        if target:
            v["target"] = target
        self.bin.extend(data)
        self.views.append(v)
        return len(self.views) - 1

    def accessor(self, data, comp, count, typ, target=None, minmax=False, normalized=False, values=None):
        a = {"bufferView": self.view(data, target), "componentType": comp, "count": count, "type": typ}
        if normalized:
            a["normalized"] = True
        if minmax and values:
            n = len(values[0])
            a["min"] = [min(v[i] for v in values) for i in range(n)]
            a["max"] = [max(v[i] for v in values) for i in range(n)]
        self.accessors.append(a)
        return len(self.accessors) - 1


FLOAT, UBYTE, UINT, USHORT = 5126, 5121, 5125, 5123


def quat_x(deg):
    h = math.radians(deg) / 2
    return [math.sin(h), 0.0, 0.0, math.cos(h)]


def quat_z(deg):
    h = math.radians(deg) / 2
    return [0.0, 0.0, math.sin(h), math.cos(h)]


def quat_y(deg):
    h = math.radians(deg) / 2
    return [0.0, math.sin(h), 0.0, math.cos(h)]


def quat_mul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return [aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz]


IDENT = [0.0, 0.0, 0.0, 1.0]


def build_character():
    # Gelenke: Name, Eltern-Index, Weltposition der Gelenk-Achse (Bindepose)
    joints = [
        ("hips", -1, (0.0, 0.95, 0.0)),
        ("spine", 0, (0.0, 1.15, 0.0)),
        ("head", 1, (0.0, 1.50, 0.0)),
        ("armL", 1, (-0.32, 1.45, 0.0)),
        ("armR", 1, (0.32, 1.45, 0.0)),
        ("legL", 0, (-0.13, 0.90, 0.0)),
        ("legR", 0, (0.13, 0.90, 0.0)),
    ]
    # Boxen: Gelenk, Mittelpunkt (Welt), Groesse
    boxes = [
        (0, (0.0, 0.97, 0.0), (0.42, 0.24, 0.26)),
        (1, (0.0, 1.28, 0.0), (0.50, 0.55, 0.28)),
        (2, (0.0, 1.68, 0.0), (0.30, 0.30, 0.30)),
        (2, (0.0, 1.66, 0.17), (0.08, 0.08, 0.07)),  # Nase: zeigt nach +z (vorne)
        (3, (-0.32, 1.10, 0.0), (0.14, 0.70, 0.14)),
        (4, (0.32, 1.10, 0.0), (0.14, 0.70, 0.14)),
        (5, (-0.13, 0.45, 0.0), (0.17, 0.90, 0.20)),
        (6, (0.13, 0.45, 0.0), (0.17, 0.90, 0.20)),
    ]

    pos, nor, uv, jnt, wgt, idx = [], [], [], [], [], []
    faces = [((0, 0, 1), (1, 0, 0), (0, 1, 0)), ((0, 0, -1), (-1, 0, 0), (0, 1, 0)),
             ((1, 0, 0), (0, 0, -1), (0, 1, 0)), ((-1, 0, 0), (0, 0, 1), (0, 1, 0)),
             ((0, 1, 0), (1, 0, 0), (0, 0, -1)), ((0, -1, 0), (1, 0, 0), (0, 0, 1))]
    corners = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    uvs = [(0, 0), (1, 0), (1, 1), (0, 1)]
    for joint, c, s in boxes:
        for n, u, v in faces:
            base = len(pos)
            for (cu, cv), t in zip(corners, uvs):
                p = [c[i] + 0.5 * s[i] * (n[i] + u[i] * cu + v[i] * cv) for i in range(3)]
                pos.append(p)
                nor.append(list(map(float, n)))
                uv.append(list(map(float, t)))
                jnt.append([joint, 0, 0, 0])
                wgt.append([1.0, 0.0, 0.0, 0.0])
            idx.extend([base, base + 1, base + 2, base, base + 2, base + 3])

    b = GltfBuilder()

    def pack(fmt, rows):
        return b"".join(struct.pack("<" + fmt, *r) for r in rows)

    a_pos = b.accessor(pack("3f", pos), FLOAT, len(pos), "VEC3", 34962, True, values=pos)
    a_nor = b.accessor(pack("3f", nor), FLOAT, len(nor), "VEC3", 34962)
    a_uv = b.accessor(pack("2f", uv), FLOAT, len(uv), "VEC2", 34962)
    a_jnt = b.accessor(pack("4B", jnt), UBYTE, len(jnt), "VEC4", 34962)
    a_wgt = b.accessor(pack("4f", wgt), FLOAT, len(wgt), "VEC4", 34962)
    a_idx = b.accessor(pack("H", [(i,) for i in idx]), USHORT, len(idx), "SCALAR", 34963)

    # Inverse Bind-Matrizen (spaltenweise, nur Verschiebung)
    ibm = []
    for _, _, p in joints:
        ibm.extend([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -p[0], -p[1], -p[2], 1])
    a_ibm = b.accessor(struct.pack("<%df" % len(ibm), *ibm), FLOAT, len(joints), "MAT4")

    # Animationen
    samplers_all = []
    channels_all = []

    def anim(name, tracks, duration):
        # tracks: Liste (joint, path, [(zeit, wert)])
        samplers, channels = [], []
        for joint, path, keys in tracks:
            times = [(k[0],) for k in keys]
            vals = [k[1] for k in keys]
            comps = 4 if path == "rotation" else 3
            a_in = b.accessor(pack("f", times), FLOAT, len(times), "SCALAR", None, True, values=times)
            a_out = b.accessor(pack("%df" % comps, vals), FLOAT, len(vals), "VEC4" if comps == 4 else "VEC3")
            samplers.append({"input": a_in, "output": a_out, "interpolation": "LINEAR"})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": 1 + joint, "path": path}})
        return {"name": name, "samplers": samplers, "channels": channels}

    def rot(joint, keys):
        return (joint, "rotation", keys)

    def trans(joint, keys):
        return (joint, "translation", keys)

    HIPS, SPINE, HEAD, ARML, ARMR, LEGL, LEGR = range(7)
    hip_t = joints[0][2]
    spine_t = (0.0, 0.20, 0.0)

    swing = 38
    arm_swing = 32
    run = anim("run", [
        rot(LEGL, [(0.0, quat_x(swing)), (0.15, IDENT), (0.3, quat_x(-swing)), (0.45, IDENT), (0.6, quat_x(swing))]),
        rot(LEGR, [(0.0, quat_x(-swing)), (0.15, IDENT), (0.3, quat_x(swing)), (0.45, IDENT), (0.6, quat_x(-swing))]),
        rot(ARML, [(0.0, quat_x(-arm_swing)), (0.15, IDENT), (0.3, quat_x(arm_swing)), (0.45, IDENT), (0.6, quat_x(-arm_swing))]),
        rot(ARMR, [(0.0, quat_x(arm_swing)), (0.15, IDENT), (0.3, quat_x(-arm_swing)), (0.45, IDENT), (0.6, quat_x(arm_swing))]),
        rot(SPINE, [(0.0, quat_x(8)), (0.6, quat_x(8))]),
        trans(HIPS, [(0.0, hip_t), (0.15, (hip_t[0], hip_t[1] - 0.04, hip_t[2])), (0.3, hip_t),
                     (0.45, (hip_t[0], hip_t[1] - 0.04, hip_t[2])), (0.6, hip_t)]),
    ], 0.6)

    idle = anim("idle", [
        rot(SPINE, [(0.0, IDENT), (1.0, quat_x(2.5)), (2.0, IDENT)]),
        rot(ARML, [(0.0, quat_z(-3)), (1.0, quat_z(-6)), (2.0, quat_z(-3))]),
        rot(ARMR, [(0.0, quat_z(3)), (1.0, quat_z(6)), (2.0, quat_z(3))]),
        rot(HEAD, [(0.0, IDENT), (1.0, quat_x(-2)), (2.0, IDENT)]),
    ], 2.0)

    jump = anim("jump", [
        rot(ARML, [(0.0, quat_x(-130)), (0.5, quat_x(-150))]),
        rot(ARMR, [(0.0, quat_x(-130)), (0.5, quat_x(-150))]),
        rot(LEGL, [(0.0, quat_x(-35)), (0.5, quat_x(-25))]),
        rot(LEGR, [(0.0, quat_x(20)), (0.5, quat_x(30))]),
        rot(SPINE, [(0.0, quat_x(-6)), (0.5, quat_x(-6))]),
    ], 0.5)

    attack = anim("attack", [
        rot(ARMR, [(0.0, quat_x(70)), (0.12, quat_x(-135)), (0.22, quat_x(-60)), (0.4, IDENT)]),
        rot(ARML, [(0.0, quat_x(-20)), (0.2, quat_x(-30)), (0.4, IDENT)]),
        rot(SPINE, [(0.0, quat_y(35)), (0.12, quat_y(-30)), (0.4, IDENT)]),
        rot(LEGL, [(0.0, quat_x(-25)), (0.4, IDENT)]),
        rot(LEGR, [(0.0, quat_x(25)), (0.4, IDENT)]),
    ], 0.4)

    death = anim("death", [
        rot(HIPS, [(0.0, IDENT), (0.7, quat_x(-88))]),
        trans(HIPS, [(0.0, hip_t), (0.7, (hip_t[0], 0.22, hip_t[2]))]),
        rot(ARML, [(0.0, IDENT), (0.7, quat_z(-50))]),
        rot(ARMR, [(0.0, IDENT), (0.7, quat_z(50))]),
    ], 0.7)

    animations = [idle, run, jump, attack, death]

    # Textur (eingebettet)
    tex_png = make_texture(16, tex_character)
    v_img = b.view(tex_png)

    # Knoten: 0 = Mesh, 1.. = Gelenke
    nodes = [{"name": "Character", "mesh": 0, "skin": 0}]
    for i, (name, parent, wp) in enumerate(joints):
        if parent < 0:
            t = list(wp)
        else:
            pp = joints[parent][2]
            t = [wp[k] - pp[k] for k in range(3)]
        nodes.append({"name": name, "translation": t})
    for i, (name, parent, wp) in enumerate(joints):
        if parent >= 0:
            nodes[1 + parent].setdefault("children", []).append(1 + i)

    doc = {
        "asset": {"version": "2.0", "generator": "tools/gen_assets.py"},
        "scene": 0,
        "scenes": [{"nodes": [0, 1]}],
        "nodes": nodes,
        "meshes": [{"name": "Character", "primitives": [{
            "attributes": {"POSITION": a_pos, "NORMAL": a_nor, "TEXCOORD_0": a_uv, "JOINTS_0": a_jnt, "WEIGHTS_0": a_wgt},
            "indices": a_idx, "material": 0}]}],
        "skins": [{"joints": [1 + i for i in range(len(joints))], "inverseBindMatrices": a_ibm, "skeleton": 1}],
        "materials": [{"name": "body", "pbrMetallicRoughness": {
            "baseColorFactor": [1, 1, 1, 1], "baseColorTexture": {"index": 0}, "metallicFactor": 0.0, "roughnessFactor": 1.0}}],
        "textures": [{"source": 0, "sampler": 0}],
        "samplers": [{"magFilter": 9728, "minFilter": 9728, "wrapS": 10497, "wrapT": 10497}],
        "images": [{"bufferView": v_img, "mimeType": "image/png"}],
        "animations": animations,
        "accessors": b.accessors,
        "bufferViews": b.views,
        "buffers": [{"byteLength": len(b.bin)}],
    }
    return doc, bytes(b.bin)


def write_glb(path, doc, binary):
    js = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    while len(js) % 4:
        js += b" "
    bn = bytes(binary)
    while len(bn) % 4:
        bn += b"\x00"
    total = 12 + 8 + len(js) + 8 + len(bn)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, total))
        f.write(struct.pack("<I4s", len(js), b"JSON") + js)
        f.write(struct.pack("<I4s", len(bn), b"BIN\x00") + bn)


def write_character():
    out = os.path.join(BASE, "models")
    os.makedirs(out, exist_ok=True)
    doc, binary = build_character()
    write_glb(os.path.join(out, "character.glb"), doc, binary)


# --------------------------------------------------------------------------------------------
# Karte
# --------------------------------------------------------------------------------------------
def write_map():
    lines = [
        "; Arena 01. Eine Box pro Block: pos = Mittelpunkt, size = volle Ausmasse (Meter).",
        "; Texturen liegen unter textures/<name>.png, uv_scale = Wiederholungen pro Meter.",
        "",
        "[map]",
        "name = Arena 01",
        "sky = 0.52, 0.70, 0.92",
        "",
    ]

    def box(name, pos, size, tex, color=(1, 1, 1), uv=0.25):
        lines.extend([
            "[box %s]" % name,
            "pos = %g, %g, %g" % pos,
            "size = %g, %g, %g" % size,
            "color = %g, %g, %g" % color,
            "texture = %s" % tex,
            "uv_scale = %g" % uv,
            "",
        ])

    # Boden und Aussenwaende
    box("ground", (0, -0.5, 0), (84, 1, 84), "ground", uv=0.25)
    box("wall_n", (0, 6, -42.5), (86, 12, 1), "wall")
    box("wall_s", (0, 6, 42.5), (86, 12, 1), "wall")
    box("wall_e", (42.5, 6, 0), (1, 12, 86), "wall")
    box("wall_w", (-42.5, 6, 0), (1, 12, 86), "wall")

    # Wandlauf-Gang in der Mitte: zwei lange Waende, 5.4 m auseinander
    box("run_wall_l", (-3.2, 3.5, -2), (1, 7, 30), "wall", (0.85, 0.9, 1.0))
    box("run_wall_r", (3.2, 3.5, -2), (1, 7, 30), "wall", (0.85, 0.9, 1.0))

    # Plattform im Norden mit Treppe
    box("plat", (0, 1.5, -30), (14, 3, 8), "metal", (0.9, 0.95, 1.0), uv=0.2)
    box("stair1", (0, 0.5, -24.5), (8, 1, 3), "metal", uv=0.2)
    box("stair2", (0, 1.0, -26.5), (8, 2, 1.5), "metal", uv=0.2)

    # Plattform im Sueden
    box("plat_s", (0, 1.0, 30), (10, 2, 8), "metal", (1.0, 0.95, 0.9), uv=0.2)
    box("stair_s", (0, 0.5, 24.5), (6, 1, 3), "metal", uv=0.2)

    # Seitliche Waende zum Hochspringen und Wandlaufen
    box("side_wall_e", (22, 3, 6), (1, 6, 22), "wall")
    box("side_wall_w", (-22, 3, -6), (1, 6, 22), "wall")

    # Kisten
    crates = [(12, 1, 12, 2), (-12, 1, 12, 2), (12, 1, -14, 2), (-12, 1, -14, 2), (30, 1.5, 20, 3), (-30, 1.5, -20, 3),
              (18, 1, 30, 2), (-18, 1, -30, 2), (6, 0.75, 10, 1.5), (-6, 0.75, -12, 1.5)]
    for i, (x, y, z, s) in enumerate(crates):
        box("crate%d" % i, (x, y, z), (s, s, s), "crate", uv=0.5)

    # Saeulen
    for i, (x, z) in enumerate([(-24, 24), (24, -24), (-24, -26), (26, 26)]):
        box("pillar%d" % i, (x, 4, z), (1.6, 8, 1.6), "metal", uv=0.3)

    # Startpunkte
    spawns = [(-34, -34, 0.8), (34, -34, -0.8), (-34, 34, 2.4), (34, 34, -2.4), (0, 36, 3.14), (0, -36, 0.0),
              (-36, 0, 1.57), (36, 0, -1.57), (-14, 8, 1.0), (14, -8, -2.0)]
    for x, z, yaw in spawns:
        lines.extend(["[spawn]", "pos = %g, 0.1, %g" % (x, z), "yaw = %g" % yaw, ""])

    out = os.path.join(BASE, "maps")
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "arena01.map"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines))


def main():
    write_textures()
    write_character()
    write_map()
    print("Assets geschrieben nach", BASE)


if __name__ == "__main__":
    sys.exit(main())
