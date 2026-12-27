import math
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from Common import UTILS, banner, fail, load, result, write

import Convert as S

JOINTS = [
    ("Pelvis", -1, "pelvis"),
    ("Spine1", 0, "spine_01"),
    ("Spine2", 1, "spine_02"),
    ("Spine3", 2, "spine_03"),
    ("Neck", 3, "neck_01"),
    ("Head", 4, "Head"),
    ("ClavicleL", 3, "clavicle_l"),
    ("ArmL", 6, "upperarm_l"),
    ("ForearmL", 7, "lowerarm_l"),
    ("HandL", 8, "hand_l"),
    ("ClavicleR", 3, "clavicle_r"),
    ("ArmR", 10, "upperarm_r"),
    ("ForearmR", 11, "lowerarm_r"),
    ("HandR", 12, "hand_r"),
    ("ThighL", 0, "thigh_l"),
    ("ShinL", 14, "calf_l"),
    ("FootL", 15, "foot_l"),
    ("ToeL", 16, "ball_l"),
    ("ThighR", 0, "thigh_r"),
    ("ShinR", 18, "calf_r"),
    ("FootR", 19, "foot_r"),
    ("ToeR", 20, "ball_r"),
]
N = len(JOINTS)
PARENT = [p for _, p, _ in JOINTS]
CHILD = [-1] * N
for _i, _p in enumerate(PARENT):
    if _p >= 0 and CHILD[_p] < 0:
        CHILD[_p] = _i
CHILD[3] = 4
CHILD[5] = -1

CLIPS = [
    ("idle", "Idle_Loop", True),
    ("walk", "Walk_Loop", True),
    ("run", "Jog_Fwd_Loop", True),
    ("sprint", "Sprint_Loop", True),
    ("jumpStart", "Jump_Start", False),
    ("air", "Jump_Loop", True),
    ("land", "Jump_Land", False),
    ("crouchIdle", "Crouch_Idle_Loop", True),
    ("crouchWalk", "Crouch_Fwd_Loop", True),
]


def qconj(q):
    return (-q[0], -q[1], -q[2], q[3])


def qmul(a, b):
    return S.qmul(a, b)


def qrot(q, v):
    x, y, z, w = q
    t = (2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0]))
    return (v[0] + w * t[0] + (y * t[2] - z * t[1]), v[1] + w * t[1] + (z * t[0] - x * t[2]), v[2] + w * t[2] + (x * t[1] - y * t[0]))


def vsub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def vadd(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def vscale(a, s):
    return (a[0] * s, a[1] * s, a[2] * s)


def vlen(a):
    return math.sqrt(a[0] ** 2 + a[1] ** 2 + a[2] ** 2)


def vnorm(a):
    l = vlen(a)
    return (a[0] / l, a[1] / l, a[2] / l) if l > 1e-9 else (0.0, 1.0, 0.0)


def vdot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def vcross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def vlerp(a, b, t):
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)


def q_from_to(a, b):
    d = vdot(a, b)
    if d > 0.999999:
        return (0.0, 0.0, 0.0, 1.0)
    if d < -0.999999:
        axis = vcross(a, (1.0, 0.0, 0.0))
        if vlen(axis) < 1e-6:
            axis = vcross(a, (0.0, 1.0, 0.0))
        axis = vnorm(axis)
        return (axis[0], axis[1], axis[2], 0.0)
    c = vcross(a, b)
    return S.qnorm((c[0], c[1], c[2], 1.0 + d))


