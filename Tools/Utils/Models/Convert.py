import math
import os
import struct
import sys
from collections import deque

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from Common import banner, fail, flash, need, Parser, result, ROOT, size as kb, warn, writer

need("numpy")
import numpy as np

from Obj import (pack_normal, rgb888_to_565, sanitize_asset_name, texture_hint, min_enclosing_ball,
                 cluster_triangles, split_triangles_once, split_tjunctions, compute_chunk_cone, parse_obj,
                 DEFAULT_CHUNK_SIZE, MAX_CHUNK_SIZE, DEFAULT_COLOR_565)
from Instances import detect_instances
from Lod import build_lods, LEAF_FACES
from Placements import convert_placements

AUTO_CHUNK_MAX_FACES = 4096
POS_SUB_GRID = 128
MAX_COLLAPSED = 0.01

_HEX_BYTES = [f"0x{b:02X}," for b in range(256)]


def _float_lit(value, spec=".9g"):
    text = f"{float(value):{spec}}"
    if "." not in text and "e" not in text and "E" not in text:
        text += ".0"
    return text


def unpack_normal(oct16):
    nx = ((oct16 >> 8) & 0xFF) * (1.0 / 127.5) - 1.0
    ny = (oct16 & 0xFF) * (1.0 / 127.5) - 1.0
    nz = 1.0 - abs(nx) - abs(ny)
    if nz < 0.0:
        sx = 1.0 if nx >= 0.0 else -1.0
        sy = 1.0 if ny >= 0.0 else -1.0
        old_x = nx
        nx = (1.0 - abs(ny)) * sx
        ny = (1.0 - abs(old_x)) * sy
    length = math.sqrt(nx * nx + ny * ny + nz * nz)
    if length < 1e-9:
        return (0.0, 0.0, 1.0)
    return (nx / length, ny / length, nz / length)


def _pos_quant_setup(raw_vertices, ordered_triangles, center_y, center,
                     scale_override, pos_snap):
    if center is None or scale_override is None:
        xs = [v[0] for v in raw_vertices]
        ys = [v[1] for v in raw_vertices]
        zs = [v[2] for v in raw_vertices]
        min_x, max_x = min(xs), max(xs)
        min_y, max_y = min(ys), max(ys)
        min_z, max_z = min(zs), max(zs)
        cx = (min_x + max_x) * 0.5
        cz = (min_z + max_z) * 0.5
        cy = (min_y + max_y) * 0.5 if center_y else 0.0
    if center is not None:
        cx, cy, cz = center

    if scale_override is not None:
        scale = scale_override
    else:
        max_val = max(max_x - cx, cx - min_x, max_y - cy, cy - min_y, max_z - cz, cz - min_z)
        scale = 32767.0 / max_val if max_val > 1e-6 else 1.0

    used = {c[0] for tri in ordered_triangles for c in tri['corners']}
    mesh_ext = 0.0
    for i in used:
        v = raw_vertices[i]
        mesh_ext = max(mesh_ext, abs(v[0] - cx), abs(v[1] - cy), abs(v[2] - cz))
    mesh_ext *= 2.0 * scale
    pos_snap = min(pos_snap, 1 << round(math.log2(max(1.0, mesh_ext / 1024.0))))
    if pos_snap > 1 and ordered_triangles:
        idx = np.array([[c[0] for c in t['corners']] for t in ordered_triangles])
        lim = 32768 - pos_snap
        g = np.clip(np.rint((np.asarray(raw_vertices, dtype=np.float64)[idx] - (cx, cy, cz)) * scale), -lim, lim)
        g = g.astype(np.int64)

        def flat(step):
            q = (g + step // 2) & ~(step - 1)
            n = np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0])
            return (n == 0).all(axis=1)

        exact = flat(1)
        while pos_snap > 1 and (flat(pos_snap) & ~exact).sum() > MAX_COLLAPSED * len(ordered_triangles):
            pos_snap //= 2
    half = pos_snap // 2
    grid_lim = 32768 - pos_snap
    mask = ~(pos_snap - 1)
    cache = {}

    def qpos(i):
        q = cache.get(i)
        if q is None:
            v = raw_vertices[i]
            px = max(-grid_lim, min(grid_lim, int(round((v[0] - cx) * scale))))
            py = max(-grid_lim, min(grid_lim, int(round((v[1] - cy) * scale))))
            pz = max(-grid_lim, min(grid_lim, int(round((v[2] - cz) * scale))))
            q = ((px + half) & mask, (py + half) & mask, (pz + half) & mask)
            cache[i] = q
        return q

    return scale, pos_snap, qpos


def normals_redundant(parsed_triangles, raw_vertices, raw_normals, center_y):
    _, _, qpos = _pos_quant_setup(raw_vertices, parsed_triangles,
                                  center_y, None, None, POS_SUB_GRID)
    cos_tol = math.cos(math.radians(3.0))
    for tri in parsed_triangles:
        corners = tri['corners']
        qs = [qpos(corner[0]) for corner in corners]
        ax = qs[1][0] - qs[0][0]; ay = qs[1][1] - qs[0][1]; az = qs[1][2] - qs[0][2]
        bx = qs[2][0] - qs[0][0]; by = qs[2][1] - qs[0][1]; bz = qs[2][2] - qs[0][2]
        nx = ay * bz - az * by
        ny = az * bx - ax * bz
        nz = ax * by - ay * bx
        nlen = math.sqrt(nx * nx + ny * ny + nz * nz)
        if nlen < 1e-6:
            continue
        nx /= nlen; ny /= nlen; nz /= nlen
        for corner in corners:
            if corner[2] == -1 or corner[2] >= len(raw_normals):
                continue
            on = unpack_normal(pack_normal(*raw_normals[corner[2]]))
            dot = on[0] * nx + on[1] * ny + on[2] * nz
            if dot < cos_tol:
                return False
    return True


