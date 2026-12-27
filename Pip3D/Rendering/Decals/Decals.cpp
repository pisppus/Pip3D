#pragma GCC optimize("Os")

#include <cmath>
#include <cstring>

#include "Rendering/Decals/Shared.hpp"

#include "Core/Display.hpp"
#include "Core/Jobs.hpp"
#include "Core/Mem.hpp"
#include "Math/FastMath.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Lighting/Shading/Kernel.hpp"
#include "Rendering/Simd/Rasterizer/Decal.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    using detail::decals::Look;
    using detail::decals::Slot;

    namespace
    {
        constexpr uint16_t kMaxCapacity = 128;
        constexpr int kThreadedPixels = 600;
        constexpr float kHullArea = 700.0f;
        constexpr float kOutlineGain = 500.0f;

        PIP3D_FORCE_INLINE uint32_t next(uint32_t &s)
        {
            s ^= s << 13;
            s ^= s >> 17;
            s ^= s << 5;
            return s;
        }

        void extents(const float *x, const float *y, int n, float &x0, float &x1, float &y0, float &y1)
        {
            x0 = x1 = x[0];
            y0 = y1 = y[0];
            for (int i = 1; i < n; ++i)
            {
                x0 = x[i] < x0 ? x[i] : x0;
                x1 = x[i] > x1 ? x[i] : x1;
                y0 = y[i] < y0 ? y[i] : y0;
                y1 = y[i] > y1 ? y[i] : y1;
            }
        }

        __attribute__((noinline, optimize("O2", "no-unroll-loops"))) int octagon(const uint16_t *o, float n, float *u, float *v)
        {
            const float x0 = maxf(static_cast<float>(o[0]) - 2.0f, 0.0f), x1 = minf(static_cast<float>(o[1]) + 3.0f, n);
            const float y0 = maxf(static_cast<float>(o[2]) - 2.0f, 0.0f), y1 = minf(static_cast<float>(o[3]) + 3.0f, n);
            const float s0 = static_cast<float>(o[4]) - 2.0f, s1 = static_cast<float>(o[5]) + 4.0f;
            const float d0 = static_cast<float>(o[6]) - 2.0f - n, d1 = static_cast<float>(o[7]) + 4.0f - n;
            const float cu[8] = {maxf(s0 - y0, x0), minf(d1 + y0, x1), x1, x1, minf(s1 - y1, x1), maxf(d0 + y1, x0), x0, x0};
            const float cv[8] = {y0, y0, maxf(x1 - d1, y0), minf(s1 - x1, y1), y1, y1, minf(x0 - d0, y1), maxf(s0 - x0, y0)};
            int m = 0;
            for (int i = 0; i < 8; ++i)
                if (m == 0 || absf(cu[i] - u[m - 1]) + absf(cv[i] - v[m - 1]) > 1e-3f)
                {
                    u[m] = cu[i];
                    v[m++] = cv[i];
                }
            while (m > 1 && absf(u[m - 1] - u[0]) + absf(v[m - 1] - v[0]) <= 1e-3f)
                --m;
            return m;
        }

        __attribute__((noinline, optimize("O2", "no-unroll-loops"))) int clipPoly(float *u, float *v, int n, float a, float b, float c)
        {
            float ou[16], ov[16];
            int m = 0;
            for (int i = 0; i < n; ++i)
            {
                const int j = i + 1 == n ? 0 : i + 1;
                const float di = a * u[i] + b * v[i] - c, dj = a * u[j] + b * v[j] - c;
                if (di <= 0.0f)
                {
                    ou[m] = u[i];
                    ov[m++] = v[i];
                }
                if ((di < 0.0f) != (dj < 0.0f) && di != dj && m < 16)
                {
                    const float t = di * fastReciprocal(di - dj);
                    ou[m] = u[i] + (u[j] - u[i]) * t;
                    ov[m++] = v[i] + (v[j] - v[i]) * t;
                }
            }
            for (int i = 0; i < m; ++i)
            {
                u[i] = ou[i];
                v[i] = ov[i];
            }
            return m;
        }

        __attribute__((noinline, optimize("O2", "no-unroll-loops"))) int supportPoly(const float *mx, const float *my, int n, const float *fx, const float *fy, float *hx, float *hy)
        {
            float area = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const int j = i + 1 == n ? 0 : i + 1;
                area += mx[i] * my[j] - mx[j] * my[i];
            }
            const float sign = area < 0.0f ? -1.0f : 1.0f;
            float nx[8], ny[8], h[8];
            int e = 0;
            for (int i = 0; i < n; ++i)
            {
                const int j = i + 1 == n ? 0 : i + 1;
                const float ax = (my[j] - my[i]) * sign, ay = (mx[i] - mx[j]) * sign;
                if (ax * ax + ay * ay < 0.0625f || (e && (ax * ny[e - 1] - ay * nx[e - 1]) * sign > -1e-3f * (absf(ax) + absf(ay)) * (absf(nx[e - 1]) + absf(ny[e - 1]))))
                    continue;
                float best = -1e30f;
                for (int f = 0; f < 2; ++f)
                {
                    int k = i;
                    float top = ax * fx[2 * k + f] + ay * fy[2 * k + f];
                    for (int step = 1; step < n; step += n - 2)
                        for (int t = 1; t < n; ++t)
                        {
                            const int q = k + step >= n ? k + step - n : k + step;
                            const float val = ax * fx[2 * q + f] + ay * fy[2 * q + f];
                            if (!(val > top))
                                break;
                            k = q;
                            top = val;
                        }
                    best = maxf(top, best);
                }
                nx[e] = ax;
                ny[e] = ay;
                h[e++] = best;
            }
            if (e < 3 || area * sign < 1.0f)
                return 0;
            for (int i = 0; i < e; ++i)
            {
                const int a = i == 0 ? e - 1 : i - 1;
                const float det = nx[a] * ny[i] - ny[a] * nx[i];
                if (absf(det) < 1e-6f)
                    return 0;
                const float r = fastReciprocal(det);
                hx[i] = (h[a] * ny[i] - h[i] * ny[a]) * r;
                hy[i] = (nx[a] * h[i] - nx[i] * h[a]) * r;
            }
            bool ok = true;
            for (int i = 0; i < e && ok; ++i)
            {
                const int j = i + 1 == e ? 0 : i + 1;
                ok = ((hx[j] - hx[i]) * ny[i] - (hy[j] - hy[i]) * nx[i]) * sign <= 0.0f;
            }
            if (ok)
                return e;
            int m = 4;
            hx[0] = -1e5f, hy[0] = -1e5f, hx[1] = 1e5f, hy[1] = -1e5f, hx[2] = 1e5f, hy[2] = 1e5f, hx[3] = -1e5f, hy[3] = 1e5f;
            for (int i = 0; i < e && m >= 3; ++i)
                m = clipPoly(hx, hy, m, nx[i], ny[i], h[i]);
            return m;
        }

        __attribute__((noinline, optimize("O2", "no-unroll-loops"))) int shrinkHull(float *x, float *y, int n)
        {
            using detail::decals::kMaxHull;
            while (n > kMaxHull)
            {
                int best = -1;
                float bestArea = 1e30f, bestT = 0.0f;
                for (int i = 0; i < n; ++i)
                {
                    const int a = i == 0 ? n - 1 : i - 1, b = i, c = i + 1 == n ? 0 : i + 1, d = c + 1 == n ? 0 : c + 1;
                    const float ux = x[b] - x[a], uy = y[b] - y[a], wx = x[c] - x[d], wy = y[c] - y[d];
                    const float rx = x[c] - x[b], ry = y[c] - y[b];
                    const float den = ux * wy - uy * wx;
                    if (absf(den) < 1e-6f)
                        continue;
                    const float inv = fastReciprocal(den);
                    const float ru = rx * uy - ry * ux;
                    const float t = (rx * wy - ry * wx) * inv;
                    if (!(t > 0.0f && ru * inv > 0.0f))
                        continue;
                    const float area = absf(ru) * t;
                    if (area < bestArea)
                    {
                        bestArea = area;
                        best = i;
                        bestT = t;
                    }
                }
                if (best < 0)
                    return 0;
                const int a = best == 0 ? n - 1 : best - 1;
                x[best] += (x[best] - x[a]) * bestT;
                y[best] += (y[best] - y[a]) * bestT;
                const int gone = (best + 1) % n;
                for (int i = gone; i + 1 < n; ++i)
                {
                    x[i] = x[i + 1];
                    y[i] = y[i + 1];
                }
                --n;
            }
            return n;
        }

        PIP3D_FORCE_INLINE float unit(uint32_t &s) { return static_cast<float>(next(s) >> 8) * (1.0f / 16777216.0f); }

        PIP3D_FORCE_INLINE uint16_t q8(uint32_t c5, uint32_t max)
        {
            return static_cast<uint16_t>((c5 * 256u + max / 2u) / max);
        }

        PIP3D_FORCE_INLINE Vector3 toLocal(const AffineMatrix &a, const Vector3 &d)
        {
            const float *m = a.m;
            const float xx = m[0] * m[0] + m[1] * m[1] + m[2] * m[2];
            const float yy = m[3] * m[3] + m[4] * m[4] + m[5] * m[5];
            const float zz = m[6] * m[6] + m[7] * m[7] + m[8] * m[8];
            return Vector3((d.x * m[0] + d.y * m[1] + d.z * m[2]) * (xx > 1e-12f ? 1.0f / xx : 0.0f),
                           (d.x * m[3] + d.y * m[4] + d.z * m[5]) * (yy > 1e-12f ? 1.0f / yy : 0.0f),
                           (d.x * m[6] + d.y * m[7] + d.z * m[8]) * (zz > 1e-12f ? 1.0f / zz : 0.0f));
        }

        PIP3D_FORCE_INLINE Vector3 toWorld(const AffineMatrix &a, const Vector3 &v)
        {
            const float *m = a.m;
            return Vector3(v.x * m[0] + v.y * m[3] + v.z * m[6],
                           v.x * m[1] + v.y * m[4] + v.z * m[7],
                           v.x * m[2] + v.y * m[5] + v.z * m[8]);
        }

        PIP3D_FORCE_INLINE float dot3(const Vector3 &a, const Vector3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

        Decal make(const DecalMap &map, float size, Color tint, DecalMode mode, uint8_t alpha, uint8_t cells, float roll)
        {
            Decal d;
            d.map = &map;
            d.size = size;
            d.tint = tint;
            d.mode = mode;
            d.alpha = alpha;
            d.cells = cells;
            d.roll = roll;
            return d;
        }

        struct View
        {
            const ScreenProjector *p;
            const Frustum *frustum;
            float nearW, invA2, invB2;
            Vector3 A, B, W, eye;
            int viewL, viewT, viewR, viewB;
            Rasterizer::detail::FogMix fog;
            const Light *lights;
            int lightCount;
            const Slot *slots;
            Look *looks;
            uint16_t count;
        };

        bool look(const View &v, const Slot &s, Look &k)
        {
            using namespace detail::decals;
            const ScreenProjector &p = *v.p;
            const Frustum &frustum = *v.frustum;
            const float nearW = v.nearW, wScale = p.wScale, invA2 = v.invA2, invB2 = v.invB2;
            const Vector3 &A = v.A, &B = v.B, &W = v.W, &eye = v.eye;
            const int viewL = v.viewL, viewT = v.viewT, viewR = v.viewR, viewB = v.viewB;
            const Rasterizer::detail::FogMix &fog = v.fog;

            Vector3 c = s.pos, X = s.axis[0], Y = s.axis[1], Z = s.axis[2];
            if (s.anchor)
            {
                c = s.anchor->transformPoint(s.pos);
                X = toWorld(*s.anchor, X);
                Y = toWorld(*s.anchor, Y);
                Z = toWorld(*s.anchor, Z);
            }
            const float xx = X.lengthSquared(), yy = Y.lengthSquared(), zz = Z.lengthSquared();
            if (!(xx > 1e-12f && yy > 1e-12f && zz > 1e-12f))
                return false;

            const float hs = s.size * 0.5f;
            const float radius2 = hs * hs * (xx + yy) + s.half * s.half * zz;
            if (!frustum.testSphere(c, radius2 * fastInvSqrt(radius2)))
                return false;

            float fade = 1.0f;
            if (s.life > 0.0f)
            {
                const float left = s.life - s.age;
                const float span = s.life * 0.25f < 1.0f ? s.life * 0.25f : 1.0f;
                if (left < span)
                    fade = left / span;
            }

            Vector3 pts[8];
            float wv[8];
            for (int i = 0; i < 8; ++i)
            {
                pts[i] = c + X * ((i & 1) ? hs : -hs) + Y * ((i & 2) ? hs : -hs) + Z * ((i & 4) ? s.half : -s.half);
                wv[i] = p.wx * pts[i].x + p.wy * pts[i].y + p.wz * pts[i].z + p.wtx;
            }

            float px[16], py[16];
            int np = 0;
            const auto put = [&](const Vector3 &q) {
                const Vector3 sp = p.project(q);
                px[np] = sp.x;
                py[np] = sp.y;
                ++np;
            };
            for (int i = 0; i < 8; ++i)
                if (wv[i] >= nearW)
                    put(pts[i]);
            for (int i = 0; i < 8; ++i)
                for (int bit = 1; bit < 8; bit <<= 1)
                {
                    const int j = i | bit;
                    if (j == i || (wv[i] >= nearW) == (wv[j] >= nearW))
                        continue;
                    const float t = (nearW - wv[i]) / (wv[j] - wv[i]);
                    put(pts[i] + (pts[j] - pts[i]) * t);
                }
            if (np < 3)
                return false;

            float minX, maxX, minY, maxY;
            extents(px, py, np, minX, maxX, minY, maxY);
            if (!(maxX - minX >= 1.0f || maxY - minY >= 1.0f))
                return false;
            const float boxW = maxX - minX, boxH = maxY - minY;
            const int boxL = minX < viewL ? viewL : static_cast<int>(minX);
            const int boxR = maxX >= viewR ? viewR - 1 : static_cast<int>(maxX);
            const int boxT = minY < viewT ? viewT : static_cast<int>(minY);
            const int boxB = maxY >= viewB ? viewB - 1 : static_cast<int>(maxY);
            if (boxL > boxR || boxT > boxB)
                return false;

            const DecalMap &map = *s.map;
            const uint32_t side = map.side();
            const uint32_t cellN = side / s.cells;
            bool front = true;
            for (int i = 0; i < 8; ++i)
                front &= wv[i] >= nearW;
            float hx[16], hy[16];
            int hn = 0;
            bool outlined = false;
            if (front && map.bounds && map.bounds[0] == s.cells && boxW * boxH >= kHullArea)
            {
                const uint16_t *o = map.bounds + 1 + 8 * s.cell;
                if (o[0] > o[1])
                    return false;
                float u[8], v[8];
                int no = octagon(o, static_cast<float>(cellN), u, v);
                float inside = 0.0f;
                for (int i = 0; i < no; ++i)
                {
                    const int j = i + 1 == no ? 0 : i + 1;
                    inside += u[i] * v[j] - u[j] * v[i];
                }
                if (boxW * boxH * (1.0f - absf(inside) * 0.5f / static_cast<float>(cellN * cellN)) < kOutlineGain)
                    no = 0;
                if (no >= 3)
                {
                    const float half = static_cast<float>(cellN) * 0.5f, unitL = s.size / static_cast<float>(cellN);
                    const float ac = dot3(A, c) + p.atx, bc = dot3(B, c) + p.bty, wc = dot3(W, c) + p.wtx;
                    const float aX = dot3(A, X) * unitL, bX = dot3(B, X) * unitL, wX = dot3(W, X) * unitL;
                    const float aY = dot3(A, Y) * unitL, bY = dot3(B, Y) * unitL, wY = dot3(W, Y) * unitL;
                    const float aZ = dot3(A, Z) * s.half, bZ = dot3(B, Z) * s.half, wZ = dot3(W, Z) * s.half;
                    float mx[8], my[8], fx[16], fy[16];
                    for (int i = 0; i < no; ++i)
                    {
                        const float du = u[i] - half, dv = half - v[i];
                        const float na = ac + aX * du + aY * dv, nb = bc + bX * du + bY * dv, nw = wc + wX * du + wY * dv;
                        const float r = fastReciprocal(nw), r0 = fastReciprocal(nw - wZ), r1 = fastReciprocal(nw + wZ);
                        mx[i] = na * r + p.centerX;
                        my[i] = nb * r + p.centerY;
                        fx[2 * i] = (na - aZ) * r0 + p.centerX;
                        fy[2 * i] = (nb - bZ) * r0 + p.centerY;
                        fx[2 * i + 1] = (na + aZ) * r1 + p.centerX;
                        fy[2 * i + 1] = (nb + bZ) * r1 + p.centerY;
                    }
                    hn = supportPoly(mx, my, no, fx, fy, hx, hy);
                    if (hn >= 3)
                    {
                        outlined = true;
                        extents(hx, hy, hn, minX, maxX, minY, maxY);
                    }
                }
            }
            const int left = minX < boxL ? boxL : static_cast<int>(minX);
            const int right = maxX > boxR ? boxR : static_cast<int>(maxX);
            const int top = minY < boxT ? boxT : static_cast<int>(minY);
            const int bottom = maxY > boxB ? boxB : static_cast<int>(maxY);
            if (left > right || top > bottom)
                return false;

            k.left = static_cast<int16_t>(left);
            k.right = static_cast<int16_t>(right);
            k.top = static_cast<int16_t>(top);
            k.bottom = static_cast<int16_t>(bottom);

            k.hn = 0;
            if ((maxX - minX) * (maxY - minY) < kHullArea || minX <= -kHullLimit || maxX >= kHullLimit || minY <= -kHullLimit || maxY >= kHullLimit)
                hn = 0;
            else if (!outlined)
            {
                int order[16];
                for (int i = 0; i < np; ++i)
                {
                    int j = i;
                    for (; j > 0 && (px[order[j - 1]] > px[i] || (px[order[j - 1]] == px[i] && py[order[j - 1]] > py[i])); --j)
                        order[j] = order[j - 1];
                    order[j] = i;
                }
                int hull[34];
                const auto cross = [&](int o, int a, int b) {
                    return (px[a] - px[o]) * (py[b] - py[o]) - (py[a] - py[o]) * (px[b] - px[o]);
                };
                for (int i = 0; i < np; ++i)
                {
                    while (hn >= 2 && cross(hull[hn - 2], hull[hn - 1], order[i]) <= 0.0f)
                        --hn;
                    hull[hn++] = order[i];
                }
                for (int i = np - 2, lower = hn + 1; i >= 0; --i)
                {
                    while (hn >= lower && cross(hull[hn - 2], hull[hn - 1], order[i]) <= 0.0f)
                        --hn;
                    hull[hn++] = order[i];
                }
                --hn;
                for (int i = 0; i < hn; ++i)
                {
                    hx[i] = px[hull[i]];
                    hy[i] = py[hull[i]];
                }
            }
            hn = hn > kMaxHull ? shrinkHull(hx, hy, hn) : hn;
            if (hn >= 3)
            {
                k.hn = static_cast<uint8_t>(hn);
                for (int i = 0; i < hn; ++i)
                {
                    k.hull[i][0] = static_cast<int16_t>(hx[i] * kHullScale);
                    k.hull[i][1] = static_cast<int16_t>(hy[i] * kHullScale);
                }
            }

            const float tex = static_cast<float>(cellN);
            const float kx = tex / s.size / xx, ky = tex / s.size / yy, kz = 1.0f / (s.half * zz);
            const Vector3 Mx = X * kx, My = Y * -ky, Mz = Z * kz;
            const Vector3 d = eye - c;
            k.t[0] = (tex * 0.5f + dot3(Mx, d)) * 256.0f;
            k.t[1] = (tex * 0.5f + dot3(My, d)) * 256.0f;
            k.t[2] = dot3(Mz, d) * 16384.0f;
            const Vector3 M[3] = {Mx, My, Mz};
            const float wFar = wScale * g_zCurve.farK;
            for (int i = 0; i < 3; ++i)
            {
                const float wk = i == 2 ? wFar * 16384.0f : wFar * 256.0f;
                k.gu[i] = wk * dot3(M[i], A) * invA2;
                k.gv[i] = wk * dot3(M[i], B) * invB2;
                k.g0[i] = wk * dot3(M[i], W) - p.centerX * k.gu[i] - p.centerY * k.gv[i];
            }

            k.zLo = 0;
            k.zSpan = 0xFFFF;
            {
                float wLo = 1e30f, wHi = -1e30f;
                for (int i = 0; i < 8; ++i)
                {
                    wLo = wv[i] < wLo ? wv[i] : wLo;
                    wHi = wv[i] > wHi ? wv[i] : wHi;
                }
                if (front)
                {
                    const float scale = g_wBufferScale;
                    uint32_t lo = zCode(scale / (wHi > nearW ? wHi : nearW));
                    uint32_t hi = zCode(scale / (wLo > nearW ? wLo : nearW));
                    lo = lo > 2u ? lo - 2u : 0u;
                    hi = hi + 2u > kZDepthMax ? kZDepthMax : hi + 2u;
                    k.zLo = static_cast<uint16_t>(lo);
                    k.zSpan = static_cast<uint16_t>(hi - lo);
                }
            }

            k.tex = map.data;
            k.shift = map.shift;
            k.cellN = static_cast<uint16_t>(cellN);
            k.base = (static_cast<uint32_t>(s.cell / s.cells) * cellN << map.shift) + static_cast<uint32_t>(s.cell % s.cells) * cellN;
            k.key = map.key;
            k.color = map.color ? 1 : 0;
            k.smooth = !map.color && boxW > tex * 1.5f && boxH > tex * 1.5f ? 1 : 0;
            k.shade = (s.mode == static_cast<uint8_t>(DecalMode::Shade) && !map.color) ? 1 : 0;

            float strength = static_cast<float>(s.alpha) * (1.0f / 255.0f) * fade;
            if (fog.on)
            {
                const Vector3 sc = p.project(c);
                const uint32_t f8 = fog.level8(Rasterizer::detail::fogDepth(sc.z));
                strength *= static_cast<float>(Rasterizer::detail::kFogFull - f8) * (1.0f / 256.0f);
            }
            k.strength = static_cast<uint16_t>(strength * 256.0f);

            float fr = static_cast<float>(s.tr) * (1.0f / 256.0f);
            float fg = static_cast<float>(s.tg) * (1.0f / 256.0f);
            float fb = static_cast<float>(s.tb) * (1.0f / 256.0f);
            if (k.shade)
            {
                k.c[0] = s.tr;
                k.c[1] = s.tg;
                k.c[2] = s.tb;
            }
            else
            {
                if (s.lit)
                {
                    Vector3 nw = Z * fastInvSqrt(zz);
                    float lr, lg, lb;
                    ::pip3D::detail::shading::lambert(nw, v.lights, v.lightCount, fr, fg, fb, lr, lg, lb);
                    fr = lr > 1.0f ? 1.0f : (lr < 0.0f ? 0.0f : lr);
                    fg = lg > 1.0f ? 1.0f : (lg < 0.0f ? 0.0f : lg);
                    fb = lb > 1.0f ? 1.0f : (lb < 0.0f ? 0.0f : lb);
                }
                if (k.color)
                {
                    k.c[0] = static_cast<int32_t>(fr * 256.0f);
                    k.c[1] = static_cast<int32_t>(fg * 256.0f);
                    k.c[2] = static_cast<int32_t>(fb * 256.0f);
                }
                else
                {
                    k.c[0] = static_cast<int32_t>(fr * (31.0f * 65536.0f / 255.0f));
                    k.c[1] = static_cast<int32_t>(fg * (63.0f * 65536.0f / 255.0f));
                    k.c[2] = static_cast<int32_t>(fb * (31.0f * 65536.0f / 255.0f));
                }
            }
            k.fast = 0;
            if (front && (map.color ? map.data[k.base] == map.key : (map.data[k.base] >> 8) == 0) && k.zLo >= 1 && k.zSpan < 32000 && cellN * 16 <= 32000)
            {
                const ZCurve &zc = g_zCurve;
                const uint32_t lo = k.zLo, hi = static_cast<uint32_t>(k.zLo) + k.zSpan;
                const bool far = hi <= zc.kneeCodeI, nearSeg = lo > zc.kneeCodeI;
                if (far || nearSeg)
                {
                    const float sc = far ? 1.0f : zc.farK * zc.invNearK;
                    const float nb = far ? 0.0f : zc.nearBias;
                    const uint32_t cc = (lo + hi) >> 1;
                    const float ceqc = (static_cast<float>(cc) - nb) * sc;
                    const float dLo = (static_cast<float>(lo) - nb) * sc - ceqc, dHi = (static_cast<float>(hi) - nb) * sc - ceqc;
                    const float u = (dHi > -dLo ? dHi : -dLo) / ceqc;
                    int sx = 0;
                    while (sx < 15 && static_cast<float>(2u << sx) * sc <= ceqc * 0.9999f)
                        ++sx;
                    if (ceqc > 16.0f && u <= 0.3f && sx >= 3)
                    {
                        const float kxf = 32768.0f * static_cast<float>(1u << sx) * sc / ceqc;
                        int n = 2;
                        float pw = u * u * u;
                        while (n < 9 && pw > 2e-5f)
                        {
                            ++n;
                            pw *= u;
                        }
                        const float rc = 1.0f / ceqc;
                        constexpr float sg[3] = {1.0f / 16.0f, 1.0f / 16.0f, 0.25f};
                        const float xs[2] = {static_cast<float>(boxL), static_cast<float>(boxR + 1)};
                        const float ys[2] = {static_cast<float>(boxT), static_cast<float>(boxB + 1)};
                        bool ok = kxf <= 32767.0f;
                        int e[3] = {0, 0, 0};
                        for (int c = 0; c < 3 && ok; ++c)
                        {
                            float mo = 0.0f, mb = 0.0f;
                            for (int a = 0; a < 2; ++a)
                                for (int b = 0; b < 2; ++b)
                                {
                                    const float ak = k.g0[c] + xs[a] * k.gu[c] + ys[b] * k.gv[c];
                                    const float off = sg[c] * rc * ak;
                                    const float bv = sg[c] * k.t[c] + off;
                                    mo = maxf(absf(off), mo);
                                    mb = maxf(absf(bv), mb);
                                }
                            while (e[c] < 13 && mo * fastPow2(-e[c]) > 30000.0f)
                                ++e[c];
                            ok = e[c] < 13 && mb < 24000.0f;
                        }
                        if (ok)
                        {
                            k.fast = 1;
                            k.fn = static_cast<uint8_t>(n);
                            k.fsx = static_cast<uint8_t>(sx);
                            k.fcc = static_cast<int16_t>(cc);
                            k.fkx = static_cast<int16_t>(kxf + 0.5f);
                            k.fRc = rc;
                            for (int c = 0; c < 3; ++c)
                                k.fsar[c] = static_cast<uint8_t>(15 - e[c]);
                        }
                    }
                }
            }
            return true;
        }

        void prepareSome(void *data, int part)
        {
            const View &v = *static_cast<const View *>(data);
            const int step = part < 0 ? 1 : 2;
            for (int i = part < 0 ? 0 : part; i < v.count; i += step)
                v.looks[i].live = look(v, v.slots[i], v.looks[i]) ? 1 : 0;
        }
    }

    Decal bullet(float size) { return make(bulletMap, size, WHITE, DecalMode::Paint, 255, 1, -1.0f); }
    Decal blood(float size) { return make(bloodMap, size, rgb(150, 12, 10), DecalMode::Paint, 235, 2, -1.0f); }
    Decal scorch(float size) { return make(scorchMap, size, rgb(38, 34, 30), DecalMode::Shade, 255, 1, -1.0f); }
    Decal splat(const Color &color, float size) { return make(splatMap, size, color, DecalMode::Paint, 255, 2, -1.0f); }

    Decals::Decals(uint16_t capacity)
    {
        if (capacity == 0)
            return;
        if (capacity > kMaxCapacity)
            capacity = kMaxCapacity;
        slots_ = static_cast<Slot *>(memAlloc(sizeof(Slot) * capacity, 16));
        looks_ = static_cast<Look *>(memAlloc(sizeof(Look) * capacity, 16));
        if (slots_ && looks_)
            capacity_ = capacity;
    }

    Decals::~Decals()
    {
        memFree(slots_);
        memFree(looks_);
    }

    void Decals::clear()
    {
        count_ = 0;
        visible_ = 0;
    }

    void Decals::clear(const AffineMatrix *anchor)
    {
        uint16_t kept = 0;
        for (uint16_t i = 0; i < count_; ++i)
            if (slots_[i].anchor != anchor)
                slots_[kept++] = slots_[i];
        count_ = kept;
        visible_ = 0;
    }

    bool Decals::add(const RaycastHit &hit, const Decal &style)
    {
        return hit.hit && add(hit.point, hit.normal, style);
    }

    bool Decals::add(const Vector3 &pos, const Vector3 &normal, const Decal &style)
    {
        if (!capacity_ || !style.map || !style.map->data || !(style.size > 0.0f))
            return false;
        const float len2 = normal.lengthSquared();
        if (!(len2 > 1e-10f))
            return false;
        const Vector3 n = normal * fastInvSqrt(len2);

        const Vector3 ref = (n.y > 0.97f || n.y < -0.97f) ? Vector3(0.0f, 0.0f, 1.0f) : Vector3(0.0f, 1.0f, 0.0f);
        Vector3 up = ref - n * dot3(ref, n);
        up = up * fastInvSqrt(up.lengthSquared());
        Vector3 right = up.cross(n);

        const float roll = style.roll < 0.0f ? unit(seed_) * 360.0f : style.roll;
        float sn, cs;
        fastSinCos(roll * kDegToRad, sn, cs);
        Vector3 ax = right * cs + up * sn;
        Vector3 ay = up * cs - right * sn;
        Vector3 az = n;
        Vector3 p = pos;

        if (style.anchor)
        {
            p = toLocal(*style.anchor, pos - style.anchor->pos);
            ax = toLocal(*style.anchor, ax);
            ay = toLocal(*style.anchor, ay);
            az = toLocal(*style.anchor, az);
            const float lx = ax.lengthSquared(), ly = ay.lengthSquared(), lz = az.lengthSquared();
            if (!(lx > 1e-12f && ly > 1e-12f && lz > 1e-12f))
                return false;
            ax = ax * fastInvSqrt(lx);
            ay = ay * fastInvSqrt(ly);
            az = az * fastInvSqrt(lz);
        }

        if (count_ == capacity_)
        {
            std::memmove(slots_, slots_ + 1, sizeof(Slot) * (capacity_ - 1));
            --count_;
        }
        Slot &s = slots_[count_++];
        s.pos = p;
        s.axis[0] = ax;
        s.axis[1] = ay;
        s.axis[2] = az;
        s.map = style.map;
        s.anchor = style.anchor;
        s.size = style.size;
        s.half = (style.depth > 0.0f ? style.depth : style.size * 0.7f) * 0.5f;
        s.life = style.life;
        s.age = 0.0f;
        const uint32_t c = style.tint.rgb565;
        s.tr = q8((c >> 11) & 0x1Fu, 31u);
        s.tg = q8((c >> 5) & 0x3Fu, 63u);
        s.tb = q8(c & 0x1Fu, 31u);
        s.alpha = style.alpha;
        s.mode = static_cast<uint8_t>(style.mode);
        uint8_t cells = style.cells < 1 ? 1 : (style.cells > 8 ? 8 : style.cells);
        while (cells & (cells - 1))
            --cells;
        s.cells = cells;
        s.cell = style.cell < cells * cells ? style.cell : static_cast<uint8_t>(next(seed_) % (cells * cells));
        s.lit = style.lit ? 1 : 0;
        return true;
    }

    void Decals::update(float dt)
    {
        for (uint16_t i = 0; i < count_;)
        {
            Slot &s = slots_[i];
            if (s.life > 0.0f)
            {
                s.age += dt;
                if (s.age >= s.life)
                {
                    std::memmove(&s, &s + 1, sizeof(Slot) * (count_ - i - 1));
                    --count_;
                    continue;
                }
            }
            ++i;
        }
    }

    void Decals::prepare(Renderer &r)
    {
        using namespace detail::decals;
        visible_ = 0;
        if (!count_)
            return;

        View v;
        const ScreenProjector &p = r.getProjector();
        const Viewport &vp = r.getViewport();
        v.p = &p;
        v.frustum = &r.getFrustum();
        v.nearW = r.getCamera().zNear;
        v.A = Vector3(p.ax, p.ay, p.az);
        v.B = Vector3(p.bx, p.by, p.bz);
        v.W = Vector3(p.wx, p.wy, p.wz);
        v.invA2 = fastReciprocal(dot3(v.A, v.A));
        v.invB2 = fastReciprocal(dot3(v.B, v.B));
        const float invW2 = fastReciprocal(dot3(v.W, v.W));
        v.eye = (v.A * (p.atx * v.invA2) + v.B * (p.bty * v.invB2) + v.W * (p.wtx * invW2)) * -1.0f;
        v.viewL = vp.x;
        v.viewT = vp.y;
        v.viewR = vp.x + vp.width;
        v.viewB = vp.y + vp.height;
        v.fog = Rasterizer::detail::FogMix::now();
        v.lights = r.getLights();
        v.lightCount = r.getLightCount();
        v.slots = slots_;
        v.looks = looks_;
        v.count = count_;

        if (count_ >= 2)
            detail::JobSystem::runTwo(prepareSome, &v);
        else
            prepareSome(&v, -1);
        for (uint16_t i = 0; i < count_; ++i)
            if (looks_[i].live)
            {
                if (i != visible_)
                    std::memcpy(&looks_[visible_], &looks_[i], sizeof(Look));
                ++visible_;
            }
    }

    void Decals::draw(Renderer &r)
    {
        using namespace detail::decals;
        if (!visible_)
            return;
        const int bandTop = g_bandOffsetY;
        const int bandBottom = bandTop + g_bandHeight;
        uint8_t list[kMaxCapacity];
        int n = 0;
        int cost = 0;
        for (uint16_t i = 0; i < visible_; ++i)
        {
            const Look &k = looks_[i];
            if (k.bottom < bandTop || k.top >= bandBottom)
                continue;
            const int y0 = k.top > bandTop ? k.top : bandTop;
            const int y1 = k.bottom < bandBottom - 1 ? k.bottom : bandBottom - 1;
            cost += (y1 - y0 + 1) * (k.right - k.left + 1);
            list[n++] = static_cast<uint8_t>(i);
        }
        if (!n)
            return;

        Pass ps;
        ps.looks = looks_;
        ps.list = list;
        ps.count = n;
        ps.band = r.getFrameBuffer();
        ps.depth = r.getZBuffer().data();
        ps.bandTop = bandTop;
        if (cost >= kThreadedPixels)
            detail::JobSystem::runTwo(paintPart, &ps);
        else
            paintPart(&ps, -1);
    }
}

namespace pip3D
{
    void Renderer::applyDecals()
    {
        if (!decals_ || decals_->count() == 0)
            return;
        if (firstBandOfFrame())
            decals_->prepare(*this);
        clearPendingBandBackground();
        decals_->draw(*this);
    }
}
