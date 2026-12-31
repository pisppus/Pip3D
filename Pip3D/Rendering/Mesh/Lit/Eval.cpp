#include "Rendering/Mesh/Job.hpp"
#include "Rendering/Mesh/Side.hpp"
#include "Rendering/Simd/Mesh/Light.hpp"

namespace pip3D::detail::mesh
{
    int pickLights(const Vector3 &center, float radius, const Light *all, int allCount,
                   Light *out, int maxLights)
    {
        int count = 0;
        for (int i = 0; i < allCount && count < maxLights; ++i)
        {
            if (all[i].type == LIGHT_DIRECTIONAL)
                out[count++] = all[i];
        }
        if (count >= maxLights)
            return count;

        struct Scored
        {
            int index;
            float score;
        };
        Scored scores[16];
        int scored = 0;

        for (int i = 0; i < allCount && scored < 16; ++i)
        {
            const Light &l = all[i];
            if (l.type != LIGHT_POINT)
                continue;

            const float dx = l.position.x - center.x;
            const float dy = l.position.y - center.y;
            const float dz = l.position.z - center.z;
            const float distSq = dx * dx + dy * dy + dz * dz;

            const float reach = l.range + radius;
            if (l.range > 0.0f && distSq > reach * reach)
                continue;

            float atten = 1.0f;
            if (l.range > 0.0f)
                atten = fastReciprocal(1.0f + distSq * LightAccess::invRangeSq(l));
            scores[scored++] = {i, l.intensity * atten};
        }

        if (scored > maxLights - count)
        {
            for (int i = 1; i < scored; ++i)
            {
                const Scored s = scores[i];
                int k = i - 1;
                while (k >= 0 && scores[k].score < s.score)
                {
                    scores[k + 1] = scores[k];
                    --k;
                }
                scores[k + 1] = s;
            }
        }
        for (int i = 0; i < scored && count < maxLights; ++i)
            out[count++] = all[scores[i].index];
        return count;
    }

    uint16_t uniformLight(const InstanceJob &j)
    {
        const Mesh &m = *j.mesh;
        Vector3 localNormal(0.0f, 1.0f, 0.0f);
        if (m.hasNormals() && detail::MeshAccess::numAttrs(m) > 0)
            localNormal =
                detail::MeshAccess::attrNormal(m, detail::MeshAccess::chunkAttrs(m, detail::MeshAccess::getChunk(m, 0)));
        const Vector3 worldNormal = j.nm->transform(localNormal);

        float lr, lg, lb;
        ::pip3D::detail::shading::lambert(worldNormal, j.lights, j.lightCount, j.r, j.g, j.b, lr, lg, lb);
        return rgbF(lr, lg, lb).rgb565;
    }

    namespace
    {
        PIP3D_FORCE_INLINE void faceColor(const InstanceJob &j, uint32_t faceIdx, uint32_t &sub,
                                          float &r, float &g, float &b) noexcept
        {
            r = j.r;
            g = j.g;
            b = j.b;
            if (!j.hasSub)
                return;
            while (sub < j.subCount && faceIdx >= detail::MeshAccess::subMeshFaceEnd(*j.mesh, sub))
                ++sub;
            if (sub < j.subCount)
            {
                float sr, sg, sb;
                detail::MeshAccess::subMeshColor(*j.mesh, sub).toFloat(sr, sg, sb);
                r = j.r * sr;
                g = j.g * sg;
                b = j.b * sb;
            }
        }

        PIP3D_FORCE_INLINE Vector3 worldPosition(const InstanceJob &j, const ChunkJob &c, uint32_t index) noexcept
        {
            return chunkPoint(c.xform(j), c.pos + index * c.posRec, c.posRec);
        }

