#pragma once

#include <atomic>

#include "Core/Display.hpp"
#include "Core/Jobs.hpp"
#include "Math/Dither.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Rendering/Environment/Water/Water.hpp"
#include "Rendering/Environment/Sky.hpp"
#include "Rendering/Lighting/Fog.hpp"
#include "Rendering/Buffers/SpanBlend.hpp"
#include "Rendering/Environment/Water/Raster.hpp"
#include "Rendering/Effects/Post/ColorGrade.hpp"
#include "Rendering/Effects/FX/Particles/Particles.hpp"

namespace pip3D
{
    namespace detail::water
    {
        struct WaveDef
        {
            float angle;
            float length;
            float steep;
        };

        constexpr WaveDef kWaveDefs[8] = {
            {0.0f, 1.0f, 1.0f},
            {34.0f, 0.66f, 0.95f},
            {-41.0f, 0.436f, 0.9f},
            {62.0f, 0.288f, 0.85f},
            {-58.0f, 0.19f, 0.8f},
            {17.0f, 0.125f, 0.75f},
            {-83.0f, 0.083f, 0.7f},
            {71.0f, 0.055f, 0.65f}};

        constexpr int kSwell = 4;
        constexpr float kMaxRate = 1.1f;

        constexpr float kGravity = 9.81f;
        constexpr float kSteep = 0.07f;
        constexpr float kWarp = 0.22f;
        constexpr float kWarpMax = 40.0f;
        constexpr int16_t kX0Max = 32767 - SURFACE_WIDTH - 64;
        constexpr float kFadeFrom = 0.07f;
        constexpr float kFadeTo = 0.22f;
        constexpr float kF0 = 0.02f;
        constexpr float kBodySlope = 2.0f;
        constexpr float kChain = 0.7f;
        constexpr float kGain = 0.75f;
        constexpr float kFloor = 0.55f;
        constexpr float rippleLife(float power) noexcept { return 0.9f + 0.9f * power; }

        constexpr float kRingSpan = 2.5f;
        constexpr int kRingSteps = 64;

        constexpr float cexp(float x) noexcept
        {
            const float y = x / 16.0f;
            float t = 1.0f + y + y * y / 2.0f + y * y * y / 6.0f + y * y * y * y / 24.0f;
            t *= t;
            t *= t;
            t *= t;
            t *= t;
            return t;
        }

