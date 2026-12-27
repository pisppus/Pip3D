#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>

#include "Rendering/Rasterizer/Disc.hpp"

#pragma GCC optimize("O2", "no-unroll-loops")

#include "Core/Platform.hpp"
#include "Math/Dither.hpp"
#include "Math/FastMath.hpp"
#include "Core/Display.hpp"
#include "Rendering/Simd/Common/Pixels.hpp"
#include "Rendering/Simd/Common/Blob.hpp"
#include "Rendering/Simd/Common/Disc.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"

namespace pip3D::Rasterizer::detail
{
    namespace
    {
        constexpr int kSlabPx = 160;

        PIP3D_FORCE_INLINE void clearBlocks(uint16_t *line, int blocks) noexcept
        {
#if PIP3D_SIMD
            Simd::fill16(line, static_cast<uint32_t>(blocks), 0);
#else
            std::memset(line, 0, static_cast<size_t>(blocks) * 16);
#endif
        }

        consteval std::array<std::array<uint16_t, 8>, 4> makeDither8()
        {
            std::array<std::array<uint16_t, 8>, 4> t{};
            for (int y = 0; y < 4; ++y)
                for (int x = 0; x < 8; ++x)
                    t[y][x] = static_cast<uint16_t>(kDitherMatrix10[y][x] * 2u);
            return t;
        }
        alignas(16) constexpr auto kDither8 = makeDither8();

        PIP3D_FORCE_INLINE void packColor(uint16_t *c16, Color color) noexcept
        {
            const uint16_t k[8] = {static_cast<uint16_t>(color.r5() * 16u), 2048u, static_cast<uint16_t>(color.g6() * 16u), 32u,
                                   static_cast<uint16_t>(color.b5() * 16u), 0u, 0u, 0u};
            std::memcpy(c16, k, sizeof(k));
        }

#if !PIP3D_SIMD
        template <bool Heat>
        void addendScalar(uint16_t *line, uint32_t blocks, const uint16_t *c16, const uint16_t *dm8) noexcept
        {
            for (uint32_t i = 0; i < blocks * 8; ++i)
            {
                const uint32_t level = line[i];
                const uint32_t hot = Heat ? (level * level) >> 10 : level;
                const uint32_t dm = dm8[i & 7] * 8u;
                const uint32_t r = (level * c16[0] + dm) >> 14;
                const uint32_t g = (hot * c16[2] + dm) >> 14;
                const uint32_t b = (hot * c16[4] + dm) >> 14;
                line[i] = static_cast<uint16_t>((r << 11) | (g << 5) | b);
            }
        }
#endif

        template <bool Heat>
        PIP3D_FORCE_INLINE void addend(uint16_t *line, uint32_t blocks, const uint16_t *c16, const uint16_t *dm8) noexcept
        {
#if PIP3D_SIMD
            Simd::addendPack<Heat>(line, blocks, c16, dm8);
#else
            addendScalar<Heat>(line, blocks, c16, dm8);
#endif
        }

        struct Sink
        {
            uint16_t *fb;
            const uint16_t *depth;
            bool blend;
            uint16_t lane[4];
            uint16_t lim[kSlabPx / 8 + 1];

            Sink(uint16_t *fb_, const uint16_t *depth_, bool blend_, Color color, int depthLimit) noexcept
                : fb(fb_), depth(depth_), blend(blend_),
                  lane{static_cast<uint16_t>(depthLimit + 1), static_cast<uint16_t>(color.b5()),
                       static_cast<uint16_t>(color.g6()), static_cast<uint16_t>(color.r5())},
                  lim{}
            {
                for (uint16_t &l : lim)
                    l = lane[0];
            }

            void mix(uint16_t *dst, const uint16_t *alpha, int blocks, int y) const noexcept
            {
                const uint16_t *z = depth + (dst - fb);
                const uint16_t *dv = kDitherMatrix8[static_cast<unsigned>(y) & 3u];
#if PIP3D_SIMD
                Simd::blendBlob(dst, alpha, z, static_cast<uint32_t>(blocks), lim, lane + 1, dv);
#else
                for (int i = 0; i < blocks * 8; ++i)
                {
                    const uint32_t a = alpha[i];
                    if (a == 0 || (z[i] & kZDepthMask) >= lane[0])
                        continue;
                    const uint32_t d = dst[i], k = 256u - a, t = dv[i & 7];
                    const uint32_t r = ((d >> 11) * k + lane[3] * a + t) >> 8;
                    const uint32_t g = (((d >> 5) & 0x3Fu) * k + lane[2] * a + t) >> 8;
                    const uint32_t b = ((d & 0x1Fu) * k + lane[1] * a + t) >> 8;
                    dst[i] = static_cast<uint16_t>((r << 11) | (g << 5) | b);
                }
#endif
            }

