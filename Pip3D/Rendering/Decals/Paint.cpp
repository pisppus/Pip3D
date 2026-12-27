#pragma GCC optimize("O2", "no-unroll-loops")

#include "Rendering/Decals/Shared.hpp"

#include "Core/Display.hpp"
#include "Math/Dither.hpp"
#include "Math/FastMath.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Rendering/Simd/Rasterizer/Decal.hpp"

namespace pip3D::detail::decals
{
    namespace
    {
        enum Kind
        {
            kPaintMono = Simd::kMixPaint,
            kShadeMono = Simd::kMixShade,
            kPaintColor = Simd::kMixTint
        };

        constexpr int kChunk = 48;
        constexpr int kFadeQ = 1024 << 4;

        struct Edge
        {
            float y0, y1, x, slope;
        };

        using Hit = Simd::DecalHit;

        struct Geo
        {
            float nearBias, invRatio;
            float t0, t1, t2;
            float gu0, gu1, gu2;
            uint32_t kneeI, clip, shift, strength, key;
            const uint16_t *tex;
        };

        struct Pt
        {
            int32_t x, y, z;
        };

        struct Hull
        {
            Edge e[2][kMaxHull];
            int n[2], at[2];
        };

        void buildHull(const Look &k, Hull &h)
        {
            constexpr float kInv = 1.0f / kHullScale;
            h.n[0] = h.n[1] = h.at[0] = h.at[1] = 0;
            for (int i = 0; i < k.hn; ++i)
            {
                const int j = i + 1 == k.hn ? 0 : i + 1;
                const float xa = k.hull[i][0] * kInv, ya = k.hull[i][1] * kInv;
                const float xb = k.hull[j][0] * kInv, yb = k.hull[j][1] * kInv;
                const float dy = yb - ya;
                Edge e;
                if (dy > 1e-3f)
                    e = {ya, yb, xa, (xb - xa) * fastReciprocal(dy)};
                else if (dy < -1e-3f)
                    e = {yb, ya, xb, (xa - xb) * fastReciprocal(-dy)};
                else
                    continue;
                const int c = dy > 0.0f ? 0 : 1;
                int m = h.n[c]++;
                for (; m > 0 && h.e[c][m - 1].y0 > e.y0; --m)
                    h.e[c][m] = h.e[c][m - 1];
                h.e[c][m] = e;
            }
        }

        PIP3D_FORCE_INLINE bool hullSpan(Hull &h, float yc, int &x0, int &x1)
        {
            float lo = 1e9f, hi = -1e9f;
            for (int c = 0; c < 2; ++c)
            {
                int i = h.at[c];
                while (i < h.n[c] && yc >= h.e[c][i].y1)
                    ++i;
                h.at[c] = i;
                if (i < h.n[c] && yc >= h.e[c][i].y0)
                {
                    const Edge &e = h.e[c][i];
                    const float x = e.x + (yc - e.y0) * e.slope;
                    lo = x < lo ? x : lo;
                    hi = x > hi ? x : hi;
                }
            }
            if (hi < lo)
                return false;
            const int a = static_cast<int>(lo - 0.5f) - 1;
            const int b = static_cast<int>(hi + 0.5f) + 1;
            x0 = a > x0 ? a : x0;
            x1 = b < x1 ? b : x1;
            return x0 <= x1;
        }

        PIP3D_FORCE_INLINE bool project(const Geo &g, uint32_t code, float ax, float ay, float az, Pt &p)
        {
            float r;
            if (likely(code - 1u < g.kneeI))
                r = fastReciprocal(static_cast<float>(code));
            else if (code)
                r = fastReciprocal((static_cast<float>(code) - g.nearBias) * g.invRatio);
            else
                return false;
            p.z = static_cast<int32_t>(g.t2 + r * az);
            p.x = static_cast<int32_t>(g.t0 + r * ax);
            p.y = static_cast<int32_t>(g.t1 + r * ay);
            return true;
        }

