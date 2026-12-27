#include <new>

#include "Core/Display.hpp"
#include "Core/Mem.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Rasterizer/Solid.hpp"
#include "Rendering/Rasterizer/Textured/Shared.hpp"

namespace pip3D
{
    namespace Rasterizer
    {
        namespace detail
        {
            namespace
            {
                TexState *g_defaultState = nullptr;
                uint32_t g_texFrame = 0;
                template <typename V>
                uint16_t tinyColor(bool tiled, const uint16_t *const *lvlData, const uint8_t *lvlSu, const uint8_t *lvlSv, int maxLevel,
                                   float texW, float texH, const V &a, const V &b, const V &d, float ext) noexcept
                {
                    const float ua = a.u * texW, ub = b.u * texW, ud = d.u * texW;
                    const float va = a.v * texH, vb = b.v * texH, vd = d.v * texH;
                    const float gu = (ua + ub + ud) * (1.0f / 3.0f), gv = (va + vb + vd) * (1.0f / 3.0f);

                    int lvl = 0;
                    float inv = 1.0f;
                    if (maxLevel)
                    {
                        const float span = maxf(maxf(ua, maxf(ub, ud)) - minf(ua, minf(ub, ud)),
                                                maxf(va, maxf(vb, vd)) - minf(va, minf(vb, vd)));
                        const float step = span * fastReciprocal(ext + 0.01f);
                        lvl = mipLevel(step, maxLevel);
                        inv = fastPow2(-lvl);
                    }
                    const uint16_t *data = lvlData[lvl];
                    const uint32_t su = lvlSu[lvl], sv = lvlSv[lvl];
                    const uint32_t mu = (1u << su) - 1u, mv = (1u << sv) - 1u;

                    constexpr float kBias = 65536.0f;
                    uint32_t r = 0, g = 0, bl = 0;
                    const float su4[4] = {gu, 0.5f * (gu + ua), 0.5f * (gu + ub), 0.5f * (gu + ud)};
                    const float sv4[4] = {gv, 0.5f * (gv + va), 0.5f * (gv + vb), 0.5f * (gv + vd)};
                    for (int i = 0; i < 4; ++i)
                    {
                        const uint32_t iu = static_cast<uint32_t>(static_cast<int32_t>(su4[i] * inv + kBias)) & mu;
                        const uint32_t iv = static_cast<uint32_t>(static_cast<int32_t>(sv4[i] * inv + kBias)) & mv;
                        const uint16_t t = data[tiled ? tiledTexel(iu, iv, su) : (iv << su) | iu];
                        r += (t >> 11) & 0x1Fu;
                        g += (t >> 5) & 0x3Fu;
                        bl += t & 0x1Fu;
                    }
                    return static_cast<uint16_t>((((r + 2) >> 2) << 11) | (((g + 2) >> 2) << 5) | ((bl + 2) >> 2));
                }

                template <typename V>
                PIP3D_FORCE_INLINE V midpoint(const V &p, const V &q) noexcept
                {
                    V m;
                    const float k = fastReciprocal(p.z + q.z);
                    m.x = 0.5f * (p.x + q.x);
                    m.y = 0.5f * (p.y + q.y);
                    m.z = 0.5f * (p.z + q.z);
                    m.u = (p.u * p.z + q.u * q.z) * k;
                    m.v = (p.v * p.z + q.v * q.z) * k;
                    if constexpr (std::is_same_v<V, LitTexVertex>)
                    {
                        m.r = 0.5f * (p.r + q.r);
                        m.g = 0.5f * (p.g + q.g);
                        m.b = 0.5f * (p.b + q.b);
                    }
                    if constexpr (std::is_same_v<V, LmVertex>)
                    {
                        m.mu = (p.mu * p.z + q.mu * q.z) * k;
                        m.mv = (p.mv * p.z + q.mv * q.z) * k;
                    }
                    return m;
                }

                constexpr float kWideMargin = 2048.0f;

                template <typename V>
                V cutAt(const V &p, const V &q, float t) noexcept
                {
                    V m;
                    const auto mix = [t](float a, float b) { return a + (b - a) * t; };
                    m.x = mix(p.x, q.x);
                    m.y = mix(p.y, q.y);
                    m.z = mix(p.z, q.z);
                    const float k = fastReciprocal(m.z);
                    m.u = mix(p.u * p.z, q.u * q.z) * k;
                    m.v = mix(p.v * p.z, q.v * q.z) * k;
                    if constexpr (std::is_same_v<V, LitTexVertex>)
                    {
                        m.r = mix(p.r, q.r);
                        m.g = mix(p.g, q.g);
                        m.b = mix(p.b, q.b);
                    }
                    if constexpr (std::is_same_v<V, LmVertex>)
                    {
                        m.mu = mix(p.mu * p.z, q.mu * q.z) * k;
                        m.mv = mix(p.mv * p.z, q.mv * q.z) * k;
                    }
                    return m;
                }

