import ast
import concurrent.futures
import functools
import threading
import glob
import hashlib
import json
import os
import re
import subprocess
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from Common import OUTPUT, ROOT, SOURCE, UTILS, Parser, done, fail, info, need, rel, warn

CACHE_VERSION = 6
TEXTURE_BATCH = 20
NOTILE = "_notile"
FAILED = set()
TASKS = []
SHARED = ("banner", "flash", "size", "rel", "write", "writer", "pack5", "pack565", "LABEL", "NEUTRAL_MAX")
TEXT_CALLS = ("Parser", "info", "done", "warn", "fail", "result")
APP = os.path.join(ROOT, "main")
ENGINE = {
    ("Models", "Bunny"): ("Pip3D/Geometry/Models/Bunny.hpp", "--lod --lod-budget 60"),
    ("Models", "Suzanne"): ("Pip3D/Geometry/Models/Suzanne.hpp", ""),
    ("Models", "Teapot"): ("Pip3D/Geometry/Models/Teapot.hpp", ""),
    ("Characters", "Human"): ("Pip3D/Scene/Character/Human.hpp", "--rig humanoid --name human --rigid-parts --joints Human.joints"),
    ("Textures", "Missing"): ("Pip3D/Resources/Missing.hpp", ""),
    ("Fonts", "WixMadeforDisplay_SemiBold"): ("Pip3D/Rendering/UI/Data/Font.hpp", "--engine"),
}


HELP = [
    ("sources  (Tools/Source/...)", [("Models/*.obj", "main/Models"), ("Characters/*.glb", "main/Models"),
                                    ("Textures/*.png, jpg", "main/Textures"), ("Audio/*.wav, mp3, ogg, flac", "main/Sounds"),
                                    ("Fonts/*.ttf, otf, ttc", "main/Fonts")]),
    ("tools  (python <tool> --help)", [("Tools/Utils/Models/Convert.py", "model"), ("Tools/Utils/Models/Collide.py", "collision boxes"),
                                       ("Tools/Utils/Models/Fbx.py", "FBX to OBJ"), ("Tools/Utils/Characters/Convert.py", "character"),
                                       ("Tools/Utils/Textures/Convert.py", "texture"), ("Tools/Utils/Textures/Cube.py", "reflection cube map"),
                                       ("Tools/Utils/Textures/Decal.py", "decal"), ("Tools/Utils/Textures/Clouds.py", "sky clouds"),
                                       ("Tools/Utils/Audio.py", "sound"), ("Tools/Utils/Font.py", "HUD font"),
                                       ("Tools/Utils/Bake/Bake.py", "bake light and reflections"),
                                       ("Tools/Simulator/Sim.py", "run an app on the PC")]),
]


def shape(node):
    if isinstance(node, list):
        return [shape(n) for n in node if not isinstance(n, (ast.Import, ast.ImportFrom)) and getattr(n, "arg", "") not in ("help", "metavar")]
    if not isinstance(node, ast.AST):
        return repr(node)
    if isinstance(node, ast.Call) and getattr(node.func, "id", "") in TEXT_CALLS:
        return node.func.id
    return [type(node).__name__] + [[name, shape(value)] for name, value in ast.iter_fields(node)
                                    if name not in ("ctx", "kind", "type_comment", "type_params") and value not in (None, [])]


@functools.cache
def code_signature(path, names=None):
    with open(path, encoding="utf-8") as f:
        body = ast.parse(f.read()).body
    if names:
        body = [n for n in body if getattr(n, "name", "") in names
                or any(getattr(t, "id", "") in names for t in getattr(n, "targets", ()))]
    return hashlib.sha256(json.dumps(shape(body)).encode()).hexdigest()


