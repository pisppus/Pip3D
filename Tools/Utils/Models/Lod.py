import heapq
import math

import numpy as np

LEAF_FACES = 256
MAX_NODES = 1024
_MAX_KEPT = 0.75
_COS_FLIP = 0.2
_COS_SAME = 0.98
_BORDER_WEIGHT = 8.0


def _closest(p, a, b, c):
    abx, aby, abz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
    acx, acy, acz = c[0] - a[0], c[1] - a[1], c[2] - a[2]
    apx, apy, apz = p[0] - a[0], p[1] - a[1], p[2] - a[2]
    d1 = abx * apx + aby * apy + abz * apz
    d2 = acx * apx + acy * apy + acz * apz
    if d1 <= 0.0 and d2 <= 0.0:
        wa, wb, wc = 1.0, 0.0, 0.0
    else:
        bpx, bpy, bpz = p[0] - b[0], p[1] - b[1], p[2] - b[2]
        d3 = abx * bpx + aby * bpy + abz * bpz
        d4 = acx * bpx + acy * bpy + acz * bpz
        cpx, cpy, cpz = p[0] - c[0], p[1] - c[1], p[2] - c[2]
        d5 = abx * cpx + aby * cpy + abz * cpz
        d6 = acx * cpx + acy * cpy + acz * cpz
        vc = d1 * d4 - d3 * d2
        vb = d5 * d2 - d1 * d6
        va = d3 * d6 - d5 * d4
        if d3 >= 0.0 and d4 <= d3:
            wa, wb, wc = 0.0, 1.0, 0.0
        elif d6 >= 0.0 and d5 <= d6:
            wa, wb, wc = 0.0, 0.0, 1.0
        elif vc <= 0.0 and d1 >= 0.0 and d3 <= 0.0:
            t = d1 / (d1 - d3)
            wa, wb, wc = 1.0 - t, t, 0.0
        elif vb <= 0.0 and d2 >= 0.0 and d6 <= 0.0:
            t = d2 / (d2 - d6)
            wa, wb, wc = 1.0 - t, 0.0, t
        elif va <= 0.0 and d4 - d3 >= 0.0 and d5 - d6 >= 0.0:
            t = (d4 - d3) / ((d4 - d3) + (d5 - d6))
            wa, wb, wc = 0.0, 1.0 - t, t
        else:
            s = va + vb + vc
            if s <= 0.0:
                wa, wb, wc = 1.0, 0.0, 0.0
            else:
                wb = vb / s
                wc = vc / s
                wa = 1.0 - wb - wc
    qx = wa * a[0] + wb * b[0] + wc * c[0] - p[0]
    qy = wa * a[1] + wb * b[1] + wc * c[1] - p[1]
    qz = wa * a[2] + wb * b[2] + wc * c[2] - p[2]
    return qx * qx + qy * qy + qz * qz, wa, wb, wc


def _surface_dist(pts, tri):
    p = pts[:, None, :]
    a, b, c = tri[None, :, 0], tri[None, :, 1], tri[None, :, 2]
    ab, ac, ap = b - a, c - a, p - a
    d00 = (ab * ab).sum(-1)
    d01 = (ab * ac).sum(-1)
    d11 = (ac * ac).sum(-1)
    d20 = (ap * ab).sum(-1)
    d21 = (ap * ac).sum(-1)
    den = d00 * d11 - d01 * d01
    ok = den > 1e-12
    sden = np.where(ok, den, 1.0)
    v = (d11 * d20 - d01 * d21) / sden
    w = (d00 * d21 - d01 * d20) / sden
    inside = ok & (v >= 0.0) & (w >= 0.0) & (v + w <= 1.0)
    n = np.cross(ab, ac)
    nl = np.sqrt((n * n).sum(-1))
    plane = np.abs((ap * n).sum(-1)) / np.where(nl > 1e-12, nl, 1.0)

    def seg(s, e):
        d = e - s
        t = np.clip(((p - s) * d).sum(-1) / np.maximum((d * d).sum(-1), 1e-12), 0.0, 1.0)
        q = s + t[..., None] * d - p
        return np.sqrt((q * q).sum(-1))

    edge = np.minimum(np.minimum(seg(a, b), seg(b, c)), seg(c, a))
    return np.where(inside, plane, edge).min(axis=1)


