#pragma once

#include <cstdint>
#include <utility>

#include "Core/Platform.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Simd/Environment/Water.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"

namespace pip3D
{
    namespace Rasterizer
    {
        using Simd::WaterRow;
        using Simd::WaterSpan;

        struct WaterTarget
        {
            uint16_t *frame;
            uint16_t *z;
            int32_t stride;
            int16_t rowLo, rowHi;
            int16_t minX, maxX;
            const WaterRow *rows;
        };

        namespace waterq
        {
            PIP3D_FORCE_INLINE int32_t s16(int32_t v) noexcept { return v < -32768 ? -32768 : (v > 32767 ? 32767 : v); }
            PIP3D_FORCE_INLINE int32_t lo16(int32_t v) noexcept { return static_cast<int16_t>(static_cast<uint16_t>(v)); }
            PIP3D_FORCE_INLINE int32_t mul(int32_t a, int32_t b, int sh) noexcept { return lo16((a * b) >> sh); }
            PIP3D_FORCE_INLINE int32_t mulu(int32_t a, int32_t b, int sh) noexcept
            {
                return lo16(static_cast<int32_t>((static_cast<uint32_t>(static_cast<uint16_t>(a)) *
                                                  static_cast<uint32_t>(static_cast<uint16_t>(b))) >>
                                                 sh));
            }
            PIP3D_FORCE_INLINE int32_t clampi(int32_t v, int32_t lo, int32_t hi) noexcept { return v < lo ? lo : (v > hi ? hi : v); }
            PIP3D_FORCE_INLINE int32_t tri(int32_t x, int32_t x0, uint16_t step) noexcept
            {
                const int32_t ph = mulu(s16(x + x0), step, 0);
                const int32_t n = s16(-ph);
                return ph > n ? ph : n;
            }
        }