def _verify_chunk_stream(chunks, faces, data, expected, has_uv, store_normals):
    compact = not has_uv and not store_normals

    def bad(msg):
        fail(f"chunk stream check: {msg}")

    face_cursor = 0
    for ci, ch in enumerate(chunks):
        elist = expected[ci]
        epos, eattr, efaces = elist

        if ch['posCount'] > 255 or ch['attrCount'] > 255 or ch['faceCount'] > 255:
            bad(f"chunk {ci}: counts exceed uint8 "
                 f"(pos={ch['posCount']} attr={ch['attrCount']} face={ch['faceCount']})")
        if (ch['posCount'] != len(epos) or ch['attrCount'] != len(eattr)
                or ch['faceCount'] != len(efaces)):
            bad(f"chunk {ci}: header counts disagree with encoded content")
        if ch['faceOffset'] != face_cursor:
            bad(f"chunk {ci}: faceOffset {ch['faceOffset']} != running {face_cursor}")

        pos_rec = 3 if (ch['flags'] & 1) else 6
        off = ch['dataOffset']
        for pi in range(ch['posCount']):
            if pos_rec == 3:
                rx, ry, rz = data[off], data[off + 1], data[off + 2]
            else:
                rx, ry, rz = struct.unpack_from('<HHH', data, off)
            off += pos_rec
            sh = ch['posShift'] if pos_rec == 3 else 0
            got = (ch['minX'] + (rx << sh), ch['minY'] + (ry << sh),
                   ch['minZ'] + (rz << sh))
            if got != epos[pi]:
                bad(f"chunk {ci} pos {pi}: decoded {got} != expected {epos[pi]}")

        attr_off = ch['dataOffset'] + ch['posCount'] * pos_rec + ((ch['posCount'] * pos_rec) & 1)
        aoff = attr_off
        for ai in range(ch['attrCount']):
            if compact:
                got = (0, 0, 0)
            else:
                if has_uv:
                    qu, qv = struct.unpack_from('<HH', data, aoff)
                    aoff += 4
                else:
                    qu = qv = 0
                if store_normals:
                    octv, = struct.unpack_from('<H', data, aoff)
                    aoff += 2
                else:
                    octv = 0
                got = (qu, qv, octv)
            if got != eattr[ai]:
                bad(f"chunk {ci} attr {ai}: decoded {got} != expected {eattr[ai]}")

        for fi, rec in enumerate(efaces):
            if compact:
                p0, p1, p2 = rec
                a0 = a1 = a2 = 0
            else:
                p0, p1, p2, a0, a1, a2 = rec
            if max(p0, p1, p2) >= ch['posCount']:
                bad(f"chunk {ci} face {face_cursor + fi}: position index out of range {rec}")
            if not compact and max(a0, a1, a2) >= ch['attrCount']:
                bad(f"chunk {ci} face {face_cursor + fi}: attr index out of range {rec}")
            if faces[face_cursor + fi] != rec:
                bad(f"chunk {ci} face {face_cursor + fi}: face table mismatch")

        face_cursor += ch['faceCount']

    if face_cursor != len(faces):
        bad(f"face count mismatch: chunks cover {face_cursor}, table has {len(faces)}")


QUAD_UV_TOL = 150


def pair_quads(records, mats, pos, attrs, snap, has_uv):
    out, out_mats, pairs = [], [], 0
    start = 0
    while start < len(records):
        end = start
        while end < len(records) and mats[end] == mats[start]:
            end += 1
        run = records[start:end]
        P = np.array(pos, dtype=np.float64)
        edges = {}
        for k, r in enumerate(run):
            for e in range(3):
                f = (e + 1) % 3
                edges.setdefault((r[e], r[f], r[3 + e], r[3 + f]), []).append((k, e))
        found = []
        for k, r in enumerate(run):
            for e in range(3):
                f = (e + 1) % 3
                for m, g in edges.get((r[f], r[e], r[3 + f], r[3 + e]), ()):
                    if m <= k:
                        continue
                    s = run[m]
                    a, b, c = f, (f + 1) % 3, e
                    d = (g + 2) % 3
                    ia, ib, ic, jd = r[a], r[b], r[c], s[d]
                    if len({ia, ib, ic, jd}) < 4:
                        continue
                    q = P[[ia, ib, ic, jd]]
                    n = np.cross(q[1] - q[0], q[2] - q[0])
                    area = np.linalg.norm(n)
                    other = np.cross(q[2] - q[0], q[3] - q[0])
                    if area < 1e-9 or abs(np.dot(n, q[3] - q[0])) / area > snap:
                        continue
                    n /= area
                    turns = [np.dot(np.cross(q[(i + 1) % 4] - q[i], q[(i + 2) % 4] - q[(i + 1) % 4]), n) for i in range(4)]
                    if min(turns) <= 1e-3 * max(turns):
                        continue
                    if has_uv:
                        u, v, w = q[1] - q[0], q[2] - q[0], q[3] - q[0]
                        uu, uv, vv, wu, wv = u @ u, u @ v, v @ v, w @ u, w @ v
                        det = uu * vv - uv * uv
                        x, y = (wu * vv - wv * uv) / det, (wv * uu - wu * uv) / det
                        t = [attrs[i] for i in (r[3 + a], r[3 + b], r[3 + c], s[3 + d])]
                        if any(abs(t[0][i] + x * (t[1][i] - t[0][i]) + y * (t[2][i] - t[0][i]) - t[3][i]) > QUAD_UV_TOL for i in (0, 1)):
                            continue
                    size = np.linalg.norm(other)
                    found.append((min(area, size) / max(area, size), k, m, (a, b, c), g, (g + 1) % 3, d))
        used = set()
        merged = {}
        for _, k, m, abc, ga, gc, gd in sorted(found, key=lambda z: -z[0]):
            if k in used or m in used:
                continue
            used |= {k, m}
            r, s = run[k], run[m]
            merged[k] = (tuple(r[i] for i in abc) + tuple(r[3 + i] for i in abc),
                         (s[ga], s[gc], s[gd], s[3 + ga], s[3 + gc], s[3 + gd]))
        for k, r in enumerate(run):
            if k in merged:
                one, two = merged[k]
                last = out[-1] if out else None
                if last is not None and one[0] == last[0] and one[1] == last[2]:
                    a, b, c, d = one[0], one[1], one[2], two[2]
                    ta, tb, tc, td = one[3], one[4], one[5], two[5]
                    one, two = (c, d, a, tc, td, ta), (c, a, b, tc, ta, tb)
                out += (one, two)
                pairs += 1
        singles = [r for k, r in enumerate(run) if k not in used]
        for r in singles:
            for _ in range(3):
                last = out[-1] if out else None
                if last is None or not (r[0] == last[0] and r[1] == last[2] and r[3] == last[3] and r[4] == last[5]):
                    break
                r = (r[1], r[2], r[0], r[4], r[5], r[3])
            out.append(r)
        out_mats += mats[start:end]
        start = end
    return out, pairs


