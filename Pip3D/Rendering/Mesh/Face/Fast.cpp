#include "Rendering/Mesh/Job.hpp"
#include "Rendering/Mesh/Face/Loop.hpp"
#include "Rendering/Rasterizer/Gouraud.hpp"
#include "Rendering/Rasterizer/Phong.hpp"
#include "Rendering/Simd/Rasterizer/Gouraud.hpp"
#include "Rendering/Rasterizer/Solid.hpp"
#include "Rendering/Rasterizer/Textured/Textured.hpp"
#include "Rendering/Rasterizer/Textured/Shared.hpp"
#include "Core/Os.hpp"
#include "Resources/Missing.hpp"

namespace pip3D::detail::mesh
{
    IRAM_ATTR PIP3D_NOINLINE_HOT bool skipFace(const InstanceJob &j, const Vector3 &a, const Vector3 &b,
                                               const Vector3 &c) noexcept
    {
        constexpr float kMargin = 1.0f / 64.0f;
        const float x0 = minf(a.x, minf(b.x, c.x)) + (0.5f - kMargin);
        const float y0 = minf(a.y, minf(b.y, c.y)) + (0.5f - kMargin);
        if (x0 < 0.0f || y0 < 0.0f)
            return false;
        const float x1 = maxf(a.x, maxf(b.x, c.x)) + (0.5f + kMargin);
        const float y1 = maxf(a.y, maxf(b.y, c.y)) + (0.5f + kMargin);
        int32_t cx0 = static_cast<int32_t>(x0), cx1 = static_cast<int32_t>(x1) - 1;
        int32_t cy0 = static_cast<int32_t>(y0), cy1 = static_cast<int32_t>(y1) - 1;
        if (cx1 < cx0 || cy1 < cy0)
            return true;
        if ((cx1 - cx0 + 1) * (cy1 - cy0 + 1) > 20)
            return false;
        const DisplayConfig &cfg = *j.dst.cfg;
        cx0 = cx0 > cfg.minX ? cx0 : cfg.minX;
        cx1 = cx1 < cfg.width - 1 ? cx1 : cfg.width - 1;
        cy0 = (cy0 > j.bandTop ? cy0 : j.bandTop) - j.bandTop;
        cy1 = (cy1 < j.bandBottom - 1 ? cy1 : j.bandBottom - 1) - j.bandTop;
        if (cx1 < cx0 || cy1 < cy0)
            return true;
        const uint32_t code = zCode(maxf(a.z, maxf(b.z, c.z))) + 2u;
        const uint16_t *row = j.dst.zbuf->data() + static_cast<uint32_t>(cy0) * ZBuffer::kStride;
        for (int32_t y = cy0; y <= cy1; ++y, row += ZBuffer::kStride)
            for (int32_t x = cx0; x <= cx1; ++x)
                if ((row[x] & kZDepthMask) < code)
                    return false;
        return true;
    }

    namespace
    {
        template <typename Draw>
        PIP3D_IRAM_TEX PIP3D_NOINLINE_HOT __attribute__((optimize("no-unswitch-loops"))) void runTex(
            const InstanceJob &j, const ChunkJob &c, const Draw &draw) noexcept
        {
            runFaces(j, c, draw);
        }

        template <typename Draw>
        PIP3D_IRAM_LIT PIP3D_NOINLINE_HOT __attribute__((optimize("no-unswitch-loops"))) void runLit(
            const InstanceJob &j, const ChunkJob &c, const Draw &draw) noexcept
        {
            runFaces(j, c, draw);
        }

        template <typename Draw>
        PIP3D_NOINLINE __attribute__((optimize("no-unswitch-loops"))) void run(const InstanceJob &j, const ChunkJob &c,
                                                                               const Draw &draw) noexcept
        {
            runFaces(j, c, draw);
        }

