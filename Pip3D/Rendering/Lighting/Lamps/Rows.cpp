#include "Core/Display.hpp"
#include "Rendering/Lighting/Lamps/Shared.hpp"

namespace pip3D::detail::lamps
{
    namespace
    {
        constexpr int kChunk = 64;

        PIP3D_FORCE_INLINE void levels(const uint16_t *__restrict__ zb, uint16_t *__restrict__ out,
                                       int n, Run &run, const Prep &s)
        {
            float a = run.a, b = run.b, db = run.db;
            const float da = run.da, ddb = run.ddb, e0 = run.e0;
            const uint32_t *__restrict__ zp = reinterpret_cast<const uint32_t *>(zb);
            const ZDecode units;

#pragma GCC unroll 1
            for (int i = 0; i < n; i += 2)
            {
                const uint32_t pair = zp[i >> 1];
                const uint32_t d0 = units(pair);
                const uint32_t d1 = units(pair >> 16);

                float q0, q1;
                fastReciprocal2(static_cast<float>(d0), static_cast<float>(d1), q0, q1);

                const float a1 = a + da;
                const float b1 = b + db, db1 = db + ddb;
                const float t0 = a - q0 * b;
                const float t1 = a1 - q1 * b1;
                out[i] = static_cast<uint16_t>(shapeLevel(e0 + q0 * t0, s.invPower, s.peak));
                out[i + 1] = static_cast<uint16_t>(shapeLevel(e0 + q1 * t1, s.invPower, s.peak));

                a = a1 + da;
                b = b1 + db1;
                db = db1 + ddb;
            }

            run.a = a;
            run.b = b;
            run.db = db;
        }

        PIP3D_FORCE_INLINE void spotLevels(const uint16_t *__restrict__ zb, uint16_t *__restrict__ out,
                                           int n, Run &run, const Prep &s)
        {
            float a = run.a, b = run.b, db = run.db, aq = run.aq;
            const float da = run.da, ddb = run.ddb, e0 = run.e0, daq = run.daq;
            const float ac0 = s.ac0, range2 = s.range2, ki = s.ki, cos2 = s.cos2, invRamp = s.invRamp;
            const float minDist2 = range2 * 1e-5f;
            const ZDecode units;

#pragma GCC unroll 1
            for (int i = 0; i < n; i += 4)
            {
                const uint32_t d0 = units(zb[i]);
                const uint32_t d1 = units(zb[i + 1]);
                const uint32_t d2 = units(zb[i + 2]);
                const uint32_t d3 = units(zb[i + 3]);

                float q0, q1, q2, q3;
                fastReciprocal4(static_cast<float>(d0), static_cast<float>(d1),
                                static_cast<float>(d2), static_cast<float>(d3), q0, q1, q2, q3);

                const float a1 = a + da, a2 = a1 + da, a3 = a2 + da;
                const float b1 = b + db, db1 = db + ddb;
                const float b2 = b1 + db1, db2 = db1 + ddb;
                const float b3 = b2 + db2, db3 = db2 + ddb;
                const float p1 = aq + daq, p2 = p1 + daq, p3 = p2 + daq;

                const float e[4] = {e0 + q0 * (a - q0 * b), e0 + q1 * (a1 - q1 * b1),
                                    e0 + q2 * (a2 - q2 * b2), e0 + q3 * (a3 - q3 * b3)};
                const float ax[4] = {q0 * aq - ac0, q1 * p1 - ac0, q2 * p2 - ac0, q3 * p3 - ac0};

                float h[4];
                for (int k = 0; k < 4; ++k)
                    h[k] = std::max(range2 * (1.0f - e[k] * ki), minDist2);
                float r0, r1, r2, r3;
                fastReciprocal4(h[0], h[1], h[2], h[3], r0, r1, r2, r3);
                const float r[4] = {r0, r1, r2, r3};

                for (int k = 0; k < 4; ++k)
                {
                    const int fi = ax[k] > 0.0f ? shapeCone((ax[k] * ax[k] * r[k] - cos2) * invRamp) : 0;
                    out[i + k] = static_cast<uint16_t>((shapeLevel(e[k], s.invPower, s.peak) * fi) >> 10);
                }

                a = a3 + da;
                b = b3 + db3;
                db = db3 + ddb;
                aq = p3 + daq;
            }

            run.a = a;
            run.b = b;
            run.db = db;
            run.aq = aq;
        }
    }