            void add(uint16_t *dst, const uint16_t *packed, int blocks) const noexcept
            {
                const uint16_t *z = depth ? depth + (dst - fb) : nullptr;
#if PIP3D_SIMD
                if (z)
                    Simd::add565z(dst, packed, z, static_cast<uint32_t>(blocks), lane);
                else
                    Simd::add565(dst, packed, static_cast<uint32_t>(blocks));
#else
                for (int i = 0; i < blocks * 8; ++i)
                {
                    const uint32_t a = packed[i];
                    if (a == 0 || (z && (z[i] & kZDepthMask) >= lane[0]))
                        continue;
                    const uint32_t d = dst[i];
                    uint32_t r = (d >> 11) + (a >> 11);
                    uint32_t g = ((d >> 5) & 0x3Fu) + ((a >> 5) & 0x3Fu);
                    uint32_t b = (d & 0x1Fu) + (a & 0x1Fu);
                    r = r > 31u ? 31u : r;
                    g = g > 63u ? 63u : g;
                    b = b > 31u ? 31u : b;
                    dst[i] = static_cast<uint16_t>((r << 11) | (g << 5) | b);
                }
#endif
            }

            void rows(uint16_t *up, uint16_t *down, const uint16_t *line, int blocks, int yUp, int yDown) const noexcept
            {
                if (up)
                    blend ? mix(up, line, blocks, yUp) : add(up, line, blocks);
                if (down)
                    blend ? mix(down, line, blocks, yDown) : add(down, line, blocks);
            }
        };

        struct LevelSink : Sink
        {
            int bandTop;
            alignas(2) uint16_t c16[8];

            LevelSink(uint16_t *fb_, const uint16_t *depth_, int bandTop_, bool blend_, Color color, int depthLimit) noexcept
                : Sink(fb_, depth_, blend_, color, depthLimit), bandTop(bandTop_), c16{}
            {
                packColor(c16, color);
            }

            int rowOf(const uint16_t *p) const noexcept { return bandTop + static_cast<int>((p - fb) / SURFACE_WIDTH); }

            void rows(uint16_t *up, uint16_t *down, uint16_t *line, int blocks) const noexcept
            {
                if (blend)
                {
                    if (up)
                        mix(up, line, blocks, rowOf(up));
                    if (down)
                        mix(down, line, blocks, rowOf(down));
                    return;
                }
                if (up && down && ((rowOf(up) ^ rowOf(down)) & 3) != 0)
                {
                    alignas(16) uint16_t tmp[kSlabPx];
                    std::memcpy(tmp, line, static_cast<size_t>(blocks) * 16);
                    addend<false>(tmp, static_cast<uint32_t>(blocks), c16, kDither8[static_cast<unsigned>(rowOf(down)) & 3u].data());
                    add(down, tmp, blocks);
                    down = nullptr;
                }
                if (up || down)
                {
                    uint16_t *first = up ? up : down;
                    addend<false>(line, static_cast<uint32_t>(blocks), c16, kDither8[static_cast<unsigned>(rowOf(first)) & 3u].data());
                    add(first, line, blocks);
                    if (up && down)
                        add(down, line, blocks);
                }
            }
        };

        struct Disc
        {
            int cx, cy;
            int xHi;
            uint32_t invRadius2;
            uint32_t inner2, outer2;
            uint16_t knots[kRadialSize];
        };

        PIP3D_FORCE_INLINE int isqrt(uint32_t v) noexcept
        {
            int s = static_cast<int>(fastSqrt(static_cast<float>(v)));
            while (static_cast<uint32_t>(s * s) > v)
                --s;
            while (static_cast<uint32_t>((s + 1) * (s + 1)) <= v)
                ++s;
            return s;
        }