        PIP3D_NOINLINE_HOT void runGeneric(const InstanceJob &j, const ChunkJob &c) noexcept
        {
            const BandMask bit = j.bandBit;
            for (uint32_t fi = c.fBegin; fi < c.fEnd; ++fi)
            {
                if (c.mask[fi] & bit)
                    drawFace(j, c, fi);
            }
        }

        struct LazyFace
        {
            const InstanceJob *j;
            const ChunkJob *c;
            uint32_t fi;
        };

        uint16_t lazyTint(const void *p) noexcept
        {
            const LazyFace &f = *static_cast<const LazyFace *>(p);
            return faceTint(*f.j, *f.c, f.fi);
        }

        struct FlatSolid
        {
            const InstanceJob &j;
            const ChunkJob &c;
            const uint16_t *lit;
            const Rasterizer::detail::FlatBrush &brush;

            PIP3D_FORCE_INLINE bool operator()(uint32_t fi, const uint8_t *, const Vector3 &p0,
                                               const Vector3 &p1, const Vector3 &p2) const noexcept
            {
                LazyFace f;
                uint16_t color;
                Rasterizer::detail::FaceColor colorOf = nullptr;
                if (unlikely(lit && c.litLazy && c.lit[fi] == kLitUnset))
                {
                    f = {&j, &c, fi};
                    color = 0;
                    colorOf = lazyTint;
                }
                else
                    color = lit ? c.lit[fi] : j.uniformColor;
                return brush.fill(p0, p1, p2, color, colorOf, &f);
            }
        };

        struct GouraudSolid
        {
            const InstanceJob &j;
            const ChunkJob &c;

            PIP3D_FORCE_INLINE bool operator()(uint32_t, const uint8_t *f, const Vector3 &p0,
                                               const Vector3 &p1, const Vector3 &p2) const noexcept
            {
                const uint32_t l0 = vertexLight(j, c, f[0], f[3]);
                const uint32_t l1 = vertexLight(j, c, f[1], f[4]);
                const uint32_t l2 = vertexLight(j, c, f[2], f[5]);
                if (likely(!Rasterizer::detail::g_fogState.enabled))
                    return Rasterizer::detail::fillGouraudPacked(p0, p1, p2, j.dst.bandTop, l0, l1, l2, j.dst.frame, j.dst.zbuf,
                                                                 *j.dst.cfg, c.zFar);
                float v0[3], v1[3], v2[3];
                unpackLight(l0, v0);
                unpackLight(l1, v1);
                unpackLight(l2, v2);
                return fillSmooth(j.dst, p0, p1, p2, v0, v1, v2);
            }
        };

        struct VertexCache
        {
            static constexpr uint32_t kSize = 32;
            int16_t normalTag[kSize];
            int16_t posTag[kSize];
            Vector3 normal[kSize];
            Vector3 pos[kSize];

            void clear() noexcept
            {
                for (uint32_t i = 0; i < kSize; ++i)
                    normalTag[i] = posTag[i] = -1;
            }

            PIP3D_FORCE_INLINE const Vector3 &normalOf(const InstanceJob &j, const ChunkJob &c, uint32_t a) noexcept
            {
                const uint32_t k = a & (kSize - 1);
                if (normalTag[k] != static_cast<int16_t>(a))
                {
                    normalTag[k] = static_cast<int16_t>(a);
                    normal[k] = detail::MeshAccess::attrPackedNormal(*j.mesh, c.attr + a * j.attrRec).unpack(*j.nm);
                }
                return normal[k];
            }

            PIP3D_FORCE_INLINE const Vector3 &posOf(const ChunkXform &xf, const ChunkJob &c, uint32_t v) noexcept
            {
                const uint32_t k = v & (kSize - 1);
                if (posTag[k] != static_cast<int16_t>(v))
                {
                    posTag[k] = static_cast<int16_t>(v);
                    pos[k] = chunkPoint(xf, c.pos + v * c.posRec, c.posRec);
                }
                return pos[k];
            }
        };

