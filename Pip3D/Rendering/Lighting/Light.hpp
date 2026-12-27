#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/Color.hpp"
#include "Math/Vector.hpp"

namespace pip3D
{
    enum LightType : uint8_t
    {
        LIGHT_DIRECTIONAL,
        LIGHT_POINT
    };

    namespace detail
    {
        struct LightAccess;
    }

    struct Light
    {
        LightType type = LIGHT_DIRECTIONAL;

    private:
        uint16_t cachedColor = 0xFFFFu;

    public:
        Color color = WHITE;
        Vector3 direction = Vector3(0.0f, -1.0f, 0.0f);
        Vector3 position = Vector3(0.0f, 10.0f, 0.0f);
        float intensity = 0.0f;
        float range = 0.0f;

        void prepare()
        {
            if (cachedColor != color.rgb565)
            {
                color.toFloat(cachedR, cachedG, cachedB);
                cachedColor = color.rgb565;
            }
            if (cachedRange != range)
            {
                cachedRange = range;
                rangeSq = range > 0.0f ? range * range : 0.0f;
                invRangeSq = range > 0.0f ? 1.0f / rangeSq : 0.0f;
            }
            if (type == LIGHT_DIRECTIONAL)
            {
                const float lenSq = direction.x * direction.x + direction.y * direction.y +
                                    direction.z * direction.z;
                if (lenSq < 0.998f || lenSq > 1.002f)
                    direction.normalize();
            }
        }

    private:
        friend struct detail::LightAccess;

        float rangeSq = 0.0f;
        float invRangeSq = 0.0f;
        float cachedR = 1.0f, cachedG = 1.0f, cachedB = 1.0f;
        float cachedRange = 0.0f;
    };

    static_assert(sizeof(Light) == 64, "Light is copied for every object that draws; keep it at one 64-byte block");

    inline Light directionalLight(const Vector3 &direction, const Color &color = WHITE, float intensity = 1.0f)
    {
        Light l;
        l.type = LIGHT_DIRECTIONAL;
        l.direction = direction;
        l.color = color;
        l.intensity = intensity;
        l.prepare();
        return l;
    }

    inline Light pointLight(const Vector3 &position, const Color &color, float range, float intensity = 1.0f)
    {
        Light l;
        l.type = LIGHT_POINT;
        l.position = position;
        l.color = color;
        l.range = range;
        l.intensity = intensity;
        l.prepare();
        return l;
    }

    namespace detail
    {
        struct LightAccess
        {
            static PIP3D_FORCE_INLINE float r(const Light &l) noexcept { return l.cachedR; }
            static PIP3D_FORCE_INLINE float g(const Light &l) noexcept { return l.cachedG; }
            static PIP3D_FORCE_INLINE float b(const Light &l) noexcept { return l.cachedB; }
            static PIP3D_FORCE_INLINE float rangeSq(const Light &l) noexcept { return l.rangeSq; }
            static PIP3D_FORCE_INLINE float invRangeSq(const Light &l) noexcept { return l.invRangeSq; }
            static PIP3D_FORCE_INLINE void dim(Light &l, float k) noexcept
            {
                l.intensity *= k;
                l.cachedR *= k;
                l.cachedG *= k;
                l.cachedB *= k;
            }
        };
    }
}