        template <Kind K, bool S>
        PIP3D_FORCE_INLINE bool sample(const Geo &g, int x, const Pt &p, Hit &out)
        {
            const uint32_t alz = static_cast<uint32_t>(p.z < 0 ? -p.z : p.z);
            if (alz >= static_cast<uint32_t>(kFadeQ))
                return false;
            uint32_t texel;
            uint32_t a;
            if (S)
            {
                const int32_t u = p.x - 128, v = p.y - 128;
                const uint32_t ix = static_cast<uint32_t>(u >> 8), iy = static_cast<uint32_t>(v >> 8);
                const uint32_t last = ~g.clip;
                if (ix >= last || iy >= last)
                    return false;
                const uint32_t fx = static_cast<uint32_t>(u) & 255u, fy = static_cast<uint32_t>(v) & 255u;
                const uint16_t *t = g.tex + (iy << g.shift) + ix;
                const uint32_t stride = 1u << g.shift;
                const uint32_t t00 = t[0], t01 = t[1], t10 = t[stride], t11 = t[stride + 1];
                const uint32_t s00 = ((t00 & 0xFF00u) << 8) | (t00 & 0xFFu), s01 = ((t01 & 0xFF00u) << 8) | (t01 & 0xFFu);
                const uint32_t s10 = ((t10 & 0xFF00u) << 8) | (t10 & 0xFFu), s11 = ((t11 & 0xFF00u) << 8) | (t11 & 0xFFu);
                const uint32_t top = ((s00 * (256u - fx) + s01 * fx) >> 8) & 0x00FF00FFu;
                const uint32_t bot = ((s10 * (256u - fx) + s11 * fx) >> 8) & 0x00FF00FFu;
                const uint32_t m = ((top * (256u - fy) + bot * fy) >> 8) & 0x00FF00FFu;
                texel = ((m >> 8) & 0xFF00u) | (m & 0xFFu);
                a = ((texel >> 8) * g.strength) >> 8;
            }
            else
            {
                const uint32_t ix = static_cast<uint32_t>(p.x >> 8), iy = static_cast<uint32_t>(p.y >> 8);
                if (((ix | iy) & g.clip) != 0)
                    return false;
                texel = g.tex[(iy << g.shift) + ix];
                if (K == kPaintColor)
                {
                    if (texel == g.key)
                        return false;
                    a = g.strength;
                }
                else
                    a = ((texel >> 8) * g.strength) >> 8;
            }
            const uint32_t f = static_cast<uint32_t>(kFadeQ) - alz;
            if (f < (256u << 4))
                a = (a * (f >> 4)) >> 8;
            if (!a)
                return false;
            out.x = static_cast<uint16_t>(x);
            out.texel = static_cast<uint16_t>(texel);
            out.a = static_cast<uint16_t>(a);
            return true;
        }

        template <Kind K, bool S>
        PIP3D_FORCE_INLINE int gather(const Look &k, const Geo &g, const uint16_t *zr, int x0, int n,
                                      float ax, float ay, float az, Hit *out)
        {
            int hits = 0;
            const uint32_t lo = k.zLo, span = k.zSpan;
            for (int i = 0; i < n; ++i, ax += g.gu0, ay += g.gu1, az += g.gu2)
            {
                const uint32_t code = zr[i] & kZDepthMask;
                if (code - lo > span)
                    continue;
                Pt p{0, 0, 0};
                if (project(g, code, ax, ay, az, p) && sample<K, S>(g, x0 + i, p, out[hits]))
                    ++hits;
            }
            return hits;
        }

        PIP3D_FORCE_INLINE uint32_t cover(uint32_t hit) { return hit >= 255u ? 256u : hit + (hit >> 7); }