def build_chunked_mesh(ordered_triangles, raw_vertices, raw_normals, raw_texcoords,
                       center_y, chunk_size, store_normals, center=None,
                       scale_override=None, pos_snap=POS_SUB_GRID, store_uv=True, lod=0, lod_budget=None,
                       lod_manual=(), texture_of=None, quads=False):

    if chunk_size <= 0:
        chunk_size = (255 if len(ordered_triangles) <= AUTO_CHUNK_MAX_FACES
                      else DEFAULT_CHUNK_SIZE)
    chunk_size = max(1, min(int(chunk_size), MAX_CHUNK_SIZE))

    scale, pos_snap, qpos = _pos_quant_setup(
        raw_vertices, ordered_triangles, center_y, center, scale_override, pos_snap)
    shift_cap = pos_snap.bit_length() - 1

    def has_area(tri):
        a, b, c = (qpos(k[0]) for k in tri['corners'])
        ux, uy, uz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
        vx, vy, vz = c[0] - a[0], c[1] - a[1], c[2] - a[2]
        return uy * vz != uz * vy or uz * vx != ux * vz or ux * vy != uy * vx

    kept = [t for t in ordered_triangles if has_area(t)]
    if kept:
        ordered_triangles = kept

    has_uv = store_uv and len(raw_texcoords) > 0
    compact_faces = not has_uv and not store_normals

    uv_min_u, uv_max_u = 1e30, -1e30
    uv_min_v, uv_max_v = 1e30, -1e30
    if has_uv:
        for tri in ordered_triangles:
            for corner in tri['corners']:
                if corner[1] != -1 and corner[1] < len(raw_texcoords):
                    u, v = raw_texcoords[corner[1]]
                    v = 1.0 - v
                    uv_min_u = min(uv_min_u, u)
                    uv_max_u = max(uv_max_u, u)
                    uv_min_v = min(uv_min_v, v)
                    uv_max_v = max(uv_max_v, v)
        if uv_min_u > uv_max_u:
            uv_min_u, uv_max_u = 0.0, 1.0
        if uv_min_v > uv_max_v:
            uv_min_v, uv_max_v = 0.0, 1.0
        uv_span_u = (uv_max_u - uv_min_u) if (uv_max_u - uv_min_u) > 1e-9 else 1.0
        uv_span_v = (uv_max_v - uv_min_v) if (uv_max_v - uv_min_v) > 1e-9 else 1.0
    else:
        uv_min_u = uv_min_v = 0.0
        uv_span_u = uv_span_v = 1.0

    def quant_uv(u, v):
        if not has_uv:
            return 0, 0
        qu = max(0, min(65535, int(round((u - uv_min_u) * 65535.0 / uv_span_u))))
        qv = max(0, min(65535, int(round((v - uv_min_v) * 65535.0 / uv_span_v))))
        return qu, qv

    n_normals = len(raw_normals)
    packed_normals = {}

    def corner_attr(corner, tri):
        if not store_normals:
            oct16 = 0
        elif corner[2] != -1 and corner[2] < n_normals:
            oct16 = packed_normals.get(corner[2])
            if oct16 is None:
                oct16 = pack_normal(*raw_normals[corner[2]])
                packed_normals[corner[2]] = oct16
        else:
            oct16 = pack_normal(*tri['fallback_norm'])
        if corner[1] != -1 and corner[1] < len(raw_texcoords):
            tu, tv = raw_texcoords[corner[1]]
        else:
            tu, tv = 0.0, 0.0
        qu, qv = quant_uv(tu, 1.0 - tv)
        return qu, qv, oct16

    def lod_key(corner, tri):
        qu, qv, oct16 = corner_attr(corner, tri)
        explicit = store_normals and corner[2] != -1 and corner[2] < n_normals
        return (qu, qv), (unpack_normal(oct16) if explicit else None)

    def fits(ch):
        return (len(ch) <= 255 and len({qpos(c[0]) for t in ch for c in t['corners']}) <= 255
                and len({corner_attr(c, t) for t in ch for c in t['corners']}) <= 255)

    def finalize(chs):
        out = []
        queue = deque(chs)
        while queue:
            ch = queue.popleft()
            if fits(ch):
                out.append(ch)
            else:
                left, right = split_triangles_once(ch)
                queue.appendleft(right)
                queue.appendleft(left)
        return out

    pos_ids = {}
    attr_ids = {}

    def keys(corner, tri):
        p = pos_ids.setdefault(qpos(corner[0]), len(pos_ids))
        return p, attr_ids.setdefault(corner_attr(corner, tri), len(attr_ids))

    def cluster(tris):
        if texture_of is None:
            return finalize(cluster_triangles(tris, raw_vertices, chunk_size, keys))
        parts = {}
        for t in tris:
            parts.setdefault(str(texture_of(t['material'])), []).append(t)
        return [ch for k in sorted(parts, key=str) for ch in finalize(cluster_triangles(parts[k], raw_vertices, chunk_size, keys))]

    base = cluster(ordered_triangles)
    manual = [[t for t in level if has_area(t)] for level in lod_manual]
    want = (lod and len(ordered_triangles) > 24) or manual
    nodes = build_lods(base, raw_vertices, raw_texcoords if has_uv else [], qpos, lod_key, snap=pos_snap,
                       leaf=lod or LEAF_FACES, budget=lod_budget, manual=[lv for lv in manual if lv], auto=bool(lod),
                       ) if want else None
    if nodes and all(nd['leaf'] for nd in nodes):
        nodes = None
    if nodes:
        groups = [nd['chunks'] if nd['leaf'] else cluster(nd['tris'])
                  for nd in nodes]
    else:
        groups = [base]
    group_chunks = []
    chunk_headers = []
    all_faces = []
    all_face_mats = []
    expected_chunks = []
    data = bytearray()
    total_pos = 0
    total_attr = 0
    delta8_chunks = 0
    face_offset = 0

    last_mat = None
    quad_count = 0
    for group in groups:
        group_chunks.append(len(chunk_headers))
        for ch in group:
            mats = {}
            for tri in ch:
                mats.setdefault(tri['material'], []).append(tri)
            if len(mats) > 1:
                order = sorted(mats, key=lambda m: (m != last_mat, str(m)))
                ch = [tri for m in order for tri in mats[m]]
            chunk_pos = {}
            chunk_attr = {}
            pos_list = []
            attr_list = []
            face_records = []

            for tri in ch:
                tri_indices_p = []
                tri_indices_a = []
                for corner in tri['corners']:
                    pos = qpos(corner[0])
                    p_idx = chunk_pos.get(pos)
                    if p_idx is None:
                        p_idx = chunk_pos[pos] = len(pos_list)
                        pos_list.append(pos)

                    attr_key = corner_attr(corner, tri)
                    if attr_key not in chunk_attr:
                        chunk_attr[attr_key] = len(attr_list)
                        attr_list.append(attr_key)
                    a_idx = chunk_attr[attr_key]

                    tri_indices_p.append(p_idx)
                    tri_indices_a.append(a_idx)

                if compact_faces:
                    face_records.append(tuple(tri_indices_p))
                else:
                    face_records.append((*tri_indices_p, *tri_indices_a))

            if quads and not compact_faces:
                face_records, made = pair_quads(face_records, [tri['material'] for tri in ch], pos_list, attr_list, pos_snap, has_uv)
                quad_count += made
            all_face_mats.extend(tri['material'] for tri in ch)
            last_mat = ch[-1]['material']

            ch_min_x = min(p[0] for p in pos_list); ch_max_x = max(p[0] for p in pos_list)
            ch_min_y = min(p[1] for p in pos_list); ch_max_y = max(p[1] for p in pos_list)
            ch_min_z = min(p[2] for p in pos_list); ch_max_z = max(p[2] for p in pos_list)

            ext = max(ch_max_x - ch_min_x, ch_max_y - ch_min_y, ch_max_z - ch_min_z)
            pos_shift = 0
            while pos_shift < shift_cap and ext > 255 << pos_shift:
                pos_shift += 1
            delta8 = ext <= 255 << pos_shift
            if delta8:
                delta8_chunks += 1

            chunk_data_offset = len(data)

            for (px, py, pz) in pos_list:
                if delta8:
                    data += bytes(((px - ch_min_x) >> pos_shift,
                                   (py - ch_min_y) >> pos_shift,
                                   (pz - ch_min_z) >> pos_shift))
                else:
                    data += struct.pack('<HHH', px - ch_min_x, py - ch_min_y, pz - ch_min_z)
            if len(data) & 1:
                data += b'\x00'

            for (qu, qv, oct16) in attr_list:
                if has_uv:
                    data += struct.pack('<HH', qu, qv)
                if store_normals:
                    data += struct.pack('<H', oct16)
            while len(data) & 3:
                data += b'\x00'

            oct_axis, cone_sin = compute_chunk_cone(ch, raw_vertices)

            chunk_headers.append({
                'minX': ch_min_x, 'minY': ch_min_y, 'minZ': ch_min_z,
                'maxX': ch_max_x, 'maxY': ch_max_y, 'maxZ': ch_max_z,
                'dataOffset': chunk_data_offset,
                'faceOffset': face_offset,
                'posCount': len(pos_list),
                'attrCount': len(attr_list),
                'faceCount': len(face_records),
                'flags': 1 if delta8 else 0,
                'posShift': pos_shift if delta8 else 0,
                'coneNormal': oct_axis,
                'coneSin': cone_sin,
            })
            all_faces.extend(face_records)
            expected_chunks.append((pos_list, attr_list, face_records))
            face_offset += len(face_records)
            total_pos += len(pos_list)
            total_attr += len(attr_list)

    _verify_chunk_stream(chunk_headers, all_faces, data, expected_chunks,
                         has_uv, store_normals)

    group_chunks.append(len(chunk_headers))
    base_chunks = len(chunk_headers)
    lods = []
    if nodes:
        base_chunks = group_chunks[sum(1 for nd in nodes if nd['leaf'])]
        boxes = []
        for i, nd in enumerate(nodes):
            hs = chunk_headers[group_chunks[i]:group_chunks[i + 1]]
            lo = [min(h[k] for h in hs) for k in ('minX', 'minY', 'minZ')]
            hi = [max(h[k] for h in hs) for k in ('maxX', 'maxY', 'maxZ')]
            for k in nd['children']:
                lo = [min(lo[a], boxes[k][0][a]) for a in range(3)]
                hi = [max(hi[a], boxes[k][1][a]) for a in range(3)]
            boxes.append((lo, hi))
            err = nd['error']
            lods.append((*lo, *hi, 0 if err < 0.01 else min(65535, int(math.ceil(err))),
                         0xFFFF if nd['parent'] < 0 else nd['parent'],
                         group_chunks[i], group_chunks[i + 1] - group_chunks[i]))
        for i, nd in enumerate(nodes):
            if nd['parent'] >= 0 and lods[nd['parent']][6] < lods[i][6]:
                raise RuntimeError("LOD error order")

    return {
        'quads': quad_count,
        'lods': lods,
        'base_chunks': base_chunks,
        'base_pos': sum(c['posCount'] for c in chunk_headers[:base_chunks]),
        'base_faces': sum(c['faceCount'] for c in chunk_headers[:base_chunks]),
        'chunks': chunk_headers,
        'faces': all_faces,
        'face_materials': all_face_mats,
        'data': bytes(data),
        'total_pos': total_pos,
        'total_attr': total_attr,
        'delta8_chunks': delta8_chunks,
        'scale': scale,
        'uv_min_u': uv_min_u, 'uv_span_u': uv_span_u,
        'uv_min_v': uv_min_v, 'uv_span_v': uv_span_v,
        'has_uv': has_uv,
        'store_normals': store_normals,
        'face_stride': 3 if compact_faces else 6,
    }


