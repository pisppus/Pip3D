#include <cmath>
#include <cstring>

#include "Math/Dither.hpp"
#include "Math/Color.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Simd/Common/Blob.hpp"
#include "Rendering/Lighting/Shadow/Shared.hpp"

namespace pip3D::detail::shadows
{
    namespace
    {
        struct RowK
        {
            float u, v, s;
        };

        PIP3D_FORCE_INLINE RowK rowOf(const Caster &c, const Frame &f, int y)
        {
            const float Y = static_cast<float>(y) + 0.5f - f.cy;
            return {c.uc + c.uy * Y, c.vc + c.vy * Y, c.sc + c.sy * Y};
        }

        struct CovTable
        {
            uint8_t v[65];
            constexpr CovTable() : v{}
            {
                for (int i = 0; i <= 64; ++i)
                {
                    const float x = static_cast<float>(i) / 64.0f;
                    v[i] = static_cast<uint8_t>(x * x * (3.0f - 2.0f * x) * 255.0f + 0.5f);
                }
            }
        };
        inline constexpr CovTable kCov{};

        PIP3D_FORCE_INLINE int coverage(const Caster &c, float t, float k)
        {
            int idx = static_cast<int>((0.5f - t) * 64.0f);
            idx = idx < 0 ? 0 : (idx > 64 ? 64 : idx);
            const int gq = static_cast<int>((k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k)) * 1024.0f);
            return (((kCov.v[idx] * gq) >> 10) * static_cast<int>(c.str255)) >> 8;
        }

        PIP3D_FORCE_INLINE int level(int v)
        {
            return v + (v >> 7);
        }

        PIP3D_FORCE_INLINE int qi(float v, float lim)
        {
            v = v > lim ? lim : (v < -lim ? -lim : v);
            return static_cast<int>(v);
        }

        bool hullSpan(const Caster &c, float yTop, float yBot, int &xl, int &xr)
        {
            float lo = 1e9f, hi = -1e9f;
            const int n = c.hullCount;
            for (int e = 0; e < n; ++e)
            {
                const int e2 = e + 1 == n ? 0 : e + 1;
                const float x1 = c.hx[e], y1 = c.hy[e], x2 = c.hx[e2], y2 = c.hy[e2];
                const float ymin = std::min(y1, y2), ymax = std::max(y1, y2);
                if (ymax < yTop || ymin > yBot)
                    continue;
                const float dy = y2 - y1;
                if (dy > -1e-6f && dy < 1e-6f)
                {
                    lo = std::min(lo, std::min(x1, x2));
                    hi = std::max(hi, std::max(x1, x2));
                    continue;
                }
                const float slope = (x2 - x1) * fastReciprocal(dy);
                const float ya = std::max(ymin, yTop), yb = std::min(ymax, yBot);
                const float xa = x1 + (ya - y1) * slope, xb = x1 + (yb - y1) * slope;
                lo = std::min(lo, std::min(xa, xb));
                hi = std::max(hi, std::max(xa, xb));
            }
            if (lo > hi)
                return false;
            xl = std::max(0, static_cast<int>(lo) - 1);
            xr = std::min(kWidth - 1, fastCeil(hi) + 1);
            return xl <= xr;
        }

        PIP3D_NOINLINE bool coarseRange(const Caster &c, const Piece &p, int level, const Frame &f, const uint16_t *z, int y,
                                        int &xl, int &xr)
        {
            const int stride = 1 << level;
            const RowK r = rowOf(c, f, y);
            const float umin = p.umin - c.margin, umax = p.umax + c.margin;
            const float vmin = p.vmin - c.margin, vmax = p.vmax + c.margin;
            int first = -1, last = -1;
            for (int step = xl & ~(stride - 1); step < xr + stride; step += stride)
            {
                const int x = step < xr ? step : xr;
                const uint32_t d = zCellUnits(z[x]);
                if (!d)
                    continue;
                const float q = fastReciprocal(static_cast<float>(d));
                const float X = static_cast<float>(x) + f.xo;
                const float pu = c.u0 + q * (r.u + c.ux * X);
                const float pv = c.v0 + q * (r.v + c.vx * X);
                if (pu >= umin && pu <= umax && pv >= vmin && pv <= vmax)
                {
                    if (first < 0)
                        first = x;
                    last = x;
                }
            }
            if (first < 0)
                return false;
            xl = std::max(xl, first - stride);
            xr = std::min(xr, last + stride);
            return true;
        }

