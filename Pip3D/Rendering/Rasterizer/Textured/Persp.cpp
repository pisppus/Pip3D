#include <cmath>
#include <cstddef>
#include <utility>

#include "Math/FastMath.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Rasterizer/Textured/Shared.hpp"

namespace pip3D
{
    namespace Rasterizer
    {
        namespace detail
        {
            namespace
            {
                PIP3D_FORCE_INLINE int chunkLen(float curv) noexcept
                {
                    return curv * 512.0f * 512.0f <= kChunkTol   ? 512
                           : curv * 128.0f * 128.0f <= kChunkTol ? 128
                           : curv * 64.0f * 64.0f <= kChunkTol   ? 64
                           : curv * 32.0f * 32.0f <= kChunkTol   ? 32
                           : curv * 16.0f * 16.0f <= kChunkTol   ? 16
                                                                 : 8;
                }

                constexpr float kInvN[9] = {1.0f, 1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 0.2f, 1.0f / 6.0f, 1.0f / 7.0f, 0.125f};
                constexpr int kRun = 64;
                constexpr float kOneLevelSize = 96.0f;

                PIP3D_FORCE_INLINE float texelStep(const PerspPlanes &pp, float w, float u, float v) noexcept
                {
                    const float sx = maxf(absf(pp.ugx - u * pp.zgx), absf(pp.vgx - v * pp.zgx));
                    const float sy = maxf(absf(pp.ugy - u * pp.zgy), absf(pp.vgy - v * pp.zgy));
                    return maxf(sx, sy) * w;
                }

                PIP3D_FORCE_INLINE float stepAt(const PerspPlanes &pp, float zB, float uB, float vB, int x) noexcept
                {
                    const float fx = static_cast<float>(x);
                    const float w = fastReciprocal(zB + pp.zgx * fx);
                    return texelStep(pp, w, (uB + pp.ugx * fx) * w, (vB + pp.vgx * fx) * w);
                }

#if !PIP3D_SIMD
                void perspRef(Simd::PerspJob &j, bool cut, bool tile) noexcept
                {
                    float wrow = j.wrow, urow = j.urow, vrow = j.vrow;
                    for (;;)
                    {
                        const int first = (j.xl >> 16) > 0 ? (j.xl >> 16) : 0, last = (j.xr >> 16) < j.lastX ? (j.xr >> 16) : j.lastX;
                        const int xs = first > j.minX ? first : j.minX, xe = last < j.maxX ? last : j.maxX;
                        for (int g = xs >> 3; xs <= xe && g <= xe >> 3; ++g)
                        {
                            const int a = g * 8 > first ? g * 8 : first, b = g * 8 + 8 < last + 1 ? g * 8 + 8 : last + 1;
                            const float inv = j.inv[b - a];
                            const float wa = fastReciprocal(wrow + j.wgx * static_cast<float>(a)), wb = fastReciprocal(wrow + j.wgx * static_cast<float>(b));
                            const float ua = (urow + j.ugx * static_cast<float>(a)) * wa, ub = (urow + j.ugx * static_cast<float>(b)) * wb;
                            const float va = (vrow + j.vgx * static_cast<float>(a)) * wa, vb = (vrow + j.vgx * static_cast<float>(b)) * wb;
                            const int32_t du = static_cast<int32_t>((ub - ua) * inv * 256.0f), dv = static_cast<int32_t>((vb - va) * inv * 256.0f);
                            const int off = a - g * 8;
                            const int32_t u0 = static_cast<int32_t>(ua * 64.0f) - ((du * off) >> 2), v0 = static_cast<int32_t>(va * 64.0f) - ((dv * off) >> 2);
                            uint16_t *zb = reinterpret_cast<uint16_t *>(j.zp) + g * 8, *fb = reinterpret_cast<uint16_t *>(j.zp + j.delta) + g * 8;
                            for (int i = 0; i < 8; ++i)
                            {
                                const int x = g * 8 + i;
                                if (x < xs || x > xe)
                                    continue;
                                const uint16_t d = static_cast<uint16_t>((j.zrow + j.dz * x) >> 14);
                                if (d <= (zb[i] & 0x7FFFu))
                                    continue;
                                const int32_t u = (u0 + ((du * i) >> 2)) & j.umask, v = (v0 + ((dv * i) >> 2)) & j.vmask;
                                const uint16_t t = j.tex[tile ? tiledTexel(static_cast<uint32_t>(u >> 6), static_cast<uint32_t>(v >> 6), static_cast<uint32_t>(j.su)) : static_cast<uint32_t>(((v >> 6) << j.su) | (u >> 6))];
                                if (cut && t == kHole)
                                    continue;
                                zb[i] = d;
                                fb[i] = t;
                            }
                        }
                        j.xl += j.dxl;
                        j.xr += j.dxr;
                        j.zp += j.rowBytes;
                        j.zrow += j.dzy;
                        wrow += j.wgy;
                        urow += j.ugy;
                        vrow += j.vgy;
                        if (--j.rows)
                            continue;
                        if (!j.rows2)
                            return;
                        j.rows = j.rows2;
                        j.rows2 = 0;
                        j.xl = j.xl2;
                        j.xr = j.xr2;
                        j.dxl = j.dxl2;
                        j.dxr = j.dxr2;
                    }
                }
#endif

