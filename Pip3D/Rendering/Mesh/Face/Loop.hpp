#pragma once

#include "Rendering/Mesh/Job.hpp"

namespace pip3D::detail::mesh
{
    bool skipFace(const InstanceJob &j, const Vector3 &a, const Vector3 &b, const Vector3 &c) noexcept;
    template <typename Draw>
    PIP3D_FORCE_INLINE __attribute__((optimize("no-unswitch-loops"))) void runFaces(const InstanceJob &j, const ChunkJob &c,
                                                                                    const Draw &draw) noexcept
    {
        const BandMask bit = j.bandBit;
        const BandMask *PIP3D_RESTRICT mask = c.mask;
        const Vector3 *PIP3D_RESTRICT scr = c.scr;
        const uint32_t stride = j.faceStride;
        const uint8_t *f = c.faces + c.fBegin * stride;
        const uint32_t count = c.fEnd;
        const bool lazy = c.litLazy || c.vlitLazy;
        uint32_t total = 0, culled = 0;
        constexpr bool kQuads = requires { Draw::kQuads; };

        for (uint32_t fi = c.fBegin; fi < count; ++fi, f += stride)
        {
            const BandMask m = mask[fi];
            if (!(m & bit))
                continue;
            if (unlikely(m & kClipFace))
            {
                drawFace(j, c, fi);
                continue;
            }
            const Vector3 &p0 = scr[f[0]], &p1 = scr[f[1]], &p2 = scr[f[2]];
            if (lazy && skipFace(j, p0, p1, p2))
                continue;
            if constexpr (kQuads)
            {
                if (fi + 1 < count && f[stride] == f[0] && f[stride + 1] == f[2] && f[stride + 3] == f[3] && f[stride + 4] == f[5] &&
                    mask[fi + 1] && !(mask[fi + 1] & kClipFace))
                {
                    const uint32_t both = counts(j, c, m, p0.x, p1.x, p2.x) * 2u;
                    total += both;
                    if (unlikely(!draw.quad(fi, f, p0, p1, p2, scr[f[stride + 2]], f[stride + 5])))
                        culled += both;
                    ++fi;
                    f += stride;
                    continue;
                }
            }
            const uint32_t first = counts(j, c, m, p0.x, p1.x, p2.x);
            total += first;
            if (unlikely(!draw(fi, f, p0, p1, p2)))
                culled += first;
        }
        *j.total += total;
        *j.culled += culled;
    }
}
