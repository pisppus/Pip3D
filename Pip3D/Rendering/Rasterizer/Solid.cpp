#include <cstdint>
#include <utility>

#include "Rendering/Rasterizer/Solid.hpp"

#include "Core/Display.hpp"
#include "Math/Dither.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Rasterizer/Edges.hpp"
#include "Rendering/Simd/Common/EdgeMasks.hpp"
#include "Rendering/Simd/Rasterizer/Solid.hpp"

namespace pip3D
{
    namespace Rasterizer::detail
    {
        namespace
        {
#if PIP3D_SIMD
            constexpr float kFlatK[4] = {0.5f, 1e-6f, kSteepPlane, 2147483648.0f};
#endif

            PIP3D_NOINLINE bool fogFace(float z0, float z1, float z2, uint16_t &color) noexcept
            {
                const int f8 = fogTriangleF8(z0, z1, z2, 6);
                if (f8 < 0)
                    return true;
                if (f8 > 0)
                    color = FogMix::now().blend8(color, static_cast<uint32_t>(f8), 128u);
                return false;
            }

            PIP3D_NOINLINE void spanFog(uint16_t *PIP3D_RESTRICT zb, uint16_t *PIP3D_RESTRICT fb, uint32_t count,
                                        int32_t depth, int32_t step, uint32_t x, uint16_t color,
                                        const uint16_t *PIP3D_RESTRICT bayer) noexcept
            {
                const FogState &fs = g_fogState;
                const uint32_t cr = color >> 11, cg = (color >> 5) & 0x3Fu, cb = color & 0x1Fu;
                const uint32_t fr = fs.colorRb >> 11, fg = fs.colorG >> 5, fbl = fs.colorRb & 0x1Fu;
                while (count > 0)
                {
                    const uint32_t left = 8u - (x & 7u);
                    const uint32_t n = count < left ? count : left;
                    const int32_t at = (depth + step * (4 - static_cast<int32_t>(x & 7u))) >> kZDepthShift;
                    const uint32_t mid = static_cast<uint32_t>(at < 0 ? 0 : (at > kZDepthMask ? kZDepthMask : at));
                    const uint32_t f8 = fs.level8[fogIndex(fogDepthOfCode(mid))];
                    const uint32_t keep = 256u - f8;
                    const uint32_t ar = cr * keep + fr * f8, ag = cg * keep + fg * f8, ab = cb * keep + fbl * f8;
                    for (uint32_t i = 0; i < n; ++i, ++zb, ++fb, ++x, depth += step)
                    {
                        const uint16_t d = static_cast<uint16_t>(depth >> kZDepthShift);
                        if (d > (*zb & kZDepthMask))
                        {
                            *zb = d;
                            const uint32_t t = bayer[x & 3];
                            *fb = static_cast<uint16_t>((((ar + t) >> 8) << 11) | (((ag + t) >> 8) << 5) | ((ab + t) >> 8));
                        }
                    }
                    count -= n;
                }
            }

            struct FlatPlane
            {
                int32_t sx, sy;
                int32_t row, row2;
            };

            PIP3D_FORCE_INLINE int setupFlat(TriEdges &e, FlatPlane &z, const Vector3 &a, const Vector3 &b,
                                             const Vector3 &c, float bandTop, const ZMap &zm, int height) noexcept
            {
                const Vector3 *p0 = &a, *p1 = &b, *p2 = &c;
                if (p0->y > p1->y)
                    std::swap(p0, p1);
                if (p1->y > p2->y)
                    std::swap(p1, p2);
                if (p0->y > p1->y)
                    std::swap(p0, p1);
                const float y2 = p2->y - bandTop;
                const int res = setupEdges(e, p0->x, p0->y - bandTop, p1->x, p1->y - bandTop, p2->x, y2, height);
                if (res != EDGE_DRAW)
                    return res;

                const float dz02 = p0->z - p2->z, dz12 = p1->z - p2->z;
                const float dzdx = (dz02 * e.dy12 - e.dy02 * dz12) * e.invDet * zm.gain;
                const float dzdy = (e.dx02 * dz12 - dz02 * e.dx12) * e.invDet * zm.gain;
                int anchor = 0;
                float base;
                if (likely(dzdx * dzdx + dzdy * dzdy < kSteepPlane))
                    base = p2->z * zm.gain + zm.bias - dzdx * p2->x + dzdx * 0.5f;
                else
                {
                    anchor = static_cast<int>(p2->x);
                    base = p2->z * zm.gain + zm.bias - dzdx * (p2->x - static_cast<float>(anchor)) + dzdx * 0.5f;
                }
                const float y2Half = y2 - 0.5f;
                z.sx = static_cast<int32_t>(dzdx);
                z.sy = static_cast<int32_t>(dzdy);
                z.row = zSubMul(zWrap32(base + dzdy * (static_cast<float>(e.from0) - y2Half)), z.sx, anchor);
                z.row2 = e.rows2 ? zSubMul(zWrap32(base + dzdy * (static_cast<float>(e.from0 + e.rows) - y2Half)), z.sx, anchor) : 0;
                return EDGE_DRAW;
            }

