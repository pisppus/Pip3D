import hashlib
import json
import os
import re
import shutil
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from Build import cmake, executable, platform, run, screen
from Common import OUTPUT, ROOT, fail, info, Parser, rel, result

HERE = os.path.dirname(os.path.abspath(__file__))
CACHE_VERSION = 5
KINDS = {
    "light": {"dir": "Light", "exe": "bake", "out": ("main", "Lighting", "Baked{}.hpp"), "env": "PIP3D_BAKE_",
              "out_var": "PIP3D_BAKE_OUT"},
    "reflect": {"dir": "Reflect", "exe": "reflect", "out": ("main", "Reflections", "Reflect{}.hpp"), "env": "PIP3D_REFLECT_",
                "out_var": "PIP3D_REFLECT_OUT"},
}
ENGINE_IGNORE = ("Audio", "Debug", "Rendering/Simd", "Rendering/Rasterizer", "Rendering/Effects", "Rendering/Mesh",
                 "Rendering/Frame", "Rendering/Sprites", "Rendering/Buffers", "Rendering/Lighting/Shading",
                 "Rendering/Lighting/Fog.hpp", "Resources/Missing.hpp", "Resources/Texture.hpp",
                 "Resources/CubeMap.hpp", "Resources/Psram.hpp", "Camera/Culling.hpp")
SOURCE_EXT = (".cpp", ".hpp", ".c", ".h", ".comp", ".cmake", ".txt")
COMMENT = re.compile(rb"""//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'""", re.S)


def walk(base, skip=()):
    for r, dirs, names in os.walk(base):
        dirs[:] = [d for d in dirs if d not in ("Output", "external") and not os.path.normpath(os.path.join(r, d)).startswith(skip)]
        for n in names:
            p = os.path.join(r, n)
            if n.endswith(SOURCE_EXT) and not os.path.normpath(p).startswith(skip):
                yield p


def inputs(kind, app):
    engine = os.path.join(ROOT, "Pip3D")
    assets = os.path.join(ROOT, "main")
    skip = [os.path.join(assets, d) for d in ("Lighting", "Reflections", "Sounds")]
    if kind == "light":
        skip += [os.path.join(engine, p) for p in ENGINE_IGNORE]
    skip = tuple(os.path.normpath(p) for p in skip)
    files = [app]
    for base in (os.path.join(HERE, "Common"), os.path.join(HERE, KINDS[kind]["dir"]), assets, engine,
                 os.path.join(ROOT, "Tools", "Simulator", "Source", "Host")):
        files += walk(base, skip)
    return sorted(set(files))


def code_hash(path):
    if not path.endswith((".cpp", ".hpp", ".c", ".h", ".comp")):
        return file_hash(path)
    with open(path, "rb") as f:
        text = COMMENT.sub(lambda m: b" " if m.group().startswith(b"/") else m.group(), f.read())
    return hashlib.sha256(b"\n".join(line.strip() for line in text.splitlines() if line.strip())).hexdigest()


def file_hash(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 16), b""):
            h.update(block)
    return h.hexdigest()


def fingerprint(kind, app, settings):
    h = hashlib.sha256()
    for path in inputs(kind, app):
        h.update(rel(path).encode())
        h.update(code_hash(path).encode())
    h.update(json.dumps(settings, sort_keys=True).encode())
    return h.hexdigest()


def main():
    ap = Parser(__file__, "Bakes the light (lightmaps) or the reflections (cube maps) of an app into main/.")
    ap.add_argument("kind", choices=sorted(KINDS), help="what to bake")
    ap.add_argument("app", help="the app source (.cpp with app_main) that builds the scene")
    ap.add_argument("--clean", action="store_true", help="rebuild the baker and bake again")
    ap.add_argument("--no-run", action="store_true", help="only build the baker")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4, help="parallel compile jobs")
    ap.add_argument("--size", type=int, help="reflect: cube face size")
    ap.add_argument("--bounces", type=int, help="reflect: light bounces")
    ap.add_argument("--no-box", action="store_true", help="reflect: no box projection")
    ap.add_argument("--traced", action="store_true", help="reflect: path trace the cube maps on the GPU instead of rendering them with the engine")
    ap.add_argument("--textures", action="store_true", help="light: paint the light into per-object textures instead of lightmaps")
    a = ap.parse_args()

    k = KINDS[a.kind]
    app = os.path.abspath(a.app)
    if not os.path.isfile(app):
        fail(f"{a.app}: no such file")
    name = os.path.splitext(os.path.basename(app))[0]
    scene = os.environ.get(k["env"] + "SCENE") or name[:1].upper() + name[1:]
    output = os.path.join(ROOT, *k["out"][:-1], k["out"][-1].format(scene))
    work = os.path.join(OUTPUT, "Bake", k["dir"], name)
    cache_path = os.path.join(work, f"bake-{scene}.json" if scene.lower() != name.lower() else "bake.json")
    build = os.path.join(work, platform())
    env = dict(os.environ)
    if a.kind == "reflect":
        env.setdefault("PIP3D_REFLECT_SCENE", scene)
        for flag, value in (("SIZE", a.size), ("BOUNCES", a.bounces)):
            if value:
                env[f"PIP3D_REFLECT_{flag}"] = str(value)
        if a.no_box:
            env["PIP3D_REFLECT_BOX"] = "0"
        if a.traced:
            env["PIP3D_REFLECT_TRACED"] = "1"
    elif a.textures:
        env["PIP3D_BAKE_TEXTURES"] = "1"
    env.setdefault(k["out_var"], os.path.join(work, "Preview"))

    if a.clean and os.path.isdir(build):
        shutil.rmtree(build, ignore_errors=True)
    size = screen()
    settings = {"screen": size, "version": CACHE_VERSION,
                "env": {n: v for n, v in env.items() if n.startswith(k["env"]) and n != k["out_var"]}}
    fp = fingerprint(a.kind, app, settings)
    if not a.no_run and os.path.isfile(output):
        try:
            with open(cache_path, encoding="utf-8") as f:
                cache = json.load(f)
            if cache.get("fingerprint") == fp and cache.get("output") == file_hash(output):
                info(f"{rel(output)} is up to date")
                return
        except (OSError, ValueError):
            pass

    defs = {"BAKE_APP": app.replace(os.sep, "/")}
    defs.update({f"PIP3D_SCREEN_{key}": v for key, v in size.items()})
    env = cmake(os.path.join(HERE, k["dir"]), build, defs, f"the {a.kind} baker for {name}", a.jobs, env)
    exe = executable(build, k["exe"])
    if a.no_run:
        result(None, exe)
        return

    os.makedirs(os.path.dirname(output), exist_ok=True)
    code = run([exe], env, cwd=ROOT, quiet=False)
    if code:
        fail(f"the {a.kind} baker failed (code {code})", code)
    if not os.path.isfile(output):
        fail(f"the baker did not write {rel(output)}")
    with open(cache_path, "w", encoding="utf-8") as f:
        json.dump({"fingerprint": fp, "output": file_hash(output)}, f)
    result(app, output)


if __name__ == "__main__":
    main()
