#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Lighting/Light.hpp"

namespace pip3D
{
    enum ShadingMode : uint8_t
    {
        SHADING_FLAT = 0,
        SHADING_GOURAUD = 1,
        SHADING_PHONG = 2
    };

    struct ShadingParams
    {
        float diffuseStrength;
        float diffuseWrap;
        float specularStrength;
        float shininess;
        float rimStrength;
        float hemiScale;
        float ambientBase;
        float exposureCoeff;
        float toneKnee;
        float saturation;
    };

    constexpr ShadingParams matte() noexcept
    {
        return {1.05f, 0.20f,
                0.00f, 64.0f,
                0.00f,
                0.20f, 0.04f,
                1.00f, 0.35f,
                1.10f};
    }

    constexpr ShadingParams soft() noexcept
    {
        return {1.10f, 0.20f,
                0.25f, 32.0f,
                0.10f,
                0.22f, 0.04f,
                1.05f, 0.30f,
                1.18f};
    }

    constexpr ShadingParams glossy() noexcept
    {
        return {1.10f, 0.18f,
                0.45f, 48.0f,
                0.18f,
                0.25f, 0.04f,
                1.10f, 0.28f,
                1.22f};
    }

    constexpr ShadingParams punchy() noexcept
    {
        return {1.30f, 0.10f,
                0.60f, 96.0f,
                0.12f,
                0.10f, 0.02f,
                1.20f, 0.20f,
                1.30f};
    }

    constexpr ShadingParams balanced() noexcept
    {
        return {1.10f, 0.20f,
                0.35f, 48.0f,
                0.12f,
                0.22f, 0.04f,
                1.05f, 0.30f,
                1.18f};
    }

    namespace detail::shading
    {
        alignas(16) inline ShadingParams g_params PIP3D_FAST_DATA = balanced();
    }

    PIP3D_COLD void setShading(const ShadingParams &p) noexcept;
    [[nodiscard]] inline const ShadingParams &getShading() noexcept { return detail::shading::g_params; }

    void lightPoint(const Vector3 &pos, const Vector3 &normal, const Vector3 &camPos,
                    const Light *lights, int lightCount,
                    float baseR, float baseG, float baseB,
                    float &outR, float &outG, float &outB) noexcept;

    void lightTriangle(const Vector3 &v0, const Vector3 &v1, const Vector3 &v2,
                       const Light *lights, int lightCount,
                       float baseR, float baseG, float baseB,
                       float &outR, float &outG, float &outB) noexcept;

    void lightLambert(const Vector3 &normal, const Light *lights, int lightCount,
                      float baseR, float baseG, float baseB,
                      float &outR, float &outG, float &outB) noexcept;
}
