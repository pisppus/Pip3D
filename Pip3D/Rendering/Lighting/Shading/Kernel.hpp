#pragma once

#include <cmath>
#include <cstdint>

#include "Core/Mem.hpp"
#include "Core/Platform.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Lighting/Light.hpp"
#include "Rendering/Lighting/Shading/Shading.hpp"
#include "Rendering/Simd/Rasterizer/Phong.hpp"

namespace pip3D::detail::shading
{
    constexpr float kHemiEps = 0.05f;
    constexpr float kDiffEps = 0.10f;
    constexpr float kSpecRamp = 5.0f;
    constexpr float kHalfMinLenSq = 0.04f;
    constexpr int kSpecSize = 256;
    constexpr uint16_t kIdleFrames = 30;

    struct alignas(16) Derived
    {
        float diffScale;
        float wrap;
        float hemiScale;
        float hemiBase2;
        float rimStrength;
        float specStrength;
        float invHemiEps;
        float invDiffEps;
    };

    constexpr Derived derive(const ShadingParams &p) noexcept
    {
        return {p.diffuseStrength / (1.0f + p.diffuseWrap),
                p.diffuseWrap,
                p.hemiScale,
                2.0f * p.ambientBase,
                p.rimStrength,
                p.specularStrength,
                1.0f / kHemiEps,
                1.0f / kDiffEps};
    }

    struct Tables
    {
        static constexpr int kToneMax = 1535;
        uint16_t amb[513];
        uint16_t diff[513];
        uint16_t tone[kToneMax + 1];
        int32_t satQ8;
    };

    struct ViewTables
    {
        uint16_t *spec;
        uint16_t *rim;
        uint16_t *snv;
    };

    alignas(16) inline Derived g_derived PIP3D_FAST_DATA = derive(balanced());
    inline float *g_spec = nullptr;
    inline float g_specExp = 0.0f;
    inline float g_specStr = 0.0f;
    inline float g_ambientScale = 1.0f;
    inline float g_exposureScale = 1.0f;
    inline uint32_t g_version = 1;
    inline Tables *g_tab = nullptr;
    inline uint16_t g_idle = 0;
    inline ViewTables g_viewStore = {};
    inline ViewTables *g_view = nullptr;
    inline uint32_t g_tabVersion = 0;
    inline float g_tabAmbient = -1.0f;
    inline float g_tabExposure = -1.0f;

    PIP3D_COLD void apply(const ShadingParams &p) noexcept;
    PIP3D_COLD void refreshTables() noexcept;
    PIP3D_COLD void buildSpec() noexcept;
    PIP3D_COLD void buildView() noexcept;
    PIP3D_COLD void buildTables() noexcept;
    PIP3D_COLD void freeTables() noexcept;
    void freeView() noexcept;

    [[nodiscard]] inline uint32_t version() noexcept { return g_version; }
    [[nodiscard]] inline const Tables *tables() noexcept { return g_tab; }
    [[nodiscard]] inline const ViewTables *view() noexcept { return g_view; }

    [[nodiscard]] inline bool viewTerms() noexcept
    {
        return g_derived.specStrength > 0.0f || g_derived.rimStrength > 0.0f;
    }

    inline void prepareTables() noexcept
    {
        g_idle = 0;
        if (likely(g_tab && g_tabVersion == g_version && g_tabAmbient == g_ambientScale &&
                   g_tabExposure == g_exposureScale && (g_view || !viewTerms())))
            return;
        refreshTables();
    }

    inline void setScales(float ambient, float exposure) noexcept
    {
        g_ambientScale = ambient;
        g_exposureScale = exposure;
        if (unlikely(!g_spec) && g_derived.specStrength > 0.0f)
            buildSpec();
    }

    inline void trimTables() noexcept
    {
        if ((g_tab || g_view) && ++g_idle > kIdleFrames)
            freeTables();
    }

    PIP3D_FORCE_INLINE float smoothPositive(float x, float eps, float invEps) noexcept
    {
        if (x <= 0.0f)
            return 0.0f;
        if (x < eps)
        {
            const float u = x * invEps;
            return u * u * (2.0f - u) * eps;
        }
        return x;
    }

    PIP3D_FORCE_INLINE float smoothSelect(float x, float eps, float invEps) noexcept
    {
        float u = x * invEps;
        u = u < 0.0f ? 0.0f : u;
        u = u > 1.0f ? 1.0f : u;
        const float curve = u * u * (2.0f - u) * eps;
        return x >= eps ? x : curve;
    }

    PIP3D_FORCE_INLINE float smoothstep01(float t) noexcept
    {
        if (t <= 0.0f)
            return 0.0f;
        if (t >= 1.0f)
            return 1.0f;
        return t * t * (3.0f - 2.0f * t);
    }