    bool rowSpan(const Pass &ps, const Prep &s, int ly, int &xL, int &xR)
    {
        constexpr int width = SURFACE_WIDTH;
        const float g = ps.g;
        const float v = static_cast<float>(ps.bandTop + ly) + 0.5f - ps.centerY;
        const float a0 = s.bgnb * v + s.bw;
        const float b0 = g * v * v + 1.0f;
        const float cx = ps.centerX - 0.5f;

        xL = 0;
        xR = width - 1;
        if (s.box)
        {
            xL = s.hl[ly] * 8;
            xR = s.hr[ly] * 8 + 7;
        }
        else if (!s.inside)
        {
            if (s.bounded)
            {
                const float c1 = 2.0f * a0 * s.ba1;
                const float c0 = a0 * a0 - b0 * s.bk0;
                const float disc = c1 * c1 - 4.0f * s.bc2 * c0;
                if (disc < 0.0f)
                    return false;
                const float root = fastSqrt(disc);
                const float inv = fastReciprocal(2.0f * s.bc2);
                if (a0 - s.ba1 * c1 * inv <= 0.0f)
                    return false;
                float u0 = (-c1 - root) * inv;
                float u1 = (-c1 + root) * inv;
                if (u0 > u1)
                    std::swap(u0, u1);
                xL = clampPx(u0 + cx - 1.0f, 0, width);
                xR = clampPx(u1 + cx + 2.0f, -1, width - 1);
            }
            else if (fabsf(s.ba1) < 1e-9f)
            {
                if (a0 <= 0.0f)
                    return false;
            }
            else
            {
                const float edge = -a0 * fastReciprocal(s.ba1) + cx;
                if (s.ba1 > 0.0f)
                    xL = clampPx(edge - 1.0f, 0, width);
                else
                    xR = clampPx(edge + 2.0f, -1, width - 1);
            }
        }
        if (xL > xR)
            return false;
        xL &= ~7;
        xR |= 7;
        return true;
    }

    void lampRows(const Pass &ps, const Prep &s, int part)
    {
        constexpr int width = SURFACE_WIDTH;
        const float g = ps.g;
        const float bStep = s.bScale * g;

        alignas(16) uint16_t lv[kChunk];
        const Prep *own = &s;
        const uint16_t (*k)[8] = ps.kOne[&s - ps.lamps];

        for (int ly = s.rowBeg + ((s.rowBeg ^ part) & 1); ly <= s.rowEnd; ly += 2)
        {
            int xL, xR;
            if (!rowSpan(ps, s, ly, xL, xR))
                continue;

            const float v = static_cast<float>(ps.bandTop + ly) + 0.5f - ps.centerY;
            const float a0 = s.gnb * v + s.w;
            const float b0 = g * v * v + 1.0f;
            const float u = static_cast<float>(xL) + 0.5f - ps.centerX;
            Run run;
            run.a = s.aScale * (a0 + s.a1 * u);
            run.da = s.aScale * s.a1;
            run.b = s.bScale * (b0 + g * u * u);
            run.db = bStep * (2.0f * u + 1.0f);
            run.ddb = 2.0f * bStep;
            run.e0 = s.e0;
            run.aq = s.sDy * v + s.sDz + s.sDx * u;
            run.daq = s.sDx;

            uint16_t *row = ps.band + ly * width;
            const uint16_t *zrow = ps.depth + ly * width;
            for (int x = xL; x <= xR; x += kChunk)
            {
                const int n = std::min(kChunk, xR - x + 1);
                if (s.spot)
                    spotLevels(zrow + x, lv, n, run, s);
                else
                    levels(zrow + x, lv, n, run, s);
                addLamps(ps, 1, row + x, lv, n, ps.bandTop + ly + ps.phase, k, &own);
            }
        }
    }
}
