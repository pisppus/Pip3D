import json
import os
import shutil
import subprocess
import sys

from Common import ROOT, fail, info, rel


def platform():
    return {"win32": "windows", "darwin": "macos"}.get(sys.platform, sys.platform)


def screen():
    size = {"WIDTH": "480", "HEIGHT": "320", "BAND_COUNT": "8"}
    try:
        with open(os.path.join(ROOT, "sdkconfig"), encoding="utf-8", errors="ignore") as f:
            for line in f:
                for key in size:
                    if line.startswith(f"CONFIG_PIP3D_SCREEN_{key}="):
                        size[key] = line.split("=", 1)[1].strip()
    except OSError:
        pass
    return size


def _msvc(cache_path):
    vswhere = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"), "Microsoft Visual Studio",
                           "Installer", "vswhere.exe")
    if not os.path.isfile(vswhere):
        fail("Visual Studio not found: install it with the 'Desktop development with C++' workload")
    vs = subprocess.run([vswhere, "-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
                         "-property", "installationPath"], capture_output=True, text=True).stdout.strip()
    vcvars = os.path.join(vs, "VC", "Auxiliary", "Build", "vcvars64.bat")
    if not os.path.isfile(vcvars):
        fail("the C++ tools of Visual Studio are not installed (vcvars64.bat)")
    try:
        if os.path.getmtime(cache_path) > os.path.getmtime(vcvars):
            with open(cache_path, encoding="utf-8") as f:
                return json.load(f)
    except (OSError, ValueError):
        pass
    out = subprocess.run(f'cmd /c ""{vcvars}" >NUL && set"', capture_output=True, text=True, shell=True).stdout
    env = dict(line.split("=", 1) for line in out.splitlines() if "=" in line and not line.startswith("="))
    os.makedirs(os.path.dirname(cache_path), exist_ok=True)
    with open(cache_path, "w", encoding="utf-8") as f:
        json.dump(env, f)
    return env


def run(cmd, env=None, cwd=None, quiet=True):
    if not quiet:
        return subprocess.call(cmd, env=env, cwd=cwd)
    p = subprocess.run(cmd, env=env, cwd=cwd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if p.returncode:
        sys.stdout.write(p.stdout[-20000:])
        sys.stderr.write(p.stderr[-20000:])
    return p.returncode


def cmake(source, build, defs, what, jobs, env=None, stream=False):
    env = dict(env or os.environ)
    if os.name == "nt":
        env.update(_msvc(os.path.join(build, "msvc.json")))
    stamp = os.path.join(build, "config.json")
    config = {"source": source, "defs": defs}
    try:
        with open(stamp, encoding="utf-8") as f:
            old = json.load(f)
        configured = old == config and os.path.isfile(os.path.join(build, "CMakeCache.txt"))
        if old.get("source") != source:
            shutil.rmtree(build, ignore_errors=True)
    except (OSError, ValueError):
        configured = False
    if not configured:
        info(f"configuring {what}")
        cmd = ["cmake", "-S", source, "-B", build, "-DCMAKE_BUILD_TYPE=Release"] + [f"-D{k}={v}" for k, v in defs.items()]
        if shutil.which("ninja", path=env.get("PATH")):
            cmd += ["-G", "Ninja"]
        if shutil.which("ccache", path=env.get("PATH")):
            cmd += ["-DCMAKE_C_COMPILER_LAUNCHER=ccache", "-DCMAKE_CXX_COMPILER_LAUNCHER=ccache"]
        if os.name == "nt":
            cmd += ["-DCMAKE_C_COMPILER=cl", "-DCMAKE_CXX_COMPILER=cl"]
        if run(cmd, env):
            fail(f"CMake could not configure {what}")
        with open(stamp, "w", encoding="utf-8") as f:
            json.dump(config, f)
    info(f"building {what}")
    if run(["cmake", "--build", build, "--config", "Release", "--parallel", str(max(1, jobs))], env, quiet=not stream):
        fail(f"{what} did not build")
    return env


def executable(build, name):
    exe = name + (".exe" if os.name == "nt" else "")
    for path in (os.path.join(build, exe), os.path.join(build, "Release", exe)):
        if os.path.isfile(path):
            return path
    fail(f"{exe} was not built in {rel(build)}")
