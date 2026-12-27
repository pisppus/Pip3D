#pragma once

#include <vector>

#include "Light/Core/BakeConfig.hpp"
#include "Light/Core/Data.hpp"
#include "Light/Encode/Pack.hpp"
#include "Light/Encode/Texture.hpp"
namespace pip3D
{
    namespace Bake
    {
        struct BakedData
        {
            std::vector<TiledLightmap> maps;
            std::vector<BakedImage> images;
            PackedProbes probes;
        };

        BakedData encode(const LightScene &scene, const ProbeBake &probes, const BakeConfig &cfg);
        void writeHeader(const LightScene &scene, const ProbeBake &probes, const BakedData &data, const BakeConfig &cfg);
        void writePreviews(const LightScene &scene, const ProbeBake &probes, const BakedData &data, const BakeConfig &cfg);
        void apply(Renderer &r, const LightScene &scene, const ProbeBake &probes, const BakedData &data);
    }
}