class Library:
    def __init__(self, folder):
        self.g = S.Glb(os.path.join(folder, "UAL1_Standard.glb"))
        self.rm = S.Glb(os.path.join(folder, "UAL1_Standard_RM.glb"))
        j = self.g.j
        self.nodes = j["nodes"]
        self.parent_of = {}
        for i, n in enumerate(self.nodes):
            for c in n.get("children", []):
                self.parent_of[c] = i
        sk = j["skins"][0]
        self.joint_node = {self.nodes[n]["name"]: n for n in sk["joints"]}
        ibm = self.g.accessor(sk["inverseBindMatrices"])
        mesh_node = next(i for i, n in enumerate(self.nodes) if n.get("skin") == 0)
        self.mesh_inv = S.inv_rigid(self._world_rest(mesh_node))
        self.bind_pos = []
        self.bind_rot = []
        for k, jn in enumerate(sk["joints"]):
            pass
        by_name = {self.nodes[n]["name"]: k for k, n in enumerate(sk["joints"])}
        for _, _, src in JOINTS:
            f = ibm[by_name[src]]
            im = [[f[c * 4 + r] for c in range(4)] for r in range(4)]
            b = S.inv_rigid(im)
            self.bind_pos.append((b[0][3], b[1][3], b[2][3]))
            self.bind_rot.append(S.quat_of(b))
        self.height = max(p[1] for p in self._mesh_points()) - min(p[1] for p in self._mesh_points())

    def _world_rest(self, i):
        m = S.node_local(self.nodes[i])
        while i in self.parent_of:
            i = self.parent_of[i]
            m = S.mul(S.node_local(self.nodes[i]), m)
        return m

    def _mesh_points(self):
        out = []
        for pr in self.g.j["meshes"][0]["primitives"]:
            out += self.g.accessor(pr["attributes"]["POSITION"])
        return out

    def _anim(self, glb, name):
        for a in glb.j["animations"]:
            if a["name"] == name:
                return a
        fail("no animation " + name)

    def _tracks(self, glb, anim):
        tr = {}
        for ch in anim["channels"]:
            node = glb.j["nodes"][ch["target"]["node"]]["name"]
            smp = anim["samplers"][ch["sampler"]]
            tr[(node, ch["target"]["path"])] = (glb.accessor(smp["input"]), glb.accessor(smp["output"]))
        return tr

    @staticmethod
    def _sample(times, vals, t, quat):
        if t <= times[0]:
            return vals[0]
        if t >= times[-1]:
            return vals[-1]
        lo = 0
        while times[lo + 1] < t:
            lo += 1
        u = (t - times[lo]) / (times[lo + 1] - times[lo])
        a, b = vals[lo], vals[lo + 1]
        return S.qslerp(a, b, u) if quat else tuple(x + (y - x) * u for x, y in zip(a, b))

    def world_pose(self, tracks, t):
        cache = {}

        def local(name):
            n = self.nodes[self.joint_node[name]]
            q = tuple(n.get("rotation", (0, 0, 0, 1)))
            p = tuple(n.get("translation", (0, 0, 0)))
            if (name, "rotation") in tracks:
                q = tuple(self._sample(*tracks[(name, "rotation")], t, True))
            if (name, "translation") in tracks:
                p = tuple(self._sample(*tracks[(name, "translation")], t, False))
            return q, p

        def chain(i):
            if i in cache:
                return cache[i]
            n = self.nodes[i]
            name = n.get("name", "")
            if name in self.joint_node and self.joint_node[name] == i:
                q, p = local(name)
            else:
                m = S.node_local(n)
                q, p = S.quat_of(m), (m[0][3], m[1][3], m[2][3])
            if i in self.parent_of:
                pq, pp = chain(self.parent_of[i])
                res = (qmul(pq, q), vadd(pp, qrot(pq, p)))
            else:
                res = (q, p)
            cache[i] = res
            return res

        mq = S.quat_of(self.mesh_inv)
        mp = (self.mesh_inv[0][3], self.mesh_inv[1][3], self.mesh_inv[2][3])
        rot, pos = [], []
        for _, _, src in JOINTS:
            q, p = chain(self.joint_node[src])
            rot.append(qmul(mq, q))
            pos.append(vadd(qrot(mq, p), mp))
        return rot, pos

    def clip(self, name, loops, fps=30.0):
        anim = self._anim(self.g, name)
        tracks = self._tracks(self.g, anim)
        t_end = max(t[0][-1] for t in tracks.values())
        frames = max(2, int(round(t_end * fps)))
        n = frames if loops else frames + 1
        out = []
        for k in range(n):
            out.append(self.world_pose(tracks, k / fps))
        length = frames / fps if loops else (n - 1) / fps
        return out, length

    def ground_speed(self, name):
        anim = self._anim(self.rm, name)
        tracks = self._tracks(self.rm, anim)
        t_end = max(t[0][-1] for t in tracks.values())
        _, p0 = self.world_pose(tracks, 0.0)
        _, p1 = self.world_pose(tracks, t_end)
        d = math.hypot(p1[0][0] - p0[0][0], p1[0][2] - p0[0][2])
        return d / t_end if t_end > 0 else 0.0


def normalise(points, height, front="auto"):
    ys = [p[1] for p in points]
    lo, hi = min(ys), max(ys)
    H = hi - lo
    feet = [p for p in points if p[1] < lo + 0.05 * H]
    shin = [p for p in points if lo + 0.2 * H < p[1] < lo + 0.4 * H]
    cf = [sum(p[k] for p in feet) / len(feet) for k in range(3)]
    cs = [sum(p[k] for p in shin) / len(shin) for k in range(3)]
    dx, dz = cf[0] - cs[0], cf[2] - cs[2]
    if front == "auto":
        if abs(dz) >= abs(dx):
            yaw = 0.0 if dz > 0 else 180.0
        else:
            yaw = 90.0 if dx > 0 else -90.0
    else:
        yaw = {"+z": 0.0, "-z": 180.0, "+x": 90.0, "-x": -90.0}[front]
    a = math.radians(yaw)
    ca, sa = math.cos(a), math.sin(a)

    def turn(p):
        if yaw == 0.0:
            return p
        x, y, z = p
        return (ca * x - sa * z, y, sa * x + ca * z)

    pts = [turn(p) for p in points]
    xs = [p[0] for p in pts]
    cx = (min(xs) + max(xs)) * 0.5
    scale = height / H
    cz = 0.0

    def f(p):
        q = turn(p)
        return ((q[0] - cx) * scale, (q[1] - lo) * scale, (q[2] - cz) * scale)

    return f


