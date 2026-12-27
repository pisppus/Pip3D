#pragma once

#include <cstdint>
#include <vector>

#include <Pip3D.hpp>
#include "Common/Scene/Data.hpp"

namespace pip3D
{
    namespace Bake
    {
        struct Texel
        {
            uint32_t face = kNoFace;
            float b1 = 0.0f, b2 = 0.0f;
        };

        struct Seam
        {
            float a0[2], a1[2], b0[2], b1[2];
        };

        struct Unwrap
        {
            uint32_t width = 0, height = 0;
            float texels = 0.0f;
            std::vector<LightmapUV> uv;
            std::vector<Texel> cells;
            std::vector<Vector3> across, down;
            std::vector<Seam> seams;
        };

        struct UnwrapSize
        {
            float texels = 0.0f;
            uint32_t most = 0;
            bool power = false;
            float waste = 0.0f;
        };

        Unwrap unwrap(const std::vector<Vector3> &positions, const std::vector<uint32_t> &corners, const UnwrapSize &size);
    }
}