        VertexCache *g_vertexCache[os::kCores];
        uint32_t g_vertexCacheUsed = 0;

        VertexCache *vertexCache() noexcept
        {
            g_vertexCacheUsed = g_frameStamp;
            VertexCache *&slot = g_vertexCache[os::coreId()];
            if (unlikely(!slot))
                slot = static_cast<VertexCache *>(memAlloc(sizeof(VertexCache), 4));
            if (likely(slot))
                slot->clear();
            return slot;
        }

        template <bool Table>
        struct PhongSolid
        {
            const InstanceJob &j;
            const ChunkJob &c;
            const Rasterizer::detail::PhongTarget &dst;
            const ::pip3D::detail::shading::PixelEnv &env;
            VertexCache &vc;

            PIP3D_FORCE_INLINE bool operator()(uint32_t, const uint8_t *f, const Vector3 &p0, const Vector3 &p1,
                                               const Vector3 &p2) const noexcept
            {
                if constexpr (Table)
                {
                    float n[3][3];
                    for (int k = 0; k < 3; ++k)
                    {
                        const Vector3 &v = vc.normalOf(j, c, f[3 + k]);
                        n[k][0] = v.x;
                        n[k][1] = v.y;
                        n[k][2] = v.z;
                    }
                    return Rasterizer::detail::fillPhongTable(dst, p0, p1, p2, n, env);
                }
                else
                {
                    Rasterizer::detail::PhongFace face;
                    const ChunkXform &xf = c.xform(j);
                    for (int k = 0; k < 3; ++k)
                    {
                        face.world[k] = vc.posOf(xf, c, f[k]);
                        face.normal[k] = vc.normalOf(j, c, f[3 + k]);
                    }
                    face.r = j.r;
                    face.g = j.g;
                    face.b = j.b;
                    face.camPos = j.camPos;
                    face.lights = j.lights;
                    face.lightCount = j.lightCount;
                    return Rasterizer::detail::fillPhongFull(dst, p0, p1, p2, face, ::pip3D::detail::shading::tables() ? &env : nullptr);
                }
            }
        };

        PIP3D_FORCE_INLINE void cornerUV(const InstanceJob &j, const ChunkJob &c, const uint8_t *f, uint32_t fi,
                                         Rasterizer::TexVertex &a, Rasterizer::TexVertex &b,
                                         Rasterizer::TexVertex &d) noexcept
        {
            if (unlikely(j.bakedUV != nullptr))
            {
                const LightmapUV *q = j.bakedUV + (c.faceBase + fi) * 3u;
                constexpr float k = 1.0f / 65535.0f;
                a.u = static_cast<float>(q[0].u) * k;
                a.v = static_cast<float>(q[0].v) * k;
                b.u = static_cast<float>(q[1].u) * k;
                b.v = static_cast<float>(q[1].v) * k;
                d.u = static_cast<float>(q[2].u) * k;
                d.v = static_cast<float>(q[2].v) * k;
            }
            else if (likely(j.hasUV))
            {
                detail::MeshAccess::attrUV(*j.mesh, c.attr + f[3] * j.attrRec, a.u, a.v);
                detail::MeshAccess::attrUV(*j.mesh, c.attr + f[4] * j.attrRec, b.u, b.v);
                detail::MeshAccess::attrUV(*j.mesh, c.attr + f[5] * j.attrRec, d.u, d.v);
            }
            else
            {
                a.u = a.v = b.u = b.v = d.u = d.v = 0.0f;
            }
        }

        struct TexturedFlat
        {
            const InstanceJob &j;
            const ChunkJob &c;
            const uint16_t *lit;
            const Rasterizer::TexBrush &brush;