        inline void waterSpanRef(uint16_t *fb, uint16_t *zb, const WaterRow &r, const WaterSpan &s) noexcept
        {
            using namespace waterq;
            const int g0 = s.xa & ~7, gLast = s.xb & ~7;
            int32_t ramp[8];
            for (int i = 0; i < 8; ++i)
                ramp[i] = lo16((s.dstep * i) >> 14);
            int32_t dp = s.depth + s.dstep * (g0 - s.xa);
            const bool glintRow = r.gly != WATER_NO_GLINT;
            for (int g = g0; g <= gLast; g += 8, dp += s.dstep * 8)
            {
                const bool glint = glintRow && g + 7 >= r.gxa && g <= r.gxb;
                const int32_t zg = lo16(dp >> 14);
                for (int i = 0; i < 8; ++i)
                {
                    const int x = g + i;
                    int32_t d = s16(zg + ramp[i]);
                    d = d < 0x7FFE ? d : 0x7FFE;
                    const int32_t zm = zb[x] & 0x7FFF;
                    if (!(d > zm && x > s.xa - 1 && s.xb + 1 > x))
                        continue;

                    const int32_t p0 = tri(x, r.x0[0], r.step[0]);
                    int64_t acc = static_cast<int64_t>(p0) * r.w[0] + 16384 * static_cast<int64_t>(r.bias);
                    int32_t sh = glint ? s16(r.hb + mul(p0, r.h[0], 15)) : 0;
                    const int32_t x1 = s16(x + mul(p0, r.kw, 15));
                    const auto add = [&](int slot, int32_t xs) -> int32_t {
                        const int32_t p = tri(xs, r.x0[slot], r.step[slot]);
                        acc += static_cast<int64_t>(p) * r.w[slot];
                        if (glint)
                            sh = s16(sh + mul(p, r.h[slot], 15));
                        return p;
                    };
                    if (r.waves)
                    {
                        const int32_t p1 = add(1, x1);
                        const int32_t x2 = s16(x1 + mul(p1, r.kw2, 15));
                        if (r.waves >= 5)
                            for (int k = 5; k <= 7; ++k)
                                add(k, x2);
                        const int top = r.waves < 4 ? r.waves : 4;
                        for (int k = 2; k <= top; ++k)
                            add(k, x1);
                    }
                    const int32_t tr = s16(static_cast<int32_t>(acc >> 15));
                    const int32_t t = clampi(s16(tr + 32), 0, 64);

                    const int32_t dith[3] = {r.dith[x & 3], r.dithg[x & 3], r.dith[x & 3]};
                    int32_t c[3];
                    for (int ch = 0; ch < 3; ++ch)
                        c[ch] = s16(mul(r.d[ch], t, 6) + s16(r.a[ch] + dith[ch]));

                    if (glint)
                    {
                        const int32_t eh = clampi(s16(mul(s16(x - r.gx), r.gk, 8) + sh), -255, 255);
                        const int32_t ev = clampi(s16(r.gly + mul(tr, r.gv, 8)), -255, 255);
                        const int32_t q = s16(mul(eh, eh, 8) + mul(ev, ev, 8));
                        int32_t lit = s16(256 - q);
                        lit = lit > 0 ? lit : 0;
                        lit = mul(lit, lit, 8);
                        lit = mul(lit, r.gi, 8);
                        for (int ch = 0; ch < 3; ++ch)
                        {
                            const int32_t v = s16(c[ch] + mul(r.sun[ch], lit, 8));
                            c[ch] = v < 2047 ? v : 2047;
                        }
                    }

                    if (r.deep > 0)
                    {
                        int32_t zmE = zm;
                        if (r.kr)
                        {
                            int32_t t = s16(r.knee - zm);
                            t = t > 0 ? t : 0;
                            const int32_t back = s16(r.knee - mul(t, r.kr, 15));
                            zmE = zm > back ? zm : back;
                        }
                        const int32_t zd = s16(d - zmE);
                        int32_t e = s16(r.deep - zd);
                        e = e > 0 ? e : 0;
                        e = mulu(e, r.mulq, 15);
                        e = mul(e, e, 6);
                        e = mul(e, r.fk, 6);
                        const uint32_t old = fb[x];
                        const int32_t o[3] = {mulu(static_cast<int32_t>(old & 0x1Fu), r.tint[0], 5),
                                              mulu(static_cast<int32_t>(old & 0x7E0u), r.tint[1], 11),
                                              mulu(static_cast<int32_t>(old & 0xF800u), r.tint[2], 16)};
                        for (int ch = 0; ch < 3; ++ch)
                            c[ch] = clampi(s16(c[ch] + mul(s16(o[ch] - r.body[ch]), e, 6)), 0, 2047);
                        if (r.foam > 0)
                        {
                            int32_t f = s16(r.foam - zd);
                            f = f > 0 ? f : 0;
                            f = mulu(f, r.mulf, 15);
                            f = mul(f, s16(t + 16), 6);
                            f = f < 64 ? f : 64;
                            for (int ch = 0; ch < 3; ++ch)
                                c[ch] = s16(c[ch] + mul(s16(r.foamc[ch] - c[ch]), f, 6));
                        }
                    }

                    fb[x] = static_cast<uint16_t>(mulu(c[2] & 0x7C0, 32768, 10) | (c[1] & 0x7E0) | mulu(c[0], 16, 10));
                    zb[x] = static_cast<uint16_t>(d | kZShadowFlag);
                }
            }
        }

        PIP3D_FORCE_INLINE void waterSpan(uint16_t *fb, uint16_t *zb, const WaterRow &r, const WaterSpan &s) noexcept
        {
#if PIP3D_SIMD
            Simd::waterKernel(fb, zb, r, s);
#else
            waterSpanRef(fb, zb, r, s);
#endif
        }

        PIP3D_FORCE_INLINE int ceilInt(float v) noexcept
        {
            const int i = static_cast<int>(v);
            return i + (v > static_cast<float>(i) ? 1 : 0);
        }

        struct WaterTri
        {
            float ax, ay, az;
            float bx, by, cy;
            float slopeLong, slopeTop, slopeLow;
            float dzdx, dzdy;
            float gain, bias;
            int32_t dstep;
            int16_t yLo, yHi;
        };
        static_assert(sizeof(WaterTri) == 60, "water triangle cache entry");

