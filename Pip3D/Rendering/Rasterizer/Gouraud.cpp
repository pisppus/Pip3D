#include <utility>

#include "Rendering/Rasterizer/Gouraud.hpp"

#include "Core/Display.hpp"
#include "Math/Dither.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Rasterizer/Solid.hpp"
#include "Rendering/Rasterizer/Edges.hpp"
#include "Math/Color.hpp"
#include "Rendering/Simd/Common/EdgeMasks.hpp"
#include "Rendering/Simd/Rasterizer/Gouraud.hpp"

namespace pip3D
{
    namespace Rasterizer::detail
    {
        namespace
        {
            constexpr float kGainR = 31.0f * 1024.0f / 1023.0f;
            constexpr float kGainG = 63.0f * 1024.0f / 1023.0f;
            constexpr float kGainB = 31.0f * 1024.0f / 1023.0f;
#if PIP3D_SIMD
            constexpr int32_t kMaxColorStep = 6000;
            constexpr int32_t kMaxDepthStep = 1 << 24;

            struct Dither8
            {
                alignas(16) int16_t row[4][8];
                constexpr Dither8() : row()
                {
                    for (int y = 0; y < 4; ++y)
                        for (int x = 0; x < 8; ++x)
                            row[y][x] = static_cast<int16_t>(kDitherMatrix8[y][x]);
                }
            };
            const Dither8 g_dither8 PIP3D_FAST_DATA{};
#endif

            struct Vtx
            {
                float x, y, z, r, g, b;
            };

            PIP3D_NOINLINE void rowsScalar(const Simd::GouraudTri &t, uint16_t *zp, uint16_t *fp, int32_t stride,
                                           int from, const FogMix *fog) noexcept
            {
                int32_t zr = t.row[0], rr = t.row[1], gr = t.row[2], br = t.row[3];
                forRows(
                    t, from, t.minX, t.maxX,
                    [&](int y, int32_t xs, int32_t xe) {
                        const uint16_t *const bayer = ditherRow10(y);
                        int32_t depth = zr + t.step[0] * xs;
                        int32_t r = rr + t.step[1] * xs;
                        int32_t g = gr + t.step[2] * xs;
                        int32_t b = br + t.step[3] * xs;
                        for (int32_t x = xs; x <= xe; ++x)
                        {
                            const uint16_t d = static_cast<uint16_t>(depth >> 14);
                            if (d > (zp[x] & kZDepthMask))
                            {
                                zp[x] = d;
                                const int32_t th = bayer[x & 3];
                                uint16_t out = static_cast<uint16_t>((static_cast<uint32_t>(clamp((r + th) >> 10, 0, 31)) << 11) |
                                                                     (static_cast<uint32_t>(clamp((g + th) >> 10, 0, 63)) << 5) |
                                                                     static_cast<uint32_t>(clamp((b + th) >> 10, 0, 31)));
                                if (fog)
                                    out = fog->blend8(out, fog->level8(fogDepthOfCode(d)), static_cast<uint32_t>(th) >> 2);
                                fp[x] = out;
                            }
                            depth += t.step[0];
                            r += t.step[1];
                            g += t.step[2];
                            b += t.step[3];
                        }
                    },
                    [&] {
                        zp += stride;
                        fp += stride;
                        zr += t.stepY[0];
                        rr += t.stepY[1];
                        gr += t.stepY[2];
                        br += t.stepY[3];
                    });
            }

