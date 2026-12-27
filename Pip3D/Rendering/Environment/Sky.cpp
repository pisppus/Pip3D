#include <cmath>
#include <cstring>

#include "Rendering/Environment/Sky.hpp"

#include "Core/Display.hpp"
#include "Math/Dither.hpp"
#include "Rendering/Renderer.hpp"
#include "Rendering/Rasterizer/Disc.hpp"
#include "Math/Color.hpp"
#include "Rendering/Simd/Common/Pixels.hpp"
#include "Core/Jobs.hpp"
#include "Resources/Psram.hpp"

namespace pip3D
{
    namespace
    {
        struct CloudJob
        {
            const CloudLayer *layer;
            uint16_t *buf;
            const Vector3 *pos, *fwd, *right, *up;
            float vfov, hfov;
        };

        void cloudPart(void *user, int part)
        {
            const CloudJob &j = *static_cast<const CloudJob *>(user);
            detail::CloudAccess::draw<SURFACE_WIDTH, SCREEN_BAND_HEIGHT>(*j.layer, j.buf, g_bandOffsetY, *j.pos, *j.fwd, *j.right, *j.up,
                                                                         j.vfov, j.hfov, static_cast<unsigned>(part), 2u);
        }

        struct Preset
        {
            Color top;
            Color horizon;
            Color ground;
            uint16_t tempK;
        };

        constexpr Preset kPresets[] = {
            {rgb(60, 140, 255), rgb(210, 230, 255), rgb(110, 120, 140), 5500},
            {rgb(250, 130, 90), rgb(255, 210, 140), rgb(80, 55, 100), 2500},
            {rgb(15, 40, 100), rgb(40, 90, 160), rgb(10, 25, 60), 8000},
            {rgb(120, 155, 230), rgb(255, 195, 170), rgb(90, 95, 120), 4000},
            {rgb(140, 160, 175), rgb(195, 205, 215), rgb(95, 106, 106), 6500},
            {rgb(180, 220, 255), rgb(255, 255, 240), rgb(130, 140, 120), 6800},
            {rgb(50, 55, 65), rgb(80, 85, 95), rgb(30, 30, 35), 7200},
            {rgb(200, 130, 60), rgb(220, 170, 90), rgb(140, 90, 40), 3800},
            {rgb(5, 0, 20), rgb(20, 10, 50), rgb(0, 0, 10), 9500},
            {rgb(10, 40, 15), rgb(40, 90, 30), rgb(5, 20, 8), 5000},
        };
        constexpr size_t kPresetCount = sizeof(kPresets) / sizeof(kPresets[0]);
        static_assert(kPresetCount == static_cast<size_t>(CUSTOM),
                      "every SkyType except CUSTOM needs a preset row");
        constexpr uint16_t kCustomTempK = 5500;

        constexpr int kHeight = SURFACE_HEIGHT;
        constexpr int kSteps = 256;

        constexpr uint32_t smoothstep8(uint32_t t)
        {
            return (t * t * (768u - 2u * t)) >> 16;
        }

        struct Ramp
        {
            uint16_t entry[kHeight];
        };

        constexpr Ramp makeRamp()
        {
            constexpr uint32_t kRefHeight = 240;
            constexpr uint32_t kHorizonStep = 166;

            Ramp ramp{};
            for (int y = 0; y < kHeight; ++y)
            {
                const uint32_t step = (static_cast<uint32_t>(y) * kRefHeight / SCREEN_HEIGHT * 205u) >> 8;
                if (step < kHorizonStep)
                {
                    ramp.entry[y] = static_cast<uint16_t>(smoothstep8((step * 395u) >> 8));
                }
                else
                {
                    const uint32_t w = smoothstep8(((step - kHorizonStep) * 395u) >> 8);
                    ramp.entry[y] = static_cast<uint16_t>(kSteps + w);
                }
            }
            return ramp;
        }

        constexpr Ramp kRamp = makeRamp();

        struct Mix
        {
            uint32_t r, g, b;
        };