def build_submesh_ranges(face_materials, materials, default_color_565, tex_index=None):

    has_colors = any(m is not None and m in materials for m in face_materials)
    if not has_colors:
        return []

    sub_meshes = []
    offset = 0
    i = 0
    n = len(face_materials)
    while i < n:
        m = face_materials[i]
        j = i
        while j < n and face_materials[j] == m:
            j += 1
        if m is not None and m in materials:
            r, g, b = materials[m]['color']
            color565 = rgb888_to_565(r, g, b)
            name = m
        else:
            color565 = default_color_565
            name = 'default' if m is None else m
        tex = 0
        if tex_index and m is not None and m in materials:
            tex = tex_index.get(materials[m].get('texture'), 0)
        sub_meshes.append({
            'name': name,
            'color565': color565,
            'faceOffset': offset,
            'faceCount': j - i,
            'texture': tex,
        })
        offset += j - i
        i = j
    return sub_meshes


def write_header(out_path, class_name, var_name, mesh, sub_meshes,
                 bcx, bcy, bcz, br, src_basename, texture_name=None, textures=None):
    chunks = mesh['chunks']
    faces = mesh['faces']
    data = mesh['data']
    verts_count = mesh['total_pos']
    faces_count = len(faces)
    chunks_count = len(chunks)
    sub_count = len(sub_meshes)
    has_uv = mesh['has_uv']
    has_normals = mesh['store_normals']

    chunk_bytes = chunks_count * 28
    face_stride = mesh['face_stride']
    face_bytes = faces_count * face_stride
    submesh_bytes = sub_count * 12
    lod_bytes = len(mesh['lods']) * 16
    total_bytes = chunk_bytes + face_bytes + submesh_bytes + lod_bytes + len(data)

    radius_ratio = br / 32767.0
    cx_ratio = bcx / 32767.0
    cy_ratio = bcy / 32767.0
    cz_ratio = bcz / 32767.0

    os.makedirs(os.path.dirname(out_path) or '.', exist_ok=True)

    streams = [n for n, on in (("UV", has_uv), ("normal", has_normals)) if on]
    extra = faces_count - mesh['base_faces']
    hint = texture_hint(texture_name) if texture_name and not textures else None
    head = banner(__file__, src_basename, f"model: {class_name}", [
        ("Triangles", f"{mesh['base_faces']}" + (f" (+{extra} in {len(mesh['lods'])} detail levels)" if mesh['lods'] else "")),
        ("Chunks", f"{chunks_count} ({mesh['delta8_chunks']} with 8-bit positions)"),
        ("Positions", f"{verts_count}"),
        ("Corners", f"{mesh['total_attr']}: " + (" + ".join(streams) if streams else "no attributes, face normals at runtime")),
        ("Materials", f"{sub_count}" + (f", {len(textures)} textures set by the mesh" if textures else "") if sub_count > 1 else None),
        ("Texture", f"#include \"Textures/{hint['hpp']}.hpp\", mesh->setTexture(&{hint['var']})"
                    if hint and hint['class'] and hint['class'] != class_name else None),
        ("Bounds", f"centre ({cx_ratio:.3f}, {cy_ratio:.3f}, {cz_ratio:.3f}), radius {radius_ratio:.3f} of the size"),
        ("Flash", flash(total_bytes))])
    with writer(out_path) as f:
        f.write(head + "\n")
        f.write('#include "Geometry/Mesh.hpp"\n')
        for t in textures or []:
            f.write(f'#include "Textures/{texture_hint(t)["hpp"]}.hpp"\n')
        f.write("\n")
        f.write("namespace pip3D\n{\n")
        f.write("    namespace detail\n    {\n")

        _emit_geometry(f, var_name, mesh, sub_meshes)
        if textures:
            ptrs = ", ".join("&" + texture_hint(t)['var'] for t in textures)
            f.write(f"        inline constexpr const Texture *s_{var_name}Textures[{len(textures)}] = {{ {ptrs} }};\n")

        f.write("    }\n\n")

        f.write(f"    class {class_name} : public Mesh\n    {{\n    public:\n")
        f.write(f"        explicit {class_name}(float size = 1.0f)\n")
        _ctor_mesh_args(f, var_name, chunks_count, faces_count, has_uv,
                        has_normals, sub_meshes)
        f.write("        {\n")
        f.write("            autoScale(size);\n")
        f.write(f"            finalizeGeometry({mesh['base_pos']}, {mesh['base_faces']},\n")
        f.write(f"                              Vector3({cx_ratio:.6f}f, {cy_ratio:.6f}f, {cz_ratio:.6f}f) * (size * 0.5f),\n")
        f.write(f"                              {radius_ratio:.6f}f * (size * 0.5f));\n")
        _emit_lods(f, var_name, mesh)
        if mesh.get('quads'):
            f.write("            setQuads(true);\n")
        if has_uv:
            f.write(f"            finalizeUVRange({_float_lit(mesh['uv_min_u'])}f, {_float_lit(mesh['uv_span_u'])}f,\n")
            f.write(f"                            {_float_lit(mesh['uv_min_v'])}f, {_float_lit(mesh['uv_span_v'])}f);\n")
        if textures:
            f.write(f"            setTextures(detail::s_{var_name}Textures, {len(textures)});\n")
        if texture_name:
            f.write("            setWantsTexture(true);\n")
        f.write(f"            bindDeleter<{class_name}>();\n")
        f.write("        }\n    };\n}\n")

    return total_bytes, verts_count, faces_count, chunks_count, sub_count


