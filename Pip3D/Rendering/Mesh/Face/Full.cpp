#include "Rendering/Mesh/Job.hpp"
#include "Rendering/Mesh/Face/Clip.hpp"
#include "Rendering/Rasterizer/Phong.hpp"
#include "Rendering/Rasterizer/Gouraud.hpp"
#include "Rendering/Rasterizer/Solid.hpp"
#include "Rendering/Rasterizer/Textured/Textured.hpp"

namespace pip3D::detail::mesh
{
    bool fillSmooth(const Surface &s, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2, const float *c0,
                    const float *c1, const float *c2)
    {
        return Rasterizer::detail::fillGouraud(p0.x, p0.y - s.bandTop, p0.z, p1.x, p1.y - s.bandTop, p1.z, p2.x,
                                               p2.y - s.bandTop, p2.z, c0, c1, c2, s.frame, s.zbuf, *s.cfg);
    }

    bool fillLightmapped(const Surface &s, const Vector3 &p0, const Vector3 &p1, const Vector3 &p2,
                         const LMCorner *c, const Texture *tex, const Lightmap &atlas, float r, float g, float b)
    {
        const Rasterizer::TexBrush brush = Rasterizer::detail::TexAccess::brush(
            tex ? *tex : Rasterizer::detail::whiteTexture(), s.frame, s.zbuf, *s.cfg, s.bandTop, s.tex);
        return Rasterizer::detail::TexAccess::fillLit(brush, {p0.x, p0.y, p0.z, c[0].u, c[0].v, c[0].mu, c[0].mv},
                                                      {p1.x, p1.y, p1.z, c[1].u, c[1].v, c[1].mu, c[1].mv},
                                                      {p2.x, p2.y, p2.z, c[2].u, c[2].v, c[2].mu, c[2].mv}, {&atlas, r, g, b}, false);
    }

    namespace
    {
        struct FaceData
        {
            uint32_t idx;
            const uint8_t *rec;
            const uint16_t *lit;
            const Texture *tex;
            uint32_t pi[3];
            Vector3 p[3];
            Vector3 v[3];
            float d[3];
            float r, g, b;
            bool clipped;
            bool haveWorld;
        };

        PIP3D_FORCE_INLINE BandRect bandOf(const InstanceJob &j) noexcept
        {
            return BandRect{j.bandTop, j.bandBottom, j.dst.bandTop};
        }

        PIP3D_FORCE_INLINE void decodeWorld(const InstanceJob &j, const ChunkJob &c, FaceData &f) noexcept
        {
            if (f.haveWorld)
                return;
            const ChunkXform &xf = c.xform(j);
            for (int k = 0; k < 3; ++k)
                f.v[k] = chunkPoint(xf, c.pos + f.pi[k] * c.posRec, c.posRec);
            f.haveWorld = true;
        }

        PIP3D_FORCE_INLINE float depthOf(const InstanceJob &j, const Vector3 &v) noexcept
        {
            return (v.x - j.camPos.x) * j.camFwd.x + (v.y - j.camPos.y) * j.camFwd.y +
                   (v.z - j.camPos.z) * j.camFwd.z;
        }

        PIP3D_FORCE_INLINE void fillDepth(const InstanceJob &j, FaceData &f) noexcept
        {
            if (f.haveWorld)
            {
                for (int k = 0; k < 3; ++k)
                    f.d[k] = depthOf(j, f.v[k]);
            }
            else
            {
                for (int k = 0; k < 3; ++k)
                    f.d[k] = j.proj->wScale * fastReciprocal(f.p[k].z);
            }
        }

        PIP3D_HOT inline void sampleNow(const MeshInstance *inst, const Vector3 &world, ProbeSample &out) noexcept
        {
            const ProbeGrid *grid = g_baked.probes;
            if (grid && grid->valid() && inst && detail::InstanceAccess::probes(*inst))
            {
                grid->sampleWithTint(world, out.sunVis, out.skyAO, out.staticR, out.staticG, out.staticB);
            }
            else
            {
                out.sunVis = 1.0f;
                out.skyAO = 1.0f;
                out.staticR = out.staticG = out.staticB = 0.0f;
            }
        }

