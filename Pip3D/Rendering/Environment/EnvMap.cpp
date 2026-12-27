#include <cstring>

#include "Rendering/Environment/EnvMap.hpp"

#include "Core/Mem.hpp"
#include "Core/Platform.hpp"

namespace pip3D
{
    namespace
    {
        constexpr int kRamp = 128;
        constexpr float kTopAt = 0.75f;
        constexpr float kGroundAt = 0.45f;
        constexpr float kSunDisc = 0.99875f;
        constexpr float kSunHalo = 0.93f;

        struct Rgb
        {
            float r, g, b;
        };

        PIP3D_FORCE_INLINE Rgb mix(const Rgb &a, const Rgb &b, float t) noexcept
        {
            return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
        }

        PIP3D_FORCE_INLINE Rgb toRgb(Color c) noexcept
        {
            Rgb o;
            c.toFloat(o.r, o.g, o.b);
            return o;
        }
    }

    bool EnvMap::create(uint8_t shift) noexcept
    {
        if (shift < 2 || shift > 8)
            return false;
        if (memory_ && map_.shift == shift)
            return true;
        release();

        const size_t bytes = (static_cast<size_t>(6) << (shift * 2u)) * sizeof(uint16_t);

        void *mem = memAllocBulk(bytes, 64);
        if (!mem)
            return false;
        std::memset(mem, 0, bytes);
        memory_ = mem;
        map_.data = static_cast<const uint16_t *>(mem);
        map_.shift = shift;
        return true;
    }

    void EnvMap::release() noexcept
    {
        if (memory_)
        {
            memFree(memory_);
        }
        memory_ = nullptr;
        map_ = CubeMap{};
    }

    void EnvMap::fill(Color color) noexcept
    {
        if (!valid())
            return;
        uint16_t *p = face(0);
        const size_t n = static_cast<size_t>(6) << (map_.shift * 2u);
        for (size_t i = 0; i < n; ++i)
            p[i] = color.rgb565;
    }

    void EnvMap::drawSky(const Sky &sky, const Vector3 &toSun, Color sunColor, float power, int first,
                         int count) noexcept
    {
        if (!valid())
            return;

        Rgb ramp[kRamp];
        uint16_t packed[kRamp];
        const Rgb top = toRgb(detail::SkyAccess::top(sky)), horizon = toRgb(detail::SkyAccess::horizon(sky)), ground = toRgb(detail::SkyAccess::ground(sky));
        for (int i = 0; i < kRamp; ++i)
        {
            const float h = (static_cast<float>(i) + 0.5f) * (2.0f / kRamp) - 1.0f;
            ramp[i] = h >= 0.0f ? mix(horizon, top, smooth01(h * (1.0f / kTopAt)))
                                : mix(horizon, ground, smooth01(-h * (1.0f / kGroundAt)));
            packed[i] = rgbF(ramp[i].r, ramp[i].g, ramp[i].b).rgb565;
        }

        Vector3 sun = toSun;
        sun.normalize();
        const float halo = power > 0.0f ? kSunHalo : 2.0f;
        const Rgb sunRgb = toRgb(sunColor);
        const float strength = power > 1.0f ? 1.0f : power;

        const uint32_t size = map_.size();
        const float inv = 1.0f / static_cast<float>(size);
        const int last = first + count > 6 ? 6 : first + count;
        for (int f = first < 0 ? 0 : first; f < last; ++f)
        {
            const Vector3 n = cubeDirection(f, 0.5f, 0.5f);
            const Vector3 U = cubeDirection(f, 1.0f, 0.5f) - n, V = cubeDirection(f, 0.5f, 1.0f) - n;
            uint16_t *px = face(f);
            for (uint32_t y = 0; y < size; ++y)
            {
                const float tc = 2.0f * ((static_cast<float>(y) + 0.5f) * inv) - 1.0f;
                const Vector3 row = n + V * tc;
                for (uint32_t x = 0; x < size; ++x)
                {
                    const float sc = 2.0f * ((static_cast<float>(x) + 0.5f) * inv) - 1.0f;
                    const Vector3 d = row + U * sc;
                    const float k = fastInvSqrt(d.x * d.x + d.y * d.y + d.z * d.z);
                    int idx = static_cast<int>((d.y * k + 1.0f) * (0.5f * kRamp));
                    idx = idx < 0 ? 0 : (idx >= kRamp ? kRamp - 1 : idx);
                    const float cosA = (d.x * sun.x + d.y * sun.y + d.z * sun.z) * k;
                    if (cosA <= halo)
                    {
                        px[y * size + x] = packed[idx];
                        continue;
                    }
                    const float disc = cosA >= kSunDisc ? 1.0f : 0.0f;
                    const float g = (cosA - kSunHalo) * (1.0f / (1.0f - kSunHalo));
                    const float glow = (g * g * g * 0.55f + disc) * strength;
                    const Rgb &c = ramp[idx];
                    px[y * size + x] = rgbF(c.r + sunRgb.r * glow, c.g + sunRgb.g * glow, c.b + sunRgb.b * glow).rgb565;
                }
            }
        }
    }
}
