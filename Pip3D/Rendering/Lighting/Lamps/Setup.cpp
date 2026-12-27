#include "Core/Display.hpp"
#include "Core/Jobs.hpp"
#include "Core/Mem.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Rendering/Lighting/Lamps/Shared.hpp"
#include "Rendering/Lighting/Lamps/Lamps.hpp"

namespace pip3D::detail
{
    namespace
    {
        using namespace lamps;
        constexpr int kThreadedPixels = 2500;
        constexpr int kGridPixels = 1500;
        constexpr int kHullPoints = 18;
        constexpr int kHulls = 8;
        constexpr float kAlbedoGain = 3.0f;
        constexpr float kWindowRamp = 6.0f;

        struct Hull
        {
            uint32_t key;
            float x[kHullPoints], y[kHullPoints];
            int n;
            bool valid;
        };

        struct Context
        {
            Pass pass;
            Scratch scratch[2];
            Hull hull[kHulls];
            Prism prism[kBatch];
            float albedo;
            alignas(16) uint16_t surface[kAlbedoRows][8];
        };
        Context *g_context = nullptr;
        Context *context()
        {
            if (!g_context)
            {
                g_context = static_cast<Context *>(memAlloc(sizeof(Context), 16));
                if (g_context)
                {
                    for (Hull &h : g_context->hull)
                        h.valid = false;
                    g_context->albedo = -1.0f;
                }
            }
            return g_context;
        }

        struct ConeTrig
        {
            float angle, soft, co, ci, c1, s1, s2;
        };

        const ConeTrig &coneTrig(float angle, float soft)
        {
            static ConeTrig memo[4] = {};
            static int next = 0;
            for (const ConeTrig &t : memo)
                if (t.angle == angle && t.soft == soft)
                    return t;
            ConeTrig &t = memo[next];
            next = (next + 1) & 3;
            const float outer = angle * kDegToRad;
            const float inner = angle * (1.0f - std::clamp(soft, 0.02f, 1.0f)) * kDegToRad;
            t.angle = angle;
            t.soft = soft;
            t.co = cosf(outer);
            t.ci = cosf(inner);
            t.c1 = cosf(outer * 0.5f);
            t.s1 = sinf(outer * 0.5f);
            t.s2 = sinf(outer);
            return t;
        }

        void closeHull(Hull &h, const float *hx, const float *hy, int np)
        {
            h.n = 0;
            if (np < 3)
                return;
            int order[kHullPoints];
            for (int i = 0; i < np; ++i)
                order[i] = i;
            for (int i = 1; i < np; ++i)
                for (int j = i; j > 0 && hx[order[j]] < hx[order[j - 1]]; --j)
                    std::swap(order[j], order[j - 1]);

            int chain[2 * kHullPoints + 2];
            int hn = 0;
            const auto cross = [&](int o, int a, int b) { return (hx[a] - hx[o]) * (hy[b] - hy[o]) - (hy[a] - hy[o]) * (hx[b] - hx[o]); };
            for (int i = 0; i < np; ++i)
            {
                while (hn >= 2 && cross(chain[hn - 2], chain[hn - 1], order[i]) <= 0.0f)
                    --hn;
                chain[hn++] = order[i];
            }
            for (int i = np - 2, lower = hn + 1; i >= 0; --i)
            {
                while (hn >= lower && cross(chain[hn - 2], chain[hn - 1], order[i]) <= 0.0f)
                    --hn;
                chain[hn++] = order[i];
            }
            --hn;
            for (int i = 0; i < hn; ++i)
            {
                h.x[i] = hx[chain[i]];
                h.y[i] = hy[chain[i]];
            }
            h.n = hn;
        }