        void fillProbeLit(const InstanceJob &j, const ChunkJob &c, uint16_t *out) noexcept
        {
            const ProbeGrid *grid = g_baked.probes;
            const uint32_t count = c.chunk->faceCount;
            uint32_t sub = c.sub;
            Light scaled[4];
            const int lightCount = j.lightCount < 4 ? j.lightCount : 4;
            const uint8_t *f = c.faces;
            for (uint32_t fi = 0; fi < count; ++fi, f += j.faceStride)
            {
                float br, bg, bb;
                faceColor(j, c.faceBase + fi, sub, br, bg, bb);
                const Vector3 v0 = worldPosition(j, c, f[0]);
                const Vector3 v1 = worldPosition(j, c, f[1]);
                const Vector3 v2 = worldPosition(j, c, f[2]);
                float sun = 1.0f, sky = 1.0f, sr = 0.0f, sg = 0.0f, sb = 0.0f;
                if (grid)
                    grid->sampleWithTint((v0 + v1 + v2) * (1.0f / 3.0f), sun, sky, sr, sg, sb);
                const float dim = sunMod(sun), m = skyFaceMod(sky);
                for (int i = 0; i < lightCount; ++i)
                {
                    scaled[i] = j.lights[i];
                    if (scaled[i].type == LIGHT_DIRECTIONAL)
                        LightAccess::dim(scaled[i], dim);
                }
                const float r = clamp(br * m + sr * br, 0.0f, 1.0f);
                const float g = clamp(bg * m + sg * bg, 0.0f, 1.0f);
                const float b = clamp(bb * m + sb * bb, 0.0f, 1.0f);
                float lr, lg, lb;
                ::pip3D::detail::shading::lightFace(v0, v1, v2, scaled, lightCount, r, g, b, lr, lg, lb);
                out[fi] = rgbF(lr, lg, lb).rgb565;
            }
        }

        uint32_t probeVertex(const InstanceJob &j, const ChunkJob &c, uint32_t posIndex, uint32_t attr) noexcept
        {
            const Vector3 pos = worldPosition(j, c, posIndex);
            const Vector3 n = detail::MeshAccess::attrPackedNormal(*j.mesh, c.attr + attr * j.attrRec).unpack(*j.nm);
            float sun = 1.0f, sky = 1.0f, sr = 0.0f, sg = 0.0f, sb = 0.0f;
            if (const ProbeGrid *grid = g_baked.probes)
                grid->sampleWithTint(pos, sun, sky, sr, sg, sb);
            const float m = skyFaceMod(sky);
            float r, g, b;
            ::pip3D::detail::shading::light(pos, n, j.camPos, j.lights, j.lightCount, j.r * m, j.g * m, j.b * m, r, g, b, sunMod(sun));
            return packLight(clamp(r + sr * j.r, 0.0f, 1.0f), clamp(g + sg * j.g, 0.0f, 1.0f), clamp(b + sb * j.b, 0.0f, 1.0f));
        }

        PIP3D_FORCE_INLINE float minNormalSq(const InstanceJob &j, const ChunkJob &c) noexcept
        {
            const float scale = chunkPosDecode(*c.chunk, j.qScale).k;
            const float s2 = scale * scale;
            return 1e-12f * fastReciprocal(s2 * s2);
        }

#if PIP3D_SIMD
        using ::pip3D::detail::shading::LambertEnv;
        static_assert(offsetof(LambertEnv, count) == PIP3D_LE_COUNT && offsetof(LambertEnv, hemiScale) == PIP3D_LE_HEMISCALE);
        static_assert(offsetof(LambertEnv, ambient) == PIP3D_LE_AMBIENT && offsetof(LambertEnv, diffScale) == PIP3D_LE_DIFFSCALE);
        static_assert(offsetof(LambertEnv, invDiffEps) == PIP3D_LE_INVDIFF && offsetof(LambertEnv, satMinusOne) == PIP3D_LE_SAT);
        static_assert(offsetof(LambertEnv, lx) == PIP3D_LE_LX && offsetof(LambertEnv, weight) == PIP3D_LE_WEIGHT);
        static_assert(offsetof(LambertEnv, lr) == PIP3D_LE_LR && offsetof(LambertEnv, lb) == PIP3D_LE_LB);

