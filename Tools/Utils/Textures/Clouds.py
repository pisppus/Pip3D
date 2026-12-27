import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from Common import banner, flash, need, pack565, Parser, result, ROOT, size as kb, write

need("numpy")
import numpy as np

TILE = 256
MIP_LEVELS = 3
MACRO = 64
CACHE_LINE = 64
DEFAULT_COVERAGE = 0.48
DEFAULT_SEED = 0xC10D
DEFAULT_CLOUD = "255,253,250"


def hash3(ix, iy, iz, seed):
    h = (ix.astype(np.uint32) * np.uint32(374761393)) ^ (iy.astype(np.uint32) * np.uint32(668265263))
    h ^= (iz.astype(np.uint32) * np.uint32(2246822519)) ^ np.uint32(seed)
    h ^= h >> np.uint32(15)
    h = h * np.uint32(2246822519)
    h ^= h >> np.uint32(13)
    h = h * np.uint32(3266489917)
    h ^= h >> np.uint32(16)
    return h


def unit(h):
    return (h >> np.uint32(8)).astype(np.float32) * np.float32(1.0 / 16777216.0)


def fade(t):
    return t * t * t * (t * (t * 6 - 15) + 10)


def perlin(x, y, z, px, seed):
    x0, y0, z0 = np.floor(x).astype(np.int32), np.floor(y).astype(np.int32), np.floor(z).astype(np.int32)
    fx, fy, fz = (x - x0).astype(np.float32), (y - y0).astype(np.float32), (z - z0).astype(np.float32)
    vals = []
    for dz in (0, 1):
        for dy in (0, 1):
            for dx in (0, 1):
                h = hash3((x0 + dx) % px, (y0 + dy) % px, z0 + dz, seed)
                gx = unit(h) * 2 - 1
                gy = unit(h * np.uint32(48271)) * 2 - 1
                gz = unit(h * np.uint32(69621)) * 2 - 1
                vals.append(gx * (fx - dx) + gy * (fy - dy) + gz * (fz - dz))
    u, v, w = fade(fx), fade(fy), fade(fz)
    a = vals[0] + (vals[1] - vals[0]) * u
    b = vals[2] + (vals[3] - vals[2]) * u
    c = vals[4] + (vals[5] - vals[4]) * u
    d = vals[6] + (vals[7] - vals[6]) * u
    e = a + (b - a) * v
    f = c + (d - c) * v
    return e + (f - e) * w


def worley(x, y, z, px, seed):
    x0, y0, z0 = np.floor(x).astype(np.int32), np.floor(y).astype(np.int32), np.floor(z).astype(np.int32)
    fx, fy, fz = (x - x0).astype(np.float32), (y - y0).astype(np.float32), (z - z0).astype(np.float32)
    best = np.full(x.shape, 9.0, np.float32)
    for dz in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                h = hash3((x0 + dx) % px, (y0 + dy) % px, z0 + dz, seed)
                ox = unit(h)
                oy = unit(h * np.uint32(48271))
                oz = unit(h * np.uint32(69621))
                d = (dx + ox - fx) ** 2 + (dy + oy - fy) ** 2 + (dz + oz - fz) ** 2
                best = np.minimum(best, d)
    return np.clip(1.0 - np.sqrt(best), 0.0, 1.0)


def fbm(fn, x, y, z, px, seed, octaves, gain=0.5):
    total, amp, norm, f = 0.0, 1.0, 0.0, 1
    for o in range(octaves):
        total = total + fn(x * f, y * f, z * f, px * f, seed + o * 101) * amp
        norm += amp
        amp *= gain
        f *= 2
    return total / norm


def remap(v, lo, hi):
    return np.clip((v - lo) / np.maximum(hi - lo, 1e-4), 0.0, 1.0)


def smooth(a, b, v):
    t = remap(v, a, b)
    return t * t * (3 - 2 * t)


def grid2(freq):
    c = (np.arange(TILE, dtype=np.float32) + 0.5) / TILE * freq
    x, y = np.meshgrid(c, c)
    return x, y, np.zeros_like(x)


def turbulence(x, y, z, px, seed, octaves, gain):
    total, amp, norm, f = 0.0, 1.0, 0.0, 1
    for o in range(octaves):
        total = total + np.abs(perlin(x * f, y * f, z * f + o * 0.31, px * f, seed + o * 57)) * amp
        norm += amp
        amp *= gain
        f *= 2
    return total / norm * 2.4


def shifted(a, dx, dy):
    ix, iy = int(np.floor(dx)), int(np.floor(dy))
    fx, fy = dx - ix, dy - iy
    r = lambda i, j: np.roll(a, shift=(-j, -i), axis=(0, 1))
    return (r(ix, iy) * (1 - fx) * (1 - fy) + r(ix + 1, iy) * fx * (1 - fy) + r(ix, iy + 1) * (1 - fx) * fy + r(ix + 1, iy + 1) * fx * fy)


