#pragma once

#include <cstdint>
#include <vector>

#include "Light/Core/Data.hpp"
namespace pip3D
{
    namespace Bake
    {
        struct BakedImage
        {
            std::vector<uint16_t> data;
            uint32_t width = 0, height = 0;
            uint8_t shiftU = 0, shiftV = 0, mips = 0;
            bool cutout = false, tiled = false;
        };

        BakedImage buildImage(const Unwrap &map, const std::vector<Vector3> &color, const std::vector<uint8_t> &hole);
    }
}