        PIP3D_NOINLINE void fillBoth(const uint16_t *__restrict__ knots, uint16_t *__restrict__ mid, int k0, int n,
                                     uint32_t q, uint32_t dq, uint32_t ddq) noexcept
        {
            uint16_t *rp = mid + k0;
            uint16_t *lp = mid - k0 - 3;
            for (; n >= 4; n -= 4, rp += 4, lp -= 4)
            {
                const uint32_t q1 = q + dq;
                dq += ddq;
                const uint32_t q2 = q1 + dq;
                dq += ddq;
                const uint32_t q3 = q2 + dq;
                dq += ddq;
                const uint16_t v0 = knots[q >> 24];
                const uint16_t v1 = knots[q1 >> 24];
                const uint16_t v2 = knots[q2 >> 24];
                const uint16_t v3 = knots[q3 >> 24];
                q = q3 + dq;
                dq += ddq;
                rp[0] = v0;
                rp[1] = v1;
                rp[2] = v2;
                rp[3] = v3;
                lp[3] = v0;
                lp[2] = v1;
                lp[1] = v2;
                lp[0] = v3;
            }
            for (int i = 0; i < n; ++i)
            {
                const uint16_t v = knots[q >> 24];
                rp[i] = v;
                lp[3 - i] = v;
                q += dq;
                dq += ddq;
            }
        }

        template <bool Right, bool Left>
        PIP3D_FORCE_INLINE void fillColumns(const Disc &d, uint16_t *mid, int k0, int k1, int j2) noexcept
        {
            if (k0 > k1)
                return;
            uint32_t q = static_cast<uint32_t>(k0 * k0 + j2) * d.invRadius2 + 0x800000u;
            uint32_t dq = static_cast<uint32_t>(2 * k0 + 1) * d.invRadius2;
            const uint32_t ddq = 2u * d.invRadius2;
            for (int k = k0; k <= k1; ++k)
            {
                const uint16_t v = d.knots[q >> 24];
                if (Right)
                    mid[k] = v;
                if (Left)
                    mid[-k] = v;
                q += dq;
                dq += ddq;
            }
        }

        PIP3D_NOINLINE void rowClipped(const LevelSink &sink, const Disc &d, uint16_t *line, uint16_t *mid, int x0, int x1, int kIn, int kOut,
                                       int j2, uint16_t *rowUp, uint16_t *rowDown) noexcept
        {
            const int rFrom = kIn > x0 - d.cx ? kIn : x0 - d.cx;
            const int rTo = kOut < x1 - d.cx ? kOut : x1 - d.cx;
            const int lMin = kIn > 1 ? kIn : 1;
            const int lFrom = lMin > d.cx - x1 ? lMin : d.cx - x1;
            const int lTo = kOut < d.cx - x0 ? kOut : d.cx - x0;
            const bool hasR = rFrom <= rTo;
            const bool hasL = lFrom <= lTo;
            if (!hasR && !hasL)
                return;

            int b0, b1, c0 = 0, c1 = -1;
            if (hasL && hasR)
            {
                const int lb1 = (d.cx - lFrom - x0) >> 3;
                const int rb0 = (d.cx + rFrom - x0) >> 3;
                b0 = (d.cx - lTo - x0) >> 3;
                if (lb1 + 1 >= rb0)
                    b1 = (d.cx + rTo - x0) >> 3;
                else
                {
                    b1 = lb1;
                    c0 = rb0;
                    c1 = (d.cx + rTo - x0) >> 3;
                }
            }
            else if (hasL)
            {
                b0 = (d.cx - lTo - x0) >> 3;
                b1 = (d.cx - lFrom - x0) >> 3;
            }
            else
            {
                b0 = (d.cx + rFrom - x0) >> 3;
                b1 = (d.cx + rTo - x0) >> 3;
            }

            clearBlocks(line + b0 * 8, b1 - b0 + 1);
            if (c1 >= c0)
                clearBlocks(line + c0 * 8, c1 - c0 + 1);

            const int bothFrom = rFrom > lFrom ? rFrom : lFrom;
            const int bothTo = rTo < lTo ? rTo : lTo;
            if (bothFrom <= bothTo)
            {
                fillColumns<true, false>(d, mid, rFrom, bothFrom - 1, j2);
                fillColumns<false, true>(d, mid, lFrom, bothFrom - 1, j2);
                fillColumns<true, true>(d, mid, bothFrom, bothTo, j2);
                fillColumns<true, false>(d, mid, bothTo + 1, rTo, j2);
                fillColumns<false, true>(d, mid, bothTo + 1, lTo, j2);
            }
            else
            {
                fillColumns<true, false>(d, mid, rFrom, rTo, j2);
                fillColumns<false, true>(d, mid, lFrom, lTo, j2);
            }

            const int off0 = x0 + b0 * 8;
            sink.rows(rowUp ? rowUp + off0 : nullptr, rowDown ? rowDown + off0 : nullptr, line + b0 * 8, b1 - b0 + 1);
            if (c1 >= c0)
            {
                const int off1 = x0 + c0 * 8;
                sink.rows(rowUp ? rowUp + off1 : nullptr, rowDown ? rowDown + off1 : nullptr, line + c0 * 8, c1 - c0 + 1);
            }
        }