        PIP3D_FORCE_INLINE Simd::LightJob lightJob(const InstanceJob &j) noexcept
        {
            Simd::LightJob job;
            job.env = j.lambert;
            job.nm = reinterpret_cast<const float *>(j.nm);
            job.base[0] = j.r;
            job.base[1] = j.g;
            job.base[2] = j.b;
            job.hemiEps = ::pip3D::detail::shading::kHemiEps;
            job.diffEps = ::pip3D::detail::shading::kDiffEps;
            job.lum[0] = 0.299f;
            job.lum[1] = 0.587f;
            job.lum[2] = 0.114f;
            job.oct = detail::kOctInvPack;
            return job;
        }

        PIP3D_FORCE_INLINE void lightAttrs(const InstanceJob &j, const ChunkJob &c, uint32_t first, uint32_t count,
                                           uint32_t *out) noexcept
        {
            Simd::LightJob job = lightJob(j);
            job.rec = c.attr + first * j.attrRec + (j.hasUV ? 4u : 0u);
            job.stride = j.attrRec;
            job.count = count;
            job.out = out;
            job.minLenSq = 1e-12f;
            job.scale[0] = job.scale[1] = job.scale[2] = 1023.0f;
            Simd::lightNormals(job);
        }

        PIP3D_FORCE_INLINE void shadeJob(const InstanceJob &j, const ChunkJob &c, Simd::ShadeLight *lights,
                                         Simd::ShadeJob &job) noexcept
        {
            namespace sh = ::pip3D::detail::shading;
            const sh::Derived &d = sh::g_derived;
            const ShadingParams &p = sh::g_params;
            const int count = j.lightCount < 4 ? j.lightCount : 4;
            for (int i = 0; i < count; ++i)
            {
                const Light &l = j.lights[i];
                Simd::ShadeLight &o = lights[i];
                const bool point = l.type == LIGHT_POINT;
                o.x = point ? l.position.x : -l.direction.x;
                o.y = point ? l.position.y : -l.direction.y;
                o.z = point ? l.position.z : -l.direction.z;
                o.weight = l.intensity;
                o.r = LightAccess::r(l);
                o.g = LightAccess::g(l);
                o.b = LightAccess::b(l);
                o.rangeSq = LightAccess::rangeSq(l);
                o.invRangeSq = LightAccess::invRangeSq(l);
                o.kind = !point ? 0u : (l.range > 0.0f ? 1u : 2u);
            }
            job.attr = c.attr + (j.hasUV ? 4u : 0u);
            job.attrStride = j.attrRec;
            job.pos = c.pos;
            job.posRec = c.posRec;
            job.nm = reinterpret_cast<const float *>(j.nm);
            job.xf = c.xform(j).m;
            job.spec = d.specStrength > 0.0f ? sh::g_spec : nullptr;
            job.lights = lights;
            job.lightCount = static_cast<uint32_t>(count);
            job.cam[0] = j.camPos.x;
            job.cam[1] = j.camPos.y;
            job.cam[2] = j.camPos.z;
            job.base[0] = j.r;
            job.base[1] = j.g;
            job.base[2] = j.b;
            job.hemiScale = d.hemiScale;
            job.hemiBase = d.hemiBase2;
            job.ambient = sh::g_ambientScale;
            job.wrap = d.wrap;
            job.diffScale = d.diffScale;
            job.invHemiEps = d.invHemiEps;
            job.invDiffEps = d.invDiffEps;
            job.hemiEps = sh::kHemiEps;
            job.diffEps = sh::kDiffEps;
            job.exposure = p.exposureCoeff * sh::g_exposureScale;
            job.knee = p.toneKnee;
            job.sat = p.saturation - 1.0f;
            job.rim = d.rimStrength;
            job.lum[0] = 0.299f;
            job.lum[1] = 0.587f;
            job.lum[2] = 0.114f;
            job.oct = detail::kOctInvPack;
            job.ramp = sh::kSpecRamp;
            job.three = 3.0f;
            job.halfMin = sh::kHalfMinLenSq;
            job.tiny = 1e-8f;
            job.normMin = 1e-12f;
            job.tableMax = 255.0f;
            job.scale = 1023.0f;
        }
#endif
        PIP3D_FORCE_INLINE void localNormal(const ChunkJob &c, const uint8_t *f, float &x, float &y, float &z) noexcept
        {
            if (likely(c.posRec == 3))
            {
                const uint8_t *a = c.pos + f[0] * 3u, *b = c.pos + f[1] * 3u, *d = c.pos + f[2] * 3u;
                const int32_t e1x = b[0] - a[0], e1y = b[1] - a[1], e1z = b[2] - a[2];
                const int32_t e2x = d[0] - a[0], e2y = d[1] - a[1], e2z = d[2] - a[2];
                x = static_cast<float>(e1y * e2z - e1z * e2y);
                y = static_cast<float>(e1z * e2x - e1x * e2z);
                z = static_cast<float>(e1x * e2y - e1y * e2x);
                return;
            }
            float ax, ay, az, bx, by, bz, cx, cy, cz;
            chunkRecord(c.pos + f[0] * c.posRec, c.posRec, ax, ay, az);
            chunkRecord(c.pos + f[1] * c.posRec, c.posRec, bx, by, bz);
            chunkRecord(c.pos + f[2] * c.posRec, c.posRec, cx, cy, cz);
            const float e1x = bx - ax, e1y = by - ay, e1z = bz - az;
            const float e2x = cx - ax, e2y = cy - ay, e2z = cz - az;
            x = e1y * e2z - e1z * e2y;
            y = e1z * e2x - e1x * e2z;
            z = e1x * e2y - e1y * e2x;
        }

#if !PIP3D_SIMD
        constexpr int kLitLanes = 2;

