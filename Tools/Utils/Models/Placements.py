import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from Common import banner, fail, flash, result, write
from Obj import rgb888_to_565, sanitize_asset_name


def convert_placements(txt_path, out_path):
    props = []
    scale = 0.01
    rows = []
    with open(txt_path, 'r', encoding='utf-8', errors='ignore') as f:
        for ln, line in enumerate(f, 1):
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            parts = line.split()
            if parts[0] == 'props':
                props = [sanitize_asset_name(x) for x in parts[1:]]
                if any(not x for x in props):
                    fail(f"Placement line {ln}: bad prop name")
                if len(set(props)) != len(props):
                    fail(f"Placement line {ln}: duplicate prop name")
            elif parts[0] == 'scale':
                if len(parts) < 2:
                    fail(f"Placement line {ln}: scale needs a number")
                try:
                    scale = float(parts[1])
                except ValueError:
                    fail(f"Placement line {ln}: scale '{parts[1]}' is not a number")
                if not scale > 0.0:
                    fail(f"Placement line {ln}: scale must be > 0")
            else:
                if len(parts) not in (5, 8):
                    fail(f"Placement line {ln}: expected 'prop x y z yaw [r g b]'")
                name = sanitize_asset_name(parts[0])
                if not name:
                    fail(f"Placement line {ln}: bad prop name")
                try:
                    x, y, z, yaw = (int(v) for v in parts[1:5])
                except ValueError:
                    fail(f"Placement line {ln}: x, y, z and yaw must be integers")
                rgb = parts[5:]
                if rgb:
                    try:
                        rgb = [int(v) for v in rgb]
                    except ValueError:
                        fail(f"Placement line {ln}: r g b must be integers")
                rows.append((name, x, y, z, yaw, rgb))

    if not props:
        fail(f"Placements: no 'props' line in '{txt_path}'")
    if not rows:
        fail(f"Placements: no placement rows in '{txt_path}'")

    for name, x, y, z, yaw, _rgb in rows:
        if name not in props:
            fail(f"Placement line: prop '{name}' is not in the props list")
        for v in (x, y, z):
            if not -32768 <= v <= 32767:
                fail(f"Placement line: coordinate {v} out of int16")
        if not 0 <= yaw <= 255:
            fail(f"Placement line: yaw {yaw} out of 0..255")

    prop_idx = {name: i for i, name in enumerate(props)}

    var = sanitize_asset_name(os.path.splitext(os.path.basename(out_path))[0]) or "placements"
    out = [banner(__file__, txt_path, "placements", [
        ("Props", f"{len(props)}: " + ", ".join(props)), ("Placements", str(len(rows))),
        ("Use", f"r.drawPlacements({var})"), ("Flash", flash(len(rows) * 12))]),
           '#include "Rendering/Mesh/Instance.hpp"'] + [f'#include "Models/{name}.hpp"' for name in props]
    out += ["", f"namespace pip3D::detail::{var}_set", "{"]
    for name in props:
        out.append(f"    static {name[0].upper() + name[1:]} {name.lower()}Mesh;")
    out += ["", "    static Mesh *const props[] = {" + ", ".join("&" + name.lower() + "Mesh" for name in props) + "};", "",
            f"    inline const Placement placements[{len(rows)}] = {{"]
    for name, x, y, z, yaw, rgb in rows:
        c565 = rgb888_to_565(int(rgb[0]), int(rgb[1]), int(rgb[2])) if rgb else 0xFFFF
        out.append(f"        {{ {prop_idx[name]}, {x}, {y}, {z}, {yaw}, kPlacementVisible, Color(0x{c565:04X}u) }},")
    out += ["    };", "}", "", "namespace pip3D", "{", f"    inline const PlacementSet {var} = {{",
            f"        detail::{var}_set::placements, {len(rows)},", f"        detail::{var}_set::props, {len(props)},",
            f"        {scale}f", "    };", "}", ""]
    write(out_path, "\n".join(out))
    result(txt_path, out_path, f"{len(rows)} placements, {len(props)} props")
    return True