                template <typename V>
                PIP3D_NOINLINE int cutWide(const V &a, const V &b, const V &d, V *out) noexcept
                {
                    V tmp[7];
                    V *from = out, *to = tmp;
                    from[0] = a;
                    from[1] = b;
                    from[2] = d;
                    int n = 3;
                    for (int side = 0; side < 4 && n >= 3; ++side)
                    {
                        const auto inside = [side](const V &p) {
                            return side == 0   ? p.x + kWideMargin
                                   : side == 1 ? kWideMargin + static_cast<float>(SURFACE_WIDTH) - p.x
                                   : side == 2 ? p.y + kWideMargin
                                               : kWideMargin + static_cast<float>(SURFACE_HEIGHT) - p.y;
                        };
                        int m = 0;
                        for (int i = 0; i < n; ++i)
                        {
                            const V &p = from[i], &q = from[i + 1 < n ? i + 1 : 0];
                            const float dp = inside(p), dq = inside(q);
                            if (dp >= 0.0f)
                                to[m++] = p;
                            if ((dp >= 0.0f) != (dq >= 0.0f))
                                to[m++] = cutAt(p, q, dp * fastReciprocal(dp - dq));
                        }
                        n = m;
                        V *const was = from;
                        from = to;
                        to = was;
                    }
                    return n;
                }
            }

            TexState *newTexState() noexcept
            {
                void *mem = memAlloc(sizeof(TexState), 16);
                return mem ? new (mem) TexState() : nullptr;
            }

            void freeTexState(TexState *state) noexcept
            {
                if (!state)
                    return;
                state->~TexState();
                memFree(state);
            }

            bool texStateInUse() noexcept { return g_defaultState != nullptr; }
            void trimTexStates(TexState *&other) noexcept
            {
                if ((!g_defaultState && !other) || g_frameStamp - g_texFrame < 30)
                    return;
                freeTexState(g_defaultState);
                freeTexState(other);
                g_defaultState = nullptr;
                other = nullptr;
            }

