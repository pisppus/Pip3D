#pragma once

#include <cstdint>

#include "Core/Platform.hpp"

namespace pip3D
{
    inline constexpr int kDitherBits = 10;
    inline constexpr int kDitherWidth = 8;

    alignas(16) inline constexpr uint16_t kDitherMatrix10[4][kDitherWidth] = {
        {32, 544, 160, 672, 32, 544, 160, 672},
        {800, 288, 928, 416, 800, 288, 928, 416},
        {224, 736, 96, 608, 224, 736, 96, 608},
        {992, 480, 864, 352, 992, 480, 864, 352}};

    alignas(16) inline constexpr uint16_t kDitherMatrix8[4][kDitherWidth] = {
        {8, 136, 40, 168, 8, 136, 40, 168},
        {200, 72, 232, 104, 200, 72, 232, 104},
        {56, 184, 24, 152, 56, 184, 24, 152},
        {248, 120, 216, 88, 248, 120, 216, 88}};

    static_assert([] {
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < kDitherWidth; ++x)
                if (kDitherMatrix8[y][x] != kDitherMatrix10[y][x] >> (kDitherBits - 8))
                    return false;
        return true;
    }(),
                  "kDitherMatrix8 is kDitherMatrix10 in 8 bits");

    PIP3D_FORCE_INLINE const uint16_t *ditherRow10(int y) noexcept { return kDitherMatrix10[y & 3]; }
    PIP3D_FORCE_INLINE uint32_t ditherAt10(int x, int y) noexcept { return kDitherMatrix10[y & 3][x & 3]; }
    PIP3D_FORCE_INLINE const uint16_t *ditherRow8(int y) noexcept { return kDitherMatrix8[y & 3]; }
    PIP3D_FORCE_INLINE uint32_t ditherAt8(int x, int y) noexcept { return kDitherMatrix8[y & 3][x & 3]; }

    struct DarkFix
    {
        uint16_t mask, key, target;
    };

    inline constexpr DarkFix kDarkNeutral{0xFFDF, 0x0801, 0x0841};
    inline constexpr DarkFix kDarkPlain{0xFFFF, 0x0020, 0x0020};

    PIP3D_FORCE_INLINE constexpr uint16_t darkFix(uint16_t c, const DarkFix &f = kDarkNeutral) noexcept
    {
        const uint16_t t = static_cast<uint16_t>(c & f.mask);
        if (t == 0)
            return 0;
        return t == f.key ? f.target : c;
    }
}
