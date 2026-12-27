#include <algorithm>
#include <cmath>
#include <cstring>

#include "Core/Display.hpp"
#include "Core/Jobs.hpp"
#include "Core/Mem.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Lighting/Shadow/Build.hpp"

namespace pip3D::detail::shadows
{
    namespace
    {
        constexpr uint32_t kSlotIdle = 300;
        constexpr uint32_t kProxyIdle = 90;
        constexpr uint32_t kContextIdle = 600;

        Context *g_context = nullptr;
        uint32_t g_idle = 0;

        Context *makeContext(int cap)
        {
            Context *c = static_cast<Context *>(memAllocHot(Context::bytes(cap), 16));
            if (!c)
                return nullptr;
            std::memset(static_cast<void *>(c), 0, Context::bytes(cap));
            uint8_t *p = reinterpret_cast<uint8_t *>(c + 1);
            c->cap = cap;
            c->cand = reinterpret_cast<Candidate *>(p);
            p += sizeof(Candidate) * cap;
            c->slots = reinterpret_cast<Slot *>(p);
            p += sizeof(Slot) * cap;
            c->proxies = reinterpret_cast<Proxy **>(p);
            p += sizeof(Proxy *) * cap;
            c->casters = reinterpret_cast<Caster *>(p);
            p += sizeof(Caster) * cap;
            c->units[0] = reinterpret_cast<Unit *>(p);
            p += sizeof(Unit) * c->maxUnits();
            c->units[1] = reinterpret_cast<Unit *>(p);
            return c;
        }

        bool reserve(int n)
        {
            if (n > kMax)
                n = kMax;
            if (g_context && g_context->cap >= n)
                return true;
            const int cap = ((n + kGrow - 1) / kGrow) * kGrow > kMax ? kMax : ((n + kGrow - 1) / kGrow) * kGrow;
            Context *c = makeContext(cap);
            if (!c)
                return g_context != nullptr;
            if (Context *o = g_context)
            {
                c->frame = o->frame;
                c->stamp = o->stamp;
                c->candidates = o->candidates;
                c->count = o->count;
                std::memcpy(c->cand, o->cand, sizeof(Candidate) * o->cap);
                std::memcpy(c->slots, o->slots, sizeof(Slot) * o->cap);
                std::memcpy(c->proxies, o->proxies, sizeof(Proxy *) * o->cap);
                memFree(o);
            }
            g_context = c;
            return true;
        }

        PIP3D_FORCE_INLINE float dot3(const Vector3 &a, const Vector3 &b)
        {
            return a.x * b.x + a.y * b.y + a.z * b.z;
        }

        Slot *acquireSlot(Context &ctx, const MeshInstance &inst)
        {
            Slot *free = nullptr;
            for (int i = 0; i < ctx.cap; ++i)
            {
                Slot &s = ctx.slots[i];
                if (s.owner == &inst && s.used != ctx.stamp)
                    return &s;
                if (s.used != ctx.stamp && (!free || !s.owner))
                    free = &s;
            }
            if (free)
                free->owner = nullptr;
            return free;
        }