        constexpr float csin(float x) noexcept
        {
            while (x > 3.14159265f)
                x -= 6.28318531f;
            while (x < -3.14159265f)
                x += 6.28318531f;
            const float x2 = x * x;
            return x * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f * (1.0f - x2 / 42.0f * (1.0f - x2 / 72.0f * (1.0f - x2 / 110.0f)))));
        }

        struct RingTable
        {
            float slope[kRingSteps];
            float crest[kRingSteps];
            float fall[33];
        };

        constexpr RingTable makeRing() noexcept
        {
            RingTable t{};
            for (int i = 0; i < kRingSteps; ++i)
            {
                const float u = -kRingSpan + (static_cast<float>(i) + 0.5f) * (2.0f * kRingSpan / kRingSteps);
                const float g = cexp(-u * u);
                t.slope[i] = g * (-2.0f * u * csin(3.0f * u + 1.5707963f) - 3.0f * csin(3.0f * u));
                t.crest[i] = g * g;
            }
            for (int i = 0; i < 33; ++i)
                t.fall[i] = i == 32 ? 0.0f : cexp(-static_cast<float>(i) * 0.25f);
            return t;
        }

        constexpr RingTable kRing = makeRing();

        inline float grain(float x, float z) noexcept
        {
            uint32_t h = static_cast<uint32_t>(static_cast<int32_t>(x * 14.0f) + 4096) * 374761393u ^
                         static_cast<uint32_t>(static_cast<int32_t>(z * 14.0f) + 4096) * 668265263u;
            h = (h ^ (h >> 13)) * 1274126177u;
            return static_cast<float>(h >> 24) * (1.0f / 255.0f);
        }

        inline float expTable(float t) noexcept
        {
            return t >= 8.0f ? 0.0f : kRing.fall[static_cast<int>(t * 4.0f)];
        }

        inline float atanApprox(float x) noexcept
        {
            const bool flip = x > 1.0f;
            const float t = flip ? fastReciprocal(x) : x;
            const float r = t * (0.9724f - 0.1919f * t * t);
            return flip ? 1.5707963f - r : r;
        }

        struct Rgb
        {
            float r, g, b;
        };

        inline Rgb rgbOf(uint16_t c) noexcept
        {
            return {static_cast<float>(c >> 11) * (255.0f / 31.0f), static_cast<float>((c >> 5) & 0x3F) * (255.0f / 63.0f),
                    static_cast<float>(c & 0x1F) * (255.0f / 31.0f)};
        }

        inline Rgb mix(const Rgb &a, const Rgb &b, float k) noexcept
        {
            return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k};
        }

        inline Rgb scale(const Rgb &a, float k) noexcept { return {a.r * k, a.g * k, a.b * k}; }

        inline int16_t lane(float v) noexcept
        {
            const float c = v * 8.0f;
            return static_cast<int16_t>(c < 0.0f ? 0.0f : (c > 2040.0f ? 2040.0f : c + 0.5f));
        }

        inline void put(int16_t *dst, const Rgb &c) noexcept
        {
            dst[0] = lane(c.b);
            dst[1] = lane(c.g);
            dst[2] = lane(c.r);
            dst[3] = 0;
        }

        inline int16_t sat(float v) noexcept
        {
            return static_cast<int16_t>(v < -32767.0f ? -32767.0f : (v > 32767.0f ? 32767.0f : v));
        }

        inline uint16_t inverse16(uint32_t s) noexcept
        {
            uint32_t x = s;
            for (int i = 0; i < 3; ++i)
                x *= 2u - s * x;
            return static_cast<uint16_t>(x);
        }

        inline float fresnel(float cosI, float reflect) noexcept
        {
            cosI = cosI < 0.0f ? 0.0f : (cosI > 1.0f ? 1.0f : cosI);
            const float m = 1.0f - cosI;
            const float m2 = m * m;
            const float f = kF0 + (1.0f - kF0) * m2 * m2 * m;
            const float out = f * reflect;
            return out > 1.0f ? 1.0f : out;
        }

        inline float smooth(float a, float b, float v) noexcept { return smooth01((v - a) * fastReciprocal(b - a)); }

        struct Hit
        {
            float x, z, w;
        };

        inline bool solve(const ScreenProjector &p, float a0, float b0, float w0, float u, float v, Hit &h) noexcept
        {
            const float a1 = u * p.wx - p.ax, b1 = u * p.wz - p.az, c1 = a0 - u * w0;
            const float a2 = v * p.wx - p.bx, b2 = v * p.wz - p.bz, c2 = b0 - v * w0;
            const float det = a1 * b2 - b1 * a2;
            if (det > -1e-9f && det < 1e-9f)
                return false;
            const float inv = fastReciprocal(det);
            h.x = (c1 * b2 - b1 * c2) * inv;
            h.z = (a1 * c2 - c1 * a2) * inv;
            h.w = p.wx * h.x + p.wz * h.z + w0;
            return h.w > 0.0f;
        }
    }

    struct Water::Shade
    {
        ScreenProjector P;
        Vector3 eye;
        float level;
        bool below;
        float H, vfov, focal, columns, invCols, invScale, u0, u1, a0, b0, w0, rowsPerRad, near;
        const Sky *sky;
        bool skyOn;
        ::pip3D::detail::water::Rgb haze, fogColor, body, foamColor, under, window, sunLit;
        Rasterizer::detail::FogMix fog;
        uint16_t tint[3];
        bool glintOn;
        int detail;
        float sunX, sunY, rx, ry, glintK, sFloor;
        int bandTop;
        uint16_t *fb;
        const uint16_t *zb;
    };
}
