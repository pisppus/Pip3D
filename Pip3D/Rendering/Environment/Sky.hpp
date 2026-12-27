#pragma once

#include <cstdint>

#include "Core/Display.hpp"
#include "Math/Color.hpp"

namespace pip3D
{
    enum SkyType : uint8_t
    {
        DAY,
        SUNSET,
        NIGHT,
        DAWN,
        OVERCAST,
        MIDDAY,
        STORM,
        SANDSTORM,
        SPACE,
        ALIEN,
        CUSTOM
    };

    namespace detail
    {
        struct SkyAccess;
    }

    class Sky
    {
    public:
        Sky(SkyType preset = DAY) noexcept { setPreset(preset); }
        Sky(Color top, Color horizon, Color ground) noexcept { setColors(top, horizon, ground); }

        void setPreset(SkyType preset) noexcept;
        void setColors(Color top, Color horizon, Color ground) noexcept;
        SkyType getType() const noexcept { return type_; }
        Color getTop() const noexcept { return top_; }
        Color getHorizon() const noexcept { return horizon_; }
        Color getGround() const noexcept { return ground_; }
        bool isEnabled() const noexcept { return enabled_; }

        float getLightTemp() const noexcept;
        Color colorAt(int y) const noexcept;

    private:
        friend class Renderer;
        friend struct detail::SkyAccess;

        void setHaze(Color tone, uint32_t amount) noexcept;
        Color shown(int i) const noexcept { return haze_ ? seen_[i] : (i == 0 ? top_ : (i == 1 ? horizon_ : ground_)); }
        detail::Rgb8x ext(int i) const noexcept;
        void fillBand(uint16_t *dst, int bandTop, int shiftRows, int rows = SCREEN_BAND_HEIGHT) const noexcept;

        Color top_, horizon_, ground_;
        SkyType type_ = DAY;
        bool enabled_ = true;
        Color seen_[3];
        detail::Rgb8x extSeen_[3] = {};
        uint16_t haze_ = 0;
    };

    namespace detail
    {
        inline constexpr float kSunDiscScale = 0.6f;
        struct SkyAccess
        {
            static Color top(const Sky &s) noexcept { return s.shown(0); }
            static Color horizon(const Sky &s) noexcept { return s.shown(1); }
            static Color ground(const Sky &s) noexcept { return s.shown(2); }
            static void haze(Sky &s, Color tone, uint32_t amount) noexcept { s.setHaze(tone, amount); }
            static Rgb8x ext(const Sky &s, int i) noexcept { return s.ext(i); }
            static void fill(const Sky &s, uint16_t *dst, int bandTop, int shiftRows, int rows = SCREEN_BAND_HEIGHT) noexcept
            {
                s.fillBand(dst, bandTop, shiftRows, rows);
            }
        };
    }
}