                PIP3D_FORCE_INLINE void runPersp(Simd::PerspJob &j, bool cut, bool tile) noexcept
                {
#if PIP3D_SIMD
                    Simd::persp(j, cut, tile);
#else
                    perspRef(j, cut, tile);
#endif
                }
            }

            PIP3D_IRAM_TEX __attribute__((optimize("no-unroll-loops"))) void TexCore::perspWhite(const TexBrush &c, const SpanList &s, const PerspPlanes &pp, float least, float most, float size) noexcept
            {
                TexState &st = *c.st_;
                Simd::PerspJob &j = st.persp;
                if (st.perspOwner != c.serial_)
                {
                    st.perspOwner = c.serial_;
                    for (int i = 0; i < 8; ++i)
                    {
                        j.ks[i] = static_cast<int16_t>(i * 4096);
                        j.hole[i] = kHole;
                    }
                    j.eight = 8.0f;
                    j.eighth = 0.125f;
                    j.masks = &Simd::edgeMasks;
                    j.inv = kInvN;
                    j.minX = c.surf_.minX;
                    j.maxX = c.surf_.width - 1;
                    j.lastX = c.surf_.stride - 1;
                    j.rowBytes = c.surf_.stride * 2;
                    j.delta = reinterpret_cast<intptr_t>(c.surf_.frame) - reinterpret_cast<intptr_t>(c.surf_.zb);
#if PIP3D_SIMD
                    bindJob(c);
                    j.kc = c.tiled_ ? static_cast<const void *>(&st.tc) : &st.kc;
#endif
                }
                const int32_t dz = s.dz;
                j.ramp0[0] = 0;
                j.ramp0[1] = dz;
                j.ramp0[2] = dz * 2;
                j.ramp0[3] = dz * 3;
                j.ramp1[0] = dz * 4;
                j.ramp1[1] = dz * 5;
                j.ramp1[2] = dz * 6;
                j.ramp1[3] = dz * 7;
                j.dz = dz;
                j.dz8 = dz * 8;
                j.wgx = pp.zgx;

                const auto setLevel = [&](int level) {
                    const uint32_t su = c.lvlSu_[level], sv = c.lvlSv_[level];
                    const float k = fastPow2(-level);
                    j.ugx = pp.ugx * k;
                    j.vgx = pp.vgx * k;
                    j.tex = c.lvlData_[level];
                    j.su = static_cast<int32_t>(su);
                    j.umask = (64 << su) - 1;
                    j.vmask = (64 << sv) - 1;
#if PIP3D_SIMD
                    c.tiled_ ? tileSize(st.tc, su, sv) : kconstSize(st.kc, su, sv);
#endif
                    return k;
                };
                const float frx = static_cast<float>(pp.rx);
                const int high = mipLevel(most, c.maxLevel_), low = mipLevel(least, c.maxLevel_);
                if (high == low || (high - low == 1 && size < kOneLevelSize))
                {
                    const int level = high == low ? high : mipLevel((most + least) * 0.5f, c.maxLevel_);
                    const float k = setLevel(level);
                    const float dyr = static_cast<float>(s.row0 - pp.ry);
                    j.wrow = pp.zr + pp.zgy * dyr - pp.zgx * frx;
                    j.urow = (pp.ur + pp.ugy * dyr - pp.ugx * frx) * k;
                    j.vrow = (pp.vr + pp.vgy * dyr - pp.vgx * frx) * k;
                    j.wgy = pp.zgy;
                    j.ugy = pp.ugy * k;
                    j.vgy = pp.vgy * k;
                    j.zrow = s.zrow;
                    j.dzy = s.dzy;
                    j.zp = s.zp;
                    int row = 0;
                    for (int i = 0; i < s.count; i += 2)
                    {
                        const SpanSegment &a = s.seg[i];
                        j.xl = a.xl;
                        j.xr = a.xr;
                        j.dxl = a.dxl;
                        j.dxr = a.dxr;
                        j.rows = a.rows;
                        j.rows2 = 0;
                        if (i + 1 < s.count)
                        {
                            const SpanSegment &b = s.seg[i + 1];
                            j.xl2 = b.xl;
                            j.xr2 = b.xr;
                            j.dxl2 = b.dxl;
                            j.dxr2 = b.dxr;
                            j.rows2 = b.rows;
                        }
                        if (i)
                        {
                            const float down = static_cast<float>(row);
                            j.wrow += pp.zgy * down;
                            j.urow += j.ugy * down;
                            j.vrow += j.vgy * down;
                        }
                        row = a.rows + j.rows2;
                        runPersp(j, c.cut_, c.tiled_);
                    }
                    return;
                }

                j.dxl = j.dxr = 0;
                j.dzy = 0;
                j.rows2 = 0;
                j.wgy = j.ugy = j.vgy = 0.0f;
                const int32_t minX = c.surf_.minX, maxX = c.surf_.width - 1;
                int32_t zrowY = s.zrow;
                intptr_t zp = s.zp;
                int y = s.row0, bound = -1;
                float k = 1.0f;
                for (int i = 0; i < s.count; ++i)
                {
                    int32_t xl = s.seg[i].xl, xr = s.seg[i].xr;
                    for (int n = s.seg[i].rows; n > 0; --n, zp += j.rowBytes, ++y, xl += s.seg[i].dxl, xr += s.seg[i].dxr, zrowY += s.dzy)
                    {
                        const int first = (xl >> 16) > 0 ? (xl >> 16) : 0;
                        const int last = (xr >> 16) < j.lastX ? (xr >> 16) : j.lastX;
                        const int xs = first > minX ? first : static_cast<int>(minX);
                        const int xe = last < maxX ? last : static_cast<int>(maxX);
                        if (xs > xe)
                            continue;
                        const float dyr = static_cast<float>(y - pp.ry);
                        const float zB = pp.zr + pp.zgy * dyr - pp.zgx * frx;
                        const float uB = pp.ur + pp.ugy * dyr - pp.ugx * frx;
                        const float vB = pp.vr + pp.vgy * dyr - pp.vgx * frx;
                        int from = xs;
                        int cell = xs & ~(kRun - 1);
                        float here = stepAt(pp, zB, uB, vB, cell > first ? cell : first);
                        int level = mipLevel(here, c.maxLevel_);
                        while (from <= xe)
                        {
                            int to = cell + kRun, nextLevel = level;
                            float there = here;
                            while (to <= xe)
                            {
                                there = stepAt(pp, zB, uB, vB, to);
                                nextLevel = mipLevel(there, c.maxLevel_);
                                if (nextLevel != level)
                                    break;
                                to += kRun;
                            }
                            if (level != bound)
                            {
                                bound = level;
                                k = setLevel(level);
                            }
                            const int end = to <= xe ? to - 1 : xe;
                            j.wrow = zB;
                            j.urow = uB * k;
                            j.vrow = vB * k;
                            j.zrow = zrowY;
                            j.zp = zp;
                            j.xl = first << 16;
                            j.xr = last << 16;
                            j.minX = from;
                            j.maxX = end;
                            j.rows = 1;
                            runPersp(j, c.cut_, c.tiled_);
                            from = end + 1;
                            cell = to;
                            level = nextLevel;
                            here = there;
                        }
                    }
                }
                j.minX = minX;
                j.maxX = maxX;
            }

