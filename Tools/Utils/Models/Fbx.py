import math
import os
import struct
import sys
import zlib

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from Common import Parser, fail, info, result


class Node:
    __slots__ = ("name", "props", "children")

    def __init__(self, name):
        self.name = name
        self.props = []
        self.children = []

    def find(self, name):
        for c in self.children:
            if c.name == name:
                return c
        return None

    def all(self, name):
        return [c for c in self.children if c.name == name]


def read_fbx(path):
    data = open(path, "rb").read()
    if data[:20] != b"Kaydara FBX Binary  ":
        fail(path + ": not a binary FBX")
    version = struct.unpack_from("<I", data, 23)[0]
    wide = version >= 7500
    pos = 27

    def read_node(pos):
        if wide:
            end, nprops, plen = struct.unpack_from("<QQQ", data, pos)
            pos += 24
        else:
            end, nprops, plen = struct.unpack_from("<III", data, pos)
            pos += 12
        nlen = data[pos]
        pos += 1
        if end == 0:
            return None, pos
        node = Node(data[pos:pos + nlen].decode("latin1"))
        pos += nlen
        for _ in range(nprops):
            t = chr(data[pos])
            pos += 1
            if t in "YCIFDL":
                fmt = {"Y": "<h", "C": "<?", "I": "<i", "F": "<f", "D": "<d", "L": "<q"}[t]
                node.props.append(struct.unpack_from(fmt, data, pos)[0])
                pos += struct.calcsize(fmt)
            elif t in "fdlib":
                n, enc, clen = struct.unpack_from("<III", data, pos)
                pos += 12
                raw = data[pos:pos + clen]
                pos += clen
                if enc == 1:
                    raw = zlib.decompress(raw)
                code = {"f": "f", "d": "d", "l": "q", "i": "i", "b": "?"}[t]
                node.props.append(struct.unpack("<%d%s" % (n, code), raw))
            elif t in "SR":
                n = struct.unpack_from("<I", data, pos)[0]
                pos += 4
                raw = data[pos:pos + n]
                pos += n
                node.props.append(raw.split(b"\x00\x01")[0].decode("latin1") if t == "S" else raw)
            else:
                fail("unknown FBX property type " + t)
        while pos < end:
            child, pos = read_node(pos)
            if child is None:
                break
            node.children.append(child)
        return node, end

    root = Node("")
    while pos < len(data) - 40:
        n, pos = read_node(pos)
        if n is None:
            break
        root.children.append(n)
    return root


def mat_mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def mat_ident():
    return [[1.0 if i == j else 0.0 for j in range(4)] for i in range(4)]


def rot_matrix(rx, ry, rz):
    rx, ry, rz = (math.radians(v) for v in (rx, ry, rz))
    cx, sx, cy, sy, cz, sz = math.cos(rx), math.sin(rx), math.cos(ry), math.sin(ry), math.cos(rz), math.sin(rz)
    mx = [[1, 0, 0, 0], [0, cx, -sx, 0], [0, sx, cx, 0], [0, 0, 0, 1]]
    my = [[cy, 0, sy, 0], [0, 1, 0, 0], [-sy, 0, cy, 0], [0, 0, 0, 1]]
    mz = [[cz, -sz, 0, 0], [sz, cz, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]]
    return mat_mul(mz, mat_mul(my, mx))


def prop70(node, name, default):
    props = node.find("Properties70")
    if props:
        for p in props.children:
            if p.props and p.props[0] == name:
                return tuple(p.props[4:]) if len(p.props) > 5 else p.props[4]
    return default


def settings(root):
    gs = root.find("GlobalSettings")
    out = {"up": 1, "upsign": 1, "front": 2, "frontsign": 1, "unit": 1.0}
    if gs:
        out["up"] = prop70(gs, "UpAxis", 1)
        out["upsign"] = prop70(gs, "UpAxisSign", 1)
        out["front"] = prop70(gs, "FrontAxis", 2)
        out["frontsign"] = prop70(gs, "FrontAxisSign", 1)
        out["unit"] = prop70(gs, "UnitScaleFactor", 1.0)
    return out


