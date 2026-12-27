#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Math/Dither.hpp"
#include "Math/FastMath.hpp"
#include "Math/Color.hpp"
#include "Rendering/Simd/Common/Blob.hpp"
#include "Rendering/Buffers/ZBuffer.hpp"

namespace pip3D
{
    namespace Rasterizer
    {
        struct BlobVertex
        {
            float x, y, z;
            float rw, uw, vw;
        };

        struct BlobDisc
        {
            float cx, cy;
            float A, Bxy, Cyy, Bx, By, C0;
            float invTwoA;
            float rc, rx, ry;
            float zc, zx, zy;
            float strength;
            int16_t x0, x1, y0, y1;
            uint16_t colour;
            uint8_t cb, cg, cr;
        };

        static_assert(sizeof(BlobDisc) <= 96, "one blob disc per shadow is kept for the frame");

        inline bool setupBlob(BlobDisc &d, const BlobVertex (&q)[4], uint16_t colour, uint8_t alpha)
        {
            const BlobVertex &a = q[0], &b = q[1], &c = q[2];

            float minX = q[0].x, maxX = q[0].x, minY = q[0].y, maxY = q[0].y;
            for (int i = 1; i < 4; ++i)
            {
                minX = std::min(minX, q[i].x);
                maxX = std::max(maxX, q[i].x);
                minY = std::min(minY, q[i].y);
                maxY = std::max(maxY, q[i].y);
            }
            if (!(maxX - minX >= 4.0f) || !(maxY - minY >= 0.5f) || maxX < -1000.0f || minX > 3000.0f ||
                maxY < -1000.0f || minY > 3000.0f)
                return false;

            const float dx02 = a.x - c.x, dy12 = b.y - c.y, dy02 = a.y - c.y, dx12 = b.x - c.x;
            const float det = dx02 * dy12 - dy02 * dx12;
            if (!(fabsf(det) >= 0.5f))
                return false;
            const float inv = 1.0f / det;

            d.cx = 0.5f * (minX + maxX);
            d.cy = 0.5f * (minY + maxY);
            const float ox = d.cx - c.x, oy = d.cy - c.y;

            auto plane = [&](float a0, float a1, float a2, float &mid, float &gx, float &gy) {
                gx = ((a0 - a2) * dy12 - dy02 * (a1 - a2)) * inv;
                gy = (dx02 * (a1 - a2) - (a0 - a2) * dx12) * inv;
                mid = a2 + gx * ox + gy * oy;
            };
            float uc, ux, uy, vc, vx, vy;
            plane(a.rw, b.rw, c.rw, d.rc, d.rx, d.ry);
            plane(a.uw, b.uw, c.uw, uc, ux, uy);
            plane(a.vw, b.vw, c.vw, vc, vx, vy);
            plane(a.z, b.z, c.z, d.zc, d.zx, d.zy);

            d.A = d.rx * d.rx - ux * ux - vx * vx;
            if (!(d.A < -1e-30f))
                return false;
            d.invTwoA = 0.5f / d.A;
            d.Bxy = 2.0f * (d.rx * d.ry - ux * uy - vx * vy);
            d.Cyy = d.ry * d.ry - uy * uy - vy * vy;
            d.Bx = 2.0f * (d.rc * d.rx - uc * ux - vc * vx);
            d.By = 2.0f * (d.rc * d.ry - uc * uy - vc * vy);
            d.C0 = d.rc * d.rc - uc * uc - vc * vc;
            d.strength = static_cast<float>(alpha) * 4.0f;

            d.x0 = static_cast<int16_t>(std::max(minX, -1000.0f));
            d.x1 = static_cast<int16_t>(std::min(maxX + 1.0f, 3000.0f));
            d.y0 = static_cast<int16_t>(std::max(minY - 1.0f, -1000.0f));
            d.y1 = static_cast<int16_t>(std::min(maxY + 1.0f, 3000.0f));
            d.colour = colour;
            d.cb = static_cast<uint8_t>(colour & 0x1F);
            d.cg = static_cast<uint8_t>((colour >> 5) & 0x3F);
            d.cr = static_cast<uint8_t>(colour >> 11);
            return true;
        }

