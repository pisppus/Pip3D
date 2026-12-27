#pragma once

#include "Core/Platform.hpp"
#include "Camera/Camera.hpp"
#include "Camera/Frustum.hpp"
#include "Camera/Culling.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Rendering/Mesh/Instance.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Math/Vector.hpp"
#include "Math/Matrix.hpp"
#include "Resources/Lightmap.hpp"
#include "Rendering/Lighting/Light.hpp"
#include "Rendering/Lighting/Shading/Kernel.hpp"
#include "Rendering/Mesh/Chunk/Pool.hpp"
#include "Rendering/Simd/Mesh/Light.hpp"
#include "Rendering/Mesh/Face/Full.hpp"
#include "Rendering/Rasterizer/Textured/Textured.hpp"
#include "Resources/CubeMap.hpp"
#include "Resources/Texture.hpp"

namespace pip3D::detail::mesh
{
    struct LitMemo;
    struct ProbeSample
    {
        float sunVis;
        float skyAO;
        float staticR, staticG, staticB;
    };

    struct BakedState
    {
        bool lightmaps = false;
        const ProbeGrid *probes = nullptr;
        uint32_t version = 0;
        uint32_t key = 0;
    };
    inline BakedState g_baked PIP3D_FAST_DATA;

    struct ProbeTable
    {
        const uint8_t *data = nullptr;
        const Vector3 *tint = nullptr;

        PIP3D_FORCE_INLINE void sample(uint32_t i, ProbeSample &out) const noexcept
        {
            const uint8_t *p = data + i * 4u;
            out.sunVis = static_cast<float>(p[0]) * (1.0f / 255.0f);
            out.skyAO = static_cast<float>(p[1]) * (1.0f / 255.0f);
            const float l = static_cast<float>(p[2]) * (1.0f / 255.0f);
            const uint8_t ti = p[3] & 3;
            out.staticR = tint[ti].x * l;
            out.staticG = tint[ti].y * l;
            out.staticB = tint[ti].z * l;
        }
    };

    PIP3D_FORCE_INLINE constexpr float sunMod(float sunVis) noexcept { return 0.35f + 0.65f * sunVis; }
    PIP3D_FORCE_INLINE constexpr float skyFaceMod(float skyAO) noexcept { return 0.65f + 0.35f * skyAO; }

    PIP3D_FORCE_INLINE uint32_t packLight(float r, float g, float b) noexcept
    {
        auto q = [](float v) -> uint32_t {
            const int i = static_cast<int>(v * 1023.0f + 0.5f);
            return static_cast<uint32_t>(i < 0 ? 0 : (i > 1023 ? 1023 : i));
        };
        return q(r) | (q(g) << 10) | (q(b) << 20);
    }

    PIP3D_FORCE_INLINE void unpackLight(uint32_t p, float *rgb) noexcept
    {
        constexpr float k = 1.0f / 1023.0f;
        rgb[0] = static_cast<float>(p & 1023u) * k;
        rgb[1] = static_cast<float>((p >> 10) & 1023u) * k;
        rgb[2] = static_cast<float>((p >> 20) & 1023u) * k;
    }

    struct Look
    {
        ShadingMode mode = SHADING_FLAT;
        const CubeMap *env = nullptr;
        bool envFull = false;
        bool lightmap = false;
        bool probes = false;
        bool emissive = false;
        bool uniform = false;
        bool sunOnly = true;
        bool viewLight = false;
        const Texture *baked = nullptr;
    };

    struct InstanceJob
    {
        MeshInstance *instance = nullptr;
        Mesh *mesh = nullptr;
        const AffineMatrix *world = nullptr;
        const NormalMatrix *nm = nullptr;

        Surface dst;
        const ScreenProjector *proj = nullptr;
        int16_t bandTop = 0;
        int16_t bandBottom = 0;
        BandMask bandBit = 0;
        float winL = 0.0f;
        float winR = 0.0f;
        float countFrom = 0.0f;

        Vector3 camPos;
        Vector3 camFwd;
        float nearClip = 0.0f;
        float nearZ = 0.0f;
        bool cull = false;