        void buildBoxHull(Hull &h, const Vector3 (&corner)[8], const ScreenProjector &p, float zNear)
        {
            float X[8], Y[8], W[8];
            for (int i = 0; i < 8; ++i)
            {
                const Vector3 &q = corner[i];
                X[i] = p.ax * q.x + p.ay * q.y + p.az * q.z + p.atx;
                Y[i] = p.bx * q.x + p.by * q.y + p.bz * q.z + p.bty;
                W[i] = p.wx * q.x + p.wy * q.y + p.wz * q.z + p.wtx;
            }
            const float front = zNear * 1.01f;
            float hx[kHullPoints], hy[kHullPoints];
            int np = 0;
            const auto put = [&](float x, float y, float w) {
                const float inv = fastReciprocal(w);
                hx[np] = x * inv + p.centerX;
                hy[np] = y * inv + p.centerY;
                ++np;
            };
            for (int i = 0; i < 8; ++i)
            {
                if (W[i] >= front)
                    put(X[i], Y[i], W[i]);
                for (int bit = 1; bit < 8; bit <<= 1)
                {
                    const int j = i | bit;
                    if (j == i || (W[i] >= front) == (W[j] >= front))
                        continue;
                    const float t = (front - W[i]) * fastReciprocal(W[j] - W[i]);
                    put(X[i] + (X[j] - X[i]) * t, Y[i] + (Y[j] - Y[i]) * t, front);
                }
            }
            closeHull(h, hx, hy, np);
        }

        template <int N>
        bool cachedHull(Context &cx, int index, const float (&input)[N], const ScreenProjector &p, float zNear, Hull *&h)
        {
            const float view[15] = {p.ax, p.ay, p.az, p.atx, p.bx, p.by, p.bz, p.bty, p.wx, p.wy, p.wz, p.wtx,
                                    p.centerX, p.centerY, zNear};
            uint32_t key = 2166136261u;
            const auto mix = [&](const float *v, int n) {
                for (int i = 0; i < n; ++i)
                {
                    uint32_t word;
                    __builtin_memcpy(&word, v + i, sizeof(word));
                    key = (key ^ word) * 16777619u;
                }
            };
            mix(input, N);
            mix(view, 15);
            h = &cx.hull[index % kHulls];
            if (h->valid && h->key == key)
                return true;
            h->key = key;
            h->valid = true;
            return false;
        }

        void buildHull(Hull &h, const Lamp &lamp, const Vector3 &axis, float angle, const ScreenProjector &p, float zNear)
        {
            static constexpr float kRing[8][2] = {{1.0f, 0.0f}, {0.7071f, 0.7071f}, {0.0f, 1.0f}, {-0.7071f, 0.7071f}, {-1.0f, 0.0f}, {-0.7071f, -0.7071f}, {0.0f, -1.0f}, {0.7071f, -0.7071f}};
            const Vector3 &c = lamp.position;
            const float range = lamp.range;
            const Vector3 up = fabsf(axis.y) < 0.9f ? Vector3(0.0f, 1.0f, 0.0f) : Vector3(1.0f, 0.0f, 0.0f);
            Vector3 e1 = axis.cross(up);
            e1.normalize();
            const Vector3 e2 = axis.cross(e1);
            const ConeTrig &trig = coneTrig(angle, lamp.soft);

            float hx[kHullPoints], hy[kHullPoints];
            int np = 0;
            bool ok = true;
            const auto addPoint = [&](const Vector3 &q) {
                const float w = p.wx * q.x + p.wy * q.y + p.wz * q.z + p.wtx;
                if (w < zNear * 1.01f)
                {
                    ok = false;
                    return;
                }
                const float inv = fastReciprocal(w);
                hx[np] = (p.ax * q.x + p.ay * q.y + p.az * q.z + p.atx) * inv + p.centerX;
                hy[np] = (p.bx * q.x + p.by * q.y + p.bz * q.z + p.bty) * inv + p.centerY;
                ++np;
            };
            addPoint(c);
            addPoint(c + axis * range);
            for (int ring = 1; ring <= 2 && ok; ++ring)
            {
                const Vector3 center = c + axis * (range * (ring == 1 ? trig.c1 : trig.co));
                const float radius = range * (ring == 1 ? trig.s1 : trig.s2);
                for (int k = 0; k < 8; ++k)
                    addPoint(center + e1 * (radius * kRing[k][0]) + e2 * (radius * kRing[k][1]));
            }
            h.n = 0;
            if (ok)
                closeHull(h, hx, hy, np);
        }