        inline void drawBlob(const BlobDisc &d, int bandTop, uint16_t *frame, const uint16_t *zbuf, const DisplayConfig &win)
        {
            const int stride = win.rowPixels();
            const int yA = std::max(d.y0 - bandTop, 0);
            const int yB = std::min(d.y1 - bandTop, static_cast<int>(win.height) - 1);
            const int xLo = std::max(0, static_cast<int>(d.x0));
            const int xHi = std::min(std::min(stride, static_cast<int>(SURFACE_WIDTH)) & ~7, static_cast<int>(d.x1) + 1) - 1;
            const int firstBlock = static_cast<int>(win.minX) >> 3;
            const int endBlock = std::min(static_cast<int>(win.width), static_cast<int>(SURFACE_WIDTH)) >> 3;
            if (yA > yB || xLo > xHi || (xHi >> 3) < firstBlock || (xLo >> 3) >= endBlock)
                return;

            alignas(16) uint16_t line[SURFACE_WIDTH + 8];
            uint16_t lim[SURFACE_WIDTH / 8 + 1];
#if PIP3D_SIMD
            int16_t lv_ec[SURFACE_WIDTH / 8 + 1], lv_sl[SURFACE_WIDTH / 8 + 1];
            alignas(16) int16_t lv_tv[8];
#endif
            const uint16_t col[3] = {d.cb, d.cg, d.cr};

            const auto &dvt = kDitherMatrix8;

            const float fxLo = static_cast<float>(xLo), fxHi = static_cast<float>(xHi);

            for (int y = yA; y <= yB; ++y)
            {
                const float Y = static_cast<float>(bandTop + y) + 0.5f - d.cy;
                const float B = d.Bxy * Y + d.Bx;
                const float C = (d.Cyy * Y + d.By) * Y + d.C0;
                const float D = B * B - 4.0f * d.A * C;
                if (D <= 0.0f)
                    continue;

                const float sq = fastSqrt(D);
                const float lo = std::max(d.cx + (sq - B) * d.invTwoA - 0.5f, fxLo);
                const float hi = std::min(d.cx - (sq + B) * d.invTwoA - 0.5f, fxHi);
                if (lo > hi)
                    continue;
                const int pL = static_cast<int>(lo + 0.999f);
                const int pR = static_cast<int>(hi);
                if (pL > pR)
                    continue;

                const int b0 = pL >> 3;
                const int blocks = (pR >> 3) - b0 + 1;
                const int p0 = b0 << 3;
                const int skip = std::max(firstBlock - b0, 0);
                const int count = std::min(blocks, endBlock - b0) - skip;
                if (count <= 0)
                    continue;

                const float X0 = static_cast<float>(p0) + 0.5f - d.cx;
                const float rm = d.rc + d.rx * (0.5f * static_cast<float>(pL + pR) + 0.5f - d.cx) + d.ry * Y;
                if (!(rm > 1e-6f))
                    continue;
                const float rr = d.strength * fastReciprocal(rm * rm);

                bool vec = false;
#if PIP3D_SIMD
                {
                    const float s12 = rr * (16.0f * 4096.0f);
                    const float A12 = d.A * s12;
                    const float u0 = X0 + 4.0f;
                    const float uN = u0 + 8.0f * static_cast<float>(blocks - 1);
                    const float e0 = ((d.A * u0 + B) * u0 + C) * s12;
                    const float eN = ((d.A * uN + B) * uN + C) * s12;
                    const float s0 = (2.0f * d.A * u0 + B) * s12;
                    const float sN = (2.0f * d.A * uN + B) * s12;
                    constexpr float kE = 30000.0f * 4096.0f, kS = 30000.0f * 4096.0f, kA = 1800.0f * 4096.0f;
                    vec = std::fabs(A12) < kA && std::fabs(e0) < kE && std::fabs(eN) < kE && std::fabs(s0) < kS &&
                          std::fabs(sN) < kS;
                    if (vec)
                    {
                        int e12 = static_cast<int>(e0), sl12 = static_cast<int>(s0);
                        const int a12 = static_cast<int>(A12), a64 = a12 * 64, ad = a12 * 16;
                        for (int i = 0; i < blocks; ++i)
                        {
                            lv_ec[i] = static_cast<int16_t>(e12 >> 12);
                            lv_sl[i] = static_cast<int16_t>(sl12 >> 12);
                            e12 += 8 * sl12 + a64;
                            sl12 += ad;
                        }
                        const float aq = A12 * (1.0f / 4096.0f);
                        const int a1 = static_cast<int>(aq), a4 = static_cast<int>(aq * 4.0f), a9 = static_cast<int>(aq * 9.0f),
                                  a16 = static_cast<int>(aq * 16.0f);
                        lv_tv[0] = static_cast<int16_t>(a16);
                        lv_tv[1] = static_cast<int16_t>(a9);
                        lv_tv[2] = static_cast<int16_t>(a4);
                        lv_tv[3] = static_cast<int16_t>(a1);
                        lv_tv[4] = 0;
                        lv_tv[5] = static_cast<int16_t>(a1);
                        lv_tv[6] = static_cast<int16_t>(a4);
                        lv_tv[7] = static_cast<int16_t>(a9);
                        Simd::blobLevels(line, static_cast<uint32_t>(count), lv_ec + skip, lv_sl + skip, lv_tv);
                    }
                }
#endif
                if (!vec)
                {
                    const float B1 = 2.0f * d.A * X0 + B;
                    const float C1 = (d.A * X0 + B) * X0 + C;
                    const float s = rr * 16384.0f;
                    int E = static_cast<int>(C1 * s);
                    int dE = static_cast<int>((d.A + B1) * s);
                    const int d2E = static_cast<int>(2.0f * d.A * s);
                    const uint32_t n = static_cast<uint32_t>(skip) * 8u;
                    E = static_cast<int>(static_cast<uint32_t>(E) + n * static_cast<uint32_t>(dE) +
                                         ((n * (n - 1u)) >> 1) * static_cast<uint32_t>(d2E));
                    dE = static_cast<int>(static_cast<uint32_t>(dE) + n * static_cast<uint32_t>(d2E));
                    uint16_t *lp = line;
                    for (int i = count * 2; i > 0; --i)
                    {
                        int v;
                        v = E >> 16;
                        lp[0] = static_cast<uint16_t>(std::min(std::max(v, 0), 256));
                        E += dE;
                        dE += d2E;
                        v = E >> 16;
                        lp[1] = static_cast<uint16_t>(std::min(std::max(v, 0), 256));
                        E += dE;
                        dE += d2E;
                        v = E >> 16;
                        lp[2] = static_cast<uint16_t>(std::min(std::max(v, 0), 256));
                        E += dE;
                        dE += d2E;
                        v = E >> 16;
                        lp[3] = static_cast<uint16_t>(std::min(std::max(v, 0), 256));
                        E += dE;
                        dE += d2E;
                        lp += 4;
                    }
                }

                const float zrow = d.zc + d.zx * (X0 + 4.0f) + d.zy * Y;
                const float zstep = d.zx * 8.0f;
                for (int i = 0; i < count; ++i)
                {
                    const float z = zrow + zstep * static_cast<float>(i + skip);
                    const uint32_t code = zCode((z < 0.0f ? 0.0f : z) * (65.0f / 64.0f)) + 6u;
                    lim[i] = static_cast<uint16_t>(code > 0x7FFFu ? 0x7FFFu : code);
                }

                uint16_t *fbp = frame + static_cast<size_t>(y) * stride + p0 + skip * 8;
                const uint16_t *zp = zbuf + static_cast<size_t>(y) * stride + p0 + skip * 8;
#if PIP3D_SIMD
                Simd::blendBlob(fbp, line, zp, static_cast<uint32_t>(count), lim, col, dvt[(bandTop + y) & 3]);
#else
                for (int i = 0; i < count * 8; ++i)
                {
                    const uint32_t l = line[i];
                    if (l == 0 || (zp[i] & kZDepthMask) >= lim[i >> 3])
                        continue;
                    const uint32_t px = fbp[i];
                    const uint32_t k = 256 - l, dth = dvt[(bandTop + y) & 3][i & 7];
                    const uint32_t r = ((px >> 11) * k + col[2] * l + dth) >> 8;
                    const uint32_t g = (((px >> 5) & 63) * k + col[1] * l + dth) >> 8;
                    const uint32_t b = ((px & 31) * k + col[0] * l + dth) >> 8;
                    fbp[i] = static_cast<uint16_t>((r << 11) | (g << 5) | b);
                }
#endif
            }
        }
    }
}
