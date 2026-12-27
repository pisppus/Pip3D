#pragma once

#include <cstddef>
#include <cstdint>

#include "Core/Platform.hpp"

namespace pip3D::Simd
{
    struct alignas(16) EdgeMasks
    {
        uint16_t left[8][8];
        uint16_t right[8][8];

        constexpr EdgeMasks() : left(), right()
        {
            for (int i = 0; i < 8; ++i)
            {
                for (int lane = 0; lane < 8; ++lane)
                {
                    left[i][lane] = lane >= i ? 0xFFFFu : 0u;
                    right[i][lane] = lane <= i ? 0xFFFFu : 0u;
                }
            }
        }
    };

    static_assert(offsetof(EdgeMasks, right) == 128, "the row kernels find the right masks 128 bytes after the left ones");
    inline const EdgeMasks edgeMasks PIP3D_FAST_DATA{};
}