            namespace
            {
                struct Side
                {
                    int32_t x, dx;
                    int end;
                };

                PIP3D_FORCE_INLINE bool walkSide(const TexVertex *v, int &at, int way, int bottom, int row, int32_t bias, float top, Side &s) noexcept
                {
                    while (at != bottom)
                    {
                        const TexVertex &a = v[at], &b = v[(at + way) & 3];
                        const int end = fastCeil(b.y - top - 0.5f);
                        at = (at + way) & 3;
                        if (end <= row)
                            continue;
                        const float slope = (b.x - a.x) * fastReciprocal(b.y - a.y);
                        s.x = toQ16(a.x + slope * (static_cast<float>(row) + 0.5f - (a.y - top))) + bias;
                        s.dx = toQ16(slope);
                        s.end = end;
                        return true;
                    }
                    return false;
                }
            }

            PIP3D_IRAM_TEX __attribute__((optimize("no-unroll-loops"))) bool TexCore::quad(const TexBrush &c, const TexVertex *v, const ZMap &zm) noexcept
            {
                int t = 0, b = 0;
                float x0 = v[0].x, x1 = v[0].x, low = v[0].z;
                for (int i = 1; i < 4; ++i)
                {
                    t = v[i].y < v[t].y ? i : t;
                    b = v[i].y > v[b].y ? i : b;
                    x0 = minf(x0, v[i].x);
                    x1 = maxf(x1, v[i].x);
                    low = minf(low, v[i].z);
                }
                const float size = maxf(x1 - x0, v[b].y - v[t].y);
                if (size < kFastPerspSize || size > kWideLimit || low < 1e-3f)
                    return false;
                const float d1 = (v[0].x - v[2].x) * (v[1].y - v[2].y) - (v[0].y - v[2].y) * (v[1].x - v[2].x);
                const float d2 = (v[0].x - v[3].x) * (v[2].y - v[3].y) - (v[0].y - v[3].y) * (v[2].x - v[3].x);
                const bool first = absf(d1) >= absf(d2);
                const float det = first ? d1 : d2;
                if (absf(det) < 1e-4f || d1 * d2 < 0.0f)
                    return false;
                const float top = c.bandTop_;
                const int height = c.height_;
                int row = fastCeil(v[t].y - top - 0.5f);
                row = row > 0 ? row : 0;
                int stop = fastCeil(v[b].y - top - 0.5f);
                stop = stop < height ? stop : height;
                if (row >= stop || x1 < static_cast<float>(c.surf_.minX) || x0 >= static_cast<float>(c.surf_.width))
                    return true;

                SpanList s;
                s.count = 0;
                s.row0 = row;
                const int right = det > 0.0f ? 1 : 3;
                int l = t, r = t;
                Side sl, sr;
                if (!walkSide(v, l, right ^ 2, b, row, kEdgeLeftBias, top, sl) || !walkSide(v, r, right, b, row, kEdgeRightBias, top, sr))
                    return true;
                while (row < stop && s.count < 3)
                {
                    int end = sl.end < sr.end ? sl.end : sr.end;
                    end = end < stop ? end : stop;
                    const int n = end - row;
                    s.seg[s.count++] = {sl.x, sr.x, sl.dx, sr.dx, n};
                    row = end;
                    if (row >= stop)
                        break;
                    if (sl.end <= row)
                    {
                        if (!walkSide(v, l, right ^ 2, b, row, kEdgeLeftBias, top, sl))
                            break;
                    }
                    else
                        sl.x += sl.dx * n;
                    if (sr.end <= row)
                    {
                        if (!walkSide(v, r, right, b, row, kEdgeRightBias, top, sr))
                            break;
                    }
                    else
                        sr.x += sr.dx * n;
                }

                const TexVertex &p0 = v[0], &p1 = first ? v[1] : v[2], &p2 = first ? v[2] : v[3];
                const float inv = fastReciprocal(det);
                Planes pl;
                pl.a = (p1.y - p2.y) * inv;
                pl.b = (p0.y - p2.y) * inv;
                pl.c = (p0.x - p2.x) * inv;
                pl.d = (p1.x - p2.x) * inv;
                PerspPlanes pp;
                pp.rx = static_cast<int>(p2.x);
                pp.ry = static_cast<int>(p2.y - top);
                pl.ex = static_cast<float>(pp.rx) + 0.5f - p2.x;
                pl.ey = static_cast<float>(pp.ry) + 0.5f - (p2.y - top);
                pp.zr = pl.at(p0.z, p1.z, p2.z, pp.zgx, pp.zgy);
                pp.ur = pl.at(p0.u * p0.z * c.texW_, p1.u * p1.z * c.texW_, p2.u * p2.z * c.texW_, pp.ugx, pp.ugy);
                pp.vr = pl.at(p0.v * p0.z * c.texH_, p1.v * p1.z * c.texH_, p2.v * p2.z * c.texH_, pp.vgx, pp.vgy);
                s.dz = static_cast<int32_t>(pp.zgx * zm.gain);
                s.dzy = static_cast<int32_t>(pp.zgy * zm.gain);
                s.zrow = static_cast<int32_t>(pp.zr * zm.gain + zm.bias) + s.dzy * (s.row0 - pp.ry) - s.dz * pp.rx;
                s.zp = reinterpret_cast<intptr_t>(c.surf_.zb) + static_cast<intptr_t>(s.row0) * c.surf_.stride * 2;
                float least = 1e9f, most = 0.0f;
                for (int i = 0; i < 4; ++i)
                {
                    const float step = texelStep(pp, fastReciprocal(v[i].z), v[i].u * c.texW_, v[i].v * c.texH_);
                    least = minf(least, step);
                    most = maxf(most, step);
                }
                perspWhite(c, s, pp, least, most, x1 - x0);
                return true;
            }

