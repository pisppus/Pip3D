#pragma once

#include <cstdint>

#include "Core/Platform.hpp"

namespace pip3D
{
    namespace detail
    {
        struct Geometry
        {
            int surfaceW;
            int bandH;
            int bands;
        };

        constexpr int ceilDiv(int a, int b) noexcept { return (a + b - 1) / b; }
        constexpr Geometry resolveGeometry(int width, int height, int wantedBands, int budgetPixels) noexcept
        {
            const int sw = (width + 31) & ~31;
            int maxRows = (budgetPixels / sw) & ~7;
            maxRows = maxRows < 8 ? 8 : (maxRows > 56 ? 56 : maxRows);
            const int target = wantedBands > 0 ? ceilDiv(height, wantedBands) : maxRows;
            Geometry best{sw, 0, 0};
            long bestScore = -1;
            for (int bh = 8; bh <= ((height + 7) & ~7); bh += 8)
            {
                if (wantedBands <= 0 && bh > maxRows)
                    break;
                int n = ceilDiv(height, bh);
                if (bh % 16 != 0 && n % 2 != 0)
                    ++n;
                if (n > 32 || (n - 1) * bh >= height)
                    continue;
                const long waste = static_cast<long>(n) * bh - height;
                const long dist = bh > target ? bh - target : target - bh;
                const long score = waste * 2 + n * 8 + dist;
                if (bestScore < 0 || score < bestScore)
                {
                    bestScore = score;
                    best = Geometry{sw, bh, n};
                }
            }
            if (bestScore < 0)
            {
                const int bh = (ceilDiv(height, 32) + 15) & ~15;
                best = Geometry{sw, bh, ceilDiv(height, bh)};
            }
            return best;
        }

        inline constexpr int kAutoBandPixels = 20480;
        inline constexpr Geometry kGeometry =
            resolveGeometry(PIP3D_SCREEN_WIDTH, PIP3D_SCREEN_HEIGHT, PIP3D_SCREEN_BAND_COUNT, kAutoBandPixels);
    }

    inline constexpr uint16_t SCREEN_WIDTH = PIP3D_SCREEN_WIDTH;
    inline constexpr uint16_t SCREEN_HEIGHT = PIP3D_SCREEN_HEIGHT;
    inline constexpr uint16_t SURFACE_WIDTH = static_cast<uint16_t>(detail::kGeometry.surfaceW);
    inline constexpr uint16_t SCREEN_BAND_COUNT = static_cast<uint16_t>(detail::kGeometry.bands);
    inline constexpr uint16_t SCREEN_BAND_HEIGHT = static_cast<uint16_t>(detail::kGeometry.bandH);
    inline constexpr uint16_t SURFACE_HEIGHT = static_cast<uint16_t>(SCREEN_BAND_COUNT * SCREEN_BAND_HEIGHT);
    inline constexpr uint8_t BAND_BUFFERS = PIP3D_BAND_BUFFERS;
    static_assert(SCREEN_WIDTH >= 16 && SCREEN_HEIGHT >= 16, "the screen is at least 16 x 16 pixels");
    static_assert(SURFACE_WIDTH % 32 == 0 && SCREEN_BAND_HEIGHT % 8 == 0 && SURFACE_HEIGHT % 16 == 0, "the surface is tile aligned");
    static_assert(SURFACE_WIDTH >= SCREEN_WIDTH && SURFACE_HEIGHT >= SCREEN_HEIGHT && SURFACE_HEIGHT - SCREEN_HEIGHT < SCREEN_BAND_HEIGHT,
                  "the surface covers the screen with no empty band");
    static_assert(BAND_BUFFERS >= 2, "a band is drawn while the previous one is sent: at least 2 buffers");

    namespace detail
    {
        inline constexpr int kPostChunkRows = 4;
        constexpr bool ownsRow(int bandRow, int part) noexcept { return ((bandRow / kPostChunkRows) & 1) == part; }
    }

    inline int16_t g_bandOffsetY = 0;
    inline int16_t g_bandHeight = static_cast<int16_t>(SCREEN_BAND_HEIGHT);
    inline uint32_t g_frameStamp = 0;
    inline void (*g_frameBeginHook)() = nullptr;

    inline float g_wBufferScale = 1.0f;

    struct DisplayConfig
    {
        uint16_t width = PIP3D_SCREEN_WIDTH;
        uint16_t height = PIP3D_SCREEN_HEIGHT;
        int8_t cs = -1;
        int8_t dc = -1;
        int8_t rst = -1;
        int8_t bl = -1;
        int8_t mosi = -1;
        int8_t sclk = -1;
        uint32_t spi_freq = 80000000;

        uint16_t stride = 0;

        uint16_t minX = 0;

        PIP3D_FORCE_INLINE int32_t rowPixels() const noexcept { return stride ? stride : width; }

        DisplayConfig() = default;
        DisplayConfig(uint16_t w, uint16_t h) : width(w), height(h) {}
        DisplayConfig(uint16_t w, uint16_t h, int8_t cs_, int8_t dc_, int8_t rst_)
            : width(w), height(h), cs(cs_), dc(dc_), rst(rst_) {}
    };

    struct ScreenRect
    {
        int16_t x0 = INT16_MIN, y0 = INT16_MIN, x1 = INT16_MAX, y1 = INT16_MAX;

        PIP3D_FORCE_INLINE bool empty() const noexcept { return x0 > x1 || y0 > y1; }
        PIP3D_FORCE_INLINE bool operator==(const ScreenRect &o) const noexcept { return x0 == o.x0 && y0 == o.y0 && x1 == o.x1 && y1 == o.y1; }
        PIP3D_FORCE_INLINE ScreenRect operator&(const ScreenRect &o) const noexcept
        {
            return {x0 > o.x0 ? x0 : o.x0, y0 > o.y0 ? y0 : o.y0, x1 < o.x1 ? x1 : o.x1, y1 < o.y1 ? y1 : o.y1};
        }
    };

    struct Viewport
    {
        int16_t x = 0;
        int16_t y = 0;
        uint16_t width = SCREEN_WIDTH;
        uint16_t height = SCREEN_HEIGHT;

        Viewport() = default;
        Viewport(int16_t x_, int16_t y_, uint16_t w_, uint16_t h_)
            : x(x_), y(y_), width(w_), height(h_) {}
        Viewport(uint16_t w_, uint16_t h_) : width(w_), height(h_) {}
    };
}
