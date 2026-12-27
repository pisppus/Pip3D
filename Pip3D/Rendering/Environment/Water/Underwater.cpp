#include "Rendering/Environment/Water/Shared.hpp"
#include "Rendering/Renderer.hpp"

namespace pip3D
{
    using namespace detail::water;
    void Water::tintBand(uint16_t *band, int bandTop, const uint8_t *rows, int part) const noexcept
    {
        const float inv = 1.0f / static_cast<float>(SCREEN_HEIGHT - 1);
        const float dk = depthNow_ > 25.0f ? 1.0f : depthNow_ * 0.04f;
        const float g0 = 1.1f - 0.15f * dk, g1 = 0.7f - 0.25f * dk;
        const SpanBlend cast(tintBottom_, static_cast<uint8_t>((static_cast<int>(tintA0_) + tintA1_) >> 1));
        for (int y = 0; y < SCREEN_BAND_HEIGHT; ++y)
        {
            if (!detail::ownsRow(y, part) || (rows && !rows[y]))
                continue;
            const int gy = bandTop + y;
            uint16_t *row = band + static_cast<size_t>(y) * SURFACE_WIDTH;
            float gain;
            if (rows)
                gain = 1.0f - 0.35f * static_cast<float>(rows[y] - 1) * (1.0f / 254.0f);
            else
            {
                cast.blendSpan(row, SURFACE_WIDTH);
                gain = g0 + (g1 - g0) * static_cast<float>(gy) * inv;
            }
            detail::gainBlocks(row, SURFACE_WIDTH / 8, static_cast<uint32_t>(gain * 256.0f), gy);
        }
    }

    void Water::drawSnow(Renderer &r, uint16_t *band, int bandTop) const noexcept
    {
        const ScreenProjector &P = r.projector_;
        const Vector3 &cam = r.camera_.eye;
        const uint16_t *zb = r.zBuffer_.data();
        const float nearW = r.camera_.zNear;
        const float focal = static_cast<float>(SCREEN_HEIGHT) * 0.5f / tanf(r.camera_.fovY * kDegToRad * 0.5f);
        constexpr float kBox = 10.0f;
        const float reach = sight_ * 0.9f;
        for (int i = 0; i < kSnow; ++i)
        {
            uint32_t h = static_cast<uint32_t>(i + 1) * 2654435761u;
            h ^= h >> 15;
            h *= 2246822519u;
            h ^= h >> 13;
            const float ph = static_cast<float>(i) * 0.7f;
            float dx = static_cast<float>(h & 1023u) * (kBox / 1024.0f) + 0.2f * fastSin(clock_ * 0.4f + ph) - cam.x;
            float dy = static_cast<float>((h >> 10) & 1023u) * (kBox / 1024.0f) + clock_ * 0.06f - cam.y;
            float dz = static_cast<float>((h >> 20) & 1023u) * (kBox / 1024.0f) + 0.2f * fastSin(clock_ * 0.33f + ph * 1.3f) - cam.z;
            dx -= kBox * floorf(dx * (1.0f / kBox) + 0.5f);
            dy -= kBox * floorf(dy * (1.0f / kBox) + 0.5f);
            dz -= kBox * floorf(dz * (1.0f / kBox) + 0.5f);
            const Vector3 w(cam.x + dx, cam.y + dy, cam.z + dz);
            const float wd = P.wx * w.x + P.wy * w.y + P.wz * w.z + P.wtx;
            if (wd < nearW * 2.0f || w.y > surf_)
                continue;
            const float fadeK = 1.0f - wd / reach;
            if (fadeK <= 0.05f)
                continue;
            const float twinkle = 0.65f + 0.35f * fastSin(clock_ * 2.0f + ph * 3.0f);
            const int alpha = static_cast<int>(255.0f * fadeK * twinkle);
            if (alpha < 14)
                continue;
            const Vector3 p = P.project(w);
            const int px = static_cast<int>(p.x), py = static_cast<int>(p.y) - bandTop;
            const int size = 0.045f * focal / wd > 1.4f ? 2 : 1;
            if (px < 0 || px + size > SURFACE_WIDTH || py < 0 || py + size > SCREEN_BAND_HEIGHT)
                continue;
            const uint32_t code = zCode(p.z);
            const SpanBlend blend(rgb(215, 240, 232), static_cast<uint8_t>(alpha));
            for (int yy = 0; yy < size; ++yy)
                for (int xx = 0; xx < size; ++xx)
                {
                    const int at = (py + yy) * SURFACE_WIDTH + px + xx;
                    if ((zb[at] & kZDepthMask) < code)
                        band[at] = blend.blend(band[at]).rgb565;
                }
        }
    }

