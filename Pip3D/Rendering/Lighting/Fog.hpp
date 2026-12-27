#pragma once

#include <cmath>
#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/Dither.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"

namespace pip3D
{
    namespace Rasterizer::detail
    {
        inline constexpr uint32_t kFogFull = 256;
        inline constexpr uint32_t kFogTableSize = 384;

        struct FogState
        {
            uint16_t level8[kFogTableSize];
            float clearAbove;
            float solidBelow;
            uint32_t colorRb;
            uint32_t colorG;
            uint16_t color;
            bool enabled;
            float keyScale, keyDensity;
        };

        inline FogState g_fogState{};

        PIP3D_FORCE_INLINE uint32_t fogIndex(uint32_t d) noexcept
        {
            const int32_t shift = 26 - countLeadingZeros(d | 1u);
            const uint32_t s = shift > 0 ? static_cast<uint32_t>(shift) : 0u;
            return (d >> s) + (s << 5);
        }

        inline constexpr float kFogOpaque = 5.55f;
        inline constexpr float kFogVisible = 3.912f;

        PIP3D_COLD inline void buildFog(FogState &f, bool enabled, uint16_t color, float wScale, float density) noexcept
        {
            f.enabled = enabled;
            if (!enabled)
                return;

            f.color = color;
            f.colorRb = color & 0xF81Fu;
            f.colorG = color & 0x07E0u;

            if (density < 1e-6f)
                density = 1e-6f;
            if (f.keyScale == wScale && f.keyDensity == density)
                return;
            f.keyScale = wScale;
            f.keyDensity = density;

            const float fullBelow = wScale * density / kFogOpaque * 0.999f;
            const float noneAbove = wScale * density * 256.0f * 1.001f;
            for (uint32_t i = 0; i < kFogTableSize; ++i)
            {
                float lo = static_cast<float>(i);
                float width = 1.0f;
                if (i >= 64)
                {
                    const uint32_t s = (i >> 5) - 1;
                    lo = static_cast<float>((i - (s << 5)) << s);
                    width = static_cast<float>(1u << s);
                }
                const float centre = lo + 0.5f * width;
                if (centre < fullBelow || centre > noneAbove)
                {
                    f.level8[i] = static_cast<uint16_t>(centre < fullBelow ? kFogFull : 0u);
                    continue;
                }
                const float v = static_cast<float>(kFogFull) * (1.0f - expf(-(wScale / centre) * density));
                f.level8[i] = static_cast<uint16_t>(v < static_cast<float>(kFogFull) ? v : static_cast<float>(kFogFull));
            }

            uint32_t top = kFogTableSize;
            while (top > 0 && f.level8[top - 1] == 0)
                --top;
            uint32_t bottom = 0;
            while (bottom < kFogTableSize && f.level8[bottom] == kFogFull)
                ++bottom;
            const auto depthOf = [](uint32_t i) -> float {
                if (i < 64)
                    return static_cast<float>(i);
                const uint32_t s = (i >> 5) - 1;
                return static_cast<float>((i - (s << 5)) << s);
            };
            f.clearAbove = top >= kFogTableSize ? 1.0e9f : depthOf(top);
            f.solidBelow = bottom == 0 ? -1.0f : depthOf(bottom) - 1.0f;
        }

        struct FogMix
        {
            const uint16_t *table8;
            int32_t fr, fg, fb;
            uint32_t frb;
            uint32_t color;
            bool on;

            PIP3D_FORCE_INLINE FogMix() noexcept : on(false) {}

            PIP3D_FORCE_INLINE void load(const FogState &f) noexcept
            {
                table8 = f.level8;
                fr = static_cast<int32_t>(f.colorRb >> 11);
                fg = static_cast<int32_t>(f.colorG >> 5);
                fb = static_cast<int32_t>(f.colorRb & 0x1Fu);
                frb = static_cast<uint32_t>(fr) | (static_cast<uint32_t>(fb) << 16);
                color = f.color;
                on = f.enabled;
            }

            PIP3D_FORCE_INLINE void load() noexcept { load(g_fogState); }

            static PIP3D_FORCE_INLINE FogMix now() noexcept
            {
                FogMix m;
                m.load();
                return m;
            }

