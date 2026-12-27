#include <array>

#include "Rendering/Decals/Decals.hpp"

namespace pip3D
{
    namespace
    {
        constexpr uint32_t hash(uint32_t x)
        {
            x ^= x >> 16;
            x *= 0x7FEB352Du;
            x ^= x >> 15;
            x *= 0x846CA68Bu;
            x ^= x >> 16;
            return x;
        }

        constexpr float rnd(int x, int y, uint32_t seed)
        {
            return static_cast<float>(hash(static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u + seed * 2246822519u) >> 8) *
                   (1.0f / 16777216.0f);
        }

        constexpr float ramp(float a, float b, float v) { return smooth01((v - a) / (b - a)); }
        constexpr float root(float v)
        {
            if (!(v > 0.0f))
                return 0.0f;
            float r = (1.0f + v) * 0.5f;
            for (int i = 0; i < 9; ++i)
                r = 0.5f * (r + v / r);
            return r;
        }

        constexpr float noise(float x, float y, uint32_t seed)
        {
            x += 64.0f;
            y += 64.0f;
            const int xi = static_cast<int>(x), yi = static_cast<int>(y);
            const float fx = smooth01(x - static_cast<float>(xi)), fy = smooth01(y - static_cast<float>(yi));
            const float a = rnd(xi, yi, seed), b = rnd(xi + 1, yi, seed);
            const float c = rnd(xi, yi + 1, seed), d = rnd(xi + 1, yi + 1, seed);
            return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
        }

        constexpr float fbm(float x, float y, uint32_t seed)
        {
            return (noise(x, y, seed) * 0.5f + noise(x * 2.0f, y * 2.0f, seed + 1) * 0.3f + noise(x * 4.0f, y * 4.0f, seed + 2) * 0.2f);
        }

        constexpr uint16_t texel(float alpha, float gray)
        {
            alpha = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
            gray = gray < 0.0f ? 0.0f : (gray > 1.0f ? 1.0f : gray);
            return static_cast<uint16_t>((static_cast<uint32_t>(alpha * 255.0f + 0.5f) << 8) | static_cast<uint32_t>(gray * 255.0f + 0.5f));
        }

        constexpr float border(float d) { return (0.97f - d) * 24.0f; }

        constexpr std::array<uint16_t, 64 * 64> bakeBullet()
        {
            std::array<uint16_t, 64 * 64> m{};
            constexpr int kCracks = 7;
            float cx[kCracks] = {}, cy[kCracks] = {}, cl[kCracks] = {};
            for (int i = 0; i < kCracks; ++i)
            {
                const float vx = rnd(i, 21, 77) * 2.0f - 1.0f, vy = rnd(i, 22, 77) * 2.0f - 1.0f;
                const float l = root(vx * vx + vy * vy);
                cx[i] = l > 1e-3f ? vx / l : 1.0f;
                cy[i] = l > 1e-3f ? vy / l : 0.0f;
                cl[i] = 0.42f + 0.35f * rnd(i, 23, 77);
            }
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x)
                {
                    const float nx = (static_cast<float>(x) - 31.5f) / 32.0f, ny = (static_cast<float>(y) - 31.5f) / 32.0f;
                    const float d = root(nx * nx + ny * ny);
                    const float n = fbm(nx * 4.0f + 3.0f, ny * 4.0f + 7.0f, 11);
                    const float rr = d * (1.0f + 0.5f * (n - 0.5f));
                    float a = 0.0f, g = 0.2f;
                    const float pit = ramp(0.5f, 0.66f, fbm(nx * 9.0f, ny * 9.0f, 31));
                    const float dust = (1.0f - d) * (1.0f - d) * (0.2f + 0.6f * pit);
                    a = dust * 0.7f;
                    g = 0.16f + 0.1f * pit;
                    for (int i = 0; i < kCracks; ++i)
                    {
                        const float along = nx * cx[i] + ny * cy[i];
                        const float perp = (nx * cy[i] - ny * cx[i]);
                        const float w = 0.034f * (1.15f - along / cl[i]);
                        if (along > 0.14f && along < cl[i] && absf(perp) < w)
                        {
                            a = a > 0.85f ? a : 0.85f;
                            g = 0.1f;
                        }
                    }
                    if (rr < 0.15f)
                    {
                        a = 1.0f;
                        g = 0.02f + 0.06f * (rr / 0.15f);
                    }
                    else if (rr < 0.25f)
                    {
                        const float t = (rr - 0.15f) / 0.1f;
                        a = 1.0f;
                        g = 0.08f + 0.5f * t + (n - 0.5f) * 0.3f;
                    }
                    else if (rr < 0.37f)
                    {
                        const float t = (rr - 0.25f) / 0.12f;
                        const float fa = 1.0f - smooth01(t);
                        if (fa > a)
                        {
                            a = fa;
                            g = 0.58f - 0.3f * t + (n - 0.5f) * 0.2f;
                        }
                    }
                    const float edge = border(d);
                    m[static_cast<size_t>(y) * 64 + x] = texel(a * (edge > 1.0f ? 1.0f : (edge < 0.0f ? 0.0f : edge)), g);
                }
            return m;
        }