        PIP3D_FORCE_INLINE Mix mixOf(const Sky &sky, uint32_t e) noexcept
        {
            const bool lower = e >= static_cast<uint32_t>(kSteps);
            const uint32_t w = lower ? e - kSteps : e;
            const uint32_t iw = kSteps - w;
            const detail::Rgb8x from = detail::SkyAccess::ext(sky, lower ? 1 : 0);
            const detail::Rgb8x to = detail::SkyAccess::ext(sky, lower ? 2 : 1);
            return {from.r * iw + to.r * w, from.g * iw + to.g * w, from.b * iw + to.b * w};
        }

        PIP3D_FORCE_INLINE uint32_t ditherPixel(const Mix &m, uint32_t t) noexcept
        {
            return (((m.r + t) >> 11) << 11) | (((m.g + t) >> 11) << 5) | ((m.b + t) >> 11);
        }

        PIP3D_FORCE_INLINE uint16_t roundPixel(const Mix &m) noexcept
        {
            return static_cast<uint16_t>(ditherPixel(m, 1024u));
        }

        PIP3D_FORCE_INLINE void fillRow(uint16_t *__restrict__ dst, uint32_t a, uint32_t b) noexcept
        {
#if PIP3D_SIMD
            Simd::fillPairs(dst, SURFACE_WIDTH >> 3, a, b);
#else
            for (uint32_t i = 0; i < SURFACE_WIDTH; i += 4)
            {
                dst[i] = static_cast<uint16_t>(a);
                dst[i + 1] = static_cast<uint16_t>(a >> 16);
                dst[i + 2] = static_cast<uint16_t>(b);
                dst[i + 3] = static_cast<uint16_t>(b >> 16);
            }
#endif
        }

        constexpr uint8_t kSunCore[Rasterizer::detail::kRadialSize] = {
            255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
            255, 254, 253, 252, 249, 247, 244, 242, 238, 235, 232, 228,
            224, 220, 216, 212, 208, 204, 200, 196, 191, 187, 183, 179,
            174, 170, 166, 162, 158, 153, 149, 145, 141, 137, 133, 130,
            126, 122, 118, 115, 111, 107, 104, 100, 97, 94, 90, 87,
            84, 81, 78, 75, 72, 69, 67, 64, 61, 59, 56, 54,
            51, 49, 47, 45, 42, 40, 38, 36, 35, 33, 31, 29,
            28, 26, 24, 23, 22, 20, 19, 18, 16, 15, 14, 13,
            12, 11, 10, 9, 9, 8, 7, 6, 6, 5, 5, 4,
            4, 3, 3, 2, 2, 2, 1, 1, 1, 1, 1, 0,
            0, 0, 0, 0, 0, 0, 0, 0, 0};

        constexpr uint8_t kSunGlow[Rasterizer::detail::kRadialSize] = {
            255, 219, 193, 172, 155, 140, 128, 116, 107, 98, 90, 83,
            77, 71, 66, 61, 56, 52, 48, 45, 42, 39, 36, 34,
            31, 29, 27, 25, 24, 22, 21, 19, 18, 17, 16, 15,
            14, 13, 12, 11, 11, 10, 9, 9, 8, 8, 7, 7,
            7, 6, 6, 5, 5, 5, 5, 4, 4, 4, 4, 3,
            3, 3, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2,
            2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
            1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0,
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            0, 0, 0, 0, 0, 0, 0, 0, 0};
    }

    void Sky::setPreset(SkyType preset) noexcept
    {
        type_ = preset;
        const size_t i = static_cast<size_t>(preset);
        if (i >= kPresetCount)
            return;
        top_ = kPresets[i].top;
        horizon_ = kPresets[i].horizon;
        ground_ = kPresets[i].ground;
    }

    void Sky::setColors(Color top, Color horizon, Color ground) noexcept
    {
        type_ = CUSTOM;
        top_ = top;
        horizon_ = horizon;
        ground_ = ground;
    }

    void Sky::setHaze(Color tone, uint32_t amount) noexcept
    {
        haze_ = amount > 256u ? 256u : static_cast<uint16_t>(amount);
        if (!haze_)
            return;
        const detail::Rgb8x t = detail::Rgb8x::of(tone);
        const Color base[3] = {top_, horizon_, ground_};
        for (int i = 0; i < 3; ++i)
        {
            extSeen_[i] = detail::hazeOf(detail::Rgb8x::of(base[i]), t, haze_);
            seen_[i] = extSeen_[i].color();
        }
    }

