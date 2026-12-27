#include "Light/Encode/Texture.hpp"
#include <algorithm>
#include <bit>

#include "Common/Image.hpp"
namespace pip3D
{
    namespace Bake
    {
        namespace
        {
            constexpr int kMinShift = 3, kMaxMips = 3;

            struct Level
            {
                uint32_t w, h;
                std::vector<Vector3> color;
                std::vector<uint8_t> hole;
            };

            Level reduce(const Level &from)
            {
                Level to{from.w / 2, from.h / 2, {}, {}};
                for (uint32_t y = 0; y < to.h; ++y)
                    for (uint32_t x = 0; x < to.w; ++x)
                    {
                        Vector3 sum;
                        int solid = 0;
                        for (uint32_t k = 0; k < 4; ++k)
                        {
                            const size_t i = static_cast<size_t>(2 * y + (k >> 1)) * from.w + 2 * x + (k & 1);
                            if (from.hole[i])
                                continue;
                            ++solid;
                            sum += from.color[i];
                        }
                        to.hole.push_back(solid < 2);
                        to.color.push_back(solid ? sum * (1.0f / static_cast<float>(solid)) : sum);
                    }
                return to;
            }
        }

        BakedImage buildImage(const Unwrap &map, const std::vector<Vector3> &color, const std::vector<uint8_t> &hole)
        {
            BakedImage out;
            out.width = map.width;
            out.height = map.height;
            out.shiftU = static_cast<uint8_t>(std::countr_zero(map.width));
            out.shiftV = static_cast<uint8_t>(std::countr_zero(map.height));
            out.mips = static_cast<uint8_t>(std::clamp(std::min(out.shiftU, out.shiftV) - kMinShift, 0, kMaxMips));
            out.cutout = std::find(hole.begin(), hole.end(), 1) != hole.end();
            out.tiled = out.width >= 16 && out.height >= 8;

            Level level{out.width, out.height, color, hole};
            for (uint32_t lv = 0; lv <= out.mips; ++lv)
            {
                const uint32_t shift = out.shiftU - lv;
                std::vector<uint16_t> pixels(static_cast<size_t>(level.w) * level.h);
                for (uint32_t y = 0; y < level.h; ++y)
                    for (uint32_t x = 0; x < level.w; ++x)
                    {
                        const size_t i = static_cast<size_t>(y) << shift | x;
                        const uint16_t texel = dither565(level.color[i], x, y);
                        pixels[out.tiled ? tiledTexel(x, y, shift) : i] = level.hole[i] ? kHole : texel == kHole ? static_cast<uint16_t>(kHole - 1u)
                                                                                                                 : texel;
                    }
                out.data.insert(out.data.end(), pixels.begin(), pixels.end());
                if (lv < out.mips)
                    level = reduce(level);
            }
            return out;
        }
    }
}