def _grid_positions(mesh):
    px_all, py_all, pz_all = [], [], []
    data = mesh['data']
    for ch in mesh['chunks']:
        off = ch['dataOffset']
        for _ in range(ch['posCount']):
            if ch['flags'] & 1:
                rx, ry, rz = data[off], data[off + 1], data[off + 2]
                off += 3
            else:
                rx, ry, rz = struct.unpack_from('<HHH', data, off)
                off += 6
            sh = ch['posShift'] if ch['flags'] & 1 else 0
            px_all.append(ch['minX'] + (rx << sh))
            py_all.append(ch['minY'] + (ry << sh))
            pz_all.append(ch['minZ'] + (rz << sh))
    return px_all, py_all, pz_all


def _emit_geometry(f, var_name, mesh, sub_meshes):
    chunks = mesh['chunks']
    data = mesh['data']

    f.write(f"        alignas(4) inline constexpr detail::MeshChunk s_{var_name}Chunks[{len(chunks)}] = {{\n")
    for ch in chunks:
        f.write(
            f"            {{ {ch['minX']}, {ch['minY']}, {ch['minZ']}, "
            f"{ch['maxX']}, {ch['maxY']}, {ch['maxZ']}, "
            f"{ch['dataOffset']}u, {ch['faceOffset']}u, "
            f"{ch['posCount']}, {ch['attrCount']}, {ch['faceCount']}, {ch['flags']}, "
            f"{ch['coneNormal']}, {ch['coneSin']}, {ch['posShift']} }},\n")
    f.write("        };\n\n")

    if mesh['lods']:
        f.write(f"        alignas(4) inline constexpr detail::MeshLod s_{var_name}Lods[{len(mesh['lods'])}] = {{\n")
        for l in mesh['lods']:
            f.write("            { " + ", ".join(str(v) for v in l) + " },\n")
        f.write("        };\n\n")

    if sub_meshes:
        f.write(f"        alignas(4) inline constexpr detail::SubMesh s_{var_name}SubMeshes[{len(sub_meshes)}] = {{\n")
        for sm in sub_meshes:
            f.write(
                f"            {{ {sm['faceOffset']}u, {sm['faceCount']}u, "
                f"Color(0x{sm['color565']:04X}u), {sm.get('texture', 0)}u }},\n")
        f.write("        };\n\n")

    blob = bytearray()
    for rec in mesh['faces']:
        blob += bytes(rec)
    stream_offset = len(blob)
    blob += data

    f.write(f"        inline constexpr uint32_t s_{var_name}StreamOffset = {stream_offset}u;\n\n")
    f.write(f"        alignas(4) inline constexpr uint8_t s_{var_name}Geometry[{len(blob)}] = {{\n")
    hexb = _HEX_BYTES
    f.write("".join("            " + "".join(map(hexb.__getitem__, blob[i:i + 16])) + "\n"
                    for i in range(0, len(blob), 16)))
    f.write("        };\n\n")