class Cache:
    def __init__(self, path, force):
        self.path = path
        self.files = {}
        self.entries = {}
        self.live = set()
        self.changed = False
        self.converted = 0
        self.lock = threading.Lock()
        if force:
            return
        try:
            with open(path, encoding="utf-8") as f:
                data = json.load(f)
            if data.get("version") == CACHE_VERSION:
                self.files = {k: tuple(v) for k, v in data.get("files", {}).items()}
                self.entries = data.get("entries", {})
        except (OSError, ValueError):
            pass

    def hash(self, path):
        try:
            st = os.stat(path)
        except OSError:
            return None
        key = os.path.normcase(os.path.abspath(path))
        rec = self.files.get(key)
        if rec and rec[0] == st.st_mtime_ns and rec[1] == st.st_size:
            return rec[2]
        h = hashlib.sha256()
        with open(path, "rb") as f:
            for block in iter(lambda: f.read(1 << 16), b""):
                h.update(block)
        self.files[key] = (st.st_mtime_ns, st.st_size, h.hexdigest())
        return h.hexdigest()

    def fingerprint(self, scripts, inputs=(), extra=""):
        h = hashlib.sha256()
        for p in scripts:
            h.update(code_signature(p, SHARED if os.path.basename(p) == "Common.py" else None).encode())
        for p in inputs:
            h.update((self.hash(p) or "-").encode())
            h.update(b"\0")
        h.update(extra.encode())
        return h.hexdigest()

    def current(self, key, fingerprint, output, committed=False, keep_edits=False):
        self.live.add(key)
        rec = self.entries.get(key)
        if not os.path.exists(output):
            return False
        if rec is None:
            if committed:
                self.record(key, fingerprint, output)
            return committed
        return rec.get("fingerprint") == fingerprint and (keep_edits or rec.get("output") == self.hash(output))

    def record(self, key, fingerprint, output):
        self.entries[key] = {"fingerprint": fingerprint, "output": self.hash(output) or ""}
        self.changed = True

    def built(self, key, fingerprint, output):
        with self.lock:
            self.record(key, fingerprint, output)
            self.converted += 1

    def save(self):
        stale = [k for k in self.entries if k not in self.live]
        for k in stale:
            del self.entries[k]
        if not (self.changed or stale):
            return
        os.makedirs(os.path.dirname(self.path), exist_ok=True)
        payload = {"version": CACHE_VERSION, "entries": self.entries,
                   "files": {k: list(v) for k, v in self.files.items() if os.path.exists(k)}}
        tmp = f"{self.path}.{os.getpid()}.tmp"
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(payload, f, indent=1)
        os.replace(tmp, self.path)


class Step:
    def __init__(self, cache, script, deps):
        self.cache = cache
        self.script = os.path.join(UTILS, *script)
        self.deps = sorted(set([os.path.join(UTILS, "Common.py"), self.script] + [os.path.join(UTILS, *d) for d in deps]))
        self.jobs = []

    def add(self, source, output, inputs=(), opts=()):
        args, files = options(source)
        committed = not rel(output).startswith("main/")
        opts = list(opts) + args
        key = f"{os.path.basename(self.script)}:{rel(source)}"
        fp = self.cache.fingerprint(self.deps, [source] + list(inputs) + files, " ".join(opts))
        if not self.cache.current(key, fp, output, committed):
            self.jobs.append((source, output, opts, key, fp))

    def run(self, per=1):
        groups = {}
        for job in self.jobs:
            groups.setdefault(tuple(job[2]), []).append(job)
        for opts, group in groups.items():
            for i in range(0, len(group), per):
                part = group[i:i + per]
                weight = sum(os.path.getsize(j[0]) for j in part)
                TASKS.append((weight, self.cache, self.script, list(opts) + [p for j in part for p in j[:2]], [(j[1], j[3], j[4]) for j in part]))


def convert_all():
    def one(task):
        _, cache, script, args, outputs = task
        if call(script, args):
            FAILED.add(rel(script))
            return
        for out, key, fp in outputs:
            if os.path.exists(out):
                cache.built(key, fp, out)

    with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 4) as pool:
        list(pool.map(one, sorted(TASKS, key=lambda t: -t[0])))


def call(script, args):
    return subprocess.call([sys.executable, script] + args, env=dict(os.environ, PYTHONDONTWRITEBYTECODE="1"))


