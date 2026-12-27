import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from Common import banner, fail, need, Parser, result, write

need("numpy")
import numpy as np


def read_obj(path):
    verts, tris = [], []
    for line in open(path, encoding="utf-8", errors="ignore"):
        if line.startswith("v "):
            verts.append([float(x) for x in line.split()[1:4]])
        elif line.startswith("f "):
            idx = [int(tok.split("/")[0]) - 1 for tok in line.split()[1:]]
            for k in range(1, len(idx) - 1):
                tris.append((idx[0], idx[k], idx[k + 1]))
    return np.array(verts, dtype=np.float64), tris


def voxelise(verts, tris, cell):
    cell = np.asarray(cell, dtype=np.float64)
    lo = verts.min(axis=0) - cell
    hi = verts.max(axis=0) + cell
    dims = np.ceil((hi - lo) / cell).astype(int) + 1
    solid = np.zeros(dims, dtype=bool)
    for a, b, c in tris:
        pa, pb, pc = verts[a], verts[b], verts[c]
        n = int(max(np.linalg.norm(pb - pa), np.linalg.norm(pc - pb), np.linalg.norm(pa - pc)) / (cell.min() / 3.0)) + 2
        u = np.linspace(0.0, 1.0, n)
        uu, vv = np.meshgrid(u, u)
        m = (uu + vv) <= 1.0
        uu, vv = uu[m], vv[m]
        pts = pa[None, :] + uu[:, None] * (pb - pa)[None, :] + vv[:, None] * (pc - pa)[None, :]
        ij = np.floor((pts - lo) / cell).astype(int)
        solid[ij[:, 0], ij[:, 1], ij[:, 2]] = True
    empty = ~solid
    reach = np.zeros_like(solid)
    reach[0, :, :] = reach[-1, :, :] = True
    reach[:, 0, :] = reach[:, -1, :] = True
    reach[:, :, 0] = reach[:, :, -1] = True
    reach &= empty
    while True:
        grow = reach.copy()
        grow[1:, :, :] |= reach[:-1, :, :]
        grow[:-1, :, :] |= reach[1:, :, :]
        grow[:, 1:, :] |= reach[:, :-1, :]
        grow[:, :-1, :] |= reach[:, 1:, :]
        grow[:, :, 1:] |= reach[:, :, :-1]
        grow[:, :, :-1] |= reach[:, :, 1:]
        grow &= empty
        if (grow == reach).all():
            break
        reach = grow
    solid |= ~reach
    return solid, lo


def merge(solid):
    boxes = []
    open_boxes = {}
    nx, ny, nz = solid.shape
    for y in range(ny + 1):
        rects = []
        if y < ny:
            layer = solid[:, y, :].copy()
            for z in range(nz):
                x = 0
                while x < nx:
                    if not layer[x, z]:
                        x += 1
                        continue
                    x1 = x
                    while x1 + 1 < nx and layer[x1 + 1, z]:
                        x1 += 1
                    z1 = z
                    while z1 + 1 < nz and layer[x:x1 + 1, z1 + 1].all():
                        z1 += 1
                    layer[x:x1 + 1, z:z1 + 1] = False
                    rects.append((x, x1, z, z1))
                    x = x1 + 1
        now = {}
        for r in rects:
            if r in open_boxes:
                now[r] = open_boxes.pop(r)
            else:
                now[r] = y
        for r, y0 in open_boxes.items():
            boxes.append((r[0], y0, r[2], r[1], y - 1, r[3]))
        open_boxes = now
    return boxes


def main():
    ap = Parser(__file__, "OBJ pieces -> static collision boxes.")
    ap.add_argument("out", help="output header")
    ap.add_argument("obj", nargs="+", help="OBJ pieces")
    ap.add_argument("--cell", default="0.25,0.05,0.25", help="voxel size x,y,z in metres (fine in y keeps floors and treads at the right height)")
    ap.add_argument("--override", action="append", default=[], help="piece=x,y,z voxel size for one piece")
    ap.add_argument("--namespace", default="wh", help="C++ namespace inside pip3D (default wh)")
    a = ap.parse_args()
    out = ["#include \"Physics/Collision/StaticBoxes.hpp\"", "", "namespace pip3D::%s" % a.namespace, "{"]
    names = []
    total = 0
    for path in a.obj:
        name = os.path.splitext(os.path.basename(path))[0].replace("_notile", "")
        if not os.path.exists(path):
            fail(f"{path}: no such file")
        verts, tris = read_obj(path)
        cell = [float(v) for v in a.cell.split(",")]
        for o in a.override:
            k, v = o.split("=")
            if k in name:
                cell = [float(t) for t in v.split(",")]
        size = verts.max(axis=0) - verts.min(axis=0)
        if size.min() < 0.05:
            mn, mx = verts.min(axis=0), verts.max(axis=0)
            solid = None
            boxes = None
            c = [int(round(mn[0] * 100)), int(round((mn[1] - 0.05) * 100)), int(round(mn[2] * 100)), int(round(mx[0] * 100)), int(round(mx[1] * 100)), int(round(mx[2] * 100))]
            if size[1] < 0.05:
                rows = ["{%d, %d, %d, %d, %d, %d}" % tuple(c)]
            else:
                rows = ["{%d, %d, %d, %d, %d, %d}" % tuple(int(round(v * 100)) for v in (mn[0], mn[1], mn[2], mx[0], mx[1], mx[2]))]
            out.append("    inline constexpr StaticBox k_%s[1] = {%s};" % (name, rows[0]))
            names.append((name, 1, size))
            total += 1
            continue
        solid, lo = voxelise(verts, tris, cell)
        boxes = merge(solid)
        cell = np.asarray(cell)
        rows = []
        for x0, y0, z0, x1, y1, z1 in boxes:
            c = [int(round((lo[0] + x0 * cell[0]) * 100)), int(round((lo[1] + y0 * cell[1]) * 100)), int(round((lo[2] + z0 * cell[2]) * 100)),
                 int(round((lo[0] + (x1 + 1) * cell[0]) * 100)), int(round((lo[1] + (y1 + 1) * cell[1]) * 100)), int(round((lo[2] + (z1 + 1) * cell[2]) * 100))]
            rows.append("{%d, %d, %d, %d, %d, %d}" % tuple(c))
        out.append("    inline constexpr StaticBox k_%s[%d] = {%s};" % (name, len(rows), ", ".join(rows)))
        names.append((name, len(rows), size))
        total += len(rows)
    out.append("")
    out.append("    struct Piece { const char *name; const StaticBox *boxes; int count; float w, h, d; };")
    out.append("    inline constexpr Piece kPieces[%d] = {" % len(names))
    for name, n, size in names:
        out.append('        {"%s", k_%s, %d, %.3ff, %.3ff, %.3ff},' % (name, name, n, size[0], size[1], size[2]))
    out.append("    };")
    out.append("}")
    head = banner(__file__, None, f"collision boxes: {a.namespace}", [
        ("Pieces", f"{len(names)}: " + ", ".join(n for n, _, _ in names)), ("Boxes", str(total)),
        ("Units", "centimetres, origin of a piece in the middle of its footprint, on the floor"),
        ("Use", "kPieces[i].boxes -> StaticBoxes")])
    write(a.out, head + "\n" + "\n".join(out) + "\n")
    result(None, a.out, f"{len(names)} pieces, {total} boxes")


if __name__ == "__main__":
    main()
