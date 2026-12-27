#include <cmath>
#include <cstring>
#include <new>

#include "Rendering/Environment/Weather.hpp"

#include "Core/Platform.hpp"
#include "Math/Dither.hpp"
#include "Core/Display.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    namespace
    {
        constexpr int kWidth = SURFACE_WIDTH;
        constexpr int kRows = SCREEN_BAND_HEIGHT;
        constexpr int kStreakCycle = SURFACE_HEIGHT + 48;
        constexpr int kFlakeCycle = SURFACE_HEIGHT + 32;
        constexpr int kDrift = 10;
        constexpr float kEaseRate = 1.6f;
        constexpr float kSplashRate = 2.2f;

        struct RainLayer
        {
            int length;
            float speed;
            int alpha;
        };

        constexpr RainLayer kRain[3] = {{10, 330.0f, 120}, {16, 520.0f, 165}, {28, 800.0f, 215}};

        struct SnowLayer
        {
            float speed;
            int alpha;
            int sway;
            uint32_t swayTurns;
            float drift;
        };

        constexpr SnowLayer kSnow[3] = {{26.0f, 18, 3, 1, 40.0f}, {48.0f, 26, 6, 1, 70.0f}, {80.0f, 32, 10, 2, 110.0f}};

        constexpr int8_t kSway[64] = {0, 12, 25, 37, 49, 60, 71, 81, 90, 98, 106, 112, 117,
                                      122, 125, 126, 127, 126, 125, 122, 117, 112, 106, 98, 90, 81,
                                      71, 60, 49, 37, 25, 12, 0, -12, -25, -37, -49, -60, -71,
                                      -81, -90, -98, -106, -112, -117, -122, -125, -126, -127, -126, -125, -122,
                                      -117, -112, -106, -98, -90, -81, -71, -60, -49, -37, -25, -12};

        constexpr detail::Tone kWhite = {31, 63, 31};

        constexpr int8_t kRingCos[12] = {127, 110, 64, 0, -64, -110, -127, -110, -64, 0, 64, 110};
        constexpr int8_t kRingSin[12] = {0, 64, 110, 127, 110, 64, 0, -64, -110, -127, -110, -64};

        PIP3D_FORCE_INLINE int rainLayerOf(int i) noexcept
        {
            const int k = i % 20;
            return k < 10 ? 0 : (k < 17 ? 1 : 2);
        }

        PIP3D_FORCE_INLINE int snowLayerOf(int i) noexcept
        {
            const int k = i % 20;
            return k < 8 ? 0 : (k < 15 ? 1 : 2);
        }

        PIP3D_FORCE_INLINE uint32_t seedOf(uint32_t i) noexcept
        {
            uint32_t x = (i + 1u) * 2654435761u;
            x ^= x >> 15;
            x *= 2246822519u;
            x ^= x >> 13;
            return x;
        }

        PIP3D_FORCE_INLINE float random01(uint32_t &s) noexcept
        {
            s ^= s << 13;
            s ^= s >> 17;
            s ^= s << 5;
            return static_cast<float>(s >> 8) * (1.0f / 16777216.0f);
        }

        PIP3D_FORCE_INLINE uint16_t columnOf(uint32_t i, uint32_t turn) noexcept
        {
            return static_cast<uint16_t>(kDrift + (((seedOf(i ^ (turn * 0x9E3779B1u)) >> 16) * (kWidth - 2 * kDrift - 2)) >> 16));
        }

        PIP3D_FORCE_INLINE detail::Tone toneOf(Color c) noexcept { return {c.r5(), c.g6(), c.b5()}; }

        PIP3D_FORCE_INLINE void blendTo(uint16_t *p, const detail::Tone &t, uint32_t a, int y, int x) noexcept
        {
            const uint32_t d = *p;
            const uint32_t k = 256u - a;
            const uint32_t dth = kDitherMatrix8[y & 3][x & 3];
            const uint32_t r = ((d >> 11) * k + t.r * a + dth) >> 8;
            const uint32_t g = (((d >> 5) & 0x3Fu) * k + t.g * a + dth) >> 8;
            const uint32_t b = ((d & 0x1Fu) * k + t.b * a + dth) >> 8;
            *p = static_cast<uint16_t>((r << 11) | (g << 5) | b);
        }
    }

    Weather::~Weather()
    {
        delete rainBlock_;
        delete snowBlock_;
    }

    void Weather::flash(float strength) noexcept
    {
        flashAge_ = 0.0f;
        flashPeak_ = strength < 0.0f ? 0.0f : (strength > 1.0f ? 1.0f : strength);
    }

    template <int Cap>
    void Weather::bin(Bins<Cap> &bins, int index, int top, int bottom) noexcept
    {
        top = top < 0 ? 0 : top;
        bottom = bottom > SURFACE_HEIGHT ? SURFACE_HEIGHT : bottom;
        if (top >= bottom)
            return;
        for (int b = top / kRows; b <= (bottom - 1) / kRows; ++b)
            if (bins.count[b] < Cap)
                bins.item[b][bins.count[b]++] = static_cast<uint16_t>(index);
    }

    void Weather::beginFrame(Renderer &r, float step) noexcept
    {
        const float dt = step > 0.1f ? 0.1f : step;

        ease(dt);
        lightning(dt);
        applySky(r);

        if (rainShown_ <= 0.0f && rainBlock_)
        {
            delete rainBlock_;
            rainBlock_ = nullptr;
            streakCount_ = 0;
            splashCount_ = 0;
        }
        if (snowShown_ <= 0.0f && snowBlock_)
        {
            delete snowBlock_;
            snowBlock_ = nullptr;
            flakeCount_ = 0;
        }
        if (!active())
            return;

        const Camera &cam = r.camera_;
        const float focal = static_cast<float>(SCREEN_HEIGHT) * 0.5f / tanf(cam.fovY * kDegToRad * 0.5f);
        splashK_ = static_cast<uint32_t>(0.26f * focal / g_wBufferScale * 65536.0f);

        if (rainShown_ > 0.0f)
        {
            placeRain(dt);
            placeSplashes(dt);
        }
        if (snowShown_ > 0.0f)
            placeSnow(dt);
    }

    void Weather::ease(float dt) noexcept
    {
        const float k = 1.0f - expf(-dt * kEaseRate);
        rainShown_ += (rain_ - rainShown_) * k;
        snowShown_ += (snow_ - snowShown_) * k;
        if (fabsf(rain_ - rainShown_) < 0.004f)
            rainShown_ = rain_;
        if (fabsf(snow_ - snowShown_) < 0.004f)
            snowShown_ = snow_;
    }

    void Weather::lightning(float dt) noexcept
    {
        if (lightning_ > 0.0f && flashAge_ < 0.0f && random01(seed_) < lightning_ * dt * (1.0f / 60.0f))
            flash(0.6f + 0.4f * random01(seed_));

        flashLevel_ = 0.0f;
        if (flashAge_ >= 0.0f)
        {
            const float t = flashAge_;
            const float second = t > 0.17f ? 0.7f * expf(-(t - 0.17f) * 12.0f) : 0.0f;
            const float first = expf(-t * 14.0f);
            flashLevel_ = flashPeak_ * (first > second ? first : second);
            flashAge_ += dt;
            if (flashAge_ > 0.6f)
                flashAge_ = -1.0f;
        }
    }

    void Weather::applySky(Renderer &r) noexcept
    {
        Sky &sky = r.sky_;
        CloudLayer &clouds = r.clouds_;

        float wet = rainShown_ * 1.6f > snowShown_ * 1.4f ? rainShown_ * 1.6f : snowShown_ * 1.4f;
        wet = wet > 1.0f ? 1.0f : wet;
        if (skyAuto_ && wet > 0.0f)
        {
            const float snowPart = snowShown_ / (rainShown_ + snowShown_);
            const float dark = 1.0f - 0.3f * rainShown_ * (1.0f - snowPart);
            const float red = (170.0f * (1.0f - snowPart) + 225.0f * snowPart) * dark;
            const float green = (178.0f * (1.0f - snowPart) + 230.0f * snowPart) * dark;
            const float blue = (190.0f * (1.0f - snowPart) + 240.0f * snowPart) * dark;
            const Color tone = rgb(static_cast<uint8_t>(red), static_cast<uint8_t>(green), static_cast<uint8_t>(blue));
            const uint32_t amount = static_cast<uint32_t>(wet * 256.0f + 0.5f);
            detail::SkyAccess::haze(sky, tone, amount);
            detail::CloudAccess::haze(clouds, tone, amount);
            hazed_ = true;
        }
        else if (hazed_)
        {
            detail::SkyAccess::haze(sky, Color(), 0);
            detail::CloudAccess::haze(clouds, Color(), 0);
            hazed_ = false;
        }

        const float rainSight = 1.0f - 0.5f * rainShown_, snowSight = 1.0f - 0.6f * snowShown_;
        visibility_ = fogAuto_ ? rainSight * snowSight : 1.0f;
    }

    void Weather::placeRain(float dt) noexcept
    {
        if (!rainBlock_)
        {
            rainBlock_ = new (std::nothrow) Rain;
            if (!rainBlock_)
            {
                streakCount_ = 0;
                splashCount_ = 0;
                return;
            }
            for (int i = 0; i < kMaxStreaks; ++i)
            {
                Streak &s = rainBlock_->streak[i];
                s.pos = static_cast<int16_t>(((seedOf(static_cast<uint32_t>(i)) & 0xFFFFu) * kStreakCycle) >> 16);
                s.x = columnOf(static_cast<uint32_t>(i), 0);
                s.turn = 0;
                s.layer = static_cast<uint8_t>(rainLayerOf(i));
            }
        }
        Rain &rain = *rainBlock_;

        streakCount_ = static_cast<int>(rainShown_ * static_cast<float>(kMaxStreaks) + 0.5f);
        slope_ = static_cast<int>(lroundf(wind_ * 0.35f * 256.0f));
        rainTone_ = toneOf(color_);
        splashTone_ = toneOf(color_.blend(WHITE, 170));

        int step[3];
        for (int l = 0; l < 3; ++l)
        {
            rainAcc_[l] += kRain[l].speed * dt;
            step[l] = static_cast<int>(rainAcc_[l]);
            rainAcc_[l] -= static_cast<float>(step[l]);

            const int alpha = static_cast<int>(static_cast<float>(kRain[l].alpha) * (0.6f + 0.4f * rainShown_));
            length_[l] = kRain[l].length;
            first_[l] = kRain[l].length;
            for (int k = 0; k < kRain[l].length; ++k)
            {
                const uint32_t a = static_cast<uint32_t>(alpha * (k + 1)) / static_cast<uint32_t>(kRain[l].length);
                rain.alpha[l][k] = static_cast<uint16_t>(a);
                if (a != 0 && first_[l] == kRain[l].length)
                    first_[l] = k;
            }
        }

        std::memset(rain.bins.count, 0, sizeof(rain.bins.count));
        for (int i = 0; i < streakCount_; ++i)
        {
            Streak &s = rain.streak[i];
            int pos = s.pos + step[s.layer];
            if (pos >= kStreakCycle)
            {
                pos -= kStreakCycle;
                s.x = columnOf(static_cast<uint32_t>(i), ++s.turn);
            }
            s.pos = static_cast<int16_t>(pos);
            const int head = pos - kRain[s.layer].length;
            bin(rain.bins, i, head + first_[s.layer], head + kRain[s.layer].length);
        }
    }

    void Weather::placeSplashes(float dt) noexcept
    {
        splashCount_ = splashes_ && rainBlock_ ? static_cast<int>(rainShown_ * static_cast<float>(kMaxSplashes) + 0.5f) : 0;
        if (splashCount_ == 0)
            return;

        splashClock_ += dt;
        if (splashClock_ >= 1024.0f)
            splashClock_ -= 1024.0f;
        for (int i = 0; i < splashCount_; ++i)
        {
            const uint32_t slot = seedOf(static_cast<uint32_t>(i) + 4096u);
            const float turns = splashClock_ * kSplashRate + static_cast<float>(slot & 0xFFFFu) * (1.0f / 65536.0f);
            const uint32_t turn = static_cast<uint32_t>(turns);
            const uint32_t h = seedOf(slot ^ (turn * 0x9E3779B1u));
            Splash &s = rainBlock_->splash[i];
            s.age = static_cast<uint8_t>((turns - static_cast<float>(turn)) * 255.0f);
            constexpr int kFirstBand = SCREEN_BAND_COUNT / 4;
            constexpr int kRowLo = kRows > 16 ? 8 : 2;
            constexpr int kRowSpan = kRows > 16 ? (kRows - 6 < 32 ? kRows - 6 : 32) - kRowLo : kRows - 4 - kRowLo;
            s.band = static_cast<uint8_t>(kFirstBand + (((h >> 24) * (SCREEN_BAND_COUNT - kFirstBand)) >> 8));
            s.x = static_cast<int16_t>(((h & 0xFFFFu) * kWidth) >> 16);
            s.y = static_cast<int16_t>(s.band * kRows + kRowLo + ((((h >> 16) & 0xFFu) * kRowSpan) >> 8));
        }
    }

    void Weather::placeSnow(float dt) noexcept
    {
        if (!snowBlock_)
        {
            snowBlock_ = new (std::nothrow) Snow;
            if (!snowBlock_)
            {
                flakeCount_ = 0;
                return;
            }
            for (int i = 0; i < kMaxFlakes; ++i)
            {
                const uint32_t seed = seedOf(static_cast<uint32_t>(i) + 8192u);
                Flake &f = snowBlock_->flake[i];
                f.pos = static_cast<int16_t>(((seed & 0xFFFFu) * kFlakeCycle) >> 16);
                f.home = static_cast<uint16_t>(((seed >> 16) * kWidth) >> 16);
                f.phase = static_cast<uint8_t>(seed >> 26);
                f.layer = static_cast<uint8_t>(snowLayerOf(i));
            }
        }
        Snow &snow = *snowBlock_;

        flakeCount_ = static_cast<int>(snowShown_ * static_cast<float>(kMaxFlakes) + 0.5f);
        wobble_ += dt * 0.35f;
        wobble_ -= floorf(wobble_);
        const uint32_t sway = static_cast<uint32_t>(wobble_ * 64.0f);

        int step[3], drift[3];
        for (int l = 0; l < 3; ++l)
        {
            flakeAcc_[l] += kSnow[l].speed * dt;
            step[l] = static_cast<int>(flakeAcc_[l]);
            flakeAcc_[l] -= static_cast<float>(step[l]);
            flakeDrift_[l] += wind_ * kSnow[l].drift * dt;
            flakeDrift_[l] -= static_cast<float>(kWidth) * floorf(flakeDrift_[l] / static_cast<float>(kWidth));
            drift[l] = static_cast<int>(flakeDrift_[l]);

            const uint32_t a = static_cast<uint32_t>(static_cast<float>(kSnow[l].alpha * 8) * (0.5f + 0.5f * snowShown_));
            snowAlpha_[l][0] = static_cast<uint16_t>(a);
            snowAlpha_[l][1] = static_cast<uint16_t>((a * 5) >> 3);
        }

        std::memset(snow.bins.count, 0, sizeof(snow.bins.count));
        for (int i = 0; i < flakeCount_; ++i)
        {
            Flake &f = snow.flake[i];
            const int l = f.layer;
            int pos = f.pos + step[l];
            if (pos >= kFlakeCycle)
                pos -= kFlakeCycle;
            f.pos = static_cast<int16_t>(pos);

            int x = f.home + ((kSway[(sway * kSnow[l].swayTurns + f.phase) & 63u] * kSnow[l].sway) >> 7) + drift[l];
            x = x < 0 ? x + kWidth : (x >= kWidth ? x - kWidth : x);
            x = x >= kWidth ? x - kWidth : x;
            x = x > kWidth - 3 ? kWidth - 3 : x;
            snow.xs[i] = static_cast<uint16_t>(x);
            bin(snow.bins, i, pos - 16, pos - 16 + l + 1);
        }
    }

    __attribute__((optimize("O2", "no-unroll-loops"))) PIP3D_IRAM_LIT void detail::weatherRows(const Weather &w, uint16_t *band, int bandTop, const uint16_t *z, int part) noexcept
    {
        const int bandIndex = bandTop / kRows;

        if (w.rainBlock_)
        {
            const Weather::Rain &rain = *w.rainBlock_;
            const int slope = w.slope_;
            const uint16_t *list = rain.bins.item[bandIndex];
            for (int n = rain.bins.count[bandIndex]; n > 0; --n)
            {
                const Weather::Streak &s = rain.streak[*list++];
                const int layer = s.layer;
                const int head = s.pos - w.length_[layer];
                const int top = head + w.first_[layer] - bandTop;
                const int lo = top > 0 ? top : 0;
                const int bottom = s.pos - bandTop;
                const int hi = bottom < kRows ? bottom : kRows;
                const uint16_t *alpha = rain.alpha[layer];
                const detail::Tone &tone = w.rainTone_;

                int chunk = lo / detail::kPostChunkRows;
                chunk += (chunk & 1) != part;
                for (; chunk * detail::kPostChunkRows < hi; chunk += 2)
                {
                    const int from = chunk * detail::kPostChunkRows > lo ? chunk * detail::kPostChunkRows : lo;
                    const int end = chunk * detail::kPostChunkRows + detail::kPostChunkRows;
                    const int to = end < hi ? end : hi;
                    int k = from + bandTop - head;
                    int fixedX = (static_cast<int>(s.x) << 8) + slope * k;
                    uint16_t *row = band + from * kWidth;
                    if (layer == 2)
                        for (int ly = from; ly < to; ++ly, ++k, row += kWidth, fixedX += slope)
                        {
                            const int x = fixedX >> 8;
                            blendTo(row + x, tone, alpha[k], bandTop + ly, x);
                            blendTo(row + x + 1, tone, alpha[k], bandTop + ly, x + 1);
                        }
                    else
                        for (int ly = from; ly < to; ++ly, ++k, row += kWidth, fixedX += slope)
                        {
                            const int x = fixedX >> 8;
                            blendTo(row + x, tone, alpha[k], bandTop + ly, x);
                        }
                }
            }

            for (int i = 0; i < w.splashCount_; ++i)
            {
                const Weather::Splash &s = rain.splash[i];
                if (s.band != bandIndex)
                    continue;

                const int ly = s.y - bandTop;
                const uint32_t depth = zCellUnits(z[ly * kWidth + s.x]);
                const uint32_t lower = zCellUnits(z[(ly + 4 < kRows ? ly + 4 : kRows - 1) * kWidth + s.x]);
                if (depth == 0 || lower <= depth + (depth >> 7))
                    continue;
                int reach = static_cast<int>((depth * w.splashK_) >> 16);
                reach = reach > 14 ? 14 : reach;

                const int age = s.age;
                const int radius = (reach * (48 + ((age * 207) >> 8))) >> 8;
                const uint32_t a = static_cast<uint32_t>((255 - age) * 208) >> 8;
                if (radius < 1 || a == 0)
                    continue;

                const int squash = (radius * 3) >> 3;
                for (int k = 0; k < 12; ++k)
                {
                    const int px = s.x + ((kRingCos[k] * radius) >> 7);
                    const int py = ly + ((kRingSin[k] * squash) >> 7);
                    if (static_cast<unsigned>(px) < static_cast<unsigned>(kWidth) && static_cast<unsigned>(py) < static_cast<unsigned>(kRows) && detail::ownsRow(py, part))
                        blendTo(band + py * kWidth + px, w.splashTone_, a, bandTop + py, px);
                }
                if (age < 110)
                {
                    const int lift = ((age * (110 - age)) * squash) >> 11;
                    const int rise[3] = {lift, (lift * 2) / 3, (lift * 2) / 3};
                    const int side[3] = {0, -(radius >> 1), radius >> 1};
                    for (int k = 0; k < 3; ++k)
                    {
                        const int px = s.x + side[k];
                        if (static_cast<unsigned>(px) < static_cast<unsigned>(kWidth) && static_cast<unsigned>(ly - rise[k]) < static_cast<unsigned>(kRows) && detail::ownsRow(ly - rise[k], part))
                            blendTo(band + (ly - rise[k]) * kWidth + px, w.splashTone_, a, bandTop + ly - rise[k], px);
                    }
                }
            }
        }

        if (w.snowBlock_)
        {
            const Weather::Snow &snow = *w.snowBlock_;
            const uint16_t *list = snow.bins.item[bandIndex];
            for (int n = snow.bins.count[bandIndex]; n > 0; --n)
            {
                const int i = *list++;
                const Weather::Flake &f = snow.flake[i];
                const int layer = f.layer;
                const int ly = f.pos - 16 - bandTop;
                uint16_t *p = band + snow.xs[i];

                const uint32_t a = w.snowAlpha_[layer][0];
                const int fx = snow.xs[i];
                const int fy = bandTop;
                const auto row = [&](int r) { return r >= 0 && r < kRows && detail::ownsRow(r, part); };
                if (layer == 0)
                {
                    if (row(ly))
                        blendTo(p + ly * kWidth, kWhite, a, fy + ly, fx);
                }
                else if (layer == 1)
                {
                    for (int r = ly; r < ly + 2; ++r)
                        if (row(r))
                        {
                            blendTo(p + r * kWidth, kWhite, a, fy + r, fx);
                            blendTo(p + r * kWidth + 1, kWhite, a, fy + r, fx + 1);
                        }
                }
                else
                {
                    const uint32_t arm = w.snowAlpha_[2][1];
                    if (row(ly))
                        blendTo(p + ly * kWidth + 1, kWhite, arm, fy + ly, fx + 1);
                    if (row(ly + 1))
                    {
                        blendTo(p + (ly + 1) * kWidth, kWhite, arm, fy + ly + 1, fx);
                        blendTo(p + (ly + 1) * kWidth + 1, kWhite, a, fy + ly + 1, fx + 1);
                        blendTo(p + (ly + 1) * kWidth + 2, kWhite, arm, fy + ly + 1, fx + 2);
                    }
                    if (row(ly + 2))
                        blendTo(p + (ly + 2) * kWidth + 1, kWhite, arm, fy + ly + 2, fx + 1);
                }
            }
        }
    }
}