def options(source):
    path = os.path.splitext(source)[0] + ".args"
    if not os.path.isfile(path):
        return [], []
    with open(path, encoding="utf-8") as f:
        return f.read().split(), [path]


def sources(folder, exts, skip=()):
    if not os.path.isdir(folder):
        return []
    found = []
    for path in sorted(glob.glob(os.path.join(folder, "**", "*"), recursive=True)):
        name = os.path.basename(path)
        if name.lower().endswith(exts) and not name.startswith("_") and os.path.isfile(path) \
                and not any(os.path.normpath(path).startswith(os.path.normpath(s)) for s in skip):
            found.append(path)
    return found


def unique(paths, name_of, what):
    claims = {}
    for p in paths:
        claims.setdefault(name_of(p), []).append(p)
    for name, srcs in claims.items():
        if len(srcs) > 1:
            warn(f"{what} {name}: {', '.join(rel(s) for s in srcs)} give one header, using {rel(srcs[-1])}")
    return {name: srcs[-1] for name, srcs in claims.items()}


def prune(folder, keep, what):
    if not os.path.isdir(folder):
        return
    for name in sorted(os.listdir(folder)):
        if name.endswith(".hpp") and name not in keep or name.endswith(".bin") and name[:-4] + ".hpp" not in keep:
            os.remove(os.path.join(folder, name))
            info(f"removed {rel(os.path.join(folder, name))} ({what} without a source)")


def stem(path):
    return os.path.splitext(os.path.basename(path))[0]


def model_name(path):
    s = stem(path)
    return s[:-len(NOTILE)] if s.lower().endswith(NOTILE) and len(s) > len(NOTILE) else s


def texture_name(path):
    s = re.sub(r"(_(nomip|soft|opaque))+$", "", stem(path), flags=re.I)
    m = re.match(r"(.+?)_(\d+)(?:x\d+)?$", s)
    return m.group(1) if m and int(m.group(2)) >= 16 else s


def font_name(path):
    s = re.sub(r"\W", "_", stem(path))
    return "_" + s if s[:1].isdigit() else s


def model_inputs(obj):
    deps = []
    base = os.path.splitext(obj)[0]
    mtl = base + ".mtl"
    if not os.path.isfile(mtl):
        with open(obj, encoding="utf-8", errors="ignore") as f:
            for line in f:
                if line.startswith("mtllib "):
                    mtl = os.path.join(os.path.dirname(obj), line[7:].strip())
                    break
    if os.path.isfile(mtl):
        deps.append(mtl)
    base = base[:-len(NOTILE)] if base.lower().endswith(NOTILE) else base
    k = 1
    while os.path.isfile(f"{base}_lod{k}.obj"):
        deps.append(f"{base}_lod{k}.obj")
        k += 1
    return deps


def target(kind, name, app, keep):
    engine = ENGINE.get((kind, name))
    if engine:
        return os.path.join(ROOT, *engine[0].split("/")), engine[1].split()
    keep.add(name + ".hpp")
    return os.path.join(app, name + ".hpp"), []


def guard(kind, found):
    for (k, name), (out, _) in ENGINE.items():
        if k == kind and name not in found and not os.path.exists(os.path.join(ROOT, *out.split("/"))):
            warn(f"{out} is missing and so is its source {name} in Tools/Source/{kind}")


def models(cache):
    step = Step(cache, ("Models", "Convert.py"), [("Models", n) for n in ("Obj.py", "Lod.py", "Instances.py", "Placements.py")])
    lods = re.compile(r"_lod\d+$", re.I)
    keep = set()
    found = unique([p for p in sources(os.path.join(SOURCE, "Models"), (".obj",)) if not lods.search(stem(p))], model_name, "model")
    for name, obj in found.items():
        out, opts = target("Models", name, os.path.join(APP, "Models"), keep)
        step.add(obj, out, model_inputs(obj), opts)
    guard("Models", found)
    if step.jobs:
        need("numpy")
        step.run()
    return keep