class Fit:
    def __init__(self, pts, lib, overrides=None):
        H = max(p[1] for p in pts)
        self.H = H
        th = lib.height

        def frac(i):
            return lib.bind_pos[i][1] / th

        def pick(lo, hi, extra=None):
            return [p for p in pts if lo * H <= p[1] <= hi * H and (extra is None or extra(p))]

        def mean(ps, k):
            return sum(p[k] for p in ps) / len(ps) if ps else 0.0

        J = [None] * N
        shank_l = pick(0.1, 0.4, lambda p: p[0] > 0.02 * H)
        shank_r = pick(0.1, 0.4, lambda p: p[0] < -0.02 * H)
        lx = abs(mean(shank_l, 0) - mean(shank_r, 0)) * 0.5 if shank_l and shank_r else 0.09 * H
        lz = mean(shank_l + shank_r, 2)
        foot_pts = pick(0.0, 0.06)
        toe_z = max(p[2] for p in foot_pts) if foot_pts else lz + 0.12 * H
        ankle_y = 0.045 * H
        torso_z = mean(pick(0.55, 0.78, lambda p: abs(p[0]) < 0.12 * H), 2)
        hip_y = frac(14) * H
        J[0] = (0.0, frac(0) * H, torso_z)
        for side, sx in (("L", 1.0), ("R", -1.0)):
            t, c, f, b = (14, 15, 16, 17) if side == "L" else (18, 19, 20, 21)
            J[t] = (sx * lx * 0.95, hip_y, mean(pick(0.40, 0.55), 2) if pick(0.40, 0.55) else lz)
            J[f] = (sx * lx, ankle_y, lz - 0.02 * H)
            knee_y = frac(15) * H
            J[c] = (sx * lx, knee_y, lz + 0.01 * H)
            J[b] = (sx * lx, 0.012 * H, lz + (toe_z - lz) * 0.55)
        for i in (1, 2, 3, 4, 5):
            J[i] = (0.0, frac(i) * H, torso_z)
        chest = pick(0.68, 0.78, lambda p: abs(p[0]) < 0.2 * H)
        half = max(abs(p[0]) for p in chest) if chest else 0.13 * H
        sh_y = frac(7) * H
        sh_x = max(half * 0.92, 0.09 * H)
        for side, sx in (("L", 1.0), ("R", -1.0)):
            c, a, fa, h = (6, 7, 8, 9) if side == "L" else (10, 11, 12, 13)
            J[c] = (sx * 0.02 * H, frac(6) * H, J[3][2] + 0.01 * H)
            shoulder = (sx * sh_x, sh_y, J[3][2])
            J[a] = shoulder
            arm = [p for p in pts if p[0] * sx > sh_x * 1.05 and 0.3 * H < p[1] < sh_y + 0.04 * H]
            if not arm:
                arm = [p for p in pts if p[0] * sx > 0.5 * sh_x and 0.3 * H < p[1] < sh_y]
            tip = max(arm, key=lambda p: vlen(vsub(p, shoulder)))
            reach = vlen(vsub(tip, shoulder))
            hand = 0.09 * H
            wrist = vlerp(shoulder, tip, max(0.2, 1.0 - hand / reach))
            J[h] = wrist
            J[fa] = vlerp(shoulder, wrist, 0.52)
        if overrides:
            for k, v in overrides.items():
                J[[j[0] for j in JOINTS].index(k)] = tuple(v)
        self.J = J
        self.torso = (min(half, abs(J[7][0])) * 0.9, sh_y + 0.02)


def seg_d2(p, a, b):
    ab = vsub(b, a)
    l2 = vdot(ab, ab)
    t = 0.0
    if l2 > 1e-12:
        t = max(0.0, min(1.0, vdot(vsub(p, a), ab) / l2))
    c = vadd(a, vscale(ab, t))
    d = vsub(p, c)
    return vdot(d, d)


ARM_BONES = (7, 8, 9, 11, 12, 13)
TORSO = None


def bone_d2(p, J, tips, b):
    d = seg_d2(p, J[b], tips[b])
    if TORSO and b in ARM_BONES and abs(p[0]) < TORSO[0] and p[1] < TORSO[1]:
        d = d * 6.0 + 1e-3
    return d