        void litLanes(const InstanceJob &j, const ChunkJob &c, const ::pip3D::detail::shading::LambertEnv &env,
                      float minLenSq, const uint32_t *face, int lanes, uint32_t &sub, uint16_t *colors) noexcept
        {
            float nx[kLitLanes], ny[kLitLanes], nz[kLitLanes];
            float br[kLitLanes], bg[kLitLanes], bb[kLitLanes];
            for (int k = 0; k < lanes; ++k)
            {
                faceColor(j, c.faceBase + face[k], sub, br[k], bg[k], bb[k]);
                float lx, ly, lz;
                localNormal(c, c.faces + face[k] * j.faceStride, lx, ly, lz);
                const Vector3 n = j.nm->transformRaw(Vector3(lx, ly, lz));
                const float lenSq = n.x * n.x + n.y * n.y + n.z * n.z;
                const float inv = (lenSq > minLenSq) ? fastInvSqrt(lenSq) : 0.0f;
                nx[k] = n.x * inv;
                ny[k] = n.y * inv;
                nz[k] = n.z * inv;
            }
            for (int k = lanes; k < kLitLanes; ++k)
            {
                nx[k] = nx[0];
                ny[k] = ny[0];
                nz[k] = nz[0];
                br[k] = br[0];
                bg[k] = bg[0];
                bb[k] = bb[0];
            }

            float lr[kLitLanes], lg[kLitLanes], lb[kLitLanes];
            ::pip3D::detail::shading::batchRaw<kLitLanes>(env, nx, ny, nz, br, bg, bb, lr, lg, lb);
            for (int k = 0; k < lanes; ++k)
            {
                const uint16_t color = rgbF(lr[k], lg[k], lb[k]).rgb565;
                colors[k] = color == kLitUnset ? static_cast<uint16_t>(kLitUnset - 32u) : color;
            }
        }
#endif
    }

    void fillLit(const InstanceJob &j, const ChunkJob &c, uint16_t *out)
    {
        const uint32_t count = c.chunk->faceCount;
        uint32_t sub = c.sub;
        if (j.probes)
        {
            fillProbeLit(j, c, out);
            return;
        }
#if PIP3D_SIMD
        Simd::LightJob job = lightJob(j);
        job.stride = j.faceStride;
        job.pos = c.pos;
        job.posRec = c.posRec;
        job.minLenSq = minNormalSq(j, c);
        job.scale[0] = job.scale[2] = 31.0f;
        job.scale[1] = 63.0f;
        for (uint32_t fi = 0; fi < count;)
        {
            faceColor(j, c.faceBase + fi, sub, job.base[0], job.base[1], job.base[2]);
            uint32_t end = count;
            if (j.hasSub && sub < j.subCount)
            {
                const uint32_t last = detail::MeshAccess::subMeshFaceEnd(*j.mesh, sub) - c.faceBase;
                end = last < count ? last : count;
            }
            job.rec = c.faces + fi * j.faceStride;
            job.count = end - fi;
            job.out = out + fi;
            Simd::lightFaces(job);
            fi = end;
        }
#else
        const float minLenSq = minNormalSq(j, c);
        uint32_t face[kLitLanes];
        for (uint32_t fi = 0; fi < count; fi += kLitLanes)
        {
            const int lanes = count - fi < static_cast<uint32_t>(kLitLanes) ? static_cast<int>(count - fi) : kLitLanes;
            for (int k = 0; k < lanes; ++k)
                face[k] = fi + static_cast<uint32_t>(k);
            litLanes(j, c, *j.lambert, minLenSq, face, lanes, sub, out + fi);
        }
#endif
    }

