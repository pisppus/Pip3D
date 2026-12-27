#pragma once

#include <cstdint>
#include <cmath>

#include "Core/Platform.hpp"

namespace pip3D
{
    namespace detail
    {
        inline constexpr uint32_t kNeutralMax = 6;
        PIP3D_FORCE_INLINE constexpr uint16_t pack565(uint32_t r5, uint32_t g6, uint32_t b5) noexcept
        {
            if (r5 == b5 && r5 <= kNeutralMax)
            {
                const int e = static_cast<int>(g6) - 2 * static_cast<int>(r5);
                if (e >= -1 && e <= 1)
                    g6 = 2u * r5;
                else if (r5 == 0 && g6 <= 3u)
                    g6 = 0;
            }
            return static_cast<uint16_t>((r5 << 11) | (g6 << 5) | b5);
        }
    }

    struct Color
    {
        uint16_t rgb565;

        constexpr Color() : rgb565(0) {}
        constexpr Color(uint16_t raw565) : rgb565(raw565) {}

        constexpr Color(uint8_t r, uint8_t g, uint8_t b)
            : rgb565(detail::pack565((static_cast<uint32_t>(r) * 31u + 127u) / 255u,
                                     (static_cast<uint32_t>(g) * 63u + 127u) / 255u,
                                     (static_cast<uint32_t>(b) * 31u + 127u) / 255u)) {}

        constexpr operator uint16_t() const { return rgb565; }

        constexpr uint16_t r5() const { return (rgb565 >> 11) & 0x1Fu; }
        constexpr uint16_t g6() const { return (rgb565 >> 5) & 0x3Fu; }
        constexpr uint16_t b5() const { return rgb565 & 0x1Fu; }

        PIP3D_FORCE_INLINE constexpr uint8_t brightness() const
        {
            return static_cast<uint8_t>((r5() * 631u + g6() * 609u + b5() * 240u) >> 8);
        }

        PIP3D_FORCE_INLINE void toFloat(float &r, float &g, float &b) const
        {
            static constexpr float INV_31 = 1.0f / 31.0f;
            static constexpr float INV_63 = 1.0f / 63.0f;
            r = static_cast<float>(r5()) * INV_31;
            g = static_cast<float>(g6()) * INV_63;
            b = static_cast<float>(b5()) * INV_31;
        }

        PIP3D_FORCE_INLINE constexpr Color blend(const Color &c, uint8_t alpha) const
        {
            if (alpha == 0)
                return *this;
            if (alpha == 255)
                return c;

            const uint16_t factor = static_cast<uint16_t>(alpha) + (alpha >> 7);
            return blend256(c, factor);
        }

        PIP3D_FORCE_INLINE constexpr Color darken(uint8_t amt) const
        {
            if (amt == 0)
                return *this;
            if (amt == 255)
                return Color(0);

            const uint32_t keep = 256u - (static_cast<uint32_t>(amt) + (amt >> 7));
            const uint32_t r = ((rgb565 >> 11) * keep + 128u) >> 8;
            const uint32_t g = ((((rgb565 >> 5) & 0x3Fu) * keep) + 128u) >> 8;
            const uint32_t b = ((rgb565 & 0x1Fu) * keep + 128u) >> 8;

            return Color(detail::pack565(r, g, b));
        }

        PIP3D_FORCE_INLINE constexpr Color lighten(uint8_t amt) const
        {
            if (amt == 0)
                return *this;

            const uint32_t r = r5() + (((31 * amt) + 127) >> 8);
            const uint32_t g = g6() + (((63 * amt) + 127) >> 8);
            const uint32_t b = b5() + (((31 * amt) + 127) >> 8);

            const uint32_t r_clamped = r > 31 ? 31 : r;
            const uint32_t g_clamped = g > 63 ? 63 : g;
            const uint32_t b_clamped = b > 31 ? 31 : b;

            return Color(detail::pack565(r_clamped, g_clamped, b_clamped));
        }

    private:
        PIP3D_FORCE_INLINE constexpr Color blend256(const Color &c, uint16_t factor) const
        {
            const uint32_t ia = 256u - factor;
            const uint32_t c1 = rgb565;
            const uint32_t c2 = c.rgb565;

            const uint32_t r = ((c1 >> 11) * ia + (c2 >> 11) * factor + 128u) >> 8;
            const uint32_t g = ((((c1 >> 5) & 0x3Fu) * ia + ((c2 >> 5) & 0x3Fu) * factor + 128u) >> 8);
            const uint32_t b = ((c1 & 0x1Fu) * ia + (c2 & 0x1Fu) * factor + 128u) >> 8;

            return Color(detail::pack565(r, g, b));
        }
    };

    constexpr Color rgb(uint8_t r, uint8_t g, uint8_t b)
    {
        return Color(r, g, b);
    }

    PIP3D_FORCE_INLINE Color rgbF(float r, float g, float b)
    {
        int ir = static_cast<int>(r * 31.0f + 0.5f);
        int ig = static_cast<int>(g * 63.0f + 0.5f);
        int ib = static_cast<int>(b * 31.0f + 0.5f);

        ir = ir < 0 ? 0 : (ir > 31 ? 31 : ir);
        ig = ig < 0 ? 0 : (ig > 63 ? 63 : ig);
        ib = ib < 0 ? 0 : (ib > 31 ? 31 : ib);

        return Color(detail::pack565(static_cast<uint32_t>(ir), static_cast<uint32_t>(ig), static_cast<uint32_t>(ib)));
    }