def weights(p, J, tips, owner=None):
    if owner is None:
        owner = min(range(N), key=lambda b: bone_d2(p, J, tips, b))
    cand = [owner]
    if PARENT[owner] >= 0:
        cand.append(PARENT[owner])
    cand += [i for i in range(N) if PARENT[i] == owner]
    top = []
    for b in cand:
        s = (1.5 if b == owner else 1.0) / (bone_d2(p, J, tips, b) + 2.5e-5)
        top.append((s, b))
    top.sort(reverse=True)
    s0, b0 = top[0]
    if len(top) == 1:
        return b0, b0, 0
    s1, b1 = top[1]
    f = s1 / (s0 + s1)
    if f < 0.03:
        return b0, b0, 0
    return b0, b1, int(round(f * 255))


def bone_tips(J):
    tips = []
    for b in range(N):
        c = CHILD[b]
        if c >= 0:
            tips.append(J[c])
        else:
            par = PARENT[b]
            d = vnorm(vsub(J[b], J[par])) if par >= 0 else (0.0, 1.0, 0.0)
            tips.append(vadd(J[b], vscale(d, 0.08)))
    return tips


class Rig:
    def __init__(self, lib, J):
        self.lib = lib
        self.J = J
        sb = lib.bind_rot
        spos = lib.bind_pos
        tb = [None] * N
        corr = [None] * N
        for b in range(N):
            c = CHILD[b]
            if c >= 0:
                ds = vnorm(vsub(spos[c], spos[b]))
                dt = vnorm(vsub(J[c], J[b]))
                corr[b] = q_from_to(ds, dt)
            else:
                corr[b] = corr[PARENT[b]] if PARENT[b] >= 0 else (0.0, 0.0, 0.0, 1.0)
        for b in range(N):
            tb[b] = S.qnorm(qmul(corr[b], sb[b]))
        self.bind_rot = tb
        self.src_bind_rot = sb
        self.local_rot = []
        self.local_pos = []
        for b in range(N):
            p = PARENT[b]
            if p < 0:
                self.local_rot.append(tb[b])
                self.local_pos.append(J[b])
            else:
                inv = qconj(tb[p])
                self.local_rot.append(S.qnorm(qmul(inv, tb[b])))
                self.local_pos.append(qrot(inv, vsub(J[b], J[p])))
        self.scale = J[5][1] / lib.bind_pos[5][1] if lib.bind_pos[5][1] > 0 else 1.0

    def retarget(self, frames):
        out = []
        for rot_s, pos_s in frames:
            world = [S.qnorm(rot_s[b]) for b in range(N)]
            local = []
            for b in range(N):
                p = PARENT[b]
                local.append(world[b] if p < 0 else S.qnorm(qmul(qconj(world[p]), world[b])))
            dp = vsub(pos_s[0], self.lib.bind_pos[0])
            pelvis = vadd(self.J[0], vscale(dp, self.scale))
            out.append((local, pelvis))
        return out


def feet_events(frames, lib_scale_unused=1.0):
    ev = []
    n = len(frames)
    for side, idx in (("L", 16), ("R", 20)):
        ys = [frames[k][1][idx][1] for k in range(n)]
        for k in range(n):
            a, b, c = ys[(k - 1) % n], ys[k], ys[(k + 1) % n]
            if b <= a and b < c and b < min(ys) + 0.35 * (max(ys) - min(ys)):
                ev.append((k, 1 if side == "L" else 2))
    return sorted(ev)


def read_mesh(path):
    g = S.Glb(path)
    j = g.j
    nodes = j["nodes"]
    parent_of = {}
    for i, n in enumerate(nodes):
        for c in n.get("children", []):
            parent_of[c] = i

    def world(i):
        m = S.node_local(nodes[i])
        while i in parent_of:
            i = parent_of[i]
            m = S.mul(S.node_local(nodes[i]), m)
        return m

    parts = []
    for i, n in enumerate(nodes):
        if "mesh" not in n:
            continue
        W = world(i)
        for pr in j["meshes"][n["mesh"]]["primitives"]:
            a = pr["attributes"]
            pos = [S.apply(W, p) for p in g.accessor(a["POSITION"])]
            if "NORMAL" in a:
                nr = []
                for v in g.accessor(a["NORMAL"]):
                    t = tuple(sum(W[r][k] * v[k] for k in range(3)) for r in range(3))
                    nr.append(vnorm(t))
            else:
                nr = None
            idx = g.accessor(pr["indices"]) if "indices" in pr else list(range(len(pos)))
            tris = [(idx[k], idx[k + 1], idx[k + 2]) for k in range(0, len(idx), 3)]
            vol = 0.0
            for ta, tb, tc in tris:
                pa, pb, pc = pos[ta], pos[tb], pos[tc]
                vol += (pa[0] * (pb[1] * pc[2] - pb[2] * pc[1]) - pa[1] * (pb[0] * pc[2] - pb[2] * pc[0]) + pa[2] * (pb[0] * pc[1] - pb[1] * pc[0])) / 6.0
            if vol < 0:
                tris = [(a, c, b) for a, b, c in tris]
                if nr is not None:
                    nr = [(-n[0], -n[1], -n[2]) for n in nr]
            col = (200, 200, 200)
            if "material" in pr:
                bc = j["materials"][pr["material"]].get("pbrMetallicRoughness", {}).get("baseColorFactor")
                if bc:
                    col = tuple(int(round(min(max(c, 0.0), 1.0) ** (1 / 2.2) * 255)) for c in bc[:3])
            parts.append({"color": col, "pts": pos, "nrm": nr, "tris": tris, "node": nodes[i].get("name", "")})
    return parts