    uint16_t litFace(const InstanceJob &j, const ChunkJob &c, uint32_t fi)
    {
        float br, bg, bb;
        faceColor(j, c.faceBase + fi, c.sub, br, bg, bb);
        float lx, ly, lz;
        localNormal(c, c.faces + fi * j.faceStride, lx, ly, lz);

        const float l1 = absf(lx) + absf(ly) + absf(lz);
        LitMemo &memo = *j.memo;
        uint32_t key = 0xFFFFFFFFu, slot = 0;
        if (likely(l1 >= 0.5f))
        {
            const float inv = fastReciprocal(l1);
            float ox = lx * inv, oy = ly * inv;
            if (lz < 0.0f)
            {
                const float fx = 1.0f - absf(oy), fy = 1.0f - absf(ox);
                ox = ox < 0.0f ? -fx : fx;
                oy = oy < 0.0f ? -fy : fy;
            }
            const uint32_t qx = static_cast<uint32_t>(ox * 127.5f + 128.0f);
            const uint32_t qy = static_cast<uint32_t>(oy * 127.5f + 128.0f);
            key = (qx << 8 | qy) | (c.sub << 16);
            slot = (qx * 5u + qy * 3u) & (LitMemo::kSize - 1u);
            if (memo.key[slot] == key)
                return memo.color[slot];
        }

        const Vector3 n = j.nm->transformRaw(Vector3(lx, ly, lz));
        const float lenSq = n.x * n.x + n.y * n.y + n.z * n.z;
        const float inv = lenSq > minNormalSq(j, c) ? fastInvSqrt(lenSq) : 0.0f;
        const float nx = n.x * inv, ny = n.y * inv, nz = n.z * inv;
        float lr, lg, lb;
        ::pip3D::detail::shading::batchRaw<1>(*j.lambert, &nx, &ny, &nz, &br, &bg, &bb, &lr, &lg, &lb);
        uint16_t color = rgbF(lr, lg, lb).rgb565;
        color = color == kLitUnset ? static_cast<uint16_t>(kLitUnset - 32u) : color;
        memo.key[slot] = key;
        memo.color[slot] = color;
        return color;
    }