        ShadingMode mode = SHADING_FLAT;
        bool textured = false;
        bool hasUV = false;
        const LightmapUV *bakedUV = nullptr;
        const Texture *tex = nullptr;
        bool uniform = false;
        uint16_t uniformColor = 0;
        bool lightmap = false;
        const Lightmap *atlas = nullptr;
        const CubeMap *env = nullptr;
        float envK = 1.0f;
        bool probes = false;
        float r = 1.0f, g = 1.0f, b = 1.0f;
        const Light *lights = nullptr;
        int lightCount = 0;
        bool hasSub = false;
        bool multiTex = false;
        uint32_t subCount = 0;

        uint16_t *lit = nullptr;
        LitMemo *memo = nullptr;
        const ::pip3D::detail::shading::LambertEnv *lambert = nullptr;
        uint32_t *vlit = nullptr;
        bool vlitFree = false;
        uint16_t *venv = nullptr;

        const uint8_t *faces = nullptr;
        uint32_t faceStride = 0;
        uint32_t attrRec = 0;
        float qScale = 1.0f;

        uint32_t *total = nullptr;
        uint32_t *culled = nullptr;
    };

    struct ChunkJob
    {
        const MeshChunk *chunk = nullptr;
        const Vector3 *scr = nullptr;
        const BandMask *mask = nullptr;
        uint16_t *lit = nullptr;
        uint32_t *vlit = nullptr;
        const Texture *tex = nullptr;
        uint16_t fBegin = 0;
        uint16_t fEnd = 0;
        BandMask drawn = 0;
        bool zFar = false;
        bool plain = false;
        bool litLazy = false;
        bool vlitLazy = false;
        const uint8_t *faces = nullptr;
        const uint8_t *pos = nullptr;
        const uint8_t *attr = nullptr;
        uint32_t posRec = 0;
        uint32_t faceBase = 0;
        uint32_t attrBase = 0;
        uint32_t posBase = 0;
        ProbeTable probes;
        mutable ChunkXform xf;
        mutable bool xfReady = false;
        mutable uint32_t sub = 0;

        [[nodiscard]] const ChunkXform &xform(const InstanceJob &j) const noexcept
        {
            if (!xfReady)
            {
                xf = chunkXform(*chunk, j.qScale, *j.world);
                xfReady = true;
            }
            return xf;
        }
    };

    struct CameraView
    {
        const Culling::CullView *cull;
        const ScreenProjector *proj;
        float width;
        float lod;
        bool frustum;
        bool backfaces;
    };

    bool buildChunkList(const MeshInstance &inst, ChunkList &list, ChunkPool *const *pools,
                        const CameraView &view, uint32_t viewVersion);

    int pickLights(const Vector3 &center, float radius, const Light *all, int allCount,
                   Light *out, int maxLights);
    uint16_t uniformLight(const InstanceJob &j);

    void fillLit(const InstanceJob &j, const ChunkJob &c, uint16_t *out);
    inline constexpr uint16_t kLitUnset = 0xFFFFu;
    uint16_t litFace(const InstanceJob &j, const ChunkJob &c, uint32_t fi);

    PIP3D_FORCE_INLINE uint16_t faceTint(const InstanceJob &j, const ChunkJob &c, uint32_t fi) noexcept
    {
        uint16_t v = c.lit[fi];
        if (c.litLazy && unlikely(v == kLitUnset))
        {
            v = litFace(j, c, fi);
            c.lit[fi] = v;
        }
        return v;
    }
    void fillVertexLit(const InstanceJob &j, const ChunkJob &c, uint32_t *out);
#if PIP3D_SIMD
    struct EnvBatch
    {
        bool ready = false;
        Simd::EnvJob env;
    };
    void reflectVertices(const InstanceJob &j, const ChunkJob &c, EnvBatch &b, const uint16_t *pairs, uint32_t count);
    void lightVertices(const InstanceJob &j, const ChunkJob &c, const uint16_t *pairs, uint32_t count, uint32_t *out);
#endif
    inline constexpr uint32_t kVlitUnset = 0xFFFFFFFFu;
    uint32_t litVertex(const InstanceJob &j, const ChunkJob &c, uint32_t posIndex, uint32_t attr);

    PIP3D_FORCE_INLINE uint32_t vertexLight(const InstanceJob &j, const ChunkJob &c, uint32_t posIndex,
                                            uint32_t attr) noexcept
    {
        uint32_t v = c.vlit[attr];
        if (c.vlitLazy && unlikely(v == kVlitUnset))
        {
            v = litVertex(j, c, posIndex, attr);
            c.vlit[attr] = v;
        }
        return v;
    }
    constexpr uint32_t kEnvUnset = 0xFFFFu;
    uint16_t envVertexColor(const InstanceJob &j, const ChunkJob &c, uint32_t posIndex, uint32_t attr);

