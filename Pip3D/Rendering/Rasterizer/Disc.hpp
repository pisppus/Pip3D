#pragma once

#include <cstdint>

#include "Math/Color.hpp"

namespace pip3D
{
    namespace Rasterizer::detail
    {
        inline constexpr int kRadialSteps = 128;
        inline constexpr int kRadialSize = kRadialSteps + 1;

        enum class RadialShape : uint8_t
        {
            Soft,
            Glow,
            Solid,
        };

        struct DiscParams
        {
            int cx, cy, rx, ry;
            RadialShape shape;
            Color color;
            uint8_t alpha;
            uint16_t erode;
            uint16_t seedA, seedB;
            uint8_t pick;
            bool hot;
        };

        void blitDisc(uint16_t *fb, const uint16_t *depth, int depthLimit, int left, int right, const DiscParams &p, bool add,
                      int bandTop, int bandBottom);

        void blitRadial(uint16_t *fb, int cx, int cy, int radius, const uint8_t *profile,
                        Color color, uint8_t alpha, int bandTop, int bandBottom);

        void blitRadialDepth(uint16_t *fb, const uint16_t *depth, int depthLimit, int left, int right, int cx, int cy,
                             int radius, const uint8_t *profile, Color color, uint8_t alpha, bool blend,
                             int bandTop, int bandBottom);
    }
}
