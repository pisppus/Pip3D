#pragma once

#include <cstdint>

#include "Core/Display.hpp"
#include "Math/Color.hpp"

namespace pip3D
{
    class Renderer;
    class Weather;
    namespace detail
    {
        struct Tone
        {
            uint16_t r, g, b;
        };

        void weatherRows(const Weather &weather, uint16_t *band, int bandTop, const uint16_t *z, int part) noexcept;
    }

    class Weather
    {
    public:
        Weather() = default;
        ~Weather();
        Weather(const Weather &) = delete;
        Weather &operator=(const Weather &) = delete;

        void setRain(float amount) noexcept { rain_ = amount < 0.0f ? 0.0f : (amount > 1.0f ? 1.0f : amount); }
        float getRain() const noexcept { return rain_; }

        void setSnow(float amount) noexcept { snow_ = amount < 0.0f ? 0.0f : (amount > 1.0f ? 1.0f : amount); }
        float getSnow() const noexcept { return snow_; }

        void setWind(float wind) noexcept { wind_ = wind < -1.0f ? -1.0f : (wind > 1.0f ? 1.0f : wind); }
        float getWind() const noexcept { return wind_; }

        void setRainColor(Color color) noexcept { color_ = color; }
        Color getRainColor() const noexcept { return color_; }

        void setLightning(float perMinute) noexcept { lightning_ = perMinute < 0.0f ? 0.0f : (perMinute > 60.0f ? 60.0f : perMinute); }
        float getLightning() const noexcept { return lightning_; }
        void flash(float strength = 1.0f) noexcept;

        void setSplashes(bool on) noexcept { splashes_ = on; }
        bool hasSplashes() const noexcept { return splashes_; }

        void setSkyAuto(bool on) noexcept { skyAuto_ = on; }
        bool isSkyAuto() const noexcept { return skyAuto_; }

        void setFogAuto(bool on) noexcept { fogAuto_ = on; }
        bool isFogAuto() const noexcept { return fogAuto_; }

    private:
        friend class Renderer;
        friend void detail::weatherRows(const Weather &, uint16_t *, int, const uint16_t *, int) noexcept;

        static constexpr int kMaxStreaks = 400;
        static constexpr int kMaxFlakes = 320;
        static constexpr int kMaxSplashes = 56;

        static constexpr int kBands = SCREEN_BAND_COUNT;
        static constexpr int kStreakBin = 1024 / kBands;
        static constexpr int kFlakeBin = 640 / kBands;
        static constexpr int kRamp = 28;

        struct Streak
        {
            int16_t pos;
            uint16_t x;
            uint16_t turn;
            uint8_t layer;
        };

        struct Flake
        {
            int16_t pos;
            uint16_t home;
            uint8_t phase;
            uint8_t layer;
        };

        struct Splash
        {
            int16_t x;
            int16_t y;
            uint8_t age;
            uint8_t band;
        };

        template <int Cap>
        struct Bins
        {
            uint16_t count[kBands];
            uint16_t item[kBands][Cap];
        };

        struct Rain
        {
            Streak streak[kMaxStreaks];
            Bins<kStreakBin> bins;
            Splash splash[kMaxSplashes];
            uint16_t alpha[3][kRamp];
        };

        struct Snow
        {
            Flake flake[kMaxFlakes];
            uint16_t xs[kMaxFlakes];
            Bins<kFlakeBin> bins;
        };

        template <int Cap>
        static void bin(Bins<Cap> &bins, int index, int top, int bottom) noexcept;

        void beginFrame(Renderer &r, float dt) noexcept;
        bool active() const noexcept { return rainShown_ > 0.0f || snowShown_ > 0.0f; }
        float flashLevel() const noexcept { return flashLevel_; }
        float visibility() const noexcept { return visibility_; }

        void ease(float dt) noexcept;
        void lightning(float dt) noexcept;
        void applySky(Renderer &r) noexcept;
        void placeRain(float dt) noexcept;
        void placeSnow(float dt) noexcept;
        void placeSplashes(float dt) noexcept;

        Rain *rainBlock_ = nullptr;
        Snow *snowBlock_ = nullptr;
        int streakCount_ = 0;
        int flakeCount_ = 0;
        int splashCount_ = 0;

        int slope_ = 0;
        int length_[3] = {};
        int first_[3] = {};
        uint16_t snowAlpha_[3][2] = {};
        detail::Tone rainTone_ = {};
        detail::Tone splashTone_ = {};
        uint32_t splashK_ = 0;

        float rain_ = 0.0f;
        float snow_ = 0.0f;
        float rainShown_ = 0.0f;
        float snowShown_ = 0.0f;
        float wind_ = 0.0f;
        float lightning_ = 0.0f;
        float visibility_ = 1.0f;
        Color color_ = rgb(200, 215, 240);
        bool splashes_ = true;
        bool skyAuto_ = true;
        bool fogAuto_ = true;
        bool hazed_ = false;

        float rainAcc_[3] = {};
        float flakeAcc_[3] = {};
        float flakeDrift_[3] = {};
        float wobble_ = 0.0f;
        float splashClock_ = 0.0f;

        float flashAge_ = -1.0f;
        float flashPeak_ = 0.0f;
        float flashLevel_ = 0.0f;
        uint32_t seed_ = 0x9E3779B9u;
    };
}