            PIP3D_NOINLINE bool drawScalar(const Vector3 &a, const Vector3 &b, const Vector3 &c, float bandTop,
                                           uint16_t color, bool fogOn, uint16_t *frame, uint16_t *zbuf,
                                           const DisplayConfig &cfg, const ZMap &zm) noexcept
            {
                TriEdges e;
                FlatPlane plane;
                const int res = setupFlat(e, plane, a, b, c, bandTop, zm, cfg.height);
                if (res != EDGE_DRAW)
                    return res != EDGE_CULLED;
                const int32_t stride = cfg.rowPixels();
                uint16_t *zp = zbuf + static_cast<size_t>(e.from0) * stride;
                uint16_t *fp = frame + static_cast<size_t>(e.from0) * stride;
                int32_t zrow = plane.row;
                int done = 0;
                forRows(
                    e, e.from0, cfg.minX, cfg.width - 1,
                    [&](int y, int32_t xs, int32_t xe) {
                        uint16_t *z = zp + xs;
                        uint16_t *f = fp + xs;
                        int32_t depth = zrow + plane.sx * xs;
                        uint32_t count = static_cast<uint32_t>(xe - xs + 1);
                        if (fogOn)
                        {
                            spanFog(z, f, count, depth, plane.sx, static_cast<uint32_t>(xs), color, ditherRow8(y));
                            return;
                        }
                        for (; count > 0; --count, ++z, ++f, depth += plane.sx)
                        {
                            const uint16_t d = static_cast<uint16_t>(depth >> kZDepthShift);
                            if (d > (*z & kZDepthMask))
                            {
                                *z = d;
                                *f = color;
                            }
                        }
                    },
                    [&] {
                        zp += stride;
                        fp += stride;
                        zrow = ++done == e.rows && e.rows2 ? plane.row2 : zrow + plane.sy;
                    });
                return true;
            }

#if PIP3D_SIMD
            PIP3D_NOINLINE int setupWide(FlatJob &job, const Vector3 &a, const Vector3 &b, const Vector3 &c, float bandTop,
                                         const ZMap &zm, int height) noexcept
            {
                TriEdges e;
                FlatPlane plane;
                const int res = setupFlat(e, plane, a, b, c, bandTop, zm, height);
                if (res != EDGE_DRAW)
                    return res;
                const int32_t rowBytes = job.rowBytes;
                job.xl = e.xl;
                job.xr = e.xr;
                job.dxl = e.dxl;
                job.dxr = e.dxr;
                job.zrow = plane.row;
                job.zp = job.zRows + e.from0 * rowBytes;
                job.zEnd = job.zp + e.rows * rowBytes;
                job.zEnd2 = 0;
                if (e.rows2)
                {
                    job.xl2 = e.xl2;
                    job.xr2 = e.xr2;
                    job.dxl2 = e.dxl2;
                    job.dxr2 = e.dxr2;
                    job.zrow2 = plane.row2;
                    job.zEnd2 = job.zEnd + e.rows2 * rowBytes;
                }
                const int32_t dz = plane.sx;
                job.dzdx = dz;
                job.dzdy = plane.sy;
                job.dz8 = dz * 8;
                for (int i = 0; i < 4; ++i)
                {
                    job.ramp0[i] = dz * i;
                    job.ramp1[i] = dz * (i + 4);
                }
                return EDGE_DRAW;
            }
#endif
        }