def qi16(v):
    return int(round(max(-1.0, min(1.0, v)) * 32767))


def generate(glb, out, name, args):
    args.glb = glb
    if args.joints and not os.path.isabs(args.joints) and not os.path.exists(args.joints):
        args.joints = os.path.join(os.path.dirname(os.path.abspath(glb)), args.joints)
    lib = Library(args.motion)
    raw = read_mesh(glb)
    allp = [p for part in raw for p in part["pts"]]
    norm = normalise(allp, args.height, args.front)
    o0 = norm((0.0, 0.0, 0.0))
    ex = vsub(norm((1.0, 0.0, 0.0)), o0)
    ey = vsub(norm((0.0, 1.0, 0.0)), o0)
    ez = vsub(norm((0.0, 0.0, 1.0)), o0)
    for part in raw:
        part["pts"] = [norm(p) for p in part["pts"]]
        if part["nrm"]:
            part["nrm"] = [vnorm((n[0] * ex[0] + n[1] * ey[0] + n[2] * ez[0], n[0] * ex[1] + n[1] * ey[1] + n[2] * ez[1],
                                  n[0] * ex[2] + n[1] * ey[2] + n[2] * ez[2])) for n in part["nrm"]]
    pts = [p for part in raw for p in part["pts"]]
    over = None
    if args.joints:
        import json
        with open(args.joints, encoding="utf-8") as f:
            over = json.load(f)
    fit = Fit(pts, lib, over)
    J = fit.J
    cz = (min(p[2] for p in pts) + max(p[2] for p in pts)) * 0.5
    for part in raw:
        part["pts"] = [(p[0], p[1], p[2] - cz) for p in part["pts"]]
    pts = [p for part in raw for p in part["pts"]]
    J = [(j[0], j[1], j[2] - cz) for j in J]
    fit.J = J
    global TORSO
    TORSO = None if args.rigid_parts else fit.torso
    tips = bone_tips(J)
    rig = Rig(lib, J)

    clip_defs = []
    for role, lib_name, loops in CLIPS:
        frames, length = lib.clip(lib_name, loops)
        local = rig.retarget(frames)
        walking = role in ("walk", "run", "sprint", "crouchWalk")
        events = feet_events(frames) if walking else []
        speed = lib.ground_speed(lib_name) * (args.height / lib.height) if walking else 0.0
        clip_defs.append((role, loops, length, local, events, speed))

    if args.rigid_parts:
        parts = rigid_meshes(raw, J, tips, rig, args)
        write_header(out, name, rig, None, clip_defs, args, parts)
        result(args.glb, out, f"{parts['count']} parts on {len(parts['bones'])} bones, {parts['tris']} tris, {len(clip_defs)} clips")
        return

    groups = []
    for part in raw:
        if part["color"] not in groups:
            groups.append(part["color"])
    verts = []
    tris_by_group = {c: [] for c in groups}
    key_of = {}
    for part in raw:
        owner = None
        if args.rigid_parts:
            cen = tuple(sum(p[k] for p in part["pts"]) / len(part["pts"]) for k in range(3))
            owner = min(range(N), key=lambda b: seg_d2(cen, J[b], tips[b]))
        remap = []
        for i, p in enumerate(part["pts"]):
            nrm = part["nrm"][i] if part["nrm"] else (0.0, 1.0, 0.0)
            hard = (round(nrm[0] * 50), round(nrm[1] * 50), round(nrm[2] * 50)) if owner is not None else ()
            key = (round(p[0] * 1e4), round(p[1] * 1e4), round(p[2] * 1e4)) + hard + (part["color"], owner)
            if key not in key_of:
                b0, b1, w1 = weights(p, J, tips, owner)
                if owner is not None:
                    b1, w1 = b0, 0
                key_of[key] = len(verts)
                verts.append([p[0], p[1], p[2], b0, b1, w1, list(nrm)])
            else:
                acc = verts[key_of[key]][6]
                for k in range(3):
                    acc[k] += nrm[k]
            remap.append(key_of[key])
        for a, b, c in part["tris"]:
            ta, tb, tc = remap[a], remap[b], remap[c]
            if ta != tb and tb != tc and ta != tc:
                tris_by_group[part["color"]].append((ta, tb, tc))
    for v in verts:
        v[6] = vnorm(tuple(v[6]))
    group_faces = []
    ordered = []
    for col in groups:
        group_faces.append((col, len(tris_by_group[col])))
        ordered += tris_by_group[col]
    tables = skin_tables(verts, ordered, group_faces)
    write_header(out, name, rig, tables, clip_defs, args)
    result(args.glb, out, f"{N} bones, {len(ordered)} tris, {len(clip_defs)} clips")