        constexpr int kStripes = 4;
        constexpr int kStripe = ((kWidth + kStripes - 1) / kStripes + kCell - 1) & ~(kCell - 1);

        struct Limits
        {
            uint16_t v[kStripe / kCell + 1];
            constexpr Limits() : v{}
            {
                for (uint16_t &x : v)
                    x = kZDepthMask;
            }
        };
        inline constexpr Limits kLimits{};

        PIP3D_NOINLINE void blendRows(const Pass &ps, const Frame &f, int ra, int nFill, int xa, int xb, int colLo,
                                      uint32_t rows, uint16_t (*acc)[kStripe])
        {
            const int n = xb - xa;
            for (int j = 0; j < nFill; ++j)
            {
                if (!(rows & (1u << j)))
                    continue;
                uint16_t *line = &acc[j][xa - colLo];
                const uint16_t *zr = ps.depth + (ra + j) * kWidth + xa;
                if (f.fog)
                    for (int i = 0; i < n; ++i)
                        if (line[i])
                        {
                            const uint32_t d = zCellUnits(zr[i]);
                            line[i] = static_cast<uint16_t>(
                                (line[i] * (256u - Rasterizer::detail::g_fogState.level8[Rasterizer::detail::fogIndex(d | 1u)])) >> 8);
                        }
                uint16_t *row = ps.band + (ra + j) * kWidth + xa;
                const uint16_t *dv = ditherRow8(ps.bandTop + ra + j);
#if PIP3D_SIMD
                Simd::blendBlob(row, line, zr, static_cast<uint32_t>(n >> 3), kLimits.v, f.col, dv);
#else
                for (int i = 0; i < n; ++i)
                {
                    const uint32_t l = line[i];
                    if (!l || (zr[i] & kZDepthMask) >= kZDepthMask)
                        continue;
                    const uint32_t px = row[i], k = 256 - l, t = dv[(xa + i) & 7];
                    const uint32_t r = ((px >> 11) * k + f.col[2] * l + t) >> 8;
                    const uint32_t g = (((px >> 5) & 63) * k + f.col[1] * l + t) >> 8;
                    const uint32_t b = ((px & 31) * k + f.col[0] * l + t) >> 8;
                    row[i] = static_cast<uint16_t>((r << 11) | (g << 5) | b);
                }
#endif
                std::memset(line, 0, static_cast<size_t>(n) * sizeof(uint16_t));
            }
        }

        struct Aff
        {
            float a, b, x, y;
        };

        struct Lin
        {
            int a, base, dx, dy;
        };

        PIP3D_FORCE_INLINE bool makeLin(const Aff &p, float dc, float X0, float Y0, float hd, Lin &o)
        {
            if (std::fabs(p.a) * (hd + 1.0f) > 100000.0f)
                return false;
            o.a = qi(p.a * 16384.0f, 2.0e9f);
            o.base = qi((p.a * dc + p.b + p.y * Y0 + p.x * X0) * 16.0f, 1.0e9f);
            o.dx = qi(p.x * 16.0f, 1.0e8f);
            o.dy = qi(p.y * 16.0f, 1.0e8f);
            return true;
        }

        struct CellJob
        {
            const Unit *u;
            const uint16_t *depth;
            int ra, nFill, x0, w, dcI, nk, bandK, fullV;
            float X0, Y0;
            bool ok;
            Aff gate;
            Lin lg, lk, lin[kLightEdges];
            Aff af[kLightEdges];
            int kept[kLightEdges];
            float s0e[kLightEdges];
        };