            template <typename V>
            bool TexDraw<V>::draw(const TexBrush &c, const V &a, const V &b, const V &d, const Light &lt,
                                  int depth) noexcept
            {
                constexpr bool kLm = std::is_same_v<V, LmVertex>;
                const float minX = minf(a.x, minf(b.x, d.x)), maxX = maxf(a.x, maxf(b.x, d.x));
                const float minY = minf(a.y, minf(b.y, d.y)), maxY = maxf(a.y, maxf(b.y, d.y));
                if (kLm || depth > 0)
                {
                    if (maxY - c.bandTop_ < 0.0f || minY - c.bandTop_ >= static_cast<float>(c.height_) ||
                        maxX < static_cast<float>(c.surf_.minX) || minX >= static_cast<float>(c.surf_.width))
                        return false;
                }
                const float zmin = minf(a.z, minf(b.z, d.z));
                const float zmax = maxf(a.z, maxf(b.z, d.z));
                const float ext = maxf(maxX - minX, maxY - minY);

                if (unlikely(ext > kWideLimit) && zmin > 1e-6f)
                {
                    V p[7];
                    const int n = cutWide(a, b, d, p);
                    bool drew = false;
                    for (int i = 2; i < n; ++i)
                        drew |= draw(c, p[0], p[i - 1], p[i], lt, depth);
                    return drew;
                }

                if constexpr (!kLm)
                {
                    if (depth == 0 && ext <= g_texFlatSize && !c.cut_)
                    {
                        uint16_t col = tinyColor(c.tiled_, c.lvlData_, c.lvlSu_, c.lvlSv_, c.maxLevel_, c.texW_, c.texH_, a, b, d, ext);
                        TexLight avg = lt;
                        if constexpr (std::is_same_v<V, LitTexVertex>)
                        {
                            const float k = 1.0f / 3.0f;
                            avg = flatLight((a.r + b.r + d.r) * k, (a.g + b.g + d.g) * k, (a.b + b.b + d.b) * k);
                        }
                        if (avg.mode != kWhite)
                            col = tintTexel(col, avg.wr, avg.wg, avg.wb, 512u);
                        Rasterizer::fillTriangle(Vector3(a.x, a.y, a.z), Vector3(b.x, b.y, b.z), Vector3(d.x, d.y, d.z),
                                                 c.bandTop_, col, c.surf_.frame, c.zbuf_, *c.cfg_);
                        return true;
                    }
                }

                int fogLevel = 0;
                bool fogPlain = false;
                if (c.surf_.fog.on)
                {
                    fogPlain = ext <= kFogTinySize;
                    const int level = fogFaceLevel(c.surf_.fog, a.z, b.z, d.z, fogPlain, 4);
                    if (level == static_cast<int>(kFogFull) && !c.cut_)
                    {
                        fogFillSolid(c.surf_.fog, Vector3(a.x, a.y, a.z), Vector3(b.x, b.y, b.z),
                                     Vector3(d.x, d.y, d.z), c.bandTop_, c.surf_.frame, c.zbuf_, *c.cfg_);
                        return true;
                    }
                    fogLevel = level;
                }

                if constexpr (std::is_same_v<V, TexVertex>)
                {
                    if (depth == 0 && ext >= kFastPerspSize && zmin > 1e-3f && TexCore::fastPersp(c, lt, fogLevel) &&
                        (c.tiled_ || 1.4f * ext * (zmax - zmin) > kPerspTol * zmin))
                        return raster<true>(c, a, b, d, lt, fogLevel, fogPlain);
                }

                float errScale = 1.0f;
                if constexpr (kLm)
                {
                    if (lt.plain)
                    {
                        auto ratio = [](const V &p, const V &q) {
                            const float dx = absf(p.x - q.x), dy = absf(p.y - q.y);
                            const float px = maxf(dx, dy) + 0.4f * minf(dx, dy) + 1.0f;
                            return (absf(p.mu - q.mu) + absf(p.mv - q.mv)) * fastReciprocal(px);
                        };
                        errScale = minf(1.0f, 4.0f * maxf(ratio(a, b), maxf(ratio(b, d), ratio(d, a))));
                    }
                }

                if (zmin > 1e-3f && 1.4f * ext * (zmax - zmin) * errScale > kPerspTol * zmin)
                {
                    auto edgeErr = [errScale](const V &p, const V &q) {
                        const float dx = absf(p.x - q.x), dy = absf(p.y - q.y);
                        const float len = maxf(dx, dy) + 0.4f * minf(dx, dy);
                        return len * absf(p.z - q.z) * fastReciprocal(minf(p.z, q.z)) * errScale;
                    };
                    const float e0 = edgeErr(a, b), e1 = edgeErr(b, d), e2 = edgeErr(d, a);
                    const float worst = maxf(e0, maxf(e1, e2));
                    if (worst > kPerspTol)
                    {
                        if (depth >= kMaxSplit || worst >= kPerspCut)
                            return raster<true>(c, a, b, d, lt, fogLevel, fogPlain);
                        const V *p = &a, *q = &b, *o = &d;
                        if (e1 >= e0 && e1 >= e2)
                        {
                            p = &b;
                            q = &d;
                            o = &a;
                        }
                        else if (e2 >= e0 && e2 >= e1)
                        {
                            p = &d;
                            q = &a;
                            o = &b;
                        }
                        const V m = midpoint(*p, *q);
                        const bool first = draw(c, *o, *p, m, lt, depth + 1);
                        const bool second = draw(c, *o, m, *q, lt, depth + 1);
                        return first | second;
                    }
                }
#if PIP3D_SIMD
                if constexpr (std::is_same_v<V, TexVertex>)
                {
                    if (c.simd_ && fogLevel == 0 && (!c.tiled_ || (lt.mode == kWhite && c.scalar_)))
                    {
                        TexState &st = *c.st_;
                        FrontCtx &f = st.front;
                        TriJob &g = st.tri;
                        if (st.frontOwner != c.serial_)
                            TexCore::bindFront(c);
                        f.v0 = &a.x;
                        f.v1 = &b.x;
                        f.v2 = &d.x;
                        f.zScale = st.zm.gain * (1.0f / kZDepthScale);
                        f.zAdd = st.zm.bias * (1.0f / kZDepthScale);
                        f.skipPersp = 1;
                        f.scalarOk = lt.mode == kWhite ? c.okWhite_ : c.okTint_;
                        if (lt.mode == kFlat && c.scalar_)
                            tintScale(lt, g);
                        Simd::texTri(&f, c.cut_);
                        if (f.status == 4 && c.tiled_)
                            return raster<false>(c, a, b, d, lt, fogLevel, fogPlain);
                        if (f.status == 4)
                        {
                            g.wr = lt.wr;
                            g.wg = lt.wg;
                            g.wb = lt.wb;
                            g.fogLevel = 0;
                            TexCore::finish(c, g, lt, 0, false);
                        }
                        return true;
                    }
                }
#endif
                return raster<false>(c, a, b, d, lt, fogLevel, fogPlain);
            }