    detail::Rgb8x Sky::ext(int i) const noexcept
    {
        if (haze_)
            return extSeen_[i];
        return detail::Rgb8x::of(shown(i));
    }

    float Sky::getLightTemp() const noexcept
    {
        const size_t i = static_cast<size_t>(type_);
        return static_cast<float>(i < kPresetCount ? kPresets[i].tempK : kCustomTempK);
    }

    Color Sky::colorAt(int y) const noexcept
    {
        if (!enabled_)
            return BLACK;
        if (y <= 0)
            return shown(0);
        if (y >= kHeight)
            return shown(2);

        return Color(roundPixel(mixOf(*this, kRamp.entry[y])));
    }

    void Sky::fillBand(uint16_t *dst, int bandTop, int shiftRows, int rows) const noexcept
    {
        uint32_t lastEntry = 0xFFFFFFFFu;
        Mix mix{};
        for (int y = 0; y < rows; ++y, dst += SURFACE_WIDTH)
        {
            const int screenY = bandTop + y;
            int row = screenY - shiftRows;
            row = row < 0 ? 0 : row;
            row = row > kHeight - 1 ? kHeight - 1 : row;

            const uint32_t e = kRamp.entry[row];
            if (e != lastEntry)
            {
                mix = mixOf(*this, e);
                lastEntry = e;
            }

            const uint16_t *bayer = ditherRow10(screenY);
            const uint32_t p0 = ditherPixel(mix, bayer[0] << 1);
            const uint32_t p1 = ditherPixel(mix, bayer[1] << 1);
            const uint32_t p2 = ditherPixel(mix, bayer[2] << 1);
            const uint32_t p3 = ditherPixel(mix, bayer[3] << 1);
            fillRow(dst, p0 | (p1 << 16), p2 | (p3 << 16));
        }
    }

    float Renderer::skyShiftRows()
    {
        if (!skyShiftValid_)
        {
            const Camera &cam = camera_;
            const float vfov = cam.fovY * kDegToRad;
            skyShiftRows_ = vfov > 1e-4f
                                ? asinf(clamp(cam.forward().y, -1.0f, 1.0f)) / vfov *
                                      static_cast<float>(SCREEN_HEIGHT)
                                : 0.0f;
            skyShiftValid_ = true;
        }
        return skyShiftRows_;
    }

    void Renderer::fillBackground(float pitchShiftRows)
    {
        if (!sky_.enabled_)
        {
            frameBuffer_.clear();
            return;
        }
        const int shift = static_cast<int>(pitchShiftRows + (pitchShiftRows >= 0.0f ? 0.5f : -0.5f));
        sky_.fillBand(frameBuffer_.getBuffer(), g_bandOffsetY, shift);
    }

    void Renderer::drawSky()
    {
        backgroundPending_ = false;
        skyDeferred_ = false;
        skyCounted_ = false;

        if (water_.submerged())
        {
            const Sky surface = sky_;
            sky_.enabled_ = true;
            sky_.setColors(water_.fog_, water_.fog_, water_.fog_);
            sky_.setHaze(BLACK, 0);
            fillBackground(skyShiftRows());
            sky_ = surface;
            skyCounted_ = true;
            return;
        }
        if (!sky_.enabled_)
        {
            fillBackground(0.0f);
            skyCounted_ = true;
            return;
        }

        const int band = g_bandOffsetY / SCREEN_BAND_HEIGHT;
        if (skyRows_[band] * 4 <= SCREEN_BAND_HEIGHT)
        {
            skyDeferred_ = true;
            return;
        }
        drawSkyLayers(frameBuffer_.getBuffer(), 0, SCREEN_BAND_HEIGHT);
    }

