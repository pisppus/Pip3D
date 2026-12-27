#pragma once

#include <cstdint>

#include "Camera/Camera.hpp"
#include "Rendering/Frame/Projection.hpp"
#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Rendering/Mesh/Chunk/Pool.hpp"
#include "Rendering/Simd/Common/Pixels.hpp"
#include "Rendering/Rasterizer/Textured/Textured.hpp"

namespace pip3D::detail::mesh
{
    struct LitMemo
    {
        static constexpr uint32_t kSize = 64;
        uint32_t key[kSize];
        uint16_t color[kSize];

        void clear() noexcept
        {
            for (uint32_t i = 0; i < kSize; ++i)
                key[i] = 0xFFFFFFFFu;
        }
    };

    struct RenderSide
    {
        int16_t x0 = 0;
        int16_t width = SURFACE_WIDTH;
        ScreenProjector proj;
        ChunkPool pool;
        DisplayConfig cfg;
        ZBuffer zbuf;
        Rasterizer::detail::TexState *tex = nullptr;
        LitMemo litMemo;
        uint32_t statsTotal = 0;
        uint32_t statsCulled = 0;
        uint32_t statsOccluded = 0;
        uint32_t busyCycles = 0;

        [[nodiscard]] bool reaches(int32_t xMin, int32_t xMax) const noexcept
        {
            return xMax >= x0 && xMin < static_cast<int32_t>(x0) + width;
        }

        static constexpr int32_t kBlock = 8;
        static constexpr int32_t kBlockCols = SURFACE_WIDTH / kBlock;
        static constexpr int32_t kBlockRows = (SCREEN_BAND_HEIGHT + kBlock - 1) / kBlock;
        static_assert(SURFACE_WIDTH % kBlock == 0, "side windows are cut at multiples of 8 px");

        void resetOcclusion() noexcept
        {
            if (++gen_ == 0)
            {
                for (int32_t i = 0; i < kBlockCols * kBlockRows; ++i)
                    blockGen_[i] = 0;
                gen_ = 1;
            }
        }

        [[nodiscard]] bool hidden(int32_t xMin, int32_t xMax, int32_t yMin, int32_t yMax,
                                  uint16_t depth) noexcept
        {
            int32_t c0, c1, r0, r1;
            if (!blocksOf(xMin, xMax, yMin, yMax, c0, c1, r0, r1))
                return false;
            if (open(c0, r0, depth) || open(c1, r1, depth) || open(c1, r0, depth) || open(c0, r1, depth) ||
                open((c0 + c1) >> 1, (r0 + r1) >> 1, depth))
                return false;
            for (int32_t r = r0; r <= r1; ++r)
                for (int32_t c = c0; c <= c1; ++c)
                    if (open(c, r, depth))
                        return false;
            return true;
        }

        void touched(int32_t xMin, int32_t xMax, int32_t yMin, int32_t yMax) noexcept
        {
            int32_t c0, c1, r0, r1;
            if (!blocksOf(xMin, xMax, yMin, yMax, c0, c1, r0, r1))
                return;
            for (int32_t r = r0; r <= r1; ++r)
                for (int32_t c = c0; c <= c1; ++c)
                    blockGen_[r * kBlockCols + c] = 0;
        }

    private:
        PIP3D_FORCE_INLINE bool open(int32_t c, int32_t r, uint16_t depth) noexcept
        {
            const int32_t i = r * kBlockCols + c;
            if (blockGen_[i] != gen_)
            {
                blockMin_[i] = farthestIn(c, r);
                blockGen_[i] = gen_;
            }
            return blockMin_[i] < depth;
        }

        uint16_t blockMin_[kBlockCols * kBlockRows];
        uint8_t blockGen_[kBlockCols * kBlockRows] = {};
        uint8_t gen_ = 0;

        [[nodiscard]] bool blocksOf(int32_t xMin, int32_t xMax, int32_t yMin, int32_t yMax, int32_t &c0, int32_t &c1,
                                    int32_t &r0, int32_t &r1) const noexcept
        {
            const int32_t top = g_bandOffsetY;
            const int32_t right = static_cast<int32_t>(x0) + width - 1;
            const int32_t a = xMin > x0 ? xMin : x0;
            const int32_t b = xMax < right ? xMax : right;
            const int32_t y0 = yMin > top ? yMin - top : 0;
            const int32_t y1 = yMax < top + g_bandHeight - 1 ? yMax - top : g_bandHeight - 1;
            if (a > b || y0 > y1)
                return false;
            c0 = a / kBlock;
            c1 = b / kBlock;
            r0 = y0 / kBlock;
            r1 = y1 / kBlock;
            return true;
        }

        [[nodiscard]] uint16_t farthestIn(int32_t c, int32_t r) const noexcept
        {
            const int32_t rows = (r + 1) * kBlock <= g_bandHeight ? kBlock : g_bandHeight - r * kBlock;
            const uint16_t *cells = zbuf.data() + static_cast<uint32_t>(r * kBlock) * ZBuffer::kStride + c * kBlock;
#if PIP3D_SIMD
            return static_cast<uint16_t>(Simd::zMin8(cells, static_cast<uint32_t>(rows), ZBuffer::kStride * 2u));
#else
            uint32_t low = 0x7FFFu;
            for (int32_t y = 0; y < rows; ++y, cells += ZBuffer::kStride)
                for (int32_t x = 0; x < kBlock; ++x)
                {
                    const uint32_t v = cells[x] & 0x7FFFu;
                    low = v < low ? v : low;
                }
            return static_cast<uint16_t>(low);
#endif
        }
    };
}