        bool setupCaster(Context &ctx, const MeshInstance &inst, Caster &c)
        {
            const Frame &f = ctx.frame;
            const View &v = f.view;
            const ScreenProjector &p = *v.projector;
            const Mesh *mesh = inst.mesh();
            if (!mesh)
                return false;

            const Vector3 center = inst.center();
            const AffineMatrix &t = inst.transform();

            Vector3 L;
            float strength = v.style.opacity * std::min(v.light.intensity, 1.0f);
            if (v.light.type == LIGHT_POINT)
            {
                L = center - v.light.position;
                const float l2 = dot3(L, L);
                if (l2 < 1e-8f)
                    return false;
                L = L * fastInvSqrt(l2);
                if (v.light.range > 0.0f)
                    strength *= std::clamp(1.0f - l2 * LightAccess::invRangeSq(v.light), 0.0f, 1.0f);
            }
            else
                L = v.light.direction;

            const float radius = inst.radius();
            const Vector3 eye = v.eye;
            const float ex = eye.x - center.x, ey = eye.y - center.y, ez = eye.z - center.z;
            const float dist2 = ex * ex + ey * ey + ez * ez;
            if (radius > v.zFar * 0.3f)
                return false;
            const float farFrom = v.zFar * 0.55f, farTo = v.zFar * 0.9f;
            if (dist2 > farFrom * farFrom)
            {
                const float dist = dist2 * fastInvSqrt(dist2);
                strength *= std::clamp((farTo - dist) * fastReciprocal(farTo - farFrom), 0.0f, 1.0f);
            }

            const float focal = std::sqrt(p.ax * p.ax + p.ay * p.ay + p.az * p.az);
            const float wCenter = p.wx * center.x + p.wy * center.y + p.wz * center.z + p.wtx;
            const float wMean = std::max(wCenter, v.zNear);
            const float sizePx = radius * focal / wMean;
            strength *= std::clamp((sizePx - 1.0f) * 0.5f, 0.0f, 1.0f);
            if (strength <= 0.004f)
                return false;

            Slot *slot = acquireSlot(ctx, inst);
            if (!slot)
                return false;
            Vector3 e1 = Vector3(0.0f, 1.0f, 0.0f).cross(L);
            if (dot3(e1, e1) < 0.01f)
                e1 = Vector3(1.0f, 0.0f, 0.0f).cross(L);
            e1 = e1 * fastInvSqrt(dot3(e1, e1));
            const Vector3 e2 = L.cross(e1);

            const bool fresh = slot->shape && slot->owner == &inst && slot->mesh == mesh && slot->sig == meshSig(*mesh) &&
                               slot->version == detail::InstanceAccess::version(inst) &&
                               std::fabs(slot->light.x - L.x) + std::fabs(slot->light.y - L.y) +
                                       std::fabs(slot->light.z - L.z) <
                                   1e-4f;
            Vector3 col[3];
            for (int k = 0; k < 3; ++k)
                col[k] = Vector3(t.m[3 * k], t.m[3 * k + 1], t.m[3 * k + 2]);
            if (!fresh)
            {
                const Proxy *px = proxyFor(ctx, *mesh);
                if (!px || px->total == 0)
                    return false;
                PlaneMap pm;
                const Vector3 off = t.pos - center;
                for (int k = 0; k < 3; ++k)
                {
                    pm.a1[k] = dot3(e1, col[k]);
                    pm.a2[k] = dot3(e2, col[k]);
                    pm.a3[k] = dot3(L, col[k]);
                }
                pm.o1 = dot3(e1, off);
                pm.o2 = dot3(e2, off);
                pm.o3 = dot3(L, off);
                slot->owner = nullptr;
                slot->shape = buildShape(slot->shape, slot->cap, *px, pm);
                if (!slot->shape)
                    return false;
                slot->owner = &inst;
                slot->mesh = mesh;
                slot->sig = px->sig;
                slot->version = detail::InstanceAccess::version(inst);
                slot->light = L;
            }
            slot->used = ctx.stamp;
            const Shape &sh = *slot->shape;
            c.shape = slot->shape;
            c.inst = &inst;

            const Vector3 ec = eye - center;
            const float W = f.wScale;
            c.u0 = dot3(e1, ec);
            c.uc = W * dot3(e1, f.c3);
            c.ux = W * dot3(e1, f.c1);
            c.uy = W * dot3(e1, f.c2);
            c.v0 = dot3(e2, ec);
            c.vc = W * dot3(e2, f.c3);
            c.vx = W * dot3(e2, f.c1);
            c.vy = W * dot3(e2, f.c2);
            c.s0 = dot3(L, ec);
            c.sc = W * dot3(L, f.c3);
            c.sx = W * dot3(L, f.c1);
            c.sy = W * dot3(L, f.c2);

            const Piece *pieces = sh.piece();
            float umin = 1e9f, umax = -1e9f, vmin = 1e9f, vmax = -1e9f;
            for (int i = 0; i < sh.pieces; ++i)
            {
                umin = std::min(umin, pieces[i].umin);
                umax = std::max(umax, pieces[i].umax);
                vmin = std::min(vmin, pieces[i].vmin);
                vmax = std::max(vmax, pieces[i].vmax);
            }

            const float soft = std::clamp(v.style.softness, 0.0f, 1.0f);
            const float rExt = std::max(std::max(umax - umin, vmax - vmin) * 0.5f, (sh.sMax - sh.sMin) * 0.5f) + 0.02f;
            const float reach = kReach * rExt;
            const float sFar = sh.sMax + reach;
            c.wc = 0.012f + 0.03f * soft;
            c.wg = 0.02f + 0.22f * soft;
            c.aaK = 1.1f * W / focal;
            c.margin = std::min(0.5f * (c.wc + c.wg * (sFar - sh.sMin)) + 0.05f, 1.5f);
            c.sFar = sFar;
            c.invFade = 1.0f / (0.6f * reach);
            c.str255 = strength * 255.0f;

            for (int i = 0; i < sh.pieces; ++i)
            {
                const Piece &pc = pieces[i];
                c.gate[i][0] = c.s0 - pc.g0 - pc.gu * c.u0 - pc.gv * c.v0;
                c.gate[i][1] = c.sc - pc.gu * c.uc - pc.gv * c.vc;
                c.gate[i][2] = c.sx - pc.gu * c.ux - pc.gv * c.vx;
                c.gate[i][3] = c.sy - pc.gu * c.uy - pc.gv * c.vy;
                const float huS = 0.5f * (pc.umax - pc.umin), hvS = 0.5f * (pc.vmax - pc.vmin);
                const float minPx = 2.0f * std::min(huS, hvS) * focal / (wCenter + rExt);
                c.coarse[i] = static_cast<uint8_t>(minPx >= 32.0f ? 4 : (minPx >= 16.0f ? 3 : (minPx >= 8.0f ? 2 : (minPx >= 4.0f ? 1 : 0))));
            }

            const float margin = c.margin;
            const float su0 = umin - margin, su1 = umax + margin, sv0 = vmin - margin, sv1 = vmax + margin;
            Vector3 corner[8];
            float cw[8];
            for (int i = 0; i < 8; ++i)
            {
                const float su = (i & 1) ? su1 : su0, sv = (i & 2) ? sv1 : sv0, sd = (i & 4) ? sFar : sh.sMin;
                corner[i] = center + e1 * su + e2 * sv + L * sd;
                cw[i] = p.wx * corner[i].x + p.wy * corner[i].y + p.wz * corner[i].z + p.wtx;
            }
            const float front = v.zNear * 1.05f;
            float pxs[20], pys[20];
            int np = 0;
            const auto put = [&](const Vector3 &pt, float w) {
                const float invW = fastReciprocal(w);
                pxs[np] = (p.ax * pt.x + p.ay * pt.y + p.az * pt.z + p.atx) * invW + p.centerX;
                pys[np] = (p.bx * pt.x + p.by * pt.y + p.bz * pt.z + p.bty) * invW + p.centerY;
                ++np;
            };
            for (int i = 0; i < 8; ++i)
            {
                if (cw[i] >= front)
                    put(corner[i], cw[i]);
                for (int bit = 1; bit < 8; bit <<= 1)
                {
                    const int j = i | bit;
                    if (j == i || (cw[i] >= front) == (cw[j] >= front))
                        continue;
                    const float t = (front - cw[i]) * fastReciprocal(cw[j] - cw[i]);
                    put(corner[i] + (corner[j] - corner[i]) * t, front);
                }
            }
            if (np == 0)
                return false;
            P2 hp[20], out[24];
            for (int i = 0; i < np; ++i)
                hp[i] = {pxs[i], pys[i]};
            const int hn = hull(hp, np, out);
            c.hullCount = static_cast<uint8_t>(std::min(hn, kHullMax));
            float lo = 1e9f, hi = -1e9f, left = 1e9f, right = -1e9f;
            for (int i = 0; i < c.hullCount; ++i)
            {
                c.hx[i] = out[i].x;
                c.hy[i] = out[i].y;
                lo = std::min(lo, c.hy[i]);
                hi = std::max(hi, c.hy[i]);
                left = std::min(left, c.hx[i]);
                right = std::max(right, c.hx[i]);
            }
            if (hi < 0.0f || lo >= static_cast<float>(SURFACE_HEIGHT) || right < 0.0f ||
                left >= static_cast<float>(kWidth) || c.hullCount < 3)
            {
                return false;
            }
            c.y0 = static_cast<int16_t>(std::max(0.0f, std::floor(lo) - 1.0f));
            c.y1 = static_cast<int16_t>(std::min(static_cast<float>(SURFACE_HEIGHT - 1), std::ceil(hi) + 1.0f));
            return true;
        }
    }