    namespace
    {
        struct UnderJob
        {
            const Water *water;
            uint16_t *band;
            int bandTop;
            const uint8_t *rows;
            const uint16_t *zb;
            Rasterizer::detail::FogMix fog;
            bool fogged;
        };
    }

    void Water::finishBand(Renderer &r, uint16_t *band, int bandTop) const noexcept
    {
        UnderJob job{this, band, bandTop, nullptr, r.zBuffer_.data(), {}, false};
        if (submerged_)
        {
            drawSnow(r, band, bandTop);
            detail::JobSystem::runTwo([](void *user, int part) {
                const UnderJob &j = *static_cast<const UnderJob *>(user);
                j.water->wobble(j.band, j.bandTop, part);
                j.water->tintBand(j.band, j.bandTop, nullptr, part); },
                                      &job);
            return;
        }
        if (!straddle_)
            return;
        const ScreenProjector &P = r.projector_;
        const float a0 = P.ay * surf_ + P.atx, b0 = P.by * surf_ + P.bty, w0 = P.wy * surf_ + P.wtx;
        const float u = static_cast<float>(r.viewport_.width) * 0.5f - P.centerX;
        uint8_t rows[SCREEN_BAND_HEIGHT];
        bool any = false;
        for (int y = 0; y < SCREEN_BAND_HEIGHT; ++y)
        {
            Hit h{};
            const float v = static_cast<float>(bandTop + y) + 0.5f - P.centerY;
            const float nearW = r.camera_.zNear;
            rows[y] = 0;
            if (solve(P, a0, b0, w0, u, v, h) && h.w < nearW)
            {
                const float t = 1.0f - (h.w > 0.0f ? h.w / nearW : 0.0f);
                rows[y] = static_cast<uint8_t>(1.0f + 254.0f * (t > 1.0f ? 1.0f : t));
            }
            any |= rows[y] != 0;
        }
        if (!any)
            return;
        if (!waterFog_)
        {
            waterFog_ = static_cast<Rasterizer::detail::FogState *>(memAlloc(sizeof(Rasterizer::detail::FogState), 4));
            if (waterFog_)
                std::memset(waterFog_, 0, sizeof(Rasterizer::detail::FogState));
        }
        job.rows = rows;
        if (waterFog_)
        {
            Rasterizer::detail::buildFog(*waterFog_, true, fog_.rgb565, g_wBufferScale, Rasterizer::detail::kFogVisible / sight_);
            job.fog.load(*waterFog_);
            job.fogged = true;
        }
        detail::JobSystem::runTwo([](void *user, int part) {
            const UnderJob &j = *static_cast<const UnderJob *>(user);
            j.water->surfaceRows(&j, part); },
                                  &job);
    }