        void blitSlab(const LevelSink &sink, uint16_t *__restrict__ fb, const Disc &d, int bandTop, int yMin, int yMax,
                      int x0) noexcept
        {
            const int x1 = x0 + kSlabPx - 1 < d.xHi ? x0 + kSlabPx - 1 : d.xHi;
            alignas(16) uint16_t line[kSlabPx];
            const int base = d.cx - x0;
            uint16_t *const mid = line + base;
            const int clipMin = base < x1 - d.cx ? base : x1 - d.cx;

            int j = d.cy < yMin ? yMin - d.cy : (d.cy > yMax ? d.cy - yMax : 0);
            int j2 = j * j;
            if (static_cast<uint32_t>(j2) > d.outer2)
                return;
            int kOut = isqrt(d.outer2 - static_cast<uint32_t>(j2));
            const uint32_t need = d.inner2 > static_cast<uint32_t>(j2) ? d.inner2 - static_cast<uint32_t>(j2) : 0u;
            int kIn = need ? isqrt(need - 1u) + 1 : 0;

            const uint32_t inv = d.invRadius2;
            uint16_t *rowUp = fb + static_cast<ptrdiff_t>(d.cy - j - bandTop) * SURFACE_WIDTH;
            uint16_t *rowDown = fb + static_cast<ptrdiff_t>(d.cy + j - bandTop) * SURFACE_WIDTH;
            for (; static_cast<uint32_t>(j2) <= d.outer2; ++j, j2 = j * j, rowUp -= SURFACE_WIDTH, rowDown += SURFACE_WIDTH)
            {
                const int yUp = d.cy - j;
                const int yDown = d.cy + j;
                if (yUp < yMin && yDown > yMax)
                    break;

                while (static_cast<uint32_t>(kOut * kOut + j2) > d.outer2)
                    --kOut;
                while (kIn > 0 && static_cast<uint32_t>((kIn - 1) * (kIn - 1) + j2) >= d.inner2)
                    --kIn;

                uint16_t *const up = (yUp >= yMin && yUp <= yMax) ? rowUp : nullptr;
                uint16_t *const down = (j > 0 && yDown >= yMin && yDown <= yMax) ? rowDown : nullptr;
                if (!up && !down)
                    continue;

                const int kLo = kIn > 1 ? kIn : 1;
                if (kLo > kOut || kOut > clipMin)
                {
                    rowClipped(sink, d, line, mid, x0, x1, kIn, kOut, j2, up, down);
                    continue;
                }

                const int aL = (base - kOut) >> 3;
                const int bL = (base - kLo) >> 3;
                const int aR = (base + kIn) >> 3;
                const int bR = (base + kOut) >> 3;
                const bool split = bL + 1 < aR;

                if (split)
                {
                    clearBlocks(line + aL * 8, bL - aL + 1);
                    clearBlocks(line + aR * 8, bR - aR + 1);
                }
                else
                    clearBlocks(line + aL * 8, bR - aL + 1);

                if (kIn == 0)
                    mid[0] = d.knots[(static_cast<uint32_t>(j2) * inv + 0x800000u) >> 24];
                fillBoth(d.knots, mid, kLo, kOut - kLo + 1, static_cast<uint32_t>(kLo * kLo + j2) * inv + 0x800000u,
                         static_cast<uint32_t>(2 * kLo + 1) * inv, 2u * inv);

                const int offL = x0 + aL * 8;
                if (split)
                {
                    const int offR = x0 + aR * 8;
                    sink.rows(up ? up + offL : nullptr, down ? down + offL : nullptr, line + aL * 8, bL - aL + 1);
                    sink.rows(up ? up + offR : nullptr, down ? down + offR : nullptr, line + aR * 8, bR - aR + 1);
                }
                else
                    sink.rows(up ? up + offL : nullptr, down ? down + offL : nullptr, line + aL * 8, bR - aL + 1);
            }
        }

