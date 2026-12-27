#pragma once

#include "Geometry/Quant.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"
#include "Geometry/Format.hpp"

namespace pip3D::detail
{
    struct TubeFrame
    {
        Vector3 T, N, B;
    };

    PIP3D_FORCE_INLINE int16_t saturateInt16(int32_t v) noexcept
    {
        return static_cast<int16_t>(v < -32768 ? -32768 : (v > 32767 ? 32767 : v));
    }

    PIP3D_FORCE_INLINE Vector3 transportN(const Vector3 &nPrev, const Vector3 &tPrev, const Vector3 &tCurr,
                                          const Vector3 &delta) noexcept
    {
        const float c1 = delta.dot(delta);
        if (c1 < 1e-8f)
            return nPrev;

        const float invC1 = fastReciprocal(c1);
        const float k1 = 2.0f * delta.dot(nPrev) * invC1;
        const float k1t = 2.0f * delta.dot(tPrev) * invC1;
        const Vector3 nl = nPrev - delta * k1;
        const Vector3 tl = tPrev - delta * k1t;

        const Vector3 v2 = tCurr - tl;
        const float c2 = v2.dot(v2);
        if (c2 < 1e-8f)
            return nl;

        return nl - v2 * (2.0f * v2.dot(nl) * fastReciprocal(c2));
    }

    PIP3D_FORCE_INLINE void startFrame(TubeFrame &f, const Vector3 &first) noexcept
    {
        f.T = first;
        f.T.normalize();
        const Vector3 up(absf(f.T.y) > 0.9f ? Vector3(1, 0, 0) : Vector3(0, 1, 0));
        f.N = f.T.cross(up);
        f.N.normalize();
        f.B = f.T.cross(f.N);
    }

    PIP3D_FORCE_INLINE void nextFrame(TubeFrame *frames, const Vector3 *path, uint8_t i, const Vector3 &tangent) noexcept
    {
        frames[i].T = tangent;
        frames[i].T.normalize();
        frames[i].N = transportN(frames[i - 1].N, frames[i - 1].T, frames[i].T, path[i] - path[i - 1]);
        frames[i].N.normalize();
        frames[i].B = frames[i].T.cross(frames[i].N);
    }

    PIP3D_FORCE_INLINE Vertex quantVertex(float x, float y, float z, float invQ, uint16_t normal, float u, float v) noexcept
    {
        return Vertex(saturateInt16(static_cast<int32_t>(quantRoundF(x * invQ))),
                      saturateInt16(static_cast<int32_t>(quantRoundF(y * invQ))),
                      saturateInt16(static_cast<int32_t>(quantRoundF(z * invQ))), normal, u, v);
    }

    PIP3D_FORCE_INLINE Vector3 tubeDir(const TubeFrame &f, float cn, float sn) noexcept
    {
        return Vector3(cn * f.N.x + sn * f.B.x, cn * f.N.y + sn * f.B.y, cn * f.N.z + sn * f.B.z);
    }

    PIP3D_FORCE_INLINE Vertex tubeVertex(const Vector3 &c, const TubeFrame &f, float cn, float sn, float radius,
                                         float invQ, float u, float v) noexcept
    {
        const Vector3 d = tubeDir(f, cn, sn);
        PackedNormal nrm;
        nrm = PackedNormal(d.x, d.y, d.z);
        return quantVertex(c.x + radius * d.x, c.y + radius * d.y, c.z + radius * d.z, invQ, nrm.data, u, v);
    }
}
