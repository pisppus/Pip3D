import os
import struct
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
import Build
from Common import OUTPUT, ROOT, Parser, fail, info, need, result

need("numpy")
import numpy as np

WORK = os.path.join(OUTPUT, "Bake", "Trace")
MAGIC = 0x43525450
BAKE, VIEW, BLOCKED, GLOSSY = range(4)
ALPHA, GLASS, BUMP, TOPDOWN = 1, 2, 4, 8
POINT, SUN, RECT, SPOT, FACE = range(5)


def host(jobs=None):
    build = os.path.join(WORK, Build.platform())
    size = Build.screen()
    defs = {"BAKE_APP": os.path.join(HERE, "Light", "Job.cpp").replace(os.sep, "/")}
    defs.update({f"PIP3D_SCREEN_{k}": v for k, v in size.items()})
    env = Build.cmake(os.path.join(HERE, "Light"), build, defs, "the scene tracer", jobs or os.cpu_count() or 1)
    return Build.executable(build, "bake"), env


def rasterise(atlas, width, height):
    owner = np.full((height, width), -1, np.int32)
    bary = np.zeros((height, width, 2), np.float32)
    step = np.zeros((len(atlas), 4), np.float32)
    for i in np.nonzero(np.isfinite(atlas).all((1, 2)))[0]:
        p = atlas[i]
        d1, d2 = p[1] - p[0], p[2] - p[0]
        det = d1[0] * d2[1] - d2[0] * d1[1]
        if abs(det) < 1e-9:
            continue
        x0, y0 = np.maximum(np.floor(p.min(0) - 0.5).astype(int), 0)
        x1, y1 = np.minimum(np.ceil(p.max(0) + 0.5).astype(int), (width, height))
        if x1 <= x0 or y1 <= y0:
            continue
        x, y = np.meshgrid(np.arange(x0, x1) + 0.5 - p[0, 0], np.arange(y0, y1) + 0.5 - p[0, 1])
        u = (x * d2[1] - y * d2[0]) / det
        v = (y * d1[0] - x * d1[1]) / det
        inside = (u >= -1e-4) & (v >= -1e-4) & (u + v <= 1.0001)
        owner[y0:y1, x0:x1][inside] = i
        bary[y0:y1, x0:x1][inside] = np.stack([u[inside], v[inside]], -1)
        step[i] = (d2[1] / det, -d1[1] / det, -d2[0] / det, d1[0] / det)
    return owner, bary, step