    inline Color hsv(float h, float s, float v)
    {
        h -= static_cast<float>(static_cast<int>(h));
        if (h < 0.0f)
            h += 1.0f;

        const float h6 = h * 6.0f;
        const int i = static_cast<int>(h6);
        const float f = h6 - static_cast<float>(i);
        const float p = v * (1.0f - s);
        const float q = v * (1.0f - f * s);
        const float t = v * (1.0f - (1.0f - f) * s);

        constexpr float scale = 255.0f;
        switch (i % 6)
        {
        case 0:
            return rgb(static_cast<uint8_t>(v * scale),
                       static_cast<uint8_t>(t * scale),
                       static_cast<uint8_t>(p * scale));
        case 1:
            return rgb(static_cast<uint8_t>(q * scale),
                       static_cast<uint8_t>(v * scale),
                       static_cast<uint8_t>(p * scale));
        case 2:
            return rgb(static_cast<uint8_t>(p * scale),
                       static_cast<uint8_t>(v * scale),
                       static_cast<uint8_t>(t * scale));
        case 3:
            return rgb(static_cast<uint8_t>(p * scale),
                       static_cast<uint8_t>(q * scale),
                       static_cast<uint8_t>(v * scale));
        case 4:
            return rgb(static_cast<uint8_t>(t * scale),
                       static_cast<uint8_t>(p * scale),
                       static_cast<uint8_t>(v * scale));
        case 5:
            return rgb(static_cast<uint8_t>(v * scale),
                       static_cast<uint8_t>(p * scale),
                       static_cast<uint8_t>(q * scale));
        default:
            return Color(0);
        }
    }

    inline Color kelvin(float k)
    {
        const float t = k * 0.01f;
        float r, g, b;

        const bool t_le_66 = (t <= 66.0f);

        if (t_le_66)
        {
            r = 255.0f;
        }
        else
        {
            const float val = t - 60.0f;
            r = 329.7f * powf(val < 1.0f ? 1.0f : val, -0.133f);
            r = r < 0.0f ? 0.0f : (r > 255.0f ? 255.0f : r);
        }

        if (t_le_66)
        {
            const float val = t;
            g = 99.5f * logf(val < 1.0f ? 1.0f : val) - 161.1f;
            g = g < 0.0f ? 0.0f : (g > 255.0f ? 255.0f : g);
        }
        else
        {
            const float val = t - 60.0f;
            g = 288.1f * powf(val < 1.0f ? 1.0f : val, -0.076f);
            g = g < 0.0f ? 0.0f : (g > 255.0f ? 255.0f : g);
        }

        if (t >= 66.0f)
        {
            b = 255.0f;
        }
        else if (t <= 19.0f)
        {
            b = 0.0f;
        }
        else
        {
            const float val = t - 10.0f;
            b = 138.5f * logf(val < 1.0f ? 1.0f : val) - 305.0f;
            b = b < 0.0f ? 0.0f : (b > 255.0f ? 255.0f : b);
        }

        return rgb(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
    }

    PIP3D_FORCE_INLINE Color lerp(const Color &a, const Color &b, float t)
    {
        if (t <= 0.0f)
            return a;
        if (t >= 1.0f)
            return b;
        return a.blend(b, static_cast<uint8_t>(t * 255.0f + 0.5f));
    }

    inline constexpr Color WHITE{0xFFFF};
    inline constexpr Color BLACK{0x0000};
    inline constexpr Color RED{0xF800};
    inline constexpr Color GREEN{0x07E0};
    inline constexpr Color BLUE{0x001F};
    inline constexpr Color CYAN{0x07FF};
    inline constexpr Color MAGENTA{0xF81F};
    inline constexpr Color YELLOW{0xFFE0};
    inline constexpr Color GRAY{0x8410};
    inline constexpr Color DARK_GRAY{0x4208};
    inline constexpr Color LIGHT_GRAY{0xC618};
    inline constexpr Color ORANGE{0xFD20};
    inline constexpr Color PINK{0xFE19};
    inline constexpr Color PURPLE{0x780F};
    inline constexpr Color BROWN{0xA145};

    namespace detail
    {
        inline constexpr uint32_t rbField(uint16_t c) noexcept { return c & 0xF81Fu; }
        inline constexpr uint32_t gField(uint16_t c) noexcept { return c & 0x07E0u; }

        struct Rgb8x
        {
            uint16_t r, g, b;

            static constexpr Rgb8x of(Color c) noexcept
            {
                return {static_cast<uint16_t>(c.r5() * 8u), static_cast<uint16_t>(c.g6() * 8u), static_cast<uint16_t>(c.b5() * 8u)};
            }

            constexpr Color color() const noexcept
            {
                return Color(pack565((r + 4u) >> 3, (g + 4u) >> 3, (b + 4u) >> 3));
            }
        };

        constexpr Rgb8x hazeOf(Rgb8x base, Rgb8x tone, uint32_t amount) noexcept
        {
            const uint32_t luma = (base.r * 616u + base.g * 604u + base.b * 224u) / 1600u;
            const uint32_t scale = luma < 32u ? 32u : (luma > 256u ? 256u : luma);
            const uint32_t keep = 256u - amount;
            const auto mix = [&](uint32_t from, uint32_t to) { return static_cast<uint16_t>((from * keep + ((to * scale) >> 8) * amount + 128u) >> 8); };
            return {mix(base.r, tone.r), mix(base.g, tone.g), mix(base.b, tone.b)};
        }
    }

    inline Color samplePalette(const Color *palette, int size, float t)
    {
        if (size <= 0 || !palette)
            return Color(0);
        if (size == 1)
            return palette[0];

        t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
        const float scaled = t * (size - 1);
        const int i = static_cast<int>(scaled);
        if (i >= size - 1)
            return palette[size - 1];

        const float f = scaled - static_cast<float>(i);
        const uint8_t alpha = static_cast<uint8_t>(f * 255.0f);
        return palette[i].blend(palette[i + 1], alpha);
    }
}