    void beginFrame(const View &view)
    {
        if (!g_context && !reserve(kGrow))
            return;
        Context *ctx = g_context;
        g_idle = 0;
        ++ctx->stamp;
        ctx->candidates = 0;
        ctx->count = 0;
        Frame &f = ctx->frame;
        f.view = view;
        const ScreenProjector &p = *view.projector;
        f.cx = p.centerX;
        f.cy = p.centerY;
        f.xo = 0.5f - p.centerX;
        f.wScale = p.wScale;
        const float ia = fastReciprocal(p.ax * p.ax + p.ay * p.ay + p.az * p.az);
        const float ib = fastReciprocal(p.bx * p.bx + p.by * p.by + p.bz * p.bz);
        f.c1 = Vector3(p.ax * ia, p.ay * ia, p.az * ia);
        f.c2 = Vector3(p.bx * ib, p.by * ib, p.bz * ib);
        f.c3 = Vector3(p.wx, p.wy, p.wz);
        const Color col = view.style.color;
        f.col[0] = col.rgb565 & 0x1Fu;
        f.col[1] = (col.rgb565 >> 5) & 0x3Fu;
        f.col[2] = col.rgb565 >> 11;
        f.fog = Rasterizer::detail::g_fogState.enabled;
    }

    const MeshInstance *addCaster(const MeshInstance &instance)
    {
        Context *ctx = g_context;
        if (!ctx)
            return &instance;
        for (int i = 0; i < ctx->candidates; ++i)
            if (ctx->cand[i].inst == &instance)
                return nullptr;
        const Vector3 &c = instance.center();
        const Vector3 d = c - ctx->frame.view.eye;
        const float dist2 = d.x * d.x + d.y * d.y + d.z * d.z + 0.01f;
        float score = instance.radius() * instance.radius() * fastReciprocal(dist2);
        for (int i = 0; i < ctx->cap; ++i)
            if (ctx->slots[i].owner == &instance && ctx->stamp - ctx->slots[i].used <= 2)
                score *= 1.35f;
        const int limit = std::max(1, std::min(ctx->frame.view.limit, kMax));
        if (ctx->candidates >= ctx->cap && ctx->cap < limit && reserve(std::min(ctx->candidates + 1, limit)))
            ctx = g_context;
        const int room = std::min(ctx->cap, limit);
        if (ctx->candidates < room)
        {
            ctx->cand[ctx->candidates++] = {&instance, score};
            return nullptr;
        }
        int worst = 0;
        for (int i = 1; i < room; ++i)
            if (ctx->cand[i].score < ctx->cand[worst].score)
                worst = i;
        if (score <= ctx->cand[worst].score)
            return &instance;
        const MeshInstance *out = ctx->cand[worst].inst;
        ctx->cand[worst] = {&instance, score};
        return out;
    }