def _max_dist(pts, tri):
    if len(pts) == 0 or len(tri) == 0:
        return 0.0
    lo = np.minimum(pts.min(axis=0), tri.reshape(-1, 3).min(axis=0))
    tlo, thi = tri.min(axis=1), tri.max(axis=1)
    span = float((np.maximum(pts.max(axis=0), tri.reshape(-1, 3).max(axis=0)) - lo).max())
    cell = max(float(np.median((thi - tlo).max(axis=1))) * 2.0, span / 64.0, 1e-6)
    bins = {}
    big = []
    for i in range(len(tri)):
        a = np.floor((tlo[i] - lo) / cell).astype(int)
        b = np.floor((thi[i] - lo) / cell).astype(int)
        if (b - a).max() > 3:
            big.append(i)
            continue
        for x in range(a[0], b[0] + 1):
            for y in range(a[1], b[1] + 1):
                for z in range(a[2], b[2] + 1):
                    bins.setdefault((x, y, z), []).append(i)
    keys = np.floor((pts - lo) / cell).astype(int)
    groups = {}
    for i, k in enumerate(map(tuple, keys)):
        groups.setdefault(k, []).append(i)
    worst = 0.0
    for (x, y, z), ids in groups.items():
        cand = set(big)
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    cand.update(bins.get((x + dx, y + dy, z + dz), ()))
        p = pts[ids]
        d = _surface_dist(p, tri[sorted(cand)]) if cand else np.full(len(ids), np.inf)
        far = d > cell
        if far.any():
            d[far] = _surface_dist(p[far], tri)
        worst = max(worst, float(d.max()))
    return worst


def _cross(a, b, c):
    ux, uy, uz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
    vx, vy, vz = c[0] - a[0], c[1] - a[1], c[2] - a[2]
    return (uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx)


def _qadd(q, r):
    for i in range(10):
        q[i] += r[i]


def _plane(q, nx, ny, nz, px, py, pz, w):
    d = -(nx * px + ny * py + nz * pz)
    q[0] += w * nx * nx; q[1] += w * nx * ny; q[2] += w * nx * nz; q[3] += w * nx * d
    q[4] += w * ny * ny; q[5] += w * ny * nz; q[6] += w * ny * d
    q[7] += w * nz * nz; q[8] += w * nz * d; q[9] += w * d * d


def _qeval(q, p):
    x, y, z = p
    return (q[0] * x * x + 2.0 * q[1] * x * y + 2.0 * q[2] * x * z + 2.0 * q[3] * x
            + q[4] * y * y + 2.0 * q[5] * y * z + 2.0 * q[6] * y
            + q[7] * z * z + 2.0 * q[8] * z + q[9])


class _Mesh:

    def __init__(self):
        self.P = []
        self.UV = []
        self.G = []
        self.N = []
        self.corner = []
        self.material = []
        self.blends = {}

    def blend(self, at, normal_of):
        key = (at, self.corner[normal_of][2])
        rid = self.blends.get(key)
        if rid is None:
            rid = len(self.corner)
            self.blends[key] = rid
            c = self.corner[at]
            self.corner.append((c[0], c[1], self.corner[normal_of][2]))
            self.material.append(self.material[at])
            self.G.append(self.G[at])
            self.N.append(self.N[normal_of])
            self.UV.append(self.UV[at])
        return rid


