#include "Rendering/Environment/TimeOfDay.hpp"

#include "Core/Platform.hpp"
#include "Math/FastMath.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    namespace
    {
        struct Key
        {
            float hour;
            Color top;
            Color horizon;
            Color ground;
            Color sun;
            Color cloud;
            float sunLight;
            float cloudAlpha;
            float ambient;
            float exposure;
        };

        constexpr Key kKeys[] = {
            {0.0f, rgb(8, 12, 28), rgb(20, 30, 55), rgb(4, 6, 14),
             rgb(120, 140, 190), rgb(55, 60, 85), 0.10f, 0.45f, 0.28f, 0.58f},
            {5.0f, rgb(18, 22, 48), rgb(55, 40, 70), rgb(6, 6, 14),
             rgb(255, 110, 60), rgb(120, 90, 110), 0.25f, 0.55f, 0.42f, 0.68f},
            {6.5f, rgb(60, 80, 130), rgb(255, 150, 90), rgb(50, 40, 45),
             rgb(255, 170, 110), rgb(255, 210, 180), 0.60f, 0.75f, 0.70f, 0.84f},
            {8.0f, rgb(70, 130, 220), rgb(180, 205, 235), rgb(95, 90, 80),
             rgb(255, 240, 220), rgb(250, 250, 252), 0.92f, 0.95f, 0.93f, 0.97f},
            {12.0f, rgb(70, 135, 225), rgb(190, 210, 240), rgb(100, 95, 85),
             rgb(255, 250, 240), rgb(250, 250, 252), 1.00f, 1.00f, 1.00f, 1.00f},
            {17.0f, rgb(80, 120, 200), rgb(200, 200, 215), rgb(95, 85, 75),
             rgb(255, 235, 200), rgb(252, 245, 235), 0.95f, 0.95f, 0.95f, 0.98f},
            {19.0f, rgb(90, 70, 130), rgb(255, 130, 60), rgb(55, 35, 40),
             rgb(255, 150, 80), rgb(255, 190, 140), 0.55f, 0.70f, 0.68f, 0.82f},
            {21.0f, rgb(12, 16, 38), rgb(30, 35, 65), rgb(5, 6, 15),
             rgb(130, 145, 195), rgb(60, 65, 90), 0.14f, 0.50f, 0.36f, 0.66f},
            {24.0f, rgb(8, 12, 28), rgb(20, 30, 55), rgb(4, 6, 14),
             rgb(120, 140, 190), rgb(55, 60, 85), 0.10f, 0.45f, 0.28f, 0.58f},
        };
        constexpr int kKeyCount = sizeof(kKeys) / sizeof(kKeys[0]) - 1;

        constexpr uint32_t kLightStepPhase = static_cast<uint32_t>(4294967296.0 / 300.0);
        constexpr float kLevels = 256.0f;

        float daylight(float hour)
        {
            float u;
            if (hour < 5.0f || hour >= 21.0f)
                return 0.0f;
            if (hour < 7.0f)
                u = (hour - 5.0f) * 0.5f;
            else if (hour < 19.0f)
                return 1.0f;
            else
                u = (21.0f - hour) * 0.5f;
            return u * u * (3.0f - 2.0f * u);
        }

        Color lerp(Color a, Color b, uint32_t k)
        {
            const uint32_t ik = 256u - k;
            const uint32_t r = (a.r5() * ik + b.r5() * k + 128u) >> 8;
            const uint32_t g = (a.g6() * ik + b.g6() * k + 128u) >> 8;
            const uint32_t bl = (a.b5() * ik + b.b5() * k + 128u) >> 8;
            return Color(detail::pack565(r, g, bl));
        }

        int level(float v)
        {
            return static_cast<int>(v * kLevels + 0.5f);
        }
    }

    void TimeOfDay::begin(Renderer &r, float hour, float dayLengthSeconds)
    {
        renderer_ = &r;
        setDayLength(dayLengthSeconds);
        setTime(hour);
    }

    void TimeOfDay::setTime(float hours)
    {
        float h = fastFmod(hours, 24.0f);
        if (h < 0.0f)
            h += 24.0f;
        phase_ = static_cast<uint32_t>(static_cast<uint64_t>(h * kPhasePerHour));
        apply(true);
    }

    float TimeOfDay::getDaylight() const { return daylight(getTime()); }

    void TimeOfDay::update(float dt)
    {
        if (!renderer_)
            return;
        if (rate_ > 0.0f && dt > 0.0f)
            phase_ += static_cast<uint32_t>(static_cast<uint64_t>(dt * rate_));
        apply(false);
    }

    void TimeOfDay::apply(bool force)
    {
        if (!renderer_)
            return;

        const float hour = getTime();
        int i = 0;
        while (i < kKeyCount - 1 && hour >= kKeys[i + 1].hour)
            ++i;
        const Key &a = kKeys[i];
        const Key &b = kKeys[i + 1];

        const float local = (hour - a.hour) / (b.hour - a.hour);
        const float k = local * local * (3.0f - 2.0f * local);
        const uint32_t k8 = static_cast<uint32_t>(k * 256.0f + 0.5f);
        const auto mix = [k](float x, float y) { return x + (y - x) * k; };

        Renderer &r = *renderer_;
        r.sky().setColors(lerp(a.top, b.top, k8), lerp(a.horizon, b.horizon, k8), lerp(a.ground, b.ground, k8));
        r.clouds().setColor(lerp(a.cloud, b.cloud, k8));
        r.clouds().setAlpha(level(mix(a.cloudAlpha, b.cloudAlpha)) * (1.0f / kLevels));

        float sa, ca;
        fastSinCos(static_cast<float>(phase_) * (kTwoPi / 4294967296.0f), sa, ca);
        Vector3 lightDir(ca * 0.6f, ca, sa * 0.6f);
        lightDir.normalize();
        const Color sunColor = lerp(a.sun, b.sun, k8);
        r.setSun(-lightDir, sunColor, daylight(hour));

        const float light = 0.05f + 0.95f * mix(a.sunLight, b.sunLight);
        const int lightLevel = level(light);
        const int ambientLevel = level(mix(a.ambient, b.ambient));
        const int exposureLevel = level(mix(a.exposure, b.exposure));

        uint32_t turned = phase_ - pushedPhase_;
        if (turned > 0x80000000u)
            turned = 0u - turned;
        if (force || turned >= kLightStepPhase || sunColor.rgb565 != pushedColor_ || lightLevel != pushedLight_)
        {
            pushedPhase_ = phase_;
            pushedColor_ = sunColor.rgb565;
            pushedLight_ = lightLevel;
            r.setMainDirectionalLight(lightDir, sunColor, force ? light : lightLevel * (1.0f / kLevels));
        }
        if (force || ambientLevel != pushedAmbient_)
        {
            pushedAmbient_ = ambientLevel;
            r.setAmbientScale(force ? mix(a.ambient, b.ambient) : ambientLevel * (1.0f / kLevels));
        }
        if (force || exposureLevel != pushedExposure_)
        {
            pushedExposure_ = exposureLevel;
            r.setExposureScale(force ? mix(a.exposure, b.exposure) : exposureLevel * (1.0f / kLevels));
        }
    }
}
