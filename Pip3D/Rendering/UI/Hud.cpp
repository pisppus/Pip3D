#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "Rendering/UI/Hud.hpp"
#include "Core/Display.hpp"
#include "Core/Logging.hpp"
#include "Core/Mem.hpp"
#include "Core/Timing.hpp"
#include "Resources/Psram.hpp"
#include "Rendering/Buffers/SpanBlend.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D::ui
{
    namespace
    {
        void fillRect(uint16_t *fb, int16_t bw, int16_t bh, int x, int y, int w, int h, uint16_t color, uint8_t alpha) noexcept
        {
            const int x0 = x < 0 ? 0 : x, x1 = x + w > bw ? bw : x + w;
            const int top = y - g_bandOffsetY;
            const int y0 = top < 0 ? 0 : top, y1 = top + h > bh ? bh : top + h;
            if (x0 >= x1 || y0 >= y1 || !alpha)
                return;
            const SpanBlend blend{Color(color), alpha};
            for (int row = y0; row < y1; ++row)
                blend.blendSpan(fb + row * bw + x0, x1 - x0);
        }
    }

    Hud::~Hud()
    {
        memFree(cmds_);
        memFree(chars_);
        memFree(stats_);
    }

    bool Hud::full() noexcept
    {
        static bool warned = false;
        if (!warned)
        {
            warned = true;
            LOGW(::pip3D::LOG_MODULE_RENDER, "Hud: more than %d commands or %d bytes of text in a frame, the rest is dropped", kCmds, kChars);
        }
        return true;
    }

    bool Hud::alloc() noexcept
    {
        if (!cmds_)
            cmds_ = static_cast<Cmd *>(memAlloc(sizeof(Cmd) * kCmds, 4));
        if (!chars_)
            chars_ = static_cast<char *>(memAlloc(kChars, 4));
        return cmds_ && chars_;
    }

    void Hud::text(int16_t x, int16_t y, int16_t w, const char *s, uint16_t color, bool autoColor, const Font &font, uint8_t alpha) noexcept
    {
        if (!s || !*s || !alpha || !alloc())
            return;
        const int len = static_cast<int>(std::strlen(s));
        if (count_ >= kCmds || used_ + len + 1 > kChars)
        {
            full();
            return;
        }
        std::memcpy(chars_ + used_, s, len + 1);
        cmds_[count_++] = {&font, x, y, static_cast<uint16_t>(w), color, static_cast<uint16_t>(used_),
                           static_cast<uint8_t>(autoColor ? kAuto : kText), alpha};
        used_ += len + 1;
        cover(x, y, w, font.cap + 3);
    }

    void Hud::cover(int x, int y, int w, int h) noexcept
    {
        if (open_ < 0)
            return;
        if (x < x0_)
            x0_ = static_cast<int16_t>(x);
        if (y < y0_)
            y0_ = static_cast<int16_t>(y);
        if (x + w > x1_)
            x1_ = static_cast<int16_t>(x + w);
        if (y + h > y1_)
            y1_ = static_cast<int16_t>(y + h);
    }

    void Hud::image(int16_t x, int16_t y, const Texture &tex, Blend blend, uint16_t key, uint8_t alpha) noexcept
    {
        if (!tex.data || !alloc())
            return;
        if (count_ >= kCmds || used_ + static_cast<int>(sizeof(ImageRef)) > kChars)
        {
            full();
            return;
        }
        const ImageRef ref{psramCopy(&tex), key, blend};
        __builtin_memcpy(chars_ + used_, &ref, sizeof(ref));
        imageDraw_ = &Hud::drawImage;
        const int w = 1 << tex.shiftU, h = 1 << tex.vShift();
        cmds_[count_++] = {nullptr, x, y, static_cast<uint16_t>(w), static_cast<uint16_t>(h), static_cast<uint16_t>(used_), kImage, alpha};
        used_ += sizeof(ref);
        cover(x, y, w, h);
    }

    void Hud::drawImage(const Cmd &c, uint16_t *band, ZBuffer &depth, const DisplayConfig &cfg) const noexcept
    {
        const int top = c.y - g_bandOffsetY;
        const int x0 = c.x > 0 ? c.x : 0, x1 = c.x + c.w < cfg.width ? c.x + c.w : cfg.width;
        const int y0 = top > 0 ? top : 0, y1 = top + c.aux < cfg.height ? top + c.aux : cfg.height;
        if (x0 >= x1 || y0 >= y1)
            return;
        for (int y = y0; y < y1; ++y)
            std::memset(depth.data() + y * cfg.rowPixels() + x0, 0, static_cast<size_t>(x1 - x0) * sizeof(uint16_t));
        ImageRef ref;
        __builtin_memcpy(&ref, chars_ + c.off, sizeof(ref));
        Rasterizer::SpritePaint paint;
        paint.blend = ref.blend;
        paint.alpha = c.alpha;
        paint.key = ref.key;
        Rasterizer::SpriteBrush brush(*ref.tex, paint, band, &depth, cfg, static_cast<float>(g_bandOffsetY));
        brush.rect(c.x, top, c.x + c.w, top + c.aux, kZUnits, 0.0f, 0.0f, 1.0f, 1.0f);
    }

    Hud::StatText *Hud::statText() noexcept
    {
        if (!stats_)
        {
            stats_ = static_cast<StatText *>(memAlloc(sizeof(StatText), 4));
            if (stats_)
                stats_->count = stats_->items = 0;
        }
        return stats_;
    }

    void Hud::rect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color, uint8_t alpha) noexcept
    {
        if (w <= 0 || h <= 0 || !alloc())
            return;
        if (count_ >= kCmds)
        {
            full();
            return;
        }
        cmds_[count_++] = {nullptr, x, y, static_cast<uint16_t>(w), static_cast<uint16_t>(h), color, kRect, alpha};
        cover(x, y, w, h);
    }

    void Hud::panelBegin(uint8_t alpha) noexcept
    {
        if (open_ >= 0 || !alloc())
            return;
        if (count_ >= kCmds)
        {
            full();
            return;
        }
        open_ = count_;
        cmds_[count_++] = {nullptr, 0, 0, 0, 0, 0, kRect, alpha};
        x0_ = y0_ = INT16_MAX;
        x1_ = y1_ = INT16_MIN;
    }

    void Hud::panelEnd() noexcept
    {
        if (open_ < 0)
            return;
        Cmd &c = cmds_[open_];
        open_ = -1;
        if (x1_ < x0_)
            return;
        const int x = x0_ - kPad < 0 ? 0 : x0_ - kPad;
        const int y = y0_ - kPad < 0 ? 0 : y0_ - kPad;
        c.x = static_cast<int16_t>(x);
        c.y = static_cast<int16_t>(y);
        c.w = static_cast<uint16_t>(x1_ + kPad - x);
        c.aux = static_cast<uint16_t>(y1_ + kPad - y);
    }

    void Hud::replay(uint16_t *band, ZBuffer &depth, const DisplayConfig &cfg, const Viewport &view) noexcept
    {
        const int16_t bw = cfg.width, bh = cfg.height;
        for (int i = 0; i < count_; ++i)
        {
            const Cmd &c = cmds_[i];
            if (c.kind == kImage)
            {
                (this->*imageDraw_)(c, band, depth, cfg);
                continue;
            }
            if (c.kind == kRect)
            {
                if (c.w)
                    fillRect(band, bw, bh, c.x, c.y, c.w, c.aux, c.off, c.alpha);
                continue;
            }
            const Font &font = *c.font;
            if (c.y + font.line + font.above <= g_bandOffsetY || c.y - 1 >= g_bandOffsetY + bh)
                continue;
            const char *s = chars_ + c.off;
            const uint16_t color = c.kind == kAuto ? pickColor(band, bw, bh, view, c.x, c.y, static_cast<int16_t>(c.w), font.cap) : c.aux;
            drawText(band, bw, bh, c.x, c.y, s, color, font, c.alpha);
        }
    }
}