        PIP3D_NOINLINE PIP3D_IRAM_LIT uint32_t pixelStage(const CellJob &job, uint16_t *acc)
        {
            const Caster &c = *job.u->c;
            const uint16_t *depth = job.depth;
            const int ra = job.ra, nFill = job.nFill, x0 = job.x0, w = job.w, dcI = job.dcI, nk = job.nk;
            const int bandK = job.bandK, fullV = job.fullV;
            const float X0 = job.X0, Y0 = job.Y0;
            const bool ok = job.ok;
            const Aff &gate = job.gate;
            const Lin &lg = job.lg, &lk = job.lk;
            const Lin *lin = job.lin;
            const Aff *af = job.af;
            const int *kept = job.kept;
            const float *s0e = job.s0e;
            uint32_t bits = 0;
            for (int j = 0; j < nFill; ++j)
            {
                const uint16_t *zr = depth + (ra + j) * kWidth + x0;
                const float Yj = Y0 + static_cast<float>(j);
                const float rowS = c.sc + c.sy * Yj;
                uint16_t *row = acc + j * kStripe;
                int bj[kLightEdges];
                int gj = 0, kj = 0;
                if (ok)
                {
                    for (int s = 0; s < nk; ++s)
                        bj[s] = lin[s].base + lin[s].dy * j;
                    gj = lg.base + lg.dy * j;
                    kj = lk.base + lk.dy * j;
                }
                for (int i = 0; i < w; ++i)
                {
                    const int d = static_cast<int>(zCellUnits(zr[i]));
                    if (!d)
                        continue;
                    const int dd = d - dcI;
                    int Fb = 0, sb = 0;
                    bool kOk = false;
                    if (ok)
                    {
                        if (((lg.a * dd) >> 10) + gj + lg.dx * i < 0)
                            continue;
                        const int bandPix = ((bandK * d) >> 10) + 8;
                        Fb = -0x7FFFFFFF;
                        bool out = false;
                        for (int s = 0; s < nk; ++s)
                        {
                            const int v = ((lin[s].a * dd) >> 10) + bj[s] + lin[s].dx * i;
                            if (v > bandPix)
                            {
                                out = true;
                                break;
                            }
                            if (v > Fb)
                            {
                                Fb = v;
                                sb = s;
                            }
                        }
                        if (out)
                            continue;
                        kOk = ((lk.a * dd) >> 10) + kj + lk.dx * i >= 0;
                        if (Fb < -bandPix && kOk)
                        {
                            if (fullV > row[i])
                            {
                                row[i] = static_cast<uint16_t>(fullV);
                                bits |= 1u << j;
                            }
                            continue;
                        }
                    }

                    const float df = static_cast<float>(d);
                    const float Xi = X0 + static_cast<float>(i);
                    float F = -1e30f;
                    int eb = sb;
                    if (ok)
                        F = af[kept[sb]].a * df + af[kept[sb]].b + (af[kept[sb]].y * Yj + af[kept[sb]].x * Xi);
                    else
                    {
                        if (gate.a * df + gate.b + gate.y * Yj + gate.x * Xi < 0.0f)
                            continue;
                        for (int s = 0; s < nk; ++s)
                        {
                            const Aff &ae = af[kept[s]];
                            const float v = ae.a * df + ae.b + ae.y * Yj + ae.x * Xi;
                            if (v > F)
                            {
                                F = v;
                                eb = s;
                            }
                        }
                    }
                    const float S = s0e[eb] * df + (rowS + c.sx * Xi);
                    float M = c.wc * df + c.wg * (S > 0.0f ? S : 0.0f);
                    M = M > c.aaK ? M : c.aaK;
                    if (F > 0.5f * M)
                        continue;
                    float k = 1.0f;
                    if (!kOk)
                    {
                        const float Kf = (c.sFar - c.s0) * c.invFade * df - (rowS + c.sx * Xi) * c.invFade;
                        if (Kf < df)
                            k = Kf > 0.0f ? Kf * fastReciprocal(df) : 0.0f;
                    }
                    float t = F * fastReciprocal(M);
                    t = t < -8.0f ? -8.0f : t;
                    const int v = level(coverage(c, t, k));
                    if (v > row[i])
                    {
                        row[i] = static_cast<uint16_t>(v);
                        bits |= 1u << j;
                    }
                }
            }
            return bits;
        }

        struct CellDepth
        {
            int dmin, dmax;
            int cmin, cmax;
        };

        PIP3D_FORCE_INLINE CellDepth cellDepth(const uint16_t *depth, int ra, int nFill, int x0, int w)
        {
            uint32_t hi = 0, lo = 0xFFFFFFFFu;
            for (int j = 0; j < nFill; ++j)
            {
                const uint16_t *zr = depth + (ra + j) * kWidth + x0;
                for (int i = 0; i < w; ++i)
                {
                    const uint32_t code = zr[i] & kZDepthMask;
                    hi = code > hi ? code : hi;
                    const uint32_t m = code - 1u;
                    lo = m < lo ? m : lo;
                }
            }
            if (!hi)
                return {0x7FFF, 0, 0, 0};
            return {static_cast<int>(zUnitsOfCode(lo + 1u)), static_cast<int>(zUnitsOfCode(hi)), static_cast<int>(lo + 1u),
                    static_cast<int>(hi)};
        }

