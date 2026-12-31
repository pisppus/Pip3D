#include <atomic>
#include <optional>

#include "Rendering/Mesh/Job.hpp"
#include "Rendering/Mesh/Face/Loop.hpp"
#include "Rendering/Rasterizer/Solid.hpp"
#include "Rendering/Rasterizer/Gouraud.hpp"
#include "Rendering/Rasterizer/Textured/Textured.hpp"

namespace pip3D::detail::mesh
{
    namespace
    {
        constexpr float kEnvSmall = 8.0f;
        constexpr int32_t kEnvFlat = 1;

        template <typename Draw>
        PIP3D_NOINLINE __attribute__((optimize("no-unswitch-loops"))) void run(const InstanceJob &j, const ChunkJob &c,
                                                                               const Draw &draw) noexcept
        {
            runFaces(j, c, draw);
        }

        PIP3D_FORCE_INLINE bool nearlyEqual(uint32_t a, uint32_t b, uint32_t d) noexcept
        {
            const int32_t kFlat = kEnvFlat;
            const int32_t ra = a >> 11, rb = b >> 11, rd = d >> 11;
            const int32_t ga = (a >> 5) & 63, gb = (b >> 5) & 63, gd = (d >> 5) & 63;
            const int32_t ba = a & 31, bb = b & 31, bd = d & 31;
            const int32_t rh = ra > rb ? (ra > rd ? ra : rd) : (rb > rd ? rb : rd);
            const int32_t rl = ra < rb ? (ra < rd ? ra : rd) : (rb < rd ? rb : rd);
            const int32_t gh = ga > gb ? (ga > gd ? ga : gd) : (gb > gd ? gb : gd);
            const int32_t gl = ga < gb ? (ga < gd ? ga : gd) : (gb < gd ? gb : gd);
            const int32_t bh = ba > bb ? (ba > bd ? ba : bd) : (bb > bd ? bb : bd);
            const int32_t bl = ba < bb ? (ba < bd ? ba : bd) : (bb < bd ? bb : bd);
            return rh - rl <= kFlat && gh - gl <= 2 * kFlat && bh - bl <= kFlat;
        }

        PIP3D_FORCE_INLINE bool smallAxis(float a, float b, float c) noexcept
        {
            const float lo = minf(a, b), hi = maxf(a, b);
            return maxf(hi, c) - minf(lo, c) <= kEnvSmall;
        }

        PIP3D_FORCE_INLINE uint16_t meanColor565(uint32_t a, uint32_t b, uint32_t d) noexcept
        {
            const uint32_t r = ((a >> 11) + (b >> 11) + (d >> 11)) * 21845u >> 16;
            const uint32_t g = (((a >> 5) & 63u) + ((b >> 5) & 63u) + ((d >> 5) & 63u)) * 21845u >> 16;
            const uint32_t bl = ((a & 31u) + (b & 31u) + (d & 31u)) * 21845u >> 16;
            return static_cast<uint16_t>((r << 11) | (g << 5) | bl);
        }

        PIP3D_FORCE_INLINE uint32_t toPacked(uint32_t c) noexcept
        {
            const uint32_t r = c >> 11, g = (c >> 5) & 63u, b = c & 31u;
            return ((r << 5) | r) | ((((g << 4) | (g >> 2))) << 10) | (((b << 5) | b) << 20);
        }

        struct EnvFace
        {
            const InstanceJob &j;
            const ChunkJob &c;
            const uint16_t *lit;
            mutable std::optional<Rasterizer::TexBrush> brush;
            const Rasterizer::detail::FlatBrush &flat;
            const ChunkXform &xf;
            bool pixelsKnown;
#if PIP3D_SIMD
            EnvBatch &batch;
#endif

            static PIP3D_FORCE_INLINE uint16_t loadColor(uint16_t &slot) noexcept
            {
                return std::atomic_ref<uint16_t>(slot).load(std::memory_order_relaxed);
            }

            PIP3D_NOINLINE void vertexMiss(const uint8_t *f, uint16_t *slots, uint32_t *out) const noexcept
            {
#if PIP3D_SIMD
                if (j.envK >= 1.0f)
                {
                    uint16_t pairs[3];
                    uint32_t n = 0;
                    for (int k = 0; k < 3; ++k)
                    {
                        const uint32_t a = f[3 + k];
                        if (out[k] == kEnvUnset && !(k > 0 && a == f[3]) && !(k > 1 && a == f[4]))
                            pairs[n++] = static_cast<uint16_t>(f[k] | (a << 8));
                    }
                    reflectVertices(j, c, batch, pairs, n);
                    for (int k = 0; k < 3; ++k)
                        out[k] = loadColor(slots[f[3 + k]]);
                    return;
                }
#endif
                for (int k = 0; k < 3; ++k)
                {
                    if (out[k] == kEnvUnset)
                    {
                        auto slot = std::atomic_ref<uint16_t>(slots[f[3 + k]]);
                        out[k] = slot.load(std::memory_order_relaxed);
                        if (out[k] == kEnvUnset)
                        {
                            const uint16_t color = envVertexColor(j, c, f[k], f[3 + k]);
                            slot.store(color, std::memory_order_relaxed);
                            out[k] = color;
                        }
                    }
                }
            }