        template <Kind K>
        PIP3D_FORCE_INLINE void blend(const Look &k, uint16_t *fb, const uint16_t *dr, const Hit *h, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                const uint32_t x = h[i].x;
                fb[x] = Simd::decalMix<K>(fb[x], h[i].texel, cover(h[i].a), dr[x & 3], k.c[0], k.c[1], k.c[2]);
            }
        }

        struct Blend
        {
#if PIP3D_SIMD
            Simd::DecalBlend v;
#endif
            const uint16_t *dr;
        };

        void setupBlend(Blend &b, const Look &k)
        {
#if PIP3D_SIMD
            for (int i = 0; i < 8; ++i)
            {
                b.v.v[Simd::kDbC0][i] = static_cast<int16_t>(k.c[0]);
                b.v.v[Simd::kDbC1][i] = static_cast<int16_t>(k.c[1]);
                b.v.v[Simd::kDbC2][i] = static_cast<int16_t>(k.c[2]);
                b.v.v[Simd::kDbM31][i] = 31;
                b.v.v[Simd::kDbM63][i] = 63;
                b.v.v[Simd::kDbLo8][i] = 0xFF;
                b.v.v[Simd::kDbK256][i] = 256;
            }
#else
            (void)b;
            (void)k;
#endif
        }

        PIP3D_FORCE_INLINE void setDither(Blend &b, int y)
        {
            b.dr = ditherRow8(y);
#if PIP3D_SIMD
            for (int i = 0; i < 8; ++i)
                b.v.v[Simd::kDbDither][i] = static_cast<int16_t>(b.dr[i & 3]);
#endif
        }

        template <Kind K>
        PIP3D_FORCE_INLINE void blendHits(const Look &k, Blend &b, uint16_t *fb, const Hit *h, int n)
        {
#if PIP3D_SIMD
            if (n < 8)
            {
                blend<K>(k, fb, b.dr, h, n);
                return;
            }
            alignas(16) uint16_t la[64], lt[64];
            const int base = h[0].x & ~7;
            const int groups = ((h[n - 1].x - base) >> 3) + 1;
            for (int i = 0; i < groups * 8; ++i)
                la[i] = 0;
            for (int i = 0; i < n; ++i)
            {
                const int at = h[i].x - base;
                la[at] = static_cast<uint16_t>(cover(h[i].a));
                lt[at] = h[i].texel;
            }
            b.v.fb = fb + base;
            b.v.a = la;
            b.v.t = lt;
            b.v.groups = static_cast<uint32_t>(groups);
            Simd::decalBlend<K>(b.v);
#else
            blend<K>(k, fb, b.dr, h, n);
#endif
        }

        template <Kind K, bool S>
        void rowPixels(const Look &k, Blend &bl, uint16_t *fb, const uint16_t *zr, int x0, int x1, float ax, float ay, float az)
        {
            const ZCurve &zc = g_zCurve;
            Geo g;
            g.nearBias = zc.nearBias;
            g.invRatio = zc.farK * zc.invNearK;
            g.t0 = k.t[0];
            g.t1 = k.t[1];
            g.t2 = k.t[2];
            g.gu0 = k.gu[0];
            g.gu1 = k.gu[1];
            g.gu2 = k.gu[2];
            g.kneeI = zc.kneeCodeI;
            g.clip = ~(static_cast<uint32_t>(k.cellN) - 1u);
            g.shift = k.shift;
            g.strength = k.strength;
            g.key = k.key;
            g.tex = k.tex + k.base;

            Hit hits[kChunk];
            for (int x = x0; x <= x1; x += kChunk)
            {
                const int n = x1 - x + 1 < kChunk ? x1 - x + 1 : kChunk;
                const int h = gather<K, S>(k, g, zr + x, x, n, ax, ay, az, hits);
                if (h)
                    blendHits<K>(k, bl, fb, hits, h);
                ax += static_cast<float>(kChunk) * g.gu0;
                ay += static_cast<float>(kChunk) * g.gu1;
                az += static_cast<float>(kChunk) * g.gu2;
            }
        }

