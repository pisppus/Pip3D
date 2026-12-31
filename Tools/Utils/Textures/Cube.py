import math
import os
import sys
from pathlib import Path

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


def read_rgb(path):
    try:
        with Image.open(path) as image:
            return image.convert("RGB")
    except OSError as error:
        fail(str(error))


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
    img = read_rgb(path)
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
        img = read_rgb(p)
        if img.size != (size, size):
            img = img.resize((size, size), getattr(getattr(Image, "Resampling", Image), "LANCZOS"))
        d = img.tobytes()
        faces.append([rgb565(d[i], d[i + 1], d[i + 2]) for i in range(0, len(d), 3)])
    return faces


def cube_uv(np, d):
    x, y, z = np.moveaxis(d, -1, 0)
    axis = np.argmax(np.abs(d), axis=-1)
    major = np.take_along_axis(d, axis[..., None], axis=-1)[..., 0]
    sign = np.where(major < 0, -1, 1)
    s = np.select((axis == 0, axis == 1), (-z * sign, x), x * sign)
    t = np.where(axis == 1, z * sign, -y)
    scale = 0.5 / np.abs(major)
    return 2 * axis + (major < 0), s * scale + 0.5, t * scale + 0.5


def face_rays(np, face, grid):
    u, v = np.meshgrid(grid, grid)
    return np.stack(np.broadcast_arrays(*direction(face, u, v)), axis=-1)


def linear_rgb(np, rgb):
    return np.where(rgb <= 0.04045, rgb / 12.92, np.power((rgb + 0.055) / 1.055, 2.4))


def srgb(np, linear):
    return np.where(linear <= 0.0031308, 12.92 * linear, 1.055 * np.power(linear, 1 / 2.4) - 0.055)


def angular_taps(np, rays, blur, count=128):
    d = rays / np.linalg.norm(rays, axis=-1, keepdims=True)
    up = np.zeros_like(d)
    up[..., 1] = np.abs(d[..., 1]) < 0.9
    up[..., 2] = 1 - up[..., 1]
    right = np.cross(up, d)
    right /= np.linalg.norm(right, axis=-1, keepdims=True)
    up = np.cross(d, right)
    sigma = math.tan(math.radians(blur))
    for i in range(count):
        angle = i * (math.pi * (3 - math.sqrt(5)))
        radius = sigma * math.sqrt(-2 * math.log1p(-(i + 0.5) / count))
        yield d + right * (radius * math.cos(angle)) + up * (radius * math.sin(angle))


def blur_faces(faces, size, blur):
    need("numpy")
    import numpy as np

    side = math.isqrt(len(faces[0]))
    src = np.asarray(faces, dtype=np.uint16).reshape(6, side, side)
    rgb = linear_rgb(np, np.stack(((src >> 11) / 31, ((src >> 5) & 63) / 63, (src & 31) / 31), axis=-1))
    return pack_faces(srgb(np, blur_cube(rgb, size, blur)))


def blur_cube(rgb, size, blur):
    import numpy as np

    side = rgb.shape[1]
    padded = np.empty((6, side + 2, side + 2, 3))
    grid = (np.arange(-1, side + 1) + 0.5) / side
    for face in range(6):
        f, u, v = cube_uv(np, face_rays(np, face, grid))
        padded[face] = rgb[f, np.clip((v * side).astype(int), 0, side - 1),
                           np.clip((u * side).astype(int), 0, side - 1)]
        padded[face, 1:-1, 1:-1] = rgb[face]

    grid = (np.arange(size) + 0.5) / size
    out = np.zeros((6, size, size, 3))
    taps = 128 if blur else 1
    for face in range(6):
        radiance = out[face]
        for ray in angular_taps(np, face_rays(np, face, grid), blur, taps):
            f, u, v = cube_uv(np, ray)
            x, y = u * side + 0.5, v * side + 0.5
            i, j = x.astype(int), y.astype(int)
            a, b = (x - i)[..., None], (y - j)[..., None]
            top = padded[f, j, i] * (1 - a) + padded[f, j, i + 1] * a
            bottom = padded[f, j + 1, i] * (1 - a) + padded[f, j + 1, i + 1] * a
            radiance += top * (1 - b) + bottom * b
        radiance /= taps
    return out


def pack_faces(rgb):
    return [[rgb565(*c) for c in face.reshape(-1, 3) * 255] for face in rgb]


