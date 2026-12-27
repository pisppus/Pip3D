import json
import math
import os
import re
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from Common import ROOT, SOURCE, banner, fail, Parser, result, write

COMP = {5120: ("b", 1), 5121: ("B", 1), 5122: ("h", 2), 5123: ("H", 2), 5125: ("I", 4), 5126: ("f", 4)}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


class Glb:
    def __init__(self, path):
        d = open(path, "rb").read()
        if d[:4] != b"glTF":
            fail(f"{path}: not a binary glTF (.glb)")
        jl = struct.unpack_from("<I", d, 12)[0]
        self.j = json.loads(d[20:20 + jl])
        off = 20 + jl
        bl = struct.unpack_from("<I", d, off)[0]
        self.bin = d[off + 8:off + 8 + bl]

    def credit(self):
        x = self.j.get("asset", {}).get("extras", {})
        if not x.get("license"):
            return []
        who = " by " + x["author"].split(" (")[0] if x.get("author") else ""
        return [("Model", f"{x.get('title', 'untitled').rstrip('.')}{who}, {x['license'].split(' (')[0]}")]

    def accessor(self, idx):
        a = self.j["accessors"][idx]
        bv = self.j["bufferViews"][a["bufferView"]]
        fmt, size = COMP[a["componentType"]]
        n = NCOMP[a["type"]]
        stride = bv.get("byteStride") or size * n
        base = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        out = []
        for i in range(a["count"]):
            row = struct.unpack_from("<" + fmt * n, self.bin, base + i * stride)
            if a.get("normalized"):
                den = {"b": 127.0, "B": 255.0, "h": 32767.0, "H": 65535.0}[fmt]
                row = tuple(max(v / den, -1.0) for v in row)
            out.append(row if n > 1 else row[0])
        return out


def ident():
    return [[1.0 if i == j else 0.0 for j in range(4)] for i in range(4)]


def mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def from_trs(t, q, s):
    x, y, z, w = q
    r = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
         [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
         [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    m = ident()
    for i in range(3):
        for j in range(3):
            m[i][j] = r[i][j] * s[j]
        m[i][3] = t[i]
    return m


def inv_rigid(m):
    r = [[m[j][i] for j in range(3)] for i in range(3)]
    sc = [sum(m[i][j] ** 2 for i in range(3)) for j in range(3)]
    for i in range(3):
        for j in range(3):
            r[i][j] /= sc[i] if sc[i] > 1e-12 else 1.0
    o = ident()
    for i in range(3):
        for j in range(3):
            o[i][j] = r[i][j]
        o[i][3] = -sum(r[i][k] * m[k][3] for k in range(3))
    return o


def quat_of(m):
    c = [[m[i][j] for j in range(3)] for i in range(3)]
    for j in range(3):
        l = math.sqrt(sum(c[i][j] ** 2 for i in range(3))) or 1.0
        for i in range(3):
            c[i][j] /= l
    tr = c[0][0] + c[1][1] + c[2][2]
    if tr > 0:
        s = math.sqrt(tr + 1.0) * 2
        q = ((c[2][1] - c[1][2]) / s, (c[0][2] - c[2][0]) / s, (c[1][0] - c[0][1]) / s, 0.25 * s)
    elif c[0][0] > c[1][1] and c[0][0] > c[2][2]:
        s = math.sqrt(1.0 + c[0][0] - c[1][1] - c[2][2]) * 2
        q = (0.25 * s, (c[0][1] + c[1][0]) / s, (c[0][2] + c[2][0]) / s, (c[2][1] - c[1][2]) / s)
    elif c[1][1] > c[2][2]:
        s = math.sqrt(1.0 + c[1][1] - c[0][0] - c[2][2]) * 2
        q = ((c[0][1] + c[1][0]) / s, 0.25 * s, (c[1][2] + c[2][1]) / s, (c[0][2] - c[2][0]) / s)
    else:
        s = math.sqrt(1.0 + c[2][2] - c[0][0] - c[1][1]) * 2
        q = ((c[0][2] + c[2][0]) / s, (c[1][2] + c[2][1]) / s, 0.25 * s, (c[1][0] - c[0][1]) / s)
    return qnorm(q)


def qnorm(q):
    l = math.sqrt(sum(v * v for v in q)) or 1.0
    return tuple(v / l for v in q)


def qmul(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def qslerp(a, b, t):
    d = sum(x * y for x, y in zip(a, b))
    if d < 0:
        b = tuple(-v for v in b)
        d = -d
    if d > 0.9995:
        return qnorm(tuple(x + (y - x) * t for x, y in zip(a, b)))
    th = math.acos(min(d, 1.0))
    s = math.sin(th)
    k0 = math.sin((1 - t) * th) / s
    k1 = math.sin(t * th) / s
    return qnorm(tuple(x * k0 + y * k1 for x, y in zip(a, b)))


def apply(m, p):
    return tuple(sum(m[i][k] * p[k] for k in range(3)) + m[i][3] for i in range(3))


def node_local(n):
    if "matrix" in n:
        f = n["matrix"]
        return [[f[c * 4 + r] for c in range(4)] for r in range(4)]
    return from_trs(n.get("translation", (0, 0, 0)), n.get("rotation", (0, 0, 0, 1)), n.get("scale", (1, 1, 1)))


def c_ident(name):
    s = re.sub(r"[^0-9a-zA-Z_]", "_", name)
    return ("_" + s) if s[:1].isdigit() else s


def main():
    ap = Parser(__file__, "glTF character (.glb) -> skeleton, skin and animation clips.")
    ap.add_argument("glb", help="binary glTF (.glb)")
    ap.add_argument("out", nargs="?", help="default: main/Models/<Name>.hpp")
    ap.add_argument("--name", help="C++ name (file name)")
    ap.add_argument("--fps", type=float, default=30.0, metavar="N", help="animation frames per second (30)")
    ap.add_argument("--max-tris", type=int, default=0, metavar="N", help="simplify to at most N triangles")
    ap.add_argument("--max-bones", type=int, default=24, metavar="N", help="most bones kept (24)")
    ap.add_argument("--scale", type=float, default=1.0, metavar="K", help="model scale, 1 unit = 1 m")
    ap.add_argument("--color", default="200,170,150", metavar="R,G,B", help="default colour")
    ap.add_argument("--clips", default="", metavar="A,B", help="animations to keep (all)")
    ap.add_argument("--clip", default="play", metavar="NAME", help="name of an unnamed animation")
    ap.add_argument("--rig", choices=["humanoid"], help="fit a static mesh to the humanoid skeleton and motions")
    ap.add_argument("--motion", default=os.path.join(SOURCE, "Motion"), metavar="DIR", help="humanoid: motion library (Tools/Source/Motion)")
    ap.add_argument("--height", type=float, default=1.8, metavar="M", help="humanoid: height in metres (1.8)")
    ap.add_argument("--front", default="auto", choices=["auto", "+z", "-z", "+x", "-x"], help="humanoid: facing of the mesh")
    ap.add_argument("--rigid-parts", action="store_true", help="humanoid: each part follows one bone, no skinning")
    ap.add_argument("--body-color", default="", metavar="R,G,B", help="humanoid: colour a Character may change")
    ap.add_argument("--joints", metavar="JSON", help="humanoid: joint positions to use instead of fitted ones")
    args = ap.parse_args()
    if not os.path.isfile(args.glb):
        fail(f"{args.glb}: no such file")
    if not args.out:
        args.out = os.path.join(ROOT, "main", "Models", os.path.splitext(os.path.basename(args.glb))[0] + ".hpp")

    if args.rig == "humanoid":
        import Humanoid
        name = args.name or c_ident(os.path.splitext(os.path.basename(args.glb))[0])
        Humanoid.generate(args.glb, args.out, name, args)
        return

    g = Glb(args.glb)
    j = g.j
    nodes = j["nodes"]
    if not j.get("skins"):
        fail(f"{args.glb}: the file has no skin")
    skin = j["skins"][0]
    joints = skin["joints"]
    if len(joints) > args.max_bones:
        fail(f"{len(joints)} joints, the engine takes {args.max_bones} (PIP3D_MAX_BONES, at most 32)")

    parent_of = {}
    for i, n in enumerate(nodes):
        for c in n.get("children", []):
            parent_of[c] = i

    def world(i):
        m = node_local(nodes[i])
        while i in parent_of:
            i = parent_of[i]
            m = mul(node_local(nodes[i]), m)
        return m

    mesh_node = next(i for i, n in enumerate(nodes) if n.get("skin") == 0 and "mesh" in n)
    C = world(parent_of[mesh_node]) if mesh_node in parent_of else ident()
    S = [[args.scale if i == j2 and i < 3 else (1.0 if i == j2 else 0.0) for j2 in range(4)] for i in range(4)]
    C = mul(S, C)
    ibm = [None] * len(joints)
    ibm_data = g.accessor(skin["inverseBindMatrices"]) if "inverseBindMatrices" in skin else None
    for k in range(len(joints)):
        if ibm_data is None:
            ibm[k] = inv_rigid(world(joints[k]))
        else:
            f = ibm_data[k]
            ibm[k] = [[f[c * 4 + r] for c in range(4)] for r in range(4)]
    bind = [mul(C, inv_rigid(ibm[k])) for k in range(len(joints))]

    jset = {n: k for k, n in enumerate(joints)}
    parent = []
    for k, n in enumerate(joints):
        p = parent_of.get(n)
        while p is not None and p not in jset:
            p = parent_of.get(p)
        parent.append(jset[p] if p is not None else -1)
    order = []
    seen = set()

    def visit(k):
        if k in seen:
            return
        if parent[k] >= 0:
            visit(parent[k])
        seen.add(k)
        order.append(k)

    for k in range(len(joints)):
        visit(k)
    newidx = {k: i for i, k in enumerate(order)}
    names = []
    used = set()
    for k in order:
        nm = c_ident(nodes[joints[k]].get("name", f"bone{k}"))
        while nm in used:
            nm += "_"
        used.add(nm)
        names.append(nm)

    bones = []
    for i, k in enumerate(order):
        b = bind[k]
        if parent[k] >= 0:
            local = mul(inv_rigid(bind[parent[k]]), b)
            par = newidx[parent[k]]
        else:
            local = b
            par = -1
        bones.append((names[i], par, tuple(local[r][3] for r in range(3)), quat_of(local)))

    verts, tris = [], []
    for prim in j["meshes"][nodes[mesh_node]["mesh"]]["primitives"]:
        a = prim["attributes"]
        pos = g.accessor(a["POSITION"])
        jt = g.accessor(a["JOINTS_0"])
        wt = g.accessor(a["WEIGHTS_0"])
        idx = g.accessor(prim["indices"]) if "indices" in prim else list(range(len(pos)))
        base = len(verts)
        for i, p in enumerate(pos):
            infl = {}
            for jj, ww in zip(jt[i], wt[i]):
                if ww > 1e-4:
                    nb = newidx[jj]
                    infl[nb] = infl.get(nb, 0.0) + ww
            top = sorted(infl.items(), key=lambda kv: -kv[1])[:2]
            if not top:
                top = [(0, 1.0)]
            tot = sum(w for _, w in top)
            b0 = top[0][0]
            b1, w1 = (top[1][0], top[1][1] / tot) if len(top) > 1 else (b0, 0.0)
            wp = apply(C, p)
            verts.append([wp[0], wp[1], wp[2], b0, b1, int(round(w1 * 255))])
        for t in range(0, len(idx), 3):
            tris.append((base + idx[t], base + idx[t + 1], base + idx[t + 2]))

    def weld(vs, ts, cell=None):
        key_of = {}
        remap = []
        out = []
        for v in vs:
            if cell:
                key = (round(v[0] / cell), round(v[1] / cell), round(v[2] / cell), v[3])
            else:
                key = (round(v[0] * 1e5), round(v[1] * 1e5), round(v[2] * 1e5), v[3], v[4], v[5])
            if key not in key_of:
                key_of[key] = len(out)
                out.append(list(v))
            remap.append(key_of[key])
        nts = []
        for a, b, c in ts:
            a, b, c = remap[a], remap[b], remap[c]
            if a != b and b != c and a != c:
                nts.append((a, b, c))
        return out, nts

    verts, tris = weld(verts, tris)
    if args.max_tris and len(tris) > args.max_tris:
        lo, hi = 1e-4, 1.0
        best = None
        for _ in range(24):
            mid = (lo + hi) * 0.5
            v2, t2 = weld(verts, tris, mid)
            if len(t2) > args.max_tris:
                lo = mid
            else:
                hi = mid
                best = (v2, t2)
        if best:
            verts, tris = best
        used_v = sorted({i for t in tris for i in t})
        rm = {o: n for n, o in enumerate(used_v)}
        verts = [verts[i] for i in used_v]
        tris = [(rm[a], rm[b], rm[c]) for a, b, c in tris]
    if len(verts) > 65535:
        fail("too many vertices")

    wanted = [s for s in args.clips.split(",") if s]
    clips = []
    for ai, an in enumerate(j.get("animations", [])):
        name = c_ident(an.get("name") or (args.clip if len(j["animations"]) == 1 else f"anim{ai}"))
        if wanted and name not in wanted:
            continue
        chans = {}
        t_end = 0.0
        for ch in an["channels"]:
            tg = ch["target"]
            if tg["node"] not in jset or tg["path"] not in ("translation", "rotation"):
                continue
            smp = an["samplers"][ch["sampler"]]
            times = g.accessor(smp["input"])
            vals = g.accessor(smp["output"])
            if smp.get("interpolation", "LINEAR") == "CUBICSPLINE":
                vals = vals[1::3]
            chans[(newidx[jset[tg["node"]]], tg["path"])] = (times, vals)
            t_end = max(t_end, times[-1])
        if not chans or t_end <= 0:
            continue
        frames = max(2, int(round(t_end * args.fps)))
        rot_frames = []
        pos_frames = []
        moving = set()
        rest_local = {}
        for i, k in enumerate(order):
            rest_local[i] = (nodes[joints[k]].get("translation", (0, 0, 0)), nodes[joints[k]].get("rotation", (0, 0, 0, 1)))

        def sample(times, vals, t, quat):
            if t <= times[0]:
                return vals[0]
            if t >= times[-1]:
                return vals[-1]
            lo = 0
            while times[lo + 1] < t:
                lo += 1
            u = (t - times[lo]) / (times[lo + 1] - times[lo])
            a, b = vals[lo], vals[lo + 1]
            if quat:
                return qslerp(a, b, u)
            return tuple(x + (y - x) * u for x, y in zip(a, b))

        for f in range(frames):
            t = f * t_end / frames
            rf, pf = [], []
            for i in range(len(order)):
                tr, rt = rest_local[i]
                if (i, "rotation") in chans:
                    q = tuple(sample(*chans[(i, "rotation")], t, True))
                else:
                    q = tuple(rt)
                if (i, "translation") in chans:
                    p = tuple(sample(*chans[(i, "translation")], t, False))
                else:
                    p = tuple(tr)
                if bones[i][1] < 0:
                    lm = mul(C, from_trs(p, q, (1, 1, 1)))
                    q, p = quat_of(lm), tuple(lm[r][3] for r in range(3))
                else:
                    p = tuple(v * args.scale for v in p)
                rf.append(qnorm(q))
                pf.append(p)
            rot_frames.append(rf)
            pos_frames.append(pf)
        for i in range(len(order)):
            ps = [pos_frames[f][i] for f in range(frames)]
            span = max(max(p[a] for p in ps) - min(p[a] for p in ps) for a in range(3))
            rest_p = bones[i][2]
            if span > 1e-4 or max(abs(ps[0][a] - rest_p[a]) for a in range(3)) > 1e-3:
                moving.add(i)
        clips.append((name, frames, t_end, rot_frames, pos_frames, sorted(moving)))

    def vnormals():
        acc = [[0.0, 0.0, 0.0] for _ in verts]
        for a, b, c in tris:
            pa, pb, pc = verts[a], verts[b], verts[c]
            e1 = (pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2])
            e2 = (pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2])
            n = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0])
            for v in (a, b, c):
                for k in range(3):
                    acc[v][k] += n[k]
        out = []
        for n in acc:
            l = math.sqrt(sum(x * x for x in n))
            n = (n[0] / l, n[1] / l, n[2] / l) if l > 1e-12 else (0.0, 1.0, 0.0)
            out.append([int(round(x * 127)) for x in n])
        return out

    def morton(vs, ts):
        mn = [min(v[k] for v in vs) for k in range(3)]
        mx = [max(v[k] for v in vs) for k in range(3)]
        ext = [max(mx[k] - mn[k], 1e-6) for k in range(3)]

        def spread(v):
            v &= 0x3FF
            v = (v | (v << 16)) & 0x030000FF
            v = (v | (v << 8)) & 0x0300F00F
            v = (v | (v << 4)) & 0x030C30C3
            v = (v | (v << 2)) & 0x09249249
            return v

        def key(t):
            q = []
            for k in range(3):
                mid = sum(vs[i][k] for i in t) / 3.0
                q.append(int(min(max((mid - mn[k]) / ext[k], 0.0), 1.0) * 1023))
            return spread(q[0]) | (spread(q[1]) << 1) | (spread(q[2]) << 2)

        keyed = sorted(range(len(ts)), key=lambda i: (key(ts[i]), i))
        return [ts[i] for i in keyed]

    def chunkify(faces):
        chunks, src, local = [], [], []
        cur = [0, 0, 0, 0]
        for fi, corner in enumerate(faces):
            found = []
            for c in corner:
                f = -1
                for r in range(cur[3]):
                    if src[cur[2] + r] == c:
                        f = r
                        break
                found.append(f)
            fresh = sum(1 for f in found if f < 0)
            if cur[1] >= 85 or cur[3] + fresh > 250:
                chunks.append(cur)
                cur = [fi, 0, len(src), 0]
                found = [-1, -1, -1]
            for k, c in enumerate(corner):
                idx = found[k]
                if idx < 0:
                    for r in range(cur[3]):
                        if src[cur[2] + r] == c:
                            idx = r
                            break
                if idx < 0:
                    src.append(c)
                    idx = cur[3]
                    cur[3] += 1
                local.append(idx)
            cur[1] += 1
        chunks.append(cur)
        return chunks, src, local

    plan_in = chunkify(tris)
    tris_m = morton(verts, tris)
    plan_m = chunkify(tris_m)
    if len(plan_in[1]) <= len(plan_m[1]):
        chunks, srcof, local = plan_in
    else:
        chunks, srcof, local = plan_m
    norms = vnormals()
    mnv = [min(v[k] for v in verts) for k in range(3)]
    mxv = [max(v[k] for v in verts) for k in range(3)]
    ctr = [(mnv[k] + mxv[k]) * 0.5 for k in range(3)]
    max_abs = max(max(abs(v[k]) for v in verts) for k in range(3))
    max_r = max(math.sqrt(sum((v[k] - ctr[k]) ** 2 for k in range(3))) for v in verts)
    reach = max_abs + 0.8
    qs = reach / 32767.0

    name = args.name or c_ident(os.path.splitext(os.path.basename(args.glb))[0].lower())
    col = [int(v) for v in args.color.split(",")]

    def arr(vals, per_line=24):
        lines = []
        for i in range(0, len(vals), per_line):
            lines.append("    " + ", ".join(str(v) for v in vals[i:i + per_line]) + ",")
        return "\n".join(lines)

    def f(v):
        return f"{v:.9g}f" if ("." in f"{v:.9g}" or "e" in f"{v:.9g}") else f"{v:.9g}.0f"

    o = []
    o.append(banner(__file__, args.glb, f"skinned model: {name}", [
        ("Bones", str(len(bones))), ("Skin", f"{len(tris)} triangles, {len(srcof)} vertex records in {len(chunks)} chunks"),
        ("Clips", ", ".join(c[0] for c in clips) or "none")] + g.credit() + [
        ("Use", f"RigNode *rig = {name}::make()")]))
    o.append("#include <cstdint>\n\n#include \"Pip3D.hpp\"\n")
    o.append(f"namespace pip3D::{name}\n{{")
    o.append(f"    inline constexpr int kBoneCount = {len(bones)};")
    o.append("    inline constexpr Bone kBones[kBoneCount] = {")
    for nm, par, p, q in bones:
        o.append(f'        {{"{nm}", {par}, {f(p[0])}, {f(p[1])}, {f(p[2])}, Quaternion({f(q[0])}, {f(q[1])}, {f(q[2])}, {f(q[3])})}},')
    o.append("    };\n")
    o.append("    enum Joint : uint8_t\n    {")
    for i, (nm, *_r) in enumerate(bones):
        o.append(f"        {nm} = {i},")
    o.append("    };\n")
    nrec = len(srcof)
    cl = []
    off = 0
    for f0, nfc, r0, nr in chunks:
        cl.append(f"        {{-32768, -32768, -32768, 32767, 32767, 32767, {off}, {f0}, {nr}, {nr}, {nfc}, 0, 0, 0, 0}},")
        off += nr * 8
    o.append(f"    inline constexpr detail::MeshChunk kChunks[{len(chunks)}] = {{\n" + "\n".join(cl) + "\n    };")
    fl = [f"{{{local[i * 3]}, {local[i * 3 + 1]}, {local[i * 3 + 2]}, {local[i * 3]}, {local[i * 3 + 1]}, {local[i * 3 + 2]}}}" for i in range(len(tris))]
    o.append(f"    inline constexpr detail::Face kFaces[{len(tris)}] = {{\n" + "\n".join("        " + ", ".join(fl[i:i + 6]) + "," for i in range(0, len(fl), 6)) + "\n    };")
    rl = []
    for v in srcof:
        vv = verts[v]
        q = [int(round(min(max(vv[k] / qs, -32767.0), 32767.0))) for k in range(3)]
        n = norms[v]
        rl.append(f"{{{{{q[0]}, {q[1]}, {q[2]}}}, {{{n[0]}, {n[1]}, {n[2]}}}, {vv[3]}, {vv[4]}, {vv[5]}}}")
    o.append(f"    inline constexpr SkinRec kRecs[{nrec}] = {{\n" + "\n".join("        " + ", ".join(rl[i:i + 3]) + "," for i in range(0, len(rl), 3)) + "\n    };")
    o.append(f"    inline constexpr detail::SubMesh kSubs[1] = {{{{0, {len(tris)}, rgb({col[0]}, {col[1]}, {col[2]})}}}};\n")
    for nm, frames, t_end, rot_frames, pos_frames, moving in clips:
        rv = []
        for fr in rot_frames:
            for q in fr:
                rv += [int(round(c * 32767)) for c in q]
        o.append(f"    inline constexpr int16_t k{nm}_rot[] = {{\n" + arr(rv, 28) + "\n    };")
        if moving:
            pv = []
            for fr in pos_frames:
                for i in moving:
                    pv += [int(round(c * 1000)) for c in fr[i]]
            o.append(f"    inline constexpr int16_t k{nm}_pos[] = {{\n" + arr(pv, 27) + "\n    };")
            o.append(f"    inline constexpr uint8_t k{nm}_bone[] = {{{', '.join(str(i) for i in moving)}}};")
        o.append(f"    inline constexpr Clip {nm} = {{k{nm}_rot, {'k' + nm + '_pos' if moving else 'nullptr'}, {'k' + nm + '_bone' if moving else 'nullptr'}, nullptr, "
                 f"{frames}, kBoneCount, {len(moving)}, 0, true, {t_end:.6f}f, 0.0f}};\n")
    o.append("""    inline SkinMesh *makeSkin()
    {
        return SkinMesh::fromTables(kBones, kBoneCount, kChunks, %d, kFaces, %d, kSubs, 1, kRecs, %d, %s, Vector3(%s, %s, %s), %s);
    }

    inline RigNode *make(const char *nodeName = "%s")
    {
        RigNode *rig = new RigNode(kBones, kBoneCount, nodeName);
        rig->setSkin(makeSkin());
        return rig;
    }
}
""" % (len(chunks), len(tris), nrec, f(reach), f(ctr[0]), f(ctr[1]), f(ctr[2]), f(max_r + 0.7), name))
    write(args.out, "\n".join(o))
    result(args.glb, args.out, f"{len(bones)} bones, {len(tris)} tris, {len(clips)} clips")


if __name__ == "__main__":
    main()