    PIP3D_FORCE_INLINE void toneMap3(float &r, float &g, float &b) noexcept
    {
        const ShadingParams &p = g_params;
        const float exposure = p.exposureCoeff * g_exposureScale;
        const float knee = p.toneKnee;
        const float satLumFactor = p.saturation - 1.0f;

        float ir, ig, ib;
        fastReciprocal3(knee + r, knee + g, knee + b, ir, ig, ib);
        r = (r * exposure) * ir;
        g = (g * exposure) * ig;
        b = (b * exposure) * ib;

        const float lum = r * 0.299f + g * 0.587f + b * 0.114f;
        r += (r - lum) * satLumFactor;
        g += (g - lum) * satLumFactor;
        b += (b - lum) * satLumFactor;

        r = r > 1.0f ? 1.0f : r;
        g = g > 1.0f ? 1.0f : g;
        b = b > 1.0f ? 1.0f : b;
        r = r < 0.0f ? 0.0f : r;
        g = g < 0.0f ? 0.0f : g;
        b = b < 0.0f ? 0.0f : b;
    }

    inline void lambert(const Vector3 &normal, const Light *lights, int lightCount,
                        float baseR, float baseG, float baseB,
                        float &outR, float &outG, float &outB) noexcept
    {
        const Derived &d = g_derived;
        const float nx = normal.x;
        const float ny = normal.y;
        const float nz = normal.z;

        const float hemiLinear = ny * d.hemiScale + d.hemiBase2;
        const float ambientTerm = smoothPositive(hemiLinear, kHemiEps, d.invHemiEps) * g_ambientScale;

        float diffR = ambientTerm;
        float diffG = ambientTerm;
        float diffB = ambientTerm;

        const float wrap = d.wrap;
        const float diffScale = d.diffScale;

        for (int i = 0; i < lightCount; ++i)
        {
            const Light &light = lights[i];
            if (likely(light.type == LIGHT_DIRECTIONAL))
            {
                const float NdotL = nx * (-light.direction.x) +
                                    ny * (-light.direction.y) +
                                    nz * (-light.direction.z);

                const float diff = smoothPositive(NdotL + wrap, kDiffEps, d.invDiffEps) * diffScale;
                const float atten = light.intensity;
                diffR += diff * atten * LightAccess::r(light);
                diffG += diff * atten * LightAccess::g(light);
                diffB += diff * atten * LightAccess::b(light);
            }
        }

        float r = baseR * diffR;
        float g = baseG * diffG;
        float b = baseB * diffB;
        toneMap3(r, g, b);
        outR = r;
        outG = g;
        outB = b;
    }

    struct LambertEnv
    {
        int count;
        float hemiScale, hemiBase2, ambient, wrap, diffScale;
        float invHemiEps, invDiffEps, exposure, knee, satMinusOne;
        float lx[4], ly[4], lz[4];
        float weight[4];
        float lr[4], lg[4], lb[4];
    };

    inline LambertEnv env(const Light *lights, int lightCount) noexcept
    {
        const Derived &d = g_derived;
        const ShadingParams &p = g_params;
        LambertEnv e;
        e.count = 0;
        e.hemiScale = d.hemiScale;
        e.hemiBase2 = d.hemiBase2;
        e.ambient = g_ambientScale;
        e.wrap = d.wrap;
        e.diffScale = d.diffScale;
        e.invHemiEps = d.invHemiEps;
        e.invDiffEps = d.invDiffEps;
        e.exposure = p.exposureCoeff * g_exposureScale;
        e.knee = p.toneKnee;
        e.satMinusOne = p.saturation - 1.0f;
        for (int i = 0; i < lightCount && e.count < 4; ++i)
        {
            const Light &l = lights[i];
            if (l.type != LIGHT_DIRECTIONAL)
                continue;
            const int k = e.count++;
            e.lx[k] = -l.direction.x;
            e.ly[k] = -l.direction.y;
            e.lz[k] = -l.direction.z;
            e.weight[k] = l.intensity;
            e.lr[k] = LightAccess::r(l);
            e.lg[k] = LightAccess::g(l);
            e.lb[k] = LightAccess::b(l);
        }
        return e;
    }