def simplify(m, faces, locked, state, target, cap):
    P, UV, G, N = m.P, m.UV, m.G, m.N
    carried, perr, uverr = state
    nf = len(faces)
    alive = [True] * nf
    vf = {}
    for fi, f in enumerate(faces):
        for k in range(3):
            vf.setdefault(f[k], set()).add(fi)

    edge_count = {}
    for f in faces:
        for k in range(3):
            a, b = f[k], f[(k + 1) % 3]
            key = (a, b) if a < b else (b, a)
            edge_count[key] = edge_count.get(key, 0) + 1

    border = set()
    fixed = set(locked)
    border_deg = {}
    for (a, b), n in edge_count.items():
        if n == 1:
            border_deg[a] = border_deg.get(a, 0) + 1
            border_deg[b] = border_deg.get(b, 0) + 1
        elif n > 2:
            fixed.add(a)
            fixed.add(b)
    for v, n in border_deg.items():
        border.add(v)
        if n != 2:
            fixed.add(v)

    Q = {v: [0.0] * 10 for v in vf}
    for f in faces:
        a, b, c = P[f[0]], P[f[1]], P[f[2]]
        nx, ny, nz = _cross(a, b, c)
        ln = math.sqrt(nx * nx + ny * ny + nz * nz)
        if ln <= 1e-12:
            continue
        w = 0.5 * ln
        nx, ny, nz = nx / ln, ny / ln, nz / ln
        for k in range(3):
            _plane(Q[f[k]], nx, ny, nz, a[0], a[1], a[2], w)
        for k in range(3):
            u, v = f[k], f[(k + 1) % 3]
            key = (u, v) if u < v else (v, u)
            if edge_count.get(key) != 1:
                continue
            pu, pv = P[u], P[v]
            ex, ey, ez = pv[0] - pu[0], pv[1] - pu[1], pv[2] - pu[2]
            bx, by, bz = ey * nz - ez * ny, ez * nx - ex * nz, ex * ny - ey * nx
            lb = math.sqrt(bx * bx + by * by + bz * bz)
            if lb <= 1e-12:
                continue
            wb = _BORDER_WEIGHT * (ex * ex + ey * ey + ez * ez)
            _plane(Q[u], bx / lb, by / lb, bz / lb, pu[0], pu[1], pu[2], wb)
            _plane(Q[v], bx / lb, by / lb, bz / lb, pu[0], pu[1], pu[2], wb)

    stamp = {v: 0 for v in vf}
    heap = []

    def neighbours(v):
        out = set()
        for fi in vf[v]:
            f = faces[fi]
            out.add(f[0]); out.add(f[1]); out.add(f[2])
        out.discard(v)
        return out

    def push(u, v):
        heapq.heappush(heap, (_qeval(Q[u], P[v]), u, v, stamp[u]))

    for u in vf:
        if u in fixed:
            continue
        for v in neighbours(u):
            push(u, v)

    count = nf

    def drop_small(limit):
        nonlocal count
        root = {}

        def find(x):
            while root[x] != x:
                root[x] = root[root[x]]
                x = root[x]
            return x

        for fi in range(nf):
            if alive[fi]:
                f = faces[fi]
                for x in f[:3]:
                    root.setdefault(x, x)
                a = find(f[0])
                root[find(f[1])] = a
                root[find(f[2])] = a
        parts = {}
        for fi in range(nf):
            if alive[fi]:
                parts.setdefault(find(faces[fi][0]), []).append(fi)
        small = []
        for fis in parts.values():
            ids = {x for fi in fis for x in faces[fi][:3]}
            if ids & locked:
                continue
            pts = np.array([P[x] for x in ids])
            diag = float(np.linalg.norm(pts.max(axis=0) - pts.min(axis=0)))
            if diag <= limit:
                small.append((diag, fis, ids))
        small.sort(key=lambda x: x[0])
        for diag, fis, ids in small:
            if count <= target:
                break
            for fi in fis:
                alive[fi] = False
            for x in ids:
                vf[x] = set()
                for i in carried.pop(x, []) + [x]:
                    perr[i] = max(perr.get(i, 0.0), diag)
            count -= len(fis)

    drop_small(0.5 * cap)
    while heap and count > target:
        _, u, v, st = heapq.heappop(heap)
        if st != stamp.get(u) or not vf.get(u) or not vf.get(v):
            continue
        fu, fv = vf[u], vf[v]
        R = fu & fv
        if not R:
            continue
        if len(R) != (1 if u in border else 2):
            continue
        opp = set()
        for r in R:
            f = faces[r]
            for k in range(3):
                if f[k] != u and f[k] != v:
                    opp.add(f[k])
        if neighbours(u) & neighbours(v) != opp:
            continue

        cand = {}
        ok = True
        for r in R:
            f = faces[r]
            au = av = None
            for k in range(3):
                if f[k] == u:
                    au = f[3 + k]
                elif f[k] == v:
                    av = f[3 + k]
            lst = cand.setdefault(G[au], [])
            if lst and G[lst[0]] != G[av]:
                ok = False
                break
            lst.append(av)
        if not ok:
            continue

        pu, pv = P[u], P[v]
        rest = fu - R
        if not rest:
            continue
        best = None
        amap = {}
        fan = []
        for fi in rest:
            f = faces[fi]
            k = 0 if f[0] == u else (1 if f[1] == u else 2)
            au = f[3 + k]
            lst = cand.get(G[au])
            if not lst:
                ok = False
                break
            nu = N[au]
            pick = lst[0]
            if nu is not None:
                bd = -2.0
                for av in lst:
                    nv = N[av]
                    d = 1.0 if nv is None else nu[0] * nv[0] + nu[1] * nv[1] + nu[2] * nv[2]
                    if d > bd:
                        bd, pick = d, av
                if bd < _COS_SAME:
                    pick = m.blend(pick, au)
            amap[fi] = pick
            pts = [P[f[0]], P[f[1]], P[f[2]]]
            n0 = _cross(pts[0], pts[1], pts[2])
            pts[k] = pv
            n1 = _cross(pts[0], pts[1], pts[2])
            l0 = n0[0] * n0[0] + n0[1] * n0[1] + n0[2] * n0[2]
            l1 = n1[0] * n1[0] + n1[1] * n1[1] + n1[2] * n1[2]
            if l1 <= 1e-9 * (l0 + 1e-12):
                ok = False
                break
            dot = n0[0] * n1[0] + n0[1] * n1[1] + n0[2] * n1[2]
            if dot < _COS_FLIP * math.sqrt(l0 * l1):
                ok = False
                break
            fan.append(pts)
            d2, wa, wb, wc = _closest(pu, pts[0], pts[1], pts[2])
            if best is None or d2 < best[0]:
                best = (d2, fi, k, wa, wb, wc)
        if not ok:
            continue

        d2, fi, k, wa, wb, wc = best
        f = faces[fi]
        uv_e = max(uverr.get(u, 0.0), uverr.get(v, 0.0))
        uvs = [UV[f[3]], UV[f[4]], UV[f[5]]]
        uv_u = uvs[k]
        uvs[k] = UV[amap[fi]]
        if uv_u is not None and uvs[0] is not None and uvs[1] is not None and uvs[2] is not None:
            iu = wa * uvs[0][0] + wb * uvs[1][0] + wc * uvs[2][0]
            iv = wa * uvs[0][1] + wb * uvs[1][1] + wc * uvs[2][1]
            duv = math.hypot(iu - uv_u[0], iv - uv_u[1])
            if duv > 1e-7:
                uvo = [UV[f[3]], UV[f[4]], UV[f[5]]]
                ua = abs((uvo[1][0] - uvo[0][0]) * (uvo[2][1] - uvo[0][1])
                         - (uvo[2][0] - uvo[0][0]) * (uvo[1][1] - uvo[0][1]))
                n0 = _cross(P[f[0]], P[f[1]], P[f[2]])
                pa = math.sqrt(n0[0] * n0[0] + n0[1] * n0[1] + n0[2] * n0[2])
                if ua <= 1e-14 or pa <= 1e-12:
                    continue
                uv_e = max(uv_e, duv * math.sqrt(pa / ua))
        if uv_e > cap:
            continue

        for fj in fv - R:
            g = faces[fj]
            fan.append([P[g[0]], P[g[1]], P[g[2]]])
        ids = carried.get(u, []) + [u] + carried.get(v, [])
        dist = _surface_dist(np.array([P[i] for i in ids], dtype=np.float64), np.array(fan, dtype=np.float64))
        if dist.max() > cap:
            continue

        for r in R:
            alive[r] = False
            for x in faces[r][:3]:
                if x != u:
                    vf[x].discard(r)
        old_nb = neighbours(u) - {v}
        for fi in rest:
            f = faces[fi]
            for k in range(3):
                if f[k] == u:
                    f[k] = v
                    f[3 + k] = amap[fi]
            vf[v].add(fi)
        vf[u] = set()
        count -= len(R)
        _qadd(Q[v], Q[u])
        carried[v] = ids
        carried.pop(u, None)
        for i, d in zip(ids, dist.tolist()):
            perr[i] = d
        if uv_e > 0.0:
            uverr[v] = uv_e
        stamp[v] += 1
        if v not in fixed:
            for w in neighbours(v):
                push(v, w)
        for w in old_nb:
            if w not in fixed and vf.get(w):
                push(w, v)

    if count > target:
        drop_small(cap)
    return [faces[i] for i in range(nf) if alive[i]]