            PIP3D_FORCE_INLINE bool operator()(uint32_t fi, const uint8_t *f, const Vector3 &p0,
                                               const Vector3 &p1, const Vector3 &p2) const noexcept
            {
                Rasterizer::TexVertex a, b, d;
                a.x = p0.x;
                a.y = p0.y;
                a.z = p0.z;
                b.x = p1.x;
                b.y = p1.y;
                b.z = p1.z;
                d.x = p2.x;
                d.y = p2.y;
                d.z = p2.z;
                cornerUV(j, c, f, fi, a, b, d);
                const uint16_t tint = lit ? faceTint(j, c, fi) : j.uniformColor;
                return Rasterizer::detail::TexAccess::fillInline(brush, a, b, d, tint, c.zFar);
            }
        };

        struct TexturedQuads : TexturedFlat
        {
            static constexpr bool kQuads = true;

            PIP3D_FORCE_INLINE bool quad(uint32_t, const uint8_t *f, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, const Vector3 &p3,
                                         uint8_t attr) const noexcept
            {
                Rasterizer::TexVertex v[4];
                const Vector3 *p[4] = {&p0, &p1, &p2, &p3};
                const uint8_t a[4] = {f[3], f[4], f[5], attr};
                for (int i = 0; i < 4; ++i)
                {
                    v[i].x = p[i]->x;
                    v[i].y = p[i]->y;
                    v[i].z = p[i]->z;
                    detail::MeshAccess::attrUV(*j.mesh, c.attr + a[i] * j.attrRec, v[i].u, v[i].v);
                }
                return Rasterizer::detail::TexAccess::fillQuad(brush, v, j.uniformColor, c.zFar);
            }
        };

        struct TexturedSmooth
        {
            const InstanceJob &j;
            const ChunkJob &c;
            const Rasterizer::TexBrush &brush;

            PIP3D_FORCE_INLINE bool operator()(uint32_t fi, const uint8_t *f, const Vector3 &p0,
                                               const Vector3 &p1, const Vector3 &p2) const noexcept
            {
                Rasterizer::TexVertex t0, t1, t2;
                cornerUV(j, c, f, fi, t0, t1, t2);
                float v0[3], v1[3], v2[3];
                unpackLight(vertexLight(j, c, f[0], f[3]), v0);
                unpackLight(vertexLight(j, c, f[1], f[4]), v1);
                unpackLight(vertexLight(j, c, f[2], f[5]), v2);
                return Rasterizer::detail::TexAccess::fillSmooth(brush, {p0.x, p0.y, p0.z, t0.u, t0.v, v0[0], v0[1], v0[2]},
                                                                 {p1.x, p1.y, p1.z, t1.u, t1.v, v1[0], v1[1], v1[2]},
                                                                 {p2.x, p2.y, p2.z, t2.u, t2.v, v2[0], v2[1], v2[2]}, c.zFar);
            }
        };

        struct Lightmapped
        {
            const InstanceJob &j;
            const ChunkJob &c;
            const Rasterizer::TexBrush &brush;
            mutable uint32_t sub;

            PIP3D_FORCE_INLINE bool operator()(uint32_t fi, const uint8_t *f, const Vector3 &p0,
                                               const Vector3 &p1, const Vector3 &p2) const noexcept
            {
                Rasterizer::detail::LmVertex v[3] = {{p0.x, p0.y, p0.z, 0.0f, 0.0f, 0.0f, 0.0f},
                                                     {p1.x, p1.y, p1.z, 0.0f, 0.0f, 0.0f, 0.0f},
                                                     {p2.x, p2.y, p2.z, 0.0f, 0.0f, 0.0f, 0.0f}};
                if (j.textured && !c.plain && j.hasUV)
                {
                    for (int k = 0; k < 3; ++k)
                        detail::MeshAccess::attrUV(*j.mesh, c.attr + f[3 + k] * j.attrRec, v[k].u, v[k].v);
                }
                const uint32_t idx = c.faceBase + fi;
                for (int k = 0; k < 3; ++k)
                    InstanceAccess::lightmapUV(*j.instance, idx, k, v[k].mu, v[k].mv);
                float r = j.r, g = j.g, b = j.b;
                if (j.hasSub)
                {
                    while (sub < j.subCount && idx >= detail::MeshAccess::subMeshFaceEnd(*j.mesh, sub))
                        ++sub;
                    if (sub < j.subCount)
                    {
                        float sr, sg, sb;
                        detail::MeshAccess::subMeshColor(*j.mesh, sub).toFloat(sr, sg, sb);
                        r *= sr;
                        g *= sg;
                        b *= sb;
                    }
                }
                return Rasterizer::detail::TexAccess::fillLit(brush, v[0], v[1], v[2], {j.atlas, r, g, b}, c.zFar);
            }
        };
    }