def convert(path, out_dir, scale, texture, prefix, zup=True, recenter=True, suffix="", norot=()):
    root = read_fbx(path)
    st = settings(root)
    objs = root.find("Objects")
    geos = {n.props[0]: n for n in objs.all("Geometry") if n.props[2] == "Mesh"}
    models = {n.props[0]: n for n in objs.all("Model")}
    mats = {n.props[0]: n.props[1].split("\x00")[0] for n in objs.all("Material")}
    conns = root.find("Connections")
    geo_of, mats_of, parent_of = {}, {}, {}
    for c in conns.all("C"):
        kind, a, b = c.props[0], c.props[1], c.props[2]
        if kind != "OO":
            continue
        if a in geos and b in models:
            geo_of[b] = a
        elif a in mats and b in models:
            mats_of.setdefault(b, []).append(mats[a])
        elif a in models and b in models:
            parent_of[a] = b

    def to_engine(v):
        if zup:
            return (v[0], v[2], -v[1])
        return v

    def local(m):
        t = prop70(m, "Lcl Translation", (0.0, 0.0, 0.0))
        r = prop70(m, "Lcl Rotation", (0.0, 0.0, 0.0))
        if any(k in os.path.basename(path).lower() for k in norot):
            r = (0.0, 0.0, 0.0)
        s = prop70(m, "Lcl Scaling", (1.0, 1.0, 1.0))
        R = rot_matrix(*r)
        M = mat_ident()
        for i in range(3):
            for j in range(3):
                M[i][j] = R[i][j] * s[j]
            M[i][3] = t[i]
        return M

    def world(mid):
        M = local(models[mid])
        while mid in parent_of:
            mid = parent_of[mid]
            M = mat_mul(local(models[mid]), M)
        return M

    lo = [1e30] * 3
    hi = [-1e30] * 3
    for mid, gid in geo_of.items():
        M = world(mid)
        v = geos[gid].find("Vertices").props[0]
        for i in range(0, len(v), 3):
            w = tuple(M[r][0] * v[i] + M[r][1] * v[i + 1] + M[r][2] * v[i + 2] + M[r][3] for r in range(3))
            e = to_engine(w)
            for k in range(3):
                lo[k] = min(lo[k], e[k] * scale)
                hi[k] = max(hi[k], e[k] * scale)
    origin = ((lo[0] + hi[0]) * 0.5, lo[1], (lo[2] + hi[2]) * 0.5) if recenter else (0.0, 0.0, 0.0)
    size = (hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2])

    name = os.path.splitext(os.path.basename(path))[0].lower() + suffix
    lines = ["# Converted from %s by Tools/Utils/Models/Fbx.py" % os.path.basename(path), "mtllib %s.mtl" % (prefix + name)]
    vbase = tbase = nbase = 1
    mtl_names = []
    for mid, gid in geo_of.items():
        g = geos[gid]
        M = world(mid)
        verts = g.find("Vertices").props[0]
        pidx = g.find("PolygonVertexIndex").props[0]
        pts = []
        for i in range(0, len(verts), 3):
            x, y, z = verts[i], verts[i + 1], verts[i + 2]
            w = tuple(M[r][0] * x + M[r][1] * y + M[r][2] * z + M[r][3] for r in range(3))
            e = to_engine(w)
            pts.append((e[0] * scale - origin[0], e[1] * scale - origin[1], e[2] * scale - origin[2]))
        nrm = uv = None
        nmap = umap = None
        nidx = uidx = None
        for le in g.all("LayerElementNormal"):
            nrm = le.find("Normals").props[0]
            nmap = le.find("MappingInformationType").props[0]
            ri = le.find("NormalsIndex")
            nidx = ri.props[0] if ri else None
        for le in g.all("LayerElementUV")[:1]:
            uv = le.find("UV").props[0]
            umap = le.find("MappingInformationType").props[0]
            ri = le.find("UVIndex")
            uidx = ri.props[0] if ri else None
        mat_layer = g.find("LayerElementMaterial")
        mat_ids = mat_layer.find("Materials").props[0] if mat_layer and mat_layer.find("Materials") else None
        mat_map = mat_layer.find("MappingInformationType").props[0] if mat_layer else "AllSame"
        names = mats_of.get(mid, [name])
        mtl_names += [n for n in names if n not in mtl_names]

        def rot_n(n):
            v = tuple(M[r][0] * n[0] + M[r][1] * n[1] + M[r][2] * n[2] for r in range(3))
            v = to_engine(v)
            l = math.sqrt(sum(c * c for c in v)) or 1.0
            return (v[0] / l, v[1] / l, v[2] / l)

        out_f = []
        poly = []
        pv = 0
        fi = 0
        for k, raw in enumerate(pidx):
            last = raw < 0
            vi = (-raw - 1) if last else raw
            poly.append((vi, pv))
            pv += 1
            if last:
                face = []
                for vi, p in poly:
                    ti = ni = None
                    if uv is not None:
                        i = (uidx[p] if uidx is not None and umap == "ByPolygonVertex" else (vi if umap == "ByVertice" else p))
                        if umap == "ByVertice" and uidx is not None:
                            i = uidx[vi]
                        ti = i
                    if nrm is not None:
                        i = (nidx[p] if nidx is not None and nmap == "ByPolygonVertex" else (vi if nmap == "ByVertice" else p))
                        ni = i
                    face.append((vi, ti, ni))
                m = names[0]
                if mat_ids is not None and len(mat_ids) > 1 and mat_map == "ByPolygon":
                    m = names[min(mat_ids[fi], len(names) - 1)]
                elif mat_ids is not None and len(mat_ids) == 1:
                    m = names[min(mat_ids[0], len(names) - 1)]
                out_f.append((m, face))
                fi += 1
                poly = []
        for p in pts:
            lines.append("v %.6f %.6f %.6f" % p)
        if uv is not None:
            for i in range(0, len(uv), 2):
                lines.append("vt %.6f %.6f" % (uv[i], uv[i + 1]))
        if nrm is not None:
            for i in range(0, len(nrm), 3):
                n = rot_n((nrm[i], nrm[i + 1], nrm[i + 2]))
                lines.append("vn %.5f %.5f %.5f" % n)
        cur = None
        for m, face in out_f:
            if m != cur:
                lines.append("usemtl " + m)
                cur = m
            for t in range(1, len(face) - 1):
                tri = (face[0], face[t], face[t + 1])
                s = "f"
                for vi, ti, ni in tri:
                    s += " %d/%s/%s" % (vbase + vi, (str(tbase + ti) if ti is not None else ""), (str(nbase + ni) if ni is not None else ""))
                lines.append(s)
        vbase += len(pts)
        tbase += len(uv) // 2 if uv is not None else 0
        nbase += len(nrm) // 3 if nrm is not None else 0

    os.makedirs(out_dir, exist_ok=True)
    open(os.path.join(out_dir, prefix + name + ".obj"), "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")
    mtl = ["# Tools/Utils/Models/Fbx.py"]
    for n in mtl_names:
        mtl += ["newmtl " + n, "Kd 1.000000 1.000000 1.000000"]
        if texture:
            mtl.append("map_Kd " + texture)
    open(os.path.join(out_dir, prefix + name + ".mtl"), "w", encoding="utf-8", newline="\n").write("\n".join(mtl) + "\n")
    return len(pts), size, st