    template <int N>
    PIP3D_FORCE_INLINE void batchRaw(const LambertEnv &__restrict__ e, const float *__restrict__ nx,
                                     const float *__restrict__ ny, const float *__restrict__ nz,
                                     const float *__restrict__ baseR, const float *__restrict__ baseG,
                                     const float *__restrict__ baseB, float *__restrict__ outR,
                                     float *__restrict__ outG, float *__restrict__ outB) noexcept
    {
        float dr[N], dg[N], db[N];
#if defined(__GNUC__)
#pragma GCC unroll 4
#endif
        for (int i = 0; i < N; ++i)
        {
            const float h = ny[i] * e.hemiScale + e.hemiBase2;
            const float a = smoothSelect(h, kHemiEps, e.invHemiEps) * e.ambient;
            dr[i] = dg[i] = db[i] = a;
        }
        for (int l = 0; l < e.count; ++l)
        {
#if defined(__GNUC__)
#pragma GCC unroll 4
#endif
            for (int i = 0; i < N; ++i)
            {
                const float ndl = nx[i] * e.lx[l] + ny[i] * e.ly[l] + nz[i] * e.lz[l];
                const float diff = smoothSelect(ndl + e.wrap, kDiffEps, e.invDiffEps) *
                                   e.diffScale * e.weight[l];
                dr[i] += diff * e.lr[l];
                dg[i] += diff * e.lg[l];
                db[i] += diff * e.lb[l];
            }
        }
#if defined(__GNUC__)
#pragma GCC unroll 4
#endif
        for (int i = 0; i < N; ++i)
        {
            float r = baseR[i] * dr[i];
            float g = baseG[i] * dg[i];
            float b = baseB[i] * db[i];
            float ir, ig, ib;
            fastReciprocal3(e.knee + r, e.knee + g, e.knee + b, ir, ig, ib);
            r = (r * e.exposure) * ir;
            g = (g * e.exposure) * ig;
            b = (b * e.exposure) * ib;
            const float lum = r * 0.299f + g * 0.587f + b * 0.114f;
            r += (r - lum) * e.satMinusOne;
            g += (g - lum) * e.satMinusOne;
            b += (b - lum) * e.satMinusOne;
            outR[i] = r;
            outG[i] = g;
            outB[i] = b;
        }
    }

    template <int N>
    PIP3D_FORCE_INLINE void batch(const LambertEnv &__restrict__ e, const float *__restrict__ nx,
                                  const float *__restrict__ ny, const float *__restrict__ nz,
                                  const float *__restrict__ baseR, const float *__restrict__ baseG,
                                  const float *__restrict__ baseB, float *__restrict__ outR,
                                  float *__restrict__ outG, float *__restrict__ outB) noexcept
    {
        batchRaw<N>(e, nx, ny, nz, baseR, baseG, baseB, outR, outG, outB);
        for (int i = 0; i < N; ++i)
        {
            outR[i] = outR[i] < 0.0f ? 0.0f : (outR[i] > 1.0f ? 1.0f : outR[i]);
            outG[i] = outG[i] < 0.0f ? 0.0f : (outG[i] > 1.0f ? 1.0f : outG[i]);
            outB[i] = outB[i] < 0.0f ? 0.0f : (outB[i] > 1.0f ? 1.0f : outB[i]);
        }
    }

    inline void lightFace(const Vector3 &v0, const Vector3 &v1, const Vector3 &v2,
                          const Light *lights, int lightCount,
                          float baseR, float baseG, float baseB,
                          float &outR, float &outG, float &outB) noexcept
    {
        const float e1x = v1.x - v0.x, e1y = v1.y - v0.y, e1z = v1.z - v0.z;
        const float e2x = v2.x - v0.x, e2y = v2.y - v0.y, e2z = v2.z - v0.z;
        const float nx = e1y * e2z - e1z * e2y;
        const float ny = e1z * e2x - e1x * e2z;
        const float nz = e1x * e2y - e1y * e2x;

        const float nLenSq = nx * nx + ny * ny + nz * nz;
        const float nInvLen = (nLenSq > 1e-12f) ? fastInvSqrt(nLenSq) : 0.0f;
        const Vector3 normal(nx * nInvLen, ny * nInvLen, nz * nInvLen);

        lambert(normal, lights, lightCount, baseR, baseG, baseB, outR, outG, outB);
    }

    PIP3D_FORCE_INLINE float pointLightTerm(const Light &light, float fpx, float fpy, float fpz,
                                            float &ldx, float &ldy, float &ldz) noexcept
    {
        ldx = light.position.x - fpx;
        ldy = light.position.y - fpy;
        ldz = light.position.z - fpz;

        const float distSq = ldx * ldx + ldy * ldy + ldz * ldz;
        if (light.range > 0.0f)
        {
            if (distSq > LightAccess::rangeSq(light))
                return 0.0f;
            if (distSq > 1e-8f)
            {
                const float invDist = fastInvSqrt(distSq);
                ldx *= invDist;
                ldy *= invDist;
                ldz *= invDist;
                return light.intensity *
                       fastReciprocal(1.0f + distSq * LightAccess::invRangeSq(light));
            }
        }
        else if (distSq > 1e-8f)
        {
            const float invDist = fastInvSqrt(distSq);
            ldx *= invDist;
            ldy *= invDist;
            ldz *= invDist;
        }
        return light.intensity;
    }

    PIP3D_FORCE_INLINE float specLookup(const float *spec, float NdotH) noexcept
    {
        const float x = NdotH >= 1.0f ? 255.0f : NdotH * 255.0f;
        const int i = static_cast<int>(x);
        const float f = x - static_cast<float>(i);
        return spec[i] + (spec[i + 1] - spec[i]) * f;
    }