        const Hull &coneHull(Context &cx, int index, const Lamp &lamp, const Vector3 &axis, float angle,
                             const ScreenProjector &p, float zNear)
        {
            const float input[8] = {lamp.position.x, lamp.position.y, lamp.position.z, axis.x, axis.y, axis.z,
                                    lamp.range, angle};
            Hull *h;
            if (!cachedHull(cx, index, input, p, zNear, h))
                buildHull(*h, lamp, axis, angle, p, zNear);
            return *h;
        }

        bool cutHull(const Hull &h, int bandTop, Prep &s)
        {
            constexpr int width = SURFACE_WIDTH;
            constexpr int bandRows = SCREEN_BAND_HEIGHT;

            float lo[bandRows], hi[bandRows];
            for (int ly = 0; ly < bandRows; ++ly)
            {
                lo[ly] = 1e9f;
                hi[ly] = -1e9f;
            }
            const float top = static_cast<float>(bandTop);
            for (int e = 0; e < h.n; ++e)
            {
                const int next = e + 1 == h.n ? 0 : e + 1;
                const float x1 = h.x[e], y1 = h.y[e], x2 = h.x[next], y2 = h.y[next];
                const float dy = y2 - y1;
                const bool level = fabsf(dy) < 1e-6f;
                const float inv = level ? 0.0f : fastReciprocal(dy);
                const int rowA = clampPx(minf(y1, y2) - top - 1.5f, 0, bandRows);
                const int rowB = clampPx(maxf(y1, y2) - top + 1.5f, -1, bandRows - 1);
                for (int ly = rowA; ly <= rowB; ++ly)
                {
                    const float yc = static_cast<float>(bandTop + ly) + 0.5f;
                    if ((yc < y1 && yc < y2) || (yc > y1 && yc > y2))
                        continue;
                    if (level)
                    {
                        lo[ly] = minf(lo[ly], minf(x1, x2));
                        hi[ly] = maxf(hi[ly], maxf(x1, x2));
                    }
                    else
                    {
                        const float x = x1 + (yc - y1) * (x2 - x1) * inv;
                        lo[ly] = minf(lo[ly], x);
                        hi[ly] = maxf(hi[ly], x);
                    }
                }
            }

            int first = bandRows, last = -1;
            for (int ly = 0; ly < bandRows; ++ly)
            {
                s.hl[ly] = 1;
                s.hr[ly] = 0;
                if (lo[ly] > hi[ly])
                    continue;
                const int l = clampPx(lo[ly] - 4.0f, 0, width);
                const int r = clampPx(hi[ly] + 4.0f, -1, width - 1);
                if (l > r)
                    continue;
                s.hl[ly] = static_cast<uint8_t>(l >> 3);
                s.hr[ly] = static_cast<uint8_t>(r >> 3);
                first = std::min(first, ly);
                last = ly;
            }
            if (last < 0)
                return false;
            s.rowBeg = std::max(s.rowBeg, std::max(first - 1, 0));
            s.rowEnd = std::min(s.rowEnd, std::min(last + 1, bandRows - 1));
            if (s.rowBeg > s.rowEnd)
                return false;
            int area = 0;
            for (int ly = s.rowBeg; ly <= s.rowEnd; ++ly)
                if (s.hl[ly] <= s.hr[ly])
                    area += (s.hr[ly] - s.hl[ly] + 1) * 8;
            s.boxArea = area;
            s.box = true;
            return true;
        }

        void passPart(void *data, int part)
        {
            const Pass &ps = *static_cast<const Pass *>(data);
            if (ps.gridCount)
                lampGrid(ps, part);
            for (int i = 0; i < ps.count; ++i)
                if (!ps.lamps[i].grid)
                    lampRows(ps, ps.lamps[i], part);
        }