            void TexCore::persp(const TexBrush &c, const TriJob &g, const PerspPlanes &pp, int fogLevel) noexcept
            {
                const TexLight &light = pp.light;
                const LmPersp *lm = light.mode == kLightmap ? pp.lm : nullptr;
                const bool lit = light.mode == kGouraud;
                const bool fogOn = fogLevel != 0;
#if PIP3D_SIMD
                const bool useSimd = c.simd_ && !c.tiled_ && (!lit || lightFitsLanes(g.lx)) && c.su_ >= 1 &&
                                     (c.su_ + c.sv_) <= 16;
                int jobSu = -1, jobSv = -1;
                TexState &st = *c.st_;
                Job &job = st.job;
                if (useSimd)
                {
                    bindJob(c);
                    jobDepth(job, g.dz);
                    jobShade(job, light);
                    job.fogOn = fogOn;
                    if (lit)
                    {
                        const int32_t zero[3] = {0, 0, 0};
                        jobLight(st.lightJob, zero, g.lx, zero);
                    }
                    if (lm)
                        jobLightmap(st.lmJob, *lm->src, 0, 0, 0, 0, 0, 0);
                    job.dzdy = 0;
                    job.duy = job.dvy = 0;
                    job.dxl = job.dxr = 0;
                    job.zEnd2 = 0;
                }
#else
                constexpr bool useSimd = false;
#endif
                const SpanFn fn = pickSpan(light.mode, fogLevel == 0 ? kFogOff : (fogLevel < 0 ? kFogPerPixel : kFogStipple), c.cut_);
                Run pa;
                pa.dz = g.dz;
                pa.wr = light.wr;
                pa.wg = light.wg;
                pa.wb = light.wb;
                pa.dlr = g.lx[0];
                pa.dlg = g.lx[1];
                pa.dlb = g.lx[2];
                pa.fog = c.surf_.fog;
                pa.fogLevel = static_cast<uint32_t>(fogLevel);
                pa.lm = lm ? lm->src : nullptr;

                const int32_t maxX = g.maxX;
                const int32_t minX = g.minX;
                const int surfaceMax = static_cast<int>(g.rowBytes >> 1) - 1;
                const float frx = static_cast<float>(pp.rx);
                const float zr = pp.zr, zgx = pp.zgx, zgy = pp.zgy;
                const float ur = pp.ur, ugx = pp.ugx, ugy = pp.ugy;
                const float vr = pp.vr, vgx = pp.vgx, vgy = pp.vgy;
                const float mgx = lm ? lm->mgx : 0.0f, ngx = lm ? lm->ngx : 0.0f;
                int32_t zrowY = g.zrow;
                int32_t xl = g.xl, xr = g.xr, dxl = g.dxl, dxr = g.dxr;
                intptr_t zEnd = g.zEnd;
                intptr_t zp = g.zp;
                const intptr_t rowBytes = g.rowBytes;
                int y = g.row0;
                for (;;)
                {
                    for (; zp != zEnd; zp += rowBytes, ++y)
                    {
                        const int first = (xl >> 16) > 0 ? (xl >> 16) : 0;
                        const int last = (xr >> 16) < surfaceMax ? (xr >> 16) : surfaceMax;
                        const int xs = first > minX ? first : minX;
                        const int xe = last < maxX ? last : maxX;
                        xl += dxl;
                        xr += dxr;
                        const int32_t zrowHere = zrowY;
                        zrowY += g.dzy;
                        if (xs > xe)
                            continue;

                        const float dyr = static_cast<float>(y - pp.ry);
                        const float zB = zr + zgy * dyr - zgx * frx;
                        const float uB = ur + ugy * dyr - ugx * frx;
                        const float vB = vr + vgy * dyr - vgx * frx;
                        float muB = 0.0f, mvB = 0.0f;
                        if (lm)
                        {
                            muB = lm->mr + lm->mgy * dyr - lm->mgx * frx;
                            mvB = lm->nr + lm->ngy * dyr - lm->ngx * frx;
                        }
                        int32_t lB[3] = {0, 0, 0};
                        if (lit)
                            for (int i = 0; i < 3; ++i)
                                lB[i] = pp.lRef[i] + g.ly[i] * (y - pp.ry) - g.lx[i] * pp.rx;
#if PIP3D_SIMD
                        if (useSimd && lit)
                            for (int i = 0; i < 3; ++i)
                                st.lightJob.lrow[i] = lB[i];
#endif

                        int cs = first;
                        float fx = static_cast<float>(cs);
                        float w0 = fastReciprocal(zB + zgx * fx);
                        float u0 = (uB + ugx * fx) * w0;
                        float v0 = (vB + vgx * fx) * w0;
                        float mu0 = 0.0f, mv0 = 0.0f;
                        if (lm)
                        {
                            mu0 = (muB + lm->mgx * fx) * w0;
                            mv0 = (mvB + lm->ngx * fx) * w0;
                        }
                        int len = chunkLen((absf(ugx - u0 * zgx) + absf(vgx - v0 * zgx) + absf(mgx - mu0 * zgx) +
                                            absf(ngx - mv0 * zgx)) *
                                           absf(zgx) * w0 * w0);
                        while (cs <= xe)
                        {
                            int next = len == 8 ? (cs & ~7) + 8 : (cs + len) & ~7;
                            if (lm)
                            {
                                if (next - cs < 8)
                                    next += 8;
                                if (last + 1 - next < 8)
                                    next = last + 1;
                            }
                            if (next > last + 1)
                                next = last + 1;
                            const int ce = next - 1;
                            const int n = next - cs;
                            const float fn1 = static_cast<float>(next);
                            const float w1 = fastReciprocal(zB + zgx * fn1);
                            const float u1 = (uB + ugx * fn1) * w1;
                            const float v1 = (vB + vgx * fn1) * w1;
                            const float inv = fastReciprocal(static_cast<float>(n));
                            const float du = (u1 - u0) * inv;
                            const float dv = (v1 - v0) * inv;
                            float mu1 = 0.0f, mv1 = 0.0f;
                            int32_t ldu = 0, ldv = 0, lu0 = 0, lv0 = 0;
                            if (lm)
                            {
                                mu1 = (muB + lm->mgx * fn1) * w1;
                                mv1 = (mvB + lm->ngx * fn1) * w1;
                                ldu = static_cast<int32_t>((mu1 - mu0) * inv * 65536.0f);
                                ldv = static_cast<int32_t>((mv1 - mv0) * inv * 65536.0f);
                                lu0 = static_cast<int32_t>(mu0 * 65536.0f);
                                lv0 = static_cast<int32_t>(mv0 * 65536.0f);
                            }

                            if (next <= xs)
                            {
                                cs = next;
                                w0 = w1;
                                u0 = u1;
                                v0 = v1;
                                mu0 = mu1;
                                mv0 = mv1;
                                len = chunkLen((absf(du) + absf(dv) + (absf(ldu) + absf(ldv)) * (1.0f / 65536.0f)) *
                                               absf(zgx) * w1);
                                continue;
                            }

                            int lvl = 0;
                            if (c.maxLevel_)
                            {
                                const float dudy = (ugy - u0 * zgy) * w0;
                                const float dvdy = (vgy - v0 * zgy) * w0;
                                lvl = mipLevel(maxf(maxf(absf(du), absf(dv)), maxf(absf(dudy), absf(dvdy))),
                                               c.maxLevel_);
                            }
                            const float scale = kLevelScale[lvl];
                            const int32_t du32 = static_cast<int32_t>(du * scale);
                            const int32_t dv32 = static_cast<int32_t>(dv * scale);
                            const int32_t u32 = static_cast<int32_t>(u0 * scale);
                            const int32_t v32 = static_cast<int32_t>(v0 * scale);
                            const uint16_t *data = c.lvlData_[lvl];
                            const uint32_t su = c.lvlSu_[lvl], sv = c.lvlSv_[lvl];

                            const int32_t adu = du32 < 0 ? -du32 : du32, adv = dv32 < 0 ? -dv32 : dv32;
                            bool done = false;
#if PIP3D_SIMD
                            if (useSimd && su >= 1 && (n >= kSimdMinChunk || lm) && (adu > adv ? adu : adv) < (30 << 16))
                            {
                                if (static_cast<int>(su) != jobSu || static_cast<int>(sv) != jobSv)
                                {
                                    jobTexture(job, st.kc, data, su, sv);
                                    jobSu = static_cast<int>(su);
                                    jobSv = static_cast<int>(sv);
                                }
                                else
                                    job.tex = reinterpret_cast<uintptr_t>(data);
                                jobStep(job, du32, dv32);
                                if (lm)
                                {
                                    lmStep(st.lmJob, ldu, ldv);
                                    st.lmJob.urow = lu0 - ldu * cs;
                                    st.lmJob.vrow = lv0 - ldv * cs;
                                }
                                job.zp = zp;
                                job.zEnd = zp + rowBytes;
                                job.xl = cs << 16;
                                job.xr = ce << 16;
                                job.zrow = zrowHere;
                                jobFogRow(job, y);
                                job.urow = u32 - du32 * cs;
                                job.vrow = v32 - dv32 * cs;
                                Simd::texRows(&job, c.cut_);
                                done = true;
                            }
#endif
                            if (!done)
                            {
                                const int lo = cs > xs ? cs : xs;
                                const int skip = lo - cs;
                                pa.fb = reinterpret_cast<uint16_t *>(zp + g.delta) + lo;
                                pa.zb = reinterpret_cast<uint16_t *>(zp) + lo;
                                pa.x = static_cast<uint32_t>(lo);
                                pa.y = static_cast<uint32_t>(y);
                                pa.n = (ce < xe ? ce : xe) - lo + 1;
                                pa.z = zrowHere + g.dz * lo;
                                pa.u = u32 + du32 * skip;
                                const uint32_t vs = su + sv > 16 ? 16 - sv : su;
                                pa.v = static_cast<int32_t>(static_cast<uint32_t>(v32 + dv32 * skip) << vs);
                                pa.du = du32;
                                pa.dv = static_cast<int32_t>(static_cast<uint32_t>(dv32) << vs);
                                pa.data = data;
                                pa.mu = (1u << su) - 1u;
                                pa.mvs = ((1u << sv) - 1u) << vs;
                                pa.sx = su - vs;
                                pa.tile = c.tiled_ ? 16u | su : 0u;
                                pa.lr = lB[0] + g.lx[0] * lo;
                                pa.lg = lB[1] + g.lx[1] * lo;
                                pa.lb = lB[2] + g.lx[2] * lo;
                                pa.lu = lu0 + ldu * skip;
                                pa.lv = lv0 + ldv * skip;
                                pa.dlu = ldu;
                                pa.dlv = ldv;
                                fn(pa);
                            }

                            cs = next;
                            w0 = w1;
                            u0 = u1;
                            v0 = v1;
                            mu0 = mu1;
                            mv0 = mv1;
                            len = chunkLen((absf(du) + absf(dv) + (absf(ldu) + absf(ldv)) * (1.0f / 65536.0f)) *
                                           absf(zgx) * w1);
                        }
                    }
                    if (zEnd == g.zEnd2 || g.zEnd2 == 0)
                        break;
                    zEnd = g.zEnd2;
                    xl = g.xl2;
                    xr = g.xr2;
                    dxl = g.dxl2;
                    dxr = g.dxr2;
                }
            }
        }
    }
}