    void sampleProbes(const InstanceJob &j, const ChunkJob &c, uint8_t *out);

    BandMask projectChunk(const InstanceJob &j, const ScreenProjector &instanceProj, const MeshChunk &chunk,
                          const uint8_t *posRecords, ChunkView out, bool countCulled);
    void drawChunk(const InstanceJob &j, const ChunkJob &c);
    void trimVertexCache() noexcept;
    void drawFace(const InstanceJob &j, const ChunkJob &c, uint32_t fi);

    PIP3D_FORCE_INLINE bool phongTable(const Light *lights, int count) noexcept
    {
        const ShadingParams &sp = getShading();
        if (sp.specularStrength > 0.0f || sp.rimStrength > 0.0f || !::pip3D::detail::shading::tables())
            return false;
        for (int i = 0; i < count; ++i)
        {
            if (lights[i].type != LIGHT_DIRECTIONAL)
                return false;
        }
        return true;
    }

    PIP3D_FORCE_INLINE uint32_t firstBand(const ChunkJob &c, BandMask m) noexcept
    {
        return (m & c.drawn) == 0 ? 1u : 0u;
    }

    PIP3D_FORCE_INLINE uint32_t counts(const InstanceJob &j, const ChunkJob &c, BandMask m, float x0, float x1,
                                       float x2) noexcept
    {
        const float left = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
        return ((m & c.drawn) == 0 && left >= j.countFrom) ? 1u : 0u;
    }
    void drawEnvChunk(const InstanceJob &j, const ChunkJob &c);

    PIP3D_FORCE_INLINE void cornerNormalsOf(const InstanceJob &j, const ChunkJob &c, const uint8_t *rec,
                                            const Vector3 *w, Vector3 *n) noexcept
    {
        if (likely(j.mesh->hasNormals()))
        {
            for (int k = 0; k < 3; ++k)
                n[k] = detail::MeshAccess::attrPackedNormal(*j.mesh, c.attr + rec[3 + k] * j.attrRec).unpack(*j.nm);
            return;
        }
        Vector3 fn = (w[1] - w[0]).cross(w[2] - w[0]);
        const float lenSq = fn.x * fn.x + fn.y * fn.y + fn.z * fn.z;
        if (lenSq > 1e-16f)
            fn = fn * fastInvSqrt(lenSq);
        n[0] = n[1] = n[2] = fn;
    }

    PIP3D_FORCE_INLINE Texture envTexture(const CubeMap &map) noexcept
    {
        Texture t;
        t.data = map.data;
        t.shiftU = t.shiftV = map.shift;
        return t;
    }

    PIP3D_FORCE_INLINE void reflectAt(const InstanceJob &j, const Vector3 &p, const Vector3 &n,
                                      Rasterizer::detail::EnvVertex &o, bool project) noexcept
    {
        const float vx = j.camPos.x - p.x, vy = j.camPos.y - p.y, vz = j.camPos.z - p.z;
        const float k = 2.0f * (n.x * vx + n.y * vy + n.z * vz);
        o.rx = k * n.x - vx;
        o.ry = k * n.y - vy;
        o.rz = k * n.z - vz;
        o.px = p.x;
        o.py = p.y;
        o.pz = p.z;
        if (project && j.env->hasBox())
            cubeProject(j.env->box, p.x, p.y, p.z, o.rx, o.ry, o.rz);
    }

    PIP3D_FORCE_INLINE Rasterizer::detail::EnvShade envShade(const CubeMap &map, float k, float r, float g, float b,
                                                             uint16_t base) noexcept
    {
        Rasterizer::detail::EnvShade s;
        s.map = map.hasBox() ? &map : nullptr;
        s.wr = r * k;
        s.wg = g * k;
        s.wb = b * k;
        if (k < 1.0f)
        {
            const float rest = 1.0f - k;
            s.add = static_cast<uint16_t>((static_cast<uint32_t>(static_cast<float>(base >> 11) * rest) << 11) |
                                          (static_cast<uint32_t>(static_cast<float>((base >> 5) & 63u) * rest) << 5) |
                                          static_cast<uint32_t>(static_cast<float>(base & 31u) * rest));
        }
        return s;
    }
}