        PIP3D_NOINLINE uint32_t castCell(const Unit &u, const Frame &f, const uint16_t *depth, int ra, int nFill, int bandTop,
                                         int x0, const CellDepth &cd, uint16_t *acc)
        {
            const Caster &c = *u.c;
            const int w = std::min(kCell, kWidth - x0);
            const int dmin = cd.dmin, dmax = cd.dmax;

            const int dcI = (dmin + dmax) >> 1;
            const float dc = static_cast<float>(dcI);
            const float hd = static_cast<float>(std::max(dmax - dcI, dcI - dmin));
            const float X0 = static_cast<float>(x0) + f.xo;
            const float Y0 = static_cast<float>(bandTop + ra) + 0.5f - f.cy;
            const float hx = 0.5f * static_cast<float>(w - 1), hy = 0.5f * static_cast<float>(nFill - 1);
            const float Xc = X0 + hx, Yc = Y0 + hy;

            const float *g = c.gate[u.piece];
            const Aff gate = {g[0], g[1], g[2], g[3]};
            const float ia = fastReciprocal(static_cast<float>(dmax));
            const float ib = fastReciprocal(static_cast<float>(dmin));
            const auto span = [&](float A, float b, float x, float y, float &lo, float &hi) {
                const float rc = b + y * Yc + x * Xc, rr = std::fabs(y) * hy + std::fabs(x) * hx;
                const float r0 = rc - rr, r1 = rc + rr;
                lo = A + (r0 < 0.0f ? r0 * ib : r0 * ia);
                hi = A + (r1 > 0.0f ? r1 * ib : r1 * ia);
            };

            float gLo, gHi;
            span(gate.a, gate.b, gate.x, gate.y, gLo, gHi);
            if (gHi < 0.0f)
                return 0;

            const Piece &pc = *u.p;
            {
                float uLo, uHi, vLo, vHi;
                span(c.u0, c.uc, c.ux, c.uy, uLo, uHi);
                span(c.v0, c.vc, c.vx, c.vy, vLo, vHi);
                const float dx = std::max(std::max(uLo - pc.cx, pc.cx - uHi), 0.0f);
                const float dy = std::max(std::max(vLo - pc.cy, pc.cy - vHi), 0.0f);
                const float lim = pc.r + c.margin;
                if (dx * dx + dy * dy > lim * lim)
                    return 0;
            }
            const int n = pc.count;
            CellJob job;
            Aff(&af)[kLightEdges] = job.af;
            float Dlo[kLightEdges], Dhi[kLightEdges];
            float Lmax = -1e30f, Umax = -1e30f;
            for (int k = 0; k < n; ++k)
            {
                const Edge &e = u.e[k];
                af[k] = {e.nx * c.u0 + e.ny * c.v0 - e.c, e.nx * c.uc + e.ny * c.vc, e.nx * c.ux + e.ny * c.vx,
                         e.nx * c.uy + e.ny * c.vy};
                span(af[k].a, af[k].b, af[k].x, af[k].y, Dlo[k], Dhi[k]);
                Lmax = Dlo[k] > Lmax ? Dlo[k] : Lmax;
                Umax = Dhi[k] > Umax ? Dhi[k] : Umax;
            }

            int (&kept)[kLightEdges] = job.kept;
            int &nk = job.nk;
            nk = 0;
            float wHi = c.aaK * ib;
            for (int k = 0; k < n; ++k)
                if (Dhi[k] >= Lmax)
                {
                    kept[nk++] = k;
                    float sLo, sHi;
                    span(c.s0 - u.e[k].s, c.sc, c.sx, c.sy, sLo, sHi);
                    const float w2 = c.wc + c.wg * (sHi > 0.0f ? sHi : 0.0f);
                    wHi = w2 > wHi ? w2 : wHi;
                }
            wHi = wHi > 8.0f ? 8.0f : wHi;

            if (Lmax > 0.5f * wHi)
                return 0;

            const Aff kf = {(c.sFar - c.s0) * c.invFade - 1.0f, -c.sc * c.invFade, -c.sx * c.invFade, -c.sy * c.invFade};
            float kLo, kHi;
            span(kf.a, kf.b, kf.x, kf.y, kLo, kHi);
            const bool fadeFull = kLo >= 0.0f;
            const bool gateFull = gLo >= 0.0f;
            const int fullV = level(static_cast<int>(c.str255));
            if (Umax < -0.5f * wHi && fadeFull && gateFull)
            {
                for (int j = 0; j < nFill; ++j)
                    for (int i = 0; i < w; ++i)
                        if (fullV > acc[j * kStripe + i])
                            acc[j * kStripe + i] = static_cast<uint16_t>(fullV);
                return (1u << nFill) - 1u;
            }

            if (nk > 1)
            {
                const int r3[3] = {0, (nFill - 1) >> 1, nFill - 1};
                const int c3[3] = {0, (w - 1) >> 1, w - 1};
                int dv[3][3];
                bool planar = true;
                for (int r = 0; r < 3; ++r)
                    for (int q = 0; q < 3; ++q)
                    {
                        dv[r][q] = static_cast<int>(zCellUnits(depth[(ra + r3[r]) * kWidth + x0 + c3[q]]));
                        planar = planar && dv[r][q] != 0;
                    }
                const int tol = 2 + (dmin >> 6);
                const auto off = [&](int v, int e) { return v > e + tol || v < e - tol; };
                planar = planar && !off(dv[0][1], (dv[0][0] + dv[0][2]) >> 1) && !off(dv[2][1], (dv[2][0] + dv[2][2]) >> 1) &&
                         !off(dv[1][0], (dv[0][0] + dv[2][0]) >> 1) && !off(dv[1][2], (dv[0][2] + dv[2][2]) >> 1) &&
                         !off(dv[1][1], (dv[0][0] + dv[0][2] + dv[2][0] + dv[2][2]) >> 2);
                if (planar)
                {
                    float amax = 0.0f;
                    for (int s = 0; s < nk; ++s)
                        amax = std::max(amax, std::fabs(af[kept[s]].a));
                    const float margin = 2.0f * amax + c.aaK;
                    bool keep[kLightEdges] = {};
                    for (int r = 0; r < 3; r += 2)
                        for (int q = 0; q < 3; q += 2)
                        {
                            const float df = static_cast<float>(dv[r][q]);
                            const float Xi = X0 + static_cast<float>(c3[q]), Yj = Y0 + static_cast<float>(r3[r]);
                            float Fv[kLightEdges], top = -1e30f;
                            for (int s = 0; s < nk; ++s)
                            {
                                const Aff &ae = af[kept[s]];
                                Fv[s] = ae.a * df + ae.b + ae.y * Yj + ae.x * Xi;
                                top = Fv[s] > top ? Fv[s] : top;
                            }
                            for (int s = 0; s < nk; ++s)
                                keep[s] = keep[s] || Fv[s] >= top - margin;
                        }
                    int m = 0;
                    for (int s = 0; s < nk; ++s)
                        if (keep[s])
                            kept[m++] = kept[s];
                    nk = m;
                }
            }

            for (int a = 1; a < nk; ++a)
            {
                const int kk = kept[a];
                const float key = Dlo[kk] + Dhi[kk];
                int b = a - 1;
                while (b >= 0 && Dlo[kept[b]] + Dhi[kept[b]] < key)
                {
                    kept[b + 1] = kept[b];
                    --b;
                }
                kept[b + 1] = kk;
            }

            Lin(&lin)[kLightEdges] = job.lin;
            Lin &lg = job.lg;
            Lin &lk = job.lk;
            lg = {};
            lk = {};
            for (int s = 0; s < kLightEdges; ++s)
                lin[s] = {};
            bool &ok = job.ok;
            ok = makeLin(gate, dc, X0, Y0, hd, lg) && makeLin(kf, dc, X0, Y0, hd, lk);
            for (int s = 0; s < nk && ok; ++s)
                ok = makeLin(af[kept[s]], dc, X0, Y0, hd, lin[s]);
            const int bandK = static_cast<int>(8.0f * wHi * 1024.0f);

            for (int s = 0; s < nk; ++s)
                job.s0e[s] = c.s0 - u.e[kept[s]].s;
            job.u = &u;
            job.depth = depth;
            job.ra = ra;
            job.nFill = nFill;
            job.x0 = x0;
            job.w = w;
            job.dcI = dcI;
            job.bandK = bandK;
            job.fullV = fullV;
            job.X0 = X0;
            job.Y0 = Y0;
            job.gate = gate;
            return pixelStage(job, acc);
        }