def _emit_lods(f, var_name, mesh):
    if mesh['lods']:
        f.write(f"            setLods(detail::s_{var_name}Lods, {len(mesh['lods'])}, {mesh['base_chunks']});\n")


def _ctor_mesh_args(f, var_name, chunks_count, faces_count, has_uv, has_normals,
                    sub_meshes):
    f.write(f"            : Mesh(detail::s_{var_name}Chunks, {chunks_count},\n")
    f.write(f"                   detail::s_{var_name}Geometry + detail::s_{var_name}StreamOffset,\n")
    f.write(f"                   reinterpret_cast<const detail::Face *>(detail::s_{var_name}Geometry), {faces_count},\n")
    f.write(f"                   {'true' if has_uv else 'false'}, "
            f"{'true' if has_normals else 'false'}, true,\n")
    if sub_meshes:
        f.write(f"                   detail::s_{var_name}SubMeshes, {len(sub_meshes)})\n")
    else:
        f.write("                   nullptr, 0)\n")


def _emit_mesh_class(f, class_name, var_name, mesh, sub_meshes, natural, bounds,
                     has_normals, wants_texture=False):
    bcx, bcy, bcz, br = bounds
    faces_count = len(mesh['faces'])
    chunks_count = len(mesh['chunks'])
    f.write(f"    class {class_name} : public Mesh\n    {{\n    public:\n")
    natural_lit = _float_lit(natural, ".6g")
    f.write(f"        explicit {class_name}(float size = {natural_lit}f)\n")
    _ctor_mesh_args(f, var_name, chunks_count, faces_count, mesh['has_uv'],
                    has_normals, sub_meshes)
    f.write("        {\n")
    f.write("            autoScale(size);\n")
    f.write(f"            finalizeGeometry({mesh['base_pos']}, {mesh['base_faces']},\n")
    f.write(f"                              Vector3({bcx / 32767.0:.6f}f, {bcy / 32767.0:.6f}f, "
            f"{bcz / 32767.0:.6f}f) * (size * 0.5f),\n")
    f.write(f"                              {br / 32767.0:.6f}f * (size * 0.5f));\n")
    _emit_lods(f, var_name, mesh)
    if mesh.get('quads'):
        f.write("            setQuads(true);\n")
    if mesh['has_uv']:
        f.write(f"            finalizeUVRange({_float_lit(mesh['uv_min_u'])}f, {_float_lit(mesh['uv_span_u'])}f,\n")
        f.write(f"                            {_float_lit(mesh['uv_min_v'])}f, {_float_lit(mesh['uv_span_v'])}f);\n")
    if wants_texture:
        f.write("            setWantsTexture(true);\n")
    f.write(f"            bindDeleter<{class_name}>();\n")
    f.write("        }\n    };\n\n")


def _convert_tile(header_path, class_name, var_name, src_basename, primary_texture,
                  parsed_triangles, raw_vertices, raw_normals, raw_texcoords, materials,
                  props, consumed, center_y, chunk_size, store_normals,
                  default_color_565, pos_snap, store_uv=True, lod=0, lod_budget=None):
    min_x = min(v[0] for v in raw_vertices); max_x = max(v[0] for v in raw_vertices)
    min_y = min(v[1] for v in raw_vertices); max_y = max(v[1] for v in raw_vertices)
    min_z = min(v[2] for v in raw_vertices); max_z = max(v[2] for v in raw_vertices)
    cx = (min_x + max_x) * 0.5
    cz = (min_z + max_z) * 0.5
    cy = (min_y + max_y) * 0.5 if center_y else 0.0

    max_val = max(max(abs(v[0] - cx), abs(v[1] - cy), abs(v[2] - cz))
                  for v in raw_vertices)
    grid = 32767.0 / max_val if max_val > 1e-6 else 1.0
    natural = 2.0 * max_val

    remainder_tris = [t for i, t in enumerate(parsed_triangles) if i not in consumed]
    remainder = None
    if remainder_tris:
        remainder = build_chunked_mesh(remainder_tris, raw_vertices, raw_normals,
                                       raw_texcoords, center_y, chunk_size,
                                       store_normals, center=(cx, cy, cz),
                                       scale_override=grid, pos_snap=pos_snap,
                                       store_uv=store_uv, lod=lod, lod_budget=lod_budget)

    prop_meshes = []
    for p in props:
        prop_tris = [parsed_triangles[ti] for ti in p['tris']]
        pm = build_chunked_mesh(prop_tris, raw_vertices, raw_normals, raw_texcoords,
                                center_y, chunk_size, store_normals,
                                center=p['center'], scale_override=grid,
                                pos_snap=pos_snap, store_uv=store_uv, lod=lod, lod_budget=lod_budget)
        prop_meshes.append(pm)

    os.makedirs(os.path.dirname(header_path) or '.', exist_ok=True)
    wants_texture = primary_texture is not None
    total = sum(len(m['data']) + len(m['faces']) * m['face_stride'] + len(m['chunks']) * 28 + len(m['lods']) * 16
                for m in ([remainder] if remainder else []) + prop_meshes)
    placed = sum(1 + len(p['members']) for p in props)
    with writer(header_path) as f:
        hint = texture_hint(primary_texture) if primary_texture else None
        f.write(banner(__file__, src_basename, f"model tile: {class_name}", [
            ("Props", f"{len(props)}: " + ", ".join(p['name'][0].upper() + p['name'][1:] for p in props)),
            ("Placements", f"{placed}, use {var_name}_tile(size) with r.drawPlacements"),
            ("Rest", f"{len(remainder['faces'])} triangles in {class_name}" if remainder else None),
            ("Texture", f"#include \"Textures/{hint['hpp']}.hpp\", setTexture(&{hint['var']}) on every class"
                        if hint and hint['class'] and hint['class'] != class_name else None),
            ("Flash", flash(total))]) + "\n")
        f.write('#include "Rendering/Mesh/Instance.hpp"\n\n')
        f.write("namespace pip3D\n{\n    namespace detail\n    {\n")
        prop_subs = [build_submesh_ranges(pm['face_materials'], materials,
                                          default_color_565)
                     for pm in prop_meshes]
        rsub = (build_submesh_ranges(remainder['face_materials'], materials,
                                     default_color_565)
                if remainder else [])
        for p, pm, psub in zip(props, prop_meshes, prop_subs):
            _emit_geometry(f, p['name'].lower(), pm, psub)
        if remainder:
            _emit_geometry(f, var_name, remainder, rsub)
        f.write("    }\n\n")

        if remainder:
            bx, by, bz, br = min_enclosing_ball(*_grid_positions(remainder), iterations=128)
            _emit_mesh_class(f, class_name, var_name, remainder, rsub, natural,
                             (bx, by, bz, br), store_normals, wants_texture)

        for p, pm, psub in zip(props, prop_meshes, prop_subs):
            pb = min_enclosing_ball(*_grid_positions(pm), iterations=128)
            pclass = p['name'][0].upper() + p['name'][1:]
            _emit_mesh_class(f, pclass, p['name'].lower(), pm, psub, natural, pb,
                             store_normals, wants_texture)

        f.write("    namespace detail::" + var_name + "_tile\n    {\n")
        for p in props:
            pclass = p["name"][0].upper() + p["name"][1:]
            f.write("    static " + pclass + " " + pclass[0].lower() + pclass[1:] + "Obj;\n")
        f.write("\n")

        f.write("    inline const Placement placements["
                + str(sum(1 + len(p['members']) for p in props)) + "] = {\n")
        for pi, (p, pm) in enumerate(zip(props, prop_meshes)):
            px = max(-32767, min(32767, int(round((p['center'][0] - cx) * grid))))
            py = max(-32767, min(32767, int(round((p['center'][1] - cy) * grid))))
            pz = max(-32767, min(32767, int(round((p['center'][2] - cz) * grid))))
            f.write(f"        {{ {pi}, {px}, {py}, {pz}, 0, "
                    f"kPlacementVisible, Color(0xFFFFu) }},\n")
            for m, (yaw, cb) in p['members']:
                mx = max(-32767, min(32767, int(round((cb[0] - cx) * grid))))
                my = max(-32767, min(32767, int(round((cb[1] - cy) * grid))))
                mz = max(-32767, min(32767, int(round((cb[2] - cz) * grid))))
                f.write(f"        {{ {pi}, {mx}, {my}, {mz}, {yaw}, "
                        f"kPlacementVisible, Color(0xFFFFu) }},\n")
        f.write("    };\n\n")

        f.write("    static Mesh *const props[] = {\n")
        for p in props:
            pclass = p['name'][0].upper() + p['name'][1:]
            f.write(f"        &{pclass[0].lower() + pclass[1:]}Obj,\n")
        f.write("    };\n\n")
        f.write("    inline const PlacementSet set = {\n")
        f.write(f"        placements, {sum(1 + len(p['members']) for p in props)},\n")
        f.write(f"        props, {len(props)},\n")
        f.write(f"        {_float_lit(1.0 / grid)}f, true\n")
        f.write("    };\n\n")
        f.write("    }\n\n")
        f.write("    inline PlacementSet " + var_name + "_tile(float size)\n    {\n")
        f.write("        PlacementSet s = detail::" + var_name + "_tile::set;\n")
        f.write(f"        s.unitScale *= size * {_float_lit(1.0 / natural)}f;\n")
        f.write("        return s;\n    }\n}\n")

    return natural, grid, total