def rigid_meshes(raw, J, tips, rig, args):
    import io
    C = load(os.path.join(UTILS, "Models", "Convert.py"), "ModelConvert")
    min_enclosing_ball = load(os.path.join(UTILS, "Models", "Obj.py"), "Obj").min_enclosing_ball

    by_bone = {}
    area = {}
    for part in raw:
        cen = tuple(sum(p[k] for p in part["pts"]) / len(part["pts"]) for k in range(3))
        owner = min(range(N), key=lambda b: seg_d2(cen, J[b], tips[b]))
        e = by_bone.setdefault(owner, {"verts": [], "norms": [], "tris": []})
        inv = qconj(rig.bind_rot[owner])
        base = len(e["verts"])
        for i, p in enumerate(part["pts"]):
            e["verts"].append(list(qrot(inv, vsub(p, J[owner]))))
            e["norms"].append(list(vnorm(qrot(inv, part["nrm"][i]))) if part["nrm"] else [0.0, 1.0, 0.0])
        mat = "c_%d_%d_%d" % part["color"]
        for a, b, c in part["tris"]:
            pa, pb, pc = e["verts"][base + a], e["verts"][base + b], e["verts"][base + c]
            fn = vnorm(vcross(vsub(pb, pa), vsub(pc, pa)))
            e["tris"].append({"corners": [(base + a, -1, base + a), (base + b, -1, base + b), (base + c, -1, base + c)],
                              "fallback_norm": fn, "material": mat, "color": part["color"]})
        xs = [p[0] for p in part["pts"]]
        ys = [p[1] for p in part["pts"]]
        zs = [p[2] for p in part["pts"]]
        area[part["color"]] = area.get(part["color"], 0.0) + (max(xs) - min(xs)) * (max(ys) - min(ys)) * (max(zs) - min(zs))
    body = tuple(int(v) for v in args.body_color.split(",")) if args.body_color else max(area, key=area.get)

    white = (255, 255, 255)
    out = io.StringIO()
    bones = []
    total_tris = 0
    for owner in sorted(by_bone):
        e = by_bone[owner]
        tinted = [t for t in e["tris"] if t["color"] in (body, (0, 0, 0))]
        fixed = [t for t in e["tris"] if t["color"] not in (body, (0, 0, 0))]
        for tris, tint in ((tinted, True), (fixed, False)):
            if not tris:
                continue
            for t in tris:
                if t["color"] == body:
                    t["color"] = white
                    t["material"] = "c_body"
            mats = {t["material"]: {"color": t["color"]} for t in tris}
            tris.sort(key=lambda t: t["material"])
            mesh = C.build_chunked_mesh(tris, e["verts"], e["norms"], [], False, 0, False, center=(0.0, 0.0, 0.0), pos_snap=16, store_uv=False)
            subs = C.build_submesh_ranges(mesh["face_materials"], mats, 0)
            bcx, bcy, bcz, br = min_enclosing_ball(*C._grid_positions(mesh), iterations=128)
            reach = max(max(abs(c) for c in v) for v in e["verts"])
            size = 2.0 * reach
            var = JOINTS[owner][0].lower() + ("" if tint else "_trim")
            C._emit_geometry(out, var, mesh, subs)
            bones.append({"bone": owner, "var": var, "mesh": mesh, "subs": subs, "size": size, "ball": (bcx, bcy, bcz, br), "tint": tint})
            total_tris += len(mesh["faces"])
    return {"text": out.getvalue(), "bones": bones, "body": body, "count": len(raw), "tris": total_tris}