    namespace
    {
#if PIP3D_SIMD
        PIP3D_NOINLINE void drawPhongMatte(const InstanceJob &j, const ChunkJob &c, const Rasterizer::detail::PhongTarget &dst,
                                           const ::pip3D::detail::shading::PixelEnv &env, VertexCache &vc)
        {
            Simd::PhongBatch batch;
            batch.kc = &env.simd;
            batch.vk = &Simd::phongVec;
            batch.gk = &Simd::gouraudConst;
            batch.count = 0;
            Rasterizer::detail::PhongTarget shared = dst;
            shared.batch = &batch;
            run(j, c, PhongSolid<true>{j, c, shared, env, vc});
            if (batch.count)
                Simd::phongBatch(batch);
        }

        PIP3D_NOINLINE void drawPhongFull(const InstanceJob &j, const ChunkJob &c, const Rasterizer::detail::PhongTarget &dst,
                                          const ::pip3D::detail::shading::PixelEnv &env, VertexCache &vc)
        {
            Simd::PhongFullBatch batch;
            Rasterizer::detail::initFullBatch(batch, env);
            Rasterizer::detail::PhongTarget shared = dst;
            shared.fbatch = &batch;
            run(j, c, PhongSolid<false>{j, c, shared, env, vc});
            if (batch.count)
                Simd::phongFull(batch);
        }
#endif

        void drawPhongChunk(const InstanceJob &j, const ChunkJob &c)
        {
            VertexCache *vc = vertexCache();
            if (!vc)
            {
                runGeneric(j, c);
                return;
            }
            const Rasterizer::detail::PhongTarget dst{j.dst.frame, j.dst.zbuf, j.dst.cfg, j.dst.bandTop};
            ::pip3D::detail::shading::PixelEnv env;
            env.simdOk = false;
            env.fullOk = false;
            if (::pip3D::detail::shading::tables())
                ::pip3D::detail::shading::prepPixel(j.lights, j.lightCount, j.r, j.g, j.b, env);
            if (phongTable(j.lights, j.lightCount))
            {
#if PIP3D_SIMD
                if (env.simdOk)
                {
                    drawPhongMatte(j, c, dst, env, *vc);
                    return;
                }
#endif
                run(j, c, PhongSolid<true>{j, c, dst, env, *vc});
            }
            else
            {
#if PIP3D_SIMD
                if (env.fullOk)
                {
                    drawPhongFull(j, c, dst, env, *vc);
                    return;
                }
#endif
                run(j, c, PhongSolid<false>{j, c, dst, env, *vc});
            }
        }

        PIP3D_NOINLINE void drawLightmapRun(const InstanceJob &j, const ChunkJob &c)
        {
            const Rasterizer::TexBrush brush = Rasterizer::detail::TexAccess::brush(
                j.textured && !c.plain ? (c.tex ? *c.tex : *j.tex) : Rasterizer::detail::whiteTexture(), j.dst.frame,
                j.dst.zbuf, *j.dst.cfg, j.dst.bandTop, j.dst.tex);
            run(j, c, Lightmapped{j, c, brush, c.sub});
        }

