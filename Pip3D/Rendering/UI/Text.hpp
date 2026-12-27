#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"

namespace pip3D
{
    enum Align : uint8_t
    {
        Left,
        Center,
        Right
    };

    enum Stat : uint8_t
    {
        Fps = 1,
        Frame = 2,
        Cores = 4,
        Heap = 8,
        Block = 16,
        Psram = 32,
        Low = 64,
        Tris = 128,
        Basic = Fps | Frame | Cores | Heap | Block | Psram,
        All = 255
    };
    constexpr Stat operator|(Stat a, Stat b) { return static_cast<Stat>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b)); }

    namespace detail
    {
        constexpr bool has(Stat set, Stat item) { return (static_cast<uint8_t>(set) & static_cast<uint8_t>(item)) != 0; }
    }

    namespace ui
    {
        struct Glyph
        {
            uint16_t off;
            uint8_t n;
            uint8_t w, h;
            int8_t dx;
            int8_t top;
            uint8_t adv;
        };

        struct Font
        {
            const uint16_t *codes;
            const Glyph *glyphs;
            const uint16_t *pix;
            uint16_t count;
            uint16_t fallback;
            uint16_t cyr;
            uint8_t cap;
            uint8_t above;
            uint8_t line;
        };

        const Font &defaultFont() noexcept;
        int16_t textWidth(const char *text, const Font &font = defaultFont()) noexcept;
        int16_t textHeight(const Font &font = defaultFont()) noexcept;
        void drawText(uint16_t *band, int16_t bandW, int16_t bandH, int16_t x, int16_t y, const char *text,
                      uint16_t color, const Font &font = defaultFont(), uint8_t alpha = 255) noexcept;

        uint16_t pickColor(const uint16_t *band, int16_t bandW, int16_t bandH, const Viewport &view,
                           int16_t x, int16_t y, int16_t w, int16_t h) noexcept;
    }
}