def skin_tables(verts, tris, group_faces):
    def morton_sort(ts):
        mn = [min(v[k] for v in verts) for k in range(3)]
        mx = [max(v[k] for v in verts) for k in range(3)]
        ext = [max(mx[k] - mn[k], 1e-6) for k in range(3)]

        def spread(v):
            v &= 0x3FF
            v = (v | (v << 16)) & 0x030000FF
            v = (v | (v << 8)) & 0x0300F00F
            v = (v | (v << 4)) & 0x030C30C3
            v = (v | (v << 2)) & 0x09249249
            return v

        def key(t):
            q = [int(min(max((sum(verts[i][k] for i in t) / 3.0 - mn[k]) / ext[k], 0.0), 1.0) * 1023) for k in range(3)]
            return spread(q[0]) | (spread(q[1]) << 1) | (spread(q[2]) << 2)

        return [ts[i] for i in sorted(range(len(ts)), key=lambda i: (key(ts[i]), i))]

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

    ms = []
    pos = 0
    for _, cnt in group_faces:
        ms += morton_sort(tris[pos:pos + cnt])
        pos += cnt
    plan_in = chunkify(tris)
    plan_m = chunkify(ms)
    if len(plan_in[1]) <= len(plan_m[1]):
        chunks, srcof, local = plan_in
        faces = tris
    else:
        chunks, srcof, local = plan_m
        faces = ms
    mx = max(max(abs(v[k]) for v in verts) for k in range(3))
    mn = [min(v[k] for v in verts) for k in range(3)]
    mxv = [max(v[k] for v in verts) for k in range(3)]
    ctr = [(mn[k] + mxv[k]) * 0.5 for k in range(3)]
    max_r = max(math.sqrt(sum((v[k] - ctr[k]) ** 2 for k in range(3))) for v in verts)
    reach = mx + 0.8
    return {"chunks": chunks, "srcof": srcof, "local": local, "faces": faces, "verts": verts, "groups": group_faces,
            "reach": reach, "qs": reach / 32767.0, "ctr": ctr, "max_r": max_r}


def fl(v):
    t = "%.9g" % v
    return t + "f" if ("." in t or "e" in t) else t + ".0f"


def arr(vals, per=24):
    return "\n".join("    " + ", ".join(str(v) for v in vals[i:i + per]) + "," for i in range(0, len(vals), per))


def write_header(out, name, rig, T, clip_defs, args, rigid=None):
    o = []
    tool = os.path.join(os.path.dirname(os.path.abspath(__file__)), "Convert.py")
    body = (f"{rigid['count']} rigid parts on {len(rigid['bones'])} bones, {rigid['tris']} triangles (flash meshes)"
            if rigid else f"{len(T['faces'])} skinned triangles in {len(T['chunks'])} chunks")
    o.append(banner(tool, args.glb, f"character: {name}", [
        ("Skeleton", f"humanoid, {N} bones, {args.height:g} m tall"), ("Body", body),
        ("Clips", ", ".join(c[0] for c in clip_defs))] + S.Glb(args.glb).credit() + [
        ("Motion", "Universal Animation Library by Quaternius, CC0"), ("Use", f"new Character({name})")]))
    o.append('#include <cstdint>\n\n#include "Pip3D.hpp"\n#include "Scene/Character/Asset.hpp"\n')
    o.append("namespace pip3D::detail::character_%s\n{" % name)
    o.append("    inline constexpr Bone kBones[%d] = {" % N)
    for b, (nm, par, _) in enumerate(JOINTS):
        p, q = rig.local_pos[b], rig.local_rot[b]
        o.append('        {"%s", %d, %s, %s, %s, Quaternion(%s, %s, %s, %s)},' % (nm, par, fl(p[0]), fl(p[1]), fl(p[2]), fl(q[0]), fl(q[1]), fl(q[2]), fl(q[3])))
    o.append("    };\n")
    if rigid:
        o.append(rigid["text"])
    chunks = T["chunks"] if T else []
    cl = []
    off = 0
    for f0, nfc, r0, nr in chunks:
        cl.append("        {-32768, -32768, -32768, 32767, 32767, 32767, %d, %d, %d, %d, %d, 0, 0, 0, 0}," % (off, f0, nr, nr, nfc))
        off += nr * 8
    if T:
        o.append("    inline constexpr detail::MeshChunk kChunks[%d] = {\n" % len(chunks) + "\n".join(cl) + "\n    };")
        write_skin_tables(o, T)
    write_clips(o, clip_defs)
    write_asset(o, name, T, rigid, args)
    write(out, "\n".join(o) + "\n")


def write_skin_tables(o, T):
    verts = T["verts"]
    local = T["local"]
    nf = len(T["faces"])
    fs = ["{%d, %d, %d, %d, %d, %d}" % (local[i * 3], local[i * 3 + 1], local[i * 3 + 2], local[i * 3], local[i * 3 + 1], local[i * 3 + 2]) for i in range(nf)]
    o.append("    inline constexpr detail::Face kFaces[%d] = {\n" % nf + "\n".join("        " + ", ".join(fs[i:i + 6]) + "," for i in range(0, len(fs), 6)) + "\n    };")
    rl = []
    qs = T["qs"]
    for v in T["srcof"]:
        vv = verts[v]
        q = [int(round(min(max(vv[k] / qs, -32767.0), 32767.0))) for k in range(3)]
        n = vv[6]
        rl.append("{{%d, %d, %d}, {%d, %d, %d}, %d, %d, %d}" % (q[0], q[1], q[2], int(round(n[0] * 127)), int(round(n[1] * 127)), int(round(n[2] * 127)), vv[3], vv[4], vv[5]))
    o.append("    inline constexpr SkinRec kRecs[%d] = {\n" % len(rl) + "\n".join("        " + ", ".join(rl[i:i + 3]) + "," for i in range(0, len(rl), 3)) + "\n    };")
    subs = []
    start = 0
    for col, cnt in T["groups"]:
        subs.append("{%d, %d, rgb(%d, %d, %d)}" % (start, cnt, col[0], col[1], col[2]))
        start += cnt
    o.append("    inline constexpr detail::SubMesh kSubs[%d] = {%s};\n" % (len(subs), ", ".join(subs)))


