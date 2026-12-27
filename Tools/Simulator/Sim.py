import os
import re
import shutil
import signal
import subprocess
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Utils"))
from Build import cmake, executable, platform, screen
from Common import OUTPUT, ROOT, UTILS, Parser, fail, info, need, rel, warn

HERE = os.path.dirname(os.path.abspath(__file__))


INI = os.path.join(OUTPUT, "Simulator", "Simulator.ini")


def chosen():
    try:
        with open(INI, encoding="utf-8") as f:
            for line in f:
                m = re.match(r"Screen=(\d+)x(\d+)\s*$", line)
                if m:
                    return {"WIDTH": m.group(1), "HEIGHT": m.group(2), "BAND_COUNT": "0"}
    except OSError:
        pass
    return None


def environment(app=None, work=None):
    board = screen()
    env = dict(os.environ)
    env.update({"PIP3D_ROOT": ROOT, "PIP3D_SIM_PYTHON": sys.executable, "PIP3D_SIM_SCRIPT": os.path.abspath(__file__),
                "PIP3D_SIM_INI": INI, "PIP3D_SIM_BOARD": f"{board['WIDTH']}x{board['HEIGHT']}"})
    if app:
        env.update({"PIP3D_SIM_APP": app, "PIP3D_SIM_SHOTS": os.path.join(work, "Shots"), "PIP3D_SIM_FFMPEG": ffmpeg(),
                    "PIP3D_SIM_COVER": os.path.join(work, "Cover.png")})
    return env


def ffmpeg():
    try:
        need("imageio_ffmpeg")
        import imageio_ffmpeg
        return imageio_ffmpeg.get_ffmpeg_exe()
    except (SystemExit, ImportError, RuntimeError):
        warn("video recording is off: ffmpeg could not be installed")
        return ""


def unlock(exe):
    if os.name != "nt" or not os.path.isfile(exe):
        return
    old = exe + ".old"
    try:
        if os.path.exists(old):
            os.remove(old)
        os.replace(exe, old)
    except OSError:
        pass


def stop_children(*_):
    parents = {}
    for name in os.listdir("/proc"):
        if name.isdigit():
            try:
                with open(f"/proc/{name}/stat") as f:
                    parents.setdefault(int(f.read().rsplit(")", 1)[1].split()[1]), []).append(int(name))
            except (OSError, ValueError, IndexError):
                pass
    found = list(parents.get(os.getpid(), []))
    for pid in found:
        found += parents.get(pid, [])
    for pid in found:
        try:
            os.kill(pid, signal.SIGKILL)
        except OSError:
            pass
    os._exit(1)


def main():
    ap = Parser(__file__, "Runs an app on the PC, without one it opens the library of apps.")
    ap.add_argument("app", nargs="?", help="app source (.cpp with app_main); without it the library of apps opens")
    ap.add_argument("--clean", action="store_true", help="build from scratch")
    ap.add_argument("--no-run", action="store_true", help="only build")
    ap.add_argument("--no-assets", action="store_true", help="skip the asset conversion")
    ap.add_argument("--progress", action="store_true", help="print every build step (the library and the rebuild read it)")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4, help="parallel compile jobs")
    a = ap.parse_args()

    if os.path.isdir("/proc"):
        signal.signal(signal.SIGTERM, stop_children)

    size = chosen() or screen()
    defs = {f"PIP3D_SCREEN_{key}": v for key, v in size.items()}
    if not a.app:
        build = os.path.join(OUTPUT, "Simulator", "Library", platform())
        if a.clean and os.path.isdir(build):
            shutil.rmtree(build, ignore_errors=True)
        defs["SIM_APP"] = ""
        cmake(os.path.join(HERE, "Source"), build, defs, "the library", a.jobs, stream=a.progress)
        exe = executable(build, "Pip3D")
        if a.no_run:
            info(f"built {rel(exe)}")
            return
        sys.exit(subprocess.call([exe], env=environment(), cwd=ROOT))

    app = os.path.abspath(a.app)
    if not os.path.isfile(app):
        fail(f"{a.app}: no such file")
    name = os.path.splitext(os.path.basename(app))[0]
    work = os.path.join(OUTPUT, "Simulator", name)
    build = os.path.join(work, platform())
    if a.clean and os.path.isdir(build):
        shutil.rmtree(build, ignore_errors=True)

    if not a.no_assets and subprocess.call([sys.executable, os.path.join(UTILS, "Prebuild.py")]):
        fail("the asset conversion failed")

    defs["SIM_APP"] = app.replace(os.sep, "/")
    unlock(os.path.join(build, name + ".exe"))
    cmake(os.path.join(HERE, "Source"), build, defs, f"the simulator for {name}", a.jobs, stream=a.progress)
    exe = executable(build, name)
    if a.no_run:
        info(f"built {rel(exe)}")
        return
    info(f"running {name}")
    sys.exit(subprocess.call([exe], env=environment(app, work), cwd=ROOT))


if __name__ == "__main__":
    main()