def parse_color_arg(s):
    parts = s.split(',')
    if len(parts) != 3:
        fail(f"--default-color '{s}': expected r,g,b in 0..255")
    try:
        r, g, b = int(parts[0]), int(parts[1]), int(parts[2])
    except ValueError:
        fail(f"--default-color '{s}': expected r,g,b in 0..255")
    if any(v < 0 or v > 255 for v in (r, g, b)):
        fail(f"--default-color '{s}': values must be in 0..255")
    return rgb888_to_565(r, g, b)


def manual_lod_files(obj_path):
    stem = os.path.splitext(obj_path)[0]
    if stem.lower().endswith("_notile"):
        stem = stem[:-len("_notile")]
    out = []
    while os.path.isfile(f"{stem}_lod{len(out) + 1}.obj"):
        out.append(f"{stem}_lod{len(out) + 1}.obj")
    return out


def convert_obj(obj_path, force_output_path=None, center_y=False,
                     chunk_size=DEFAULT_CHUNK_SIZE,
                     default_color_565=DEFAULT_COLOR_565,
                     store_normals=True, pos_snap=POS_SUB_GRID,
                     uv_mode="auto", normals_mode="auto", no_tiles=False, lod=0, lod_budget=None, tjunctions=True,
                     split_textures=False, quads=False):
    if not os.path.exists(obj_path):
        fail(f"Source file '{obj_path}' not found!")

    src_basename = os.path.basename(obj_path)
    file_stem = os.path.splitext(src_basename)[0]

    NOTILE_SUFFIX = "_notile"
    clean_stem = file_stem
    if file_stem.lower().endswith(NOTILE_SUFFIX) and len(file_stem) > len(NOTILE_SUFFIX):
        clean_stem = file_stem[:-len(NOTILE_SUFFIX)]
        no_tiles = True

    raw_vertices, raw_normals, raw_texcoords, parsed_triangles, has_uv, materials, primary_texture = parse_obj(obj_path)
    notes = []

    if not parsed_triangles:
        fail(f"No valid faces in '{obj_path}'!")

    lod_manual = []
    for path in manual_lod_files(obj_path):
        lv, ln, lt, ltris, _, lmats, _ = parse_obj(path)
        vo, no, to = len(raw_vertices), len(raw_normals), len(raw_texcoords)
        raw_vertices += lv
        raw_normals += ln
        raw_texcoords += lt
        for name, mat in lmats.items():
            materials.setdefault(name, mat)
        for t in ltris:
            t['corners'] = [(c[0] + vo, c[1] + to if c[1] != -1 else -1, c[2] + no if c[2] != -1 else -1)
                            for c in t['corners']]
        lod_manual.append(ltris)
    if lod_manual and not no_tiles:
        no_tiles = True

    if uv_mode == "auto":
        store_uv = primary_texture is not None
        if raw_texcoords and not store_uv:
            notes.append("UV dropped: no texture in the materials")
    elif uv_mode == "keep":
        store_uv = True
        if not raw_texcoords:
            warn(f"{src_basename}: --keep-uv, but the file has no UV")
    else:
        store_uv = False

    if normals_mode == "drop":
        store_normals = False
    elif normals_mode == "keep":
        store_normals = True
    elif store_normals and normals_redundant(parsed_triangles, raw_vertices,
                                             raw_normals, center_y):
        store_normals = False
        notes.append("normals dropped: equal to the face normals")

    props, consumed = ({}, set()) if no_tiles else detect_instances(
        parsed_triangles, raw_vertices, materials, clean_stem)

    if tjunctions:
        welded, added = split_tjunctions(parsed_triangles, raw_vertices, raw_texcoords, raw_normals, consumed)
        for level in lod_manual:
            split_tjunctions(level, raw_vertices, raw_texcoords, raw_normals)
        if welded:
            notes.append(f"{welded} T-junctions cut")

    sanitized_name = sanitize_asset_name(clean_stem)
    if not sanitized_name:
        sanitized_name = "Mesh"
    class_name = sanitized_name[0].upper() + sanitized_name[1:]
    var_name = sanitized_name.lower()

    header_path = force_output_path or os.path.join(ROOT, "main", "Models", sanitized_name + ".hpp")

    if props:
        natural, grid, tile_bytes = _convert_tile(
            header_path, class_name, var_name, src_basename, primary_texture,
            parsed_triangles, raw_vertices, raw_normals, raw_texcoords, materials,
            props, consumed, center_y, chunk_size, store_normals, default_color_565,
            pos_snap, store_uv, lod, lod_budget)
        result(obj_path, header_path, ", ".join([f"{len(props)} props, {sum(1 + len(p['members']) for p in props)} placements",
                                                 kb(tile_bytes)] + notes))
        return True

    mesh = build_chunked_mesh(parsed_triangles, raw_vertices, raw_normals, raw_texcoords,
                              center_y, chunk_size, store_normals, pos_snap=pos_snap,
                              store_uv=store_uv, lod=lod, lod_budget=lod_budget, lod_manual=lod_manual,
                              quads=quads, texture_of=(lambda m: materials[m].get('texture') if m in materials else None) if split_textures else None)
    used = []
    for m in mesh['face_materials']:
        t = materials[m].get('texture') if m in materials else None
        if t and t not in used:
            used.append(t)
    textures = used if len(used) > 1 else None
    tex_index = {t: k + 1 for k, t in enumerate(used)} if textures else None
    sub_meshes = build_submesh_ranges(mesh['face_materials'], materials, default_color_565, tex_index)

    bcx, bcy, bcz, br = min_enclosing_ball(*_grid_positions(mesh), iterations=128)

    total_bytes, verts_count, faces_count, chunks_count, sub_count = write_header(
        header_path, class_name, var_name, mesh, sub_meshes,
        bcx, bcy, bcz, br, src_basename, primary_texture, textures)

    lod_note = [f"{len(mesh['lods'])} detail nodes"] if mesh['lods'] else []
    result(obj_path, header_path, ", ".join([f"{mesh['base_faces']} tris", f"{chunks_count} chunks"] + lod_note +
                                            [kb(total_bytes)] + notes))
    if primary_texture:
        hint = texture_hint(primary_texture)
        if not hint['class']:
            warn(f"{src_basename}: texture '{primary_texture}' gives an empty C++ name, rename the image")
        elif hint['class'] == class_name:
            warn(f"{src_basename}: texture class {hint['class']} clashes with the mesh class, rename the image")
        elif hint['was_sanitized']:
            warn(f"{src_basename}: texture '{primary_texture}' is not a C++ identifier, its class is {hint['class']}")
    return True