    PIP3D_FORCE_INLINE void shadeHead(const Vector3 &normal, const Vector3 &viewDir, bool specOn,
                                      float baseR, float baseG, float baseB,
                                      float &vdx, float &vdy, float &vdz,
                                      float &rimAmount, float &specNVFalloff,
                                      float &outR, float &outG, float &outB) noexcept
    {
        const Derived &d = g_derived;
        const float nx = normal.x;
        const float ny = normal.y;
        const float nz = normal.z;

        const float hemiLinear = ny * d.hemiScale + d.hemiBase2;
        const float ambientTerm = smoothPositive(hemiLinear, kHemiEps, d.invHemiEps) * g_ambientScale;

        outR = baseR * ambientTerm;
        outG = baseG * ambientTerm;
        outB = baseB * ambientTerm;

        vdx = 0.0f;
        vdy = 0.0f;
        vdz = 0.0f;
        rimAmount = 0.0f;
        specNVFalloff = 0.0f;
        if (specOn || d.rimStrength > 0.0f)
        {
            vdx = viewDir.x;
            vdy = viewDir.y;
            vdz = viewDir.z;

            const float NdotV_raw = nx * vdx + ny * vdy + nz * vdz;
            if (d.rimStrength > 0.0f)
            {
                const float NdotV = NdotV_raw < 0.0f ? 0.0f : NdotV_raw;
                const float rim = 1.0f - NdotV;
                rimAmount = rim * rim * d.rimStrength;
            }
            if (specOn)
                specNVFalloff = smoothstep01(NdotV_raw * kSpecRamp);
        }
    }

    PIP3D_FORCE_INLINE void shadeLightTerm(const Vector3 &normal,
                                           float vdx, float vdy, float vdz,
                                           float ldx, float ldy, float ldz, float atten,
                                           float lr, float lg, float lb,
                                           float specNVFalloff, const float *spec,
                                           float baseR, float baseG, float baseB,
                                           float &outR, float &outG, float &outB) noexcept
    {
        const Derived &d = g_derived;
        const float nx = normal.x;
        const float ny = normal.y;
        const float nz = normal.z;

        const float NdotL = nx * ldx + ny * ldy + nz * ldz;
        if (NdotL <= -d.wrap)
            return;

        float diffuse = smoothPositive(NdotL + d.wrap, kDiffEps, d.invDiffEps) * d.diffScale;
        diffuse *= atten;

        float specular = 0.0f;
        if (spec && NdotL > 0.0f && specNVFalloff > 0.0f)
        {
            const float hx = ldx + vdx;
            const float hy = ldy + vdy;
            const float hz = ldz + vdz;
            const float hLenSq = hx * hx + hy * hy + hz * hz;
            if (hLenSq > kHalfMinLenSq)
            {
                const float invHLen = fastInvSqrt(hLenSq);
                const float NdotH = (nx * hx + ny * hy + nz * hz) * invHLen;
                if (NdotH > 0.0f)
                    specular = specLookup(spec, NdotH) * atten * specNVFalloff;
            }
        }

        outR += (baseR * diffuse + specular) * lr;
        outG += (baseG * diffuse + specular) * lg;
        outB += (baseB * diffuse + specular) * lb;
    }

    PIP3D_FORCE_INLINE void finishLighting(float baseR, float baseG, float baseB, float rimAmount,
                                           float &outR, float &outG, float &outB) noexcept
    {
        if (g_derived.rimStrength > 0.0f && rimAmount > 0.0f)
        {
            outR += baseR * rimAmount * g_ambientScale;
            outG += baseG * rimAmount * g_ambientScale;
            outB += baseB * rimAmount * g_ambientScale;
        }
        toneMap3(outR, outG, outB);
    }

    PIP3D_ALWAYS_INLINE_HOT inline void fullLight(const Vector3 &fragPos, const Vector3 &normal,
                                                  const Vector3 &viewDir, const Light *lights, int lightCount,
                                                  float baseR, float baseG, float baseB,
                                                  float &outR, float &outG, float &outB, float dirScale) noexcept
    {
        if (unlikely(!g_spec) && g_derived.specStrength > 0.0f)
            buildSpec();
        const float *spec = g_derived.specStrength > 0.0f ? g_spec : nullptr;

        float vdx, vdy, vdz;
        float rimAmount, specNVFalloff;
        float r, g, b;

        shadeHead(normal, viewDir, spec != nullptr,
                  baseR, baseG, baseB,
                  vdx, vdy, vdz, rimAmount, specNVFalloff,
                  r, g, b);

        const float fpx = fragPos.x;
        const float fpy = fragPos.y;
        const float fpz = fragPos.z;

        for (int i = 0; i < lightCount; ++i)
        {
            const Light &light = lights[i];
            if (likely(light.type == LIGHT_DIRECTIONAL))
            {
                shadeLightTerm(normal, vdx, vdy, vdz,
                               -light.direction.x, -light.direction.y, -light.direction.z,
                               light.intensity * dirScale,
                               LightAccess::r(light), LightAccess::g(light), LightAccess::b(light),
                               specNVFalloff, spec,
                               baseR, baseG, baseB, r, g, b);
            }
            else if (light.type == LIGHT_POINT)
            {
                float ldx, ldy, ldz;
                const float atten = pointLightTerm(light, fpx, fpy, fpz, ldx, ldy, ldz);
                if (atten > 0.0f)
                    shadeLightTerm(normal, vdx, vdy, vdz, ldx, ldy, ldz, atten,
                                   LightAccess::r(light), LightAccess::g(light), LightAccess::b(light),
                                   specNVFalloff, spec,
                                   baseR, baseG, baseB, r, g, b);
            }
        }

        finishLighting(baseR, baseG, baseB, rimAmount, r, g, b);
        outR = r;
        outG = g;
        outB = b;
    }