        template <class Knot>
        void blitWith(const LevelSink &sink, uint16_t *fb, int xLo, int xHi, int cx, int cy, int radius,
                      const uint8_t *profile, uint32_t need, int bandTop, int bandBottom, Knot knot) noexcept
        {
            const int yMin = cy - radius < bandTop ? bandTop : cy - radius;
            const int yMax = cy + radius > bandBottom - 1 ? bandBottom - 1 : cy + radius;
            const int xMin = cx - (radius - 1) < xLo ? xLo : cx - (radius - 1);
            const int xMax = cx + (radius - 1) > xHi ? xHi : cx + (radius - 1);
            if (yMin > yMax || xMin > xMax)
                return;

            Disc d;
            d.cx = cx;
            d.cy = cy;
            d.xHi = xHi;
            const uint32_t radius2 = static_cast<uint32_t>(radius) * static_cast<uint32_t>(radius);
            d.invRadius2 = 0x80000000u / radius2;

            const int dxNear = xMin <= cx && cx <= xMax ? 0 : (cx < xMin ? xMin - cx : cx - xMax);
            const int dxFar = cx - xMin > xMax - cx ? cx - xMin : xMax - cx;
            const int dyNear = yMin <= cy && cy <= yMax ? 0 : (cy < yMin ? yMin - cy : cy - yMax);
            const int dyFar = cy - yMin > yMax - cy ? cy - yMin : yMax - cy;
            const uint32_t d2Near = static_cast<uint32_t>(dxNear * dxNear + dyNear * dyNear);
            uint32_t d2Far = static_cast<uint32_t>(dxFar * dxFar + dyFar * dyFar);
            d2Far = d2Far < radius2 ? d2Far : radius2 - 1;
            int lo = d2Near < radius2 ? static_cast<int>((d2Near * d.invRadius2 + 0x800000u) >> 24) : kRadialSize - 1;
            int hi = static_cast<int>((d2Far * d.invRadius2 + 0x800000u) >> 24);

            while (lo <= hi && profile[lo] < need)
                ++lo;
            while (hi >= lo && profile[hi] < need)
                --hi;
            if (lo > hi)
                return;

            for (int i = lo; i <= hi; ++i)
                d.knots[i] = knot(static_cast<uint32_t>(profile[i]));

            d.inner2 = lo ? ((static_cast<uint32_t>(lo) << 24) - 0x800000u + d.invRadius2 - 1u) / d.invRadius2 : 0u;
            const uint32_t outer = (((static_cast<uint32_t>(hi) + 1u) << 24) - 0x800000u - 1u) / d.invRadius2;
            d.outer2 = outer < radius2 - 1u ? outer : radius2 - 1u;

            for (int x0 = xMin & ~7; x0 <= xMax; x0 += kSlabPx)
                blitSlab(sink, fb, d, bandTop, yMin, yMax, x0);
        }

        struct DiscSpec
        {
            uint32_t rx2, ry2;
            uint32_t gu, sw, ga;

            uint32_t erode, f1, f2, warp;
            int s1, s2, p1, p2;
        };

#if !PIP3D_SIMD
        template <int Shape>
        void levelsScalar(uint16_t *line, uint32_t blocks, int kFirst, int rj, const DiscSpec &d) noexcept
        {
            for (uint32_t i = 0; i < blocks * 8; ++i)
            {
                const int k = kFirst + static_cast<int>(i);
                const int k2 = k * k > 32767 ? 32767 : k * k;
                const int t = rj - k2 > 0 ? rj - k2 : 0;
                uint32_t w = (static_cast<uint32_t>(t) * d.gu >> d.sw) & 0xFFFFu;
                if (Shape == 1)
                    w = (w * w) >> 10;
                else if (Shape == 2)
                    w = w * 8u > 1024u ? 1024u : w * 8u;
                line[i] = static_cast<uint16_t>((w * d.ga) >> 10);
            }
        }

