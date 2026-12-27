import math
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from Common import banner, fail, flash as flash_text, need, pack565, Parser, result, ROOT, size as kb, write

need("PIL")
from PIL import Image

PER_LINE = 16
SIDES = ("px", "nx", "py", "ny", "pz", "nz")


def direction(face, s, t):
    sc, tc = 2.0 * s - 1.0, 2.0 * t - 1.0
    if face == 0:
        return (1.0, -tc, -sc)
    if face == 1:
        return (-1.0, -tc, sc)
    if face == 2:
        return (sc, 1.0, tc)
    if face == 3:
        return (sc, -1.0, -tc)
    if face == 4:
        return (sc, -tc, 1.0)
    return (-sc, -tc, -1.0)


def rgb565(r, g, b):
    return pack565(int(r + 0.5), int(g + 0.5), int(b + 0.5))


def quant(v):
    return max(0.0, min(255.0, v))


def sample_panorama(px, w, h, d):
    x, y, z = d
    n = math.sqrt(x * x + y * y + z * z)
    x, y, z = x / n, y / n, z / n
    u = 0.5 - math.atan2(x, z) / (2.0 * math.pi)
    v = 0.5 - math.asin(max(-1.0, min(1.0, y))) / math.pi
    fx = u * w - 0.5
    fy = max(0.0, min(h - 1.0, v * h - 0.5))
    x0 = math.floor(fx)
    y0 = int(fy)
    y1 = min(y0 + 1, h - 1)
    tx, ty = fx - x0, fy - y0
    x0 %= w
    x1 = (x0 + 1) % w
    out = [0.0, 0.0, 0.0]
    for c in range(3):
        top = px[x0, y0][c] * (1 - tx) + px[x1, y0][c] * tx
        bot = px[x0, y1][c] * (1 - tx) + px[x1, y1][c] * tx
        out[c] = top * (1 - ty) + bot * ty
    return out


def faces_from_panorama(path, size):
    img = Image.open(path).convert("RGB")
    w, h = img.size
    px = img.load()
    faces = []
    for f in range(6):
        data = []
        for j in range(size):
            for i in range(size):
                c = sample_panorama(px, w, h, direction(f, (i + 0.5) / size, (j + 0.5) / size))
                data.append(rgb565(quant(c[0]), quant(c[1]), quant(c[2])))
        faces.append(data)
    return faces


def faces_from_images(paths, size):
    faces = []
    for p in paths:
        img = Image.open(p).convert("RGB")
        if img.size != (size, size):
            img = img.resize((size, size), getattr(getattr(Image, "Resampling", Image), "LANCZOS"))
        d = img.tobytes()
        faces.append([rgb565(d[i], d[i + 1], d[i + 2]) for i in range(0, len(d), 3)])
    return faces


def write_header(path, name, faces, size, source):
    shift = size.bit_length() - 1
    blob = [v for f in faces for v in f]
    var = name.lower()
    flash = len(blob) * 2
    head = banner(__file__, source, f"cube map: {name}", [
        ("Faces", f"6 x {size}x{size} RGB565, order +X -X +Y -Y +Z -Z"),
        ("Use", f"inst->setReflect(1.0f, &g_{var}Cube) or r.setEnvMap(&g_{var}Cube)"), ("Flash", flash_text(flash))])
    out = [head,
           '#include "Resources/CubeMap.hpp"', "", "namespace pip3D", "{", "    namespace detail", "    {",
           f"        alignas(64) inline constexpr uint16_t s_{var}CubeBlob[{len(blob)}] = {{"]
    for i in range(0, len(blob), PER_LINE):
        out.append("            " + ", ".join("0x%04X" % v for v in blob[i:i + PER_LINE]) + ",")
    out += ["        };", "    }", "", f"    inline constexpr CubeMap g_{var}Cube = {{",
            f"        .data  = detail::s_{var}CubeBlob,", f"        .shift = {shift}", "    };", "}", ""]
    write(path, "\n".join(out))
    result(source, path, f"6 x {size}x{size}, {kb(flash)}")


def main():
    p = Parser(__file__, "Panorama or six face images (OpenGL layout) -> reflection cube map.")
    p.add_argument("input", nargs="?", help="equirectangular panorama (2:1, .png/.jpg)")
    p.add_argument("output", nargs="?", help="output header (default main/Textures/<Name>.hpp)")
    p.add_argument("--faces", nargs=6, metavar=SIDES, help="six images instead of a panorama: +X -X +Y -Y +Z -Z")
    p.add_argument("--size", type=int, default=128, choices=(32, 64, 128, 256), help="face side in pixels (default 128)")
    p.add_argument("--name", help="C++ name (default: file name)")
    a = p.parse_args()

    if a.faces:
        src = a.faces[0]
        out = a.input
        faces = faces_from_images(a.faces, a.size)
    elif a.input:
        src = a.input
        out = a.output
        if not os.path.exists(src):
            fail(f"{src}: no such file")
        faces = faces_from_panorama(src, a.size)
    else:
        p.error("give a panorama or --faces")

    stem = os.path.splitext(os.path.basename(src))[0]
    name = a.name or ''.join(c if (c.isascii() and c.isalnum()) or c == '_' else '_' for c in stem)
    if name and name[0].isdigit():
        name = "cube_" + name
    if not out:
        out = os.path.join(ROOT, "main", "Textures", name + ".hpp")
    write_header(out, name, faces, a.size, src)


if __name__ == "__main__":
    main()
