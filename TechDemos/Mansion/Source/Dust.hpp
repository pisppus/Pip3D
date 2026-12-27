// Dust - specks that shine inside the light shafts of the renderer.
//
// Every speck is a function of its number and the time, nothing is simulated.
// A far speck is a point spread over 2x2 pixels, a near one a soft disc, both
// are hidden by the depth of the scene.

#pragma once

#include "Pip3D.hpp"

namespace mansion
{
    using namespace pip3D;
    namespace
    {
        uint32_t scramble(uint32_t x)
        {
            x = (x ^ (x >> 15)) * 0x2C1B3C6Du;
            x = (x ^ (x >> 12)) * 0x297A2D39u;
            return x ^ (x >> 15);
        }

        float part(uint32_t h, int shift) { return static_cast<float>(h >> shift & 1023u) * (1.0f / 1024.0f); }

        float wrap(float v)
        {
            v -= static_cast<float>(static_cast<int>(v));
            return v < 0.0f ? v + 1.0f : v;
        }

        float edge(float v, float soft) { return minf(minf(v, 1.0f - v) * soft, 1.0f); }

        Vector3 rgbOf(const Color &c)
        {
            return Vector3(static_cast<float>(c.rgb565 >> 11) * (1.0f / 31.0f), static_cast<float>(c.rgb565 >> 5 & 63) * (1.0f / 63.0f),
                           static_cast<float>(c.rgb565 & 31) * (1.0f / 31.0f));
        }
    }

    class Dust
    {
    public:
        explicit Dust(uint16_t count) : specks_(static_cast<Speck *>(memAlloc(sizeof(Speck) * count, 4))), count_(specks_ ? count : 0) {}
        ~Dust() { memFree(specks_); }
        Dust(const Dust &) = delete;
        Dust &operator=(const Dust &) = delete;

        void update(float dt)
        {
            clock_ += dt;
            stale_ = true;
        }

        void draw(Renderer &r)
        {
            if (stale_)
            {
                stale_ = false;
                prepare(r);
            }
            uint16_t *fb = r.getFrameBuffer();
            const uint16_t *depth = r.getZBuffer().data();
            const int top = g_bandOffsetY, rows = g_bandHeight;
            const auto add = [&](const Speck &p, int x, int y, uint32_t w) {
                if ((depth[y * ZBuffer::kStride + x] & kZDepthMask) > p.z)
                    return;
                const uint32_t d = ditherAt8(x, y + top);
                uint16_t &px = fb[y * SURFACE_WIDTH + x];
                const uint32_t cr = (px >> 11) + (((p.light[0] * w * 31u >> 8) + d) >> 8);
                const uint32_t cg = (px >> 5 & 63u) + (((p.light[1] * w * 63u >> 8) + d) >> 8);
                const uint32_t cb = (px & 31u) + (((p.light[2] * w * 31u >> 8) + d) >> 8);
                px = static_cast<uint16_t>((cr > 31u ? 31u : cr) << 11 | (cg > 63u ? 63u : cg) << 5 | (cb > 31u ? 31u : cb));
            };
            for (int i = 0; i < shown_; ++i)
            {
                const Speck &p = specks_[i];
                const int reach = p.radius ? p.radius : 1 << kSub;
                const int cy = p.y - (top << kSub);
                if (cy + reach < 0 || cy - reach >= rows << kSub)
                    continue;
                if (!p.radius)
                {
                    const int x0 = p.x >> kSub, y0 = cy >> kSub, fx = p.x & 15, fy = cy & 15;
                    for (int j = 0; j < 4; ++j)
                    {
                        const int x = x0 + (j & 1), y = y0 + (j >> 1);
                        if (static_cast<unsigned>(y) < static_cast<unsigned>(rows) && x < SCREEN_WIDTH)
                            add(p, x, y, static_cast<uint32_t>((j & 1 ? fx : 16 - fx) * (j >> 1 ? fy : 16 - fy)));
                    }
                    continue;
                }
                const int r2 = p.radius * p.radius, scale = 65536 / r2;
                const int x0 = clamp((p.x - reach) >> kSub, 0, SCREEN_WIDTH), x1 = clamp((p.x + reach + 15) >> kSub, 0, SCREEN_WIDTH);
                const int y0 = clamp((cy - reach) >> kSub, 0, rows), y1 = clamp((cy + reach + 15) >> kSub, 0, rows);
                for (int y = y0; y < y1; ++y)
                {
                    const int dy = (y << kSub) - cy;
                    for (int x = x0; x < x1; ++x)
                    {
                        const int dx = (x << kSub) - p.x, left = r2 - dx * dx - dy * dy;
                        if (left <= 0)
                            continue;
                        const int k = left * scale >> 8;
                        add(p, x, y, static_cast<uint32_t>(k * k >> 8));
                    }
                }
            }
        }

    private:
        static constexpr int kPerShaft = 96, kSub = 4;
        static constexpr float kPoint = 1.25f, kMaxRadius = 8.0f, kSize = 0.030f, kShine = 1.6f, kDrift = 0.035f;

