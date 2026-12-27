#pragma once

#include <cstdint>

#include "Camera/Camera.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Math/Color.hpp"
#include "Math/FastMath.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    struct Lamp
    {
        Vector3 position = Vector3(0.0f, 2.0f, 0.0f);
        Vector3 direction = Vector3(0.0f, -1.0f, 0.0f);
        Vector3 sideA = Vector3(0.0f, 0.0f, 0.0f);
        Vector3 sideB = Vector3(0.0f, 0.0f, 0.0f);
        Color color = WHITE;
        float range = 6.0f;
        float intensity = 1.0f;
        float angle = 0.0f;
        float soft = 0.3f;
        float beam = 0.0f;
        float flicker = 0.0f;
    };
}

namespace pip3D::detail
{
    constexpr float kWindowLead = 0.7f;

    PIP3D_FORCE_INLINE bool isWindow(const Lamp &lamp)
    {
        return lamp.sideA.lengthSquared() > 0.0f && lamp.sideB.lengthSquared() > 0.0f;
    }

    PIP3D_FORCE_INLINE float lampPower(const Lamp &lamp, float clock, int index)
    {
        if (lamp.flicker <= 0.0f)
            return lamp.intensity;
        const float t = clock + 2.4f * static_cast<float>(index);
        float s1, s2, s3, c;
        fastSinCos(17.0f * t, s1, c);
        fastSinCos(31.0f * t + 1.0f, s2, c);
        fastSinCos(53.0f * t, s3, c);
        return lamp.intensity * (1.0f + lamp.flicker * (0.5f * s1 + 0.33f * s2 + 0.17f * s3));
    }

    void drawLamps(uint16_t *band, const uint16_t *depth, const ScreenProjector &view, float zNear, float zFar,
                   const Lamp *lamps, int count, float albedo, float clock);

    void releaseLamps();

    using LampsDraw = void (*)(uint16_t *, const uint16_t *, const ScreenProjector &, float, float, const Lamp *, int,
                               float, float);
    extern LampsDraw g_lampsDraw;
}