        void drawRun(const InstanceJob &j, const ChunkJob &c)
        {
            if (j.env)
            {
                drawEnvChunk(j, c);
                return;
            }
            if (j.lightmap)
            {
                drawLightmapRun(j, c);
                return;
            }
            if (j.probes && !c.vlit && !(j.mode == SHADING_FLAT && c.lit))
            {
                runGeneric(j, c);
                return;
            }

            const bool flatKnown = (j.mode == SHADING_FLAT) && (j.uniform || c.lit);
            const bool smoothKnown = (j.mode == SHADING_GOURAUD) && c.vlit;
            const bool phongKnown = (j.mode == SHADING_PHONG) && !j.hasSub && j.mesh->hasNormals();
            const uint16_t *lit = j.uniform ? nullptr : c.lit;

            if (j.textured && !c.plain)
            {
                const Rasterizer::TexBrush brush = Rasterizer::detail::TexAccess::brush(
                    c.tex ? *c.tex : *j.tex, j.dst.frame, j.dst.zbuf, *j.dst.cfg, j.dst.bandTop, j.dst.tex);
                if (flatKnown && !lit && !j.bakedUV && MeshAccess::quads(*j.mesh))
                    runTex(j, c, TexturedQuads{{j, c, nullptr, brush}});
                else if (flatKnown)
                    runLit(j, c, TexturedFlat{j, c, lit, brush});
                else if (smoothKnown)
                    run(j, c, TexturedSmooth{j, c, brush});
                else
                    runGeneric(j, c);
            }
            else if (flatKnown)
            {
                const Rasterizer::detail::FlatBrush brush(j.dst.frame, j.dst.zbuf, *j.dst.cfg, j.dst.bandTop, c.zFar);
                runLit(j, c, FlatSolid{j, c, lit, brush});
            }
            else if (smoothKnown)
                runLit(j, c, GouraudSolid{j, c});
            else if (phongKnown)
                drawPhongChunk(j, c);
            else
                runGeneric(j, c);
        }

        const Texture *resolveTexture(const InstanceJob &j, uint32_t sub)
        {
            const Texture *t = detail::MeshAccess::subMeshTexture(*j.mesh, sub);
            if (t)
                return t->data ? t : &g_missingTexture;
            return detail::MeshAccess::subMeshPlain(*j.mesh, sub) ? nullptr : &g_missingTexture;
        }
    }

    void trimVertexCache() noexcept
    {
        if (g_frameStamp - g_vertexCacheUsed <= LightCache::kIdleFrames)
            return;
        for (VertexCache *&slot : g_vertexCache)
        {
            memFree(slot);
            slot = nullptr;
        }
    }

    PIP3D_IRAM_TEX __attribute__((optimize("Os"))) void drawChunk(const InstanceJob &j, const ChunkJob &c)
    {
        if (!j.multiTex)
        {
            drawRun(j, c);
            return;
        }
        ChunkJob part = c;
        uint32_t sub = c.sub;
        uint32_t f = 0;
        const uint32_t count = c.chunk->faceCount;
        while (f < count)
        {
            while (sub + 1 < j.subCount && c.faceBase + f >= detail::MeshAccess::subMeshFaceEnd(*j.mesh, sub))
                ++sub;
            const Texture *tex = sub < j.subCount ? resolveTexture(j, sub) : j.tex;
            uint32_t end = sub < j.subCount ? detail::MeshAccess::subMeshFaceEnd(*j.mesh, sub) - c.faceBase : count;
            while (end < count && sub + 1 < j.subCount && resolveTexture(j, sub + 1) == tex)
                end = detail::MeshAccess::subMeshFaceEnd(*j.mesh, ++sub) - c.faceBase;
            end = end < count ? end : count;
            part.fBegin = static_cast<uint16_t>(f);
            part.fEnd = static_cast<uint16_t>(end);
            part.tex = tex;
            part.plain = tex == nullptr;
            part.sub = sub;
            drawRun(j, part);
            f = end;
        }
    }
}