        template <int Shape>
        void levelsNoisyScalar(uint16_t *line, uint32_t blocks, int kFirst, int rj, const DiscSpec &d, int o1, int o2) noexcept
        {
            auto wave = [](int k, uint32_t freq) {
                const uint32_t u = (static_cast<uint32_t>(static_cast<uint16_t>(k)) * freq) & 0xFFFFu;
                const int s = static_cast<int16_t>(u);
                const int tri = s < 0 ? (s == -32768 ? 32767 : -s) : s;
                return s - ((s * tri) >> 15);
            };
            for (uint32_t i = 0; i < blocks * 8; ++i)
            {
                const int k = kFirst + static_cast<int>(i);
                const int k2 = k * k > 32767 ? 32767 : k * k;
                const int t = rj - k2 > 0 ? rj - k2 : 0;
                int w = static_cast<int>((static_cast<uint32_t>(t) * d.gu >> d.sw) & 0xFFFFu);
                if (Shape == 1)
                    w = (w * w) >> 10;
                else if (Shape == 2)
                    w = w * 8 > 1024 ? 1024 : w * 8;
                const int p2 = wave(k + o2, d.f2);
                const int p1 = wave(k + o1 + ((p2 * static_cast<int>(d.warp)) >> 13), d.f1);
                const int nE = ((p1 + p2) * static_cast<int>(d.erode)) >> 15;
                int x = w - static_cast<int>(d.erode >> 1) + nE;
                x = x < 0 ? 0 : x;
                line[i] = static_cast<uint16_t>((static_cast<uint32_t>(x) * d.ga) >> 10);
            }
        }

#endif

        template <int Shape, bool Noisy>
        PIP3D_FORCE_INLINE void levels(uint16_t *line, uint32_t blocks, int kFirst, int rj, const DiscSpec &d, int o1, int o2) noexcept
        {
#if PIP3D_SIMD
            if constexpr (Noisy)
                Simd::discLevelsNoisy<Shape>(line, blocks, kFirst, rj, d.gu, d.sw, d.ga, o1, d.f1, o2, d.f2, d.warp, d.erode);
            else
                Simd::discLevels<Shape>(line, blocks, kFirst, rj, d.gu, d.sw, d.ga);
#else
            if constexpr (Noisy)
                levelsNoisyScalar<Shape>(line, blocks, kFirst, rj, d, o1, o2);
            else
                levelsScalar<Shape>(line, blocks, kFirst, rj, d);
#endif
        }

        template <int Shape, bool Add, bool Noisy, bool Heat>
        void blitAnalytic(const Sink &sink, uint16_t *fb, int xLo, int xHi, int cx, int cy, int ry, const DiscSpec &d,
                          const uint16_t *c16, int bandTop, int bandBottom) noexcept
        {
            const int yMin = cy - (ry - 1) < bandTop ? bandTop : cy - (ry - 1);
            const int yMax = cy + (ry - 1) > bandBottom - 1 ? bandBottom - 1 : cy + (ry - 1);
            const int rx = isqrt(d.rx2);
            if (yMin > yMax || cx + rx - 1 < xLo || cx - (rx - 1) > xHi)
                return;

            alignas(16) uint16_t line[kSlabPx];
            int j = cy < yMin ? yMin - cy : (cy > yMax ? cy - yMax : 0);
            uint32_t rj = d.rx2 - (static_cast<uint32_t>(j * j) * d.rx2) / d.ry2;
            int kOut = isqrt(rj - 1u);
            for (; j < ry; ++j)
            {
                const int yUp = cy - j;
                const int yDown = cy + j;
                if (yUp < yMin && yDown > yMax)
                    break;
                rj = d.rx2 - (static_cast<uint32_t>(j * j) * d.rx2) / d.ry2;
                while (kOut > 0 && static_cast<uint32_t>(kOut * kOut) >= rj)
                    --kOut;

                const bool upOn = yUp >= yMin && yUp <= yMax;
                const bool downOn = j > 0 && yDown >= yMin && yDown <= yMax;
                if (!upOn && !downOn)
                    continue;
                const int xa = cx - kOut < xLo ? xLo : cx - kOut;
                const int xb = cx + kOut > xHi ? xHi : cx + kOut;
                if (xa > xb)
                    continue;

                uint16_t *const up = upOn ? fb + static_cast<ptrdiff_t>(yUp - bandTop) * SURFACE_WIDTH : nullptr;
                uint16_t *const down = downOn ? fb + static_cast<ptrdiff_t>(yDown - bandTop) * SURFACE_WIDTH : nullptr;
                const int first = xa & ~7;
                const int last = xb & ~7;

                const bool shared = !Noisy && up && down && (!Add || ((static_cast<unsigned>(yUp) ^ static_cast<unsigned>(yDown)) & 3u) == 0);
                auto paintRow = [&](uint16_t *rowUp, uint16_t *rowDown, int yRow, int jSigned) {
                    const uint16_t *const dm8 = kDither8[static_cast<unsigned>(yRow) & 3u].data();
                    int o1 = 0, o2 = 0;
                    if constexpr (Noisy)
                    {
                        o1 = d.p1 + ((jSigned * d.s1) >> 3);
                        o2 = d.p2 + ((jSigned * d.s2) >> 3);
                    }
                    for (int bs = first; bs <= last; bs += kSlabPx)
                    {
                        const int left = ((last - bs) >> 3) + 1;
                        const int n = left < kSlabPx / 8 ? left : kSlabPx / 8;
                        levels<Shape, Noisy>(line, static_cast<uint32_t>(n), bs - cx, static_cast<int>(rj), d, o1, o2);
                        if constexpr (Add)
                            addend<Heat>(line, static_cast<uint32_t>(n), c16, dm8);
                        sink.rows(rowUp ? rowUp + bs : nullptr, rowDown ? rowDown + bs : nullptr, line, n, yUp, yDown);
                    }
                };
                if (shared)
                    paintRow(up, down, yUp, -j);
                else
                {
                    if (up)
                        paintRow(up, nullptr, yUp, -j);
                    if (down)
                        paintRow(nullptr, down, yDown, j);
                }
            }
        }