        PIP3D_FORCE_INLINE void probeOf(const InstanceJob &j, const ChunkJob &c, const FaceData &f, int k,
                                        ProbeSample &out) noexcept
        {
            if (c.probes.data)
                c.probes.sample(f.pi[k], out);
            else
                sampleNow(j.instance, f.v[k], out);
        }

        PIP3D_FORCE_INLINE void probeShadeFace(float &outR, float &outG, float &outB,
                                               float faceR, float faceG, float faceB,
                                               const ProbeSample &s) noexcept
        {
            const float m = skyFaceMod(s.skyAO);
            outR = clamp(faceR * m + s.staticR * faceR, 0.0f, 1.0f);
            outG = clamp(faceG * m + s.staticG * faceG, 0.0f, 1.0f);
            outB = clamp(faceB * m + s.staticB * faceB, 0.0f, 1.0f);
        }

        PIP3D_FORCE_INLINE void probeScaleLights(Light *dst, const Light *src, int count,
                                                 const ProbeSample &s) noexcept
        {
            const float k = sunMod(s.sunVis);
            for (int i = 0; i < count; ++i)
            {
                dst[i] = src[i];
                if (dst[i].type == LIGHT_DIRECTIONAL)
                {
                    LightAccess::dim(dst[i], k);
                }
            }
        }

        PIP3D_FORCE_INLINE void probeShadeVertex(const Vector3 &pos, const Vector3 &normal, const Vector3 &camPos,
                                                 const Light *lights, int lightCount,
                                                 float faceR, float faceG, float faceB,
                                                 const ProbeSample &s,
                                                 float &lr, float &lg, float &lb) noexcept
        {
            const float m = skyFaceMod(s.skyAO);
            ::pip3D::detail::shading::light(pos, normal, camPos, lights, lightCount,
                                            faceR * m, faceG * m, faceB * m, lr, lg, lb,
                                            sunMod(s.sunVis));
            lr = clamp(lr + s.staticR * faceR, 0.0f, 1.0f);
            lg = clamp(lg + s.staticG * faceG, 0.0f, 1.0f);
            lb = clamp(lb + s.staticB * faceB, 0.0f, 1.0f);
        }

        void cornerNormals(const InstanceJob &j, const ChunkJob &c, const FaceData &f, Vector3 *n) noexcept
        {
            cornerNormalsOf(j, c, f.rec, f.v, n);
        }

        void cornerLight(const InstanceJob &j, const ChunkJob &c, const FaceData &f, float (*rgb)[3]) noexcept
        {
            if (c.vlit)
            {
                for (int k = 0; k < 3; ++k)
                    unpackLight(vertexLight(j, c, f.rec[k], f.rec[3 + k]), rgb[k]);
                return;
            }

            Vector3 n[3];
            cornerNormals(j, c, f, n);
            for (int k = 0; k < 3; ++k)
            {
                if (j.probes)
                {
                    ProbeSample ps;
                    probeOf(j, c, f, k, ps);
                    probeShadeVertex(f.v[k], n[k], j.camPos, j.lights, j.lightCount, f.r, f.g, f.b, ps,
                                     rgb[k][0], rgb[k][1], rgb[k][2]);
                }
                else
                {
                    ::pip3D::detail::shading::light(f.v[k], n[k], j.camPos, j.lights, j.lightCount,
                                                    f.r, f.g, f.b, rgb[k][0], rgb[k][1], rgb[k][2]);
                }
            }
        }

        struct FaceLight
        {
            alignas(Light) unsigned char raw[sizeof(Light) * 4];
            const Light *lights;
            float r, g, b;

            void init(const InstanceJob &j, const FaceData &f) noexcept
            {
                lights = j.lights;
                r = f.r;
                g = f.g;
                b = f.b;
                if (j.probes)
                {
                    const Vector3 center = (f.v[0] + f.v[1] + f.v[2]) * (1.0f / 3.0f);
                    ProbeSample ps;
                    sampleNow(j.instance, center, ps);
                    Light *scaled = reinterpret_cast<Light *>(raw);
                    probeScaleLights(scaled, j.lights, j.lightCount, ps);
                    lights = scaled;
                    probeShadeFace(r, g, b, f.r, f.g, f.b, ps);
                }
            }
        };

