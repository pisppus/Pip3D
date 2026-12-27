#pragma once

#include <algorithm>
#include <cstdint>

#include "Core/Platform.hpp"

namespace pip3D::detail
{
    PIP3D_FORCE_INLINE uint32_t screenBlend(uint32_t px, uint32_t sumB, uint32_t sumG, uint32_t sumR)
    {
        const uint32_t pb = px & 0x1Fu;
        const uint32_t ab = std::min<uint32_t>(sumB >> 10, 31u);
        const uint32_t b = std::min<uint32_t>(31u, pb + ab - ((ab * pb) >> 5));
        const uint32_t pg = px & 0x07E0u;
        const uint32_t ag = std::min<uint32_t>(sumG >> 5, 0x07FFu) & 0x07E0u;
        const uint32_t g = std::min<uint32_t>(0x07E0u, pg + ag - (((ag * pg) >> 11) & 0x07E0u));
        const uint32_t pr = (px >> 1) & 0x7C00u;
        const uint32_t ar = std::min<uint32_t>(sumR, 32767u) & 0x7C00u;
        const uint32_t r = std::min<uint32_t>(32767u, pr + ar - (((ar * pr) >> 15) & 0x7C00u)) & 0x7C00u;
        return b | g | (r << 1);
    }
}