    PIP3D_ALWAYS_INLINE_HOT inline void light(const Vector3 &vertexPos, const Vector3 &normal, const Vector3 &camPos,
                                              const Light *lights, int lightCount,
                                              float baseR, float baseG, float baseB,
                                              float &outR, float &outG, float &outB,
                                              float dirScale = 1.0f) noexcept
    {
        Vector3 viewDir;
        if (g_derived.specStrength > 0.0f || g_derived.rimStrength > 0.0f)
        {
            const float dx = camPos.x - vertexPos.x;
            const float dy = camPos.y - vertexPos.y;
            const float dz = camPos.z - vertexPos.z;
            const float distSq = dx * dx + dy * dy + dz * dz;
            const float invLen = (distSq > 1e-8f) ? fastInvSqrt(distSq) : 0.0f;
            viewDir = Vector3(dx * invLen, dy * invLen, dz * invLen);
        }

        fullLight(vertexPos, normal, viewDir, lights, lightCount, baseR, baseG, baseB, outR, outG, outB, dirScale);
    }

    struct PixelEnv
    {
        const uint16_t *amb, *diff, *tone, *spec, *rim, *snv;
        int32_t satQ8, count, br, bg, bb;
        int32_t lx[4], ly[4], lz[4];
        float fx[4], fy[4], fz[4];
        int32_t a[4];
        int32_t cr[4], cg[4], cb[4];
        int32_t wr[4], wg[4], wb[4];
        int32_t point[4];
        int32_t vx, vy, vz;
        bool useView, useSpec, simdOk, fullOk;
        Simd::PhongConst simd;
        Simd::PhongFullConst full;
    };