    uint32_t litVertex(const InstanceJob &j, const ChunkJob &c, uint32_t posIndex, uint32_t attr)
    {
        if (j.probes)
            return probeVertex(j, c, posIndex, attr);
#if PIP3D_SIMD
        if (j.vlitFree)
        {
            uint32_t packed;
            lightAttrs(j, c, attr, 1, &packed);
            return packed;
        }
#endif
        const Vector3 n = detail::MeshAccess::attrPackedNormal(*j.mesh, c.attr + attr * j.attrRec).unpack(*j.nm);
        const Vector3 pos = j.vlitFree ? Vector3(0.0f, 0.0f, 0.0f) : worldPosition(j, c, posIndex);
        float r, g, b;
        ::pip3D::detail::shading::light(pos, n, j.camPos, j.lights, j.lightCount, j.r, j.g, j.b, r, g, b);
        return packLight(r, g, b);
    }

#if PIP3D_SIMD
    void lightVertices(const InstanceJob &j, const ChunkJob &c, const uint16_t *pairs, uint32_t count, uint32_t *out)
    {
        Simd::ShadeLight lights[4];
        Simd::ShadeJob job;
        shadeJob(j, c, lights, job);
        job.pairs = pairs;
        job.count = count;
        job.out = out;
        Simd::lightView(job);
    }
#endif

#if PIP3D_SIMD
    void reflectVertices(const InstanceJob &j, const ChunkJob &c, EnvBatch &b, const uint16_t *pairs, uint32_t count)
    {
        if (!b.ready)
        {
            b.ready = true;
            const CubeMap &map = *j.env;
            Simd::EnvJob &e = b.env;
            e.attr = c.attr + (j.hasUV ? 4u : 0u);
            e.attrStride = j.attrRec;
            e.pos = c.pos;
            e.posRec = c.posRec;
            e.out = j.venv + c.attrBase;
            e.nm = reinterpret_cast<const float *>(j.nm);
            e.xf = c.xform(j).m;
            e.box = map.hasBox() ? map.box : nullptr;
            e.data = map.data;
            e.shift = map.shift;
            e.last = map.size() - 1u;
            e.cam[0] = j.camPos.x;
            e.cam[1] = j.camPos.y;
            e.cam[2] = j.camPos.z;
            e.mul[0] = j.r * (1.0f / 31.0f);
            e.mul[1] = j.g * (1.0f / 63.0f);
            e.mul[2] = j.b * (1.0f / 31.0f);
            e.oct = detail::kOctInvPack;
            e.normMin = 1e-12f;
            e.eps = 1.0e-6f;
            e.big = 1.0e30f;
            e.big29 = 1.0e29f;
            e.tiny = 1.0e-20f;
            e.size = static_cast<float>(map.size());
            e.five = 31.0f;
            e.six = 63.0f;
            e.white = j.r == 1.0f && j.g == 1.0f && j.b == 1.0f;
        }
        b.env.pairs = pairs;
        b.env.count = count;
        Simd::envView(b.env);
    }
#endif

    void fillVertexLit(const InstanceJob &j, const ChunkJob &c, uint32_t *out)
    {
        const MeshChunk &chunk = *c.chunk;
        if (j.probes)
        {
            uint32_t done[8] = {};
            const uint8_t *f = c.faces;
            for (uint32_t fi = 0; fi < chunk.faceCount; ++fi, f += j.faceStride)
                for (int k = 0; k < 3; ++k)
                {
                    const uint32_t a = f[3 + k];
                    if (done[a >> 5] & (1u << (a & 31)))
                        continue;
                    done[a >> 5] |= 1u << (a & 31);
                    out[a] = probeVertex(j, c, f[k], a);
                }
            return;
        }

        if (j.vlitFree)
        {
#if PIP3D_SIMD
            lightAttrs(j, c, 0, chunk.attrCount, out);
#else
            for (uint32_t a = 0; a < chunk.attrCount; ++a)
            {
                const Vector3 n = detail::MeshAccess::attrPackedNormal(*j.mesh, c.attr + a * j.attrRec).unpack(*j.nm);
                float r, g, b;
                ::pip3D::detail::shading::light(Vector3(0.0f, 0.0f, 0.0f), n, j.camPos,
                                                j.lights, j.lightCount, j.r, j.g, j.b, r, g, b);
                out[a] = packLight(r, g, b);
            }
#endif
            return;
        }

        uint32_t done[8] = {};
        const uint32_t stride = j.faceStride;
        const uint8_t *f = c.faces;
#if PIP3D_SIMD
        constexpr uint32_t kBatch = 64;
        uint16_t pairs[kBatch];
        uint32_t held = 0;
        for (uint32_t fi = 0; fi < chunk.faceCount; ++fi, f += stride)
        {
            for (int k = 0; k < 3; ++k)
            {
                const uint32_t a = f[3 + k];
                if (done[a >> 5] & (1u << (a & 31)))
                    continue;
                done[a >> 5] |= 1u << (a & 31);
                pairs[held++] = static_cast<uint16_t>(f[k] | (a << 8));
                if (held == kBatch)
                {
                    lightVertices(j, c, pairs, held, out);
                    held = 0;
                }
            }
        }
        lightVertices(j, c, pairs, held, out);
#else
        for (uint32_t fi = 0; fi < chunk.faceCount; ++fi, f += stride)
        {
            for (int k = 0; k < 3; ++k)
            {
                const uint32_t a = f[3 + k];
                if (done[a >> 5] & (1u << (a & 31)))
                    continue;
                done[a >> 5] |= 1u << (a & 31);
                const Vector3 pos = worldPosition(j, c, f[k]);
                const Vector3 n = detail::MeshAccess::attrPackedNormal(*j.mesh, c.attr + a * j.attrRec).unpack(*j.nm);
                float r, g, b;
                ::pip3D::detail::shading::light(pos, n, j.camPos, j.lights, j.lightCount, j.r, j.g, j.b, r, g, b);
                out[a] = packLight(r, g, b);
            }
        }
#endif
    }