class Scene:
    def __init__(self):
        self.images = []
        self.materials = []
        self.points, self.uv, self.atlas, self.owner, self.normals = [], [], [], [], []
        self.lamps = []
        self.sky = ((0, 0, 0), (0, 0, 0), (0, 0, 0), 0.0)
        self.settings = dict(surface=16, direct=64, bounces=16, samples=512, denoise=4, clamp=6.0)

    def _image(self, a):
        if a is None:
            return (0, 0, 0)
        a = np.asarray(a)
        if a.dtype == np.uint16:
            a = np.dstack([a >> 8, a & 255, np.zeros(a.shape, np.uint16), np.full(a.shape, 255, np.uint16)])
        a = a.astype(np.uint8)
        if a.ndim == 2:
            a = np.repeat(a[..., None], 3, 2)
        if a.shape[2] == 3:
            a = np.dstack([a, np.full(a.shape[:2], 255, np.uint8)])
        at = sum(len(i) for i in self.images)
        self.images.append(np.ascontiguousarray(a).view(np.uint32).ravel())
        return (at, a.shape[1], a.shape[0])

    def material(self, color, height=None, depth=0.0, emit=None, alpha=False, glass=False, tint=0xFFFFFFFF, top_down=False, metal=0.0, rough=0.5):
        flags = (ALPHA if alpha else 0) | (GLASS if glass else 0) | (BUMP if height is not None and depth else 0) | (TOPDOWN if top_down else 0)
        c, h, e = self._image(color), self._image(height), self._image(emit)
        self.materials.append((*c, flags, *h, int(np.float32(depth).view(np.uint32)), *e, tint, *np.array([metal, rough], np.float32).view(np.uint32), 0, 0))
        return len(self.materials) - 1

    def add(self, points, uv, material, atlas=None, normals=None):
        n = len(points)
        if not n:
            return
        self.points.append(np.asarray(points, np.float32).reshape(n, 3, 3))
        self.uv.append(np.asarray(uv, np.float32).reshape(n, 3, 2))
        self.atlas.append(np.full((n, 3, 2), np.nan, np.float32) if atlas is None else np.asarray(atlas, np.float32).reshape(n, 3, 2))
        self.owner.append(np.broadcast_to(np.asarray(material, np.int32), (n,)).copy())
        self.normals.append(np.zeros((n, 3, 3), np.float32) if normals is None else np.asarray(normals, np.float32).reshape(n, 3, 3))

    def _lamp(self, kind, pos, power, color, direction=(0, 0, 0), angle=0.0, size=0.001, u=(0, 0, 0), v=(0, 0, 0), reach=0.0, soft=0.0):
        p = np.asarray(color, np.float32) * power
        self.lamps.append((*pos, kind, *p, size, *direction, angle, *u, reach, *v, soft))

    def point(self, pos, color, power, radius, reach=0.0):
        self._lamp(POINT, pos, power, color, size=max(radius, 1e-3), reach=reach)

    def sun(self, towards, color, strength, angle):
        d = np.asarray(towards, float) / np.linalg.norm(towards)
        self._lamp(SUN, (0, 0, 0), strength, color, d, size=angle * 0.5)

    def area(self, pos, direction, size, color, power, spread=180.0):
        d = np.asarray(direction, float) / np.linalg.norm(direction)
        up = np.array((0.0, 0.0, 1.0)) if abs(d[2]) < 0.99 else np.array((0.0, 1.0, 0.0))
        v = up - d * d.dot(up)
        v /= np.linalg.norm(v)
        u = np.cross(v, -d)
        self._lamp(RECT, pos, power, color, d, angle=np.radians(spread) * 0.5, u=u * size[0] * 0.5, v=v * size[1] * 0.5)

    def set_sky(self, top, horizon, ground, level=1.0):
        self.sky = (top, horizon, ground, level)

    def _scene_bytes(self, command):
        if not self.points:
            fail("the scene has no triangles")
        points, uv, owner = np.concatenate(self.points), np.concatenate(self.uv), np.concatenate(self.owner)
        tris = np.zeros((len(points), 25), np.float32)
        tris[:, 0:9] = points.reshape(-1, 9)
        tris[:, 9:15] = uv.reshape(-1, 6)
        tris[:, 15:24] = np.concatenate(self.normals).reshape(-1, 9)
        tris.view(np.uint32)[:, 24] = owner.astype(np.uint32)
        images = np.concatenate(self.images) if self.images else np.zeros(1, np.uint32)
        materials = np.array(self.materials, np.uint32).reshape(-1, 16)
        lamps = np.array(self.lamps, np.float32).reshape(-1, 20)
        sky = np.array([*self.sky[0], *self.sky[1], *self.sky[2], self.sky[3]], np.float32)
        return b"".join([struct.pack("<2I4I", MAGIC, command, len(images), len(materials), len(tris), len(lamps)), sky.tobytes(), images.tobytes(),
                         materials.tobytes(), lamps.tobytes(), tris.tobytes()])

    def _settings(self, **o):
        s = {**self.settings, **o}
        return struct.pack("<5If", s["surface"], s["direct"], s["samples"], s["bounces"], s["denoise"], s["clamp"])

    def _run(self, command, tail, label, out_dtype):
        exe, env = host()
        os.makedirs(WORK, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=WORK) as tmp:
            job, out = os.path.join(tmp, "job"), os.path.join(tmp, "out")
            with open(job, "wb") as f:
                f.write(self._scene_bytes(command))
                f.write(tail)
            env = dict(env, PIP3D_TRACE_JOB=job, PIP3D_TRACE_OUT=out)
            info(label)
            if subprocess.call([exe], env=env, cwd=ROOT):
                fail(f"{label}: the GPU run failed")
            return np.fromfile(out, out_dtype)

    def _texels(self, width, height):
        owner, bary, step = rasterise(np.concatenate(self.atlas), width, height)
        ys, xs = np.nonzero(owner >= 0)
        if not len(ys):
            fail("no triangle of the scene has a place in the atlas")
        index = owner[ys, xs]
        rows = np.zeros((len(ys), 8), np.float32)
        rows.view(np.uint32)[:, 0] = index
        rows[:, 1:3] = bary[ys, xs]
        rows[:, 3:7] = step[index]
        rows.view(np.uint32)[:, 7] = xs | (ys << 16)
        corners = np.concatenate(self.points)[index]
        where = corners[:, 0] + rows[:, 1:2] * (corners[:, 1] - corners[:, 0]) + rows[:, 2:3] * (corners[:, 2] - corners[:, 0])
        return ys, xs, where, struct.pack("<I", len(ys)) + rows.tobytes()

    def bake(self, width, height, texel=0.03, label="bake", **settings):
        ys, xs, where, rows = self._texels(width, height)
        n = len(ys)
        raw = self._run(BAKE, self._settings(**settings) + struct.pack("<2If", width, height, texel) + rows, label, np.uint8)
        values = raw[:n * 64].view(np.float32)
        out = {}

        def put(name, v):
            out[name] = np.zeros((height, width) + v.shape[1:], v.dtype)
            out[name][ys, xs] = v

        for k, name in enumerate(("direct", "indirect", "albedo", "emit", "normal")):
            put(name, values[k * n * 3:(k + 1) * n * 3].reshape(n, 3))
        put("alpha", values[n * 15:n * 16])
        put("buried", raw[n * 64:].astype(bool))
        put("cover", np.ones(n, bool))
        put("position", where)
        out["light"] = out["direct"] + out["indirect"]
        return out

    def glossy(self, width, height, eye, label="glossy", **settings):
        ys, xs, _, rows = self._texels(width, height)
        r = self._run(GLOSSY, self._settings(**settings) + np.asarray(eye, np.float32).tobytes() + rows, label, np.float32)
        out = np.zeros((height, width, 4), np.float32)
        out[ys, xs, :3] = r.reshape(-1, 3)
        out[ys, xs, 3] = 1.0
        return out

    def view(self, origins, directions, label="view", **settings):
        origins = np.asarray(origins, np.float32).reshape(-1, 3)
        directions = np.asarray(directions, np.float32).reshape(-1, 3)
        n = len(directions)
        pairs = np.concatenate([np.broadcast_to(origins, (n, 3)), directions], 1).astype(np.float32)
        tail = self._settings(**settings) + struct.pack("<I", n) + pairs.tobytes()
        return self._run(VIEW, tail, label, np.float32).reshape(n, 3)

    def blocked(self, origins, targets, label="visibility"):
        origins = np.asarray(origins, np.float32).reshape(-1, 3)
        pairs = np.concatenate([origins, np.asarray(targets, np.float32).reshape(-1, 3)], 1).astype(np.float32)
        return self._run(BLOCKED, struct.pack("<I", len(origins)) + pairs.tobytes(), label, np.uint8).astype(bool)


def main():
    Parser(__file__, "A scene path tracer on the GPU (Vulkan): a Python module, build the scene with Trace.Scene and call bake, view or blocked.").parse_args()
    exe, _ = host()
    result(None, exe)


if __name__ == "__main__":
    main()