            PIP3D_FORCE_INLINE bool drawOn(const Vtx &va, const Vtx &vb, const Vtx &vc, const ZMap &zm, uint16_t *frame,
                                           ZBuffer *zbuf, const DisplayConfig &cfg, const FogMix *fog) noexcept
            {
                uint16_t *const zb = zbuf->data();
                if (unlikely(!zb))
                    return true;

                const Vtx *a = &va, *b = &vb, *c = &vc;
                if (a->y > b->y)
                    std::swap(a, b);
                if (b->y > c->y)
                    std::swap(b, c);
                if (a->y > b->y)
                    std::swap(a, b);

                TriEdges e;
                const int res = setupEdges(e, a->x, a->y, b->x, b->y, c->x, c->y, cfg.height);
                if (res != EDGE_DRAW)
                    return res != EDGE_CULLED;

                Simd::GouraudTri t;
                const auto plane = [&](float v0, float v1, float v2, float gain, int32_t &sx, int32_t &sy,
                                       int32_t &row) noexcept {
                    float gx, gy, r;
                    planeOf(e, v0, v1, v2, gain, gx, gy, r);
                    sx = static_cast<int32_t>(gx);
                    sy = static_cast<int32_t>(gy);
                    row = static_cast<int32_t>(r);
                };
                {
                    const DepthPlane dp = depthPlane(e, a->z, b->z, c->z, zm);
                    t.step[0] = dp.sx;
                    t.stepY[0] = dp.sy;
                    t.row[0] = dp.row;
                }
                plane(a->r, b->r, c->r, kGainR, t.step[1], t.stepY[1], t.row[1]);
                plane(a->g, b->g, c->g, kGainG, t.step[2], t.stepY[2], t.row[2]);
                plane(a->b, b->b, c->b, kGainB, t.step[3], t.stepY[3], t.row[3]);

                t.xl = e.xl;
                t.xr = e.xr;
                t.dxl = e.dxl;
                t.dxr = e.dxr;
                t.rows = e.rows;
                t.xl2 = e.xl2;
                t.xr2 = e.xr2;
                t.dxl2 = e.dxl2;
                t.dxr2 = e.dxr2;
                t.rows2 = e.rows2;
                const int from0 = e.from0;

                t.minX = cfg.minX;
                t.maxX = cfg.width - 1;
                const int32_t stride = cfg.rowPixels();
                uint16_t *const zRow0 = zb + static_cast<size_t>(from0) * stride;
                uint16_t *const fRow0 = frame + static_cast<size_t>(from0) * stride;
#if PIP3D_SIMD
                if (!fog && ((cfg.width | stride) & 7) == 0 &&
                    (((reinterpret_cast<uintptr_t>(zb) | reinterpret_cast<uintptr_t>(frame)) & 15u) == 0) &&
                    !zbuf->hasShadowEntries() && t.step[1] <= kMaxColorStep && t.step[1] >= -kMaxColorStep &&
                    t.step[2] <= kMaxColorStep && t.step[2] >= -kMaxColorStep && t.step[3] <= kMaxColorStep &&
                    t.step[3] >= -kMaxColorStep && t.step[0] <= kMaxDepthStep && t.step[0] >= -kMaxDepthStep)
                {
                    t.sc[0] = static_cast<int16_t>(t.step[1]);
                    t.sc[1] = static_cast<int16_t>(t.step[2]);
                    t.sc[2] = static_cast<int16_t>(t.step[3]);
                    t.sz = t.step[0];
                    t.zp = reinterpret_cast<intptr_t>(zRow0);
                    t.delta = reinterpret_cast<intptr_t>(fRow0) - reinterpret_cast<intptr_t>(zRow0);
                    t.rowBytes = stride * 2;
                    t.left = &Simd::edgeMasks.left[0][0];
                    t.dith = &g_dither8.row[0][0];
                    t.kc = &Simd::gouraudConst;
                    t.dith0 = (from0 & 3) * 16;
                    Simd::gouraudTri(t);
                    return true;
                }
#endif
                rowsScalar(t, zRow0, fRow0, stride, from0, fog);
                return true;
            }

            PIP3D_FORCE_INLINE bool draw(const Vtx &va, const Vtx &vb, const Vtx &vc, uint16_t *frame, ZBuffer *zbuf,
                                         const DisplayConfig &cfg, const FogMix *fog, bool behindKnee = false) noexcept
            {
                const ZMap zm = behindKnee ? zMapFar() : zMapOf(va.z, vb.z, vc.z);
                if (likely(!zm.exact))
                    return drawOn(va, vb, vc, zm, frame, zbuf, cfg, fog);
                return zSplit<Vtx, 0>(va, vb, vc, [&](const Vtx &x, const Vtx &y, const Vtx &z) { return drawOn(x, y, z, zMapOf(x.z, y.z, z.z), frame, zbuf, cfg, fog); });
            }

