#pragma once

#include "Camera/Camera.hpp"
#include "Core/Platform.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Rendering/Lighting/Light.hpp"
#include "Rendering/Lighting/Shading/Shading.hpp"
#include "Rendering/Mesh/Face/Full.hpp"
#include "Rendering/Rasterizer/Solid.hpp"

namespace pip3D::detail::mesh
{
    struct BandRect
    {
        int16_t top, bottom;
        float topF;
    };

    struct ClipFlat
    {
        Vector3 pos;
        float d;
    };

    struct ClipVertLM
    {
        Vector3 pos;
        float u, v;
        float d;
        float lr, lg, lb;
        float mu = 0.0f, mv = 0.0f;
    };

    struct ClipVertSmooth
    {
        Vector3 pos;
        float d;
        float lr, lg, lb;
    };

    struct ClipVertPhong
    {
        Vector3 pos;
        Vector3 normal;
        float d;
    };

    struct ClipVertEnv
    {
        Vector3 pos;
        float d;
        Vector3 r;
    };

    PIP3D_FORCE_INLINE ClipVertEnv lerpVert(const ClipVertEnv &a, const ClipVertEnv &b, float t) noexcept
    {
        ClipVertEnv o;
        o.pos.x = a.pos.x + t * (b.pos.x - a.pos.x);
        o.pos.y = a.pos.y + t * (b.pos.y - a.pos.y);
        o.pos.z = a.pos.z + t * (b.pos.z - a.pos.z);
        o.d = a.d + t * (b.d - a.d);
        o.r.x = a.r.x + t * (b.r.x - a.r.x);
        o.r.y = a.r.y + t * (b.r.y - a.r.y);
        o.r.z = a.r.z + t * (b.r.z - a.r.z);
        return o;
    }

    PIP3D_FORCE_INLINE ClipFlat lerpVert(const ClipFlat &a, const ClipFlat &b, float t) noexcept
    {
        return ClipFlat{Vector3(a.pos.x + t * (b.pos.x - a.pos.x),
                                a.pos.y + t * (b.pos.y - a.pos.y),
                                a.pos.z + t * (b.pos.z - a.pos.z)),
                        a.d + t * (b.d - a.d)};
    }

    PIP3D_FORCE_INLINE ClipVertLM lerpVert(const ClipVertLM &a, const ClipVertLM &b, float t) noexcept
    {
        ClipVertLM r;
        r.pos.x = a.pos.x + t * (b.pos.x - a.pos.x);
        r.pos.y = a.pos.y + t * (b.pos.y - a.pos.y);
        r.pos.z = a.pos.z + t * (b.pos.z - a.pos.z);
        r.u = a.u + t * (b.u - a.u);
        r.v = a.v + t * (b.v - a.v);
        r.d = a.d + t * (b.d - a.d);
        r.lr = a.lr + t * (b.lr - a.lr);
        r.lg = a.lg + t * (b.lg - a.lg);
        r.lb = a.lb + t * (b.lb - a.lb);
        r.mu = a.mu + t * (b.mu - a.mu);
        r.mv = a.mv + t * (b.mv - a.mv);
        return r;
    }

    PIP3D_FORCE_INLINE ClipVertSmooth lerpVert(const ClipVertSmooth &a, const ClipVertSmooth &b, float t) noexcept
    {
        ClipVertSmooth r;
        r.pos.x = a.pos.x + t * (b.pos.x - a.pos.x);
        r.pos.y = a.pos.y + t * (b.pos.y - a.pos.y);
        r.pos.z = a.pos.z + t * (b.pos.z - a.pos.z);
        r.d = a.d + t * (b.d - a.d);
        r.lr = a.lr + t * (b.lr - a.lr);
        r.lg = a.lg + t * (b.lg - a.lg);
        r.lb = a.lb + t * (b.lb - a.lb);
        return r;
    }