            template <typename V>
            template <bool Persp>
            bool TexDraw<V>::raster(const TexBrush &c, const V &a, const V &b, const V &d, const Light &lt,
                                    int fogLevel, bool fogPlain) noexcept
            {
                constexpr bool kLm = std::is_same_v<V, LmVertex>;
                TexTri<V> e;
                if (!TexCore::edges(c, a, b, d, e))
                    return false;
                TriJob &g = c.st_->tri;
                const V *p0 = e.p0, *p1 = e.p1, *p2 = e.p2;
                const Planes &pl = e.pl;
                const int rx = e.rx, ry = e.ry, ys0 = e.ys0;

                float ur = 0.0f, vr = 0.0f, ugx = 0.0f, ugy = 0.0f, vgx = 0.0f, vgy = 0.0f;
                bool textured = true;
                if constexpr (kLm)
                    textured = !lt.plain;
                if (textured)
                {
                    const float s0 = Persp ? c.texW_ * p0->z : c.texW_, t0 = Persp ? c.texH_ * p0->z : c.texH_;
                    const float s1 = Persp ? c.texW_ * p1->z : c.texW_, t1 = Persp ? c.texH_ * p1->z : c.texH_;
                    const float s2 = Persp ? c.texW_ * p2->z : c.texW_, t2 = Persp ? c.texH_ * p2->z : c.texH_;
                    ur = pl.at(p0->u * s0, p1->u * s1, p2->u * s2, ugx, ugy);
                    vr = pl.at(p0->v * t0, p1->v * t1, p2->v * t2, vgx, vgy);
                }

                TexLight light;
                int32_t lRef[3] = {0, 0, 0};
                g.lx[0] = g.lx[1] = g.lx[2] = 0;
                g.ly[0] = g.ly[1] = g.ly[2] = 0;
                g.lrow[0] = g.lrow[1] = g.lrow[2] = 0;
                if constexpr (std::is_same_v<V, LitTexVertex>)
                {
                    const float lr0 = p0->r, lg0 = p0->g, lb0 = p0->b;
                    if (lr0 == p1->r && lr0 == p2->r && lg0 == p1->g && lg0 == p2->g && lb0 == p1->b && lb0 == p2->b)
                        light = flatLight(lr0, lg0, lb0);
                    else
                    {
                        light.mode = kGouraud;
                        float rgx, rgy, ggx, ggy, bgx, bgy;
                        const float s = 16777216.0f;
                        lRef[0] = static_cast<int32_t>(pl.at(lr0, p1->r, p2->r, rgx, rgy) * s);
                        lRef[1] = static_cast<int32_t>(pl.at(lg0, p1->g, p2->g, ggx, ggy) * s);
                        lRef[2] = static_cast<int32_t>(pl.at(lb0, p1->b, p2->b, bgx, bgy) * s);
                        g.lx[0] = static_cast<int32_t>(rgx * s);
                        g.lx[1] = static_cast<int32_t>(ggx * s);
                        g.lx[2] = static_cast<int32_t>(bgx * s);
                        g.ly[0] = static_cast<int32_t>(rgy * s);
                        g.ly[1] = static_cast<int32_t>(ggy * s);
                        g.ly[2] = static_cast<int32_t>(bgy * s);
                        for (int i = 0; i < 3; ++i)
                            g.lrow[i] = lRef[i] + g.ly[i] * (ys0 - ry) - g.lx[i] * rx;
                    }
                }
                else if constexpr (kLm)
                {
                    light.mode = kLightmap;
                    light.wr = light.wg = light.wb = 0;
                    g.lm = &lt;
                }
                else
                    light = lt;
                g.wr = light.wr;
                g.wg = light.wg;
                g.wb = light.wb;
                g.fogLevel = static_cast<uint32_t>(fogLevel);

                if constexpr (Persp)
                {
                    PerspPlanes pp;
                    pp.zr = e.zr;
                    pp.zgx = e.zgx;
                    pp.zgy = e.zgy;
                    pp.ur = ur;
                    pp.ugx = ugx;
                    pp.ugy = ugy;
                    pp.vr = vr;
                    pp.vgx = vgx;
                    pp.vgy = vgy;
                    pp.rx = rx;
                    pp.ry = ry;
                    for (int i = 0; i < 3; ++i)
                        pp.lRef[i] = lRef[i];
                    pp.light = light;
                    pp.lm = nullptr;
                    LmPersp lp;
                    if constexpr (kLm)
                    {
                        lp.src = &lt;
                        lp.mr = pl.at(p0->mu * p0->z, p1->mu * p1->z, p2->mu * p2->z, lp.mgx, lp.mgy);
                        lp.nr = pl.at(p0->mv * p0->z, p1->mv * p1->z, p2->mv * p2->z, lp.ngx, lp.ngy);
                        pp.lm = &lp;
                    }
                    if (!kLm && TexCore::fastPersp(c, light, fogLevel))
                    {
                        const V *p[3] = {p0, p1, p2};
                        float step[3];
                        for (int i = 0; i < 3; ++i)
                        {
                            const float w = fastReciprocal(p[i]->z), u = p[i]->u * c.texW_, v = p[i]->v * c.texH_;
                            step[i] = maxf(maxf(absf(ugx - u * e.zgx), absf(vgx - v * e.zgx)), maxf(absf(ugy - u * e.zgy), absf(vgy - v * e.zgy))) * w;
                        }
                        SpanList s;
                        s.count = 0;
                        s.row0 = g.row0;
                        s.zp = g.zp;
                        s.dz = g.dz;
                        s.dzy = g.dzy;
                        s.zrow = g.zrow;
                        if (g.zEnd != g.zp)
                            s.seg[s.count++] = {g.xl, g.xr, g.dxl, g.dxr, static_cast<int>((g.zEnd - g.zp) / g.rowBytes)};
                        if (g.zEnd2)
                            s.seg[s.count++] = {g.xl2, g.xr2, g.dxl2, g.dxr2, static_cast<int>((g.zEnd2 - g.zEnd) / g.rowBytes)};
                        TexCore::perspWhite(c, s, pp, minf(step[0], minf(step[1], step[2])), maxf(step[0], maxf(step[1], step[2])), e.bboxW);
                    }
                    else
                        TexCore::persp(c, g, pp, fogLevel);
                }
                else
                {
                    int lvl = 0;
                    if (c.maxLevel_)
                        lvl = mipLevel(maxf(maxf(absf(ugx), absf(vgx)), maxf(absf(ugy), absf(vgy))), c.maxLevel_);
                    const float scale = kLevelScale[lvl];
                    const int32_t dux = static_cast<int32_t>(ugx * scale);
                    const int32_t dvx = static_cast<int32_t>(vgx * scale);
                    const int32_t duy = static_cast<int32_t>(ugy * scale);
                    const int32_t dvy = static_cast<int32_t>(vgy * scale);
                    const int32_t urow = static_cast<int32_t>(ur * scale) + duy * (ys0 - ry) - dux * rx;
                    const int32_t vrow = static_cast<int32_t>(vr * scale) + dvy * (ys0 - ry) - dvx * rx;
                    const uint32_t su = c.lvlSu_[lvl], sv = c.lvlSv_[lvl];

                    g.du = dux;
                    g.duy = duy;
                    g.urow = urow;
                    g.dv = static_cast<int32_t>(static_cast<uint32_t>(dvx) << su);
                    g.dvy = static_cast<int32_t>(static_cast<uint32_t>(dvy) << su);
                    g.vrow = static_cast<int32_t>(static_cast<uint32_t>(vrow) << su);
                    g.dvu = dvx;
                    g.dvyu = dvy;
                    g.vrowu = vrow;
                    g.data = c.lvlData_[lvl];
                    g.mu = static_cast<int32_t>((1u << su) - 1u);
                    g.mvs = static_cast<int32_t>(((1u << sv) - 1u) << su);
                    g.su = su;
                    g.sv = sv;
                    g.bboxW = e.bboxW;
                    g.sx = 0;
                    if constexpr (kLm)
                    {
                        float mgx, mgy, ngx, ngy;
                        const float mr = pl.at(p0->mu, p1->mu, p2->mu, mgx, mgy);
                        const float nr = pl.at(p0->mv, p1->mv, p2->mv, ngx, ngy);
                        g.lmdux = static_cast<int32_t>(mgx * 65536.0f);
                        g.lmduy = static_cast<int32_t>(mgy * 65536.0f);
                        g.lmdvx = static_cast<int32_t>(ngx * 65536.0f);
                        g.lmdvy = static_cast<int32_t>(ngy * 65536.0f);
                        g.lmu = static_cast<int32_t>(mr * 65536.0f) + g.lmduy * (ys0 - ry) - g.lmdux * rx;
                        g.lmv = static_cast<int32_t>(nr * 65536.0f) + g.lmdvy * (ys0 - ry) - g.lmdvx * rx;
                    }
                    TexCore::finish(c, g, light, fogLevel, fogPlain);
                }
                return true;
            }

