#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"

namespace pip3D
{
    inline constexpr uint16_t kHole = 0xF81F;

    PIP3D_FORCE_INLINE constexpr uint32_t tiledTexel(uint32_t u, uint32_t v, uint32_t shiftU) noexcept
    {
        const uint32_t x = (u ^ v) & ((1u << shiftU) - 1u);
        return ((v & ~3u) << shiftU) | ((x & ~1u) << 2) | ((v & 3u) << 1) | (u & 1u);
    }

    struct Texture
    {
        const uint16_t *data = nullptr;
        const uint16_t *mipData = nullptr;

        uint8_t shiftU = 0;
        uint8_t shiftV = 0;
        uint8_t mipCount = 0;
        bool cutout = false;
        bool tiled = false;

        PIP3D_FORCE_INLINE uint8_t vShift() const noexcept { return shiftV ? shiftV : shiftU; }
        PIP3D_FORCE_INLINE uint32_t width() const noexcept { return 1u << shiftU; }
        PIP3D_FORCE_INLINE uint32_t height() const noexcept { return 1u << vShift(); }
        PIP3D_FORCE_INLINE uint16_t maskU() const noexcept { return static_cast<uint16_t>(width() - 1u); }
        PIP3D_FORCE_INLINE uint16_t maskV() const noexcept { return static_cast<uint16_t>(height() - 1u); }
    };

    template <auto Pixel, int Su = 7, int Sv = 6, int Mips = 5, bool Cutout = false>
    struct BakedTexture
    {
        static_assert(Mips >= 0 && Mips <= Su && Mips <= Sv, "more mip levels than the size allows");

        static constexpr size_t kPixels = [] {
            size_t total = 0;
            for (int level = 0; level <= Mips; ++level)
                total += static_cast<size_t>(1u << (Su - level)) * (1u << (Sv - level));
            return total;
        }();

        static consteval std::array<uint16_t, kPixels> make()
        {
            std::array<uint16_t, kPixels> mem{};
            const int w0 = 1 << Su, h0 = 1 << Sv;
            for (int y = 0; y < h0; ++y)
                for (int x = 0; x < w0; ++x)
                    mem[static_cast<size_t>(y) * w0 + x] = Pixel(x, y);

            size_t prev = 0;
            size_t out = static_cast<size_t>(w0) * h0;
            for (int level = 1; level <= Mips; ++level)
            {
                const int pw = 1 << (Su - level + 1), w = 1 << (Su - level), h = 1 << (Sv - level);
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x)
                    {
                        uint32_t r = 0, g = 0, b = 0, n = 0;
                        for (int k = 0; k < 4; ++k)
                        {
                            const uint16_t p = mem[prev + static_cast<size_t>((2 * y + (k >> 1)) * pw + 2 * x + (k & 1))];
                            if (Cutout && p == kHole)
                                continue;
                            ++n;
                            r += (p >> 11) & 31u;
                            g += (p >> 5) & 63u;
                            b += p & 31u;
                        }
                        uint16_t texel = kHole;
                        if (n > 2 || (n == 2 && ((x + y) & 1)))
                        {
                            const uint32_t up = n == 2 ? static_cast<uint32_t>(((x >> 1) ^ (y >> 1)) & 1) : static_cast<uint32_t>((x + y) & 1);
                            const uint32_t bias = (n - 1 + up) / 2;
                            texel = static_cast<uint16_t>((((r + bias) / n) << 11) | (((g + bias) / n) << 5) | ((b + bias) / n));
                            if (Cutout && texel == kHole)
                                --texel;
                        }
                        mem[out + static_cast<size_t>(y) * w + x] = texel;
                    }
                prev = out;
                out += static_cast<size_t>(w) * h;
            }
            return mem;
        }

        alignas(64) static constexpr auto pixels = make();
        static constexpr Texture texture = {.data = pixels.data(),
                                            .mipData = Mips ? pixels.data() + (static_cast<size_t>(1) << (Su + Sv)) : nullptr,
                                            .shiftU = static_cast<uint8_t>(Su),
                                            .shiftV = static_cast<uint8_t>(Sv),
                                            .mipCount = static_cast<uint8_t>(Mips),
                                            .cutout = Cutout};
    };
}