    PIP3D_FORCE_INLINE ClipVertPhong lerpVert(const ClipVertPhong &a, const ClipVertPhong &b, float t) noexcept
    {
        ClipVertPhong r;
        r.pos.x = a.pos.x + t * (b.pos.x - a.pos.x);
        r.pos.y = a.pos.y + t * (b.pos.y - a.pos.y);
        r.pos.z = a.pos.z + t * (b.pos.z - a.pos.z);
        r.normal.x = a.normal.x + t * (b.normal.x - a.normal.x);
        r.normal.y = a.normal.y + t * (b.normal.y - a.normal.y);
        r.normal.z = a.normal.z + t * (b.normal.z - a.normal.z);
        r.d = a.d + t * (b.d - a.d);
        return r;
    }

    template <typename Vert>
    PIP3D_HOT int clipTriNear(const Vert *PIP3D_RESTRICT in, const float *PIP3D_RESTRICT d, float nearD,
                              Vert *PIP3D_RESTRICT out, int8_t *PIP3D_RESTRICT outSrc) noexcept
    {
        int n = 0;
        for (int e = 0; e < 3; ++e)
        {
            const int a = e;
            const int b = (e == 2) ? 0 : e + 1;
            const bool inA = d[a] >= nearD;
            const bool inB = d[b] >= nearD;

            if (inA && inB)
            {
                out[n] = in[b];
                outSrc[n++] = static_cast<int8_t>(b);
            }
            else if (inA != inB)
            {
                out[n] = lerpVert(in[a], in[b], (nearD - d[a]) * fastReciprocal(d[b] - d[a]));
                outSrc[n++] = -1;
                if (!inA)
                {
                    out[n] = in[b];
                    outSrc[n++] = static_cast<int8_t>(b);
                }
            }
        }
        return n;
    }

    PIP3D_FORCE_INLINE bool bboxCull(const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                                     const BandRect &band, float left, float width) noexcept
    {
        const float minY = (p0.y < p1.y) ? ((p0.y < p2.y) ? p0.y : p2.y) : ((p1.y < p2.y) ? p1.y : p2.y);
        const float maxY = (p0.y > p1.y) ? ((p0.y > p2.y) ? p0.y : p2.y) : ((p1.y > p2.y) ? p1.y : p2.y);
        if (maxY < band.top || minY >= band.bottom)
            return true;

        const float minX = (p0.x < p1.x) ? ((p0.x < p2.x) ? p0.x : p2.x) : ((p1.x < p2.x) ? p1.x : p2.x);
        const float maxX = (p0.x > p1.x) ? ((p0.x > p2.x) ? p0.x : p2.x) : ((p1.x > p2.x) ? p1.x : p2.x);
        return (maxX < left || minX >= width);
    }

    template <typename Vert, typename Emit>
    PIP3D_HOT bool clipDrawNearFan(const Vert *PIP3D_RESTRICT inVerts, const Vector3 *PIP3D_RESTRICT inProj,
                                   float nearD, float left, float width, const BandRect &band,
                                   const ScreenProjector &viewProj, Emit &&emit)
    {
        Vert clipped[4];
        int8_t src[4];
        const float d[3] = {inVerts[0].d, inVerts[1].d, inVerts[2].d};
        const int outCount = clipTriNear(inVerts, d, nearD, clipped, src);
        if (outCount < 3)
            return false;

        Vector3 proj[4];
        for (int i = 0; i < outCount; ++i)
            proj[i] = (src[i] >= 0) ? inProj[src[i]] : viewProj.project(clipped[i].pos);

        bool drew = false;
        if (!bboxCull(proj[0], proj[1], proj[2], band, left, width))
            drew = emit(proj, clipped, 0, 1, 2);
        if (outCount == 4 && !bboxCull(proj[0], proj[2], proj[3], band, left, width))
            drew |= emit(proj, clipped, 0, 2, 3);
        return drew;
    }
}