            void TexCore::finish(const TexBrush &c, TriJob &g, const TexLight &light, int fogLevel,
                                 bool fogPlain) noexcept
            {
                const uint32_t su = g.su, sv = g.sv;
                g.sx = 0;
                if (su + sv > 16)
                {
                    const uint32_t vs = 16 - sv;
                    g.dv = static_cast<int32_t>(static_cast<uint32_t>(g.dvu) << vs);
                    g.dvy = static_cast<int32_t>(static_cast<uint32_t>(g.dvyu) << vs);
                    g.vrow = static_cast<int32_t>(static_cast<uint32_t>(g.vrowu) << vs);
                    g.mvs = static_cast<int32_t>(((1u << sv) - 1u) << vs);
                    g.sx = su - vs;
                }
#if PIP3D_SIMD
                const bool lit = light.mode == kGouraud;
                const bool lightmap = light.mode == kLightmap;
                const int32_t adux = g.du < 0 ? -g.du : g.du, advx = g.dvu < 0 ? -g.dvu : g.dvu;
                if (c.simd_ && !c.tiled_ && (!lit || lightFitsLanes(g.lx)) && su >= 1 && (su + sv) <= 16 &&
                    (adux > advx ? adux : advx) < (30 << 16) &&
                    (lightmap || g.bboxW >= static_cast<float>(fogLevel > 0 ? kSimdMinWidthFog : (lit ? kSimdMinWidthLit : kSimdMinWidth))))
                {
                    bindJob(c);
                    TexState &st = *c.st_;
                    Job &job = st.job;
                    jobDepth(job, g.dz);
                    jobShade(job, light);
                    job.fogOn = fogLevel != 0;
                    jobFogRow(job, g.row0);
                    if (lit)
                        jobLight(st.lightJob, g.lrow, g.lx, g.ly);
                    if (lightmap)
                        jobLightmap(st.lmJob, *g.lm, g.lmu, g.lmv, g.lmdux, g.lmdvx, g.lmduy, g.lmdvy);
                    jobTexture(job, st.kc, g.data, su, sv);
                    jobStep(job, g.du, g.dvu);
                    job.zp = g.zp;
                    job.zEnd = g.zEnd;
                    job.xl = g.xl;
                    job.xr = g.xr;
                    job.dxl = g.dxl;
                    job.dxr = g.dxr;
                    job.zEnd2 = g.zEnd2;
                    job.xl2 = g.xl2;
                    job.xr2 = g.xr2;
                    job.dxl2 = g.dxl2;
                    job.dxr2 = g.dxr2;
                    job.zrow = g.zrow;
                    job.dzdy = g.dzy;
                    job.urow = g.urow;
                    job.duy = g.duy;
                    job.vrow = g.vrowu;
                    job.dvy = g.dvyu;
                    Simd::texRows(&job, c.cut_);
                    return;
                }
                if (lit && fogLevel == 0 && c.scalar_ && !c.cut_ && !c.tiled_)
                {
                    Simd::texLitScan(&g);
                    return;
                }
#endif
                const int fk = fogLevel == 0 ? kFogOff : (fogLevel < 0 ? kFogPerPixel : (fogPlain ? kFogFlat : kFogStipple));
                pickWalk(light.mode, fk, c.cut_)(c.surf_, g);
            }

#if PIP3D_SIMD
            PIP3D_IRAM_TEX __attribute__((optimize("Os"))) void TexCore::bindFront(const TexBrush &c) noexcept
            {
                TexState &st = *c.st_;
                FrontCtx &f = st.front;
                bind(c, st.tri);
                st.frontOwner = c.serial_;
                f.bandTop = c.bandTop_;
                f.texW = c.texW_;
                f.texH = c.texH_;
                f.height = c.height_;
                f.maxLevel = c.maxLevel_;
                f.mipBias = g_mipmapBias;
                f.zRows = reinterpret_cast<intptr_t>(c.surf_.zb);
                f.job = &st.tri;
                f.eps = 1e-6f;
                f.half = 0.5f;
                f.c65536 = 65536.0f;
                f.inv256 = 1.0f / 256.0f;
                f.leftBias = kEdgeLeftBias;
                f.rightBias = kEdgeRightBias;
                f.zEps = 1e-3f;
                f.perspK = 1.4f;
                f.perspTol = kPerspTol;
                f.simdOk = c.simd_ && c.su_ >= 1 && (c.su_ + c.sv_) <= 16;
                f.minWidth = static_cast<float>(kSimdMinWidth);
                f.stepLimit = 30 << 16;
                for (int k = 0; k <= c.maxLevel_; ++k)
                {
                    f.levelScale[k] = kLevelScale[k];
                    f.level[k].data = c.lvlData_[k];
                    f.level[k].mu = static_cast<int32_t>((1u << c.lvlSu_[k]) - 1u);
                    f.level[k].mvs = static_cast<int32_t>(((1u << c.lvlSv_[k]) - 1u) << c.lvlSu_[k]);
                    f.level[k].su = c.lvlSu_[k];
                    f.level[k].sv = c.lvlSv_[k];
                    if (c.tiled_)
                    {
                        f.level[k].mu &= ~1;
                        f.level[k].mvs >>= c.lvlSu_[k];
                        f.level[k].su = 0;
                        f.level[k].sv = c.lvlSu_[k];
                    }
                }
            }
#endif
        }