def blur(a, radius):
    out = a
    for axis in (0, 1):
        acc = out.copy()
        for k in range(1, radius + 1):
            acc += np.roll(out, k, axis) + np.roll(out, -k, axis)
        out = acc / (2 * radius + 1)
    return out


def cumulus(coverage, seed):
    x, y, z = grid2(4)
    wx = fbm(perlin, x, y, z + 0.31, 4, seed + 2, 3) * 0.9
    wy = fbm(perlin, x, y, z + 0.77, 4, seed + 3, 3) * 0.9
    x3, y3, z3 = grid2(3)
    cells = fbm(worley, x3 + wx * 0.45, y3 + wy * 0.45, z3 + 0.5, 3, seed + 4, 2)
    xl, yl, zl = grid2(2)
    large = fbm(perlin, xl, yl, zl + 0.37, 2, seed + 1, 3) + 0.5
    mass = remap(cells, 0.2, 0.85) * 0.75 + remap(large, 0.2, 0.8) * 0.6
    xb, yb, zb = grid2(5)
    bx = fbm(perlin, xb, yb, zb + 0.11, 5, seed + 6, 3) * 0.6
    by = fbm(perlin, xb, yb, zb + 0.59, 5, seed + 7, 3) * 0.6
    billow = turbulence(xb + bx, yb + by, zb + 0.5, 5, seed + 8, 5, 0.52)
    puffs = fbm(worley, (xb + bx) * 2, (yb + by) * 2, zb + 0.5, 10, seed + 9, 2, 0.5)
    field = mass + (billow - 0.62) * 0.70 + (puffs - 0.45) * 0.34
    lo = np.quantile(field, 1.0 - coverage)
    hi = np.quantile(field, 1.0 - coverage * 0.10)
    thick = remap(field, lo, hi)
    xf, yf, zf = grid2(14)
    wf = fbm(perlin, xf, yf, zf + 0.9, 14, seed + 12, 3)
    wisp = fbm(perlin, xf + wf * 2.0, yf + wf * 1.3, zf + 0.2, 14, seed + 13, 3, 0.55) + 0.5
    soft = remap(field, lo - 0.10, lo + 0.17)
    alpha = smooth(0.0, 1.0, soft + (wisp - 0.55) * 0.45 * (1.0 - smooth(0.3, 0.9, soft)) * smooth(0.0, 0.15, soft))
    alpha = blur(np.power(np.clip(alpha, 0.0, 1.0), 0.85), 1)
    volume = blur(blur(thick, 3), 3)
    towards = shifted(volume, -8.0, -7.0)
    side = np.clip((volume - towards) * 1.4, -0.3, 0.3)
    core = smooth(0.15, 0.85, blur(blur(thick, 7), 7))
    lumps = blur(blur(billow - 0.62, 2), 1) * 0.55 + blur(blur(puffs - 0.45, 2), 1) * 0.30
    rim = (1.0 - smooth(0.05, 0.75, soft)) * smooth(0.0, 0.15, soft)
    shade = 0.78 - 0.52 * core + side * 1.25 + lumps * smooth(0.0, 0.35, volume) + rim * 0.22
    return alpha, blur(blur(shade, 1), 1)


def cirrus(seed):
    x, y, z = grid2(3)
    wx = fbm(perlin, x, y, z + 0.2, 3, seed + 50, 3) * 1.1
    wy = fbm(perlin, x, y, z + 0.8, 3, seed + 51, 3) * 0.5
    u = (x + y + wx)
    v = (y * 3.0 + wy * 3.0)
    streak = fbm(perlin, u, v, z + 0.4, 3, seed + 52, 4, 0.58) * 1.5 + 0.5
    patch = fbm(perlin, x + wx, y + wy, z + 0.6, 3, seed + 53, 3) * 1.6 + 0.5
    a = smooth(0.40, 1.0, streak) * smooth(0.45, 0.95, patch)
    return blur(a * 0.40, 1), np.full_like(a, 0.90)


def clouds(coverage, seed):
    ac, sc = cumulus(coverage, seed)
    ai, si = cirrus(seed)
    ai = ai * (1.0 - ac * 0.5)
    alpha = remap(ac + (1 - ac) * ai, 0.04, 1.0)
    shade = (ac * sc + (1 - ac) * ai * si) / np.maximum(alpha, 1e-4)
    mask = alpha > 0.02
    lo, hi = np.quantile(shade[mask], 0.01), np.quantile(shade[mask], 0.93)
    shade = np.where(mask, remap(shade, lo, hi), 1.0)
    return (np.clip(np.rint(alpha * 255), 0, 255).astype(np.uint8),
            np.clip(np.rint(shade * 255), 0, 255).astype(np.uint8))