namespace pip3D
{
    namespace
    {
        int16_t alignedX(int16_t x, int16_t w, Align align)
        {
            return align == Align::Left ? x : align == Align::Center ? static_cast<int16_t>(x - w / 2)
                                                                     : static_cast<int16_t>(x - w);
        }

        const Color kLabel{170, 175, 190};
        Color grade(float v, float good, float bad)
        {
            const bool lowerBetter = good < bad;
            const bool ok = lowerBetter ? v <= good : v >= good;
            const bool poor = lowerBetter ? v >= bad : v <= bad;
            return ok ? Color(120, 255, 140) : poor ? Color(255, 110, 100)
                                                    : Color(255, 220, 90);
        }
    }

    void Renderer::drawText(int16_t x, int16_t y, const char *text, Color color, Align align, uint8_t alpha)
    {
        if (!text || !hudRecording())
            return;
        const int16_t w = ui::textWidth(text, font());
        hud_.text(alignedX(x, w, align), y, w, text, color, false, font(), alpha);
    }

    void Renderer::drawTextf(int16_t x, int16_t y, Color color, const char *fmt, ...)
    {
        if (!hudRecording())
            return;
        char buf[128];
        va_list ap;
        va_start(ap, fmt);
        std::vsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);
        drawText(x, y, buf, color);
    }

    void Renderer::drawImage(int16_t x, int16_t y, const Texture &image, Blend blend, uint16_t key, uint8_t alpha)
    {
        if (hudRecording())
            hud_.image(x, y, image, blend, key, alpha);
    }

    void Renderer::drawRect(int16_t x, int16_t y, int16_t w, int16_t h, Color color, uint8_t alpha)
    {
        if (hudRecording())
            hud_.rect(x, y, w, h, color.rgb565, alpha);
    }

    void Renderer::drawTextAuto(int16_t x, int16_t y, const char *text, Align align)
    {
        if (!text || !hudRecording())
            return;
        const int16_t w = ui::textWidth(text, font());
        hud_.text(alignedX(x, w, align), y, w, text, 0, true, font());
    }

    void Renderer::beginPanel(uint8_t alpha)
    {
        if (hudRecording())
            hud_.panelBegin(alpha);
    }

    void Renderer::endPanel()
    {
        if (hudRecording())
            hud_.panelEnd();
    }

    void Renderer::flushHud()
    {
        if (hudDone_ || !isInitialized())
            return;
        hudDone_ = true;
        const DisplayConfig &cfg = frameBuffer_.getConfig();
        hud_.replay(frameBuffer_.getBuffer(), zBuffer_, cfg, viewport_);
    }

    void Renderer::drawStats(Stat items, int16_t x, int16_t y, Align align, uint8_t panel)
    {
        if (!hudRecording())
            return;
        ui::Hud::StatText *stats = hud_.statText();
        if (!stats)
            return;

        const uint32_t now = static_cast<uint32_t>(getSystemMicros());
        if (!stats->count || stats->items != static_cast<uint8_t>(items) || now - stats->takenUs >= 250000u)
        {
            stats->takenUs = now;
            stats->items = static_cast<uint8_t>(items);
            stats->count = 0;
            auto line = [&](const char *label, Color color, const char *fmt, auto... v) {
                if (stats->count >= ui::Hud::kStatLines)
                    return;
                auto &l = stats->line[stats->count++];
                l.label = label;
                std::snprintf(l.value, sizeof(l.value), fmt, v...);
                l.color = color.rgb565;
                l.labelW = ui::textWidth(label);
                l.valueW = ui::textWidth(l.value);
            };
            using detail::has;
            if (has(items, Stat::Fps))
                line("FPS", grade(getFPS(), 30.0f, 15.0f), "%.1f", getFPS());
            if (has(items, Stat::Frame))
                line("Frame", grade(getFrameTime() * 0.001f, 33.0f, 66.0f), "%.1f ms", getFrameTime() * 0.001f);
            if (has(items, Stat::Cores))
            {
                line("CPU0", grade(getCoreLoad(0), 70.0f, 92.0f), "%u%%", static_cast<unsigned>(getCoreLoad(0)));
                line("CPU1", grade(getCoreLoad(1), 70.0f, 92.0f), "%u%%", static_cast<unsigned>(getCoreLoad(1)));
            }
            if (has(items, Stat::Heap))
            {
                const float kb = static_cast<float>(memFreeInternal()) / 1024.0f;
                line("RAM", grade(kb, 24.0f, 8.0f), "%.0f/%.0f KB", kb, static_cast<float>(memTotalInternal()) / 1024.0f);
            }
            if (has(items, Stat::Block))
            {
                const float kb = static_cast<float>(memLargestInternal()) / 1024.0f;
                line("Block", grade(kb, 16.0f, 4.0f), "%.0f KB", kb);
            }
            if (has(items, Stat::Low))
            {
                const float kb = static_cast<float>(memMinFreeInternal()) / 1024.0f;
                line("Low", grade(kb, 16.0f, 4.0f), "%.0f KB", kb);
            }
            if (has(items, Stat::Psram) && memTotalExternal())
            {
                const float mb = static_cast<float>(memFreeExternal()) / 1048576.0f;
                const float all = static_cast<float>(memTotalExternal()) / 1048576.0f;
                line("PSRAM", grade(mb / all * 100.0f, 25.0f, 10.0f), "%.1f/%.1f MB", mb, all);
            }
            if (has(items, Stat::Tris))
                line("Tris", WHITE, "%u", static_cast<unsigned>(trisLast_));
        }

        constexpr int16_t kW = 112, kRow = 12;
        const int16_t left = alignedX(x, kW, align);
        const int16_t right = static_cast<int16_t>(left + kW);
        int16_t row = y;
        if (panel)
            beginPanel(panel);
        for (int i = 0; i < stats->count; ++i, row = static_cast<int16_t>(row + kRow))
        {
            const auto &l = stats->line[i];
            hud_.text(left, row, l.labelW, l.label, kLabel.rgb565, false, ui::defaultFont());
            hud_.text(static_cast<int16_t>(right - l.valueW), row, l.valueW, l.value, l.color, false, ui::defaultFont());
        }
        if (panel)
            endPanel();
    }
}
