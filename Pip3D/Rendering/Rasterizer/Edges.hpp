#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/FastMath.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Rendering/Simd/Rasterizer/Solid.hpp"

namespace pip3D
{
    namespace Rasterizer::detail
    {
        constexpr int32_t kEdgeOverlap = PIP3D_EDGE_OVERLAP;
        constexpr int32_t kEdgeLeftBias = 32767 - kEdgeOverlap;
        constexpr int32_t kEdgeRightBias = -32769 + kEdgeOverlap;

        struct TriEdges
        {
            float invDet, dx02, dx12, dy02, dy12, x2, y2;
            float yy, xo;
            int from0, rows, rows2;
            int32_t xl, xr, dxl, dxr;
            int32_t xl2, xr2, dxl2, dxr2;
        };

        enum EdgeResult : int
        {
            EDGE_CULLED = 0,
            EDGE_EMPTY = 1,
            EDGE_DRAW = 2
        };

        PIP3D_FORCE_INLINE int32_t toQ16(float v) noexcept
        {
            return static_cast<int32_t>(v * 65536.0f);
        }

        PIP3D_FORCE_INLINE int setupEdges(TriEdges &t, float x0, float y0, float x1, float y1, float x2, float y2,
                                          int height) noexcept
        {
            if (y0 == y2)
                return EDGE_CULLED;

            t.dx02 = x0 - x2;
            t.dx12 = x1 - x2;
            t.dy02 = y0 - y2;
            t.dy12 = y1 - y2;
            const float det = t.dx02 * t.dy12 - t.dy02 * t.dx12;
            if (unlikely(fabsf(det) < 1e-6f))
                return EDGE_CULLED;

            const int rowTop = fastCeil(y0 - 0.5f);
            const int rowMid = fastCeil(y1 - 0.5f);
            const int rowEnd = fastCeil(y2 - 0.5f);
            const int topFrom = rowTop > 0 ? rowTop : 0;
            const int topEnd = rowMid < height ? rowMid : height;
            const int botFrom = rowMid > 0 ? rowMid : 0;
            const int botEnd = rowEnd < height ? rowEnd : height;
            const bool runTop = topFrom < topEnd;
            const bool runBot = botFrom < botEnd;
            if (!runTop && !runBot)
                return EDGE_EMPTY;

            float invLong, invTop, invBot;
            fastReciprocal4(det, y2 - y0, y1 - y0, y2 - y1, t.invDet, invLong, invTop, invBot);

            t.x2 = x2;
            t.y2 = y2;
            t.from0 = runTop ? topFrom : botFrom;
            t.yy = static_cast<float>(t.from0) + 0.5f - y2;
            t.xo = x2 - 0.5f;

            const float longDx = (x2 - x0) * invLong;
            const int32_t longQ = toQ16(longDx);
            t.rows = 0;
            t.rows2 = 0;
            t.xl = t.xr = t.dxl = t.dxr = 0;
            t.xl2 = t.xr2 = t.dxl2 = t.dxr2 = 0;
            if (runTop)
            {
                const float shortDx = (x1 - x0) * invTop;
                const float dy = static_cast<float>(topFrom) + 0.5f - y0;
                int32_t xa = toQ16(x0 + shortDx * dy), xb = toQ16(x0 + longDx * dy);
                int32_t da = toQ16(shortDx), db = longQ;
                if (det > 0.0f)
                {
                    const int32_t tx = xa;
                    xa = xb;
                    xb = tx;
                    const int32_t td = da;
                    da = db;
                    db = td;
                }
                t.xl = xa + kEdgeLeftBias;
                t.xr = xb + kEdgeRightBias;
                t.dxl = da;
                t.dxr = db;
                t.rows = topEnd - topFrom;
            }
            if (runBot)
            {
                const float shortDx = (x2 - x1) * invBot;
                const float cy = static_cast<float>(botFrom) + 0.5f;
                int32_t xa = toQ16(x1 + shortDx * (cy - y1)), xb = toQ16(x0 + longDx * (cy - y0));
                int32_t da = toQ16(shortDx), db = longQ;
                if (det > 0.0f)
                {
                    const int32_t tx = xa;
                    xa = xb;
                    xb = tx;
                    const int32_t td = da;
                    da = db;
                    db = td;
                }
                if (runTop)
                {
                    t.xl2 = xa + kEdgeLeftBias;
                    t.xr2 = xb + kEdgeRightBias;
                    t.dxl2 = da;
                    t.dxr2 = db;
                    t.rows2 = botEnd - botFrom;
                }
                else
                {
                    t.xl = xa + kEdgeLeftBias;
                    t.xr = xb + kEdgeRightBias;
                    t.dxl = da;
                    t.dxr = db;
                    t.rows = botEnd - botFrom;
                }
            }
            return EDGE_DRAW;
        }

        template <typename Tri, typename Span, typename Next>
        PIP3D_FORCE_INLINE void forRows(const Tri &t, int y, int32_t minX, int32_t maxX, Span &&span, Next &&next) noexcept
        {
            int32_t xl = t.xl, xr = t.xr, dxl = t.dxl, dxr = t.dxr, rows = t.rows;
            for (int half = 0; half < 2; ++half)
            {
                for (int n = 0; n < rows; ++n, ++y)
                {
                    int32_t xs = xl >> 16;
                    int32_t xe = xr >> 16;
                    if (xs < minX)
                        xs = minX;
                    if (xe > maxX)
                        xe = maxX;
                    if (xs <= xe)
                        span(y, xs, xe);
                    xl += dxl;
                    xr += dxr;
                    next();
                }
                rows = half == 0 ? t.rows2 : 0;
                if (!rows)
                    break;
                xl = t.xl2;
                xr = t.xr2;
                dxl = t.dxl2;
                dxr = t.dxr2;
            }
        }

        PIP3D_FORCE_INLINE void planeOf(const TriEdges &t, float v0, float v1, float v2, float gain, float &gx,
                                        float &gy, float &row) noexcept
        {
            const float d02 = v0 - v2, d12 = v1 - v2;
            const float k = t.invDet * gain;
            gx = (d02 * t.dy12 - t.dy02 * d12) * k;
            gy = (t.dx02 * d12 - d02 * t.dx12) * k;
            row = v2 * gain + gy * t.yy - gx * t.xo;
        }

        struct DepthPlane
        {
            int32_t sx, sy, row;
        };

        PIP3D_FORCE_INLINE DepthPlane depthPlane(const TriEdges &t, float z0, float z1, float z2, const ZMap &m) noexcept
        {
            const float d02 = z0 - z2, d12 = z1 - z2;
            const float k = t.invDet * m.gain;
            const float gx = (d02 * t.dy12 - t.dy02 * d12) * k;
            const float gy = (t.dx02 * d12 - d02 * t.dx12) * k;
            const float base = z2 * m.gain + m.bias + gy * t.yy;
            DepthPlane p;
            p.sx = static_cast<int32_t>(gx);
            p.sy = static_cast<int32_t>(gy);
            if (likely(gx * gx + gy * gy < kSteepPlane))
            {
                p.row = zWrap32(base - gx * t.xo);
                return p;
            }
            const int rx = static_cast<int>(t.xo);
            p.row = zSubMul(zWrap32(base - gx * (t.xo - static_cast<float>(rx))), p.sx, rx);
            return p;
        }
    }
}