def main():
    ap = Parser(__file__, "FBX files -> OBJ + MTL for Models/Convert.py.")
    ap.add_argument("src", help="FBX file or a folder of them")
    ap.add_argument("out", help="output folder")
    ap.add_argument("--scale", type=float, default=0.01, help="unit scale (default 0.01: centimetres to metres)")
    ap.add_argument("--texture", default="", help="map_Kd of the written materials")
    ap.add_argument("--prefix", default="", help="prepended to every file name")
    ap.add_argument("--suffix", default="", help="appended to every file name (_notile: Convert.py keeps the piece as one mesh)")
    ap.add_argument("--info", action="store_true", help="only list the scene settings and root nodes")
    ap.add_argument("--norot", action="append", default=[], help="files whose name contains this keep the raw orientation (the exporter turned some flat tiles upright)")
    ap.add_argument("--yup", action="store_true", help="the file is already Y up after its node rotations (default: Z up, as 3ds Max writes it)")
    a = ap.parse_args()
    files = [a.src] if os.path.isfile(a.src) else sorted(os.path.join(a.src, f) for f in os.listdir(a.src) if f.lower().endswith(".fbx"))
    for f in files:
        if a.info:
            root = read_fbx(f)
            info(f"{os.path.basename(f)}: {settings(root)} {[c.name for c in root.children]}")
            continue
        n, size, st = convert(f, a.out, a.scale, a.texture, a.prefix, not a.yup, True, a.suffix, tuple(a.norot))
        result(f, a.out, f"{n} vertices, {size[0]:.2f} x {size[1]:.2f} x {size[2]:.2f} m")


if __name__ == "__main__":
    main()
