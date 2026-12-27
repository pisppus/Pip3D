#include <cmath>

#include "Rendering/Lighting/Shading/Shading.hpp"
#include "Rendering/Lighting/Shading/Kernel.hpp"

namespace pip3D
{
    void setShading(const ShadingParams &p) noexcept { detail::shading::apply(p); }

    void lightPoint(const Vector3 &pos, const Vector3 &normal, const Vector3 &camPos,
                    const Light *lights, int lightCount,
                    float baseR, float baseG, float baseB,
                    float &outR, float &outG, float &outB) noexcept
    {
        detail::shading::light(pos, normal, camPos, lights, lightCount, baseR, baseG, baseB, outR, outG, outB);
    }

    void lightTriangle(const Vector3 &v0, const Vector3 &v1, const Vector3 &v2,
                       const Light *lights, int lightCount,
                       float baseR, float baseG, float baseB,
                       float &outR, float &outG, float &outB) noexcept
    {
        detail::shading::lightFace(v0, v1, v2, lights, lightCount, baseR, baseG, baseB, outR, outG, outB);
    }

    void lightLambert(const Vector3 &normal, const Light *lights, int lightCount,
                      float baseR, float baseG, float baseB,
                      float &outR, float &outG, float &outB) noexcept
    {
        detail::shading::lambert(normal, lights, lightCount, baseR, baseG, baseB, outR, outG, outB);
    }
}

namespace pip3D::detail::shading
{
    namespace
    {
        float powTable(float x, float e) noexcept
        {
            const int n = static_cast<int>(e);
            if (static_cast<float>(n) != e || n < 0 || n > 1024)
                return powf(x, e);
            float r = 1.0f;
            for (int k = n; k != 0; k >>= 1)
            {
                if (k & 1)
                    r *= x;
                x *= x;
            }
            return r;
        }
    }

    void apply(const ShadingParams &p) noexcept
    {
        g_params = p;
        g_derived = derive(p);
        ++g_version;
        if (p.specularStrength > 0.0f)
        {
            if (g_spec && (p.shininess != g_specExp || p.specularStrength != g_specStr))
                buildSpec();
        }
        else if (g_spec)
        {
            memFree(g_spec);
            g_spec = nullptr;
        }
    }

    void refreshTables() noexcept
    {
        if (!g_view && viewTerms())
            buildView();
        if (g_tab && g_tabVersion == g_version && g_tabAmbient == g_ambientScale &&
            g_tabExposure == g_exposureScale)
            return;
        if (!g_tab)
        {
            g_tab = static_cast<Tables *>(memAllocHot(sizeof(Tables), 4));
            if (!g_tab)
                return;
        }
        buildTables();
    }

    void buildSpec() noexcept
    {
        if (!g_spec)
        {
            g_spec = static_cast<float *>(memAllocHot((kSpecSize + 1) * sizeof(float), 4));
            if (!g_spec)
                return;
        }
        const float exponent = g_params.shininess;
        const float strength = g_params.specularStrength;
        const float effective = strength * (exponent + 2.0f) * (1.0f / (2.0f * kPi));
        for (int i = 0; i <= kSpecSize; ++i)
            g_spec[i] = powTable(static_cast<float>(i) * (1.0f / 255.0f), exponent) * effective;
        g_specExp = exponent;
        g_specStr = strength;
    }

    void freeView() noexcept
    {
        memFree(g_viewStore.spec);
        memFree(g_viewStore.rim);
        memFree(g_viewStore.snv);
        g_viewStore = {};
        g_view = nullptr;
    }

    void freeTables() noexcept
    {
        memFree(g_tab);
        g_tab = nullptr;
        freeView();
    }

    void buildView() noexcept
    {
        const Derived &d = g_derived;
        const ShadingParams &p = g_params;
        if (!(p.specularStrength > 0.0f || p.rimStrength > 0.0f))
        {
            freeView();
            return;
        }
        if (!g_view)
        {
            ViewTables &v = g_viewStore;
            v.spec = static_cast<uint16_t *>(memAllocHot(1025 * sizeof(uint16_t), 4));
            v.rim = static_cast<uint16_t *>(memAllocHot(513 * sizeof(uint16_t), 4));
            v.snv = static_cast<uint16_t *>(memAllocHot(513 * sizeof(uint16_t), 4));
            g_view = &v;
            if (!v.spec || !v.rim || !v.snv)
            {
                freeView();
                return;
            }
        }
        const float effective = p.specularStrength * (p.shininess + 2.0f) * (1.0f / (2.0f * kPi));
        for (int i = 0; i <= 1024; ++i)
        {
            const float v = powTable(static_cast<float>(i) * (1.0f / 1024.0f), p.shininess) * effective;
            g_view->spec[i] = static_cast<uint16_t>(minf(v * 2048.0f + 0.5f, 65535.0f));
        }
        for (int i = 0; i <= 512; ++i)
        {
            const float ndv = (static_cast<float>(i) + 0.5f - 256.0f) * (1.0f / 256.0f);
            const float r = 1.0f - (ndv > 0.0f ? ndv : 0.0f);
            g_view->rim[i] = static_cast<uint16_t>(minf(r * r * d.rimStrength * g_ambientScale * 4096.0f + 0.5f, 65535.0f));
            g_view->snv[i] = static_cast<uint16_t>(smoothstep01(ndv * kSpecRamp) * 4096.0f + 0.5f);
        }
    }

    void buildTables() noexcept
    {
        const Derived &d = g_derived;
        const ShadingParams &p = g_params;
        Tables &t = *g_tab;
        for (int i = 0; i <= 512; ++i)
        {
            const float ny = (static_cast<float>(i) * 64.0f + 32.0f - 16384.0f) * (1.0f / 16384.0f);
            const float a = smoothPositive(ny * d.hemiScale + d.hemiBase2, kHemiEps, d.invHemiEps) * g_ambientScale;
            t.amb[i] = static_cast<uint16_t>(minf(a * 4096.0f + 0.5f, 32767.0f));
            const float x = (static_cast<float>(i) * 32.0f + 16.0f - 8192.0f) * (1.0f / 8192.0f);
            const float f = smoothPositive(x + d.wrap, kDiffEps, d.invDiffEps) * d.diffScale;
            t.diff[i] = static_cast<uint16_t>(minf(f * 4096.0f + 0.5f, 32767.0f));
        }
        const float expo = p.exposureCoeff * g_exposureScale;
        for (int i = 0; i <= Tables::kToneMax; ++i)
        {
            const float x = (static_cast<float>(i) + 0.5f) * (1.0f / 512.0f);
            t.tone[i] = static_cast<uint16_t>(minf(x * expo / (p.toneKnee + x) * 16384.0f + 0.5f, 32767.0f));
        }
        t.satQ8 = static_cast<int32_t>((p.saturation - 1.0f) * 256.0f);
        buildView();
        g_tabVersion = g_version;
        g_tabAmbient = g_ambientScale;
        g_tabExposure = g_exposureScale;
    }
}