        PIP3D_IRAM_TEX __attribute__((optimize("Os"))) TexBrush::TexBrush(const Texture &tex, uint16_t *frame, ZBuffer *zbuf, const DisplayConfig &cfg,
                                                                          float bandTop, detail::TexState **slot) noexcept
            : zbuf_(zbuf), cfg_(&cfg), bandTop_(bandTop), height_(cfg.height), maxLevel_(0)
        {
            if (!slot)
                slot = &detail::g_defaultState;
            detail::g_texFrame = g_frameStamp;
            if (unlikely(!*slot))
                *slot = detail::newTexState();
            st_ = *slot;
            surf_.frame = frame;
            surf_.zb = zbuf ? zbuf->data() : nullptr;
            if (unlikely(!st_))
                surf_.frame = nullptr;
            surf_.minX = cfg.minX;
            surf_.width = cfg.width;
            surf_.stride = cfg.rowPixels();
            su_ = tex.shiftU;
            sv_ = tex.vShift();
            texW_ = static_cast<float>(1u << su_);
            texH_ = static_cast<float>(1u << sv_);
            lvlData_[0] = tex.data;
            lvlSu_[0] = su_;
            lvlSv_[0] = sv_;
            if (tex.mipCount > 0 && tex.mipData != nullptr && detail::g_mipmapsEnabled && su_ > 1)
            {
                int levels = tex.mipCount < kLevels - 1 ? tex.mipCount : kLevels - 1;
                if (levels > su_ - 1)
                    levels = su_ - 1;
                maxLevel_ = static_cast<uint8_t>(levels);
                uint32_t offset = 0;
                for (int k = 1; k <= levels; ++k)
                {
                    const int su = su_ > k ? su_ - k : 0;
                    const int sv = sv_ > k ? sv_ - k : 0;
                    lvlData_[k] = tex.mipData + offset;
                    lvlSu_[k] = static_cast<uint8_t>(su);
                    lvlSv_[k] = static_cast<uint8_t>(sv);
                    offset += (1u << su) * (1u << sv);
                }
            }
            surf_.fog.on = false;
            if (unlikely(detail::g_fogState.enabled))
                surf_.fog.load();
            simd_ = false;
#if PIP3D_SIMD
            simd_ = surf_.frame && surf_.zb && ((cfg.width & 7) == 0) &&
                    (((reinterpret_cast<uintptr_t>(surf_.zb) | reinterpret_cast<uintptr_t>(frame)) & 15u) == 0) &&
                    (((reinterpret_cast<uintptr_t>(tex.data) | reinterpret_cast<uintptr_t>(tex.mipData)) & 3u) == 0);
#endif
            cut_ = tex.cutout;
            tiled_ = tex.tiled;
            scalar_ = simd_ && (su_ + sv_) <= 16;
            okWhite_ = scalar_ ? (tiled_ ? 3 : 1) : 0;
            okTint_ = scalar_ && !tiled_ ? 2 : 0;
            plain_ = simd_ && detail::g_texFlatSize <= 0.0f && !surf_.fog.on;
            serial_ = st_ ? ++st_->brushSerial : 0;
        }

