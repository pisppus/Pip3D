/*
 * Pip3D demo data: Cubes
 * Generated for the Mansion. Do not edit.
 */

#pragma once

#include "Resources/CubeMap.hpp"

namespace art
{
    alignas(64) inline constexpr uint8_t kCubeTexels[] = {
#ifdef __INTELLISENSE__
0
#else
#embed "Cubes.bin"
#endif
    };

    inline const pip3D::CubeMap kHallCube{reinterpret_cast<const uint16_t *>(kCubeTexels) + 0, 7, 0, {0.000f, 4.400f, -0.500f, 7.000f, 4.400f, 8.500f, 0.000f, 1.400f, 1.500f}};
    inline const pip3D::CubeMap kLibraryCube{reinterpret_cast<const uint16_t *>(kCubeTexels) + 98304, 7, 0, {-13.400f, 2.400f, 0.500f, 6.000f, 2.400f, 5.500f, -13.400f, 1.300f, 0.600f}};
    inline const pip3D::CubeMap kParlourCube{reinterpret_cast<const uint16_t *>(kCubeTexels) + 196608, 7, 0, {12.900f, 2.300f, 0.500f, 5.500f, 2.300f, 5.500f, 12.900f, 1.300f, 1.600f}};
}
