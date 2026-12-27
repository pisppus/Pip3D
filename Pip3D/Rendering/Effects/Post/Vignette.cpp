#include <cmath>

#include "Rendering/Effects/Post/Vignette.hpp"

#include "Core/Display.hpp"
#include "Core/Platform.hpp"
#include "Math/Dither.hpp"
#include "Rendering/Simd/Effects/Post.hpp"

namespace pip3D
{
    namespace
    {
        constexpr int kWidth = SURFACE_WIDTH;
        constexpr int kBlocks = kWidth / 8;

        struct VignetteDither
        {
            uint16_t v[4][16];

            constexpr VignetteDither() : v()
            {
                for (int y = 0; y < 4; ++y)
                    for (int i = 0; i < 8; ++i)
                    {
                        v[y][i] = static_cast<uint16_t>((kDitherMatrix10[y][i] * 2) >> 8);
                        v[y][8 + i] = static_cast<uint16_t>((kDitherMatrix10[y][i] * 8) >> 8);
                    }
            }
        };

        alignas(16) constexpr VignetteDither kVignetteDither;

        PIP3D_FORCE_INLINE int vignetteSquare(int d, int alpha) noexcept
        {
            const int nx = static_cast<int16_t>((d * alpha) >> 8);
            return static_cast<int16_t>((nx * nx) >> 8);
        }

        PIP3D_FORCE_INLINE int satAdd(int a, int b) noexcept
        {
            const int s = a + b;
            return s < -32768 ? -32768 : (s > 32767 ? 32767 : s);
        }
    }

    void Vignette::prepare(detail::VignetteJob &job) const noexcept
    {
        const float radius = radius_;
        const float inner = radius * radius;
        const float a = 0.5f / (1.0f - inner);
        const uint32_t c = color_.rgb565;
        job.params.alpha = static_cast<int16_t>(lroundf(65536.0f * sqrtf(a) / static_cast<float>(SCREEN_WIDTH)));
        job.params.strength = static_cast<int16_t>(lroundf(strength_ * 256.0f));
        job.params.tintR = static_cast<int16_t>(((c >> 11) & 0x1Fu) << 3);
        job.params.tintG = static_cast<int16_t>(c & 0x07E0u);
        job.params.tintB = static_cast<int16_t>(c & 0x1Fu);
        job.scale = static_cast<uint32_t>(lroundf(256.0f * a * 65536.0f / (static_cast<float>(SCREEN_HEIGHT) * static_cast<float>(SCREEN_HEIGHT))));
        job.base = static_cast<int>(lroundf(256.0f * inner / (1.0f - inner)));
        job.reach = static_cast<uint32_t>(lroundf(65536.0f * 256.0f / static_cast<float>(job.params.alpha)));
    }

    namespace detail
    {
        void vignetteClear(int alpha, int yb, uint32_t reach, int width, int &first, int &last) noexcept
        {
            first = 0;
            last = -1;
            if (yb > 0)
                return;
            uint32_t v = 256u * static_cast<uint32_t>(-yb);
            uint32_t root = 0;
            for (uint32_t bit = 1u << 30; bit; bit >>= 2)
            {
                if (v >= root + bit)
                {
                    v -= root + bit;
                    root = (root >> 1) + bit;
                }
                else
                    root >>= 1;
            }
            int d = static_cast<int>((root * reach) >> 16) - 2;
            if (d < 0)
                return;
            d = d > width ? width : d;
            const int xLow = (width - d) / 2;
            const int xHigh = (width - 1 + d) / 2;
            first = (xLow + 7) / 8;
            last = (xHigh + 1) / 8 - 1;
            if (first > last)
            {
                first = 0;
                last = -1;
            }
        }

        void vignetteBlocksRef(uint16_t *px, int x0, uint32_t blocks, int width, int y, int yb, const VignetteParams &p) noexcept
        {
            const uint16_t *amount = kVignetteDither.v[y & 3];
            for (uint32_t i = 0; i < blocks * 8; ++i)
            {
                const int x = x0 + static_cast<int>(i);
                const int d = 2 * x + 1 - width;
                int t = satAdd(vignetteSquare(d, p.alpha), yb);
                t = t < 0 ? 0 : t;
                const int u = static_cast<int16_t>((t * t) >> 8);
                int w = static_cast<int16_t>((u * p.strength) >> 8);
                w = w > 256 ? 256 : w;

                const int ditherRB = amount[x & 7];
                const int ditherG = amount[8 + (x & 7)];
                const int c = px[i];
                const int r = (c >> 8) & 0xF8;
                const int g = c & 0x07E0;
                const int b8 = ((c & 0x1F) * 2048) >> 8;
                const int r2 = (r + (((p.tintR - r) * w) >> 8) + ditherRB) & 0xF8;
                const int g2 = (g + (((p.tintG - g) * w) >> 8) + ditherG) & 0x07E0;
                const int b2 = (b8 + (((p.tintB * 8 - b8) * w) >> 8) + ditherRB) & 0xF8;
                px[i] = static_cast<uint16_t>((r2 << 8) | g2 | ((b2 * 32) >> 8));
            }
        }

        void vignetteBlocks(uint16_t *px, int x0, uint32_t blocks, int width, int y, int yb, const VignetteParams &p) noexcept
        {
#if PIP3D_SIMD
            alignas(16) int16_t start[8];
            for (int i = 0; i < 8; ++i)
                start[i] = static_cast<int16_t>(2 * (x0 + i) + 1 - width);
            const int16_t k[14] = {p.alpha, static_cast<int16_t>(yb), p.strength, 256,
                                   0x00F8, p.tintR,
                                   0x07E0, p.tintG,
                                   0x001F, 2048, static_cast<int16_t>(p.tintB * 8), 0x00F8, 32,
                                   16};
            Simd::vignette565(px, blocks, k, start, kVignetteDither.v[y & 3]);
#else
            vignetteBlocksRef(px, x0, blocks, width, y, yb, p);
#endif
        }

        void vignetteRow(uint16_t *row, int yAbs, const VignetteJob &j) noexcept
        {
            const int ny = 2 * yAbs + 1 - SCREEN_HEIGHT;
            const int yb = static_cast<int>((j.scale * static_cast<uint32_t>(ny * ny) + 0x8000u) >> 16) - j.base;

            int first, last;
            vignetteClear(j.params.alpha, yb, j.reach, SCREEN_WIDTH, first, last);
            if (first > 0)
                vignetteBlocks(row, 0, static_cast<uint32_t>(first), SCREEN_WIDTH, yAbs, yb, j.params);
            if (last + 1 < kBlocks)
                vignetteBlocks(row + (last + 1) * 8, (last + 1) * 8, static_cast<uint32_t>(kBlocks - last - 1), SCREEN_WIDTH, yAbs, yb, j.params);
        }
    }
}