def _chunk_tree(lo, hi, faces, idx, leaf, out):
    total = int(faces[idx].sum())
    if total <= leaf or len(idx) == 1:
        out.append(idx)
        return ('leaf', len(out) - 1)
    best = None
    cent = (lo + hi) * 0.5
    for axis in range(3):
        order = idx[np.argsort(cent[idx, axis], kind='stable')]
        l, h, n = lo[order], hi[order], faces[order]
        left = (np.maximum.accumulate(h) - np.minimum.accumulate(l)).sum(axis=1)[:-1]
        right = (np.maximum.accumulate(h[::-1]) - np.minimum.accumulate(l[::-1])).sum(axis=1)[::-1][1:]
        nl = np.cumsum(n)[:-1]
        cost = left * np.ceil(nl / leaf) + right * np.ceil((total - nl) / leaf)
        cost[(nl < total // 4) | (nl > total - total // 4)] = np.inf
        if not np.isfinite(cost).any():
            cost = np.abs(nl - total / 2.0)
        k = int(np.argmin(cost))
        if best is None or cost[k] < best[0]:
            best = (cost[k], order, k + 1)
    _, order, k = best
    a = _chunk_tree(lo, hi, faces, order[:k], leaf, out)
    b = _chunk_tree(lo, hi, faces, order[k:], leaf, out)
    return ('node', a, b)


def build_lods(chunks, raw_vertices, raw_texcoords, qpos, attr_key, snap=1, leaf=LEAF_FACES, budget=None, manual=(),
               auto=True, log=None):
    m = _Mesh()
    pid_of = {}
    corner_of = {}
    group_of = {}

    def record(c, t):
        q = qpos(c[0])
        pid = pid_of.get(q)
        if pid is None:
            pid = len(m.P)
            pid_of[q] = pid
            m.P.append((float(q[0]), float(q[1]), float(q[2])))
        uvk, normal = attr_key(c, t)
        key = (pid, uvk, normal, t['material'])
        rid = corner_of.get(key)
        if rid is None:
            rid = len(m.corner)
            corner_of[key] = rid
            m.corner.append(c)
            m.material.append(t['material'])
            m.G.append(group_of.setdefault((pid, uvk, t['material']), len(group_of)))
            m.N.append(normal)
            if c[1] != -1 and c[1] < len(raw_texcoords):
                uv = raw_texcoords[c[1]]
                m.UV.append((float(uv[0]), float(uv[1])))
            else:
                m.UV.append(None)
        return pid, rid

    chunk_faces = []
    lo = np.zeros((len(chunks), 3))
    hi = np.zeros((len(chunks), 3))
    for ci, ch in enumerate(chunks):
        faces = []
        for t in ch:
            r = [record(c, t) for c in t['corners']]
            if r[0][0] != r[1][0] and r[1][0] != r[2][0] and r[0][0] != r[2][0]:
                faces.append([r[0][0], r[1][0], r[2][0], r[0][1], r[1][1], r[2][1]])
        chunk_faces.append(faces)
        pts = np.array([m.P[pid_of[qpos(c[0])]] for t in ch for c in t['corners']])
        lo[ci] = pts.min(axis=0)
        hi[ci] = pts.max(axis=0)

    sizes = np.array([len(ch) for ch in chunks])
    leaf = max(leaf, int(math.ceil(2.0 * sizes.sum() / MAX_NODES))) if auto else int(sizes.sum())
    leaves = []
    root = _chunk_tree(lo, hi, sizes, np.arange(len(chunks)), leaf, leaves)
    e0 = max(0.25 * snap, float(np.linalg.norm(hi.max(axis=0) - lo.min(axis=0))) / 4000.0)

    nl = len(leaves)
    pmin = [nl] * len(m.P)
    pmax = [-1] * len(m.P)
    for li, idx in enumerate(leaves):
        for ci in idx:
            for f in chunk_faces[ci]:
                for p in f[:3]:
                    if li < pmin[p]:
                        pmin[p] = li
                    if li > pmax[p]:
                        pmax[p] = li

    nodes = []

    def to_tris(faces):
        out = []
        for f in faces:
            corners = [m.corner[f[3]], m.corner[f[4]], m.corner[f[5]]]
            p0, p1, p2 = (raw_vertices[c[0]] for c in corners)
            ux, uy, uz = p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]
            vx, vy, vz = p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]
            nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
            ln = math.sqrt(nx * nx + ny * ny + nz * nz)
            norm = [nx / ln, ny / ln, nz / ln] if ln > 1e-12 else [0.0, 1.0, 0.0]
            out.append({'corners': corners, 'fallback_norm': norm,
                        'cx': (p0[0] + p1[0] + p2[0]) / 3.0, 'cy': (p0[1] + p1[1] + p2[1]) / 3.0,
                        'cz': (p0[2] + p1[2] + p2[2]) / 3.0, 'material': m.material[f[3]]})
        return out

    def extent(faces):
        ids = {p for f in faces for p in f[:3]}
        arr = np.array([m.P[p] for p in ids])
        return float(np.linalg.norm(arr.max(axis=0) - arr.min(axis=0)))

    def reduce(faces, state, lock, cap):
        work = [list(f) for f in faces]
        trial = ({k: list(v) for k, v in state[0].items()}, dict(state[1]), dict(state[2]))
        left = simplify(m, work, lock, trial, len(work) // 2, cap)
        if not left or len(left) > _MAX_KEPT * len(faces):
            return None
        return left, trial

    def add(out, state, kids):
        e = max([0.0] + list(state[1].values()) + [state[2].get(p, 0.0) for f in out for p in f[:3]]
                + [nodes[k]['error'] for k in kids])
        nodes.append({'tris': to_tris(out), 'parent': -1, 'error': e, 'leaf': False, 'children': kids})
        me = len(nodes) - 1
        for k in kids:
            nodes[k]['parent'] = me
        return me

    def merge(a, b):
        carried = dict(a[0])
        for p, ids in b[0].items():
            carried[p] = carried.get(p, []) + ids
        perr = dict(a[1])
        for p, e in b[1].items():
            perr[p] = max(perr.get(p, 0.0), e)
        uverr = dict(a[2])
        for p, e in b[2].items():
            uverr[p] = max(uverr.get(p, 0.0), e)
        return carried, perr, uverr

    def walk(t):
        if t[0] == 'leaf':
            li = t[1]
            nodes.append({'chunks': [chunks[ci] for ci in leaves[li]], 'parent': -1, 'error': 0.0, 'leaf': True,
                          'children': []})
            faces = [f for ci in leaves[li] for f in chunk_faces[ci]]
            return [len(nodes) - 1], faces, ({}, {}, {}), li, li + 1, 0
        ka, fa, sa, lo_a, _, ha = walk(t[1])
        kb, fb, sb, _, hi_b, hb = walk(t[2])
        faces = fa + fb
        kids = ka + kb
        state = merge(sa, sb)
        h = max(ha, hb) + 1
        if len(nodes) >= MAX_NODES:
            return kids, faces, state, lo_a, hi_b, h
        lock = {p for f in faces for p in f[:3] if pmin[p] < lo_a or pmax[p] >= hi_b}
        got = reduce(faces, state, lock, e0 * (1 << (h - 1)))
        if got is None:
            return kids, faces, state, lo_a, hi_b, h
        out, state = got
        return [add(out, state, kids)], out, state, lo_a, hi_b, h

    tops, faces, state, _, _, h = walk(root)

    cap = e0 * (1 << h)
    limit = 0.1 * extent(faces) if faces and auto and not manual else 0.0
    while len(nodes) < MAX_NODES and len(faces) > 24 and cap <= limit:
        got = reduce(faces, state, set(), cap)
        cap *= 2.0
        if got is not None:
            faces, state = got
            tops = [add(faces, state, tops)]

    if manual:
        model_pts = np.array(m.P, dtype=np.float64)
        model_tri = np.array([[m.P[p] for p in f[:3]] for ci in range(len(chunks)) for f in chunk_faces[ci]],
                             dtype=np.float64)
        for level in manual:
            if len(nodes) >= MAX_NODES:
                break
            q = {}
            for t in level:
                for c in t['corners']:
                    q.setdefault(c[0], qpos(c[0]))
            pts = np.array(list(set(q.values())), dtype=np.float64)
            tri = np.array([[q[c[0]] for c in t['corners']] for t in level], dtype=np.float64)
            e = max(_max_dist(model_pts, tri), _max_dist(pts, model_tri), max(nodes[k]['error'] for k in tops))
            nodes.append({'tris': level, 'parent': -1, 'error': e, 'leaf': False, 'children': tops, 'manual': True})
            me = len(nodes) - 1
            for k in tops:
                nodes[k]['parent'] = me
            tops = [me]

    base = sum(len(ch) for ch in chunks)
    if budget is not None:
        size = [sum(len(c) for c in nd['chunks']) if nd['leaf'] else len(nd['tris']) for nd in nodes]
        gone = set()
        while True:
            inner = [i for i, nd in enumerate(nodes) if not nd['leaf'] and i not in gone]
            if not inner or sum(size[i] for i in inner) <= budget * base:
                break
            inner = [i for i in inner if not nodes[i].get('manual')]
            if not inner:
                break
            worst = min(inner, key=lambda i: (sum(size[k] for k in nodes[i]['children']) - size[i]) / size[i])
            nd = nodes[worst]
            for k in nd['children']:
                nodes[k]['parent'] = nd['parent']
            if nd['parent'] >= 0:
                up = nodes[nd['parent']]['children']
                up.remove(worst)
                up.extend(nd['children'])
            gone.add(worst)
        nodes = [nd if i not in gone else None for i, nd in enumerate(nodes)]

    live = [i for i, nd in enumerate(nodes) if nd is not None]
    order = [i for i in live if nodes[i]['leaf']] + [i for i in live if not nodes[i]['leaf']]
    remap = {old: new for new, old in enumerate(order)}
    out = []
    for old in order:
        nd = dict(nodes[old])
        nd['parent'] = remap[nd['parent']] if nd['parent'] >= 0 else -1
        nd['children'] = [remap[k] for k in nd['children']]
        out.append(nd)
    if log:
        inner = [nd for nd in out if not nd['leaf']]
        log(f"  LOD: {nl} leaves + {len(inner)} simplified nodes, {sum(len(nd['tris']) for nd in inner)} extra faces "
            f"over {base}")
    return out
