import math
import os
import re
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from Common import ROOT, banner, fail, flash, need, Parser, result, size as kb, warn, write

need("PIL")
from PIL import Image, ImageDraw, ImageFont

ENGINE_OUT = os.path.join(ROOT, "Pip3D", "Rendering", "UI", "Data", "Font.hpp")
EXTRA = [0x00B0, 0x00B1, 0x00B7, 0x00D7, 0x00AB, 0x00BB, 0x2013, 0x2014,
         0x2022, 0x2026, 0x2116, 0x2190, 0x2191, 0x2192, 0x2193]
CYR = list(range(0x0410, 0x0450)) + [0x0401, 0x0451, 0x0404, 0x0454, 0x0406, 0x0456, 0x0407, 0x0457, 0x0490, 0x0491]
MAX_GLYPH = 15


def identifier(path):
    s = re.sub(r"\W", "_", os.path.splitext(os.path.basename(path))[0])
    return "_" + s if s[:1].isdigit() else s


def rasterize(path, size, gamma):
    try:
        font = ImageFont.truetype(path, size, layout_engine=ImageFont.Layout.BASIC)
    except OSError as e:
        fail(f"{path}: {e}")
    bx, by, n = 8, 4 * int(size) + 8, 8 * int(size) + 16

    def render(cp):
        img = Image.new("L", (n, n), 0)
        ImageDraw.Draw(img).text((bx, by), chr(cp), font=font, fill=255, anchor="ls")
        return img

    notdef = render(0xFFFF).tobytes()
    cap = by - render(ord("H")).getbbox()[1]
    cps = sorted(set(range(0x20, 0x7F)) | set(EXTRA) | set(CYR))
    glyphs, pix, missing = {}, [], []
    for cp in cps:
        img = render(cp)
        if cp != 0x20 and img.tobytes() == notdef:
            missing.append(cp)
            continue
        adv = int(round(font.getlength(chr(cp))))
        if cp == 0x20:
            adv = max(adv, int(round(size * 0.38)))
        bb = img.getbbox()
        if bb is None:
            glyphs[cp] = (len(pix), 0, 0, 0, 0, 0, adv)
            continue
        w, h = bb[2] - bb[0], bb[3] - bb[1]
        if w > MAX_GLYPH or h > 255:
            fail(f"{os.path.basename(path)}: '{chr(cp)}' is {w} px wide, the HUD takes glyphs up to {MAX_GLYPH} px: use a smaller --size")
        off = len(pix)
        for i, v in enumerate(img.crop(bb).tobytes()):
            a4 = min(15, max(0, int(round(15 * math.pow(v / 255.0, gamma)))))
            if a4:
                pix.append(a4 | ((i % w) << 4) | ((i // w) << 8))
        glyphs[cp] = (off, len(pix) - off, w, h, bb[0] - bx, by - bb[1], adv)
    if ord("?") not in glyphs:
        fail(f"{os.path.basename(path)}: the font has no '?'")
    for cp in missing:
        glyphs[cp] = glyphs[ord("?")]
    if missing:
        warn(f"{os.path.basename(path)}: {len(missing)} characters are not in the font and are drawn as '?'")
    return cps, [glyphs[cp] for cp in cps], pix, cap, len(missing)


def generate(path, out, size, gamma, name, engine):
    cps, glyphs, pix, cap, missing = rasterize(path, size, gamma)
    top = max(g[5] for g in glyphs)
    line = cap + max(g[3] - g[5] for g in glyphs if g[3]) + 2
    fallback = cps.index(ord("?"))
    cyr = cps.index(0x0410)
    total = len(cps) * 2 + len(glyphs) * 8 + len(pix) * 2
    licence = next((f for f in ("OFL.txt", "LICENSE.txt", "LICENSE") if os.path.isfile(os.path.join(os.path.dirname(path), f))), None)
    font = "kFont" if engine else name
    pre = "kFont" if engine else name
    out_lines = [banner(__file__, path, f"{'HUD font' if engine else 'font'}: {name}", [
        ("Glyphs", f"{len(cps)}: ASCII, Cyrillic (RU, UA), symbols" + (f", {missing} drawn as '?'" if missing else "")),
        ("Size", f"{size:g} px, line {line} px, cap {cap} px"),
        ("Alpha", f"4 bits per pixel, gamma {gamma:g}"),
        ("Licence", licence),
        ("Use", None if engine else f"#include \"Fonts/{name}.hpp\", r.setFont(&{name})"),
        ("Flash", flash(total))]),
        '#include "Rendering/UI/Text.hpp"', ""]
    ns, inner, ind = ("pip3D::ui", "", "    ") if engine else ("pip3D", "detail", "        ")
    out_lines += [f"namespace {ns}", "{"]
    if inner:
        out_lines += [f"    namespace {inner}", "    {"]
    q = "ui::" if not engine else ""
    out_lines.append(f"{ind}inline constexpr uint16_t {pre}Codes[{len(cps)}] = {{")
    for i in range(0, len(cps), 12):
        out_lines.append(f"{ind}    " + ", ".join("0x%04X" % c for c in cps[i:i + 12]) + ",")
    out_lines += [f"{ind}}};", "", f"{ind}inline constexpr {q}Glyph {pre}Glyphs[{len(glyphs)}] = {{"]
    out_lines += [f"{ind}    {{%d, %d, %d, %d, %d, %d, %d}}," % g for g in glyphs]
    out_lines += [f"{ind}}};", "", f"{ind}inline constexpr uint16_t {pre}Pix[{len(pix)}] = {{"]
    for i in range(0, len(pix), 12):
        out_lines.append(f"{ind}    " + ", ".join("0x%03X" % b for b in pix[i:i + 12]) + ",")
    out_lines.append(f"{ind}}};")
    if inner:
        out_lines += ["    }", ""]
    ref = "" if engine else "detail::"
    out_lines += ["", f"    inline constexpr {q}Font {font} = {{{ref}{pre}Codes, {ref}{pre}Glyphs, {ref}{pre}Pix, {len(cps)}, "
                      f"{fallback}, {cyr}, {cap}, {top - cap}, {line}}};", "}", ""]
    write(out, "\n".join(out_lines))
    result(path, out, f"{len(cps)} glyphs, {size:g} px, line {line} px, {kb(total)}")


def main():
    ap = Parser(__file__, "Font (ttf, otf, ttc) -> bitmap font for the HUD.")
    ap.add_argument("font", help=".ttf, .otf or .ttc file")
    ap.add_argument("out", nargs="?", help="output header (default main/Fonts/<Name>.hpp)")
    ap.add_argument("--size", type=float, default=10.25, help="size in pixels (default 10.25)")
    ap.add_argument("--gamma", type=float, default=0.7, help="edge weight, below 1 = bolder (default 0.7)")
    ap.add_argument("--name", help="C++ name (default: the file name)")
    ap.add_argument("--engine", action="store_true", help="write the engine's own HUD font (Pip3D/Rendering/UI/Data/Font.hpp)")
    a = ap.parse_args()
    if not os.path.isfile(a.font):
        fail(f"{a.font}: no such file")
    name = a.name or identifier(a.font)
    out = a.out or (ENGINE_OUT if a.engine else os.path.join(ROOT, "main", "Fonts", name + ".hpp"))
    generate(a.font, out, a.size, a.gamma, name, a.engine)


if __name__ == "__main__":
    main()