def macro_map(seed):
    c = (np.arange(MACRO, dtype=np.float32) + 0.5) / MACRO
    words = np.zeros((MACRO, MACRO), np.uint32)
    for i, freq in enumerate((6, 3, 3)):
        x, y = np.meshgrid(c * freq, c * freq)
        v = fbm(perlin, x, y, np.full_like(x, 0.3 + i), freq, seed + 7 + i * 31, 2)
        v = np.clip((v - v.mean()) / (v.std() + 1e-6) * 0.42, -1.0, 1.0)
        words |= np.rint(v * 127.0 + 128.0).astype(np.uint32) << (8 * i)
    return words


def build_mips(alpha, shade):
    levels = [(alpha, shade)]
    for _ in range(MIP_LEVELS - 1):
        a, s = levels[-1]
        h, w = a.shape
        a4 = a.astype(np.float32).reshape(h // 2, 2, w // 2, 2)
        s4 = s.astype(np.float32).reshape(h // 2, 2, w // 2, 2)
        total = a4.sum(axis=(1, 3))
        weighted = (a4 * s4).sum(axis=(1, 3))
        next_shade = np.where(total > 0.0, weighted / np.maximum(total, 1e-6), s4.mean(axis=(1, 3)))
        levels.append((np.clip(np.rint(a4.mean(axis=(1, 3))), 0, 255).astype(np.uint8),
                       np.clip(np.rint(next_shade), 0, 255).astype(np.uint8)))
    return levels


def pack_level(alpha, shade):
    h, w = alpha.shape
    out = np.zeros((h, w + CACHE_LINE // 2), dtype=np.uint16)
    out[:, :w] = alpha.astype(np.uint16) | (shade.astype(np.uint16) << 8)
    return out


def words_lines(words):
    lines = []
    for row in words:
        for i in range(0, row.shape[0], 8):
            lines.append("            " + ", ".join(f"0x{int(v):08X}" for v in row[i:i + 8]) + ",")
    return lines


def write_header(levels, macro, cloud_rgb, coverage, seed, out_path):
    default565 = pack565(*cloud_rgb)
    packed = [pack_level(a, s) for a, s in levels]
    total = sum(p.nbytes for p in packed) + macro.nbytes
    head = banner(__file__, None, "cloud mask: Clouds", [
        ("Tile", f"{TILE}x{TILE}"), ("Mipmaps", str(len(packed) - 1)),
        ("Texel", "alpha (low byte) + shade (high byte)"),
        ("Macro", f"{MACRO}x{MACRO} over 8 tiles: density, warp u, warp v (bytes, 128 = zero)"),
        ("Coverage", f"{coverage:.2f}, seed 0x{seed:04x}"),
        ("Colour", f"rgb({cloud_rgb[0]}, {cloud_rgb[1]}, {cloud_rgb[2]}) = 0x{default565:04X}"), ("Flash", flash(total))])
    out = [head, "#include <cstdint>", "", "namespace pip3D", "{", "    namespace detail", "    {"]
    for level, p in enumerate(packed):
        h, stride = p.shape
        out.append(f"        alignas(64) inline constexpr uint32_t s_cloudsTex{level}[{h}][{stride // 2}] = {{")
        out += words_lines(np.ascontiguousarray(p).view("<u4"))
        out.append("        };")
    out.append(f"        inline constexpr uint32_t s_cloudsMacro[{MACRO}][{MACRO}] = {{")
    out += words_lines(macro)
    out += ["        };", "    }", ""]
    for level, p in enumerate(packed):
        out.append(f"    inline constexpr uint16_t CLOUDS_STRIDE{level} = {p.shape[1]};")
    out += [f"    inline constexpr uint16_t CLOUDS_PANO_W = {TILE};",
            f"    inline constexpr uint16_t CLOUDS_PANO_H = {TILE};",
            f"    inline constexpr uint16_t CLOUDS_DEFAULT_COLOR = 0x{default565:04X};", "}", ""]
    write(out_path, "\n".join(out))
    return total


def main():
    p = Parser(__file__, "Draws the sky clouds of the engine: one tiling picture.")
    p.add_argument("output", nargs="?", default=os.path.join(ROOT, "Pip3D", "Rendering", "Environment", "Clouds", "Data.hpp"),
                   help="output header (default Pip3D/Rendering/Environment/Clouds/Data.hpp)")
    p.add_argument("--coverage", type=float, default=DEFAULT_COVERAGE, help="share of the sky under clouds (default 0.50)")
    p.add_argument("--seed", type=lambda x: int(x, 0), default=DEFAULT_SEED, help="noise seed")
    p.add_argument("--cloud", default=DEFAULT_CLOUD, help="default cloud colour r,g,b")
    a = p.parse_args()

    cloud_rgb = tuple(int(v) for v in a.cloud.split(","))
    alpha, shade = clouds(a.coverage, a.seed)
    total = write_header(build_mips(alpha, shade), macro_map(a.seed), cloud_rgb, a.coverage, a.seed, a.output)
    result(None, a.output, f"{TILE}x{TILE}, coverage {a.coverage:.2f}, {kb(total)}")


if __name__ == "__main__":
    main()