        PIP3D_NOINLINE bool setupWindow(Context &cx, int index, const Lamp &lamp, const ScreenProjector &p, float g,
                                        float zNear, int bandTop, Prep &s, Prism &f, int &cost)
        {
            const float length2 = lamp.direction.lengthSquared();
            if (length2 < 1e-8f)
                return false;
            const Vector3 dir = lamp.direction * fastInvSqrt(length2);
            const float edge = clamp(lamp.soft, 0.05f, 0.5f);
            const float grow = edge * fastReciprocal(2.0f - edge);
            const Vector3 corner = lamp.position - (lamp.sideA + lamp.sideB) * (0.5f * grow);
            const Vector3 a = lamp.sideA * (1.0f + grow), b = lamp.sideB * (1.0f + grow);
            const Vector3 along = dir * lamp.range;
            const float wa = a.lengthSquared(), wb = b.lengthSquared();
            const float shorter = minf(wa, wb);
            const float lead = minf(0.5f * fastSqrt(shorter), kWindowLead);

            const float sg = fastSqrt(g);
            const auto turn = [&](const Vector3 &d) {
                return Vector3(sg * (p.ax * d.x + p.ay * d.y + p.az * d.z), sg * (p.bx * d.x + p.by * d.y + p.bz * d.z),
                               p.wx * d.x + p.wy * d.y + p.wz * d.z);
            };
            const Vector3 vCorner = turn(corner) + Vector3(sg * p.atx, sg * p.bty, p.wtx);
            const Vector3 va = turn(a), vb = turn(b), vAlong = turn(along);
            const Vector3 across = vb.cross(vAlong);
            const float det = va.dot(across);
            if (absf(det) < 1e-5f)
                return false;
            const float invDet = fastReciprocal(det);
            const Vector3 row[3] = {across * (2.0f * invDet), vAlong.cross(va) * (2.0f * invDet), va.cross(vb) * invDet};
            for (int i = 0; i < 3; ++i)
            {
                f.a[i] = p.wScale * sg * row[i].x;
                f.b[i] = p.wScale * sg * row[i].y;
                f.c[i] = p.wScale * row[i].z;
                f.k[i] = row[i].dot(vCorner) + (i < 2 ? 1.0f : 0.0f);
            }

            const float depth = maxf(vCorner.z + 0.5f * (va.z + vb.z + vAlong.z), zNear);
            const float pixelsPerMetre = fastReciprocal(sg * depth);
            const float soft = clamp(lamp.soft, 0.02f, 1.0f);
            const float side[2] = {wa, wb};
            for (int i = 0; i < 2; ++i)
            {
                const float half = 0.5f * fastSqrt(side[i]) * pixelsPerMetre;
                f.edge[i] = fastReciprocal(maxf(soft, minf(kWindowRamp * fastReciprocal(maxf(half, 1.0f)), 1.0f)));
            }
            f.invLead = lamp.range * fastReciprocal(lead + 1e-4f);

            const float input[15] = {lamp.position.x, lamp.position.y, lamp.position.z, lamp.sideA.x, lamp.sideA.y,
                                     lamp.sideA.z, lamp.sideB.x, lamp.sideB.y, lamp.sideB.z, dir.x, dir.y, dir.z,
                                     lamp.range, edge, 1.0f};
            Hull *h;
            if (!cachedHull(cx, index, input, p, zNear, h))
            {
                const Vector3 back = dir * -lead;
                Vector3 box[8];
                for (int i = 0; i < 8; ++i)
                    box[i] = corner + (i & 1 ? a : Vector3()) + (i & 2 ? b : Vector3()) + (i & 4 ? along : back);
                buildBoxHull(*h, box, p, zNear);
            }

            s.prism = &f;
            s.spot = false;
            s.rowBeg = 0;
            s.rowEnd = SCREEN_BAND_HEIGHT - 1;
            if (h->n == 0 || !cutHull(*h, bandTop, s))
                return false;
            s.grid = true;
            cost = s.boxArea;
            return true;
        }

