#include "Rendering/UI/Text.hpp"
#include "Core/Display.hpp"
#include "Rendering/UI/Data/Font.hpp"
#include "Rendering/Simd/Effects/Glyph.hpp"

namespace pip3D::ui
{
    namespace
    {
        uint32_t decode(const char *&p) noexcept
        {
            const uint8_t b = static_cast<uint8_t>(*p++);
            if (b < 0x80u)
                return b;
            int n = b >= 0xF0u ? 3 : b >= 0xE0u ? 2
                                 : b >= 0xC0u   ? 1
                                                : 0;
            if (!n)
                return '?';
            uint32_t cp = b & (0x3Fu >> n);
            while (n-- && (static_cast<uint8_t>(*p) & 0xC0u) == 0x80u)
                cp = (cp << 6) | (static_cast<uint8_t>(*p++) & 0x3Fu);
            return cp;
        }

        const Glyph &find(uint32_t cp, const Font &f) noexcept
        {
            if (cp - 0x20u < 95u)
                return f.glyphs[cp - 0x20u];
            if (cp - 0x0410u < 64u)
                return f.glyphs[f.cyr + (cp - 0x0410u)];
            int lo = 0, hi = f.count - 1;
            while (lo <= hi)
            {
                const int mid = (lo + hi) >> 1;
                if (f.codes[mid] == cp)
                    return f.glyphs[mid];
                if (f.codes[mid] < cp)
                    lo = mid + 1;
                else
                    hi = mid - 1;
            }
            return f.glyphs[f.fallback];
        }

        struct Ink
        {
            uint32_t keep, br, g, spare;
        };

        void mix(uint16_t color, Ink (&ink)[16], uint32_t alpha) noexcept
        {
            alpha += alpha >> 7;
            const uint32_t r = color >> 11, g = (color >> 5) & 0x3Fu, b = color & 0x1Fu;
            for (uint32_t a = 1; a < 16u; ++a)
            {
                const uint32_t w = ((a * 256u + 7u) / 15u * alpha + 128u) >> 8;
                ink[a] = {256u - w, ((b * w + 128u) << 16) | (r * w + 128u), g * w + 128u, 0};
            }
        }

        PIP3D_FORCE_INLINE void put(uint16_t *d, const Ink *ink, uint32_t a) noexcept
        {
            const Ink &k = ink[a];
            const uint32_t v = *d;
            const uint32_t br = (((v & 0x1Fu) << 16) | (v >> 11)) * k.keep + k.br;
            const uint32_t g = ((v >> 5) & 0x3Fu) * k.keep + k.g;
            *d = static_cast<uint16_t>(((br << 3) & 0xF800u) | ((g >> 3) & 0x07E0u) | (br >> 24));
        }

        void glyph(uint16_t *fb, int16_t bw, int16_t bh, int16_t x, int16_t base,
                   const Glyph &g, const uint16_t *pix, uint16_t color, const Ink *ink, bool solid) noexcept
        {
            const int gy = base - g.top;
            const int gx = x + g.dx;
            const uint16_t *e = pix + g.off;
            const uint16_t *const end = e + g.n;

#if PIP3D_SIMD
            if (solid && gx >= 0 && gy >= 0 && gx + g.w <= bw && gy + g.h <= bh)
            {
                static_assert(sizeof(Ink) == 16, "pip3d_glyph steps the ink table by 16 bytes");
                pip3d_glyph(fb + gy * bw + gx, e, g.n, ink, static_cast<uint32_t>(bw), color);
                return;
            }
#endif
            for (; e != end; ++e)
            {
                const uint32_t v = *e;
                const int px = gx + static_cast<int>((v >> 4) & 15u);
                const int py = gy + static_cast<int>(v >> 8);
                if (px >= 0 && px < bw && py >= 0 && py < bh)
                    put(fb + py * bw + px, ink, v & 15u);
            }
        }