    void Renderer::drawSkyLayers(uint16_t *buf, int rowTop, int rows)
    {
        const Camera &cam = camera_;
        const Vector3 &fwd = cam.forward();
        const int screenTop = g_bandOffsetY + rowTop;
        const float shiftRows = skyShiftRows();
        const int shift = static_cast<int>(shiftRows + (shiftRows >= 0.0f ? 0.5f : -0.5f));
        sky_.fillBand(buf + rowTop * SURFACE_WIDTH, screenTop, shift, rows);

        if (sunEnabled_ && sunIntensity_ > 0.01f)
        {
            const uint8_t alpha = static_cast<uint8_t>(clamp(0.9f * sunIntensity_, 0.0f, 0.9f) * 255.0f + 0.5f);
            const Vector3 sunPos = sunWorldPosition();
            if (alpha != 0 && (sunPos - cam.eye).dot(fwd) > 0.0f)
            {
                const Vector3 sunScreen = project(sunPos);
                if (sunScreen.z > 0.0f && sunScreen.z < kZUnits)
                {
                    const auto round = [](float v) { return static_cast<int>(v + (v >= 0.0f ? 0.5f : -0.5f)); };
                    const int disc = round(sunDiskScreenRadius() * detail::kSunDiscScale);
                    const uint32_t c = sunColor_.rgb565;
                    const Color warm = rgb(static_cast<uint8_t>(((c >> 11) & 31u) << 3),
                                           static_cast<uint8_t>((((c >> 5) & 63u) << 2) * 0.86f),
                                           static_cast<uint8_t>(((c & 31u) << 3) * 0.62f));
                    uint16_t *const row = buf + rowTop * SURFACE_WIDTH;
                    Rasterizer::detail::blitRadialDepth(row, zBuffer_.data() + rowTop * SURFACE_WIDTH, 0, 0, SURFACE_WIDTH, round(sunScreen.x),
                                                        round(sunScreen.y), disc * 4, kSunGlow, warm, static_cast<uint8_t>(alpha * 0.7f), true,
                                                        screenTop, screenTop + rows);
                    Rasterizer::detail::blitRadial(row, round(sunScreen.x), round(sunScreen.y), disc + disc / 5, kSunCore, sunColor_, alpha,
                                                   screenTop, screenTop + rows);
                }
            }
        }

        if (clouds_.isEnabled())
        {
            const Vector3 right = cam.right(), up = cam.up;
            const float vfov = cam.fovY * kDegToRad, hfov = this->hfov();
            if (sky_.isEnabled())
                detail::CloudAccess::sky(clouds_, sky_.getTop());
            detail::CloudAccess::prepare(clouds_, vfov, hfov);
            if (detail::CloudAccess::coversBand<SCREEN_BAND_HEIGHT>(clouds_, g_bandOffsetY, fwd, right, up))
            {
                if (rows == SCREEN_BAND_HEIGHT)
                {
                    CloudJob job{&clouds_, buf, &cam.eye, &fwd, &right, &up, vfov, hfov};
                    detail::JobSystem::runTwo(&cloudPart, &job);
                }
                else
                {
                    for (int y = rowTop; y < rowTop + rows; ++y)
                        detail::CloudAccess::draw<SURFACE_WIDTH, SCREEN_BAND_HEIGHT>(clouds_, buf, g_bandOffsetY, cam.eye, fwd, right, up, vfov,
                                                                                     hfov, static_cast<unsigned>(y), SCREEN_BAND_HEIGHT);
                }
            }
        }
    }

    namespace
    {
        PIP3D_FORCE_INLINE bool rowShowsSky(const uint16_t *z) noexcept
        {
#if PIP3D_SIMD
            return Simd::zClear(z, SURFACE_WIDTH / 8) != 0;
#else
            for (int x = 0; x < SURFACE_WIDTH; ++x)
                if (z[x] == kZClearDepth)
                    return true;
            return false;
#endif
        }
    }

    void Renderer::finishSky()
    {
        if (!skyDeferred_)
            return;
        skyDeferred_ = false;
        skyCounted_ = true;
        uint16_t *const fb = frameBuffer_.getBuffer();
        const uint16_t *const z = zBuffer_.data();
        uint16_t keep[SURFACE_WIDTH];
        int shown = 0;
        for (int y = 0; y < SCREEN_BAND_HEIGHT; ++y)
        {
            const uint16_t *zr = z + y * ZBuffer::kStride;
            if (!rowShowsSky(zr))
                continue;
            ++shown;
            uint16_t *row = fb + y * SURFACE_WIDTH;
            std::memcpy(keep, row, sizeof(keep));
            drawSkyLayers(fb, y, 1);
            for (int x = 0; x < SURFACE_WIDTH; ++x)
                if (zr[x] != kZClearDepth)
                    row[x] = keep[x];
        }
        skyRows_[g_bandOffsetY / SCREEN_BAND_HEIGHT] = static_cast<uint8_t>(shown);
    }