        uint16_t faceLight(const InstanceJob &j, const FaceData &f) noexcept
        {
            if (f.lit)
                return *f.lit;

            FaceLight fl;
            fl.init(j, f);
            float lr, lg, lb;
            ::pip3D::detail::shading::lightFace(f.v[0], f.v[1], f.v[2], fl.lights, j.lightCount, fl.r, fl.g, fl.b,
                                                lr, lg, lb);
            return rgbF(lr, lg, lb).rgb565;
        }

        bool drawLightmapped(const InstanceJob &j, const FaceData &f, const float (*uv)[2]) noexcept
        {
            LMCorner lc[3];
            for (int k = 0; k < 3; ++k)
            {
                lc[k].u = uv ? uv[k][0] : 0.0f;
                lc[k].v = uv ? uv[k][1] : 0.0f;
                InstanceAccess::lightmapUV(*j.instance, f.idx, k, lc[k].mu, lc[k].mv);
            }
            const Texture *tex = uv ? f.tex : nullptr;

            if (!f.clipped)
                return fillLightmapped(j.dst, f.p[0], f.p[1], f.p[2], lc, tex, *j.atlas, f.r, f.g, f.b);

            ClipVertLM cv[3];
            for (int k = 0; k < 3; ++k)
                cv[k] = {f.v[k], lc[k].u, lc[k].v, f.d[k], 0, 0, 0, lc[k].mu, lc[k].mv};
            return clipDrawNearFan<ClipVertLM>(
                cv, f.p, j.nearClip, j.winL, j.winR, bandOf(j), *j.proj,
                [&](const Vector3 *proj, const ClipVertLM *q, int a, int b, int d) -> bool {
                    const LMCorner t[3] = {{q[a].u, q[a].v, q[a].mu, q[a].mv},
                                           {q[b].u, q[b].v, q[b].mu, q[b].mv},
                                           {q[d].u, q[d].v, q[d].mu, q[d].mv}};
                    return fillLightmapped(j.dst, proj[a], proj[b], proj[d], t, tex, *j.atlas, f.r, f.g, f.b);
                });
        }

        bool drawTextured(const InstanceJob &j, const ChunkJob &c, const FaceData &f) noexcept
        {
            float uv[3][2] = {};
            if (j.bakedUV)
            {
                for (int k = 0; k < 3; ++k)
                {
                    const LightmapUV &q = j.bakedUV[f.idx * 3u + static_cast<uint32_t>(k)];
                    uv[k][0] = static_cast<float>(q.u) * (1.0f / 65535.0f);
                    uv[k][1] = static_cast<float>(q.v) * (1.0f / 65535.0f);
                }
            }
            else if (j.hasUV)
            {
                for (int k = 0; k < 3; ++k)
                    detail::MeshAccess::attrUV(*j.mesh, c.attr + f.rec[3 + k] * j.attrRec, uv[k][0], uv[k][1]);
            }

            if (j.lightmap)
                return drawLightmapped(j, f, uv);

            float rgb[3][3] = {};
            bool smooth = false;
            uint16_t tint = 0xFFFF;
            if (j.uniform)
            {
                tint = j.uniformColor;
            }
            else if (f.lit)
            {
                tint = *f.lit;
            }
            else if (j.mode == SHADING_GOURAUD)
            {
                smooth = true;
                cornerLight(j, c, f, rgb);
            }
            else
            {
                tint = faceLight(j, f);
            }

            const Rasterizer::TexBrush brush = Rasterizer::detail::TexAccess::brush(*f.tex, j.dst.frame, j.dst.zbuf,
                                                                                    *j.dst.cfg, j.dst.bandTop, j.dst.tex);
            if (!f.clipped)
            {
                if (smooth)
                    return brush.fillSmooth(
                        {f.p[0].x, f.p[0].y, f.p[0].z, uv[0][0], uv[0][1], rgb[0][0], rgb[0][1], rgb[0][2]},
                        {f.p[1].x, f.p[1].y, f.p[1].z, uv[1][0], uv[1][1], rgb[1][0], rgb[1][1], rgb[1][2]},
                        {f.p[2].x, f.p[2].y, f.p[2].z, uv[2][0], uv[2][1], rgb[2][0], rgb[2][1], rgb[2][2]});
                return brush.fill({f.p[0].x, f.p[0].y, f.p[0].z, uv[0][0], uv[0][1]},
                                  {f.p[1].x, f.p[1].y, f.p[1].z, uv[1][0], uv[1][1]},
                                  {f.p[2].x, f.p[2].y, f.p[2].z, uv[2][0], uv[2][1]}, tint);
            }

            ClipVertLM cv[3];
            for (int k = 0; k < 3; ++k)
                cv[k] = {f.v[k], uv[k][0], uv[k][1], f.d[k], rgb[k][0], rgb[k][1], rgb[k][2]};
            return clipDrawNearFan<ClipVertLM>(
                cv, f.p, j.nearClip, j.winL, j.winR, bandOf(j), *j.proj,
                [&](const Vector3 *proj, const ClipVertLM *q, int a, int b, int d) -> bool {
                    if (smooth)
                        return brush.fillSmooth(
                            {proj[a].x, proj[a].y, proj[a].z, q[a].u, q[a].v, q[a].lr, q[a].lg, q[a].lb},
                            {proj[b].x, proj[b].y, proj[b].z, q[b].u, q[b].v, q[b].lr, q[b].lg, q[b].lb},
                            {proj[d].x, proj[d].y, proj[d].z, q[d].u, q[d].v, q[d].lr, q[d].lg, q[d].lb});
                    return brush.fill({proj[a].x, proj[a].y, proj[a].z, q[a].u, q[a].v},
                                      {proj[b].x, proj[b].y, proj[b].z, q[b].u, q[b].v},
                                      {proj[d].x, proj[d].y, proj[d].z, q[d].u, q[d].v}, tint);
                });
        }