        PIP3D_NOINLINE bool TexBrush::fillSplit(const TexVertex &a, const TexVertex &b, const TexVertex &c,
                                                uint16_t tint) const noexcept
        {
            return zSplit<TexVertex, 2>(a, b, c, [&](const TexVertex &x, const TexVertex &y, const TexVertex &z) { return fillDepth(x, y, z, tint, false); });
        }

        PIP3D_NOINLINE bool TexBrush::fillGeneral(const TexVertex &a, const TexVertex &b, const TexVertex &c,
                                                  uint16_t tint) const noexcept
        {
            if (unlikely(!surf_.frame || !surf_.zb))
                return false;
            if (absf((a.x - c.x) * (b.y - c.y) - (a.y - c.y) * (b.x - c.x)) < 1e-6f)
                return false;
            detail::TexLight lt;
            detail::tintWeights(tint, lt);
            detail::TexDraw<TexVertex>::draw(*this, a, b, c, lt, 0);
            return true;
        }

        bool TexBrush::fillDepth(const TexVertex &a, const TexVertex &b, const TexVertex &c, uint16_t tint,
                                 bool behindKnee) const noexcept
        {
            const ZMap zm = behindKnee ? zMapFar() : zMapOf(a.z, b.z, c.z);
            if (unlikely(zm.exact))
                return fillSplit(a, b, c, tint);
            if (unlikely(!st_))
                return false;
            st_->zm = zm;
#if PIP3D_SIMD
            if (plain_)
            {
                const int done = fillFront(a, b, c, tint, zm);
                if (done >= 0)
                    return done != 0;
            }
#endif
            return fillGeneral(a, b, c, tint);
        }