        void discSpec(DiscSpec &d, const DiscParams &p)
        {
            d.rx2 = static_cast<uint32_t>(p.rx) * static_cast<uint32_t>(p.rx);
            d.ry2 = static_cast<uint32_t>(p.ry) * static_cast<uint32_t>(p.ry);
            const uint32_t ceilLog = d.rx2 <= 1u ? 0u : 32u - static_cast<uint32_t>(__builtin_clz(d.rx2 - 1u));
            d.sw = 5u + ceilLog < 16u ? 5u + ceilLog : 16u;
            d.gu = (1024u << d.sw) / d.rx2;
            d.erode = p.erode;
            if (p.erode == 0)
            {
                d.f1 = d.f2 = d.warp = 0;
                d.s1 = d.s2 = d.p1 = d.p2 = 0;
                return;
            }
            const uint32_t lumps1 = 4u + (p.pick & 3u);
            const uint32_t lumps2 = 2u + ((p.pick >> 2) & 1u);
            const uint32_t width = static_cast<uint32_t>(p.rx) * 2u;
            d.f1 = std::min<uint32_t>(65535u, 65536u * lumps1 / width);
            d.f2 = std::min<uint32_t>(65535u, 65536u * lumps2 / width);
            d.warp = std::max<uint32_t>(1u, width / lumps1 / 4u);

            const int range = std::clamp(static_cast<int>(24u * d.rx2 / d.ry2), 4, 24);
            d.s1 = ((static_cast<int>((p.pick >> 4) & 15u) * 2 - 15) * range) / 15;
            d.s2 = ((static_cast<int>(p.seedB & 15u) * 2 - 15) * range) / 15;
            d.p1 = static_cast<int>((static_cast<uint32_t>(p.seedA) * std::max<uint32_t>(1u, width / lumps1)) >> 16);
            d.p2 = static_cast<int>((static_cast<uint32_t>(p.seedB >> 4) * std::max<uint32_t>(1u, width / lumps2)) >> 12);
        }

        template <int Shape, bool Add, bool Noisy>
        void discShape(const Sink &sink, uint16_t *fb, int xLo, int xHi, const DiscParams &p, const DiscSpec &d,
                       const uint16_t *c16, int bandTop, int bandBottom)
        {
            if (p.hot && Add)
                blitAnalytic<Shape, Add, Noisy, true>(sink, fb, xLo, xHi, p.cx, p.cy, p.ry, d, c16, bandTop, bandBottom);
            else
                blitAnalytic<Shape, Add, Noisy, false>(sink, fb, xLo, xHi, p.cx, p.cy, p.ry, d, c16, bandTop, bandBottom);
        }

        template <bool Add, bool Noisy>
        void discKind(const Sink &sink, uint16_t *fb, int xLo, int xHi, const DiscParams &p, const DiscSpec &d,
                      const uint16_t *c16, int bandTop, int bandBottom)
        {
            switch (p.shape)
            {
            case RadialShape::Glow:
                discShape<1, Add, Noisy>(sink, fb, xLo, xHi, p, d, c16, bandTop, bandBottom);
                break;
            case RadialShape::Solid:
                discShape<2, Add, Noisy>(sink, fb, xLo, xHi, p, d, c16, bandTop, bandBottom);
                break;
            default:
                discShape<0, Add, Noisy>(sink, fb, xLo, xHi, p, d, c16, bandTop, bandBottom);
                break;
            }
        }