def characters(cache):
    step = Step(cache, ("Characters", "Convert.py"), [("Characters", "Humanoid.py"), ("Models", "Convert.py"), ("Models", "Obj.py")])
    keep = set()
    found = unique(sources(os.path.join(SOURCE, "Characters"), (".glb",)), stem, "character")
    for name, glb in found.items():
        out, opts = target("Characters", name, os.path.join(APP, "Models"), keep)
        motion = sources(os.path.join(SOURCE, "Motion"), (".glb",)) if "--rig" in opts + options(glb)[0] else []
        step.add(glb, out, joints(glb) + motion, opts)
    guard("Characters", found)
    if step.jobs:
        need("numpy")
        step.run()
    return keep


def joints(glb):
    path = os.path.splitext(glb)[0] + ".joints"
    return [path] if os.path.isfile(path) else []


def textures(cache):
    step = Step(cache, ("Textures", "Convert.py"), [])
    images = (".png", ".jpg", ".jpeg")
    keep = set()
    found = unique(sources(os.path.join(SOURCE, "Textures"), images), texture_name, "texture")
    for name, img in found.items():
        out, opts = target("Textures", name, os.path.join(APP, "Textures"), keep)
        step.add(img, out, opts=opts)
    if step.jobs:
        need("PIL")
        step.run(TEXTURE_BATCH)
    prune(os.path.join(APP, "Textures"), keep, "texture")
    guard("Textures", found)


def sounds(cache):
    step = Step(cache, ("Audio.py",), [])
    keep = set()
    for name, src in unique(sources(os.path.join(SOURCE, "Audio"), (".wav", ".mp3", ".ogg", ".flac")), stem, "sound").items():
        keep.add(name + ".hpp")
        step.add(src, os.path.join(APP, "Sounds", name + ".hpp"))
    if step.jobs:
        need("numpy", "miniaudio")
        step.run()
    prune(os.path.join(APP, "Sounds"), keep, "sound")


def fonts(cache):
    step = Step(cache, ("Font.py",), [])
    exts = (".ttf", ".otf", ".ttc")
    keep = set()
    found = unique(sources(os.path.join(SOURCE, "Fonts"), exts), font_name, "font")
    for name, src in found.items():
        out, opts = target("Fonts", name, os.path.join(APP, "Fonts"), keep)
        step.add(src, out, opts=opts)
    if step.jobs:
        need("PIL")
        step.run()
    prune(os.path.join(APP, "Fonts"), keep, "font")
    guard("Fonts", found)


def clouds(cache):
    out = os.path.join(ROOT, "Pip3D", "Rendering", "Environment", "Clouds", "Data.hpp")
    script = os.path.join(UTILS, "Textures", "Clouds.py")
    key = "Clouds.py"
    fp = cache.fingerprint([os.path.join(UTILS, "Common.py"), script])
    if not cache.current(key, fp, out, committed=True, keep_edits=True):
        need("numpy")
        TASKS.append((0, cache, script, [out], [(out, key, fp)]))


def main():
    ap = Parser(__file__, "Converts what changed in Tools/Source into C++ headers. Builds run it by themselves.", HELP)
    ap.add_argument("--force", action="store_true", help="convert everything again")
    a = ap.parse_args()

    for folder in ("Models", "Characters", "Textures", "Audio", "Fonts", "Motion"):
        os.makedirs(os.path.join(SOURCE, folder), exist_ok=True)
    cache = Cache(os.path.join(OUTPUT, "Prebuild.json"), a.force)
    try:
        keep = models(cache) | characters(cache)
        prune(os.path.join(APP, "Models"), keep, "model")
        textures(cache)
        sounds(cache)
        fonts(cache)
        clouds(cache)
        convert_all()
    finally:
        cache.save()
    if FAILED:
        fail(f"conversion failed in {', '.join(sorted(FAILED))}: see the messages above")
    done(f"assets: {cache.converted} converted" if cache.converted else "assets are up to date")


if __name__ == "__main__":
    main()