    void Renderer::countSkyRows()
    {
        if (skyCounted_)
            return;
        skyCounted_ = true;
        const uint16_t *const z = zBuffer_.data();
        int shown = 0;
        for (int y = 0; y < SCREEN_BAND_HEIGHT; ++y)
            shown += rowShowsSky(z + y * ZBuffer::kStride) ? 1 : 0;
        skyRows_[g_bandOffsetY / SCREEN_BAND_HEIGHT] = static_cast<uint8_t>(shown);
    }

    Vector3 Renderer::sunWorldPosition() const
    {
        const Camera &cam = camera_;
        return cam.eye + sunDir_ * (cam.zFar * 0.85f);
    }

    float Renderer::sunDiskScreenRadius() const
    {
        const int16_t minDim = viewport_.width < viewport_.height ? viewport_.width : viewport_.height;
        return minDim * 0.065f * (0.85f + clamp(sunIntensity_, 0.0f, 1.0f) * 0.35f);
    }

    float Renderer::hfov()
    {
        if (!hfovValid_)
        {
            const float aspect = static_cast<float>(viewport_.width) / static_cast<float>(viewport_.height);
            hfov_ = 2.0f * atanf(tanf(camera_.fovY * 0.5f * kDegToRad) * aspect);
            hfovValid_ = true;
        }
        return hfov_;
    }

    void Renderer::setSky(SkyType type)
    {
        sky_.setPreset(type);
        setLightTemperature(sky_.getLightTemp());
    }

    void Renderer::setSun(const Vector3 &toSun, Color color, float intensity)
    {
        sunDir_ = toSun;
        sunDir_.normalize();
        sunColor_ = color;
        sunIntensity_ = intensity;
    }

    void Renderer::setEnvMap(const CubeMap *map)
    {
        envMap_ = psramCopy(map);
        skyEnvOn_ = false;
    }

    bool Renderer::reflectSky(bool on, uint8_t shift)
    {
        if (!on)
        {
            if (skyEnvOn_ && envMap_ == &skyEnv_.map())
                envMap_ = nullptr;
            skyEnvOn_ = false;
            skyEnv_.release();
            return true;
        }

        const uint8_t want = shift ? shift : (memHasExternal() ? 6 : 5);
        bool made = false;
        for (uint8_t s = want; s >= 4 && !made; --s)
            made = skyEnv_.create(s);
        if (!made)
            return false;
        envMap_ = &skyEnv_.map();
        skyEnvOn_ = true;
        skyEnvKey_ = 0;
        do
            updateSkyEnv();
        while (skyEnvLeft_);
        return true;
    }

    void Renderer::updateSkyEnv()
    {
        const Sky &sky = sky_;
        const float power = sunEnabled_ ? sunIntensity_ : 0.0f;
        uint32_t key = 0x811C9DC5u;
        const auto mixIn = [&key](uint32_t v) { key = (key ^ v) * 0x01000193u; };
        mixIn(sky.shown(0).rgb565);
        mixIn(sky.shown(1).rgb565);
        mixIn(sky.shown(2).rgb565);
        mixIn(sunColor_.rgb565);
        mixIn(static_cast<uint32_t>(static_cast<int32_t>(sunDir_.x * 256.0f)));
        mixIn(static_cast<uint32_t>(static_cast<int32_t>(sunDir_.y * 256.0f)));
        mixIn(static_cast<uint32_t>(static_cast<int32_t>(sunDir_.z * 256.0f)));
        mixIn(static_cast<uint32_t>(power * 64.0f));
        if (key != skyEnvKey_)
        {
            skyEnvKey_ = key;
            skyEnvLeft_ = 6;
        }
        if (skyEnvLeft_)
        {
            skyEnv_.drawSky(sky, sunDir_, sunColor_, power, 6 - skyEnvLeft_, 1);
            --skyEnvLeft_;
        }
    }
}