            PIP3D_FORCE_INLINE bool operator()(uint32_t fi, const uint8_t *f, const Vector3 &p0,
                                               const Vector3 &p1, const Vector3 &p2) const noexcept
            {
                if (j.venv && smallAxis(p0.x, p1.x, p2.x) && smallAxis(p0.y, p1.y, p2.y))
                {
                    uint16_t *const slots = j.venv + c.attrBase;
                    uint32_t corner[3] = {loadColor(slots[f[3]]), loadColor(slots[f[4]]), loadColor(slots[f[5]])};
                    if (unlikely(corner[0] == kEnvUnset || corner[1] == kEnvUnset || corner[2] == kEnvUnset))
                        vertexMiss(f, slots, corner);
                    const uint32_t l0 = corner[0], l1 = corner[1], l2 = corner[2];
                    if (likely(!Rasterizer::detail::g_fogState.enabled))
                    {
                        if (nearlyEqual(l0, l1, l2))
                            return flat.fill(p0, p1, p2, meanColor565(l0, l1, l2));
                        return Rasterizer::detail::fillGouraudPacked(p0, p1, p2, j.dst.bandTop, toPacked(l0), toPacked(l1),
                                                                     toPacked(l2), j.dst.frame, j.dst.zbuf, *j.dst.cfg);
                    }
                    return fogged(p0, p1, p2, l0, l1, l2);
                }
                return pixels(fi, f, p0, p1, p2);
            }

            PIP3D_NOINLINE bool fogged(const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                                       uint32_t l0, uint32_t l1, uint32_t l2) const noexcept
            {
                float v0[3], v1[3], v2[3];
                unpackLight(toPacked(l0), v0);
                unpackLight(toPacked(l1), v1);
                unpackLight(toPacked(l2), v2);
                return fillSmooth(j.dst, p0, p1, p2, v0, v1, v2);
            }

            PIP3D_NOINLINE bool pixels(uint32_t fi, const uint8_t *f, const Vector3 &p0,
                                       const Vector3 &p1, const Vector3 &p2) const noexcept
            {
                if (!pixelsKnown)
                {
                    *j.total -= counts(j, c, c.mask[fi], p0.x, p1.x, p2.x);
                    drawFace(j, c, fi);
                    return true;
                }

                Vector3 w[3], n[3];
                for (int k = 0; k < 3; ++k)
                    w[k] = chunkPoint(xf, c.pos + f[k] * c.posRec, c.posRec);
                cornerNormalsOf(j, c, f, w, n);

                Rasterizer::detail::EnvVertex v[3];
                const Vector3 *sp[3] = {&p0, &p1, &p2};
                for (int k = 0; k < 3; ++k)
                {
                    v[k].x = sp[k]->x;
                    v[k].y = sp[k]->y;
                    v[k].z = sp[k]->z;
                    reflectAt(j, w[k], n[k], v[k], false);
                }
                const uint16_t base = j.envK >= 1.0f ? uint16_t(0) : (lit ? lit[fi] : j.uniformColor);
                if (!brush)
                    brush.emplace(Rasterizer::detail::TexAccess::brush(
                        envTexture(*j.env), j.dst.frame, j.dst.zbuf, *j.dst.cfg, j.dst.bandTop, j.dst.tex));
                return Rasterizer::detail::TexAccess::fillEnv(*brush, v[0], v[1], v[2], envShade(*j.env, j.envK, j.r, j.g, j.b, base));
            }
        };
    }

    void drawEnvChunk(const InstanceJob &j, const ChunkJob &c)
    {
        const bool flatKnown = (j.mode == SHADING_FLAT) && (j.uniform || c.lit);
        if (!j.hasSub && !j.probes && (j.venv || j.envK >= 1.0f || flatKnown))
        {
            const Rasterizer::detail::FlatBrush flat(j.dst.frame, j.dst.zbuf, *j.dst.cfg, j.dst.bandTop, false);
#if PIP3D_SIMD
            EnvBatch batch;
            run(j, c, EnvFace{j, c, j.uniform ? nullptr : c.lit, {}, flat, c.xform(j), j.envK >= 1.0f || flatKnown, batch});
#else
            run(j, c, EnvFace{j, c, j.uniform ? nullptr : c.lit, {}, flat, c.xform(j), j.envK >= 1.0f || flatKnown});
#endif
        }
        else
        {
            for (uint32_t fi = c.fBegin; fi < c.fEnd; ++fi)
            {
                if (c.mask[fi] & j.bandBit)
                    drawFace(j, c, fi);
            }
        }
    }
}