def write_header(path, name, faces, size, source, probes=None, box=None):
    shift = size.bit_length() - 1
    blob = [v for f in faces for v in f]
    var = name.lower()
    flash = len(blob) * 2
    use = f"inst->setReflect(1.0f, &g_{var}Cube) or r.setEnvMap(&g_{var}Cube)"
    grid = None
    if probes:
        grid = f"{probes[0]} x {probes[1]} floor probes"
        use = f"glossFloor(..., &g_{var}Cube), soft with probesX and probesZ"
    head = banner(__file__, source, f"cube map: {name}", [
        ("Faces", f"6 x {size}x{size} RGB565, order +X -X +Y -Y +Z -Z"),
        ("Grid", grid), ("Use", use), ("Flash", flash_text(flash))])
    out = [head, '#include "Resources/CubeMap.hpp"', "", "namespace pip3D", "{", "    namespace detail", "    {"]
    data = f"detail::s_{var}CubeBlob"
    qualifier = "constexpr"
    if probes:
        import numpy as np

        binary = Path(path).with_suffix(".bin")
        values = np.asarray(blob, dtype="<u2").reshape(probes[0] * probes[1], 6 * size * size).T.tobytes()
        if not binary.is_file() or binary.read_bytes() != values:
            binary.parent.mkdir(parents=True, exist_ok=True)
            tmp = binary.with_suffix(f".{os.getpid()}.tmp")
            tmp.write_bytes(values)
            tmp.replace(binary)
            result(source, str(binary), kb(flash))
        out += [f"        alignas(64) inline constexpr uint8_t s_{var}CubeBlob[] = {{",
                "#ifdef __INTELLISENSE__", "0", "#else", f'#embed "{binary.name}"', "#endif"]
        data = f"reinterpret_cast<const uint16_t *>({data})"
        qualifier = "const"
    else:
        out.append(f"        alignas(64) inline constexpr uint16_t s_{var}CubeBlob[{len(blob)}] = {{")
        for i in range(0, len(blob), PER_LINE):
            out.append("            " + ", ".join("0x%04X" % v for v in blob[i:i + PER_LINE]) + ",")
    out += ["        };", "    }", "", f"    inline {qualifier} CubeMap g_{var}Cube = {{",
            f"        .data  = {data},", f"        .shift = {shift}"]
    if box is not None:
        out[-1] += ","
        out.append("        .box   = {" + ", ".join(f"{value:.6f}f" for value in box) + "}")
    out.append("    };")
    if probes:
        out += [f"    inline constexpr uint8_t g_{var}ProbesX = {probes[0]}, g_{var}ProbesZ = {probes[1]};"]
    out += ["}", ""]
    write(path, "\n".join(out))
    result(source, path, f"6 x {size}x{size}, {kb(flash)}")


def main():
    p = Parser(__file__, "Panorama or six face images (OpenGL layout) -> reflection cube map.")
    p.add_argument("input", nargs="?", help="equirectangular panorama (2:1, .png/.jpg)")
    p.add_argument("output", nargs="?", help="output header (default main/Textures/<Name>.hpp)")
    p.add_argument("--faces", nargs=6, metavar=SIDES, help="six images instead of a panorama: +X -X +Y -Y +Z -Z")
    p.add_argument("--size", type=int, default=128, choices=(32, 64, 128, 256), help="face side in pixels (default 128)")
    p.add_argument("--blur", type=float, default=0.0, metavar="DEGREES", help="angular Gaussian blur in linear light (0..30)")
    p.add_argument("--name", help="C++ name (default: file name)")
    a = p.parse_args()

    if not 0.0 <= a.blur <= 30.0:
        p.error("--blur must be between 0 and 30 degrees")
    source_size = max(a.size, 128) if a.blur else a.size
    if a.faces:
        src = a.faces[0]
        out = a.input
        faces = faces_from_images(a.faces, source_size)
    elif a.input:
        src = a.input
        out = a.output
        faces = faces_from_panorama(src, source_size)
    else:
        p.error("give a panorama or --faces")

    stem = os.path.splitext(os.path.basename(src))[0]
    name = a.name or ''.join(c if (c.isascii() and c.isalnum()) or c == '_' else '_' for c in stem)
    if name and name[0].isdigit():
        name = "cube_" + name
    if not out:
        out = os.path.join(ROOT, "main", "Textures", name + ".hpp")
    if a.blur:
        faces = blur_faces(faces, a.size, a.blur)
    write_header(out, name, faces, a.size, src)


if __name__ == "__main__":
    main()
