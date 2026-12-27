import argparse
import contextlib
import importlib
import importlib.util
import io
import os
import subprocess
import sys
import textwrap

UTILS = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(UTILS)
ROOT = os.path.dirname(TOOLS)
SOURCE = os.path.join(TOOLS, "Source")
OUTPUT = os.path.join(TOOLS, "Output")

if os.name == "nt":
    try:
        import ctypes
        ctypes.windll.kernel32.SetConsoleMode(ctypes.windll.kernel32.GetStdHandle(-11), 7)
    except (AttributeError, OSError):
        pass
for _stream in (sys.stdout, sys.stderr):
    try:
        _stream.reconfigure(encoding="utf-8", errors="replace", line_buffering=True)
    except (AttributeError, ValueError):
        pass

def paint(code, text):
    return f"\033[{code}m{text}\033[0m"


TAG = paint("36", "[Pip3D]")


def info(msg):
    print(f"{TAG} {msg}", flush=True)


def done(msg):
    print(f"{TAG} {paint('32', msg)}", flush=True)


def warn(msg):
    print(paint("33", f"[Pip3D] {msg}"), flush=True)


def fail(msg, code=1):
    print(paint("91", f"[Pip3D] {msg}"), file=sys.stderr, flush=True)
    sys.exit(code)


def rel(path):
    path = os.path.abspath(path)
    try:
        r = os.path.relpath(path, ROOT)
    except ValueError:
        return path.replace("\\", "/")
    return (path if r.startswith("..") else r).replace("\\", "/")


class Parser(argparse.ArgumentParser):
    def __init__(self, script, about, sections=()):
        super().__init__(prog=f"python {rel(script)}")
        self.about = about
        self.sections = sections

    def usage_line(self):
        parts = [self.prog]
        for a in self._actions:
            if not a.option_strings:
                name = self.name(a)
                parts.append({"?": f"[{name}]", "*": f"[{name} ...]", "+": f"{name} ..."}.get(a.nargs, name))
        if any(a.option_strings and a.dest != "help" for a in self._actions):
            parts.append("[options]")
        return " ".join(parts)

    @staticmethod
    def name(a):
        return a.metavar or ("|".join(map(str, a.choices)) if a.choices else a.dest)

    @staticmethod
    def values(a):
        if a.nargs == 0:
            return ""
        if isinstance(a.metavar, tuple):
            return " ".join(a.metavar)
        return a.metavar or ("{" + ",".join(map(str, a.choices)) + "}" if a.choices else a.dest.upper())

    def format_help(self):
        arguments, options = [], []
        for a in self._actions:
            if a.option_strings:
                text = "show this help" if a.dest == "help" else a.help
                options.append((f"{', '.join(a.option_strings)} {self.values(a)}".rstrip(), text))
            else:
                arguments.append((self.name(a), a.help))
        blocks = [("arguments", arguments), ("options", options)] + list(self.sections)
        width = max(len(left) for _, rows in blocks for left, _ in rows) + 3
        out = ["", paint("1", self.prog.split(" ", 1)[1]), self.about, "", f"{paint('36', 'usage')}  {self.usage_line()}"]
        for title, rows in blocks:
            if not rows:
                continue
            out += ["", paint("36", title)]
            for left, right in rows:
                wrapped = textwrap.wrap(right or "", max(30, 100 - width)) or [""]
                out.append(f"  {paint('32', left.ljust(width))}{wrapped[0]}")
                out += [" " * (width + 2) + line for line in wrapped[1:]]
        return "\n".join(out) + "\n"

    def error(self, message):
        fail(f"{message}\n  usage  {self.usage_line()}", 2)


def size(n):
    return f"{n} B" if n < 1024 else f"{n / 1024:.1f} KB" if n < 1024 * 1024 else f"{n / (1024 * 1024):.2f} MB"


def result(source, output, details=""):
    arrow = f"{os.path.basename(source)} {paint('90', '->')} " if source else ""
    print(f"{TAG} {arrow}{paint('32', rel(output))}" + (f" {paint('90', '(' + details + ')')}" if details else ""), flush=True)


PACKAGES = os.path.join(OUTPUT, "Python", f"{sys.version_info[0]}.{sys.version_info[1]}")
if os.path.isdir(PACKAGES):
    sys.path.append(PACKAGES)


def need(*modules):
    names = {"PIL": "Pillow", "imageio_ffmpeg": "imageio-ffmpeg"}
    missing = [names.get(m, m) for m in modules if importlib.util.find_spec(m) is None]
    if not missing:
        return
    info(f"installing {', '.join(missing)} into {rel(PACKAGES)}")
    if subprocess.call([sys.executable, "-m", "pip", "install", "--quiet", "--disable-pip-version-check", "--no-cache-dir",
                        "--target", PACKAGES] + missing) != 0:
        fail(f"could not install {' '.join(missing)}: check the internet connection and that pip is installed")
    if PACKAGES not in sys.path:
        sys.path.append(PACKAGES)
    importlib.invalidate_caches()


def load(path, name):
    if name in sys.modules:
        return sys.modules[name]
    folder = os.path.dirname(os.path.abspath(path))
    if folder not in sys.path:
        sys.path.insert(0, folder)
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


LABEL = 12


def flash(n):
    return f"{n} bytes ({n / 1024:.2f} KB)"


def banner(tool, source, title, fields=()):
    origin = f" from {os.path.basename(source)}" if source else ""
    lines = ["/*", f" * Pip3D {title}", f" * Generated by {rel(tool)}{origin}. Do not edit."]
    rows = [(k, v) for k, v in fields if v is not None]
    if rows:
        lines.append(" *")
        lines += [f" *   {k:<{LABEL}}{v}" for k, v in rows]
    lines += [" */", "#pragma once", ""]
    return "\n".join(lines)


def write(path, text):
    data = text.encode("utf-8")
    try:
        with open(path, "rb") as f:
            if f.read() == data:
                return False
    except OSError:
        pass
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    tmp = f"{path}.{os.getpid()}.tmp"
    with open(tmp, "wb") as f:
        f.write(data)
    os.replace(tmp, path)
    return True


@contextlib.contextmanager
def writer(path):
    buffer = io.StringIO()
    yield buffer
    write(path, buffer.getvalue())


NEUTRAL_MAX = 6


def pack5(r5, g6, b5):
    if r5 == b5 and r5 <= NEUTRAL_MAX:
        e = g6 - 2 * r5
        if -1 <= e <= 1:
            g6 = 2 * r5
        elif r5 == 0 and g6 <= 3:
            g6 = 0
    return (r5 << 11) | (g6 << 5) | b5


def pack565(r, g, b):
    r = max(0, min(255, int(r)))
    g = max(0, min(255, int(g)))
    b = max(0, min(255, int(b)))
    return pack5((r * 31 + 127) // 255, (g * 63 + 127) // 255, (b * 31 + 127) // 255)