        struct Speck
        {
            int16_t x, y;
            uint16_t z;
            uint8_t light[3];
            uint8_t radius;
        };

        struct View
        {
            const ScreenProjector &project;
            float focal, width, height;
        };

        void prepare(Renderer &r)
        {
            shown_ = 0;
            const Viewport &vp = r.getViewport();
            const Camera &cam = r.getCamera();
            const ScreenProjector &proj = r.getProjector();
            const float half = cam.fovY * kDegToRad * 0.5f;
            float sn, cs;
            fastSinCos(half, sn, cs);
            const View v{proj, 0.25f * kSize * static_cast<float>(vp.height) * cs / (sn * proj.wScale), static_cast<float>(vp.width), static_cast<float>(vp.height)};

            Shafts &shafts = r.shafts();
            const int beams = shafts.isEnabled() ? shafts.count() : 0;
            const int fair = beams ? count_ / beams : 0, each = fair < kPerShaft ? fair : kPerShaft;
            for (int i = 0; i < beams; ++i)
                fill(v, *shafts.get(i), each, shafts.getDensity());
        }

        void fill(const View &v, const Shaft &s, int count, float density)
        {
            const bool window = s.angle <= 0.0f;
            Vector3 dir = s.direction, a = s.sideA, b = s.sideB;
            dir.normalize();
            if (!window)
            {
                a = dir.cross(absf(dir.y) < 0.9f ? Vector3(0.0f, 1.0f, 0.0f) : Vector3(1.0f, 0.0f, 0.0f));
                a.normalize();
                float sn, cs;
                fastSinCos(minf(s.angle, 80.0f) * kDegToRad, sn, cs);
                const float wide = 2.0f * s.range * sn / cs;
                b = dir.cross(a) * wide;
                a *= wide;
            }
            const Vector3 light = rgbOf(s.color) * (s.intensity * density * kShine);
            const float du = kDrift / maxf(a.length(), 0.1f), dv = kDrift / maxf(b.length(), 0.1f), dt = kDrift / maxf(s.range, 0.1f);
            uint32_t key = scramble(static_cast<uint32_t>(static_cast<int32_t>((s.position.x * 7.0f + s.position.y * 31.0f + s.position.z * 113.0f) * 16.0f)));
            for (int i = 0; i < count; ++i)
            {
                const uint32_t h = scramble(key + static_cast<uint32_t>(i) * 0x9E3779B9u), g = scramble(h + 0x51ED27u);
                const float u = wrap(part(h, 0) + (part(g, 0) - 0.5f) * 2.0f * du * clock_);
                const float w = wrap(part(h, 10) + (part(g, 10) - 0.65f) * 2.0f * dv * clock_);
                const float t = wrap(part(h, 20) + (part(g, 20) - 0.5f) * 2.0f * dt * clock_);
                float k = (1.0f - t) * minf(t * 12.0f, 1.0f);
                Vector3 at = s.position + dir * (t * s.range);
                if (window)
                {
                    k *= edge(u, 6.0f) * edge(w, 6.0f);
                    at += a * u + b * w;
                }
                else
                {
                    const float x = u - 0.5f, y = w - 0.5f;
                    k *= clamp((0.25f - x * x - y * y) * 8.0f, 0.0f, 1.0f);
                    at += (a * x + b * y) * t;
                }
                if (k > 0.02f)
                    put(v, at, light * (k * 2.4f), h ^ g);
            }
        }

        void put(const View &v, const Vector3 &at, const Vector3 &light, uint32_t seed)
        {
            if (shown_ >= count_)
                return;
            const Vector3 s = v.project.project(at);
            if (!(s.z > 0.0f && s.z < kZUnits) || s.x < 0.0f || s.y < 0.0f || s.x >= v.width || s.y >= v.height)
                return;
            const float radius = minf(v.focal * s.z * (0.5f + part(seed, 3)), kMaxRadius);
            const float twinkle = 0.65f + 0.35f * fastSin(clock_ * (0.6f + 2.0f * part(seed, 13)) + static_cast<float>(seed & 63u));
            const float k = minf((2.4f + 1.5f * radius) * radius, 1.0f) * twinkle * 255.0f;
            const float c[3] = {light.x * k, light.y * k, light.z * k};
            if (maxf(c[0], maxf(c[1], c[2])) < 3.0f)
                return;
            Speck &p = specks_[shown_++];
            p.x = static_cast<int16_t>(s.x * (1 << kSub));
            p.y = static_cast<int16_t>(s.y * (1 << kSub));
            p.z = static_cast<uint16_t>(zCode(s.z));
            for (int i = 0; i < 3; ++i)
                p.light[i] = static_cast<uint8_t>(minf(c[i], 255.0f));
            p.radius = radius > kPoint ? static_cast<uint8_t>(radius * (1 << kSub)) : 0;
        }

        Speck *specks_;
        uint16_t count_, shown_ = 0;
        float clock_ = 0.0f;
        bool stale_ = true;
    };
}