        bool TexBrush::fillSmoothDepth(const LitTexVertex &a, const LitTexVertex &b, const LitTexVertex &c,
                                       bool behindKnee) const noexcept
        {
            if (unlikely(!surf_.frame || !surf_.zb))
                return false;
            const ZMap zm = behindKnee ? zMapFar() : zMapOf(a.z, b.z, c.z);
            if (unlikely(zm.exact))
                return zSplit<LitTexVertex, 2>(a, b, c, [&](const LitTexVertex &x, const LitTexVertex &y, const LitTexVertex &z) { return fillSmoothDepth(x, y, z, false); });
            st_->zm = zm;
            if (absf((a.x - c.x) * (b.y - c.y) - (a.y - c.y) * (b.x - c.x)) < 1e-6f)
                return false;
            detail::TexLight lt;
            lt.mode = detail::kGouraud;
            lt.wr = lt.wg = lt.wb = 0;
            detail::TexDraw<LitTexVertex>::draw(*this, a, b, c, lt, 0);
            return true;
        }

        bool TexBrush::fillLit(const detail::LmVertex &a, const detail::LmVertex &b, const detail::LmVertex &c,
                               const detail::LmFill &lit, bool behindKnee) const noexcept
        {
            if (unlikely(!surf_.frame || !surf_.zb || !lit.atlas || !lit.atlas->valid()))
                return false;
            if (absf((a.x - c.x) * (b.y - c.y) - (a.y - c.y) * (b.x - c.x)) < 1e-6f)
                return false;
            const ZMap zm = behindKnee ? zMapFar() : zMapOf(a.z, b.z, c.z);
            if (unlikely(zm.exact))
                return zSplit<detail::LmVertex, 4>(a, b, c, [&](const detail::LmVertex &x, const detail::LmVertex &y, const detail::LmVertex &z) { return fillLit(x, y, z, lit, false); });
            st_->zm = zm;
            detail::LmSrc src;
            detail::lmSource(src, *lit.atlas, lit.r, lit.g, lit.b);
            src.plain = lvlData_[0] == detail::whiteTexture().data;
            return detail::TexDraw<detail::LmVertex>::draw(*this, a, b, c, src, 0);
        }
    }
}
