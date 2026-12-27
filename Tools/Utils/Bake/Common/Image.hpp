#pragma once

#include <cstdint>
#include <vector>

#include <Pip3D.hpp>

namespace pip3D
{
    namespace Bake
    {
        float luma(const Vector3 &c);
        float toSrgb(float linear);

        uint16_t dither565(const Vector3 &color, uint32_t x, uint32_t y);

        bool writePng(const char *path, uint32_t width, uint32_t height, const std::vector<uint16_t> &pixels);
    }
}