    void endFrame()
    {
        Context *ctx = g_context;
        if (!ctx)
            return;
        for (int i = 1; i < ctx->candidates; ++i)
        {
            const Candidate key = ctx->cand[i];
            int j = i;
            for (; j > 0 && ctx->cand[j - 1].score < key.score; --j)
                ctx->cand[j] = ctx->cand[j - 1];
            ctx->cand[j] = key;
        }
        ctx->count = 0;
        for (int i = 0; i < ctx->candidates; ++i)
            if (setupCaster(*ctx, *ctx->cand[i].inst, ctx->casters[ctx->count]))
                ++ctx->count;
        for (int i = 0; i < ctx->cap; ++i)
        {
            Slot &s = ctx->slots[i];
            if (s.shape && ctx->stamp - s.used > kSlotIdle)
            {
                memFree(s.shape);
                s = Slot{};
            }
            Proxy *&p = ctx->proxies[i];
            if (p && ctx->stamp - p->used > kProxyIdle)
            {
                memFree(p);
                p = nullptr;
            }
        }
    }

    bool isCaster(const MeshInstance &instance)
    {
        const Context *ctx = g_context;
        if (!ctx)
            return false;
        for (int i = 0; i < ctx->count; ++i)
            if (ctx->casters[i].inst == &instance)
                return true;
        return false;
    }

    void idle()
    {
        if (g_context && ++g_idle > kContextIdle)
            release();
    }

    void drawBand(uint16_t *band, const uint16_t *depth, int bandTop)
    {
        Context *ctx = g_context;
        if (!ctx || ctx->count == 0)
            return;

        Pass ps;
        ps.ctx = ctx;
        ps.band = band;
        ps.depth = depth;
        ps.bandTop = bandTop;
        ps.next = 0;
        int cost = 0;
        for (int i = 0; i < ctx->count; ++i)
        {
            const Caster &c = ctx->casters[i];
            if (c.y1 < bandTop || c.y0 >= bandTop + kRows)
                continue;
            cost += (c.y1 - c.y0 + 1) * 40;
        }
        if (cost == 0)
            return;

        if (cost >= kThreaded)
            JobSystem::runTwo(passPart, &ps);
        else
        {
            passPart(&ps, 0);
            passPart(&ps, 1);
        }
    }

    void release()
    {
        if (g_context)
            for (int i = 0; i < g_context->cap; ++i)
            {
                memFree(g_context->slots[i].shape);
                memFree(g_context->proxies[i]);
            }
        memFree(g_context);
        g_context = nullptr;
        g_idle = 0;
    }
}