def main():
    parser = Parser(__file__, "OBJ model with its MTL -> mesh header.")
    parser.add_argument("pairs", nargs="*", metavar="input [output]", help="default output: main/Models/<Name>.hpp; several pairs are allowed")
    parser.add_argument("--lod", action="store_true", help="add levels of detail")
    parser.add_argument("--lod-leaf", type=int, default=LEAF_FACES, metavar="N", help=f"triangles per finest detail cluster ({LEAF_FACES})")
    parser.add_argument("--lod-budget", type=float, default=100.0, metavar="PERCENT", help="most triangles the detail levels may add (100)")
    parser.add_argument("--chunk-size", type=int, default=0, metavar="N", help=f"triangles per chunk, up to {MAX_CHUNK_SIZE} (by mesh size)")
    parser.add_argument("--center-y", action="store_true", help="centre the model vertically")
    parser.add_argument("--default-color", type=str, default="128,128,128", metavar="R,G,B", help="colour of materials without one (128,128,128)")
    parser.add_argument("--pos-snap", type=int, default=POS_SUB_GRID, metavar="N", help=f"largest position snap, power of 2 ({POS_SUB_GRID})")
    parser.add_argument("--no-normals", action="store_true", help="do not store corner normals (static, lightmapped)")
    parser.add_argument("--keep-normals", action="store_true", help="store corner normals even if redundant")
    parser.add_argument("--keep-uv", action="store_true", help="store UV even without a texture")
    parser.add_argument("--no-uv", action="store_true", help="do not store UV")
    parser.add_argument("--no-tiles", action="store_true", help="keep repeated parts in the mesh")
    parser.add_argument("--keep-tjunctions", action="store_true", help="do not cut triangles at T-junctions")
    parser.add_argument("--split-textures", action="store_true", help="never mix textures in a chunk (models with many textures)")
    parser.add_argument("--quads", action="store_true", help="pair triangles into quads (unlit textured models draw faster)")
    parser.add_argument("--placements", nargs=2, metavar=("LIST", "OUT"), help="placement list -> table of props")
    args = parser.parse_args()

    if args.placements:
        convert_placements(args.placements[0], args.placements[1])
        return

    if args.keep_uv and args.no_uv:
        fail("--keep-uv and --no-uv are mutually exclusive")
    if args.no_normals and args.keep_normals:
        fail("--no-normals and --keep-normals are mutually exclusive")
    uv_mode = "keep" if args.keep_uv else ("drop" if args.no_uv else "auto")
    normals_mode = "drop" if args.no_normals else ("keep" if args.keep_normals else "auto")

    default_color_565 = parse_color_arg(args.default_color)

    files = args.pairs
    if len(files) % 2 != 0:
        if len(files) == 1:
            files = [files[0], None]
        else:
            parser.error("expected input/output pairs: in1 out1 [in2 out2 ...]")

    pos_snap = args.pos_snap
    if pos_snap < 1 or pos_snap > 128 or (pos_snap & (pos_snap - 1)) != 0:
        fail(f"--pos-snap {pos_snap}: power of 2 in 1..128")

    for i in range(0, len(files), 2):
        convert_obj(files[i], files[i + 1],
                         center_y=args.center_y,
                         chunk_size=args.chunk_size,
                         default_color_565=default_color_565,
                         store_normals=not args.no_normals,
                         pos_snap=pos_snap,
                         uv_mode=uv_mode,
                         normals_mode=normals_mode,
                         no_tiles=args.no_tiles,
                         lod=max(64, args.lod_leaf) if args.lod else 0,
                         lod_budget=max(0.0, args.lod_budget) / 100.0,
                         tjunctions=not args.keep_tjunctions,
                         split_textures=args.split_textures, quads=args.quads)


if __name__ == "__main__":
    main()