        FlatBrush::FlatBrush(uint16_t *frame, ZBuffer *zbuf, const DisplayConfig &cfg, float bandTop,
                             bool behindKnee) noexcept
            : frame_(frame), zbuf_(zbuf), cfg_(&cfg), bandTop_(bandTop), behindKnee_(behindKnee)
        {
#if PIP3D_SIMD
            uint16_t *const zb = zbuf->data();
            kernel_ = (cfg.width & 7) == 0 &&
                      (((reinterpret_cast<uintptr_t>(zb) | reinterpret_cast<uintptr_t>(frame)) & 15u) == 0);
            direct_ = kernel_ && !g_fogState.enabled;
            const intptr_t zRows = reinterpret_cast<intptr_t>(zb);
            job_.maxX = cfg.width - 1;
            job_.minX = cfg.minX;
            job_.delta = reinterpret_cast<intptr_t>(frame) - zRows;
            job_.rowBytes = cfg.rowPixels() * 2;
            job_.mode = 0;
            job_.tab = reinterpret_cast<intptr_t>(&Simd::edgeMasks.left[0][0]);
            if (unlikely(zbuf->hasShadowEntries()))
            {
                job_.mode = 1;
                uint32_t *mask32 = reinterpret_cast<uint32_t *>(job_.depthMask);
                mask32[0] = mask32[1] = mask32[2] = mask32[3] = 0x7FFF7FFFu;
            }
            job_.bandTop = bandTop;
            job_.height = cfg.height;
            job_.zRows = zRows;
            job_.k = kFlatK;
#else
            direct_ = false;
#endif
        }

        bool FlatBrush::fillSlow(const Vector3 &a, const Vector3 &b, const Vector3 &c, uint16_t color, FaceColor colorOf,
                                 const void *ctx, const ZMap &zm) const noexcept
        {
            if (colorOf)
                color = colorOf(ctx);
            if (zm.exact)
                return zSplit<Vector3, 0>(a, b, c, [&](const Vector3 &v0, const Vector3 &v1, const Vector3 &v2) { return fillFlat(v0, v1, v2, bandTop_, color, nullptr, nullptr, frame_, zbuf_, *cfg_, false); });
            const bool fogOn = g_fogState.enabled && fogFace(a.z, b.z, c.z, color);
#if PIP3D_SIMD
            if (kernel_ && !fogOn)
                return fillKernel(a, b, c, color, nullptr, nullptr, zm);
#endif
            return drawScalar(a, b, c, bandTop_, color, fogOn, frame_, zbuf_->data(), *cfg_, zm);
        }

#if PIP3D_SIMD
        bool FlatBrush::fillRare(const Vector3 &a, const Vector3 &b, const Vector3 &c, FaceColor colorOf, const void *ctx,
                                 const ZMap &zm, uint32_t r) const noexcept
        {
            if (r == 2)
            {
                const int s = setupWide(job_, a, b, c, bandTop_, zm, cfg_->height);
                if (s != EDGE_DRAW)
                    return s != EDGE_CULLED;
                job_.pa = nullptr;
                r = Simd::flatTri(job_);
            }
            if (r == 4)
            {
                job_.color = colorOf(ctx);
                job_.probe = 0;
                job_.pa = nullptr;
                Simd::flatTri(job_);
                return true;
            }
            return r != 1;
        }
#endif

        bool fillFlat(const Vector3 &a, const Vector3 &b, const Vector3 &c, float bandTop, uint16_t color,
                      FaceColor colorOf, const void *ctx, uint16_t *frame, ZBuffer *zbuf,
                      const DisplayConfig &cfg, bool behindKnee) noexcept
        {
            if (unlikely(!frame || !zbuf))
                return false;
            const FlatBrush brush(frame, zbuf, cfg, bandTop, behindKnee);
            return brush.fill(a, b, c, color, colorOf, ctx);
        }
    }
}