        uint16_t envBase(const InstanceJob &j, const ChunkJob &c, const FaceData &f) noexcept
        {
            if (j.envK >= 1.0f)
                return 0;
            if (j.uniform)
                return j.uniformColor;
            return faceLight(j, f);
        }

        bool drawEnv(const InstanceJob &j, const ChunkJob &c, const FaceData &f) noexcept
        {
            Vector3 n[3];
            cornerNormals(j, c, f, n);
            const Rasterizer::detail::EnvShade shade = envShade(*j.env, j.envK, f.r, f.g, f.b, envBase(j, c, f));
            const Rasterizer::TexBrush brush = Rasterizer::detail::TexAccess::brush(
                envTexture(*j.env), j.dst.frame, j.dst.zbuf, *j.dst.cfg, j.dst.bandTop, j.dst.tex);

            Rasterizer::detail::EnvVertex ev[3];
            if (!f.clipped)
            {
                for (int k = 0; k < 3; ++k)
                {
                    ev[k].x = f.p[k].x;
                    ev[k].y = f.p[k].y;
                    ev[k].z = f.p[k].z;
                    reflectAt(j, f.v[k], n[k], ev[k], false);
                }
                return Rasterizer::detail::TexAccess::fillEnv(brush, ev[0], ev[1], ev[2], shade);
            }

            ClipVertEnv cv[3];
            for (int k = 0; k < 3; ++k)
            {
                Rasterizer::detail::EnvVertex r;
                reflectAt(j, f.v[k], n[k], r, false);
                cv[k] = {f.v[k], f.d[k], Vector3(r.rx, r.ry, r.rz)};
            }
            return clipDrawNearFan<ClipVertEnv>(
                cv, f.p, j.nearClip, j.winL, j.winR, bandOf(j), *j.proj,
                [&](const Vector3 *proj, const ClipVertEnv *q, int a, int b, int d) -> bool {
                    const int idx[3] = {a, b, d};
                    Rasterizer::detail::EnvVertex t[3];
                    for (int k = 0; k < 3; ++k)
                    {
                        t[k] = {proj[idx[k]].x, proj[idx[k]].y, proj[idx[k]].z, q[idx[k]].r.x,
                                q[idx[k]].r.y, q[idx[k]].r.z, q[idx[k]].pos.x, q[idx[k]].pos.y,
                                q[idx[k]].pos.z};
                    }
                    return Rasterizer::detail::TexAccess::fillEnv(brush, t[0], t[1], t[2], shade);
                });
        }