        void setupJob(Simd::DecalJob &job, const Look &k)
        {
            constexpr float sg[3] = {1.0f / 16.0f, 1.0f / 16.0f, 0.25f};
            for (int c = 0; c < 3; ++c)
            {
                const float ko = sg[c] * k.fRc;
                const float koe = ko * fastPow2(k.fsar[c] - 15);
                job.sar[c] = k.fsar[c];
                job.step[c] = static_cast<int32_t>(8.0f * ko * k.gu[c] * 4096.0f);
                job.step[3 + c] = static_cast<int32_t>(8.0f * koe * k.gu[c] * 4096.0f);
                const int32_t xb = static_cast<int32_t>(ko * k.gu[c] * 65536.0f), xo = static_cast<int32_t>(koe * k.gu[c] * 65536.0f);
                for (int i = 0; i < 8; ++i)
                {
                    job.v[Simd::kDcLaneB0 + 2 * c][i] = static_cast<int16_t>((i * xb + 0x8000) >> 16);
                    job.v[Simd::kDcLaneO0 + 2 * c][i] = static_cast<int16_t>((i * xo + 0x8000) >> 16);
                }
            }
            job.acc[6] = job.acc[7] = 0;
            if (k.smooth)
            {
                for (int i = 0; i < 8; ++i)
                {
                    job.v[Simd::kDcK8][i] = 8;
                    job.v[Simd::kDcK15][i] = 15;
                    job.v[Simd::kDcK16][i] = 16;
                }
            }
            for (int i = 0; i < 8; ++i)
                job.v[Simd::kDcLo8][i] = 0xFF;
            job.n = k.fn;
            job.sx = k.fsx;
            job.strength = k.strength;
            job.key = k.key;
            job.tex = k.tex + k.base;
            for (int i = 0; i < 8; ++i)
            {
                job.v[Simd::kDcMask][i] = 0x7FFF;
                job.v[Simd::kDcLo][i] = static_cast<int16_t>(k.zLo);
                job.v[Simd::kDcSpan1][i] = static_cast<int16_t>(k.zSpan + 1);
                job.v[Simd::kDcCc][i] = k.fcc;
                job.v[Simd::kDcKx][i] = k.fkx;
                job.v[Simd::kDcN16][i] = static_cast<int16_t>((k.smooth ? k.cellN - 1 : k.cellN) * 16);
                job.v[Simd::kDcK16384][i] = 4096;
                job.v[Simd::kDcOne][i] = 1;
                job.v[Simd::kDcK256][i] = 256;
                job.v[Simd::kDcSide][i] = static_cast<int16_t>(1u << k.shift);
                job.v[Simd::kDcLaneX][i] = static_cast<int16_t>(i);
            }
        }

        template <Kind K, bool S>
        void rowsFast(const Look &k, const Pass &ps, int ly0, int ly1, int step, Hull &hull)
        {
            constexpr int width = SURFACE_WIDTH;
            constexpr float sg[3] = {1.0f / 16.0f, 1.0f / 16.0f, 0.25f};
            constexpr int mode = K == kPaintColor ? Simd::kDecalColor : (S ? Simd::kDecalSmooth : Simd::kDecalMono);
            Simd::DecalJob job;
            setupJob(job, k);
            Simd::decalBlock(job, mode, K, k.c[0], k.c[1], k.c[2]);
            float ko[3], koe[3];
            for (int c = 0; c < 3; ++c)
            {
                ko[c] = sg[c] * k.fRc;
                koe[c] = ko[c] * fastPow2(k.fsar[c] - 15);
            }
            for (int ly = ly0; ly <= ly1; ly += step)
            {
                const int y = ps.bandTop + ly;
                int x0 = k.left, x1 = k.right;
                const float yc = static_cast<float>(y) + 0.5f;
                if (k.hn && !hullSpan(hull, yc, x0, x1))
                    continue;
                const int gx0 = x0 & ~7;
                const int total = (x1 >> 3) - (gx0 >> 3) + 1;
                const float xc = static_cast<float>(gx0) + 0.5f;
                for (int c = 0; c < 3; ++c)
                {
                    const float a = k.g0[c] + xc * k.gu[c] + yc * k.gv[c];
                    job.acc[c] = static_cast<int32_t>((sg[c] * k.t[c] + ko[c] * a) * 4096.0f);
                    job.acc[3 + c] = static_cast<int32_t>(koe[c] * a * 4096.0f);
                }
                job.step[6] = x0 - 1;
                job.step[7] = x1 + 1;
                job.dith = kDitherMatrix8[y & 3];
                job.fb = ps.band + ly * width + gx0;
                job.z = ps.depth + ly * width + gx0;
                job.x0 = gx0;
                job.groups = static_cast<uint32_t>(total);
                Simd::decalDraw<K>(job, mode);
            }
        }