        template <class Sink>
        inline void prepareWater(Vector3 a, Vector3 b, Vector3 c, Sink &&sink) noexcept
        {
            const ZMap zm = zMapOf(a.z, b.z, c.z);
            if (zm.exact)
            {
                zSplit<Vector3, 0>(a, b, c, [&](const Vector3 &v0, const Vector3 &v1, const Vector3 &v2) { prepareWater(v0, v1, v2, sink); return true; });
                return;
            }
            if (a.y > b.y)
                std::swap(a, b);
            if (b.y > c.y)
                std::swap(b, c);
            if (a.y > b.y)
                std::swap(a, b);

            const float height = c.y - a.y;
            if (height < 1e-4f)
                return;

            const float ux = b.x - a.x, uy = b.y - a.y;
            const float vx = c.x - a.x, vy = c.y - a.y;
            const float det = ux * vy - vx * uy;
            if (det > -1e-6f && det < 1e-6f)
                return;
            const float inv = 1.0f / det;
            const float uz = b.z - a.z, vz = c.z - a.z;
            WaterTri t;
            t.dzdx = (uz * vy - vz * uy) * inv;
            t.dzdy = (ux * vz - vx * uz) * inv;
            t.slopeLong = (c.x - a.x) / height;
            t.slopeTop = uy > 1e-4f ? ux / uy : 0.0f;
            const float lower = c.y - b.y;
            t.slopeLow = lower > 1e-4f ? (c.x - b.x) / lower : 0.0f;
            t.ax = a.x;
            t.ay = a.y;
            t.az = a.z;
            t.bx = b.x;
            t.by = b.y;
            t.cy = c.y;
            t.gain = zm.gain;
            t.bias = zm.bias;
            t.dstep = static_cast<int32_t>(t.dzdx * zm.gain);
            const float lo = a.y - 1.0f, hi = c.y + 1.0f;
            t.yLo = static_cast<int16_t>(lo < -30000.0f ? -30000.0f : lo);
            t.yHi = static_cast<int16_t>(hi > 30000.0f ? 30000.0f : hi);
            sink(t);
        }

        inline void fillWaterTri(const WaterTarget &tg, const WaterTri &t, float bandTop) noexcept
        {
            const float ay = t.ay - bandTop, by = t.by - bandTop, cy = t.cy - bandTop;
            int y0 = ceilInt(ay - 0.5f);
            int y1 = ceilInt(cy - 0.5f);
            y0 = y0 < tg.rowLo ? tg.rowLo : y0;
            y1 = y1 > tg.rowHi + 1 ? tg.rowHi + 1 : y1;
            if (y0 >= y1)
                return;

            const float lowX = static_cast<float>(tg.minX) - 1.0f;
            const float highX = static_cast<float>(tg.maxX) + 1.0f;
            const float yFirst = static_cast<float>(y0) + 0.5f;
            float xl = t.ax + t.slopeLong * (yFirst - ay);
            float xrTop = t.ax + t.slopeTop * (yFirst - ay);
            float xrLow = t.bx + t.slopeLow * (yFirst - by);

            for (int y = y0; y < y1; ++y, xl += t.slopeLong, xrTop += t.slopeTop, xrLow += t.slopeLow)
            {
                const WaterRow &row = tg.rows[y - tg.rowLo];
                if (!row.live)
                    continue;
                const float yc = static_cast<float>(y) + 0.5f;
                float lo = xl, hi = yc < by ? xrTop : xrLow;
                if (lo > hi)
                    std::swap(lo, hi);
                lo = lo < lowX ? lowX : (lo > highX ? highX : lo);
                hi = hi < lowX ? lowX : (hi > highX ? highX : hi);

                int xa = ceilInt(lo - 0.5f);
                int xb = ceilInt(hi - 0.5f) - 1;
                xa = xa < tg.minX ? tg.minX : xa;
                xb = xb >= tg.maxX ? tg.maxX - 1 : xb;
                if (xa > xb)
                    continue;

                const float z = t.az + (static_cast<float>(xa) + 0.5f - t.ax) * t.dzdx + (yc - ay) * t.dzdy;
                const WaterSpan span{static_cast<int16_t>(xa), static_cast<int16_t>(xb),
                                     static_cast<int32_t>(z * t.gain + t.bias), t.dstep};
                const int32_t at = static_cast<int32_t>(y) * tg.stride;
                waterSpan(tg.frame + at, tg.z + at, row, span);
            }
        }
    }
}