    uint16_t envVertexColor(const InstanceJob &j, const ChunkJob &c, uint32_t posIndex, uint32_t attr)
    {
        const CubeMap &map = *j.env;
        const float k = j.envK, rest = 1.0f - k;
        const Vector3 pos = worldPosition(j, c, posIndex);
        const Vector3 n = detail::MeshAccess::attrPackedNormal(*j.mesh, c.attr + attr * j.attrRec).unpack(*j.nm);
        Rasterizer::detail::EnvVertex v;
        reflectAt(j, pos, n, v, true);
        const CubeHit h = cubeLookup(v.rx, v.ry, v.rz);
        const float s = h.s > 0.0f ? (h.s < 1.0f ? h.s : 1.0f) : 0.0f;
        const float t = h.t > 0.0f ? (h.t < 1.0f ? h.t : 1.0f) : 0.0f;
        const uint32_t size = map.size();
        const uint32_t tx = static_cast<uint32_t>(s * static_cast<float>(size));
        const uint32_t ty = static_cast<uint32_t>(t * static_cast<float>(size));
        const uint16_t e = map.face(h.face)[((ty < size ? ty : size - 1u) << map.shift) | (tx < size ? tx : size - 1u)];

        float r = static_cast<float>(e >> 11) * (k * j.r * (1.0f / 31.0f));
        float g = static_cast<float>((e >> 5) & 63u) * (k * j.g * (1.0f / 63.0f));
        float b = static_cast<float>(e & 31u) * (k * j.b * (1.0f / 31.0f));
        if (rest > 0.0f)
        {
            float lr, lg, lb;
            ::pip3D::detail::shading::light(pos, n, j.camPos, j.lights, j.lightCount, j.r, j.g, j.b, lr, lg, lb);
            r += lr * rest;
            g += lg * rest;
            b += lb * rest;
        }
        r = r < 0.0f ? 0.0f : (r > 1.0f ? 1.0f : r);
        g = g < 0.0f ? 0.0f : (g > 1.0f ? 1.0f : g);
        b = b < 0.0f ? 0.0f : (b > 1.0f ? 1.0f : b);
        const uint32_t packed = (static_cast<uint32_t>(r * 31.0f + 0.5f) << 11) |
                                (static_cast<uint32_t>(g * 63.0f + 0.5f) << 5) | static_cast<uint32_t>(b * 31.0f + 0.5f);
        return static_cast<uint16_t>(packed == kEnvUnset ? kEnvUnset - 1u : packed);
    }

    void sampleProbes(const InstanceJob &j, const ChunkJob &c, uint8_t *out)
    {
        const ProbeGrid *grid = g_baked.probes;
        const bool ok = grid && grid->valid() && detail::InstanceAccess::probes(*j.instance);
        for (uint32_t i = 0; i < c.chunk->posCount; ++i)
        {
            float sun = 1.0f, sky = 1.0f, luma = 0.0f;
            uint8_t tint = 0;
            if (ok)
                grid->sample(worldPosition(j, c, i), sun, sky, luma, tint);
            uint8_t *o = out + i * 4u;
            o[0] = static_cast<uint8_t>(sun * 255.0f + 0.5f);
            o[1] = static_cast<uint8_t>(sky * 255.0f + 0.5f);
            o[2] = static_cast<uint8_t>(luma * 255.0f + 0.5f);
            o[3] = tint;
        }
    }
}