        PIP3D_NOINLINE bool setupLamp(Context &cx, int index, const Lamp &lamp, float power, const ScreenProjector &p, float g,
                                      float axK, float zNear, float zFar, int bandTop, Prep &s, Prism &prism, int &cost)
        {
            constexpr int width = SURFACE_WIDTH;
            constexpr int bandRows = SCREEN_BAND_HEIGHT;

            if (!(power > 0.0f && lamp.range > 0.0f))
                return false;

            s.lr = lamp.color.r5();
            s.lg = lamp.color.g6();
            s.lb = lamp.color.b5();
            s.peak = static_cast<int>(1024.0f * power);
            s.invPower = 1.0f / power;
            if (isWindow(lamp))
                return setupWindow(cx, index, lamp, p, g, zNear, bandTop, s, prism, cost);
            s.prism = nullptr;

            const float range = lamp.range;
            const float range2 = range * range;
            const Vector3 &c = lamp.position;

            const float na = p.ax * c.x + p.ay * c.y + p.az * c.z + p.atx;
            const float nb = p.bx * c.x + p.by * c.y + p.bz * c.z + p.bty;
            s.w = p.wx * c.x + p.wy * c.y + p.wz * c.z + p.wtx;
            s.a1 = g * na;
            s.gnb = g * nb;
            const float d2 = g * (na * na + nb * nb) + s.w * s.w;

            const float k1 = 1024.0f * power * fastReciprocal(range2);
            s.e0 = k1 * (range2 - d2);
            s.aScale = 2.0f * k1 * p.wScale;
            s.bScale = k1 * p.wScale * p.wScale;
            s.range2 = range2;
            s.ki = 1.0f / (1024.0f * power);

            s.spot = false;
            s.sDx = s.sDy = s.sDz = s.ac0 = 0.0f;
            s.cos2 = s.invRamp = 0.0f;

            float bw = s.w, bna = na, bnb = nb, bRange = range;
            const float angle = std::clamp(lamp.angle, 0.0f, 89.0f);
            Vector3 axis = lamp.direction;
            if (angle > 0.5f && axis.lengthSquared() > 1e-8f)
            {
                axis.normalize();
                s.spot = true;
                const float dxs = p.ax * axis.x + p.ay * axis.y + p.az * axis.z;
                const float dys = p.bx * axis.x + p.by * axis.y + p.bz * axis.z;
                const float dz = p.wx * axis.x + p.wy * axis.y + p.wz * axis.z;
                s.sDx = p.wScale * g * dxs;
                s.sDy = p.wScale * g * dys;
                s.sDz = p.wScale * dz;
                s.ac0 = g * (dxs * na + dys * nb) + dz * s.w;

                const ConeTrig &trig = coneTrig(angle, lamp.soft);
                const float co = trig.co, ci = trig.ci;
                s.cos2 = co * co;
                s.invRamp = 1.0f / std::max(ci * ci - co * co, 1e-4f);

                if (angle < 45.0f)
                {
                    const float t = range * 0.5f / co;
                    const Vector3 bc = c + axis * t;
                    bna = p.ax * bc.x + p.ay * bc.y + p.az * bc.z + p.atx;
                    bnb = p.bx * bc.x + p.by * bc.y + p.bz * bc.z + p.bty;
                    bw = p.wx * bc.x + p.wy * bc.y + p.wz * bc.z + p.wtx;
                    bRange = t;
                }
            }

            if (bw + bRange <= zNear || bw - bRange >= zFar)
                return false;

            const float bRange2 = bRange * bRange;
            const float bd2 = g * (bna * bna + bnb * bnb) + bw * bw;
            s.bw = bw;
            s.ba1 = g * bna;
            s.bgnb = g * bnb;
            s.bk0 = bd2 - bRange2;
            s.bc2 = g * (bRange2 - s.bgnb * bnb - bw * bw);
            s.inside = s.bk0 <= 0.0f;
            s.bounded = !s.inside && s.bc2 < -1e-4f * g * bRange2;

            s.rowBeg = 0;
            s.rowEnd = bandRows - 1;
            if (s.bounded && bw > bRange)
            {
                const float gg = g * g;
                const float alpha = gg * (bRange2 - bw * bw);
                const float beta = 2.0f * gg * bnb * bw;
                const float gamma = g * (bRange2 - s.bgnb * bnb);
                const float disc = beta * beta - 4.0f * alpha * gamma;
                if (disc < 0.0f)
                    return false;
                const float root = fastSqrt(disc);
                const float inv = fastReciprocal(2.0f * alpha);
                float v0 = (-beta - root) * inv;
                float v1 = (-beta + root) * inv;
                if (v0 > v1)
                    std::swap(v0, v1);
                const float y0 = p.centerY + v0 - 0.5f - static_cast<float>(bandTop);
                const float y1 = p.centerY + v1 - 0.5f - static_cast<float>(bandTop);
                s.rowBeg = clampPx(y0 - 1.0f, 0, bandRows);
                s.rowEnd = clampPx(y1 + 2.0f, -1, bandRows - 1);
                if (s.rowBeg > s.rowEnd)
                    return false;
            }

            s.box = false;
            if (s.spot && angle < 45.0f)
            {
                const Hull &h = coneHull(cx, index, lamp, axis, angle, p, zNear);
                if (h.n > 0 && !cutHull(h, bandTop, s))
                    return false;
            }

            const int rows = s.rowEnd - s.rowBeg + 1;
            const float radius = bRange * axK * fastReciprocal(std::max(bw, bRange));
            cost = s.box       ? s.boxArea
                   : s.bounded ? rows * std::min(width, static_cast<int>(2.0f * radius) + 1)
                               : rows * width;
            s.grid = cost >= kGridPixels;
            return true;
        }
    }

