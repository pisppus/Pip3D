#pragma once

#include <algorithm>
#include <cstdint>

#include "Core/Platform.hpp"
#include "Core/Display.hpp"
#include "Math/Dither.hpp"
#include "Rendering/Lighting/Blend.hpp"
#include "Rendering/Lighting/Shafts/Shafts.hpp"
#include "Rendering/Simd/Lighting/Shafts.hpp"

namespace pip3D::detail::shafts
{
    constexpr int kSlices = (SCREEN_BAND_HEIGHT + 10) / 20 > 0 ? (SCREEN_BAND_HEIGHT + 10) / 20 : 1;
    constexpr int kSliceRows = ((SCREEN_BAND_HEIGHT + kSlices - 1) / kSlices + 1) & ~1;
    constexpr int kBlock = 8;
    constexpr int kStripBlocks = 12;
    constexpr int kStripPixels = kStripBlocks * kBlock;
    constexpr int kNodes = kStripBlocks + 1;
    constexpr int kStrips = (SURFACE_WIDTH + kStripPixels - 1) / kStripPixels;

    constexpr float kLevelMax = 1023.0f;
    constexpr float kDepthMax = 16000.0f;
    constexpr float kOutside = 4096.0f;
    constexpr float kCrossMax = 30000.0f;

    struct Form
    {
        float a, b, c;
        PIP3D_FORCE_INLINE float row(float v) const { return b * v + c; }
    };

    constexpr int kPlanes = 6;

    struct Beam
    {
        Form plane[kPlanes];
        Form mid, num, cx, cy, cz, cap, axis;
        float halfK;
        float start, invLength;
        float soften;
        float gain, glare;
        float qMax, qMin;
        float inwardU, inwardV;
        uint8_t entries;
        bool prism, inside, backward;
        int16_t x0, x1, y0, y1;
        int16_t tipX0, tipX1, tipY0, tipY1;
        uint16_t red, green, blue, soft;
    };
    static_assert(sizeof(Beam) == 224, "Beam");

    enum Surface : uint8_t
    {
        kOpen = kPlanes,
        kUnknown
    };

    struct NodeRow
    {
        float q0[kNodes];
        float q1[kNodes];
        float h[kNodes];
        float v[kNodes];
        uint8_t enter[kNodes];
        uint8_t leave[kNodes];
    };

    constexpr int kLine = 16;
    constexpr int kFlags = 12;
    constexpr int16_t kTwoFaces = 1;
    constexpr int16_t kSoftEdge = 2;

    enum Const
    {
        kZero,
        kRamp,
        kCodeMask,
        kKneeCode,
        kNearMax,
        kFarMax,
        kFarScale,
        kNearScale,
        kBright,
        kOne,
        kSoft,
        kFull,
        kThree,
        kLevelClamp,
        kBlue,
        kMaskBlue,
        kGreen,
        kMaskGreenSum,
        kMaskGreen,
        kRed,
        kMaskRed,
        kConstCount
    };
    static_assert(kConstCount == PIP3D_SHAFT_VECTORS, "the kernel reads these vectors");

    struct alignas(16) Consts
    {
        int16_t k[kConstCount][8];
        int32_t depthShift;
        int32_t lightShift;
    };

    PIP3D_FORCE_INLINE void setConst(Consts &c, Const which, int value)
    {
        for (int i = 0; i < 8; ++i)
            c.k[which][i] = static_cast<int16_t>(value);
    }

    inline void addBlocksScalar(uint16_t *fb, const uint16_t *depth, const int16_t *line, int blocks, const Consts &c,
                                const uint16_t *dither)
    {
        const int knee = c.k[kKneeCode][0], nearMax = c.k[kNearMax][0], farMax = c.k[kFarMax][0];
        const int farScale = c.k[kFarScale][0], nearScale = c.k[kNearScale][0], soft = c.k[kSoft][0];
        const uint32_t blue = c.k[kBlue][0], green = c.k[kGreen][0], red = c.k[kRed][0];
        for (int b = 0; b < blocks; ++b, line += kLine, fb += kBlock, depth += kBlock)
            for (int i = 0; i < kBlock; ++i)
            {
                const auto at = [&](int field) { return line[field] + ((line[field + 1] * i) >> 3); };
                const int code = depth[i] & 0x7FFF;
                const int excess = std::min(std::max(code - knee, 0), nearMax);
                const int q = std::min(((std::min(code, farMax) * farScale) >> c.depthShift) +
                                           ((excess * nearScale) >> c.depthShift),
                                       32767);
                const int d = std::max(std::min(at(2), at(6)) - std::max(q, std::max(at(0), at(4))), 0);
                int light = std::min((d * std::max(at(8), 0)) >> c.lightShift, static_cast<int>(c.k[kBright][0]));
                light -= (light * light) >> 12;
                const int across = at(10);
                const int t = std::max(4096 - (across < 0 ? -across : across), 0);
                const int s = std::min((t * soft) >> 12, 256);
                const int profile = (((s * s) >> 8) * (768 - 2 * s)) >> 8;
                const uint32_t level = static_cast<uint32_t>(std::min((light * profile) >> 8, 1023));
                const uint32_t noise = dither[i];
                fb[i] = static_cast<uint16_t>(
                    screenBlend(fb[i], level * blue + noise, level * green + noise, level * red + noise));
            }
    }

    inline void rowsScalar(const Simd::ShaftRows &job)
    {
        uint16_t *dst = job.dst;
        const uint16_t *depth = job.depth;
        const int16_t *weights = job.weights;
        for (uint32_t y = 0; y < job.rows; ++y)
        {
            for (uint32_t k = 0; k < job.blocks * kLine; ++k)
                job.line[k] = static_cast<int16_t>((job.top[k] * weights[0] + job.bottom[k] * weights[8]) >> 8);
            addBlocksScalar(dst, depth, job.line, static_cast<int>(job.blocks), *static_cast<const Consts *>(job.consts),
                            job.dither + ((job.row + y) & 3u) * kDitherWidth);
            dst += SURFACE_WIDTH;
            depth += SURFACE_WIDTH;
            weights += job.weightStep / sizeof(int16_t);
        }
    }

    int makeBeams(const ShaftFrame &frame, Beam *out);
}