            PIP3D_FORCE_INLINE uint16_t blend8(uint32_t c, uint32_t f8, uint32_t d8) const noexcept
            {
                const uint32_t keep = kFogFull - f8;
                const uint32_t rb = (((c & 0x1Fu) << 16) | (c >> 11)) * keep + frb * f8 + d8 * 0x10001u;
                const uint32_t g = ((c >> 5) & 0x3Fu) * keep + static_cast<uint32_t>(fg) * f8 + d8;
                return static_cast<uint16_t>(((rb << 3) & 0xF800u) | ((g >> 3) & 0x07E0u) | (rb >> 24));
            }

            PIP3D_FORCE_INLINE uint32_t level8(uint32_t d) const noexcept
            {
                return table8[fogIndex(d)];
            }

            PIP3D_FORCE_INLINE uint16_t fade8(uint32_t c, uint32_t f8, uint32_t d8) const noexcept
            {
                const uint32_t keep = kFogFull - f8;
                const uint32_t r = (((c >> 11) * keep + d8) >> 8) << 11;
                const uint32_t g = ((((c >> 5) & 0x3Fu) * keep + d8) >> 8) << 5;
                const uint32_t b = ((c & 0x1Fu) * keep + d8) >> 8;
                return static_cast<uint16_t>(r | g | b);
            }
        };

        PIP3D_FORCE_INLINE uint32_t fogDepth(float z) noexcept
        {
            const int32_t v = static_cast<int32_t>(z);
            return v < 0 ? 0u : (v > 0xFFFF ? 0xFFFFu : static_cast<uint32_t>(v));
        }

        PIP3D_FORCE_INLINE uint32_t fogDepthOfCode(uint32_t code) noexcept
        {
            return zUnitsOfCode(code);
        }

        PIP3D_FORCE_INLINE int fogTriangleF8(float z0, float z1, float z2, int tol) noexcept
        {
            const FogState &f = g_fogState;
            const float clear = f.clearAbove, solid = f.solidBelow;
            if (z0 >= clear && z1 >= clear && z2 >= clear)
                return 0;
            if (z0 <= solid && z1 <= solid && z2 <= solid)
                return static_cast<int>(kFogFull);
            const int a = f.level8[fogIndex(fogDepth(z0))];
            const int b = f.level8[fogIndex(fogDepth(z1))];
            const int c = f.level8[fogIndex(fogDepth(z2))];
            const int hi = a > b ? (a > c ? a : c) : (b > c ? b : c);
            const int lo = a < b ? (a < c ? a : c) : (b < c ? b : c);
            return hi - lo <= tol ? (hi + lo + 1) >> 1 : -1;
        }

        PIP3D_FORCE_INLINE int fogFaceLevel(const FogMix &fog, float z0, float z1, float z2, bool tiny, int tol) noexcept
        {
            if (!tiny)
                return fogTriangleF8(z0, z1, z2, tol);
            const float zm = (z0 + z1 + z2) * (1.0f / 3.0f);
            return zm >= g_fogState.clearAbove ? 0 : static_cast<int>(fog.level8(fogDepth(zm)));
        }

        PIP3D_FORCE_INLINE uint32_t fogShadowAlpha(uint32_t alpha, float z0, float z1, float z2) noexcept
        {
            if (!g_fogState.enabled)
                return alpha;
            const FogState &f = g_fogState;
            const uint32_t mean = (f.level8[fogIndex(fogDepth(z0))] + f.level8[fogIndex(fogDepth(z1))] +
                                   f.level8[fogIndex(fogDepth(z2))]) /
                                  3u;
            return (alpha * (256u - mean)) >> 8;
        }
    }

    class Fog
    {
    public:
        friend Fog fogNow() noexcept;

        PIP3D_FORCE_INLINE bool on() const noexcept { return mix_.on; }
        PIP3D_FORCE_INLINE uint16_t blend(uint16_t color, float z, int x, int y) const noexcept
        {
            return mix_.on ? mix_.blend8(color, level(z), ditherAt8(x, y)) : color;
        }

        PIP3D_FORCE_INLINE uint16_t fade(uint16_t color, float z, int x, int y) const noexcept
        {
            return mix_.on ? mix_.fade8(color, level(z), ditherAt8(x, y)) : color;
        }

    private:
        PIP3D_FORCE_INLINE uint32_t level(float z) const noexcept
        {
            return mix_.level8(Rasterizer::detail::fogDepth(z));
        }

        Rasterizer::detail::FogMix mix_;
    };

    PIP3D_FORCE_INLINE Fog fogNow() noexcept
    {
        Fog f;
        f.mix_.load();
        return f;
    }
}
