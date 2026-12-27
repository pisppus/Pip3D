#include <cmath>
#include <cstddef>
#include <cstring>

#include "Rendering/Effects/Post/Aberration.hpp"

#include "Core/Display.hpp"
#include "Core/Platform.hpp"
#include "Rendering/Simd/Common/Pixels.hpp"
#include "Rendering/Simd/Effects/Post.hpp"

namespace pip3D
{
    namespace
    {
        constexpr int kWidth = SURFACE_WIDTH;
        constexpr int kBlocks = kWidth / 8;
        constexpr int kPad = 16;
        constexpr int kRowBuf = kWidth + 2 * kPad;

        static_assert(kWidth % 8 == 0, "the passes work on blocks of 8 pixels");

        PIP3D_FORCE_INLINE void copyRow(uint16_t *dst, const uint16_t *src) noexcept
        {
#if PIP3D_SIMD
            Simd::copy32(dst, src, kBlocks / 2);
            if (kBlocks & 1)
                std::memcpy(dst + (kBlocks - 1) * 8, src + (kBlocks - 1) * 8, 8 * sizeof(uint16_t));
#else
            std::memcpy(dst, src, sizeof(uint16_t) * kWidth);
#endif
        }

        void aberrationRow(uint16_t *row, const detail::ShiftRun *runs, uint32_t runCount, uint16_t *buf) noexcept
        {
            copyRow(buf + kPad, row);
            const uint16_t left = row[0];
            const uint16_t right = row[kWidth - 1];
            for (int i = 0; i < kPad; ++i)
            {
                buf[i] = left;
                buf[kPad + kWidth + i] = right;
            }
            detail::shiftRuns(row, buf + kPad, runs, runCount);
        }
    }

    void Aberration::setStrength(float pixels) noexcept
    {
        strength_ = clamp(pixels, 0.0f, kMaxStrength);
        runCount_ = 0;
        if (strength_ < 0.5f)
            return;

        int last = 1000;
        for (int b = 0; b < kBlocks; ++b)
        {
            const float u = static_cast<float>(8 * b + 4 - SCREEN_WIDTH / 2) / static_cast<float>(SCREEN_WIDTH / 2);
            const int s = static_cast<int>(lroundf(strength_ * u));
            if (s == last)
                ++runs_[runCount_ - 1].blocks;
            else
            {
                runs_[runCount_++] = {1, static_cast<int16_t>(2 * s)};
                last = s;
            }
        }
    }

    namespace detail
    {
        void shiftRunsRef(uint16_t *px, const uint16_t *center, const ShiftRun *runs, uint32_t count) noexcept
        {
            for (uint32_t k = 0; k < count; ++k)
            {
                const ptrdiff_t shift = runs[k].bytes / 2;
                for (uint32_t i = 0; i < runs[k].blocks * 8u; ++i)
                    px[i] = static_cast<uint16_t>((center[i] & 0x07E0u) | (center[i - shift] & 0xF800u) | (center[i + shift] & 0x001Fu));
                px += runs[k].blocks * 8u;
                center += runs[k].blocks * 8u;
            }
        }

        void shiftRuns(uint16_t *px, const uint16_t *center, const ShiftRun *runs, uint32_t count) noexcept
        {
#if PIP3D_SIMD
            Simd::shiftRuns(px, center, reinterpret_cast<const uint16_t *>(runs), count);
#else
            shiftRunsRef(px, center, runs, count);
#endif
        }

        PIP3D_NOINLINE void aberrationRows(uint16_t *band, int from, int to, const ShiftRun *runs, uint32_t count) noexcept
        {
            alignas(16) uint16_t buf[kRowBuf];
            for (int y = from; y < to; ++y)
                aberrationRow(band + static_cast<size_t>(y) * kWidth, runs, count, buf);
        }
    }
}