        template <Kind K, bool S>
        void rows(const Look &k, const Pass &ps, int ly0, int ly1, int step, Hull &hull)
        {
            constexpr int width = SURFACE_WIDTH;
            Blend bl;
            setupBlend(bl, k);
            for (int ly = ly0; ly <= ly1; ly += step)
            {
                const int y = ps.bandTop + ly;
                int x0 = k.left, x1 = k.right;
                const float yc = static_cast<float>(y) + 0.5f;
                if (k.hn && !hullSpan(hull, yc, x0, x1))
                    continue;
                const float xc = static_cast<float>(x0) + 0.5f;
                setDither(bl, y);
                rowPixels<K, S>(k, bl, ps.band + ly * width, ps.depth + ly * width, x0, x1, k.g0[0] + xc * k.gu[0] + yc * k.gv[0],
                                k.g0[1] + xc * k.gu[1] + yc * k.gv[1], k.g0[2] + xc * k.gu[2] + yc * k.gv[2]);
            }
        }
    }

    void paintPart(void *data, int part)
    {
        const Pass &ps = *static_cast<const Pass *>(data);
        for (int i = 0; i < ps.count; ++i)
        {
            const Look &k = ps.looks[ps.list[i]];
            int ly0 = k.top - ps.bandTop;
            ly0 = ly0 < 0 ? 0 : ly0;
            int ly1 = k.bottom - ps.bandTop;
            ly1 = ly1 > SCREEN_BAND_HEIGHT - 1 ? SCREEN_BAND_HEIGHT - 1 : ly1;
            const int step = part < 0 ? 1 : 2;
            if (part >= 0)
                ly0 += (ly0 ^ part) & 1;
            if (ly0 > ly1)
                continue;
            Hull hull;
            if (k.hn)
                buildHull(k, hull);
            if (k.fast)
            {
                if (k.color)
                    rowsFast<kPaintColor, false>(k, ps, ly0, ly1, step, hull);
                else if (k.shade)
                {
                    if (k.smooth)
                        rowsFast<kShadeMono, true>(k, ps, ly0, ly1, step, hull);
                    else
                        rowsFast<kShadeMono, false>(k, ps, ly0, ly1, step, hull);
                }
                else if (k.smooth)
                    rowsFast<kPaintMono, true>(k, ps, ly0, ly1, step, hull);
                else
                    rowsFast<kPaintMono, false>(k, ps, ly0, ly1, step, hull);
            }
            else if (k.color)
                rows<kPaintColor, false>(k, ps, ly0, ly1, step, hull);
            else if (k.shade)
            {
                if (k.smooth)
                    rows<kShadeMono, true>(k, ps, ly0, ly1, step, hull);
                else
                    rows<kShadeMono, false>(k, ps, ly0, ly1, step, hull);
            }
            else if (k.smooth)
                rows<kPaintMono, true>(k, ps, ly0, ly1, step, hull);
            else
                rows<kPaintMono, false>(k, ps, ly0, ly1, step, hull);
        }
    }
}
