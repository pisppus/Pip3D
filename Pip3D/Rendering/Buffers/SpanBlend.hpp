#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Math/Color.hpp"
#include "Rendering/Simd/Common/Pixels.hpp"

namespace pip3D
{
    class SpanBlend
    {
    public:
        SpanBlend(Color fg, uint8_t alpha)
        {
            const uint32_t a = alpha + (alpha >> 7u);
            ia_ = static_cast<uint16_t>(256u - a);
            r_c_ = static_cast<uint16_t>(((fg.rgb565 >> 11) & 0x1Fu) * a + 128u);
            g_c_ = static_cast<uint16_t>(((fg.rgb565 >> 5) & 0x3Fu) * a + 128u);
            b_c_ = static_cast<uint16_t>((fg.rgb565 & 0x1Fu) * a + 128u);
        }

        PIP3D_FORCE_INLINE Color blend(uint16_t bg) const
        {
            const uint32_t r = ((bg >> 11) * ia_ + r_c_) >> 8;
            const uint32_t g = (((bg >> 5) & 0x3Fu) * ia_ + g_c_) >> 8;
            const uint32_t b = ((bg & 0x1Fu) * ia_ + b_c_) >> 8;
            return Color(static_cast<uint16_t>((r << 11) | (g << 5) | b));
        }

        void blendSpan(uint16_t *dst, int count) const
        {
#if PIP3D_SIMD
            for (; count > 0 && (reinterpret_cast<uintptr_t>(dst) & 15u) != 0; --count, ++dst)
                *dst = blend(*dst).rgb565;
            if (count >= 8)
            {
                Simd::blend565(dst, static_cast<uint32_t>(count) >> 3, ia_, r_c_, g_c_, b_c_);
                dst += count & ~7;
                count &= 7;
            }
#endif
            for (; count > 0; --count, ++dst)
                *dst = blend(*dst).rgb565;
        }

    private:
        uint16_t ia_ = 256;
        uint16_t r_c_ = 128;
        uint16_t g_c_ = 128;
        uint16_t b_c_ = 128;
    };
}