    inline void prepPixel(const Light *lights, int lightCount, float baseR, float baseG, float baseB,
                          PixelEnv &e) noexcept
    {
        e.amb = g_tab->amb;
        e.diff = g_tab->diff;
        e.tone = g_tab->tone;
        e.satQ8 = g_tab->satQ8;
        e.useSpec = g_view && g_derived.specStrength > 0.0f;
        e.useView = g_view && (e.useSpec || g_derived.rimStrength > 0.0f);
        e.spec = g_view ? g_view->spec : nullptr;
        e.rim = g_view ? g_view->rim : nullptr;
        e.snv = g_view ? g_view->snv : nullptr;
        e.vx = e.vy = e.vz = 0;
        e.count = 0;
        for (int i = 0; i < lightCount && e.count < 4; ++i)
        {
            const Light &l = lights[i];
            const int k = e.count++;
            e.point[k] = l.type == LIGHT_POINT ? 1 : 0;
            e.lx[k] = static_cast<int32_t>(-l.direction.x * 16384.0f);
            e.ly[k] = static_cast<int32_t>(-l.direction.y * 16384.0f);
            e.lz[k] = static_cast<int32_t>(-l.direction.z * 16384.0f);
            e.fx[k] = -l.direction.x;
            e.fy[k] = -l.direction.y;
            e.fz[k] = -l.direction.z;
            e.a[k] = static_cast<int32_t>(l.intensity * 4096.0f);
            e.cr[k] = static_cast<int32_t>(LightAccess::r(l) * 4096.0f);
            e.cg[k] = static_cast<int32_t>(LightAccess::g(l) * 4096.0f);
            e.cb[k] = static_cast<int32_t>(LightAccess::b(l) * 4096.0f);
            const float w = l.intensity * 4096.0f;
            e.wr[k] = static_cast<int32_t>(w * LightAccess::r(l));
            e.wg[k] = static_cast<int32_t>(w * LightAccess::g(l));
            e.wb[k] = static_cast<int32_t>(w * LightAccess::b(l));
        }
        e.br = static_cast<int32_t>(baseR * 4096.0f + 0.5f);
        e.bg = static_cast<int32_t>(baseG * 4096.0f + 0.5f);
        e.bb = static_cast<int32_t>(baseB * 4096.0f + 0.5f);
        e.simdOk = false;
        e.fullOk = false;
#if PIP3D_SIMD
        Simd::PhongConst &k = e.simd;
        k.amb = e.amb;
        k.diff = e.diff;
        k.tone = e.tone;
        k.count = e.count;
        k.br = static_cast<int16_t>(e.br);
        k.bg = static_cast<int16_t>(e.bg);
        k.bb = static_cast<int16_t>(e.bb);
        k.sat = static_cast<int16_t>(e.satQ8);
        bool ok = !e.useView && e.br < 32768 && e.bg < 32768 && e.bb < 32768 && e.satQ8 < 32768;
        for (int i = 0; i < e.count; ++i)
        {
            ok = ok && !e.point[i] && e.wr[i] < 32768 && e.wg[i] < 32768 && e.wb[i] < 32768;
            k.light[i][0] = static_cast<int16_t>(e.lx[i] >> 1);
            k.light[i][1] = static_cast<int16_t>(e.ly[i] >> 1);
            k.light[i][2] = static_cast<int16_t>(e.lz[i] >> 1);
            k.light[i][3] = static_cast<int16_t>(e.wr[i]);
            k.light[i][4] = static_cast<int16_t>(e.wg[i]);
            k.light[i][5] = static_cast<int16_t>(e.wb[i]);
        }
        e.simdOk = ok;
        Simd::PhongFullConst &f = e.full;
        f.amb = e.amb;
        f.diff = e.diff;
        f.tone = e.tone;
        f.rim = e.rim;
        f.snv = e.snv;
        f.spec = e.spec;
        f.count = e.count;
        f.specOn = e.useSpec ? 1 : 0;
        f.br = k.br;
        f.bg = k.bg;
        f.bb = k.bb;
        f.sat = k.sat;
        bool fok = e.useView && e.count <= 2 && e.br < 32768 && e.bg < 32768 && e.bb < 32768 &&
                   e.satQ8 < 32768;
        for (int i = 0; i < e.count; ++i)
        {
            f.light[i][0] = static_cast<int16_t>(e.cr[i]);
            f.light[i][1] = static_cast<int16_t>(e.cg[i]);
            f.light[i][2] = static_cast<int16_t>(e.cb[i]);
            fok = fok && e.cr[i] < 32768 && e.cg[i] < 32768 && e.cb[i] < 32768 && e.a[i] < 32768;
        }
        e.fullOk = fok;
#endif
    }

    inline void setView(PixelEnv &e, float x, float y, float z) noexcept
    {
        e.vx = static_cast<int32_t>(x * 16384.0f);
        e.vy = static_cast<int32_t>(y * 16384.0f);
        e.vz = static_cast<int32_t>(z * 16384.0f);
    }

    PIP3D_FORCE_INLINE uint16_t finishIdx(const PixelEnv &e, int32_t ir, int32_t ig, int32_t ib,
                                          int32_t bayer) noexcept
    {
        ir = ir > Tables::kToneMax ? Tables::kToneMax : ir;
        ig = ig > Tables::kToneMax ? Tables::kToneMax : ig;
        ib = ib > Tables::kToneMax ? Tables::kToneMax : ib;
        const int32_t tr = e.tone[ir], tg = e.tone[ig], tb = e.tone[ib];
        const int32_t lum = (tr * 4899 + tg * 9617 + tb * 1868) >> 14;
        int32_t cr = tr + (((tr - lum) * e.satQ8) >> 8);
        int32_t cg = tg + (((tg - lum) * e.satQ8) >> 8);
        int32_t cb = tb + (((tb - lum) * e.satQ8) >> 8);
        cr = cr < 0 ? 0 : (cr > 16384 ? 16384 : cr);
        cg = cg < 0 ? 0 : (cg > 16384 ? 16384 : cg);
        cb = cb < 0 ? 0 : (cb > 16384 ? 16384 : cb);
        const int32_t r5 = ((((cr << 5) - cr) >> 4) + bayer) >> 10;
        const int32_t g6 = ((((cg << 6) - cg) >> 4) + bayer) >> 10;
        const int32_t b5 = ((((cb << 5) - cb) >> 4) + bayer) >> 10;
        return static_cast<uint16_t>((r5 << 11) | (g6 << 5) | b5);
    }

    PIP3D_FORCE_INLINE uint16_t finish(const PixelEnv &e, int32_t dr, int32_t dg, int32_t db, int32_t bayer) noexcept
    {
        return finishIdx(e, (e.br * (dr >> 12)) >> 15, (e.bg * (dg >> 12)) >> 15, (e.bb * (db >> 12)) >> 15, bayer);
    }