        template <bool Add>
        void discDepth(uint16_t *fb, const uint16_t *depth, int depthLimit, int left, int right, const DiscParams &p,
                       int bandTop, int bandBottom)
        {
            if (p.rx < 1 || p.ry < 1 || p.alpha == 0)
                return;
            DiscSpec d;
            discSpec(d, p);
            d.ga = (static_cast<uint32_t>(p.alpha) * (Add ? 1024u : 256u) + 127u) / 255u;
            const Color color = p.color;
            const int limit = depthLimit < 0 ? 0 : (depthLimit > 0x7FFE ? 0x7FFE : depthLimit);
            const Sink sink(fb, depth, !Add, color, limit);
            alignas(2) uint16_t c16[8];
            packColor(c16, color);
            if (p.erode > 0)
                discKind<Add, true>(sink, fb, left, right - 1, p, d, c16, bandTop, bandBottom);
            else
                discKind<Add, false>(sink, fb, left, right - 1, p, d, c16, bandTop, bandBottom);
        }
    }

    void blitDisc(uint16_t *fb, const uint16_t *depth, int depthLimit, int left, int right, const DiscParams &p,
                  bool add, int bandTop, int bandBottom)
    {
        if (add)
            discDepth<true>(fb, depth, depthLimit, left, right, p, bandTop, bandBottom);
        else
            discDepth<false>(fb, depth, depthLimit, left, right, p, bandTop, bandBottom);
    }

    namespace
    {
        uint32_t tapFor(uint32_t least, uint32_t alpha, uint32_t scale) noexcept
        {
            const uint64_t num = static_cast<uint64_t>(least) * 65025u;
            const uint32_t half = 32512u;
            if (num <= half)
                return 1u;
            const uint64_t den = static_cast<uint64_t>(alpha) * scale;
            const uint64_t tap = (num - half + den - 1u) / den;
            return tap > 255u ? 0u : static_cast<uint32_t>(tap < 1u ? 1u : tap);
        }

        uint32_t addNeed(Color color, uint32_t alpha) noexcept
        {
            uint32_t cmax = color.r5() > color.g6() ? color.r5() : color.g6();
            cmax = cmax > color.b5() ? cmax : color.b5();
            return cmax == 0 ? 0u : tapFor((32u + cmax - 1u) / cmax, alpha, 1024u);
        }

        PIP3D_FORCE_INLINE uint16_t levelOf(uint32_t tap, uint32_t alpha, uint32_t scale) noexcept
        {
            return static_cast<uint16_t>((tap * alpha * scale + 32512u) / 65025u);
        }
    }

    void blitRadial(uint16_t *fb, int cx, int cy, int radius, const uint8_t *profile,
                    Color color, uint8_t alpha, int bandTop, int bandBottom)
    {
        if (radius < 1 || alpha == 0)
            return;
        const uint32_t need = addNeed(color, alpha);
        if (need == 0)
            return;

        const LevelSink sink(fb, nullptr, bandTop, false, color, 0);
        blitWith(sink, fb, 0, SURFACE_WIDTH - 1, cx, cy, radius, profile, need, bandTop, bandBottom,
                 [=](uint32_t tap) { return levelOf(tap, alpha, 1024u); });
    }

    void blitRadialDepth(uint16_t *fb, const uint16_t *depth, int depthLimit, int left, int right, int cx, int cy,
                         int radius, const uint8_t *profile, Color color, uint8_t alpha, bool blend,
                         int bandTop, int bandBottom)
    {
        if (radius < 1 || alpha == 0)
            return;

        const int limit = depthLimit < 0 ? 0 : (depthLimit > 0x7FFE ? 0x7FFE : depthLimit);
        const LevelSink sink(fb, depth, bandTop, blend, color, limit);
        const uint32_t need = blend ? tapFor(1u, alpha, 256u) : addNeed(color, alpha);
        if (need == 0)
            return;
        if (blend)
            blitWith(sink, fb, left, right - 1, cx, cy, radius, profile, need, bandTop, bandBottom,
                     [=](uint32_t tap) { return levelOf(tap, alpha, 256u); });
        else
            blitWith(sink, fb, left, right - 1, cx, cy, radius, profile, need, bandTop, bandBottom,
                     [=](uint32_t tap) { return levelOf(tap, alpha, 1024u); });
    }
}
