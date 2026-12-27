import os
import re
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from Common import banner, fail, flash as flash_text, need, pack565, Parser, result, ROOT, size as kb, warn, write

need("PIL")
from PIL import Image, ImageFilter

LANCZOS = getattr(getattr(Image, "Resampling", Image), "LANCZOS")
MIN_SIZE = 16
PER_LINE = 16
EMBED_BYTES = 512 * 1024
HOLE = 0xF81F
BOX = getattr(getattr(Image, "Resampling", Image), "BOX")
BAYER = ((0, 8, 2, 10), (12, 4, 14, 6), (3, 11, 1, 9), (15, 7, 13, 5))


def prev_pow2(n):
    return 1 << (max(n, 1).bit_length() - 1)


def rgb565(img):
    data = img.convert('RGB').tobytes()
    return [pack565(data[i], data[i + 1], data[i + 2]) for i in range(0, len(data), 3)]


def parse_name(stem):
    flags = {'nomip': False, 'soft': False, 'opaque': False, 'tiled': False}
    size = None
    while True:
        low = stem.lower()
        hit = False
        for key in flags:
            if low.endswith('_' + key):
                flags[key] = True
                stem = stem[:-(len(key) + 1)]
                hit = True
        m = re.search(r'_(\d+)(?:x(\d+))?$', stem)
        if m and size is None:
            w = int(m.group(1))
            h = int(m.group(2)) if m.group(2) else w
            if w >= MIN_SIZE and h >= MIN_SIZE and (w & (w - 1)) == 0 and (h & (h - 1)) == 0:
                size = (w, h)
                stem = stem[:m.start()]
                hit = True
        if not hit:
            return stem, size, flags


def mip_chain(img, count_limit=None):
    levels = []
    w, h = img.size
    cur = img
    while w > 1 or h > 1:
        w, h = max(w >> 1, 1), max(h >> 1, 1)
        cur = cur.resize((w, h), LANCZOS)
        if w > 2 or h > 2:
            cur = cur.filter(ImageFilter.GaussianBlur(radius=0.5))
        levels.append(cur)
        if count_limit is not None and len(levels) >= count_limit:
            break
    return levels


def has_holes(img):
    if img.mode not in ('RGBA', 'LA', 'PA') and 'transparency' not in img.info:
        return False
    return img.convert('RGBA').getchannel('A').getextrema()[0] < 128


