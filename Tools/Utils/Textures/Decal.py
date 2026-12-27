import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from Common import banner, fail, flash as flash_text, need, pack565, Parser, result, ROOT, size as kb, write

need("PIL")
from PIL import Image

LANCZOS = getattr(getattr(Image, "Resampling", Image), "LANCZOS")
KEY = 0xF81F


def pow2(n):
    return 1 << (max(n, 1).bit_length() - 1)


def main():
    ap = Parser(__file__, "Image -> decal map (bullet holes, blood, posters).")
    ap.add_argument("src", help="source image")
    ap.add_argument("out", nargs="?", help="output header (default main/Decals/<Name>.hpp)")
    ap.add_argument("--size", type=int, help="side in texels (default: the picture's size, rounded down to 2^n)")
    ap.add_argument("--cells", type=int, default=1, choices=(1, 2, 4, 8), help="atlas of N x N variants")
    ap.add_argument("--color", action="store_true", help="RGB565 map with a transparent key colour")
    a = ap.parse_args()

    if not os.path.exists(a.src):
        fail(f"{a.src}: no such file")
    if not a.out:
        a.out = os.path.join(ROOT, "main", "Decals", os.path.splitext(os.path.basename(a.src))[0] + ".hpp")
    img = Image.open(a.src).convert("RGBA")
    side = a.size if a.size else min(img.size)
    side = max(16 * a.cells, min(256, pow2(side)))
    side = max(side, pow2(a.cells) * 16)
    if img.size != (side, side):
        img = img.resize((side, side), LANCZOS)
    has_alpha = Image.open(a.src).mode in ("RGBA", "LA", "PA") or "transparency" in Image.open(a.src).info
    px = img.load()
    cell = side // a.cells

    texels = []
    for y in range(side):
        for x in range(side):
            r, g, b, al = px[x, y]
            edge = (x % cell) in (0, cell - 1) or (y % cell) in (0, cell - 1)
            if a.color:
                clear = edge or (al < 128 if has_alpha else (r > 250 and g < 5 and b > 250))
                if clear:
                    t = KEY
                else:
                    t = pack565(r, g, b)
                    if t == KEY:
                        t ^= 0x0020
            else:
                lum = (r * 299 + g * 587 + b * 114) // 1000
                cov, grey = (al, lum) if has_alpha else (255 - lum, 255)
                if edge:
                    cov = 0
                t = (cov << 8) | grey
            texels.append(t)

    bounds = [a.cells]
    for c in range(a.cells * a.cells):
        ox, oy = (c % a.cells) * cell, (c // a.cells) * cell
        lo, hi = [0xFFFF] * 4, [0] * 4
        for y in range(cell):
            for x in range(cell):
                t = texels[(oy + y) * side + ox + x]
                if (t != KEY) if a.color else (t >> 8):
                    for i, v in enumerate((x, y, x + y, x + cell - 1 - y)):
                        lo[i] = min(lo[i], v)
                        hi[i] = max(hi[i], v)
        for i in range(4):
            bounds += [lo[i], hi[i]]

    name = os.path.splitext(os.path.basename(a.out))[0]
    ident = ''.join(c if c.isalnum() else '_' for c in name)
    shift = side.bit_length() - 1
    flash = len(texels) * 2
    head = banner(__file__, a.src, f"decal map: {name}", [
        ("Map", f"{side}x{side}, " + ("RGB565, key 0xF81F is clear" if a.color else "coverage + grey per texel")),
        ("Cells", f"{a.cells}x{a.cells}" + (" (atlas: pass cells to the decal)" if a.cells > 1 else "")),
        ("Use", f"Decal{{.map = &g_{ident}Decal, ...}}"), ("Flash", flash_text(flash))])
    out = [head,
           '#include "Rendering/Decals/Decals.hpp"', "", "namespace pip3D", "{", "    namespace detail", "    {",
           f"        alignas(16) inline constexpr uint16_t s_{ident}Decal[{len(texels)}] = {{"]
    for i in range(0, len(texels), 16):
        out.append("            " + ", ".join("0x%04X" % t for t in texels[i:i + 16]) + ",")
    out += ["        };",
            f"        inline constexpr uint16_t s_{ident}Bounds[{len(bounds)}] = {{{', '.join(str(b) for b in bounds)}}};",
            "    }", "",
            f"    inline constexpr DecalMap g_{ident}Decal = {{.data = detail::s_{ident}Decal, .shift = {shift}, "
            f".color = {'true' if a.color else 'false'}, .key = 0x{KEY:04X}, .bounds = detail::s_{ident}Bounds}};",
            "}", ""]
    write(a.out, "\n".join(out))
    result(a.src, a.out, f"{side}x{side}, {a.cells}x{a.cells} cells, {kb(flash)}")


if __name__ == "__main__":
    main()