    void Water::surfaceRows(const void *data, int part) const noexcept
    {
        const UnderJob &j = *static_cast<const UnderJob *>(data);
        const uint8_t *rows = j.rows;
        if (j.fogged)
        {
            const Rasterizer::detail::FogMix &fm = j.fog;
            for (int y = 0; y < SCREEN_BAND_HEIGHT; ++y)
            {
                if (!rows[y] || !detail::ownsRow(y, part))
                    continue;
                const uint16_t *bay = ditherRow8(j.bandTop + y);
                uint32_t d8[4];
                for (int i = 0; i < 4; ++i)
                    d8[i] = bay[i];
                uint16_t *row = j.band + static_cast<size_t>(y) * SURFACE_WIDTH;
                const uint16_t *zr = j.zb + static_cast<size_t>(y) * SURFACE_WIDTH;
                for (int x = 0; x < SURFACE_WIDTH; ++x)
                {
                    const uint32_t f8 = fm.level8(zUnitsOfCode(zr[x] & kZDepthMask));
                    if (f8 >= Rasterizer::detail::kFogFull)
                        row[x] = static_cast<uint16_t>(fm.color);
                    else if (f8)
                        row[x] = fm.blend8(row[x], f8, d8[x & 3]);
                }
            }
        }
        tintBand(j.band, j.bandTop, rows, part);
        for (int y = 0; y + 1 < SCREEN_BAND_HEIGHT; ++y)
        {
            if (rows[y] || !rows[y + 1] || !detail::ownsRow(y, part))
                continue;
            uint16_t *row = j.band + static_cast<size_t>(y) * SURFACE_WIDTH;
            for (int x = 0; x < SURFACE_WIDTH; ++x)
            {
                const int a = 120 + static_cast<int>(60.0f * fastSin(static_cast<float>(x) * 0.045f + clock_ * 2.3f));
                row[x] = SpanBlend(rgb(190, 225, 220), static_cast<uint8_t>(a)).blend(Color(row[x])).rgb565;
            }
        }
    }

    namespace
    {
        void shiftSubpixel(uint16_t *row, float shift) noexcept
        {
            const bool right = shift > 0.0f;
            const float magnitude = absf(shift);
            const int offset = static_cast<int>(magnitude);
            const uint8_t weight = static_cast<uint8_t>((magnitude - offset) * 255.0f + 0.5f);
            const int edge = right ? 0 : SURFACE_WIDTH - 1;
            const int step = right ? 1 : -1;
            const uint16_t edgeColor = row[edge];
            for (int x = SURFACE_WIDTH - 1; x >= 0; --x)
            {
                const int dst = edge + step * x;
                if (x <= offset)
                {
                    row[dst] = edgeColor;
                    continue;
                }
                const int src = dst - step * offset;
                row[dst] = Color(row[src]).blend(Color(row[src - step]), weight).rgb565;
            }
        }
    }

    void Water::wobble(uint16_t *band, int bandTop, int part) const noexcept
    {
        constexpr float scale = static_cast<float>(SCREEN_HEIGHT) * (1.0f / 320.0f);
        for (int y = 0; y < SCREEN_BAND_HEIGHT; ++y)
        {
            if (!detail::ownsRow(y, part))
                continue;
            const float gy = static_cast<float>(bandTop + y) / scale;
            const float s = scale * (1.3f * fastSin(gy * 0.061f + clock_ * 2.1f) +
                                     0.6f * fastSin(gy * 0.023f - clock_ * 1.3f));
            uint16_t *row = band + y * SURFACE_WIDTH;
            if constexpr (SCREEN_HEIGHT > 320)
            {
                shiftSubpixel(row, s);
                continue;
            }
            const int shift = static_cast<int>(s + (s >= 0.0f ? 0.5f : -0.5f));
            if (!shift)
                continue;
            if (shift > 0)
            {
                for (int i = SURFACE_WIDTH - 1; i >= shift; --i)
                    row[i] = row[i - shift];
                for (int i = 0; i < shift; ++i)
                    row[i] = row[shift];
            }
            else
            {
                const int n = -shift;
                for (int i = 0; i < SURFACE_WIDTH - n; ++i)
                    row[i] = row[i + n];
                for (int i = SURFACE_WIDTH - n; i < SURFACE_WIDTH; ++i)
                    row[i] = row[SURFACE_WIDTH - n - 1];
            }
        }
    }
}