def write_clips(o, clip_defs):
    o.append("    inline constexpr uint8_t kPelvisTrack[1] = {0};\n")
    for role, loops, length, local_frames, events, speed in clip_defs:
        frames = len(local_frames)
        rv = []
        prev = None
        for lf, _ in local_frames:
            row = []
            for b in range(N):
                q = lf[b]
                if prev is not None and sum(x * y for x, y in zip(q, prev[b])) < 0:
                    q = tuple(-c for c in q)
                row.append(q)
            prev = row
            for q in row:
                rv += [qi16(c) for c in q]
        pv = []
        for _, pel in local_frames:
            pv += [int(round(c * 1000)) for c in pel]
        o.append("    inline constexpr int16_t k_%s_rot[] = {\n%s\n    };" % (role, arr(rv, 28)))
        o.append("    inline constexpr int16_t k_%s_pos[] = {\n%s\n    };" % (role, arr(pv, 27)))
        if events:
            o.append("    inline constexpr ClipEvent k_%s_ev[] = {%s};" % (role, ", ".join("{%d, %d}" % e for e in events)))
        o.append("    inline constexpr Clip %s = {k_%s_rot, k_%s_pos, kPelvisTrack, %s, %d, %d, 1, %d, %s, %s, %s};\n" % (
            role, role, role, ("k_%s_ev" % role) if events else "nullptr", frames, N, len(events), "true" if loops else "false", fl(length), fl(speed)))


def write_asset(o, name, T, rigid, args):
    h = args.height
    if rigid:
        body = rigid["body"]
        o.append("    inline constexpr Color kBody = rgb(%d, %d, %d);\n" % body)
        for b in rigid["bones"]:
            mesh, subs, var = b["mesh"], b["subs"], b["var"]
            cls = "Part" + JOINTS[b["bone"]][0] + ("" if b["tint"] else "Trim")
            bcx, bcy, bcz, br = b["ball"]
            half = b["size"] * 0.5
            o.append(f"""    class {cls} : public Mesh
    {{
    public:
        {cls}()
            : Mesh(s_{var}Chunks, {len(mesh["chunks"])}, s_{var}Geometry + s_{var}StreamOffset, reinterpret_cast<const detail::Face *>(s_{var}Geometry), {len(mesh["faces"])}, false, false, true, s_{var}SubMeshes, {len(subs)})
        {{
            autoScale({fl(b["size"])});
            finalizeGeometry({mesh["total_pos"]}, {len(mesh["faces"])}, Vector3({fl(bcx / 32767.0 * half)}, {fl(bcy / 32767.0 * half)}, {fl(bcz / 32767.0 * half)}), {fl(br / 32767.0 * half)});
        }}
    }};
""")
        o.append("    inline void dress(RigNode &rig, Color body)\n    {")
        for b in rigid["bones"]:
            cls = "Part" + JOINTS[b["bone"]][0] + ("" if b["tint"] else "Trim")
            o.append("        static %s %s;" % (cls, b["var"]))
        for b in rigid["bones"]:
            o.append("        rig.attach(%d, &%s, %s);" % (b["bone"], b["var"], "body" if b["tint"] else "WHITE"))
        o.append("    }\n")
    else:
        o.append("    inline void dress(RigNode &rig, Color)\n    {")
        o.append("        rig.setSkin(SkinMesh::fromTables(kBones, %d, kChunks, %d, kFaces, %d, kSubs, %d, kRecs, %d, %s, Vector3(%s, %s, %s), %s));" % (
            N, len(T["chunks"]), len(T["faces"]), len(T["groups"]), len(T["srcof"]), fl(T["reach"]), fl(T["ctr"][0]), fl(T["ctr"][1]), fl(T["ctr"][2]), fl(T["max_r"] + 0.7)))
        o.append("    }\n")
        o.append("    inline constexpr Color kBody = rgb(200, 170, 150);\n")
    o.append("    inline constexpr CharacterAsset asset = {kBones, %d, &dress, &idle, &walk, &run, &sprint, &jumpStart, &air, &land, &crouchIdle, &crouchWalk, %s, %s, kBody};" % (N, fl(h), fl(h * 0.93)))
    o.append("}\n\nnamespace pip3D\n{\n    inline constexpr CharacterAsset %s = detail::character_%s::asset;\n}" % (name, name))