        void processBlock(const Pass &ps, int blk, int part, int colLo, int colHi)
        {
            Context &ctx = *ps.ctx;
            const Frame &f = ctx.frame;
            const int ra = blk * kBlock;
            const int nFill = std::min(kBlock, kRows - ra);
            const int rb = std::min(ra + kBlock, kRows - 1);
            const int rm = ra + ((rb - ra) >> 1);

            Unit *unit = ps.ctx->units[part];
            int n = 0;
            int xs = kWidth, xe = -1;
            for (int i = 0; i < ctx.count; ++i)
            {
                const Caster &c = ctx.casters[i];
                if (c.y1 < ps.bandTop + ra || c.y0 > ps.bandTop + rb)
                    continue;
                int a0, b0;
                if (!hullSpan(c, static_cast<float>(ps.bandTop + ra), static_cast<float>(ps.bandTop + rb + 1), a0, b0))
                    continue;
                a0 = std::max(a0, colLo);
                b0 = std::min(b0, colHi - 1);
                if (a0 > b0)
                    continue;
                const Shape &sh = *c.shape;
                for (int pi = 0; pi < sh.pieces && n < ctx.maxUnits(); ++pi)
                {
                    const Piece &p = sh.piece()[pi];
                    int a = a0, b = b0;
                    if (c.coarse[pi] > 0)
                    {
                        int a1 = a, b1 = b, a2 = a, b2 = b, a3 = a, b3 = b;
                        const int lv = c.coarse[pi];
                        const bool o1 = coarseRange(c, p, lv, f, ps.depth + ra * kWidth, ps.bandTop + ra, a1, b1);
                        const bool o2 = rm != ra && coarseRange(c, p, lv, f, ps.depth + rm * kWidth, ps.bandTop + rm, a2, b2);
                        const bool o3 = rb != ra && coarseRange(c, p, lv, f, ps.depth + rb * kWidth, ps.bandTop + rb, a3, b3);
                        if (!(o1 || o2 || o3))
                            continue;
                        a = kWidth;
                        b = -1;
                        if (o1)
                        {
                            a = std::min(a, a1);
                            b = std::max(b, b1);
                        }
                        if (o2)
                        {
                            a = std::min(a, a2);
                            b = std::max(b, b2);
                        }
                        if (o3)
                        {
                            a = std::min(a, a3);
                            b = std::max(b, b3);
                        }
                    }
                    Unit &u = unit[n++];
                    u.c = &c;
                    u.p = &p;
                    u.e = sh.edge() + p.first;
                    u.a = static_cast<int16_t>(a);
                    u.b = static_cast<int16_t>(b);
                    u.piece = static_cast<uint8_t>(pi);
                    xs = std::min(xs, a);
                    xe = std::max(xe, b);
                }
            }
            if (!n)
                return;

            alignas(16) uint16_t acc[kBlock][kStripe];
            std::memset(acc, 0, sizeof(acc));
            int drawnLo = kWidth, drawnHi = 0;
            uint32_t drawnRows = 0;
            for (int x0 = xs & ~(kCell - 1); x0 <= xe; x0 += kCell)
            {
                uint32_t any = 0;
                bool have = false;
                CellDepth cd;
                for (int k = 0; k < n; ++k)
                {
                    if (unit[k].b < x0 || unit[k].a >= x0 + kCell)
                        continue;
                    if (!have)
                    {
                        cd = cellDepth(ps.depth, ra, nFill, x0, std::min(kCell, kWidth - x0));
                        have = true;
                    }
                    if (!cd.dmax)
                        break;
                    any |= castCell(unit[k], f, ps.depth, ra, nFill, ps.bandTop, x0, cd, &acc[0][x0 - colLo]);
                }
                if (any)
                {
                    drawnLo = std::min(drawnLo, x0);
                    drawnHi = x0 + kCell;
                    drawnRows |= any;
                }
            }
            if (drawnHi)
            {
                blendRows(ps, f, ra, nFill, drawnLo, drawnHi, colLo, drawnRows, acc);
            }
        }
    }

    void passPart(void *data, int part)
    {
        Pass &ps = *static_cast<Pass *>(data);
        constexpr int kBlocks = (kRows + kBlock - 1) / kBlock;
        for (;;)
        {
            const int item = __atomic_fetch_add(&ps.next, 1, __ATOMIC_RELAXED);
            if (item >= kBlocks * kStripes)
                break;
            const int lo = (item % kStripes) * kStripe;
            processBlock(ps, item / kStripes, part, lo, std::min(lo + kStripe, kWidth));
        }
    }
}
