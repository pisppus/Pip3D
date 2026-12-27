#pragma once

#include <cstdint>
#include <vector>

#include "Light/Core/Data.hpp"
namespace pip3D
{
    namespace Bake
    {
        struct TiledLightmap
        {
            std::vector<uint32_t> words;
            uint32_t tilesX = 0, tableWords = 0, descs = 0;
            uint32_t count[5] = {};
        };

        TiledLightmap encodeTiles(const Unwrap &map, const std::vector<Vector3> &color, float tolerance);
        std::vector<uint16_t> decodeTiles(const TiledLightmap &t, uint32_t w, uint32_t h);

        struct PackedProbes
        {
            std::vector<uint16_t> bricks, palette;
            std::vector<uint8_t> cells;
        };

        PackedProbes packProbes(const ProbeBake &probes);
    }
}
