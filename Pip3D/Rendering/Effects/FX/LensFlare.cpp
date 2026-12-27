#include <cmath>

#include "Rendering/Effects/FX/LensFlare.hpp"

#include "Core/Jobs.hpp"
#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Rendering/Mesh/Instance.hpp"
#include "Math/Vector.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"
#include "Rendering/Rasterizer/Disc.hpp"
#include "Rendering/Environment/Sky.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    namespace
    {
        constexpr float kFadeInPerSec = 7.0f;
        constexpr float kFadeOutPerSec = 26.0f;
        constexpr int kTaps = 9;

        constexpr uint8_t kOrb[Rasterizer::detail::kRadialSize] = {
            255, 251, 247, 243, 239, 235, 232, 228, 224, 220, 217, 213,
            209, 206, 202, 199, 195, 192, 188, 185, 182, 178, 175, 172,
            168, 165, 162, 159, 156, 153, 149, 146, 143, 140, 138, 135,
            132, 129, 126, 123, 121, 118, 115, 112, 110, 107, 105, 102,
            100, 97, 95, 92, 90, 88, 85, 83, 81, 78, 76, 74,
            72, 70, 68, 66, 64, 62, 60, 58, 56, 54, 52, 51,
            49, 47, 45, 44, 42, 40, 39, 37, 36, 34, 33, 32,
            30, 29, 27, 26, 25, 24, 22, 21, 20, 19, 18, 17,
            16, 15, 14, 13, 12, 11, 11, 10, 9, 8, 8, 7,
            6, 6, 5, 4, 4, 4, 3, 3, 2, 2, 2, 1,
            1, 1, 1, 0, 0, 0, 0, 0, 0};

        constexpr uint8_t kHalo[Rasterizer::detail::kRadialSize] = {
            0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 2,
            2, 3, 4, 5, 6, 8, 9, 11, 14, 16, 19, 22,
            26, 30, 34, 39, 44, 49, 55, 61, 67, 73, 80, 87,
            94, 102, 109, 117, 124, 132, 140, 148, 155, 163, 171, 178,
            185, 192, 199, 205, 211, 217, 222, 227, 232, 236, 240, 243,
            246, 249, 251, 253, 254, 255, 255, 255, 254, 254, 252, 251,
            249, 236, 224, 212, 200, 189, 177, 166, 156, 146, 136, 127,
            118, 109, 101, 93, 86, 79, 72, 66, 60, 55, 50, 45,
            41, 37, 33, 29, 26, 23, 21, 18, 16, 14, 12, 11,
            9, 8, 7, 6, 5, 4, 3, 3, 2, 2, 1, 1,
            1, 1, 0, 0, 0, 0, 0, 0, 0};

        constexpr uint8_t kRing[Rasterizer::detail::kRadialSize] = {
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
            0, 0, 0, 0, 1, 1, 1, 2, 2, 3, 4, 5,
            7, 8, 10, 13, 15, 19, 22, 27, 31, 37, 43, 49,
            56, 64, 72, 81, 90, 99, 109, 119, 130, 140, 151, 162,
            172, 182, 192, 201, 210, 218, 226, 232, 238, 243, 248, 251,
            253, 244, 234, 224, 213, 202, 191, 179, 168, 156, 145, 134,
            124, 113, 104, 94, 85, 77, 69, 62, 55, 49, 43, 38,
            34, 29, 25, 22, 19, 16, 14, 12, 10, 8, 7, 6,
            5, 4, 3, 3, 2, 2, 1, 1, 1, 1, 0, 0,
            0, 0, 0, 0, 0, 0, 0, 0, 0};

        constexpr uint8_t kDisc[Rasterizer::detail::kRadialSize] = {
            117, 117, 117, 117, 117, 118, 118, 118, 118, 118, 119, 119,
            120, 120, 121, 122, 123, 124, 125, 126, 127, 129, 130, 132,
            134, 136, 138, 140, 142, 144, 147, 149, 151, 154, 156, 159,
            161, 163, 166, 168, 170, 172, 173, 175, 175, 176, 176, 176,
            176, 175, 174, 173, 172, 170, 168, 166, 163, 161, 158, 155,
            152, 149, 145, 142, 138, 135, 131, 127, 123, 120, 116, 112,
            108, 104, 100, 96, 92, 89, 85, 81, 78, 74, 71, 68,
            64, 61, 58, 55, 52, 49, 46, 44, 41, 39, 36, 34,
            32, 30, 28, 26, 24, 22, 20, 19, 17, 16, 14, 13,
            12, 11, 9, 8, 7, 6, 6, 5, 4, 3, 3, 2,
            2, 1, 1, 1, 0, 0, 0, 0, 0};

        constexpr uint8_t kSoft[Rasterizer::detail::kRadialSize] = {
            255, 247, 239, 231, 223, 216, 209, 202, 195, 189, 183, 177,
            171, 165, 160, 154, 149, 144, 140, 135, 130, 126, 122, 118,
            114, 110, 106, 103, 99, 96, 93, 90, 87, 84, 81, 78,
            76, 73, 71, 68, 66, 64, 61, 59, 57, 55, 53, 51,
            50, 48, 46, 45, 43, 42, 40, 39, 37, 36, 35, 33,
            32, 31, 30, 29, 28, 27, 26, 25, 24, 23, 22, 21,
            21, 20, 19, 18, 18, 17, 16, 15, 15, 14, 14, 13,
            13, 12, 12, 11, 11, 10, 10, 9, 9, 8, 8, 8,
            7, 7, 7, 6, 6, 6, 5, 5, 5, 4, 4, 4,
            4, 3, 3, 3, 3, 2, 2, 2, 2, 2, 2, 1,
            1, 1, 1, 1, 1, 0, 0, 0, 0};

        constexpr uint8_t kGlow[Rasterizer::detail::kRadialSize] = {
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

        constexpr const uint8_t *kProfiles[] = {kOrb, kHalo, kRing, kDisc, kSoft, kGlow, kOrb};

        constexpr FlareElement kNatural[] = {
            {0.00f, 0.130f, 0.50f, FlareShape::Tail, Color(255, 236, 202)},
            {0.55f, 0.030f, 0.32f, FlareShape::Disc, Color(255, 214, 160)},
            {0.95f, 0.062f, 0.21f, FlareShape::Disc, Color(170, 210, 255)},
            {1.30f, 0.026f, 0.42f, FlareShape::Disc, Color(255, 176, 150)},
            {1.65f, 0.090f, 0.16f, FlareShape::Gauss, Color(160, 255, 200)},
            {2.00f, 0.042f, 0.29f, FlareShape::Ring, Color(205, 185, 255)},
            {2.45f, 0.022f, 0.38f, FlareShape::Disc, Color(255, 255, 255)},
        };

        constexpr FlareElement kCinematic[] = {
            {0.00f, 0.140f, 0.50f, FlareShape::Tail, Color(196, 216, 255)},
            {0.00f, 0.450f, 0.50f, FlareShape::Streak, Color(96, 150, 255)},
            {0.00f, 0.160f, 0.48f, FlareShape::Streak, Color(255, 255, 255)},
            {0.80f, 0.022f, 0.48f, FlareShape::Disc, Color(120, 170, 255)},
            {1.45f, 0.034f, 0.32f, FlareShape::Disc, Color(255, 150, 100)},
            {2.10f, 0.050f, 0.19f, FlareShape::Gauss, Color(120, 160, 255)},
            {-0.55f, 0.026f, 0.35f, FlareShape::Disc, Color(255, 190, 120)},
        };

        constexpr FlareElement kSoftChain[] = {
            {0.00f, 0.150f, 0.50f, FlareShape::Tail, Color(255, 228, 190)},
            {0.70f, 0.090f, 0.32f, FlareShape::Gauss, Color(255, 200, 170)},
            {1.20f, 0.110f, 0.24f, FlareShape::Gauss, Color(190, 220, 255)},
            {1.90f, 0.070f, 0.36f, FlareShape::Gauss, Color(220, 255, 210)},
            {2.50f, 0.050f, 0.27f, FlareShape::Gauss, Color(255, 220, 255)},
        };

        constexpr FlareElement kPrism[] = {
            {0.00f, 0.130f, 0.48f, FlareShape::Tail, Color(255, 244, 224)},
            {0.90f, 0.074f, 0.24f, FlareShape::Ring, Color(255, 96, 96)},
            {1.00f, 0.074f, 0.24f, FlareShape::Ring, Color(96, 255, 110)},
            {1.10f, 0.074f, 0.24f, FlareShape::Ring, Color(96, 128, 255)},
            {1.60f, 0.040f, 0.35f, FlareShape::Disc, Color(255, 255, 255)},
            {2.10f, 0.095f, 0.16f, FlareShape::Halo, Color(255, 220, 160)},
            {2.60f, 0.030f, 0.32f, FlareShape::Disc, Color(180, 220, 255)},
        };

        constexpr FlareElement kMinimal[] = {
            {0.00f, 0.130f, 0.50f, FlareShape::Tail, Color(255, 238, 208)},
            {1.10f, 0.040f, 0.29f, FlareShape::Disc, Color(255, 220, 190)},
            {1.80f, 0.024f, 0.32f, FlareShape::Disc, Color(200, 225, 255)},
        };

        struct StyleSet
        {
            const FlareElement *elements;
            size_t count;
        };

        constexpr StyleSet kStyles[] = {
            {kNatural, sizeof(kNatural) / sizeof(kNatural[0])},
            {kCinematic, sizeof(kCinematic) / sizeof(kCinematic[0])},
            {kSoftChain, sizeof(kSoftChain) / sizeof(kSoftChain[0])},
            {kPrism, sizeof(kPrism) / sizeof(kPrism[0])},
            {kMinimal, sizeof(kMinimal) / sizeof(kMinimal[0])},
        };

        float screenFade(float x, float y, float diskRadius) noexcept
        {
            float d = x < static_cast<float>(SCREEN_WIDTH - 1) - x ? x : static_cast<float>(SCREEN_WIDTH - 1) - x;
            const float dy = y < static_cast<float>(SCREEN_HEIGHT - 1) - y ? y : static_cast<float>(SCREEN_HEIGHT - 1) - y;
            if (dy < d)
                d = dy;
            return clamp(1.0f + d / (diskRadius * 1.5f + 8.0f), 0.0f, 1.0f);
        }
    }

    void LensFlare::setElements(const FlareElement *list, size_t count) noexcept
    {
        if (!list)
            count = 0;
        if (count > kMaxElements)
            count = kMaxElements;
        for (size_t i = 0; i < count; ++i)
            elements_[i] = list[i];
        count_ = count;
    }

    void LensFlare::setStyle(FlareStyle style) noexcept
    {
        const size_t i = static_cast<size_t>(style);
        if (i >= sizeof(kStyles) / sizeof(kStyles[0]))
            return;
        style_ = style;
        setElements(kStyles[i].elements, kStyles[i].count);
    }

    void LensFlare::reset() noexcept
    {
        setStyle(FlareStyle::Natural);
        intensity_ = 1.0f;
        sun_ = true;
    }

    int LensFlare::addSource(const Vector3 &position, float radius, Color color, float intensity)
    {
        if (sources_.size() >= kMaxSources)
            return -1;
        FlareSource s;
        s.position = position;
        s.radius = radius;
        s.color = color;
        s.intensity = intensity;
        if (!sources_.push_back(s))
            return -1;
        return static_cast<int>(sources_.size()) - 1;
    }

    int LensFlare::addSource(MeshInstance *instance, float intensity)
    {
        if (!instance || sources_.size() >= kMaxSources)
            return -1;
        FlareSource s;
        s.instance = instance;
        s.color = instance->isEmissive() ? instance->emissiveColor() : WHITE;
        s.intensity = intensity;
        if (!sources_.push_back(s))
            return -1;
        return static_cast<int>(sources_.size()) - 1;
    }

    FlareSource *LensFlare::getSource(int id) noexcept
    {
        return id >= 0 && static_cast<size_t>(id) < sources_.size() ? &sources_[static_cast<size_t>(id)] : nullptr;
    }

    void LensFlare::removeSource(int id) noexcept
    {
        if (id >= 0 && static_cast<size_t>(id) < sources_.size())
            sources_.erase(static_cast<size_t>(id));
    }

    void LensFlare::beginFrame(float dt) noexcept
    {
        frame_ = g_frameStamp;
        dt_ = dt > 0.1f ? 0.1f : dt;
    }

    void LensFlare::follow(detail::FlareTrack &t, const Vector3 *screen, float diskRadius, float strength, Color tint) noexcept
    {
        const bool on = enabled_ && intensity_ > 0.0f && strength > 0.0f;
        float target = 0.0f;
        t.sampling = false;
        if (screen && on)
        {
            t.x = screen->x;
            t.y = screen->y;
            t.depth = static_cast<uint16_t>(zCode(screen->z));
            t.diskRadius = diskRadius < 1.0f ? 1.0f : diskRadius;
            target = screenFade(t.x, t.y, diskRadius);
            t.sampling = target > 0.0f;
            target *= t.coverage;
        }

        const float rate = target < t.visibility ? kFadeOutPerSec : kFadeInPerSec;
        t.visibility += (target - t.visibility) * (1.0f - expf(-dt_ * rate));
        if (target <= 0.0f && t.visibility < 0.015f)
            t.visibility = 0.0f;

        t.slotCount = 0;
        if (t.visibility > 0.0f)
            buildSlots(t, diskRadius, strength, tint);
    }

    void LensFlare::buildSlots(detail::FlareTrack &t, float diskRadius, float strength, Color tint) const noexcept
    {
        const float axisX = static_cast<float>(SCREEN_WIDTH) * 0.5f - t.x;
        const float axisY = static_cast<float>(SCREEN_HEIGHT) * 0.5f - t.y;
        const float minDim = static_cast<float>(SCREEN_WIDTH < SCREEN_HEIGHT ? SCREEN_WIDTH : SCREEN_HEIGHT);
        const float master = t.visibility * intensity_ * strength *
                             clamp(0.5f + sqrtf(axisX * axisX + axisY * axisY) / (0.45f * minDim), 0.5f, 1.0f);
        const float discR = diskRadius * detail::kSunDiscScale;
        const uint32_t tr = (tint.rgb565 >> 11) & 31u, tg = (tint.rgb565 >> 5) & 63u, tb = tint.rgb565 & 31u;

        for (size_t i = 0; i < count_; ++i)
        {
            const FlareElement &e = elements_[i];
            const float radius = e.size * minDim * t.scale;
            if (radius < 2.0f)
                continue;

            const float ex = t.x + axisX * e.pos;
            const float ey = t.y + axisY * e.pos;
            float a = e.alpha * master;
            if (e.pos != 0.0f)
            {
                const float dx = ex - t.x;
                const float dy = ey - t.y;
                const float inner = discR * 0.85f + radius;
                const float outer = discR * 2.0f + radius;
                a *= clamp((sqrtf(dx * dx + dy * dy) - inner) / (outer - inner), 0.0f, 1.0f);
            }

            const uint8_t alpha = static_cast<uint8_t>(clamp(a, 0.0f, 1.0f) * 255.0f + 0.5f);
            if (alpha == 0)
                continue;

            const uint32_t c = e.color.rgb565;
            const uint32_t r = (((c >> 11) & 31u) * tr) / 31u, g = (((c >> 5) & 63u) * tg) / 63u, b = ((c & 31u) * tb) / 31u;
            detail::FlareTrack::Slot &s = t.slots[t.slotCount++];
            s.x = static_cast<int16_t>(clamp(ex, -16000.0f, 16000.0f) + (ex >= 0.0f ? 0.5f : -0.5f));
            s.y = static_cast<int16_t>(clamp(ey, -16000.0f, 16000.0f) + (ey >= 0.0f ? 0.5f : -0.5f));
            s.r = static_cast<int16_t>(clamp(radius, 0.0f, 16000.0f) + 0.5f);
            s.alpha = alpha;
            s.shape = static_cast<uint8_t>(e.shape);
            s.color = static_cast<uint16_t>((r << 11) | (g << 5) | b);
        }
    }

    float LensFlare::sampleCoverage(const detail::FlareTrack &t, const ZBuffer &zbuf, int bandTop) noexcept
    {
        const int cx = static_cast<int>(t.x + 0.5f);
        const int cy = static_cast<int>(t.y + 0.5f);
        const uint16_t eps = static_cast<uint16_t>(static_cast<float>(t.depth) * 0.03125f) + 1;

        constexpr float kDiag = 0.70710678f;
        const float rx = t.diskRadius * 0.55f;
        const float rd = t.diskRadius * 0.85f * kDiag;
        const float taps[kTaps][2] = {
            {0.0f, 0.0f}, {rx, 0.0f}, {-rx, 0.0f}, {0.0f, rx}, {0.0f, -rx}, {rd, rd}, {-rd, rd}, {rd, -rd}, {-rd, -rd}};

        int checked = 0;
        int hidden = 0;
        for (const auto &tap : taps)
        {
            const int x = cx + static_cast<int>(tap[0] + 0.5f);
            const int y = cy + static_cast<int>(tap[1] + 0.5f) - bandTop;
            if (x < 0 || x >= SURFACE_WIDTH || y < 0 || y >= SCREEN_BAND_HEIGHT)
                continue;
            const uint16_t depth = zbuf.depthAt(x, y);
            ++checked;
            if (depth != kZClearDepth && depth > t.depth + eps)
                ++hidden;
        }
        return checked == 0 ? -1.0f : 1.0f - static_cast<float>(hidden) / static_cast<float>(checked);
    }

    namespace
    {
        struct FlarePass
        {
            const LensFlare *flare;
            const detail::FlareTrack *const *tracks;
            int count;
            uint16_t *fb;
            int bandTop, bandBottom;
        };
    }

    void LensFlare::drawPart(void *user, int part)
    {
        const FlarePass &ps = *static_cast<const FlarePass *>(user);
        constexpr int kSplit = (SCREEN_WIDTH / 2) & ~7;
        const int left = part ? kSplit : 0, right = part ? SCREEN_WIDTH : kSplit;
        for (int k = 0; k < ps.count; ++k)
        {
            const detail::FlareTrack &t = *ps.tracks[k];
            for (size_t i = 0; i < t.slotCount; ++i)
            {
                const detail::FlareTrack::Slot &s = t.slots[i];
                if (s.y + s.r < ps.bandTop || s.y - s.r >= ps.bandBottom || s.x + s.r < left || s.x - s.r >= right)
                    continue;
                if (s.shape == static_cast<uint8_t>(FlareShape::Streak))
                {
                    Rasterizer::detail::DiscParams p;
                    p.cx = s.x;
                    p.cy = s.y;
                    p.rx = s.r < 181 ? s.r : 181;
                    p.ry = s.r / 24 < 2 ? 2 : s.r / 24;
                    p.shape = Rasterizer::detail::RadialShape::Glow;
                    p.color = Color(s.color);
                    p.alpha = s.alpha;
                    p.erode = 0;
                    p.seedA = p.seedB = 0;
                    p.pick = 0;
                    p.hot = false;
                    Rasterizer::detail::blitDisc(ps.fb, nullptr, 0, left, right, p, true, ps.bandTop, ps.bandBottom);
                    continue;
                }
                Rasterizer::detail::blitRadialDepth(ps.fb, nullptr, 0, left, right, s.x, s.y, s.r, kProfiles[s.shape], Color(s.color), s.alpha, false,
                                                    ps.bandTop, ps.bandBottom);
            }
        }
    }

    void LensFlare::draw(uint16_t *fb, const ZBuffer &zbuf, int bandTop, int bandBottom) noexcept
    {
        const detail::FlareTrack *tracks[kMaxSources + 1];
        int count = 0;
        auto take = [&](detail::FlareTrack &t) {
            if (t.sampling && t.y >= static_cast<float>(bandTop) && t.y < static_cast<float>(bandBottom))
            {
                const float c = sampleCoverage(t, zbuf, bandTop);
                if (c >= 0.0f)
                    t.coverage = c;
            }
            if (t.slotCount)
                tracks[count++] = &t;
        };
        take(sunTrack_);
        for (FlareSource &s : sources_)
            take(s.track_);
        if (count == 0)
            return;
        FlarePass ps = {this, tracks, count, fb, bandTop, bandBottom};
        detail::JobSystem::runTwo(&LensFlare::drawPart, &ps);
    }

    bool Renderer::flareScreen(const FlareSource &src, Vector3 &screen, float &diskRadius)
    {
        Vector3 centre = src.position;
        float radius = src.radius;
        if (src.instance)
        {
            if (!src.instance->isVisible())
                return false;
            centre = src.instance->center();
            radius = src.instance->radius();
        }
        const float eyeZ = cullView_.eyeZ(centre);
        if (!src.enabled || eyeZ - radius <= cullView_.zMin)
            return false;
        const Vector3 nearest = project(centre - cullView_.fwd * (radius * 0.9f));
        if (!(nearest.z > 0.0f && nearest.z < kZUnits))
            return false;
        screen = project(centre);
        screen.z = nearest.z;
        diskRadius = cullView_.screenRadius(radius, eyeZ);
        return true;
    }

    void Renderer::drawLensFlare()
    {
        if (lensFlare_.frame_ != g_frameStamp)
        {
            lensFlare_.beginFrame(frameStep_);

            Vector3 sunScreen;
            bool visible = lensFlare_.sun_ && sunEnabled_ && sunIntensity_ > 0.01f;
            if (visible)
            {
                const Camera &cam = camera_;
                const Vector3 sunPos = sunWorldPosition();
                visible = (sunPos - cam.eye).dot(cam.forward()) > 0.0f;
                if (visible)
                {
                    sunScreen = project(sunPos);
                    visible = sunScreen.z > 0.0f && sunScreen.z < kZUnits;
                }
            }
            lensFlare_.follow(lensFlare_.sunTrack_, visible ? &sunScreen : nullptr, sunDiskScreenRadius(), 1.0f, WHITE);

            for (FlareSource &src : lensFlare_.sources_)
            {
                Vector3 screen;
                float diskRadius = 1.0f;
                const bool seen = flareScreen(src, screen, diskRadius);
                src.track_.scale = src.scale;
                lensFlare_.follow(src.track_, seen ? &screen : nullptr, diskRadius, clamp(src.intensity, 0.0f, 2.0f), src.color);
            }
        }

        const int bandTop = g_bandOffsetY;
        lensFlare_.draw(frameBuffer_.getBuffer(), zBuffer_, bandTop, bandTop + g_bandHeight);
    }
}