        bool drawFlat(const InstanceJob &j, const FaceData &f) noexcept
        {
            const auto fill = [&](const Vector3 &a, const Vector3 &b, const Vector3 &d, uint16_t color) -> bool {
                return Rasterizer::fillTriangle(a, b, d, j.dst.bandTop, color, j.dst.frame, j.dst.zbuf, *j.dst.cfg);
            };

            if (!f.clipped)
                return fill(f.p[0], f.p[1], f.p[2], j.uniform ? j.uniformColor : faceLight(j, f));

            const bool cached = j.uniform || f.lit;
            const uint16_t color = j.uniform ? j.uniformColor : (f.lit ? *f.lit : uint16_t(0));
            FaceLight fl;
            if (!cached)
                fl.init(j, f);
            ClipFlat cv[3];
            for (int k = 0; k < 3; ++k)
                cv[k] = {f.v[k], f.d[k]};
            return clipDrawNearFan<ClipFlat>(
                cv, f.p, j.nearClip, j.winL, j.winR, bandOf(j), *j.proj,
                [&](const Vector3 *proj, const ClipFlat *q, int a, int b, int d) -> bool {
                    uint16_t shade = color;
                    if (!cached)
                    {
                        float lr, lg, lb;
                        ::pip3D::detail::shading::lightFace(q[a].pos, q[b].pos, q[d].pos, fl.lights, j.lightCount,
                                                            fl.r, fl.g, fl.b, lr, lg, lb);
                        shade = rgbF(lr, lg, lb).rgb565;
                    }
                    return fill(proj[a], proj[b], proj[d], shade);
                });
        }

        bool drawGouraud(const InstanceJob &j, const ChunkJob &c, const FaceData &f) noexcept
        {
            float rgb[3][3];
            cornerLight(j, c, f, rgb);

            if (!f.clipped)
                return fillSmooth(j.dst, f.p[0], f.p[1], f.p[2], rgb[0], rgb[1], rgb[2]);

            ClipVertSmooth cv[3];
            for (int k = 0; k < 3; ++k)
                cv[k] = {f.v[k], f.d[k], rgb[k][0], rgb[k][1], rgb[k][2]};
            return clipDrawNearFan<ClipVertSmooth>(
                cv, f.p, j.nearClip, j.winL, j.winR, bandOf(j), *j.proj,
                [&](const Vector3 *proj, const ClipVertSmooth *q, int a, int b, int d) -> bool {
                    const float ca[3] = {q[a].lr, q[a].lg, q[a].lb};
                    const float cb[3] = {q[b].lr, q[b].lg, q[b].lb};
                    const float cc[3] = {q[d].lr, q[d].lg, q[d].lb};
                    return fillSmooth(j.dst, proj[a], proj[b], proj[d], ca, cb, cc);
                });
        }

        bool drawPhong(const InstanceJob &j, const ChunkJob &c, const FaceData &f) noexcept
        {
            Vector3 n[3];
            cornerNormals(j, c, f, n);

            FaceLight fl;
            fl.init(j, f);

            ::pip3D::detail::shading::PixelEnv env;
            const bool haveEnv = ::pip3D::detail::shading::tables() != nullptr;
            const bool table = phongTable(fl.lights, j.lightCount);
            if (haveEnv)
                ::pip3D::detail::shading::prepPixel(fl.lights, j.lightCount, fl.r, fl.g, fl.b, env);

            const Rasterizer::detail::PhongTarget dst{j.dst.frame, j.dst.zbuf, j.dst.cfg, j.dst.bandTop};
            const auto fillPiece = [&](const Vector3 &a, const Vector3 &b, const Vector3 &d, const Vector3 *pos,
                                       const Vector3 *nrm) -> bool {
                if (table)
                {
                    const float nn[3][3] = {{nrm[0].x, nrm[0].y, nrm[0].z},
                                            {nrm[1].x, nrm[1].y, nrm[1].z},
                                            {nrm[2].x, nrm[2].y, nrm[2].z}};
                    return Rasterizer::detail::fillPhongTable(dst, a, b, d, nn, env);
                }
                Rasterizer::detail::PhongFace pf;
                for (int k = 0; k < 3; ++k)
                {
                    pf.world[k] = pos[k];
                    pf.normal[k] = nrm[k];
                }
                pf.r = fl.r;
                pf.g = fl.g;
                pf.b = fl.b;
                pf.camPos = j.camPos;
                pf.lights = fl.lights;
                pf.lightCount = j.lightCount;
                return Rasterizer::detail::fillPhongFull(dst, a, b, d, pf, haveEnv ? &env : nullptr);
            };

            if (!f.clipped)
                return fillPiece(f.p[0], f.p[1], f.p[2], f.v, n);

            ClipVertPhong cv[3];
            for (int k = 0; k < 3; ++k)
                cv[k] = {f.v[k], n[k], f.d[k]};
            return clipDrawNearFan<ClipVertPhong>(
                cv, f.p, j.nearClip, j.winL, j.winR, bandOf(j), *j.proj,
                [&](const Vector3 *proj, const ClipVertPhong *q, int a, int b, int d) -> bool {
                    const Vector3 pos[3] = {q[a].pos, q[b].pos, q[d].pos};
                    const Vector3 nrm[3] = {q[a].normal, q[b].normal, q[d].normal};
                    return fillPiece(proj[a], proj[b], proj[d], pos, nrm);
                });
        }
    }