            PIP3D_NOINLINE bool drawFog(Vtx &va, Vtx &vb, Vtx &vc, uint16_t *frame, ZBuffer *zbuf,
                                        const DisplayConfig &cfg) noexcept
            {
                FogMix fog;
                fog.load();
                const int level = fogTriangleF8(va.z, vb.z, vc.z, -1);
                if (level == 0)
                    return draw(va, vb, vc, frame, zbuf, cfg, nullptr);
                if (level == static_cast<int>(kFogFull))
                {
                    fogFillSolid(fog, Vector3(va.x, va.y, va.z), Vector3(vb.x, vb.y, vb.z), Vector3(vc.x, vc.y, vc.z),
                                 0.0f, frame, zbuf, cfg);
                    return true;
                }
                const float zLow = minf(va.z, minf(vb.z, vc.z));
                const float zHigh = maxf(va.z, maxf(vb.z, vc.z));
                if (zLow < 1.0f || zHigh > 1.3f * zLow)
                    return draw(va, vb, vc, frame, zbuf, cfg, &fog);

                const float fr = static_cast<float>((fog.color >> 11) & 0x1Fu) * (1023.0f / 31.0f);
                const float fg = static_cast<float>((fog.color >> 5) & 0x3Fu) * (1023.0f / 63.0f);
                const float fb = static_cast<float>(fog.color & 0x1Fu) * (1023.0f / 31.0f);
                Vtx *const vs[3] = {&va, &vb, &vc};
                for (Vtx *v : vs)
                {
                    const float a = static_cast<float>(g_fogState.level8[fogIndex(fogDepth(v->z))]) * (1.0f / 256.0f);
                    v->r += (fr - v->r) * a;
                    v->g += (fg - v->g) * a;
                    v->b += (fb - v->b) * a;
                }
                return draw(va, vb, vc, frame, zbuf, cfg, nullptr);
            }
        }

        bool fillGouraud(float x0, float y0, float z0, float x1, float y1, float z1, float x2, float y2, float z2,
                         const float *c0, const float *c1, const float *c2, uint16_t *frame, ZBuffer *zbuf,
                         const DisplayConfig &cfg) noexcept
        {
            if (unlikely(!frame || !zbuf))
                return true;
            constexpr float k = 1023.0f;
            Vtx v0{x0, y0, z0, c0[0] * k, c0[1] * k, c0[2] * k};
            Vtx v1{x1, y1, z1, c1[0] * k, c1[1] * k, c1[2] * k};
            Vtx v2{x2, y2, z2, c2[0] * k, c2[1] * k, c2[2] * k};
            if (unlikely(g_fogState.enabled))
                return drawFog(v0, v1, v2, frame, zbuf, cfg);
            return draw(v0, v1, v2, frame, zbuf, cfg, nullptr);
        }

        bool PIP3D_IRAM_LIT fillGouraudPacked(const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, float bandTop,
                                              uint32_t l0, uint32_t l1, uint32_t l2, uint16_t *frame, ZBuffer *zbuf,
                                              const DisplayConfig &cfg, bool behindKnee) noexcept
        {
            if (unlikely(!frame || !zbuf))
                return true;
            Vtx v0{p0.x, p0.y - bandTop, p0.z, static_cast<float>(l0 & 1023u), static_cast<float>((l0 >> 10) & 1023u),
                   static_cast<float>(l0 >> 20)};
            Vtx v1{p1.x, p1.y - bandTop, p1.z, static_cast<float>(l1 & 1023u), static_cast<float>((l1 >> 10) & 1023u),
                   static_cast<float>(l1 >> 20)};
            Vtx v2{p2.x, p2.y - bandTop, p2.z, static_cast<float>(l2 & 1023u), static_cast<float>((l2 >> 10) & 1023u),
                   static_cast<float>(l2 >> 20)};
            if (unlikely(g_fogState.enabled))
                return drawFog(v0, v1, v2, frame, zbuf, cfg);
            return draw(v0, v1, v2, frame, zbuf, cfg, nullptr, behindKnee);
        }
    }
}
