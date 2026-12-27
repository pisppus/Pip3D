#include "Player/Player.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace sim
{
    namespace
    {
        constexpr int kSearch = 12;
        constexpr int kMinRange = 10;
        constexpr float kRelRange = 0.1f;
        constexpr float kSubpixel = 0.7f;

        std::vector<uint8_t> g_rgb, g_luma;

        inline int lumaAt(int x, int y, int w, int h)
        {
            x = std::clamp(x, 0, w - 1);
            y = std::clamp(y, 0, h - 1);
            return g_luma[static_cast<size_t>(y) * w + x];
        }
    }

    void smoothFrame(const uint16_t *src, int w, int h, uint32_t *dst)
    {
        const size_t n = static_cast<size_t>(w) * h;
        g_rgb.resize(n * 3);
        g_luma.resize(n);
        for (size_t i = 0; i < n; ++i)
        {
            const uint16_t c = src[i];
            const int r = ((c >> 11) & 31) * 255 / 31, gg = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
            g_rgb[i * 3] = static_cast<uint8_t>(r);
            g_rgb[i * 3 + 1] = static_cast<uint8_t>(gg);
            g_rgb[i * 3 + 2] = static_cast<uint8_t>(b);
            g_luma[i] = static_cast<uint8_t>((r * 77 + gg * 150 + b * 29) >> 8);
        }

        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                const size_t i = static_cast<size_t>(y) * w + x;
                const uint8_t *p = &g_rgb[i * 3];
                uint32_t out = (static_cast<uint32_t>(p[0]) << 16) | (static_cast<uint32_t>(p[1]) << 8) | p[2];
                const int m = g_luma[i];
                const int nN = lumaAt(x, y - 1, w, h), nS = lumaAt(x, y + 1, w, h);
                const int nW = lumaAt(x - 1, y, w, h), nE = lumaAt(x + 1, y, w, h);
                const int hi = std::max({m, nN, nS, nW, nE}), lo = std::min({m, nN, nS, nW, nE});
                const int range = hi - lo;
                if (range < std::max(kMinRange, static_cast<int>(hi * kRelRange)))
                {
                    dst[i] = out;
                    continue;
                }
                const int nNW = lumaAt(x - 1, y - 1, w, h), nNE = lumaAt(x + 1, y - 1, w, h);
                const int nSW = lumaAt(x - 1, y + 1, w, h), nSE = lumaAt(x + 1, y + 1, w, h);

                const int across = std::abs(nN + nS - 2 * m) * 2 + std::abs(nNE + nSE - 2 * nE) + std::abs(nNW + nSW - 2 * nW);
                const int along = std::abs(nW + nE - 2 * m) * 2 + std::abs(nNW + nNE - 2 * nN) + std::abs(nSW + nSE - 2 * nS);
                const bool horizontal = across >= along;

                const int sideA = horizontal ? nN : nW, sideB = horizontal ? nS : nE;
                const int gradA = std::abs(sideA - m), gradB = std::abs(sideB - m);
                const int side = gradA >= gradB ? -1 : 1;
                const int edgeLuma2 = m + (side < 0 ? sideA : sideB);
                const int grad = std::max(gradA, gradB);
                const int sx = horizontal ? 1 : 0, sy = horizontal ? 0 : 1;
                const int ox = horizontal ? 0 : side, oy = horizontal ? side : 0;

                int dNeg = kSearch, dPos = kSearch, endNeg = 0, endPos = 0;
                for (int k = 1; k <= kSearch; ++k)
                {
                    const int a = lumaAt(x - sx * k, y - sy * k, w, h) + lumaAt(x - sx * k + ox, y - sy * k + oy, w, h) - edgeLuma2;
                    endNeg = a;
                    if (std::abs(a) * 4 >= grad * 2)
                    {
                        dNeg = k;
                        break;
                    }
                }
                for (int k = 1; k <= kSearch; ++k)
                {
                    const int a = lumaAt(x + sx * k, y + sy * k, w, h) + lumaAt(x + sx * k + ox, y + sy * k + oy, w, h) - edgeLuma2;
                    endPos = a;
                    if (std::abs(a) * 4 >= grad * 2)
                    {
                        dPos = k;
                        break;
                    }
                }
                const bool negCloser = dNeg < dPos;
                const int end = negCloser ? endNeg : endPos;
                const bool centreBelow = m * 2 < edgeLuma2;
                float blend = 0.0f;
                if (end != 0 && (end < 0) != centreBelow)
                    blend = 0.5f - static_cast<float>(std::min(dNeg, dPos)) / static_cast<float>(dNeg + dPos);

                const float avg = (2.0f * (nN + nS + nW + nE) + (nNW + nNE + nSW + nSE)) / 12.0f;
                float sub = std::clamp(std::fabs(avg - m) / static_cast<float>(range), 0.0f, 1.0f);
                sub = sub * sub * (3.0f - 2.0f * sub);
                sub = sub * sub * kSubpixel;
                const float f = std::max(blend, sub);
                if (f <= 0.0f)
                {
                    dst[i] = out;
                    continue;
                }
                const int qx = std::clamp(x + ox, 0, w - 1), qy = std::clamp(y + oy, 0, h - 1);
                const uint8_t *q = &g_rgb[(static_cast<size_t>(qy) * w + qx) * 3];
                auto mix = [f](int a, int b) { return static_cast<uint32_t>(a + (b - a) * f + 0.5f); };
                out = (mix(p[0], q[0]) << 16) | (mix(p[1], q[1]) << 8) | mix(p[2], q[2]);
                dst[i] = out;
            }
    }
}