    void releaseLamps()
    {
        memFree(g_context);
        g_context = nullptr;
    }

    void drawLamps(uint16_t *band, const uint16_t *depth, const ScreenProjector &p,
                   float zNear, float zFar, const Lamp *lamps, int count, float albedo, float clock)
    {
        Context *ctx = context();
        if (!ctx)
            return;
        if (ctx->albedo != albedo)
        {
            albedoTable(ctx->surface, albedo, kAlbedoGain);
            ctx->albedo = albedo;
        }
        Pass &ps = ctx->pass;
        ps.albedo = ctx->surface;
        ps.scratch[0] = &ctx->scratch[0];
        ps.scratch[1] = &ctx->scratch[1];
        ps.band = band;
        ps.depth = depth;
        ps.g = fastReciprocal(p.bx * p.bx + p.by * p.by + p.bz * p.bz);
        ps.centerX = p.centerX;
        ps.centerY = p.centerY;
        ps.bandTop = g_bandOffsetY;
        ps.count = 0;
        ps.phase = 0;

        const float axK = fastInvSqrt(ps.g);
        int cost = 0;

        for (int i = 0; i < count; ++i)
        {
            int lampCost = 0;
            if (setupLamp(*ctx, i, lamps[i], lampPower(lamps[i], clock, i), p, ps.g, axK, zNear, zFar, ps.bandTop,
                          ps.lamps[ps.count], ctx->prism[ps.count], lampCost))
            {
                ++ps.count;
                cost += lampCost;
            }

            if (ps.count > 0 && ((i + 1) % kBatch == 0 || i == count - 1))
            {
                ps.gridCount = 0;
                const Prep *grid[kBatch];
                for (int k = 0; k < ps.count; ++k)
                {
                    const Prep *own = &ps.lamps[k];
                    fillTable(ps.kOne[k], &own, 1);
                    shapeTable(ps.shape[k], own->peak);
                    if (own->grid)
                    {
                        grid[ps.gridCount] = own;
                        ps.gridIdx[ps.gridCount++] = static_cast<uint8_t>(k);
                    }
                }
                if (ps.gridCount >= 2)
                    fillTable(ps.kMerge, grid, ps.gridCount);
                if (cost >= kThreadedPixels)
                    JobSystem::runTwo(passPart, &ps);
                else
                {
                    passPart(&ps, 0);
                    passPart(&ps, 1);
                }
                ++ps.phase;
                ps.count = 0;
                cost = 0;
            }
        }
    }
}
