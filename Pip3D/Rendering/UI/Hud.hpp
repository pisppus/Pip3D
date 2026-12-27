#pragma once

#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Rendering/Sprites/Raster.hpp"
#include "Rendering/UI/Text.hpp"

namespace pip3D::ui
{
    class Hud
    {
    public:
        static constexpr int kStatLines = 10;

        struct StatLine
        {
            const char *label;
            char value[16];
            uint16_t color;
            int16_t labelW, valueW;
        };
        struct StatText
        {
            uint32_t takenUs;
            uint8_t items, count;
            StatLine line[kStatLines];
        };

        ~Hud();

        void begin() noexcept
        {
            count_ = used_ = 0;
            open_ = -1;
        }
        void text(int16_t x, int16_t y, int16_t w, const char *s, uint16_t color, bool autoColor, const Font &font, uint8_t alpha = 255) noexcept;
        void rect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color, uint8_t alpha) noexcept;
        void image(int16_t x, int16_t y, const Texture &tex, Blend blend, uint16_t key, uint8_t alpha) noexcept;
        void panelBegin(uint8_t alpha) noexcept;
        void panelEnd() noexcept;
        void replay(uint16_t *band, ZBuffer &depth, const DisplayConfig &cfg, const Viewport &view) noexcept;
        StatText *statText() noexcept;

    private:
        enum : uint8_t
        {
            kText,
            kAuto,
            kRect,
            kImage
        };
        static constexpr int kCmds = 40;
        static constexpr int kChars = 1280;
        static constexpr int kPad = 4;

        bool full() noexcept;

        struct ImageRef
        {
            const Texture *tex;
            uint16_t key;
            Blend blend;
        };

        struct Cmd
        {
            const Font *font;
            int16_t x, y;
            uint16_t w;
            uint16_t aux;
            uint16_t off;
            uint8_t kind;
            uint8_t alpha;
        };

        bool alloc() noexcept;
        void cover(int x, int y, int w, int h) noexcept;
        void drawImage(const Cmd &c, uint16_t *band, ZBuffer &depth, const DisplayConfig &cfg) const noexcept;
        using ImageDraw = void (Hud::*)(const Cmd &, uint16_t *, ZBuffer &, const DisplayConfig &) const noexcept;

        ImageDraw imageDraw_ = nullptr;
        Cmd *cmds_ = nullptr;
        char *chars_ = nullptr;
        StatText *stats_ = nullptr;
        int count_ = 0;
        int used_ = 0;
        int open_ = -1;
        int16_t x0_ = 0, y0_ = 0, x1_ = 0, y1_ = 0;
    };
}