    void drawFace(const InstanceJob &j, const ChunkJob &c, uint32_t fi)
    {
        FaceData f;
        f.idx = c.faceBase + fi;
        f.rec = c.faces + static_cast<size_t>(fi) * j.faceStride;
        f.tex = c.tex ? c.tex : j.tex;
        f.lit = nullptr;
        if (c.lit)
        {
            faceTint(j, c, fi);
            f.lit = c.lit + fi;
        }
        for (int k = 0; k < 3; ++k)
        {
            f.pi[k] = f.rec[k];
            f.p[k] = c.scr[f.pi[k]];
        }
        f.haveWorld = false;

        const bool b0 = (f.p[0].z <= 0.0f) | (f.p[0].z > j.nearZ);
        const bool b1 = (f.p[1].z <= 0.0f) | (f.p[1].z > j.nearZ);
        const bool b2 = (f.p[2].z <= 0.0f) | (f.p[2].z > j.nearZ);
        const uint32_t first = (b0 | b1 | b2) ? firstBand(c, c.mask[fi])
                                              : counts(j, c, c.mask[fi], f.p[0].x, f.p[1].x, f.p[2].x);
        if (unlikely(b0 & b1 & b2))
        {
            *j.culled += first;
            return;
        }
        f.clipped = b0 | b1 | b2;

        if (f.clipped)
        {
            decodeWorld(j, c, f);
            if (j.cull)
            {
                const Vector3 e1 = f.v[1] - f.v[0], e2 = f.v[2] - f.v[0];
                const float nx = e1.y * e2.z - e1.z * e2.y;
                const float ny = e1.z * e2.x - e1.x * e2.z;
                const float nz = e1.x * e2.y - e1.y * e2.x;
                if (nx * (f.v[0].x - j.camPos.x) + ny * (f.v[0].y - j.camPos.y) +
                        nz * (f.v[0].z - j.camPos.z) >=
                    0.0f)
                {
                    *j.culled += first;
                    return;
                }
            }
        }
        *j.total += first;

        const bool needsWorld = f.clipped || j.env || j.mode == SHADING_PHONG ||
                                (!j.lightmap && !j.uniform && !(f.lit && j.mode == SHADING_FLAT) &&
                                 !(c.vlit && j.mode == SHADING_GOURAUD));
        if (needsWorld)
            decodeWorld(j, c, f);
        if (f.clipped)
            fillDepth(j, f);

        f.r = j.r;
        f.g = j.g;
        f.b = j.b;
        if (j.hasSub)
        {
            while (c.sub < j.subCount && f.idx >= detail::MeshAccess::subMeshFaceEnd(*j.mesh, c.sub))
                ++c.sub;
            if (c.sub < j.subCount)
            {
                float sr, sg, sb;
                detail::MeshAccess::subMeshColor(*j.mesh, c.sub).toFloat(sr, sg, sb);
                f.r = j.r * sr;
                f.g = j.g * sg;
                f.b = j.b * sb;
            }
        }

        bool drew;
        if (j.env)
        {
            drew = drawEnv(j, c, f);
        }
        else if (j.textured && !c.plain)
        {
            drew = drawTextured(j, c, f);
        }
        else if (j.lightmap)
        {
            drew = drawLightmapped(j, f, nullptr);
        }
        else
        {
            switch (j.mode)
            {
            case SHADING_GOURAUD:
                drew = drawGouraud(j, c, f);
                break;
            case SHADING_PHONG:
                drew = drawPhong(j, c, f);
                break;
            default:
                drew = drawFlat(j, f);
                break;
            }
        }
        if (unlikely(!drew))
            *j.culled += first;
    }
}