def cut_words(img, solid):
    w, h = img.size
    data = img.convert('RGBA').tobytes()
    order = sorted((i for i in range(w * h) if data[4 * i + 3]),
                   key=lambda i: (data[4 * i + 3], BAYER[i // w & 3][i % w & 3]), reverse=True)
    words = [HOLE] * (w * h)
    for i in order[:solid]:
        word = pack565(data[4 * i], data[4 * i + 1], data[4 * i + 2])
        words[i] = HOLE - 1 if word == HOLE else word
    return words


def cut_levels(base, no_mip):
    w, h = base.size
    solid = sum(1 for a in base.getchannel('A').tobytes() if a >= 128)
    share = solid / float(w * h)
    levels = [cut_words(base, solid)]
    premultiplied = base.convert('RGBa')
    while not no_mip and (w > 1 or h > 1):
        w, h = max(w >> 1, 1), max(h >> 1, 1)
        level = premultiplied.resize((w, h), BOX).convert('RGBA')
        levels.append(cut_words(level, int(share * w * h + 0.5)))
    return levels, 1.0 - share


def tile(words, w, h):
    su = w.bit_length() - 1
    out = [0] * (w * h)
    for v in range(h):
        for u in range(w):
            out[(v & ~3) << su | ((u ^ v) & (w - 1) & ~1) << 2 | (v & 3) << 1 | u & 1] = words[v * w + u]
    return out


def output_path(src, clean, forced):
    return forced or os.path.join(ROOT, "main", "Textures", clean + ".hpp")


def write_array(out, name, values, width, fmt):
    out.append(f"        alignas(64) inline constexpr uint16_t {name}[{len(values)}] = {{")
    for i in range(0, len(values), width):
        out.append("            " + ", ".join(fmt % v for v in values[i:i + width]) + ",")
    out.append("        };")


def convert(src, forced_out=None, size=None, no_mip=False):
    if not os.path.exists(src):
        fail(f"{src}: no such file")
    try:
        source = Image.open(src)
        source.load()
    except Exception as e:
        fail(f"{src}: {e}")
    img = source.convert('RGB')

    ow, oh = img.size
    stem = os.path.splitext(os.path.basename(src))[0]
    safe = ''.join(c if (c.isascii() and c.isalnum()) or c == '_' else '_' for c in stem)
    if safe and safe[0].isdigit():
        safe = 'tex_' + safe
    if safe != stem:
        warn(f"{stem}: not a C++ identifier, the texture is named {safe}")

    clean, parsed, flags = parse_name(safe)
    no_mip = no_mip or flags['nomip']
    cutout = not flags['opaque'] and has_holes(source)

    if size:
        tw = th = min(size, ow, oh)
    elif parsed:
        tw, th = min(parsed[0], ow), min(parsed[1], oh)
    else:
        tw, th = ow, oh
    tw, th = max(MIN_SIZE, prev_pow2(tw)), max(MIN_SIZE, prev_pow2(th))
    square = tw == th

    if cutout:
        img = source.convert('RGBA')
        if img.size != (tw, th):
            img = img.convert('RGBa').resize((tw, th), LANCZOS).convert('RGBA')
    elif img.size != (tw, th):
        img = img.resize((tw, th), LANCZOS)
        down = min(ow, oh) / float(min(tw, th))
        if down >= 2.0 and not flags['soft']:
            img = img.filter(ImageFilter.UnsharpMask(radius=1.5, percent=70, threshold=2))

    su, sv = tw.bit_length() - 1, th.bit_length() - 1
    holes = 0.0
    if cutout:
        words, holes = cut_levels(img, no_mip)
    else:
        words = [rgb565(l) for l in [img] + ([] if no_mip else mip_chain(img))]
    if flags['tiled']:
        words = [tile(l, tw >> k, th >> k) for k, l in enumerate(words) if min(tw, th) >> k >= 4]
    mips = words[1:]

    blob = []
    for level in words:
        blob += level
    base_words = tw * th
    flash = len(blob) * 2

    var = clean.lower()
    path = output_path(src, clean, forced_out)

    head = banner(__file__, src, f"texture: {clean}", [
        ("Size", f"{tw}x{th} RGB565" + (f" (source {ow}x{oh})" if (ow, oh) != (tw, th) else "")),
        ("Mipmaps", str(len(mips)) if mips else "none"),
        ("Cut-out", f"{holes * 100:.0f}% holes (0x{HOLE:04X})" if cutout else None),
        ("Use", f"#include \"Textures/{clean}.hpp\", mesh->setTexture(&g_{var}Texture)"),
        ("Flash", flash_text(flash))])
    out = [head, '#include "Resources/Texture.hpp"', "", "namespace pip3D", "{",
           "    namespace detail", "    {"]
    binary = os.path.splitext(path)[0] + ".bin"
    embed = flash > EMBED_BYTES
    if embed:
        out += [f"        alignas(64) inline constexpr unsigned char s_{var}TextureBytes[] = {{", "#ifdef __INTELLISENSE__", "            0",
                "#else", f'#embed "{os.path.basename(binary)}"', "#endif", "        };"]
        data = f"reinterpret_cast<const uint16_t *>(detail::s_{var}TextureBytes)"
        try:
            with open(binary, "wb") as f:
                f.write(struct.pack(f"<{len(blob)}H", *blob))
        except OSError as e:
            fail(f"cannot write {binary}: {e}")
    else:
        write_array(out, f"s_{var}TextureBlob", blob, PER_LINE, "0x%04X")
        data = f"detail::s_{var}TextureBlob"
        if os.path.exists(binary):
            os.remove(binary)
    out += ["    }", "", f"    inline {'const' if embed else 'constexpr'} Texture g_{var}Texture = {{",
            f"        .data     = {data},",
            f"        .mipData  = {data} + {base_words}," if mips else "        .mipData  = nullptr,",
            f"        .shiftU   = {su},", f"        .shiftV   = {sv if not square else 0},",
            f"        .mipCount = {len(mips)},"]
    if cutout:
        out.append("        .cutout   = true,")
    if flags['tiled']:
        out.append("        .tiled    = true,")
    out += ["    };", "}", ""]
    try:
        write(path, "\n".join(out))
    except OSError as e:
        fail(f"cannot write {path}: {e}")

    result(src, path, f"{tw}x{th}, {len(mips)} mips, {kb(flash)}")
    if max(tw, th) >= 256:
        warn(f"{os.path.basename(src)}: a {max(tw, th)} px texture takes {tw * th * 2 // 1024} KB of flash, consider a smaller one")


def main():
    p = Parser(__file__, "Image (png, jpg) -> texture with mip levels.", [("name suffixes", [
        ("_64, _512x128", "target size, power of two"), ("_nomip", "no mip chain"),
        ("_soft", "no sharpening after a big downscale"), ("_opaque", "ignore transparency"),
        ("_tiled", "8x4 tiles, for big unlit textures (128 px and more)")])])
    p.add_argument("pairs", nargs="+", metavar="input [output]", help="default output: main/Textures/<Name>.hpp; several pairs are allowed")
    p.add_argument("--size", type=int, help="force a square texture size")
    p.add_argument("--nomip", action="store_true", help="no mip chain")
    a = p.parse_args()

    files = a.pairs
    if len(files) == 1:
        files.append(None)
    if len(files) % 2:
        p.error("expected input/output pairs: in1 out1 [in2 out2 ...]")
    for i in range(0, len(files), 2):
        convert(files[i], files[i + 1], a.size, a.nomip)


if __name__ == "__main__":
    main()