    PIP3D_FORCE_INLINE uint16_t pixelF(const PixelEnv &e, float nx, float ny, float nz, int32_t bayer) noexcept
    {
        const float k = (1.5f - 0.5f * (nx * nx + ny * ny + nz * nz)) * 256.0f;
        int32_t ia = static_cast<int32_t>(ny * k + 256.0f);
        ia = ia < 0 ? 0 : (ia > 512 ? 512 : ia);
        int32_t dr = static_cast<int32_t>(e.amb[ia]) << 12;
        int32_t dg = dr, db = dr;
        for (int i = 0; i < e.count; ++i)
        {
            int32_t d = static_cast<int32_t>((nx * e.fx[i] + ny * e.fy[i] + nz * e.fz[i]) * k + 256.0f);
            d = d < 0 ? 0 : (d > 512 ? 512 : d);
            const int32_t df = e.diff[d];
            dr += df * e.wr[i];
            dg += df * e.wg[i];
            db += df * e.wb[i];
        }
        return finish(e, dr, dg, db, bayer);
    }

    PIP3D_FORCE_INLINE uint16_t pixelExact(const PixelEnv &e, float nx, float ny, float nz, int32_t bayer) noexcept
    {
        constexpr float q = 1.0f / 16384.0f;
        const float k = fastInvSqrt(nx * nx + ny * ny + nz * nz + 1e-20f) * 256.0f;
        int32_t ia = static_cast<int32_t>(ny * k + 256.0f);
        ia = ia < 0 ? 0 : (ia > 512 ? 512 : ia);
        int32_t dr = static_cast<int32_t>(e.amb[ia]) << 12;
        int32_t dg = dr, db = dr;
        for (int i = 0; i < e.count; ++i)
        {
            int32_t d = static_cast<int32_t>(
                (nx * static_cast<float>(e.lx[i]) + ny * static_cast<float>(e.ly[i]) +
                 nz * static_cast<float>(e.lz[i])) *
                    (q * k) +
                256.0f);
            d = d < 0 ? 0 : (d > 512 ? 512 : d);
            const int32_t df = e.diff[d];
            dr += df * e.wr[i];
            dg += df * e.wg[i];
            db += df * e.wb[i];
        }
        return finish(e, dr, dg, db, bayer);
    }

    PIP3D_FORCE_INLINE uint16_t pixel(const PixelEnv &e, const int32_t *v, int32_t bayer) noexcept
    {
        const int32_t nx = v[0] >> 2, ny = v[1] >> 2, nz = v[2] >> 2;
        const int32_t k = 24576 - (((nx * nx + ny * ny + nz * nz) >> 14) >> 1);
        int32_t ia = ((ny * k) >> 20) + 256;
        ia = ia < 0 ? 0 : (ia > 512 ? 512 : ia);
        int32_t dr = static_cast<int32_t>(e.amb[ia]) << 12;
        int32_t snv = 0;
        if (e.useView)
        {
            const int32_t dv = (nx * e.vx + ny * e.vy + nz * e.vz) >> 14;
            int32_t iv = ((dv * k) >> 20) + 256;
            iv = iv < 0 ? 0 : (iv > 512 ? 512 : iv);
            dr += static_cast<int32_t>(e.rim[iv]) << 12;
            snv = e.useSpec ? static_cast<int32_t>(e.snv[iv]) : 0;
        }
        int32_t dg = dr, db = dr, sr = 0, sg = 0, sb = 0;
        const int32_t *p = v + 3;
        for (int l = 0; l < e.count; ++l)
        {
            int32_t lx, ly, lz, a, wr, wg, wb;
            if (e.point[l])
            {
                lx = p[0] >> 2;
                ly = p[1] >> 2;
                lz = p[2] >> 2;
                a = p[3] >> 4;
                p += 4;
                wr = (a * e.cr[l]) >> 12;
                wg = (a * e.cg[l]) >> 12;
                wb = (a * e.cb[l]) >> 12;
            }
            else
            {
                lx = e.lx[l];
                ly = e.ly[l];
                lz = e.lz[l];
                a = e.a[l];
                wr = e.wr[l];
                wg = e.wg[l];
                wb = e.wb[l];
            }
            const int32_t *h = p;
            if (e.useSpec)
                p += 3;
            if (a <= 0)
                continue;
            const int32_t dn = (((nx * lx + ny * ly + nz * lz) >> 14) * k) >> 14;
            int32_t id = (dn >> 6) + 256;
            id = id < 0 ? 0 : (id > 512 ? 512 : id);
            const int32_t df = e.diff[id];
            dr += df * wr;
            dg += df * wg;
            db += df * wb;
            if (e.useSpec && dn > 0)
            {
                int32_t hn = (((nx * (h[0] >> 2) + ny * (h[1] >> 2) + nz * (h[2] >> 2)) >> 14) * k) >> 14;
                if (hn > 0)
                {
                    hn = hn > 16384 ? 16384 : hn;
                    const int32_t i = hn >> 4;
                    int32_t sv = e.spec[i] + (((static_cast<int32_t>(e.spec[i + 1]) - e.spec[i]) * (hn & 15)) >> 4);
                    sv = (sv * a) >> 12;
                    sv = (sv * snv) >> 12;
                    sr += (sv * e.cr[l]) >> 14;
                    sg += (sv * e.cg[l]) >> 14;
                    sb += (sv * e.cb[l]) >> 14;
                }
            }
        }
        return finishIdx(e, ((e.br * (dr >> 12)) >> 15) + sr, ((e.bg * (dg >> 12)) >> 15) + sg,
                         ((e.bb * (db >> 12)) >> 15) + sb, bayer);
    }