        constexpr std::array<uint16_t, 64 * 64> bakeScorch()
        {
            std::array<uint16_t, 64 * 64> m{};
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x)
                {
                    const float nx = (static_cast<float>(x) - 31.5f) / 32.0f, ny = (static_cast<float>(y) - 31.5f) / 32.0f;
                    const float d = root(nx * nx + ny * ny);
                    const float n = fbm(nx * 3.0f + 1.0f, ny * 3.0f + 5.0f, 51);
                    const float t = d * (1.0f + 0.7f * (n - 0.5f)) / 0.92f;
                    float a = (1.0f - smooth01(t));
                    a = a * (0.55f + 0.45f * a);
                    const float streak = fbm(nx * 14.0f, ny * 14.0f, 61);
                    a *= 0.8f + 0.4f * streak;
                    const float edge = border(d);
                    m[static_cast<size_t>(y) * 64 + x] = texel(a * (edge > 1.0f ? 1.0f : (edge < 0.0f ? 0.0f : edge)), 0.5f - 0.1f * a);
                }
            return m;
        }

        struct Drop
        {
            float x, y, r;
        };

        template <bool BLOOD>
        constexpr std::array<uint16_t, 64 * 64> bakeCell(uint32_t sd)
        {
            std::array<uint16_t, 64 * 64> m{};
            {
                constexpr int kDrops = 14;
                Drop drops[kDrops] = {};
                for (int i = 0; i < kDrops; ++i)
                {
                    const float vx = rnd(i, 1, sd) * 2.0f - 1.0f, vy = rnd(i, 2, sd) * 2.0f - 1.0f;
                    const float l = root(vx * vx + vy * vy);
                    const float dist = 0.36f + 0.52f * rnd(i, 3, sd);
                    drops[i].x = l > 1e-3f ? vx / l * dist : dist;
                    drops[i].y = l > 1e-3f ? vy / l * dist : 0.0f;
                    drops[i].r = (0.02f + 0.07f * rnd(i, 4, sd)) * (1.25f - dist * 0.6f);
                }
                const float core = 0.26f + 0.08f * rnd(0, 5, sd);
                constexpr int kDrips = 3;
                float dx0[kDrips] = {}, dlen[kDrips] = {}, dw[kDrips] = {};
                for (int i = 0; i < kDrips; ++i)
                {
                    dx0[i] = (rnd(i, 6, sd) - 0.5f) * 0.5f;
                    dlen[i] = BLOOD ? 0.25f + 0.4f * rnd(i, 7, sd) : 0.0f;
                    dw[i] = 0.025f + 0.02f * rnd(i, 8, sd);
                }
                for (int y = 0; y < 64; ++y)
                    for (int x = 0; x < 64; ++x)
                    {
                        const float nx = (static_cast<float>(x) - 31.5f) / 32.0f, ny = (static_cast<float>(y) - 31.5f) / 32.0f;
                        const float d2 = nx * nx + ny * ny;
                        const float d = root(d2);
                        const float warp = 1.0f + 0.55f * (fbm(nx * 3.5f + 2.0f, ny * 3.5f + 9.0f, sd) - 0.5f);
                        float f = core * core / (d2 * warp * warp + 1e-3f);
                        for (int i = 0; i < kDrops; ++i)
                        {
                            const float ex = nx - drops[i].x, ey = ny - drops[i].y;
                            f += drops[i].r * drops[i].r / (ex * ex + ey * ey + 1e-4f);
                        }
                        for (int i = 0; i < kDrips; ++i)
                        {
                            const float t = ny - 0.1f;
                            if (dlen[i] > 0.0f && t > 0.0f && t < dlen[i])
                            {
                                const float ex = nx - dx0[i] - 0.02f * (t * 6.0f - static_cast<float>(static_cast<int>(t * 6.0f)));
                                const float w = dw[i] * (1.0f - 0.45f * t / dlen[i]);
                                f += w * w / (ex * ex + 1e-4f) * 0.6f;
                            }
                            else if (dlen[i] > 0.0f)
                            {
                                const float ex = nx - dx0[i], ey = ny - 0.1f - dlen[i];
                                f += 0.0036f / (ex * ex + ey * ey + 1e-4f);
                            }
                        }
                        const float cover = ramp(0.8f, 1.15f, f);
                        const float thick = ramp(1.0f, 3.5f, f);
                        const float g = BLOOD ? 0.42f + 0.38f * thick + 0.2f * (fbm(nx * 8.0f, ny * 8.0f, sd + 5) - 0.5f) : 1.0f - 0.25f * (1.0f - thick);
                        const float edge = border(d);
                        m[static_cast<size_t>(y) * 64 + x] = texel(cover * (edge > 1.0f ? 1.0f : (edge < 0.0f ? 0.0f : edge)), g);
                    }
            }
            return m;
        }

        constexpr std::array<uint16_t, 128 * 128> join(const std::array<uint16_t, 64 * 64> &a, const std::array<uint16_t, 64 * 64> &b,
                                                       const std::array<uint16_t, 64 * 64> &c, const std::array<uint16_t, 64 * 64> &d)
        {
            std::array<uint16_t, 128 * 128> m{};
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x)
                {
                    const size_t i = static_cast<size_t>(y) * 64 + x;
                    m[static_cast<size_t>(y) * 128 + x] = a[i];
                    m[static_cast<size_t>(y) * 128 + 64 + x] = b[i];
                    m[static_cast<size_t>(64 + y) * 128 + x] = c[i];
                    m[static_cast<size_t>(64 + y) * 128 + 64 + x] = d[i];
                }
            return m;
        }

        constexpr auto kBlood0 = bakeCell<true>(1000);
        constexpr auto kBlood1 = bakeCell<true>(1097);
        constexpr auto kBlood2 = bakeCell<true>(1194);
        constexpr auto kBlood3 = bakeCell<true>(1291);
        constexpr auto kSplat0 = bakeCell<false>(5000);
        constexpr auto kSplat1 = bakeCell<false>(5097);
        constexpr auto kSplat2 = bakeCell<false>(5194);
        constexpr auto kSplat3 = bakeCell<false>(5291);

        template <uint32_t Side, uint32_t Cells>
        constexpr std::array<uint16_t, 1 + 8 * Cells * Cells> bounds(const std::array<uint16_t, Side * Side> &m)
        {
            constexpr uint32_t n = Side / Cells;
            std::array<uint16_t, 1 + 8 * Cells * Cells> b{};
            b[0] = Cells;
            for (uint32_t c = 0; c < Cells * Cells; ++c)
            {
                uint16_t *o = &b[1 + 8 * c];
                for (int i = 0; i < 4; ++i)
                {
                    o[2 * i] = 0xFFFF;
                    o[2 * i + 1] = 0;
                }
                for (uint32_t y = 0; y < n; ++y)
                    for (uint32_t x = 0; x < n; ++x)
                        if (m[((c / Cells) * n + y) * Side + (c % Cells) * n + x] >> 8)
                        {
                            const uint32_t v[4] = {x, y, x + y, x + n - 1 - y};
                            for (int i = 0; i < 4; ++i)
                            {
                                o[2 * i] = v[i] < o[2 * i] ? static_cast<uint16_t>(v[i]) : o[2 * i];
                                o[2 * i + 1] = v[i] > o[2 * i + 1] ? static_cast<uint16_t>(v[i]) : o[2 * i + 1];
                            }
                        }
            }
            return b;
        }

        alignas(16) constexpr auto kBullet = bakeBullet();
        alignas(16) constexpr auto kScorch = bakeScorch();
        alignas(16) constexpr auto kBlood = join(kBlood0, kBlood1, kBlood2, kBlood3);
        alignas(16) constexpr auto kSplat = join(kSplat0, kSplat1, kSplat2, kSplat3);

        constexpr auto kBulletBounds = bounds<64, 1>(kBullet);
        constexpr auto kScorchBounds = bounds<64, 1>(kScorch);
        constexpr auto kBloodBounds = bounds<128, 2>(kBlood);
        constexpr auto kSplatBounds = bounds<128, 2>(kSplat);
    }

    const DecalMap bulletMap{kBullet.data(), 6, false, 0, kBulletBounds.data()};
    const DecalMap scorchMap{kScorch.data(), 6, false, 0, kScorchBounds.data()};
    const DecalMap bloodMap{kBlood.data(), 7, false, 0, kBloodBounds.data()};
    const DecalMap splatMap{kSplat.data(), 7, false, 0, kSplatBounds.data()};
}