        struct Tone
        {
            uint32_t key;
            uint32_t frame;
            uint32_t luma;
            uint16_t color;
        };
        constexpr int kTones = 8;
        Tone s_tones[kTones] = {};

        constexpr uint32_t kLumaR = 2392u, kLumaG = 2348u, kLumaB = 912u;
        constexpr uint32_t kHigh = 140000u, kLow = 110000u, kJump = 60000u;
    }

    const Font &defaultFont() noexcept { return kFont; }

    int16_t textWidth(const char *text, const Font &font) noexcept
    {
        if (!text)
            return 0;
        int w = 0;
        while (*text)
            w += find(decode(text), font).adv;
        return static_cast<int16_t>(w);
    }

    int16_t textHeight(const Font &font) noexcept { return font.line; }

    void drawText(uint16_t *fb, int16_t bw, int16_t bh, int16_t x, int16_t y,
                  const char *text, uint16_t color, const Font &font, uint8_t alpha) noexcept
    {
        if (!fb || !text || !*text || !alpha)
            return;

        const int16_t base = static_cast<int16_t>(y + font.cap - g_bandOffsetY);
        if (base - font.cap - font.above >= bh || base + font.line <= 0)
            return;

        Ink ink[16];
        mix(color, ink, alpha);
        int pen = x;
        while (*text && pen < bw)
        {
            const Glyph &g = find(decode(text), font);
            if (g.h && pen + g.dx + g.w > 0)
                glyph(fb, bw, bh, static_cast<int16_t>(pen), base, g, font.pix, color, ink, alpha == 255);
            pen += g.adv;
        }
    }

    uint16_t pickColor(const uint16_t *fb, int16_t bw, int16_t bh, const Viewport &view,
                       int16_t x, int16_t y, int16_t w, int16_t h) noexcept
    {
        const uint32_t key = 0x80000000u | (static_cast<uint32_t>(static_cast<uint16_t>(x)) << 16) | static_cast<uint16_t>(y);
        Tone *t = nullptr;
        for (Tone &c : s_tones)
            if (c.key == key)
            {
                t = &c;
                break;
            }
        if (t && t->frame == g_frameStamp)
            return t->color;
        if (!fb)
            return 0xFFFF;

        const int bandTop = g_bandOffsetY;
        const int xa = x < 0 ? 0 : x;
        const int xb = x + w > bw ? bw : x + w;
        const int step = w > 64 ? (w >> 4) : 4;
        uint32_t sum = 0, n = 0;
        for (int sy = y; sy < y + h; sy += 2)
        {
            if (sy < bandTop || sy >= bandTop + bh || sy < view.y || sy >= view.y + view.height)
                continue;
            const uint16_t *row = fb + (sy - bandTop) * bw;
            for (int sx = xa; sx < xb; sx += step)
            {
                if (sx < view.x || sx >= view.x + view.width)
                    continue;
                const uint32_t px = row[sx];
                sum += ((px >> 11) & 31u) * kLumaR + ((px >> 5) & 63u) * kLumaG + (px & 31u) * kLumaB;
                ++n;
            }
        }
        if (!n)
            return t ? t->color : 0xFFFF;
        const uint32_t luma = sum / n;

        if (!t)
        {
            t = &s_tones[0];
            for (Tone &c : s_tones)
                if (g_frameStamp - c.frame > g_frameStamp - t->frame)
                    t = &c;
            t->key = key;
            t->luma = luma;
            t->color = luma >= (kHigh + kLow) / 2 ? 0x0000 : 0xFFFF;
        }
        else
        {
            const int32_t d = static_cast<int32_t>(luma) - static_cast<int32_t>(t->luma);
            const uint32_t ad = d < 0 ? -d : d;
            t->luma = static_cast<uint32_t>(static_cast<int32_t>(t->luma) + (d >> (ad > kJump ? 1 : 2)));
            if (t->luma >= kHigh)
                t->color = 0x0000;
            else if (t->luma <= kLow)
                t->color = 0xFFFF;
        }
        t->frame = g_frameStamp;
        return t->color;
    }
}