    [[nodiscard]] inline int affineAttrs(const Light *lights, int count, bool spec) noexcept
    {
        int n = 3;
        for (int i = 0; i < count; ++i)
            n += (lights[i].type == LIGHT_POINT ? 4 : 0) + (spec ? 3 : 0);
        return n;
    }

    inline bool specMaybe(const Vector3 *world, const Vector3 *normal, const Vector3 &camPos,
                          const Light *lights, int count, Vector3 &view) noexcept
    {
        const Vector3 c = (world[0] + world[1] + world[2]) * (1.0f / 3.0f);
        const float dx = camPos.x - c.x, dy = camPos.y - c.y, dz = camPos.z - c.z;
        const float distSq = dx * dx + dy * dy + dz * dz;
        const float inv = (distSq > 1e-8f) ? fastInvSqrt(distSq) : 0.0f;
        view = Vector3(dx * inv, dy * inv, dz * inv);
        if (!(g_derived.specStrength > 0.0f) || !g_view)
            return false;
        float r2 = 0.0f;
        for (int i = 0; i < 3; ++i)
        {
            const Vector3 d = world[i] - c;
            const float q = d.x * d.x + d.y * d.y + d.z * d.z;
            r2 = q > r2 ? q : r2;
        }
        if (r2 > 0.0025f * distSq)
            return true;
        for (int l = 0; l < count; ++l)
        {
            const Light &light = lights[l];
            float lx, ly, lz, a;
            if (light.type == LIGHT_POINT)
            {
                a = pointLightTerm(light, c.x, c.y, c.z, lx, ly, lz) * 1.25f;
                if (a <= 0.0f)
                    continue;
            }
            else
            {
                lx = -light.direction.x;
                ly = -light.direction.y;
                lz = -light.direction.z;
                a = light.intensity;
            }
            const float hx = lx + view.x, hy = ly + view.y, hz = lz + view.z;
            const float hs = hx * hx + hy * hy + hz * hz;
            if (hs <= kHalfMinLenSq)
                return true;
            const float hi = fastInvSqrt(hs);
            float best = -1.0f;
            for (int i = 0; i < 3; ++i)
            {
                const float d = (normal[i].x * hx + normal[i].y * hy + normal[i].z * hz) * hi;
                best = d > best ? d : best;
            }
            const float bound = (best + 0.04f) * (1.0f / 0.96f);
            if (bound >= 1.0f)
                return true;
            if (bound > 0.0f && static_cast<float>(g_view->spec[static_cast<int>(bound * 1024.0f)]) * a > 8.0f)
                return true;
        }
        return false;
    }

    inline void affineVertex(const Vector3 &pos, const Vector3 &normal, const Vector3 &camPos,
                             const Light *lights, int count, bool spec, float *out) noexcept
    {
        out[0] = normal.x;
        out[1] = normal.y;
        out[2] = normal.z;
        float vx = 0.0f, vy = 0.0f, vz = 0.0f;
        if (spec)
        {
            const float dx = camPos.x - pos.x, dy = camPos.y - pos.y, dz = camPos.z - pos.z;
            const float distSq = dx * dx + dy * dy + dz * dz;
            const float inv = (distSq > 1e-8f) ? fastInvSqrt(distSq) : 0.0f;
            vx = dx * inv;
            vy = dy * inv;
            vz = dz * inv;
        }
        int p = 3;
        for (int i = 0; i < count; ++i)
        {
            const Light &l = lights[i];
            float lx, ly, lz;
            if (l.type == LIGHT_POINT)
            {
                const float a = pointLightTerm(l, pos.x, pos.y, pos.z, lx, ly, lz);
                if (a <= 0.0f)
                    lx = ly = lz = 0.0f;
                out[p] = lx;
                out[p + 1] = ly;
                out[p + 2] = lz;
                out[p + 3] = a > 0.0f ? a : 0.0f;
                p += 4;
            }
            else
            {
                lx = -l.direction.x;
                ly = -l.direction.y;
                lz = -l.direction.z;
            }
            if (spec)
            {
                const float hx = lx + vx, hy = ly + vy, hz = lz + vz;
                const float hs = hx * hx + hy * hy + hz * hz;
                const float inv = hs > kHalfMinLenSq ? fastInvSqrt(hs) : 0.0f;
                out[p] = hx * inv;
                out[p + 1] = hy * inv;
                out[p + 2] = hz * inv;
                p += 3;
            }
        }
    }
}
